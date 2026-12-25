// v15.10: taking things. [Q] is the left hand, [E] the right one: what the crosshair is on goes into that hand and stays there.
// The same key again: a tap puts it down where he looks, held it is thrown. Doors, taps, knobs and switches are used with either.
#include "HumanCharacter.h"
#include "AntAudio.h"
#include "AntPlayerController.h"
#include "AntWeapon.h"
#include "AntWreck.h"
#include "AntCharacter.h"
#include "HumanGore.h"
#include "KitchenGadgets.h"
#include "KitchenInteractables.h"
#include "KitchenLoot.h"
#include "KitchenMover.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	AKitchenInteractable* GadgetAt(UWorld* W, const FVector& P, float& BestD)
	{
		AKitchenInteractable* Best = nullptr;
		for (TActorIterator<AKitchenInteractable> It(W); It; ++It)
		{
			AKitchenInteractable* I = *It;
			const bool bMine = I->IsA<AKitchenMover>() || I->IsA<AKitchenDoor>() || I->IsA<AKitchenKnob>() || I->IsA<AKitchenFaucet>() || I->IsA<AKitchenSwitch>();
			if (!bMine || I->IsHidden()) { continue; }
			float D;
			if (I->WreckPart) { D = FMath::Sqrt((float)I->WreckPart->Bounds.GetBox().ComputeSquaredDistanceToPoint(P)); }
			else { D = I->DistanceTo(P); }
			if (I->IsA<AKitchenMover>() || I->IsA<AKitchenDoor>()) { D += 25.f; }   // a knob on a door is a knob
			if (D < BestD) { BestD = D; Best = I; }
		}
		return Best;
	}

	AHumanWeapon* WeaponAt(UWorld* W, const FVector& P, float& BestD)
	{
		AHumanWeapon* Best = nullptr;
		for (TActorIterator<AHumanWeapon> It(W); It; ++It)
		{
			if (It->Holder || It->bStashed || It->bFlying) { continue; }
			const float D = It->DistanceTo(P);
			if (D < BestD) { BestD = D; Best = *It; }
		}
		return Best;
	}
}

bool AHumanCharacter::HandFull(int32 Side) const { return ((HandBits >> (Side + 2)) & 1) || AntWeapons::InHand(this, Side) != nullptr; }

/** The owning machine: what the crosshair is on, for the frame around it and the two keys. */
void AHumanCharacter::TickFocus()
{
	const float RT = GetWorld()->GetRealTimeSeconds();
	if (RT < NextFocus) { return; }
	NextFocus = RT + 0.07f;
	Focus = FTakeFocus();
	FVector P, D;
	if (IsDown() || bKnockedOut || !AimPoint(P, D)) { return; }
	const FVector Chest = GetActorLocation() + FVector(0.f, 0.f, 500.f);
	if (FVector::Dist2D(P, Chest) > TakeReach) { return; }
	float Gd = 130.f, Wd = 300.f;
	AKitchenInteractable* G = GadgetAt(GetWorld(), P, Gd);
	AHumanWeapon* Wp = WeaponAt(GetWorld(), P, Wd);
	FGrip B;
	const float Td = FindThing(P, 190.f, 0, true, B);
	const float Bw = Wp ? Wd * 0.6f : 1.e9f;
	if (Td > 1.e8f && !G && !Wp) { return; }
	Focus.At = P;
	if (G && Gd < Td + 40.f && Gd < Bw)
	{
		Focus.Kind = FTakeFocus::Use; Focus.A = G;
		Focus.Name = G->IsA<AKitchenFaucet>() ? (CastChecked<AKitchenFaucet>(G)->bOn ? TEXT("Закрыть воду") : TEXT("Открыть воду")) : G->GetPrompt(nullptr);
		if (Focus.Name.IsEmpty()) { Focus = FTakeFocus(); return; }
		if (G->WreckPart) { Focus.BO = G->WreckPart->Bounds.Origin; Focus.BE = G->WreckPart->Bounds.BoxExtent; } else { G->GetActorBounds(true, Focus.BO, Focus.BE); }
		return;
	}
	if (Wp && Bw <= Td)
	{
		Focus.Kind = FTakeFocus::Take; Focus.A = Wp; Focus.Name = Wp->D().Name; Focus.Kg = Wp->D().Kg;
		Wp->GetActorBounds(false, Focus.BO, Focus.BE);
		return;
	}
	Focus.Kind = FTakeFocus::Take; Focus.A = B.A;
	if (B.C.IsValid()) { Focus.BO = B.C->Bounds.Origin; Focus.BE = B.C->Bounds.BoxExtent; }
	const AActor* A = B.A.Get();
	if (const AKitchenLoot* L = Cast<AKitchenLoot>(A)) { Focus.Name = L->LootName; Focus.Kg = GripKg(A); }
	else if (const AKitchenProp* Pr = Cast<AKitchenProp>(A)) { Focus.Name = Pr->PropName; Focus.Kg = GripKg(A); }
	else if (const AHumanCharacter* H = Cast<AHumanCharacter>(A)) { Focus.Name = H->Fig == HumanFig::Grandma ? TEXT("Бабушка") : TEXT("Человек"); Focus.Kg = 60.f; }
	else if (Cast<AAntCharacter>(A)) { Focus.Name = TEXT("Муравей"); }
	else if (const AAntWreckBody* Bd = Cast<AAntWreckBody>(A)) { Focus.Kg = Bd->Mass; }
	else if (const AntWreck::FPiece* Pc = B.Inst >= 0 ? AntWreck::PieceOf(GetWorld(), B.Inst) : nullptr) { Focus.Kg = Pc->Mass; }
}

