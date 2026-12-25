// v15.8: flesh. Blades cut and stay in, what is cut off is food like the rest (it cooks, freezes, burns, gets carried), and a living body
// takes what everything else in the flat takes: water, fire, frost. The looks: /Game/Mess/M_FleshState laid over any body, /Game/Mess/M_Wound.
#include "HumanCharacter.h"
#include "HumanGore.h"
#include "HumanCarve.h"
#include "ProceduralMeshComponent.h"
#include "AntAudio.h"
#include "AntCharacter.h"
#include "AntFluidWorld.h"
#include "AntFood.h"
#include "AntFx.h"
#include "AntMatter.h"
#include "AntTypes.h"
#include "AntWeapon.h"
#include "AntWreck.h"
#include "KitchenLoot.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "EngineGlobals.h"
#include "Misc/DelayedAutoRegister.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// the engine's yellow warnings are not for players (-AntScreenMsg brings them back)
	FDelayedAutoRegisterHelper GNoScreenMsg(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (!FParse::Param(FCommandLine::Get(), TEXT("AntScreenMsg"))) { GAreScreenMessagesEnabled = false; } });
	UMaterialInterface* FleshMat(const TCHAR* Name)
	{
		static TMap<FString, TWeakObjectPtr<UMaterialInterface>> M;
		TWeakObjectPtr<UMaterialInterface>& P = M.FindOrAdd(Name);
		if (!P.IsValid())
		{
			UMaterialInterface* L = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Mess/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (L) { L->AddToRoot(); P = L; }
			else { static bool b = false; if (!b) { b = true; UE_LOG(LogTemp, Warning, TEXT("ANTFLESH no material %s"), Name); } }
		}
		return P.Get();
	}
	AHumanWeapon* WeaponOf(const AHumanCharacter* H)
	{
		for (TActorIterator<AHumanWeapon> It(H->GetWorld()); It; ++It) { if (It->Holder == H) { return *It; } }
		return nullptr;
	}
}

UMaterialInstanceDynamic* HumanGore::WoundMat(UObject* Outer, uint8 Kind, float Grow)
{
	UMaterialInterface* B = FleshMat(TEXT("M_Wound"));
	if (!B) { return nullptr; }
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(B, Outer);
	M->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 40.f));
	M->SetScalarParameterValue(TEXT("Kind"), (float)Kind);
	M->SetScalarParameterValue(TEXT("Grow"), Grow);
	return M;
}

void HumanGore::Overlay(UMeshComponent* C, TObjectPtr<UMaterialInstanceDynamic>& Mid, float Wet, float Char, float Frost, float Cook, float Blood)
{
	if (!C) { return; }
	if (UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(C))
	{
		const bool bShow = FMath::Max3(Wet, Char, FMath::Max3(Frost, Cook, Blood)) >= 0.02f;
		if (bShow && !Mid) { if (UMaterialInterface* B = FleshMat(TEXT("M_FleshState"))) { Mid = UMaterialInstanceDynamic::Create(B, C->GetOwner()); } }
		if (Mid) { Mid->SetScalarParameterValue(TEXT("Wet"), Wet); Mid->SetScalarParameterValue(TEXT("Char"), Char); Mid->SetScalarParameterValue(TEXT("Frost"), Frost); Mid->SetScalarParameterValue(TEXT("Cook"), Cook); Mid->SetScalarParameterValue(TEXT("Blood"), Blood); }
		HumanCarve::State(Pm, Mid, bShow);
		return;
	}
	if (FMath::Max3(Wet, Char, FMath::Max3(Frost, Cook, Blood)) < 0.02f)
	{
		if (C->GetOverlayMaterial()) { C->SetOverlayMaterial(nullptr); }
		return;
	}
	if (!Mid) { if (UMaterialInterface* B = FleshMat(TEXT("M_FleshState"))) { Mid = UMaterialInstanceDynamic::Create(B, C->GetOwner()); } }
	if (!Mid) { return; }
	Mid->SetScalarParameterValue(TEXT("Wet"), Wet); Mid->SetScalarParameterValue(TEXT("Char"), Char); Mid->SetScalarParameterValue(TEXT("Frost"), Frost);
	Mid->SetScalarParameterValue(TEXT("Cook"), Cook); Mid->SetScalarParameterValue(TEXT("Blood"), Blood);
	if (C->GetOverlayMaterial() != Mid) { C->SetOverlayMaterial(Mid); }
}

// ---------------------------------------------------------------------------------------------
// What is cut off is food
// ---------------------------------------------------------------------------------------------

