// v15.5: wounds, blood, limbs that come off, and death - of the Dad and of grandma. (The kid is out of all this.)
// The server counts the damage per place; every machine draws the marks. Wounds are decals on the body (the game's own stain material),
// a lost limb is shrunk to nothing on the body's skin and flies off as a piece of its own.
#include "HumanGore.h"
#include "HumanCarve.h"
#include "HumanWeight.h"
#include "HumanCharacter.h"
#include "HumanBody.h"
#include "AntGibs.h"
#include "AntTypes.h"
#include "AntFx.h"
#include "AntAudio.h"
#include "AntWeapon.h"
#include "AntVersus.h"
#include "AntCharacter.h"
#include "AntKitchenGameMode.h"
#include "AntPlayerController.h"
#include "AntRun.h"
#include "KitchenArt.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const FLinearColor BloodThick(0.16f, 0.004f, 0.004f), BloodThin(0.36f, 0.012f, 0.010f);

	UMaterialInterface* StainMat()
	{
		static TWeakObjectPtr<UMaterialInterface> M;
		if (!M.IsValid())
		{
			UMaterialInterface* L = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mess/M_MessStain.M_MessStain"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (L) { L->AddToRoot(); M = L; }
			else { static bool bSaid = false; if (!bSaid) { bSaid = true; UE_LOG(LogTemp, Warning, TEXT("ANTGORE no stain material")); } }
		}
		return M.Get();
	}
	/** Kind: 0 a bite, 1 a bruise, 2 torn open, 3 a pool. */
	UMaterialInstanceDynamic* StainOf(UObject* Outer, uint8 Kind, int32 Seed)
	{
		UMaterialInterface* Base = StainMat();
		if (!Base) { return nullptr; }
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
		const bool bBruise = Kind == 1;
		M->SetScalarParameterValue(TEXT("Seed"), (Seed & 0xFF) / 255.f * 13.7f);
		M->SetScalarParameterValue(TEXT("Shape"), Kind == 2 || Kind == 0 ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("Asp"), 1.f);
		M->SetScalarParameterValue(TEXT("Edge"), bBruise ? 0.5f : 0.09f);
		M->SetScalarParameterValue(TEXT("Spike"), Kind == 2 ? 0.8f : 0.25f);
		M->SetVectorParameterValue(TEXT("Color"), bBruise ? FLinearColor(0.10f, 0.025f, 0.11f) : BloodThick);
		M->SetVectorParameterValue(TEXT("Color2"), bBruise ? FLinearColor(0.22f, 0.10f, 0.07f) : BloodThin);
		M->SetVectorParameterValue(TEXT("Par"), FLinearColor(bBruise ? 0.f : 0.04f, bBruise ? 1.f : 0.1f, 0.f, 1.f));
		M->SetVectorParameterValue(TEXT("Opac"), bBruise ? FLinearColor(0.42f, 0.10f, 0.f, 0.f) : FLinearColor(0.97f, 0.8f, 0.f, 0.f));
		M->SetVectorParameterValue(TEXT("Rough"), bBruise ? FLinearColor(0.5f, 0.5f, 0.f, 0.f) : FLinearColor(0.12f, 0.4f, 0.1f, 0.f));
		return M;
	}
	TArray<TWeakObjectPtr<UDecalComponent>>& Splats() { static TArray<TWeakObjectPtr<UDecalComponent>> A; return A; }

	/** Where a limb is cut and where it ends, in the standing body (body frame, uu, before the figure's scale). */
	void LimbLine(int32 Limb, uint8 Fig, FVector& Joint, FVector& End)
	{
		using namespace HumanSeg;
		const TConstArrayView<FHumanSegDef> D = HumanBody::Segs(Fig);
		switch (Limb)
		{
		case HumanGore::ArmL: Joint = D[ForearmL].Joint; End = D[FingersL].Joint - FVector(0.f, 0.f, 150.f); break;
		case HumanGore::ArmR: Joint = D[ForearmR].Joint; End = D[FingersR].Joint - FVector(0.f, 0.f, 150.f); break;
		case HumanGore::LegL: Joint = D[ShinL].Joint; End = D[FootL].Joint - FVector(0.f, 0.f, 100.f); break;
		case HumanGore::LegR: Joint = D[ShinR].Joint; End = D[FootR].Joint - FVector(0.f, 0.f, 100.f); break;
		default: Joint = D[Neck].Joint + FVector(0.f, 0.f, 40.f); End = D[Head].Joint + FVector(0.f, 0.f, 560.f); break;
		}
	}
	const TCHAR* LimbName(int32 L)
	{
		static const TCHAR* N[] = { TEXT("левую руку"), TEXT("правую руку"), TEXT("левую ногу"), TEXT("правую ногу"), TEXT("голову") };
		return N[FMath::Clamp(L, 0, 4)];
	}
}