void AHumanCharacter::TakePressed(int32 Side)
{
	const float RT = GetWorld()->GetRealTimeSeconds();
	TakeDownAt[Side] = RT;
	bTakeDone[Side] = false;
	if (HandFull(Side)) { return; }   // on release: down or away
	bTakeDone[Side] = true;
	NextFocus = 0.f;
	TickFocus();
	if (Focus.Kind != FTakeFocus::None) { ServerTake((uint8)Side, Focus.At, Focus.Kind == FTakeFocus::Use); }
}

void AHumanCharacter::TakeReleased(int32 Side)
{
	const float Held0 = TakeDownAt[Side] >= 0.f ? GetWorld()->GetRealTimeSeconds() - TakeDownAt[Side] : 0.f;
	TakeDownAt[Side] = -1.f;
	if (bTakeDone[Side] || !HandFull(Side)) { return; }
	FVector P, D;
	if (!AimPoint(P, D)) { return; }
	if (Held0 < 0.25f)
	{
		NextFocus = 0.f;
		TickFocus();
		if (Focus.Kind == FTakeFocus::Use) { ServerTake((uint8)Side, Focus.At, true); return; }   // a door opens with the hands full too
		ServerPut((uint8)Side, 0.f, P, D);
	}
	else { ServerPut((uint8)Side, FMath::Clamp((Held0 - 0.2f) / 0.7f, 0.25f, 1.f), P, D); }
}