AKitchenLoot* HumanGore::SpawnPart(UWorld* W, int32 Limb, uint8 Fig, bool bSkin, const FTransform& T, const FVector& Vel)
{
	static const TCHAR* Names[] = { TEXT("Рука"), TEXT("Рука"), TEXT("Нога"), TEXT("Нога"), TEXT("Голова") };
	FAntFoodDef D;
	D.Name = Names[FMath::Clamp(Limb, 0, 4)];
	D.Value = Limb == HeadOff ? 400 : Limb >= LegL ? 260 : 200;
	D.Weight = Limb == HeadOff ? 60 : Limb >= LegL ? 60 : 40;
	D.Color = FLinearColor(0.45f, 0.10f, 0.08f);
	D.Shape = EAntShape::Sphere;
	D.Scale = FVector(1.f);
	AKitchenLoot* L = W->SpawnActorDeferred<AKitchenLoot>(AKitchenLoot::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!L) { return nullptr; }
	L->InitFood(D);
	L->Part = (uint8)(1 + Limb); L->PartFig = Fig; L->bPartSkin = bSkin;
	L->FinishSpawning(T);
	if (UPrimitiveComponent* B = Cast<UPrimitiveComponent>(L->GetRootComponent()))
	{
		B->SetUseCCD(true);
		B->SetPhysicsLinearVelocity(Vel);
		B->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 500.f);
	}
	return L;
}