int32& HumanGore::Level()
{
	static int32 L = -1;
	if (L < 0) { L = 2; FParse::Value(FCommandLine::Get(), TEXT("AntGore="), L); L = FMath::Clamp(L, 0, 2); }
	return L;
}

int32 HumanGore::LimbOf(int32 Seg)
{
	using namespace HumanSeg;
	for (int32 l = 0; l < NumLimbs; ++l) { int32 A, B; SegsOf(l, A, B); if (Seg >= A && Seg < B) { return l; } }
	return -1;
}

void HumanGore::SegsOf(int32 Limb, int32& First, int32& End)
{
	using namespace HumanSeg;
	switch (Limb)
	{
	case ArmL: First = ForearmL; End = FingersL + 1; break;
	case ArmR: First = ForearmR; End = FingersR + 1; break;
	case LegL: First = ShinL; End = FootL + 1; break;
	case LegR: First = ShinR; End = FootR + 1; break;
	default: First = Head; End = Head + 1; break;
	}
}

void HumanGore::Splat(const UObject* Ctx, const FVector& At, const FVector& Normal, float Size, float Life, bool bPool)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	if (!W || W->GetNetMode() == NM_DedicatedServer || Level() < 1) { return; }
	UMaterialInstanceDynamic* M = StainOf(W, bPool ? 3 : 2, FMath::Rand());
	if (!M) { return; }
	const FVector N = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FRotator R = FRotationMatrix::MakeFromXY(-N, FMath::VRand()).Rotator();
	if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(W, M, FVector(22.f, Size * 0.5f, Size * 0.5f), At, R, Life))
	{
		D->SetFadeScreenSize(0.002f);
		TArray<TWeakObjectPtr<UDecalComponent>>& A = Splats();
		A.Add(D);
		while (A.Num() > 110) { if (A[0].IsValid()) { A[0]->DestroyComponent(); } A.RemoveAt(0); }
	}
}

// ---------------------------------------------------------------------------------------------
// The skin
// ---------------------------------------------------------------------------------------------

void UHumanSkinComponent::RefreshBoneTransforms(FActorComponentTickFunction* TickFunction)
{
	if (!GetSkinnedAsset() || GetNumComponentSpaceTransforms() == 0) { return; }
	if (Comp.Num() != GetNumComponentSpaceTransforms()) { Super::RefreshBoneTransforms(TickFunction); return; }
	GetEditableComponentSpaceTransforms() = Comp;
	bNeedToFlipSpaceBaseBuffers = true;
	FinalizeBoneTransform();
	UpdateChildTransforms();
	UpdateBounds();
	MarkRenderTransformDirty();
	MarkRenderDynamicDataDirty();
}

// ---------------------------------------------------------------------------------------------
// A limb on its own
// ---------------------------------------------------------------------------------------------

AHumanGib::AHumanGib()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetCullDistanceSquared(1.0e9f);
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	Body->InitCapsuleSize(90.f, 400.f);
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetCanEverAffectNavigation(false);
	RootComponent = Body;
}

void AHumanGib::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHumanGib, Limb);
	DOREPLIFETIME(AHumanGib, Fig);
	DOREPLIFETIME(AHumanGib, bSkin);
}

void AHumanGib::BeginPlay() { Super::BeginPlay(); if (Limb != 255) { Build(); } }
void AHumanGib::OnRep_What() { Build(); }

void AHumanGib::Setup(uint8 InLimb, uint8 InFig, bool bInSkin)
{
	Limb = InLimb; Fig = InFig; bSkin = bInSkin;
	Build();
	Body->SetSimulatePhysics(true);
	Body->SetMassOverrideInKg(NAME_None, Limb == HumanGore::HeadOff ? 5.f : Limb >= HumanGore::LegL ? 5.f : 2.5f, true);
	Body->SetLinearDamping(0.1f);
	Body->SetAngularDamping(0.8f);
	Body->SetUseCCD(true);
}

void AHumanGib::Build()
{
	if (bBuilt || Limb == 255) { return; }
	bBuilt = true;
	const FVector Hf = HumanGore::BuildPart(this, Body, Limb, Fig, bSkin);
	Body->SetCapsuleSize((float)Hf.X, (float)Hf.Z);
}

