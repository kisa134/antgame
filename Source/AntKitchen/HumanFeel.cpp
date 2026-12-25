// v15.7: how it feels to be the giant (the machine of the one who plays him). Every blow, grip, step and fall answers: the body sticks in
// what it hit for a blink, the camera is thrown the way the blow went, the weight in the hands slows the mouse, the pad rumbles.
// Server: Feel() from wherever something landed; the owner's machine: ClientFeel, TickFeel. -AntNoFeel: none of it.
#include "HumanCharacter.h"
#include "AntAudio.h"
#include "AntWreck.h"
#include "AntWeapon.h"
#include "HumanGore.h"
#include "EngineUtils.h"
#include "KitchenLoot.h"
#include "KitchenInteractables.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	bool FeelOff() { static const bool b = FParse::Param(FCommandLine::Get(), TEXT("AntNoFeel")); return b; }
	/** A spring that overshoots a little and settles. */
	template <class T> void Spring(T& X, T& V, float W, float Z, float Dt) { V += (X * (-W * W) - V * (2.f * Z * W)) * Dt; X += V * Dt; }
}

void AHumanCharacter::Feel(EHumanFeel Kind, float Power, const FVector& At, const FVector& Dir)
{
	if (HasAuthority() && IsPlayerControlled() && Fig == HumanFig::Dad) { ClientFeel((uint8)Kind, Power, At, Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)); }
}

void AHumanCharacter::ClientFeel_Implementation(uint8 Kind, float Power, FVector_NetQuantize At, FVector_NetQuantizeNormal Dir)
{
	FeelNow((EHumanFeel)Kind, Power, Dir);
}

void AHumanCharacter::FeelNow(EHumanFeel Kind, float Power, const FVector& Dir)
{
	if (FeelOff() || !IsLocallyControlled()) { return; }
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return; }
	const float P = FMath::Clamp(Power, 0.f, 2.f);
	// v15.12: a body tumbling along the floor used to answer with every knee and elbow (a thousand frozen pictures a match): the small
	// knocks of a fall are not felt one by one, and a bump does not follow a bump
	if (Kind == EHumanFeel::Land || Kind == EHumanFeel::Bump)
	{
		const float Tn = GetWorld()->GetTimeSeconds();
		if (P < 0.3f || (Tn < Fl.NextKnock && P < Fl.LastKnock * 1.5f)) { return; }
		Fl.NextKnock = Tn + 0.45f; Fl.LastKnock = P;
	}
	const FVector L = PC->GetControlRotation().UnrotateVector(FVector(Dir));   // camera frame: X ahead, Y right, Z up
	const float Rnd = FMath::FRandRange(-1.f, 1.f);
	float Stop = 0.f, Rum = 0.f, RumT = 0.12f;
	switch (Kind)
	{
	case EHumanFeel::HitFlesh:
		Stop = 0.055f + 0.05f * P; Rum = 0.8f; RumT = 0.16f;
		Fl.RotV += FVector(-46.f + 20.f * (float)L.Z, 75.f * (float)L.Y + 14.f * Rnd, 55.f * (float)L.Y + 18.f * Rnd) * P;
		Fl.OffV += FVector(2600.f * P, 900.f * (float)L.Y * P, -300.f * P);
		Fl.FovV -= 130.f * P;
		break;
	case EHumanFeel::HitThing:
		Stop = P > 0.6f ? 0.02f + 0.03f * P : 0.f; Rum = 0.6f;
		Fl.RotV += FVector(-34.f, 48.f * (float)L.Y + 16.f * Rnd, 40.f * (float)L.Y + 16.f * Rnd) * P;
		Fl.OffV += FVector(1700.f * P, 600.f * (float)L.Y * P, 0.f);
		Fl.FovV -= 85.f * P;
		break;
	case EHumanFeel::Swing:   // nothing hit: the arm carries him along
		Fl.RotV += FVector(-9.f, 22.f * (float)L.Y + 5.f * Rnd, 18.f * (float)L.Y) * P;
		Fl.OffV += FVector(500.f * P, 0.f, 0.f);
		Rum = 0.12f;
		break;
	case EHumanFeel::Grip:
		Rum = 0.35f; RumT = 0.07f;
		Fl.RotV += FVector(-16.f, 12.f * (float)L.Y, 0.f) * P;
		Fl.OffV += FVector(900.f * P, 0.f, -250.f * P);
		break;
	case EHumanFeel::Throw:
		Rum = 0.5f;
		Fl.RotV += FVector(-42.f, 10.f * Rnd, 26.f * Rnd) * P;
		Fl.OffV += FVector(2200.f * P, 0.f, 0.f);
		Fl.FovV += 70.f * P;
		break;
	case EHumanFeel::Stomp:
	case EHumanFeel::Land:
		Rum = 0.9f; RumT = 0.14f + 0.1f * P;
		Fl.RotV += FVector(-42.f, 6.f * Rnd, 22.f * Rnd) * P;
		Fl.OffV += FVector(0.f, 0.f, -3000.f * P);
		Fl.FovV += 60.f * P;
		break;
	case EHumanFeel::Step:
		Rum = 0.10f * P; RumT = 0.06f;
		Fl.RotV += FVector(-4.5f, 0.f, 6.f * (Dir.Y >= 0.f ? 1.f : -1.f)) * P;   // Dir.Y: which foot
		Fl.OffV += FVector(0.f, 130.f * (Dir.Y >= 0.f ? 1.f : -1.f), -560.f) * P;
		break;
	case EHumanFeel::Bump:
		Rum = 0.5f;
		Fl.RotV += FVector(16.f * (float)L.X, 20.f * (float)L.Y, 24.f * (float)L.Y) * P;
		Fl.OffV += FVector(800.f * (float)L.X, 800.f * (float)L.Y, -250.f) * P;
		break;
	case EHumanFeel::HeadBang:
		Stop = 0.09f; Rum = 1.f; RumT = 0.4f;
		Fl.RotV += FVector(90.f, 60.f * Rnd, 130.f * (Rnd >= 0.f ? 1.f : -1.f)) * P;
		if (PC->PlayerCameraManager) { PC->PlayerCameraManager->StartCameraFade(0.75f, 0.f, 0.55f, FLinearColor(0.03f, 0.f, 0.f), false, false); }
		break;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Stop > 0.f) { Fl.StopUntil = FMath::Max(Fl.StopUntil, Now + Stop); }
	if (Rum > 0.f) { PC->PlayDynamicForceFeedback(FMath::Min(1.f, Rum * FMath::Max(0.4f, P)), RumT, true, true, true, true); }
	if (Kind != EHumanFeel::Step) { UE_LOG(LogTemp, Display, TEXT("ANTFEEL %d x%.2f stop %.0f ms"), (int32)Kind, P, Stop * 1000.f); }
}

