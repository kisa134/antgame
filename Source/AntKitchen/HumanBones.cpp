// v15.11: bones. A hard blow, a bad landing or two hands pulling break a forearm, a shin or the back. Closed: it swells, the limb is weak and
// does not hold what is heavy. Open: the bone is out, the limb hangs. The joints of a whole limb keep their limits (HumanRag.cpp), a broken one
// bends as it likes. They mend after a while.
#include "HumanCharacter.h"
#include "HumanGore.h"
#include "AntAudio.h"
#include "AntTypes.h"
#include "AntWeapon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	const TCHAR* const BoneName[] = { TEXT("left forearm"), TEXT("right forearm"), TEXT("left shin"), TEXT("right shin"), TEXT("back") };
	/** Blunt hurt it takes, and the speed of a landing (uu/s). */
	const float Holds[] = { 150.f, 150.f, 200.f, 200.f, 330.f };
	const float Lands[] = { 5900.f, 5900.f, 6100.f, 6100.f, 6700.f };   // a plain fall from his feet is under 5100

	int32 BoneOf(int32 Seg)
	{
		switch (Seg)
		{
		case HumanSeg::UpperArmL: case HumanSeg::ForearmL: case HumanSeg::HandL: return 0;
		case HumanSeg::UpperArmR: case HumanSeg::ForearmR: case HumanSeg::HandR: return 1;
		case HumanSeg::ThighL: case HumanSeg::ShinL: case HumanSeg::FootL: return 2;
		case HumanSeg::ThighR: case HumanSeg::ShinR: case HumanSeg::FootR: return 3;
		case HumanSeg::Belly: case HumanSeg::Chest: case HumanSeg::Pelvis: return 4;
		default: return -1;
		}
	}
	int32 BoneOfPoint(int32 P)
	{
		using RP = FHumanRag;
		switch (P)
		{
		case RP::ElL: case RP::WrL: return 0;
		case RP::ElR: case RP::WrR: return 1;
		case RP::KnL: case RP::AnL: return 2;
		case RP::KnR: case RP::AnR: return 3;
		case RP::Pel: case RP::Chs: return 4;
		default: return -1;
		}
	}
}

bool AHumanCharacter::CantStand() const
{
	const uint8 Out = (Broken | LostLimbs) & 12;
	return (Broken & 12) != 0 && Out == 12 ? true : (IsBroken(4) && GetWorld()->GetTimeSeconds() < SpineUntil);
}

/** Server: a blunt blow of Damage on this segment. */
void AHumanCharacter::BoneBlow(int32 Seg, float Damage, const FVector& Dir)
{
	const int32 B = BoneOf(Seg);
	if (B < 0 || !HasAuthority()) { return; }
	const float K = Fig == HumanFig::Grandma ? 0.6f : 1.f;
	BoneHurt[B] += Damage;
	if (BoneHurt[B] < Holds[B] * K) { return; }
	BreakBone(B, IsBroken(B) || Damage > Holds[B] * K * 1.2f, Dir);
}

/** Server: this point of the loose body met something at Vn. */
void AHumanCharacter::BoneLanding(int32 Point, float Vn, const FVector& N)
{
	const int32 B = BoneOfPoint(Point);
	if (B < 0 || !HasAuthority() || bManDead) { return; }
	const float Need = Lands[B] * (Fig == HumanFig::Grandma ? 0.72f : 1.f) * (N.Z < 0.6f ? 0.7f : 1.f);   // an edge is worse than the floor
	// a loose shin whips about faster than he falls: it is the weight of the trunk behind it that breaks a bone
	const FHumanRag& G = Rig.Rag;
	const float Trunk = -(float)FVector::DotProduct((G.V[FHumanRag::Pel] + G.V[FHumanRag::Chs]) * 0.5f, N);
	Vn = FMath::Min(Vn, FMath::Max(0.f, Trunk) + 1000.f);
	if (Vn < Need || FMath::FRand() > 0.45f + (Vn - Need) / 2500.f) { return; }
	UE_LOG(LogTemp, Display, TEXT("ANTBONE landing at %.0f"), Vn);
	BreakBone(B, Vn > Need * 1.2f, -N);
}