FVector HumanGore::BuildPart(AActor* Owner, USceneComponent* Parent, uint8 Limb, uint8 Fig, bool bSkin)
{
	FVector J, E;
	LimbLine(Limb, Fig, J, E);
	const float FK = HumanBody::Style(Fig).Scale;
	const float Len = (float)FVector::Dist(J, E) * FK;
	const float Rad = (Limb == HeadOff ? 215.f : Limb >= LegL ? 105.f : 80.f) * FK;
	const FVector Half(Rad, Rad, FMath::Max(Rad, Len * 0.5f));
	if (Owner->GetNetMode() == NM_DedicatedServer) { return Half; }
	// Parent's Z runs from the end back to the cut; the pieces hang about its middle
	const FVector Mid = (J + E) * 0.5f;
	const FQuat Q = FQuat::FindBetweenVectors((J - E).GetSafeNormal(), FVector::UpVector);
	const TConstArrayView<FHumanSegDef> D = HumanBody::Segs(Fig);
	int32 A, B;
	SegsOf(Limb, A, B);
	for (int32 i = A; i < B; ++i)
	{
		const bool bFoot = i == HumanSeg::FootL || i == HumanSeg::FootR;
		if (bSkin && !bFoot) { continue; }   // (the MetaHuman's skin below; his slippers are the old mesh)
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(HumanBody::Mesh(i, Fig));
		HumanBody::ApplyLook(C, Fig);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetRelativeTransform(FTransform(Q, Q.RotateVector(D[i].Joint - Mid) * FK, FVector(HumanBody::Scale * FK)));
		C->ComponentTags.Add(TEXT("Part"));
		C->RegisterComponent();
	}
	if (bSkin) { AHumanCharacter::BuildMetaLimb(Owner, Parent, Limb, Fig, Q, Mid); }
	// the cut: meat, and the bone in it
	const float Cut = (Limb == HeadOff ? 165.f : Limb >= LegL ? 165.f : 118.f) * FK;
	const FVector At = Q.RotateVector(J - Mid) * FK;
	if (UStaticMeshComponent* M = AntKit::AddPart(Owner, Parent, EAntShape::Sphere, At, FVector(Cut, Cut, Cut * 0.20f) / 100.f, FLinearColor(0.10f, 0.006f, 0.005f), FRotator::ZeroRotator, false, false)) { M->SetCastShadow(true); }
	if (UStaticMeshComponent* M = AntKit::AddPart(Owner, Parent, EAntShape::Cylinder, At + FVector(Cut * 0.05f, 0.f, Cut * 0.08f), FVector(Cut * 0.20f, Cut * 0.20f, Cut * 0.16f) / 100.f, FLinearColor(0.78f, 0.70f, 0.55f), FRotator(7.f, 0.f, 4.f), false, false)) { M->SetCastShadow(true); }
	if (UMaterialInstanceDynamic* WM = HumanGore::WoundMat(Owner, 0))
	{
		// torn meat over the cut and the skin round it
		UDecalComponent* Dc = NewObject<UDecalComponent>(Owner);
		Dc->SetupAttachment(Parent);
		Dc->SetDecalMaterial(WM);
		Dc->DecalSize = FVector(Cut * 0.55f, Cut * 0.80f, Cut * 0.80f);
		Dc->SetRelativeLocationAndRotation(At, FRotator(-90.f, 0.f, 0.f));
		Dc->SetFadeScreenSize(0.0015f);
		Dc->RegisterComponent();
	}
	return Half;
}