bool AHumanCharacter::InHitStop() const { return Fl.StopUntil > 0.f && GetWorld()->GetTimeSeconds() < Fl.StopUntil; }

void AHumanCharacter::TickFeel(float Dt)
{
	const float D = FMath::Min(Dt, 0.034f);
	const float Now = GetWorld()->GetTimeSeconds();
	if (!InHitStop())
	{
		// (while the blow sticks the picture sticks too; then the kick comes)
		for (int32 i = 0; i < 2; ++i)
		{
			Spring(Fl.Rot, Fl.RotV, 15.f, 0.42f, D * 0.5f);
			Spring(Fl.Off, Fl.OffV, 14.f, 0.45f, D * 0.5f);
			Spring(Fl.Fov, Fl.FovV, 13.f, 0.5f, D * 0.5f);
		}
	}
	Fl.Off = Fl.Off.GetClampedToMaxSize(520.f);
	Fl.Rot = FVector(FMath::Clamp((float)Fl.Rot.X, -9.f, 9.f), FMath::Clamp((float)Fl.Rot.Y, -9.f, 9.f), FMath::Clamp((float)Fl.Rot.Z, -14.f, 14.f));
	Fl.Fov = FMath::Clamp(Fl.Fov, -14.f, 12.f);
	// ---- the load: how far what he holds is from where he wants it
	float Pull = 0.f;
	for (int32 s = 0; s < 2; ++s)
	{
		if (!((HandBits >> (s + 2)) & 1)) { continue; }
		const FVector Sh = Segs[s == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
		const FVector Goal = s == 0 ? FVector(HandGoalL) : FVector(HandGoalR);
		const FVector Want = Sh + (Goal - Sh).GetClampedToMaxSize(1080.f);
		Pull = FMath::Max(Pull, (float)FVector::Dist(Want, s == 0 ? FVector(GripAtL) : FVector(GripAtR)));
	}
	const float StrainT = FMath::Clamp((Pull - 180.f) / 700.f, 0.f, 1.f) * FMath::Clamp(HeldKg / 14.f, 0.f, 1.f);
	Fl.Strain = FMath::FInterpTo(Fl.Strain, StrainT, Dt, 5.f);
	if (Fl.Strain > 0.25f && Now > Fl.NextRumble)
	{
		Fl.NextRumble = Now + 0.12f;
		if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->PlayDynamicForceFeedback(0.35f * Fl.Strain, 0.13f, true, false, true, false); }
	}
	if (!LeadsHand()) { HandAim = FMath::Vector2DInterpTo(HandAim, FVector2D::ZeroVector, Dt, 14.f); }
	if (DevMouseUntil > Now) { TurnWeighted((float)DevMouse.X * Dt); LookWeighted((float)DevMouse.Y * Dt); }
	// ---- hands up: the camera comes in over his shoulder
	const bool bHands = (HandBits & (HoldBits ? 0x30 : 15)) != 0 || bCharging || Now - FMath::Max(PunchAt[0], PunchAt[1]) < 1.2f || HandDownAt[0] >= 0.f || HandDownAt[1] >= 0.f;
	Fl.Close = FMath::FInterpTo(Fl.Close, bHands && Act.Kind != HumanAct::Rag ? 1.f : 0.f, Dt, bHands ? 6.f : 1.8f);
}

