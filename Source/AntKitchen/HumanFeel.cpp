// v15.7: how it feels to be the giant (the machine of the one who plays him). Every blow, grip, step and fall answers: the body sticks in
// what it hit for a blink, the camera is thrown the way the blow went, the weight in the hands slows the mouse, the pad rumbles.
// Server: Feel() from wherever something landed; the owner's machine: ClientFeel, TickFeel. -AntNoFeel: none of it.
#include "HumanCharacter.h"
#include "AntAudio.h"
#include "Camera/PlayerCameraManager.h"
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
		Stop = 0.035f + 0.045f * P; Rum = 0.6f;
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
		Stop = 0.03f; Rum = 0.35f; RumT = 0.07f;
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
		Stop = 0.03f + 0.05f * P; Rum = 0.9f; RumT = 0.14f + 0.1f * P;
		Fl.RotV += FVector(-60.f, 8.f * Rnd, 34.f * Rnd) * P;
		Fl.OffV += FVector(0.f, 0.f, -4200.f * P);
		Fl.FovV += 60.f * P;
		break;
	case EHumanFeel::Step:
		Rum = 0.10f * P; RumT = 0.06f;
		Fl.RotV += FVector(-9.f, 0.f, 13.f * (Dir.Y >= 0.f ? 1.f : -1.f)) * P;   // Dir.Y: which foot
		Fl.OffV += FVector(0.f, 260.f * (Dir.Y >= 0.f ? 1.f : -1.f), -1050.f) * P;
		break;
	case EHumanFeel::Bump:
		Rum = 0.5f;
		Fl.RotV += FVector(40.f * (float)L.X, 50.f * (float)L.Y, 60.f * (float)L.Y + 12.f * Rnd) * P;
		Fl.OffV += FVector(1600.f * (float)L.X, 1600.f * (float)L.Y, -500.f) * P;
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
	// ---- hands up: the camera comes in over his shoulder
	const bool bHands = (HandBits & 15) != 0 || bCharging || Now - FMath::Max(PunchAt[0], PunchAt[1]) < 1.2f || HandDownAt[0] >= 0.f || HandDownAt[1] >= 0.f;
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
	const float Load = FMath::Max(0.34f, 1.f / (1.f + HeldKg / 24.f));
	return Load * FMath::Lerp(1.f, 0.72f, SprintRamp) * (InHitStop() ? 0.25f : 1.f) * (bCharging ? 0.8f : 1.f);
}

void AHumanCharacter::TurnWeighted(float V) { AddControllerYawInput(V * MouseWeight()); }
void AHumanCharacter::LookWeighted(float V) { AddControllerPitchInput(V * MouseWeight()); }