void AHumanGib::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasAuthority() && Body->IsSimulatingPhysics())
	{
		Body->AddForce(FVector(0.f, 0.f, -7000.f), NAME_None, true);   // (the engine's gravity is a moon's at this scale)
		if (GetActorLocation().Z < -3000.f) { Destroy(); return; }
	}
	// it bleeds for a while
	if (GetNetMode() != NM_DedicatedServer && Drips < 26.f)
	{
		NextDrip -= Dt;
		if (NextDrip <= 0.f)
		{
			NextDrip = 0.22f;
			Drips += 1.f;
			const FVector P = Body->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, Body->GetUnscaledCapsuleHalfHeight()));
			FHitResult H;
			FCollisionQueryParams QP(SCENE_QUERY_STAT(GibDrip), false, this);
			if (GetWorld()->LineTraceSingleByObjectType(H, P, P - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), QP))
			{
				HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, FMath::FRandRange(70.f, 210.f));
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Being hurt (server)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::HurtAt(const FVector& At, const FVector& Dir, float Damage, uint8 Kind, AController* By)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || Damage <= 0.f || !bNewBody) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Kind == 1 || Kind == 3)
	{
		// v15.18: the blow is remembered: if he goes down, he goes the way it sent him; if he lies, it moves what it met
		BlowAt = At; BlowDir = Dir.GetSafeNormal(); BlowTime = Now; BlowHard = FMath::GetMappedRangeValueClamped(FVector2D(20.f, 400.f), FVector2D(700.f, 3600.f), Damage) * (Kind == 3 ? 0.45f : 1.f);
		if (Bodies) { Bodies->Push(At, BlowDir * BlowHard * 0.8f); }
	}
	if (Fig == HumanFig::Grandma && MaxHealth > 2000.f) { MaxHealth = 1300.f; Health = FMath::Min(Health, MaxHealth); }
	int32 Seg = HumanSeg::Chest;
	float Best = 1.e12f;
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		const int32 L = HumanGore::LimbOf(i);
		if (L >= 0 && ((LostLimbs >> L) & 1)) { continue; }
		const float D = (float)Segs[i]->Bounds.GetBox().ComputeSquaredDistanceToPoint(At) + 0.02f * (float)FVector::DistSquared(Segs[i]->Bounds.Origin, At);
		if (D < Best) { Best = D; Seg = i; }
	}
	const float Zone = Seg == HumanSeg::Neck ? 2.5f : Seg == HumanSeg::Head ? 2.2f : (Seg == HumanSeg::HandL || Seg == HumanSeg::HandR || Seg == HumanSeg::FootL || Seg == HumanSeg::FootR) ? 0.65f : 1.f;
	const float D = Damage * Zone;
	if (Kind == 0 && !bManDead) { BiteSpecials(Seg, At, Damage); }
	// the mark it leaves
	const bool bBig = Damage >= 60.f;
	if (HumanGore::Level() > 0 && Kind != 4 && Now >= NextWound)
	{
		NextWound = Now + (bBig ? 0.05f : 0.22f);
		const FTransform ST = Segs[Seg]->GetComponentTransform();
		FVector On = Segs[Seg]->Bounds.GetBox().GetClosestPointTo(At);
		const FVector In = (Segs[Seg]->Bounds.Origin - On).GetSafeNormal(UE_SMALL_NUMBER, Dir.GetSafeNormal());
		On += In * 25.f;
		const float Size = Kind == 0 ? FMath::GetMappedRangeValueClamped(FVector2D(5.f, 80.f), FVector2D(75.f, 230.f), Damage) : FMath::GetMappedRangeValueClamped(FVector2D(40.f, 500.f), FVector2D(210.f, 480.f), Damage) * (Seg == HumanSeg::Head ? 0.7f : 1.f);
		MulticastWound((uint8)Seg, ST.InverseTransformPosition(On), ST.InverseTransformVectorNoScale(In), Kind, Size * FigScale, ST.InverseTransformVectorNoScale(Kind == 3 || Kind == 2 ? CutAlong : FVector::UpVector));
		if (Kind == 1 && Damage > 70.f) { MulticastWound((uint8)Seg, ST.InverseTransformPosition(On + FMath::VRand() * 60.f), ST.InverseTransformVectorNoScale(In), 0, Size * 0.7f * FigScale, FVector::UpVector); }
		if (bBig || FMath::FRand() < 0.25f) { MulticastBlood(On, (Kind == 0 ? -In : Dir.GetSafeNormal() * 0.6f - In * 0.6f), (uint8)FMath::Clamp(Damage / 16.f, 2.f, 26.f)); }
	}
	// bitten or beaten long enough in one place, it comes off
	const int32 Limb = HumanGore::LimbOf(Seg);
	if (Limb >= 0 && HumanGore::Level() >= 2)
	{
		LimbHurt[Limb] += Damage * (Kind == 4 ? 0.f : Kind == 1 ? 0.7f : 1.f);
		const float Holds = (Limb == HumanGore::HeadOff ? 900.f : Limb >= HumanGore::LegL ? 800.f : 620.f) * (Fig == HumanFig::Grandma ? 0.65f : 1.f) * (bManDead ? 0.5f : 1.f);
		if (LimbHurt[Limb] > Holds && (Limb != HumanGore::HeadOff || bManDead || bKnockedOut)) { Sever(Limb, Dir, By); if (bManDead) { return; } }
	}
	if (Kind == 1) { BoneBlow(Seg, Damage, Dir); }   // (HumanBones.cpp)
	if (bManDead) { return; }
	LastHurtTime = Now;
	if (bBig && Fig == HumanFig::Dad) { AntAudio::Everyone(this, EAntSfx::HurtGrunt, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.f); }
	// ankles bitten on the run: over he goes
	if (Kind == 0 && !IsDown() && GetVelocity().Size2D() > 800.f && At.Z < FeetZ() + 700.f && FMath::FRand() < FMath::Min(0.25f, Damage * 0.012f))
	{
		StartRag(GetVelocity().GetSafeNormal2D() * GetVelocity().Size2D() * 1.1f + FVector(0.f, 0.f, 500.f), 0.8f, 0, TEXT("подкусили на бегу"));
	}
	if (bKnockedOut)
	{
		// out cold, and they go on
		FinishHurt += D;
		if (FinishHurt > 480.f) { Die(By, TEXT("добили")); }
		return;
	}
	Health = FMath::Max(0.f, Health - D);
	if (Health <= 0.f)
	{
		if (KoCount >= 1 || D > 650.f) { Die(By, TEXT("убили")); }
		else { KnockOut(By); }
	}
}