void AKitchenLoot::TickPart(float Dt)
{
	UPrimitiveComponent* B = Cast<UPrimitiveComponent>(GetRootComponent());
	if (!bPartBuilt) { RefreshVisual(); }   // (its shape came after it)
	if (HasAuthority() && B && B->IsSimulatingPhysics() && !IsCarried() && !bHeld) { B->AddForce(FVector(0.f, 0.f, -6000.f), NAME_None, true); }   // meat is heavy
	if (GetNetMode() == NM_DedicatedServer) { return; }
	const float Toast = FoodNet.Toast / 255.f, Burn = FoodNet.Burn / 255.f, Soak = FoodNet.Soak / 255.f, Frozen = FoodNet.Frozen / 255.f;
	const float Boiled = Soak > 0.3f ? Toast : Toast * 0.35f;
	TArray<UMeshComponent*> Ms;
	GetComponents(Ms);
	for (UMeshComponent* M : Ms) { if (M->ComponentHasTag(TEXT("Part"))) { HumanGore::Overlay(M, PartMid, Soak, FMath::Max(Soak > 0.3f ? 0.f : Toast * 0.3f, Burn > 0.01f ? 0.3f + 0.7f * Burn : 0.f), Frozen, Boiled, 0.f); } }
	// it drips for a while (not frozen, not boiled through)
	if (PartDrips < 26.f && Frozen < 0.4f && Boiled < 0.4f && HumanGore::Level() > 0)
	{
		PartNext -= Dt;
		if (PartNext <= 0.f)
		{
			PartNext = 0.22f; PartDrips += 1.f;
			const FVector P = GetActorTransform().TransformPosition(FVector(0.f, 0.f, PartHalf));
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(PartDrip), false, this);
			if (GetWorld()->LineTraceSingleByObjectType(H, P, P - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) { HumanGore::Splat(this, H.ImpactPoint, H.ImpactNormal, FMath::FRandRange(60.f, 190.f)); }
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Blades (server)
// ---------------------------------------------------------------------------------------------

/** The blade went from A0-B0 (grip, tip) to A1-B1 in Dt. True if it met flesh or food. */
bool AHumanCharacter::BladeHit(AHumanWeapon* Wp, const FVector& A0, const FVector& B0, const FVector& A1, const FVector& B1, float Dt)
{
	UWorld* W = GetWorld();
	const FVector V = (B1 - B0) / Dt - GetVelocity();
	const float Sp = (float)V.Size();
	const FVector D = V.GetSafeNormal(), Along = (B1 - A1).GetSafeNormal();
	const bool bSaw = Wp->Kind == AntWeapons::Saw, bCleaver = Wp->Kind == AntWeapons::Cleaver;
	const bool bStab = !bSaw && !bCleaver && FMath::Abs(FVector::DotProduct(D, Along)) > 0.62f;
	const float S = (bSaw ? 0.35f : FMath::Clamp(FMath::Square(Sp / 6500.f), 0.15f, 2.f) * (bCleaver ? 1.5f : 1.f)) * StrengthK;
	const float Cm = bSaw ? 3.4f * FMath::Clamp(Sp / 2600.f, 0.4f, 1.7f) : bCleaver ? 11.f * S : (Wp->Kind == AntWeapons::Knife && !bStab) ? 5.f * S : 0.f;
	// a saw goes to and fro along itself and down into what it lies on
	auto Across = [&](const FVector& Mid) { const FVector Down = bSaw ? (Mid - (A1 + B1) * 0.5f).GetSafeNormal() * 0.6f + FVector(0.f, 0.f, -1.f) : D; return FVector::CrossProduct(Along, Down).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Along, FVector::RightVector).GetSafeNormal()); };
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanBlade), true, this);
	for (TActorIterator<AHumanCharacter> It(W); It; ++It)
	{
		AHumanCharacter* H = *It;
		if (!H || H == this || H->Fig == HumanFig::Kid || FVector::Dist2D(H->GetActorLocation(), B1) > 3200.f) { continue; }
		for (int32 k = 0; k <= 4; ++k)
		{
			const float T = k / 4.f;
			const FVector A = FMath::Lerp(A0, A1, T), B = FMath::Lerp(B0, B1, T);
			FHitResult Best; int32 Seg = -1; float BestD = 1.e9f;
			for (int32 i = 0; i < H->Segs.Num(); ++i)
			{
				const int32 L = HumanGore::LimbOf(i);
				FHitResult Hit;
				if (!H->HasSeg(i) || !H->Segs[i]->LineTraceComponent(Hit, A, B, Q)) { continue; }
				if (Hit.Distance < BestD) { BestD = Hit.Distance; Best = Hit; Seg = i; }
			}
			if (Seg < 0) { continue; }
			H->CutCm = Cm; H->CutN = Across(H->Segs[Seg]->Bounds.Origin);
			H->CutAt(Seg, Best.ImpactPoint, bSaw ? FVector(0.f, 0.f, -1.f) : D, bStab ? Along : bSaw ? FVector::CrossProduct(H->CutN, FVector::UpVector).GetSafeNormal() : D, S, bStab, GetController());
			H->CutCm = 0.f;
			if (bStab && Sp > 4200.f && H->HasSeg(Seg)) { Wp->StickIn(H, Seg, Best.ImpactPoint - Along * Wp->D().Length * 0.42f, Along); }
			Feel(EHumanFeel::HitFlesh, 0.5f + 0.4f * S, Best.ImpactPoint, D);
			UE_LOG(LogTemp, Display, TEXT("ANTBLADE %s %s seg %d at %.0f uu/s x%.2f"), bStab ? TEXT("stabs") : TEXT("cuts"), *H->GetDisplayName(), Seg, Sp, S);
			return true;
		}
	}
	for (TActorIterator<AKitchenLoot> It(W); It; ++It)
	{
		AKitchenLoot* L = *It;
		if (L->bHeld || L->bIsGear || FMath::PointDistToSegment(L->GetActorLocation(), A1, B1) > L->GetRadius() + 60.f) { continue; }
		if (L->Part == HumanCarve::PartId && !bStab)
		{
			const FVector Mid = L->GetActorLocation();
			Feel(EHumanFeel::HitFlesh, 0.6f, B1, D);
			if (Cm >= 1.2f) { HumanCarve::CutPiece(L, FMath::ClosestPointOnSegment(Mid, A1, B1), Across(Mid)); }
			return true;
		}
		AntAudio::Everyone(this, EAntSfx::SliceFlesh, B1, 0.8f);
		Feel(EHumanFeel::HitThing, 0.5f, B1, D);
		UE_LOG(LogTemp, Display, TEXT("ANTBLADE cuts %s"), *L->LootName);
		if (L->CanBreak()) { L->Shatter(B1); } else { L->Kick(D * 900.f, B1); }
		return true;
	}
	return false;
}

bool AHumanCharacter::HasSeg(int32 Seg) const { if (Carve.IsValid() && !((Carve->Here >> HumanCarve::RegionOf(Seg)) & 1)) { return false; } const int32 L = HumanGore::LimbOf(Seg); return L < 0 || !((LostLimbs >> L) & 1); }