void AHumanCharacter::ServerTake_Implementation(uint8 InSide, FVector_NetQuantize At, bool bUse)
{
	const int32 Side = InSide & 1;
	const FVector P = At;
	if (Fig != HumanFig::Dad || IsDown() || bKnockedOut || bStunned || bManDead || !HasArm(Side) || FVector::Dist2D(P, GetActorLocation()) > TakeReach + 300.f) { return; }
	UWorld* W = GetWorld();
	if (bUse)
	{
		float D = 160.f;
		AKitchenInteractable* G = GadgetAt(W, P, D);
		if (!G) { return; }
		if (AKitchenFaucet* F = Cast<AKitchenFaucet>(G)) { F->SetWater(!F->bOn, F->bHot); }
		else if (AKitchenSwitch* S = Cast<AKitchenSwitch>(G)) { S->SetLights(!S->bLightsOn); }
		else { G->Interact(nullptr); }
		PunchAt[Side] = W->GetTimeSeconds() - 0.1f; PunchTo[Side] = P;   // the hand goes there
		AntAudio::Everyone(this, EAntSfx::GripHand, P, 0.7f);
		UE_LOG(LogTemp, Display, TEXT("ANTTAKE %s uses %s"), Side ? TEXT("right") : TEXT("left"), *G->GetName());
		return;
	}
	float Wd = 340.f;
	AHumanWeapon* Wp = WeaponAt(W, P, Wd);
	FGrip B;
	const float Td = FindThing(P, 210.f, Side, true, B);
	if (Side == 1)
	{
		// the newspaper and the spray go away: the hand is his
		if (Tool == 2) { SetSpraying(false); }
		bCharging = false;
	}
	if (Wp && Wd * 0.6f <= Td)
	{
		if (Side == 1) { Tool = 1; }
		Wp->PickUp(this, (uint8)Side);
		AntAudio::Everyone(this, EAntSfx::GripHand, P, 0.9f);
		Feel(EHumanFeel::Grip, 0.6f, P, FVector::UpVector);
		return;
	}
	if (Td > 1.e8f) { return; }
	if (Side == 1) { Tool = 0; }
	if (!GripThing(Side, B)) { return; }
	FGrip& G = Grips[Side];
	G.bTaken = true;
	HoldBits |= 1 << Side;
	HandBits |= (1 << Side) | (4 << Side);
	const FVector Sh = Segs[Side == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
	const FVector Goal = CarryGoal(Side, Sh);
	(Side == 0 ? HandGoalL : HandGoalR) = Goal;
	if (UPrimitiveComponent* C = G.C.Get())
	{
		if (C->Bounds.SphereRadius < 420.f) { G.Local = C->GetComponentTransform().InverseTransformPosition(C->Bounds.Origin); }   // small: by its middle
		G.Half = FMath::Min(520.f, (float)C->Bounds.SphereRadius);
	}
	if (AActor* A = G.A.Get()) { GetCapsuleComponent()->IgnoreActorWhenMoving(A, true); }   // what he carries does not stop him
	ForceNetUpdate();
}

void AHumanCharacter::ServerPut_Implementation(uint8 InSide, float Throw, FVector_NetQuantize At, FVector_NetQuantizeNormal Dir)
{
	const int32 Side = InSide & 1;
	const FVector D = (FVector(Dir) + FVector(0.f, 0.f, 0.10f)).GetSafeNormal();
	const FVector P = At;
	const bool bNear = FVector::Dist2D(P, GetActorLocation()) < TakeReach;
	if (AHumanWeapon* Wp = AntWeapons::InHand(this, Side))
	{
		if (Throw > 0.f)
		{
			const FVector From = HandNow(Side) + D * 250.f;
			Wp->Launch(this, From, D * FMath::Lerp(2600.f, 5200.f, Throw) * FMath::Sqrt(FMath::Max(0.25f, StrengthK)) + FVector(0.f, 0.f, 450.f));
			PunchAt[Side] = GetWorld()->GetTimeSeconds(); PunchTo[Side] = From + D * 900.f;
			AntAudio::Everyone(this, EAntSfx::BatWhoosh, From, 1.2f);
			Feel(EHumanFeel::Throw, 0.6f + 0.6f * Throw, From, D);
		}
		else { Wp->LayDown(bNear ? P + FVector(0.f, 0.f, 40.f) : HandNow(Side) + GetActorForwardVector() * 300.f, (float)GetActorRotation().Yaw + 70.f); }
		if (Side == 1) { Tool = 0; }
		return;
	}
	FGrip& G = Grips[Side];
	if (G.Type == FGrip::None) { HoldBits &= ~(uint8)(1 << Side); return; }
	if (Throw > 0.f)
	{
		AntAudio::Everyone(this, EAntSfx::BatWhoosh, HandNow(Side), 1.1f);
		ReleaseGrip(Side, D * FMath::Lerp(0.45f, 1.f, Throw));
		return;
	}
	UPrimitiveComponent* C = G.C.Get();
	AActor* A = G.A.Get();
	const uint8 Type = G.Type;
	ReleaseGrip(Side, FVector::ZeroVector);
	if (C && A && bNear && (Type == FGrip::Phys || Type == FGrip::Wreck) && C->IsSimulatingPhysics())
	{
		// where he looks, standing on it
		const FVector Off = C->GetComponentLocation() - C->Bounds.Origin;
		C->SetWorldLocation(P + FVector(0.f, 0.f, C->Bounds.BoxExtent.Z + 12.f) + Off, false, nullptr, ETeleportType::ResetPhysics);
		C->SetPhysicsLinearVelocity(FVector::ZeroVector);
		C->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		AntAudio::Everyone(this, EAntSfx::SoftThud, P, 0.4f);
	}
}

/** At his side, a little ahead: where a hand carries what it holds. */
FVector AHumanCharacter::CarryGoal(int32 Side, const FVector& Shoulder) const
{
	const FRotator R(0.f, (bFirstPerson && Controller) ? (float)Controller->GetControlRotation().Yaw : (float)GetActorRotation().Yaw, 0.f);
	const float Half = Grips[Side].Half;
	return Shoulder + R.RotateVector(FVector(430.f + Half * 0.75f, (Side == 0 ? -1.f : 1.f) * (60.f + Half * 0.3f), bFirstPerson ? -430.f : -560.f));
}