void AHumanCharacter::Sever(int32 Limb, const FVector& Dir, AController* By)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || Limb < 0 || Limb >= HumanGore::NumLimbs || ((LostLimbs >> Limb) & 1) || HumanGore::Level() < 2) { return; }
	int32 A, B;
	HumanGore::SegsOf(Limb, A, B);
	const FVector Joint = Segs[A]->GetComponentLocation();
	const FVector End = Limb == HumanGore::HeadOff ? Joint + Segs[A]->GetUpVector() * 560.f * FigScale : Segs[B - 1]->GetComponentLocation() - Segs[B - 1]->GetUpVector() * 100.f * FigScale;
	const FTransform T(FRotationMatrix::MakeFromZX((Joint - End).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Segs[A]->GetForwardVector()).ToQuat(), (Joint + End) * 0.5f);
	if (CarveReady())
	{
		// v15.17: through the flesh, a little below the joint
		static const uint8 Rg[] = { HumanCarve::FArmL, HumanCarve::FArmR, HumanCarve::ShinL, HumanCarve::ShinR, HumanCarve::HeadNeck };
		const FVector Way = (Limb == HumanGore::HeadOff ? Segs[HumanSeg::Neck]->GetUpVector() : (End - Joint).GetSafeNormal());
		const FVector At = Limb == HumanGore::HeadOff ? Segs[HumanSeg::Neck]->GetComponentLocation() + Way * 95.f * FigScale : Joint + Way * 75.f * FigScale;
		if (CarveAt(Rg[Limb], At, (Way + FMath::VRand() * 0.12f).GetSafeNormal(), Dir, By)) { return; }
	}
	const FVector Fly = (Dir.GetSafeNormal() * 1500.f + FMath::VRand() * 600.f + FVector(0.f, 0.f, 1500.f));
	LostLimbs |= 1 << Limb;
	LimbHurt[Limb] = 0.f;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	static const bool bOldGib = FParse::Param(FCommandLine::Get(), TEXT("AntOldGib"));
	if (!bOldGib) { HumanGore::SpawnPart(GetWorld(), Limb, Fig, MetaBody != nullptr, T, Fly + GetVelocity()); }   // v15.8: food like the rest (HumanFlesh.cpp)
	else if (AHumanGib* G = GetWorld()->SpawnActor<AHumanGib>(AHumanGib::StaticClass(), T, SP))
	{
		G->Setup((uint8)Limb, Fig, MetaBody != nullptr);
		G->Body->SetPhysicsLinearVelocity(Fly + GetVelocity());
		G->Body->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 500.f);
	}
	if (Limb < 2) { ReleaseGrip(Limb, FVector::ZeroVector); }
	if (Limb == HumanGore::ArmR) { AntWeapons::Drop(this, TEXT("оторвало руку"), 1); SetSpraying(false); }
	if (Limb == HumanGore::ArmL) { AntWeapons::Drop(this, TEXT("оторвало руку"), 0); }
	OnRep_LostLimbs();
	OnRep_Broken();
	ForceNetUpdate();
	MulticastBlood(Joint, (Joint - GetActorLocation()).GetSafeNormal2D() + FVector(0.f, 0.f, 0.6f), 40);
	AntAudio::Everyone(this, EAntSfx::RipOff, Joint, 1.6f);
	AntAudio::Everyone(this, EAntSfx::HumanRoar, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.2f);
	if (AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>())
	{
		GM->Broadcast(FString::Printf(TEXT("%s оторвало %s!"), Fig == HumanFig::Dad ? TEXT("ЧЕЛОВЕКУ") : TEXT("БАБУШКЕ"), LimbName(Limb)), FLinearColor(1.f, 0.2f, 0.15f));
	}
	UE_LOG(LogTemp, Display, TEXT("ANTGORE %s loses limb %d at %s"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), Limb, *Joint.ToCompactString());
	if (bManDead) { return; }
	if (Limb == HumanGore::HeadOff) { Die(By, TEXT("обезглавили")); return; }
	StartRag(Dir.GetSafeNormal2D() * 900.f, 1.8f, 3, TEXT("оторвало конечность"));
	Health = FMath::Max(1.f, Health - 0.2f * MaxHealth);
	StartBleed(18.f, A - 1);
}