FVector AHumanCharacter::FeelShakeRot() const
{
	const float T = GetWorld()->GetTimeSeconds();
	return Fl.Rot + FVector(FMath::PerlinNoise1D(T * 17.f), FMath::PerlinNoise1D(T * 17.f + 31.f), FMath::PerlinNoise1D(T * 17.f + 77.f)) * 0.9f * Fl.Strain;
}

float AHumanCharacter::MouseWeight() const
{
	if (FeelOff()) { return 1.f; }
	const float Load = FMath::Max(0.38f, 1.f / (1.f + HeldKg / 34.f));
	return Load * FMath::Lerp(1.f, 0.72f, SprintRamp) * (bCharging ? 0.8f : 1.f);   // (the mouse never sticks)
}

void AHumanCharacter::ToggleEyes()
{
	bFirstPerson = !bFirstPerson;
	// his own head is not in his way (its shadow stays)
	auto Hide = [this](UPrimitiveComponent* C) { if (C) { C->SetOwnerNoSee(bFirstPerson); C->bCastHiddenShadow = true; } };
	Hide(Segs[HumanSeg::Head]);
	if (MetaParts.Num() > 0) { Hide(MetaParts[0]); }
	for (UPrimitiveComponent* H : MetaHair) { Hide(H); }
	EyeLocal = FVector::ZeroVector;
}

bool AHumanCharacter::LeadsHand() const
{
	const float RT = GetWorld()->GetRealTimeSeconds();
	return Act.Kind != HumanAct::Rag && ((HandDownAt[0] >= 0.f && RT - HandDownAt[0] > 0.16f) || (HandDownAt[1] >= 0.f && RT - HandDownAt[1] > 0.16f));
}

// A button held: the mouse leads the hand and the view only follows a little; at the edge of its reach the hand takes the view along.
void AHumanCharacter::TurnWeighted(float V)
{
	const float K = MouseWeight();
	if (FeelOff() || !LeadsHand()) { AddControllerYawInput(V * K); return; }
	const float Want = (float)HandAim.X + V * 2.5f * 1.7f * K;
	const float Edge = bFirstPerson ? 42.f : 58.f;   // (out of his eyes the hand stays in sight)
	HandAim.X = FMath::Clamp(Want, -Edge, Edge);
	AddControllerYawInput(V * K * 0.28f + (Want - (float)HandAim.X) / (2.5f * 1.7f));
}

void AHumanCharacter::LookWeighted(float V)
{
	const float K = MouseWeight();
	if (FeelOff() || !LeadsHand()) { AddControllerPitchInput(V * K); return; }
	const float Want = (float)HandAim.Y - V * 2.5f * 1.7f * K;
	HandAim.Y = FMath::Clamp(Want, bFirstPerson ? -30.f : -55.f, bFirstPerson ? 32.f : 65.f);
	AddControllerPitchInput(V * K * 0.22f - (Want - (float)HandAim.Y) / (2.5f * 1.7f));
}