/** Server: a blade in this body. */
void AHumanCharacter::CutAt(int32 Seg, const FVector& At, const FVector& Dir, const FVector& Along, float S, bool bStab, AController* By)
{
	if (!HasAuthority() || Fig == HumanFig::Kid) { return; }
	CutAlong = Along;
	HurtAt(At, Dir, (bStab ? 210.f : 130.f) * S, bStab ? 2 : 3, By);
	const int32 L = HumanGore::LimbOf(Seg);
	AntAudio::Everyone(this, bStab ? EAntSfx::StabIn : EAntSfx::SliceFlesh, At, 0.8f + 0.3f * S);
	if (S > 0.5f && !bManDead) { StartBleed(bStab ? 14.f : 8.f, Seg); }
	if (CutCm > 0.f && CarveReady()) { if (KerfAt(Seg, At, CutN, Dir, CutCm * (bManDead ? 1.25f : 1.f), By)) { return; } }
	else if (L >= 0 && !bStab && !((LostLimbs >> L) & 1))
	{
		// steel goes through a joint quicker than teeth
		LimbHurt[L] += 330.f * S;
		const float Holds = (L == HumanGore::HeadOff ? 900.f : L >= HumanGore::LegL ? 800.f : 620.f) * (Fig == HumanFig::Grandma ? 0.65f : 1.f) * (bManDead ? 0.4f : 1.f);
		if (LimbHurt[L] > Holds && (L != HumanGore::HeadOff || bManDead || bKnockedOut || IsDown())) { AntAudio::Everyone(this, EAntSfx::ChopBone, At, 1.4f); Sever(L, Dir, By); }
	}
	if (!IsDown() && S > 0.7f) { Topple(Dir, TEXT("удар ножом")); }
}

void AHumanWeapon::StickIn(AHumanCharacter* H, int32 Seg, const FVector& Grip, const FVector& Along)
{
	if (!HasAuthority() || !H) { return; }
	Holder = nullptr;
	bFlying = false; FlyBy = nullptr;
	const FTransform ST = H->GetSegment(Seg)->GetComponentTransform();
	const FTransform WT(FRotationMatrix::MakeFromX(Along).ToQuat(), Grip, FVector::OneVector);
	StuckRel = WT.GetRelativeTransform(ST);
	StuckSeg = (uint8)Seg;
	StuckIn = H;
	Attach();
	ForceNetUpdate();
	UE_LOG(LogTemp, Display, TEXT("ANTBLADE the %s stays in seg %d"), D().Name, Seg);
}

// ---------------------------------------------------------------------------------------------
// Water, fire, frost on a living body
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::Ignite(const TCHAR* Why)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || !bNewBody || FleshNet.Wet > 110 || FleshNet.Fire > 0) { return; }
	FleshNet.Fire = 255;
	BurnFor = 0.f;
	AntAudio::Everyone(this, EAntSfx::Sizzle, GetActorLocation(), 1.5f);
	AntAudio::Everyone(this, EAntSfx::HumanRoar, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.4f);
	UE_LOG(LogTemp, Display, TEXT("ANTFLESH %s catches fire (%s)"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), Why);
}