void AHumanCharacter::BreakBone(int32 B, bool bOpen, const FVector& Dir)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || !bNewBody || B < 0 || B > 4) { return; }
	if (B < 4 && ((LostLimbs >> B) & 1)) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (B == 4) { bOpen = false; }
	if (IsBroken(B) && (!bOpen || IsOpenBreak(B))) { return; }
	if (Now < NextBreak) { return; }
	NextBreak = Now + 0.35f;
	BoneHurt[B] = 0.f;
	Broken |= 1 << B;
	if (bOpen) { OpenBreak |= 1 << B; }
	const bool bAi = !IsPlayerControlled();
	BoneMend[B] = Now + (bOpen ? 150.f : 80.f) * (bAi ? 0.5f : 1.f);
	if (B == 4) { SpineUntil = Now + 7.f; }
	const int32 Seg = B == 0 ? HumanSeg::ForearmL : B == 1 ? HumanSeg::ForearmR : B == 2 ? HumanSeg::ShinL : B == 3 ? HumanSeg::ShinR : HumanSeg::Belly;
	const FVector At = B == 4 ? Segs[Seg]->Bounds.Origin : FMath::Lerp(Segs[Seg]->GetComponentLocation(), Segs[Seg + 1]->GetComponentLocation(), 0.45f);
	AntAudio::Everyone(this, B == 4 ? EAntSfx::SpineCrunch : bOpen ? EAntSfx::BoneSnap : EAntSfx::BoneCrack, At, 1.4f);
	Feel(EHumanFeel::HeadBang, bOpen ? 1.1f : 0.8f, At, Dir);
	if (B != 4)
	{
		const FTransform ST = Segs[Seg]->GetComponentTransform();
		const FVector Out = Segs[Seg]->GetForwardVector() * (B < 2 ? -1.f : 1.f);
		const FVector On = At + Out * 60.f * FigScale;
		MulticastWound((uint8)Seg, ST.InverseTransformPosition(On), ST.InverseTransformVectorNoScale(-Out), bOpen ? 0 : 1, (bOpen ? 230.f : 330.f) * FigScale, FVector::UpVector);
		if (bOpen) { MulticastBlood(On, Out, 14); StartBleed(6.f, Seg); }
	}
	if (B < 2 && (bOpen || HeldKg > 2.f)) { ReleaseGrip(B, FVector::ZeroVector); AntWeapons::Drop(this, TEXT("сломал руку"), B); }
	OnRep_Broken();
	ForceNetUpdate();
	if (!bManDead && !bKnockedOut)
	{
	Beats.Reset();
	SetMood(EHumanMood::Pain, bOpen || B == 4 ? 5.f : 3.f, true);
	Health = FMath::Max(1.f, Health - (B == 4 ? 0.10f : bOpen ? 0.07f : 0.04f) * MaxHealth);
	}
	UE_LOG(LogTemp, Display, TEXT("ANTBONE %s breaks his %s%s"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), BoneName[B], bOpen ? TEXT(", open") : TEXT(""));
	if (!IsDown() && (B >= 2)) { StartRag(Dir.GetSafeNormal2D() * 700.f, B == 4 ? 3.f : 1.2f, 3, TEXT("кость")); }
}

void AHumanCharacter::TickBones()
{
	if (!HasAuthority() || bManDead) { return; }
	if (!IsPlayerControlled() && Fig == HumanFig::Grandma && Act.Kind == HumanAct::Rag && (bKnockedOut || CantStand()))
	{
		// hurt too badly to stand: she drags herself away from him, stops, goes on
		FVector Away = FVector::ZeroVector;
		for (TActorIterator<AHumanCharacter> It(GetWorld()); It; ++It) { if (It->Fig == HumanFig::Dad && !It->IsDown() && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 6500.f) { Away = (GetActorLocation() - It->GetActorLocation()).GetSafeNormal2D(); } }
		RagInput = FMath::Frac(GetWorld()->GetTimeSeconds() * 0.11f) < 0.6f ? Away * 0.55f : FVector::ZeroVector;
	}
	for (float& Bh : BoneHurt) { Bh = FMath::Max(0.f, Bh - 7.f * GetWorld()->GetDeltaSeconds()); }
	if (Broken == 0) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (DevInputUntil > Now && CantStand() && FMath::Fmod(Now, 0.5f) < GetWorld()->GetDeltaSeconds()) { UE_LOG(LogTemp, Display, TEXT("ANTBONE down: pelvis %s v %.0f, chest z %.0f"), *Rig.Rag.X[FHumanRag::Pel].ToCompactString(), Rig.Rag.V[FHumanRag::Pel].Size(), Rig.Rag.X[FHumanRag::Chs].Z); }
	for (int32 B = 0; B < 5; ++B)
	{
		if (IsBroken(B) && Now > BoneMend[B])
		{
			Broken &= ~(uint8)(1 << B); OpenBreak &= ~(uint8)(1 << B); BoneHurt[B] = 0.f;
			OnRep_Broken();
			UE_LOG(LogTemp, Display, TEXT("ANTBONE the %s has mended"), BoneName[B]);
		}
	}
}

/** Every machine: the bone that is out. */
void AHumanCharacter::OnRep_Broken()
{
	if (GetNetMode() == NM_DedicatedServer || !bNewBody) { return; }
	for (int32 B = 0; B < 4; ++B)
	{
		const bool bShow = IsOpenBreak(B) && !((LostLimbs >> B) & 1) && HumanGore::Level() > 0;
		if (!bShow)
		{
			if (BoneOut[B]) { BoneOut[B]->DestroyComponent(); BoneOut[B] = nullptr; }
			continue;
		}
		if (BoneOut[B]) { continue; }
		const int32 Seg = B == 0 ? HumanSeg::ForearmL : B == 1 ? HumanSeg::ForearmR : B == 2 ? HumanSeg::ShinL : HumanSeg::ShinR;
		const FVector A = Segs[Seg]->GetComponentLocation(), E = Segs[Seg + 1]->GetComponentLocation();
		const FVector Along = (E - A).GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector), Out = Segs[Seg]->GetForwardVector() * (B < 2 ? -1.f : 1.f);
		const FVector Dir = (Out * 0.8f + Along * 0.6f).GetSafeNormal();
		const float Th = (B < 2 ? 34.f : 46.f) * FigScale, Ln = (B < 2 ? 190.f : 250.f) * FigScale;
		UStaticMeshComponent* C = AntKit::AddPart(this, GetRootComponent(), EAntShape::Cylinder, FVector::ZeroVector, FVector(Th, Th, Ln) / 100.f, FLinearColor(0.72f, 0.62f, 0.46f), FRotator::ZeroRotator, false, false);
		if (!C) { continue; }
		C->SetWorldLocationAndRotation(FMath::Lerp(A, E, 0.45f) + Dir * Ln * 0.42f, FRotationMatrix::MakeFromZ(Dir).ToQuat());
		C->AttachToComponent(Segs[Seg], FAttachmentTransformRules::KeepWorldTransform);
		C->SetCastShadow(true);
		C->ComponentTags.Add(TEXT("AntsOnly"));
		BoneOut[B] = C;
	}
}