/** Server: a hand (and what is in it) thrown fast enough is a blow: as hard as it is fast. */
void AHumanCharacter::SwingHands(float Dt)
{
	if (!IsPlayerControlled() || Dt < 1.e-4f || !Rig.Rag.bInit) { return; }
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	AHumanWeapon* Wps[2] = { AntWeapons::InHand(this, 0), Tool == 1 ? AntWeapons::InHand(this, 1) : nullptr };
	for (int32 h = 0; h < 2; ++h)
	{
	AHumanWeapon* Wp = Wps[h];
	if (Wp && AntWeapons::Sharp(Wp->Kind))
	{
		// a blade: the whole edge counts, from where it was to where it is
		const FVector A1 = Wp->GetActorLocation(), B1 = Wp->Tip();
		const bool bLed = (HandBits >> h) & 1;
		if (bLed && !BladeB[h].IsZero() && Now > SwCool[h] && !IsDown() && FVector::Dist(BladeB[h], B1) / Dt > (Wp->Kind == AntWeapons::Saw ? 520.f : 1700.f) && FVector::Dist(BladeB[h], B1) < 2500.f && Now - SwSince[h] > 0.12f && BladeHit(Wp, BladeA[h], BladeB[h], A1, B1, Dt)) { SwCool[h] = Now + (Wp->Kind == AntWeapons::Saw ? 0.14f : 0.22f); Rig.Rag.V[FHumanRag::WrL + h] *= Wp->Kind == AntWeapons::Saw ? 0.8f : 0.3f; }
		BladeA[h] = A1; BladeB[h] = B1;
	}
	else { BladeB[h] = FVector::ZeroVector; }
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const FGrip& G = Grips[s];
		AHumanWeapon* Wp = Wps[s];
		FVector X = HandNow(s);
		float Kg = 0.f;
		if ((G.Type == FGrip::Phys || G.Type == FGrip::Wreck) && G.C.IsValid()) { X = G.C->Bounds.Origin; Kg = GripKg(G.A.Get()); }
		else if (Wp) { X = Wp->Tip(); Kg = Wp->D().Kg * 4.f; }
		const FVector V = SwPrev[s].IsZero() ? FVector::ZeroVector : ((X - SwPrev[s]) / Dt - GetVelocity());
		SwPrev[s] = X;
		if (!((HandBits >> s) & 1) || (((HoldBits >> s) & 1) && !((HandBits >> (s + 4)) & 1)) || G.Type == FGrip::Person || G.Type == FGrip::Fixed) { SwPrev[s] = FVector::ZeroVector; SwSince[s] = -1.f; continue; }
		if (SwSince[s] < 0.f) { SwSince[s] = Now; }
		if (Wp && AntWeapons::Sharp(Wp->Kind)) { continue; }
		const float Sp = (float)V.Size();
		if (Sp > 5200.f && Sp < 40000.f && Now < BloodyUntil && Now > NextFling && HumanGore::Level() > 0)
		{
			NextFling = Now + 0.16f;   // what is on the hand flies off it, onto the walls and the ceiling
			MulticastBlood(X, (V / Sp + FVector(0.f, 0.f, 0.25f)).GetSafeNormal(), (uint8)3);
		}
		if (Sp < 2400.f || Sp > 40000.f || Now < SwCool[s] || IsDown()) { continue; }
		const FVector D = V / Sp;
		const float S = FMath::Clamp(FMath::Square(Sp / 7600.f), 0.12f, 2.2f) * StrengthK * (1.f + FMath::Min(1.2f, Kg / 5.f)) * FMath::Clamp((Now - SwSince[s]) / 0.4f, 0.08f, 1.f);   // (the hand just coming up is not a blow)
		const float R = Kg > 0.f ? 320.f : 230.f;
		const int32 Folk = HitHousehold(X, R - 200.f, D, S);
		int32 N = 0;
		if (G.Type != FGrip::Wreck) { N = AntWreck::Hit(W, X, R, D * 13.f * S, 14.f * S, this, TEXT("взмах")); }
		if (Folk + N == 0) { continue; }
		SwCool[s] = Now + 0.32f;
		Rig.Rag.V[FHumanRag::WrL + s] *= -0.25f;
		if (Folk == 0) { AntAudio::Everyone(this, EAntSfx::SlipperSlap, X, 0.6f + 0.4f * S); }
		Feel(Folk > 0 ? EHumanFeel::HitFlesh : EHumanFeel::HitThing, 0.45f + 0.5f * S, X, D);
		UE_LOG(LogTemp, Display, TEXT("ANTHAND swing %d at %.0f uu/s: x%.2f, %d household, %d things (%.1f kg in hand)"), s, Sp, S, Folk, N, Kg);
	}
}