void AHumanCharacter::TickFlesh(float Dt)
{
	if (Fig == HumanFig::Kid || !bNewBody) { return; }
	TickMood(Dt);
	TickBones();
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	const bool bLies = IsDown() && Rig.Rag.bInit;
	const FVector Low(GetActorLocation().X, GetActorLocation().Y, FeetZ() + 25.f);
	const FVector Mid = bLies ? Rig.Rag.X[FHumanRag::Pel] : GetActorLocation();
	if (HasAuthority() && Now >= NextFlesh)
	{
		const float T = 0.25f;
		NextFlesh = Now + T;
		auto Add = [](uint8& V, float D) { V = (uint8)FMath::Clamp(FMath::RoundToInt(V + D * 255.f), 0, 255); };
		// ---- water
		const UAntFluidWorld* Pools = UAntFluidWorld::Active(this);
		float Deep = 0.f;
		if (Pools)
		{
			Deep = Pools->DepthAt(Low);
			if (bLies) { for (int32 p : { (int32)FHumanRag::Pel, (int32)FHumanRag::Chs, (int32)FHumanRag::Hed }) { Deep = FMath::Max(Deep, Pools->DepthAt(FVector(Rig.Rag.X[p].X, Rig.Rag.X[p].Y, FeetZ() + 25.f))); } }
		}
		if (Deep > 2.f) { if (bLies || FleshNet.Wet < 70) { Add(FleshNet.Wet, bLies ? 0.35f : 0.08f); } }
		else if (FleshNet.Wet > 0) { FleshDry += T; if (FleshDry > 0.5f) { FleshDry = 0.f; Add(FleshNet.Wet, -0.012f); } }
		// ---- fire: from what burns by him, from a burning ant on him; out in the water, down sooner if he rolls
		if (FleshNet.Fire == 0 && Now > NextIgnite)
		{
			if (AntMatter::FireNear(W, Low, 260.f) > 0.15f || (bLies && AntMatter::FireNear(W, Mid, 420.f) > 0.15f)) { Ignite(TEXT("fire at his feet")); }
			else { for (TActorIterator<AAntCharacter> It(W); It; ++It) { if (!It->bDead && It->GetRiddenHuman() == this && It->HasStatus(AntStatus::Burning) && FMath::FRand() < 0.12f) { Ignite(TEXT("a burning ant on him")); break; } } }
		}
		if (FleshNet.Fire > 0)
		{
			BurnFor += T;
			const bool bOut = FleshNet.Wet > 110;
			Add(FleshNet.Char, 0.018f);
			Add(FleshNet.Fire, bOut ? -1.f : bLies ? -0.11f : BurnFor > 9.f ? -0.08f : 0.f);
			if (!bManDead) { HurtAt(Segs[FMath::RandHelper(Segs.Num())]->Bounds.Origin, FVector::UpVector, 11.f, 4, nullptr); }
			if (FleshNet.Fire == 0) { NextIgnite = Now + 6.f; UE_LOG(LogTemp, Display, TEXT("ANTFLESH the fire on him is out (%s)"), bOut ? TEXT("water") : TEXT("burnt out")); }
		}
		// ---- frost thaws
		if (FleshNet.Frost > 0) { Add(FleshNet.Frost, FleshNet.Fire > 0 ? -0.2f : -0.004f); }
	}
	if (GetNetMode() == NM_DedicatedServer) { return; }
	// ---- what it looks like
	const float Wet = FleshNet.Wet / 255.f, Ch = FleshNet.Char / 255.f, Fr = FleshNet.Frost / 255.f, Bl = HumanGore::Level() > 0 && MaxHealth > 0.f ? FMath::Clamp(0.42f - Health / MaxHealth, 0.f, 0.42f) * 0.32f : 0.f;
	if (MetaBody)
	{
		HumanGore::Overlay(MetaBody, FleshMid, Wet, Ch, Fr, 0.f, Bl);
		for (USkeletalMeshComponent* M : MetaParts) { HumanGore::Overlay(M, FleshMid, Wet, Ch, Fr, 0.f, Bl); }
	}
	else { for (UStaticMeshComponent* C : Segs) { HumanGore::Overlay(C, FleshMid, Wet, Ch, Fr, 0.f, Bl); } }
	if (FleshNet.Fire > 0)
	{
		if (AAntFxManager* Fx = AAntFxManager::Get(this))
		{
			FlameAcc += Dt * 150.f;
			while (FlameAcc >= 1.f)
			{
				FlameAcc -= 1.f;
				const int32 Sg = FMath::RandHelper(Segs.Num());
				if (!HasSeg(Sg)) { continue; }
				FAntFxBit B;
				B.Look = EAntFxLook::Flame;
				B.Pos = Segs[Sg]->Bounds.Origin + FMath::VRand() * 210.f * FigScale;
				B.Vel = GetVelocity() * 0.6f + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(350.f, 800.f));
				B.Scale0 = FVector(FMath::FRandRange(3.2f, 7.5f) * FigScale); B.Scale1 = B.Scale0 * FVector(0.35f, 0.9f, 1.f);
				B.Color = FLinearColor(1.7f, 0.75f, 0.22f, 1.f) * (FleshNet.Fire / 255.f);
				B.Life = FMath::FRandRange(0.28f, 0.6f);
				Fx->Emit(B);
				if (FMath::FRand() < 0.07f)
				{
					FAntFxBit Sm = B;
					Sm.Look = EAntFxLook::Smoke; Sm.Color = FLinearColor(0.03f, 0.03f, 0.03f, 0.30f); Sm.Vel.Z = 650.f; Sm.Scale0 = FVector(2.4f); Sm.Scale1 = FVector(6.f); Sm.Life = 1.6f; Sm.Pos.Z += 260.f;
					Fx->Emit(Sm);
				}
			}
		}
	}
	// ---- the trickles run
	for (int32 i = Runs.Num() - 1; i >= 0; --i)
	{
		FRun& R = Runs[i];
		if (!R.Mid.IsValid()) { Runs.RemoveAtSwap(i); continue; }
		const float K = FMath::Clamp((Now - R.Start) / R.Time, 0.f, 1.f);
		R.Mid->SetScalarParameterValue(TEXT("Grow"), 0.06f + 0.92f * FMath::Sqrt(K));
		if (K >= 1.f) { Runs.RemoveAtSwap(i); }
	}
}