void AHumanCharacter::Die(AController* By, const TCHAR* Why)
{
	if (!HasAuthority() || bManDead || Fig == HumanFig::Kid) { return; }
	StartRag(GetVelocity() * 0.8f + GetActorForwardVector() * 300.f, 1.f, 3, Why);
	bManDead = true;
	bKnockedOut = true;
	Health = 0.f;
	KnockoutEnd = 1.e9f;
	RagMin = 1.e9f;
	OnRep_KnockedOut();
	const bool bDad = Fig == HumanFig::Dad;
	AntAudio::Everyone(this, EAntSfx::HumanRoar, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.3f);
	MulticastBlood(Segs[HumanSeg::Chest]->GetComponentLocation(), FVector::UpVector, 26);
	UE_LOG(LogTemp, Display, TEXT("ANTGORE %s is dead (%s, by %s)"), bDad ? TEXT("dad") : TEXT("gran"), Why, *GetNameSafe(By));
	AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>();
	if (!GM) { return; }
	const bool bAnt = By && Cast<AAntCharacter>(By->GetPawn());
	const FString Who = By && By->PlayerState ? FString::Printf(TEXT(" Последним был %s."), *By->PlayerState->GetPlayerName()) : FString();
	GM->Broadcast(bDad ? (bAnt ? TEXT("ЧЕЛОВЕК МЁРТВ. Муравьи убили великана!") : TEXT("ЧЕЛОВЕК МЁРТВ. Несчастный случай на кухне.")) + Who : TEXT("БАБУШКА МЕРТВА.") + Who, FLinearColor(1.f, 0.15f, 0.1f));
	if (bDad || bAnt) { GM->AddScore(0, bDad ? 400 : 150); }
	if (!bDad) { return; }
	GM->SetHumanGoal(AntHumanGoal::Stunned, TEXT("мёртв"), GetActorLocation());
	if (AAntVersus* V = AAntVersus::Get(GetWorld()); V && V->bActive && V->Winner == 0)
	{
		V->Winner = 1; V->bWasRaid = false;
		GM->Broadcast(TEXT("МУРАВЬИ ПОБЕДИЛИ: Человека больше нет"), FLinearColor(1.f, 0.85f, 0.3f));
	}
	if (AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()))
	{
		// whoever played him watches his own end for a moment, then he is an ant again
		TWeakObjectPtr<AAntPlayerController> WPC(PC);
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, WPC, GM]()
		{
			if (bManDead && WPC.IsValid() && WPC->GetPawn() == this) { GM->ToggleHuman(WPC.Get()); }
		}), 7.f, false);
	}
}

void AHumanCharacter::Revive()
{
	FleshNet = FHumanFlesh();
	bManDead = false; KoCount = 0; FinishHurt = 0.f; RagMin = 0.f; Bleed = 0.f; NeckHurt = 0.f; bWild = false;
	for (float& L : LimbHurt) { L = 0.f; }
	LostLimbs = 0;
	Broken = 0; OpenBreak = 0; for (float& Bh : BoneHurt) { Bh = 0.f; }
	OnRep_Broken();
	Health = MaxHealth;
	OnRep_LostLimbs();
	MulticastClean();
}

// ---------------------------------------------------------------------------------------------
// What everybody sees
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::MulticastWound_Implementation(uint8 Seg, FVector_NetQuantize100 Local, FVector_NetQuantizeNormal In, uint8 Kind, float Size, FVector_NetQuantizeNormal Along)
{
	if (GetNetMode() == NM_DedicatedServer || HumanGore::Level() < 1 || !Segs.IsValidIndex(Seg)) { return; }
	UMaterialInstanceDynamic* M = (Kind == 1 || Kind == 5) ? nullptr : HumanGore::WoundMat(this, Kind == 3 ? 1 : 0);
	const bool bDeep = M != nullptr;
	if (!M) { M = StainOf(this, (Kind == 3 || Kind == 5) ? 2 : Kind, FMath::Rand()); }   // 5: somebody else's blood on him
	if (!M) { return; }
	UDecalComponent* D = NewObject<UDecalComponent>(this);
	D->SetupAttachment(Segs[Seg]);
	D->SetAbsolute(false, false, true);
	D->SetDecalMaterial(M);
	// deep enough to meet the skin (the MetaHuman is thicker than the segments under him), not so deep that it comes out the other side
	const float Deep = Seg <= HumanSeg::Chest ? 340.f : (Seg == HumanSeg::Head || Seg == HumanSeg::Neck) ? 210.f : (Seg == HumanSeg::ThighL || Seg == HumanSeg::ThighR) ? 190.f : 110.f;
	D->DecalSize = FVector(Deep * FigScale, Size * 0.5f, Size * 0.5f);
	D->SetFadeScreenSize(0.0015f);
	D->SetRelativeLocationAndRotation(FVector(Local), Kind == 3 ? FRotationMatrix::MakeFromXZ(FVector(In), FVector(Along)).Rotator() : FRotationMatrix::MakeFromXY(FVector(In), FMath::VRand()).Rotator());
	if (Kind == 3 && bDeep) { D->DecalSize = FVector(Deep * FigScale, Size * 0.30f, Size * 0.72f); }
	D->SetWorldScale3D(FVector::OneVector);
	D->SortOrder = Kind == 1 ? 1 : 2;
	D->RegisterComponent();
	Wounds.Add(D);
	if (bDeep && Size > 90.f * FigScale && FMath::FRand() < 0.7f)
	{
		// it runs down from there
		const FTransform ST = Segs[Seg]->GetComponentTransform();
		const FVector Dn = ST.InverseTransformVectorNoScale(FVector::DownVector);
		const FVector InL = FVector(In);
		const FVector Run = (Dn - InL * FVector::DotProduct(Dn, InL)).GetSafeNormal();
		UMaterialInstanceDynamic* RM = Run.IsNearlyZero() ? nullptr : HumanGore::WoundMat(this, 2, 0.05f);
		if (RM)
		{
			const float Len = FMath::FRandRange(260.f, 620.f) * FigScale, Wd = FMath::Clamp(Size * 0.30f, 40.f, 95.f);
			UDecalComponent* RD = NewObject<UDecalComponent>(this);
			RD->SetupAttachment(Segs[Seg]);
			RD->SetAbsolute(false, false, true);
			RD->SetDecalMaterial(RM);
			RD->DecalSize = FVector(Deep * 1.25f * FigScale, Wd * 0.5f, Len * 0.5f);
			RD->SetFadeScreenSize(0.0015f);
			RD->SetRelativeLocationAndRotation(ST.InverseTransformPosition(ST.TransformPosition(FVector(Local)) + ST.TransformVectorNoScale(Run) * Len * 0.48f), FRotationMatrix::MakeFromXZ(InL, Run).Rotator());
			RD->SetWorldScale3D(FVector::OneVector);
			RD->SortOrder = 1;
			RD->RegisterComponent();
			Wounds.Add(RD);
			FRun R; R.Mid = RM; R.Start = GetWorld()->GetTimeSeconds(); R.Time = FMath::FRandRange(3.f, 8.f); Runs.Add(R);
		}
	}
	while (Wounds.Num() > 90) { if (Wounds[0]) { Wounds[0]->DestroyComponent(); } Wounds.RemoveAt(0); }
}

void AHumanCharacter::MulticastBlood_Implementation(FVector_NetQuantize At, FVector_NetQuantizeNormal Dir, uint8 Amount)
{
	if (GetNetMode() == NM_DedicatedServer || HumanGore::Level() < 1) { return; }
	const FVector D = FVector(Dir).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	if (AAntGibs* G = GetWorld()->SpawnActor<AAntGibs>(AAntGibs::StaticClass(), FTransform::Identity))
	{
		G->Life = 40.f; G->Fall = 7600.f; G->bStreak = true;
		for (int32 i = 0; i < Amount * 2; ++i)
		{
			const FVector V = (D * FMath::FRandRange(0.3f, 1.2f) + FMath::VRand() * 0.55f + FVector(0.f, 0.f, 0.35f)) * FMath::FRandRange(700.f, 1700.f + 60.f * Amount);
			G->AddGoo(FVector(At) + FMath::VRand() * 30.f, V, FMath::FRandRange(3.f, 7.f + Amount * 0.28f) * (FMath::FRand() < 0.12f ? 2.f : 1.f), FMath::Lerp(BloodThick, BloodThin, FMath::FRand()));
		}
	}
	// and it lands: on what is behind, and on the floor below
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanBlood), false, this);
	const FCollisionObjectQueryParams OQ(ECC_WorldStatic);
	const float S = 110.f + 20.f * Amount;
	for (int32 i = 0; i < 1 + Amount / 9; ++i)
	{
		const FVector To = FVector(At) + (D + FMath::VRand() * 0.45f) * 2600.f;
		if (GetWorld()->LineTraceSingleByObjectType(H, At, To, OQ, Q)) { HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, S * FMath::FRandRange(0.5f, 1.2f)); }
	}
	const FVector Off = FMath::VRand().GetSafeNormal2D() * 200.f;
	if (GetWorld()->LineTraceSingleByObjectType(H, FVector(At) + Off, FVector(At) + Off - FVector(0.f, 0.f, 4000.f), OQ, Q)) { HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, S * FMath::FRandRange(0.7f, 1.4f)); }
}

void AHumanCharacter::MulticastClean_Implementation()
{
	for (UDecalComponent* D : Wounds) { if (D) { D->DestroyComponent(); } }
	Wounds.Reset();
	Runs.Reset();
	CarveReset();
}

void AHumanCharacter::OnRep_LostLimbs()
{
	for (int32 l = 0; l < HumanGore::NumLimbs; ++l)
	{
		const bool bLost = (LostLimbs >> l) & 1, bWas = (ShownLost >> l) & 1;
		if (bLost == bWas) { continue; }
		int32 A, B;
		HumanGore::SegsOf(l, A, B);
		for (int32 i = A; i < B; ++i)
		{
			Segs[i]->SetVisibility(!bLost);
			Segs[i]->SetCollisionEnabled(bLost ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		}
		if (bLost && GetNetMode() != NM_DedicatedServer && !CarveMesh)
		{
			// the stump
			const int32 On = l == HumanGore::HeadOff ? (int32)HumanSeg::Neck : A - 1;
			const FVector At = l == HumanGore::HeadOff ? FVector(0.f, 0.f, 60.f) : FVector(0.f, 0.f, (float)(HumanBody::Segs(Fig)[A].Joint.Z - HumanBody::Segs(Fig)[A - 1].Joint.Z));
			const float Cut = l == HumanGore::HeadOff ? 190.f : l >= HumanGore::LegL ? 180.f : 130.f;
			const float K = 1.f / HumanBody::Scale;
			Stumps[l] = AntKit::AddPart(this, Segs[On], EAntShape::Sphere, At * K, FVector(Cut, Cut, Cut * 0.7f) * (K / 100.f), FLinearColor(0.20f, 0.006f, 0.006f), FRotator::ZeroRotator, false, false);
		}
		else if (!bLost && Stumps[l]) { Stumps[l]->DestroyComponent(); Stumps[l] = nullptr; }
	}
	ShownLost = LostLimbs;
	ShowMetaHead(!((LostLimbs >> HumanGore::HeadOff) & 1));
}

void AHumanCharacter::TickGore(float Dt)
{
	if (Fig == HumanFig::Kid || !bNewBody) { return; }
	TickFlesh(Dt);
	if (HasAuthority()) { for (float& L : LimbHurt) { L = FMath::Max(0.f, L - 7.f * Dt); } NeckHurt = FMath::Max(0.f, NeckHurt - 5.f * Dt); TickPlots(Dt); }
	if (GetNetMode() == NM_DedicatedServer || HumanGore::Level() < 1) { return; }
	const bool bBleeds = LostLimbs != 0 || bManDead || (Health < 0.35f * MaxHealth && Health > 0.f && Fig == HumanFig::Dad);
	if (!bBleeds) { PoolSize = 0.f; return; }
	BleedClock += Dt;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector From = LostLimbs ? Segs[(LostLimbs & 1) ? HumanSeg::ForearmL : (LostLimbs & 2) ? HumanSeg::ForearmR : (LostLimbs & 4) ? HumanSeg::ShinL : (LostLimbs & 8) ? HumanSeg::ShinR : HumanSeg::Head]->GetComponentLocation() : Segs[HumanSeg::Chest]->GetComponentLocation();
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanBleed), false, this);
	if (IsDown())
	{
		// he lies in it
		if (FVector::Dist2D(From, PoolAt) > 500.f) { PoolSize = 0.f; PoolAt = From; }
		if (PoolSize < (bManDead ? 1700.f : 800.f) && BleedClock > 0.7f)
		{
			BleedClock = 0.f;
			PoolSize += 170.f;
			if (GetWorld()->LineTraceSingleByObjectType(H, From + FVector(0.f, 0.f, 50.f), From - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) { HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, PoolSize, 300.f, true); }
		}
	}
	else if (BleedClock > (LostLimbs ? 0.2f : 0.7f) && FVector::Dist2D(From, PoolAt) > 160.f)
	{
		BleedClock = 0.f;
		PoolAt = From;
		if (GetWorld()->LineTraceSingleByObjectType(H, From, From - FVector(0.f, 0.f, 4000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) { HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, FMath::FRandRange(50.f, LostLimbs ? 240.f : 110.f), 150.f); }
	}
}
