// The live body (v15.4): the Human (and grandma) as a heavy, floppy, physical figure, and his two hands.
//  - 19 points joined by links are simulated on every machine. On his feet muscles pull them to the animated pose (HumanBody.cpp), so the
//    body lags, sways and overshoots with its own weight; knocked down the muscles let go: gravity, collisions, momentum - a ragdoll.
//    Getting up is the muscles coming back. The 19 segments (what ants crawl on) follow the points, the MetaHuman follows the segments.
//  - Hands: LMB the left, RMB the right. A click: a punch. Held: the hand goes where he looks and closes on whatever it meets; the thing
//    hangs on the hand by physics: light things fly about, heavy ones drag him.
// Server-authoritative: the server decides when he falls and gets up, what is gripped and what a blow does. -AntNoRag: the old body.
#include "HumanCharacter.h"
#include "HumanBody.h"
#include "HumanWeight.h"
#include "HumanCarve.h"
#include "AntWeapon.h"
#include "HumanGore.h"
#include "AntWreck.h"
#include "AntVersus.h"
#include "AntFx.h"
#include "AntAudio.h"
#include "AntFilm.h"
#include "AntTypes.h"
#include "AntCharacter.h"
#include "AntSwarm.h"
#include "AntKitchenGameMode.h"
#include "AntPlayerController.h"
#include "KitchenLoot.h"
#include "KitchenFixture.h"
#include "KitchenInteractables.h"
#include "Critters.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

using namespace NpcRig;

namespace
{
	constexpr float RagGravity = 7600.f;
	constexpr float RagUpDur = 1.55f;
	using RP = FHumanRag;

	struct FLink { uint8 A, B; };
	const FLink GLinks[] =
	{
		{ RP::Pel, RP::HipL }, { RP::Pel, RP::HipR }, { RP::HipL, RP::HipR },
		{ RP::Chs, RP::Nck }, { RP::Chs, RP::ShL }, { RP::Chs, RP::ShR }, { RP::Nck, RP::ShL }, { RP::Nck, RP::ShR }, { RP::ShL, RP::ShR },
		{ RP::Pel, RP::Chs }, { RP::Nck, RP::Hed },
		{ RP::ShL, RP::ElL }, { RP::ElL, RP::WrL }, { RP::ShR, RP::ElR }, { RP::ElR, RP::WrR },
		{ RP::HipL, RP::KnL }, { RP::KnL, RP::AnL }, { RP::AnL, RP::ToL }, { RP::HipR, RP::KnR }, { RP::KnR, RP::AnR }, { RP::AnR, RP::ToR },
	};
	/** Limits of the loose body, times the standing distance. */
	struct FRange { uint8 A, B; float Min, Max; };
	const FRange GRanges[] =
	{
		{ RP::HipL, RP::Chs, 0.82f, 1.13f }, { RP::HipR, RP::Chs, 0.82f, 1.13f }, { RP::Pel, RP::Nck, 0.80f, 1.02f },
		{ RP::HipL, RP::ShL, 0.70f, 1.16f }, { RP::HipR, RP::ShR, 0.70f, 1.16f }, { RP::HipL, RP::ShR, 0.72f, 1.14f }, { RP::HipR, RP::ShL, 0.72f, 1.14f },
		{ RP::Hed, RP::ShL, 0.70f, 1.25f }, { RP::Hed, RP::ShR, 0.70f, 1.25f }, { RP::Hed, RP::Chs, 0.80f, 1.03f },
		{ RP::ShL, RP::WrL, 0.32f, 1.f }, { RP::ShR, RP::WrR, 0.32f, 1.f }, { RP::HipL, RP::AnL, 0.40f, 1.f }, { RP::HipR, RP::AnR, 0.40f, 1.f },
		{ RP::KnL, RP::ToL, 0.78f, 1.08f }, { RP::KnR, RP::ToR, 0.78f, 1.08f },
		{ RP::KnL, RP::KnR, 0.55f, 5.f }, { RP::AnL, RP::AnR, 0.45f, 9.f }, { RP::KnL, RP::Chs, 0.42f, 9.f }, { RP::KnR, RP::Chs, 0.42f, 9.f },
	};
	const float GRad[RP::N] = { 240.f, 0.f, 0.f, 270.f, 0.f, 225.f, 140.f, 140.f, 85.f, 85.f, 90.f, 90.f, 125.f, 125.f, 95.f, 95.f, 70.f, 70.f };
	const float GInv[RP::N] = { 0.5f, 0.7f, 0.7f, 0.5f, 0.8f, 1.f, 0.8f, 0.8f, 1.6f, 1.6f, 2.f, 2.f, 1.2f, 1.2f, 1.5f, 1.5f, 2.f, 2.f };
	const float GKg[RP::N] = { 40.f, 5.f, 5.f, 40.f, 5.f, 12.f, 9.f, 9.f, 7.f, 7.f, 7.f, 7.f, 14.f, 14.f, 11.f, 11.f, 6.f, 6.f };
	/** The muscles of the standing body: how fast each point follows the pose (rad/s), its damping, how much his acceleration throws it. */
	struct FMuscle { float W, Z, Throw; };
	const FMuscle GMus[RP::N] =
	{
		{ 26.f, 0.8f, 0.8f }, { 26.f, 0.8f, 0.8f }, { 26.f, 0.8f, 0.8f }, { 13.f, 0.38f, 3.2f }, { 12.f, 0.38f, 3.8f }, { 10.f, 0.32f, 4.5f },
		{ 13.f, 0.38f, 3.2f }, { 13.f, 0.38f, 3.2f }, { 9.5f, 0.30f, 5.f }, { 9.5f, 0.30f, 5.f }, { 8.f, 0.27f, 6.5f }, { 8.f, 0.27f, 6.5f },
		{ 24.f, 0.7f, 0.6f }, { 24.f, 0.7f, 0.6f }, { 60.f, 1.f, 0.f }, { 60.f, 1.f, 0.f }, { 60.f, 1.f, 0.f }, { 60.f, 1.f, 0.f },
	};

	FQuat Frame(const FVector& Y, const FVector& Z) { return FRotationMatrix::MakeFromZY(Z, Y).ToQuat(); }
	/** Turns D0 (after Base) onto D1 by the shortest way, on top of Base: no twist of its own. */
	FQuat Swing(const FQuat& Base, const FVector& D0, const FVector& D1)
	{
		return (FQuat::FindBetweenVectors(Base.RotateVector(D0), D1) * Base).GetNormalized();
	}
	bool RagOff() { static const bool b = FParse::Param(FCommandLine::Get(), TEXT("AntNoRag")); return b; }
	UPrimitiveComponent* BodyOf(AActor* A) { return A ? Cast<UPrimitiveComponent>(A->GetRootComponent()) : nullptr; }
}

// ---------------------------------------------------------------------------------------------
// Going down, getting up (server)
// ---------------------------------------------------------------------------------------------

bool AHumanCharacter::StartRag(const FVector& Vel, float MinSeconds, uint8 How, const TCHAR* Why)
{
	if (!HasAuthority() || RagOff() || !bNewBody || Fig == HumanFig::Kid || bAway)
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	RagMin = FMath::Max(RagMin, Now + MinSeconds);
	if (Act.Kind == HumanAct::Rag)
	{
		for (int32 p = 0; p < RP::N; ++p) { Rig.Rag.V[p] += Vel * 0.6f; }   // knocked about while he is down
		return true;
	}
	RagVel = Vel;
	bSpraying = false; bStompPending = false; bCharging = false; bTowel = false;
	FallImpactAt = -1.f;
	ReleaseGrip(0, FVector::ZeroVector); ReleaseGrip(1, FVector::ZeroVector);
	if (Held)
	{
		AKitchenLoot* L = Held;
		Held = nullptr;
		if (IsValid(L) && L->bHeld) { L->Throw(Vel * 0.6f + FVector(0.f, 0.f, 1500.f)); }
	}
	if (Act.Kind == HumanAct::Sit) { SitFrom = FVector::ZeroVector; }
	StartAct(HumanAct::Rag, How, GetActorLocation());
	AntAudio::Everyone(this, EAntSfx::HumanGrumble, GetActorLocation() + FVector(0.f, 0.f, 1200.f), 1.1f);
	UE_LOG(LogTemp, Display, TEXT("ANTRAG %s goes down at %s: %s, vel %s"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), *GetActorLocation().ToCompactString(), Why, *Vel.ToCompactString());
	return true;
}

FVector AHumanCharacter::RagStandSpot(const FVector& From) const
{
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const float R = Cap->GetScaledCapsuleRadius(), H = Cap->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanRagUp), false, this);
	for (const auto& Ig : Cap->GetMoveIgnoreComponents()) { Q.AddIgnoredComponent(Ig); }
	float Z = (float)GetActorLocation().Z;
	// (v15.6) off the table he fell from: he gets up from the floor he lies on
	FHitResult Under;
	if (GetWorld()->LineTraceSingleByObjectType(Under, From + FVector(0.f, 0.f, 150.f), From - FVector(0.f, 0.f, 4000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && Under.ImpactPoint.Z + H + 6.f < Z - 60.f) { Z = (float)Under.ImpactPoint.Z + H + 6.f; }
	for (float D = 0.f; D <= 3200.f; D += 260.f)
	{
		const int32 N = D < 1.f ? 1 : 12;
		for (int32 i = 0; i < N; ++i)
		{
			const float A = 2.f * PI * i / N;
			const FVector P(From.X + FMath::Cos(A) * D, From.Y + FMath::Sin(A) * D, Z);
			if (GetWorld()->OverlapBlockingTestByChannel(P + FVector(0.f, 0.f, 230.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R * 0.9f, H - 230.f), Q)) { continue; }
			// not through a wall: from where he lies to there nothing big stands at hip height
			if (D > 1.f && GetWorld()->LineTraceTestByChannel(FVector(From.X, From.Y, Z), P, ECC_Pawn, Q)) { continue; }
			return P;
		}
	}
	return RagFrom;
}

void AHumanCharacter::RagGetUp()
{
	const FVector P = RagStandSpot(Rig.Rag.X[RP::Pel]);
	SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	bRagPass = true;
	StartAct(HumanAct::RagUp, 0, P);
	bRagPass = false;
	NextFallTime = GetWorld()->GetTimeSeconds() + (IsPlayerControlled() ? 0.5f : 12.f);
	UE_LOG(LogTemp, Display, TEXT("ANTRAG gets up at %s"), *P.ToCompactString());
}

// ---------------------------------------------------------------------------------------------
// The simulation (every machine, from the end of PoseBody)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::RagLayer(float Dt)
{
	if (RagOff() || !bNewBody || Fig == HumanFig::Kid || Dt < 1.e-4f)
	{
		return;
	}
	using namespace HumanSeg;
	UWorld* W = GetWorld();
	FHumanRig& R = Rig;
	FHumanRag& G = R.Rag;
	UCharacterMovementComponent* CM = GetCharacterMovement();
	UCapsuleComponent* Cap = GetCapsuleComponent();
	const bool bAuth = HasAuthority();
	const bool bRag = Act.Kind == HumanAct::Rag && ActTime() >= 0.f;
	const bool bUp = Act.Kind == HumanAct::RagUp && ActTime() >= 0.f && ActTime() < RagUpDur;
	const bool bPlayer = IsPlayerControlled() || (GetPlayerState() != nullptr && Fig == HumanFig::Dad);
	const bool bLive = bRag || bUp || (Fig == HumanFig::Dad && (bPlayer || Rage >= 2 || bDevPuppet || DevInputUntil > W->GetTimeSeconds() || HandBits != 0));
	if (!bLive)
	{
		G.bInit = false;
		if (G.bDown) { EndRag(); }
		return;
	}
	const FTransform Body = BodyFrame();
	const float FK = FigScale;
	const TConstArrayView<FHumanSegDef> Defs = HumanBody::Segs(Fig);

	// ---- the pose the animation wants, world
	FVector S0[HumanSeg::Count];
	FQuat Q0[HumanSeg::Count];
	for (int32 i = 0; i < HumanSeg::Count; ++i)
	{
		S0[i] = Body.TransformPosition(R.SegPos[i]);
		Q0[i] = Body.GetRotation() * R.SegRot[i];
	}
	FVector T0[RP::N];
	T0[RP::Pel] = S0[Pelvis]; T0[RP::HipL] = S0[ThighL]; T0[RP::HipR] = S0[ThighR]; T0[RP::Chs] = S0[Chest]; T0[RP::Nck] = S0[Neck];
	T0[RP::Hed] = S0[Head] + Q0[Head].RotateVector(FVector(0.f, 0.f, 330.f * FK));
	T0[RP::ShL] = S0[UpperArmL]; T0[RP::ShR] = S0[UpperArmR]; T0[RP::ElL] = S0[ForearmL]; T0[RP::ElR] = S0[ForearmR]; T0[RP::WrL] = S0[HandL]; T0[RP::WrR] = S0[HandR];
	T0[RP::KnL] = S0[ShinL]; T0[RP::KnR] = S0[ShinR]; T0[RP::AnL] = S0[FootL]; T0[RP::AnR] = S0[FootR];
	const FVector ToeL(255.f * FK, 0.f, -90.f * FK);
	T0[RP::ToL] = S0[FootL] + Q0[FootL].RotateVector(ToeL); T0[RP::ToR] = S0[FootR] + Q0[FootR].RotateVector(ToeL);

	if (bUp && bLay) { RiseLayer(Body, S0, Q0); return; }
	const bool bJump = G.bInit && FVector::DistSquared(T0[RP::Pel], G.T[RP::Pel]) > FMath::Square(1500.f) && !bRag && !bUp;
	if (!G.bInit || bJump)
	{
		FVector Rs[RP::N];
		auto J = [&](int32 Seg) { return Defs[Seg].Joint * FK; };
		Rs[RP::Pel] = J(Pelvis); Rs[RP::HipL] = J(ThighL); Rs[RP::HipR] = J(ThighR); Rs[RP::Chs] = J(Chest); Rs[RP::Nck] = J(Neck); Rs[RP::Hed] = J(Head) + FVector(0.f, 0.f, 330.f * FK);
		Rs[RP::ShL] = J(UpperArmL); Rs[RP::ShR] = J(UpperArmR); Rs[RP::ElL] = J(ForearmL); Rs[RP::ElR] = J(ForearmR); Rs[RP::WrL] = J(HandL); Rs[RP::WrR] = J(HandR);
		Rs[RP::KnL] = J(ShinL); Rs[RP::KnR] = J(ShinR); Rs[RP::AnL] = J(FootL); Rs[RP::AnR] = J(FootR); Rs[RP::ToL] = J(FootL) + ToeL; Rs[RP::ToR] = J(FootR) + ToeL;
		for (int32 p = 0; p < RP::N; ++p) { G.Rest[p] = Rs[p]; G.X[p] = T0[p]; G.T[p] = T0[p]; G.V[p] = GetVelocity(); }
		G.bInit = true;
		G.CapVel = GetVelocity();
		G.Acc = FVector::ZeroVector;
	}

	// ---- the moment he goes down, on this machine
	if (bRag && G.Seen != Act.Start)
	{
		G.Seen = Act.Start;
		G.bDown = true;
		G.StillFor = 0.f;
		RagFrom = GetActorLocation();
		G.Floor = FeetZ();
		bLay = false;
		const FVector RV = FVector(RagVel);
		for (int32 p = 0; p < RP::N; ++p)
		{
			const bool bLow = p == RP::AnL || p == RP::AnR || p == RP::ToL || p == RP::ToR || p == RP::KnL || p == RP::KnR;
			const bool bHigh = p == RP::Hed || p == RP::Nck || p == RP::Chs || p == RP::ShL || p == RP::ShR;
			// 0 tripped: the top goes on, the feet stay; 1 slipped: the feet shoot out; 2 a dive: all of him; 3 he just gives way
			const float K = Act.Arg == 0 ? (bLow ? 0.35f : bHigh ? 1.25f : 0.9f) : Act.Arg == 1 ? (bLow ? 2.1f : bHigh ? 0.1f : 0.8f) : 1.f;
			G.V[p] = G.V[p].GetClampedToMaxSize(2500.f) * 0.5f + RV * K + (Act.Arg == 1 && bLow ? FVector(0.f, 0.f, 1700.f) : FVector::ZeroVector);
			if (Act.Arg == 2)
			{
				// a dive: he lays himself out flat, arms first
				const FVector DF = RV.GetSafeNormal2D();
				const bool bHand = p == RP::ElL || p == RP::ElR || p == RP::WrL || p == RP::WrR;
				G.V[p] += bLow ? FVector(0.f, 0.f, 1500.f) - DF * 350.f : bHigh ? DF * 900.f - FVector(0.f, 0.f, 500.f) : bHand ? DF * 2600.f + FVector(0.f, 0.f, 500.f) : FVector::ZeroVector;
			}
		}
		Cap->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		CM->StopMovementImmediately();
		if (bAuth || IsLocallyControlled()) { CM->DisableMovement(); }
		static const bool bOldRag = FParse::Param(FCommandLine::Get(), TEXT("AntOldRag"));
		if (!bOldRag)
		{
			// v15.18: from here on he is fifteen bodies of the engine (HumanWeight.cpp)
			EndBodies();
			FTransform Sg[HumanSeg::Count];
			for (int32 i = 0; i < HumanSeg::Count; ++i) { Sg[i] = FTransform(Segs[i]->GetComponentQuat(), Segs[i]->GetComponentLocation()); }
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; SP.ObjectFlags |= RF_Transient;
			Bodies = W->SpawnActor<AHumanBodies>(AHumanBodies::StaticClass(), FTransform::Identity, SP);
			if (Bodies)
			{
				Bodies->Begin(this, Sg, G.V);
				if (W->GetTimeSeconds() - BlowTime < 0.25f) { Bodies->Push(BlowAt, BlowDir * BlowHard); }
				for (int32 p = 0; p < RP::N; ++p) { RagLastV[p] = G.V[p]; }
			}
		}
	}
	if (bRag && Bodies) { RagBodies(Dt); return; }
	if (!bRag && Bodies) { EndBodies(); }
	if (!bRag && !bUp && G.bDown) { EndRag(); }

	// ---- the muscles: 1 on his feet, 0 loose, coming back while he gets up
	const float M = bRag ? 0.f : bUp ? FMath::Pow(FMath::Clamp(ActTime() / (RagUpDur * 0.85f), 0.f, 1.f), 3.f) : 1.f;
	const bool bLoose = M < 0.999f;

	// ---- the hands: where each one is wanted
	FVector T[RP::N];
	for (int32 p = 0; p < RP::N; ++p) { T[p] = T0[p]; }
	bool bPin[2] = { false, false };
	bool bArm[2] = { false, false };
	bool bWind[2] = { false, false };   // the button is down, it is not a reach yet: the fist goes back (HumanFeel.cpp)
	const float LU = (float)FVector::Dist(G.Rest[RP::ShL], G.Rest[RP::ElL]), LF = (float)FVector::Dist(G.Rest[RP::ElL], G.Rest[RP::WrL]);
	const FVector Fwd = Body.GetUnitAxis(EAxis::X), Right = Body.GetUnitAxis(EAxis::Y);
	const float Now = W->GetTimeSeconds();
	FVector Lean = FVector::ZeroVector;
	float Down = 0.f;
	for (int32 s = 0; s < 2; ++s)
	{
		const bool bReach = (HandBits >> s) & 1, bGrip = (HandBits >> (s + 2)) & 1;
		const float PT = Now - PunchAt[s];
		const bool bPunch = PT >= 0.f && PT < 0.30f;
		bWind[s] = !bPunch && !bReach && !bGrip && !bRag && HandDownAt[s] >= 0.f && IsLocallyControlled();
		if (bWind[s]) { bArm[s] = true; continue; }
		if ((!bReach && !bGrip && !bPunch) || bRag) { continue; }
		const FVector Sh = T0[RP::ShL + s];
		const FVector Goal = bPunch ? PunchTo[s] : bGrip ? FVector(s == 0 ? GripAtL : GripAtR) : FVector(s == 0 ? HandGoalL : HandGoalR);
		if (Goal.IsZero()) { continue; }
		const FVector D = Goal - Sh;
		const float Far = (float)D.Size(), Reach = (LU + LF) * 0.97f;
		// too far for the arm alone: the shoulders go after it; low: he bends and squats
		const float Over = FMath::Clamp(Far - Reach * 0.85f, 0.f, 900.f * FK) * (bPunch ? 0.5f : 0.75f);
		Lean += D.GetSafeNormal() * Over * (bReach && !bGrip && HandAim.SizeSquared() > 36.f ? 0.45f : 1.f);
		Down = FMath::Max(Down, FMath::Clamp((float)(Sh.Z - Goal.Z) - Reach * 0.9f, 0.f, 800.f * FK));
		bArm[s] = true;
		bPin[s] = bGrip;
	}
	if (!Lean.IsNearlyZero() || Down > 1.f)
	{
		Lean = Lean.GetClampedToMaxSize(1000.f * FK);
		const FVector HipOff = Lean * FVector(0.22f, 0.22f, 0.f) - FVector(0.f, 0.f, Down * 0.75f);
		// the back bends at the hips: the trunk turns about the pelvis towards what he reaches for
		const FVector Up0 = T[RP::Chs] - T[RP::Pel];
		const FQuat Bow = FQuat::FindBetweenVectors(Up0, Up0 + Lean * FVector(0.75f, 0.75f, 0.35f) + Fwd * Down * 0.55f);
		const FVector Pel0 = T[RP::Pel];
		for (int32 p : { (int32)RP::Pel, (int32)RP::HipL, (int32)RP::HipR }) { T[p] += HipOff; }
		for (int32 p : { (int32)RP::Chs, (int32)RP::Nck, (int32)RP::Hed, (int32)RP::ShL, (int32)RP::ShR, (int32)RP::ElL, (int32)RP::ElR, (int32)RP::WrL, (int32)RP::WrR })
		{
			T[p] = Pel0 + HipOff + Bow.RotateVector(T[p] - Pel0);
		}
		const float LT = (float)FVector::Dist(G.Rest[RP::HipL], G.Rest[RP::KnL]), LS = (float)FVector::Dist(G.Rest[RP::KnL], G.Rest[RP::AnL]);
		for (int32 s = 0; s < 2; ++s)
		{
			FVector An = T[RP::AnL + s], Pole;
			T[RP::KnL + s] = TwoBone(T[RP::HipL + s], An, LT, LS, Fwd + Right * (s == 0 ? -0.2f : 0.2f), Fwd, Pole);
		}
	}
	for (int32 s = 0; s < 2; ++s)
	{
		if (!bArm[s]) { continue; }
		const float PT = Now - PunchAt[s];
		const bool bPunch = PT >= 0.f && PT < 0.30f;
		FVector Goal = bPunch ? PunchTo[s] : bPin[s] ? FVector(s == 0 ? GripAtL : GripAtR) : FVector(s == 0 ? HandGoalL : HandGoalR);
		if (bPunch && PT < 0.06f) { Goal = T[RP::ShL + s] - Fwd * 260.f * FK - FVector(0.f, 0.f, 150.f * FK); }   // a short wind-up
		if (bWind[s]) { Goal = T[RP::ShL + s] - Fwd * 230.f * FK - FVector(0.f, 0.f, 170.f * FK) + Right * (s == 0 ? -170.f : 170.f) * FK; }
		FVector Pole;
		T[RP::ElL + s] = TwoBone(T[RP::ShL + s], Goal, LU, LF, FVector(0.f, 0.f, -0.8f) + Right * (s == 0 ? -0.6f : 0.6f) - Fwd * 0.2f, -FVector::UpVector, Pole);
		T[RP::WrL + s] = Goal;
	}

	for (int32 s = 0; s < 2; ++s)
	{
		if (!IsBroken(2 + s) || bRag) { continue; }
		// the shin gives inwards under him, he keeps his weight off it
		const float O = IsOpenBreak(2 + s) ? 1.f : 0.55f;
		T[RP::KnL + s] += (Right * (s == 0 ? 210.f : -210.f) - Fwd * 90.f) * FK * O;
		const FVector Off = (Right * (s == 0 ? 95.f : -95.f) - FVector(0.f, 0.f, 120.f)) * FK * O;
		for (int32 p : { (int32)RP::Pel, (int32)RP::HipL, (int32)RP::HipR, (int32)RP::Chs, (int32)RP::Nck, (int32)RP::Hed, (int32)RP::ShL, (int32)RP::ShR }) { T[p] += Off; }
	}

	// ---- the push of his own acceleration
	const FVector CapV = bRag ? FVector::ZeroVector : GetVelocity();
	const FVector AccRaw = ((CapV - G.CapVel) / Dt).GetClampedToMaxSize(7000.f);
	G.CapVel = CapV;
	G.Acc = FMath::Lerp(G.Acc, AccRaw, FMath::Min(1.f, Dt * 12.f));
	const bool bStrike = !bRag && !bUp && IsBodyBusy();   // a stomp, a swing, a kick: the limbs go exactly where they must
	const float Flop = 0.22f * (bStrike ? 0.5f : 1.f);   // (v15.18: hardly any, he is not made of rubber)

	float Rest[UE_ARRAY_COUNT(GLinks)];
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(GLinks); ++i)
	{
		const float Std = (float)FVector::Dist(G.Rest[GLinks[i].A], G.Rest[GLinks[i].B]);
		Rest[i] = FMath::Lerp(Std, (float)FVector::Dist(T0[GLinks[i].A], T0[GLinks[i].B]), M);
	}
	float Inv[RP::N];
	for (int32 p = 0; p < RP::N; ++p)
	{
		const bool bFoot = p >= RP::AnL;
		Inv[p] = (bFoot && !bLoose) ? 0.f : GInv[p];
	}
	for (int32 s = 0; s < 2; ++s) { if (bPin[s] && !bLoose) { Inv[RP::WrL + s] = 0.f; } }

	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanRagSim), false, this);
	FCollisionResponseParams Resp;
	Resp.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	const bool bCollide = bLoose && M < 0.35f;
	if (bCollide)
	{
		for (const auto& Ig : Cap->GetMoveIgnoreComponents()) { Q.AddIgnoredComponent(Ig); }
	}
	// He squirms: the player's keys push the loose body about (more with something under it).
	const FVector Squirm = bRag && !bManDead ? FVector(RagInput).GetClampedToMaxSize(1.f) * (Now - G.TouchAt < 0.12f ? (CantStand() ? 11000.f : 6200.f) : 1700.f) : FVector::ZeroVector;

	const bool bCrawl = bRag && !bManDead && (CantStand() || (bKnockedOut && Fig == HumanFig::Grandma)) && !FVector(RagInput).IsNearlyZero();
	const float DtC = FMath::Min(Dt, 0.05f);
	if (!bManDead) { DeadSince = -1.f; } else if (DeadSince < 0.f) { DeadSince = Now; }
	const float Throes = (bManDead && bRag && Now - DeadSince < 5.f && !((LostLimbs >> 4) & 1)) ? FMath::Square(1.f - (Now - DeadSince) / 5.f) * (FMath::PerlinNoise1D(Now * 2.3f) > -0.05f ? 1.f : 0.f) : 0.f;   // the last of it goes through the limbs
	// the blow sticks in what it hit: for a blink nothing of him moves (the points only go along with the capsule)
	const bool bStuck = !bLoose && InHitStop();
	if (bStuck)
	{
		const FVector Mv = GetVelocity() * Dt;
		for (int32 p = 0; p < RP::N; ++p) { G.X[p] += Mv; }
		for (int32 s = 0; s < 2; ++s) { PunchAt[s] += Dt; }
	}
	const int32 Sub = bStuck ? 0 : FMath::Clamp(FMath::CeilToInt(DtC * 120.f), 1, 6);
	const float h = DtC / FMath::Max(1, Sub);
	const FVector TPrevPel = G.T[RP::Pel];
	FVector TV[RP::N];
	for (int32 p = 0; p < RP::N; ++p) { TV[p] = ((T[p] - G.T[p]) / Dt).GetClampedToMaxSize(7000.f); }
	for (int32 k = 0; k < Sub; ++k)
	{
		const float Back = Dt * (1.f - (k + 1.f) / Sub);
		FVector P0[RP::N];
		for (int32 p = 0; p < RP::N; ++p)
		{
			P0[p] = G.X[p];
			const FVector Tk = T[p] - TV[p] * Back;
			if (Inv[p] == 0.f) { G.X[p] = Tk; G.V[p] = TV[p]; continue; }
			FVector A = FVector::ZeroVector;
			if (bLoose) { A.Z -= RagGravity * (1.f - M); }
			if (Throes > 0.f && p >= RP::ElL && p <= RP::AnR) { A += FVector(FMath::PerlinNoise1D(Now * 13.f + p * 7.3f), FMath::PerlinNoise1D(Now * 13.f + p * 3.1f + 50.f), 0.6f * FMath::PerlinNoise1D(Now * 13.f + p * 5.7f + 90.f)) * 26000.f * Throes; }
			if (M > 0.f)
			{
				FMuscle Mu = GMus[p];
				const int32 Side = (p == RP::ElL || p == RP::WrL) ? 0 : (p == RP::ElR || p == RP::WrR) ? 1 : -1;
				if (Side >= 0 && bArm[Side])
				{
					const bool bPunch = Now - PunchAt[Side] < 0.30f;
					Mu.W = bPunch ? 38.f : bWind[Side] ? 26.f : 22.f; Mu.Z = 0.7f; Mu.Throw = 1.f;
				}
				else
				{
					Mu.W = FMath::Lerp(32.f, Mu.W, Flop); Mu.Z = FMath::Lerp(1.f, Mu.Z, Flop); Mu.Throw *= Flop;
				}
				const int32 Bs = (p == RP::ElL || p == RP::WrL) ? 0 : (p == RP::ElR || p == RP::WrR) ? 1 : -1;
				if (Bs >= 0 && IsBroken(Bs))
				{
					// open: it hangs and swings; closed: weak
					if (IsOpenBreak(Bs)) { Mu.W = p == RP::ElL || p == RP::ElR ? 5.f : 1.2f; Mu.Z = 0.25f; Mu.Throw *= 1.6f; A.Z -= RagGravity * 0.8f * M; }
					else { Mu.W *= 0.5f; }
				}
				A += ((Tk - G.X[p]) * Mu.W * Mu.W + (TV[p] - G.V[p]) * 2.f * Mu.Z * Mu.W) * M - G.Acc * Mu.Throw * M;
			}
			if (p == RP::Pel || p == RP::Chs || p == RP::HipL || p == RP::HipR || p == RP::ShL || p == RP::ShR)
			{
				if (!bCrawl) { A += Squirm; }
				else if (Now - G.TouchAt < 0.2f)
				{
					// he cannot stand: he drags himself along the floor, pull by pull, chest first
					const float Pull = 0.35f + 0.65f * FMath::Max(0.f, FMath::Sin(Now * 5.f));
					const FVector Go = FVector(RagInput).GetClampedToMaxSize2D(1.f) * 2900.f * Pull;
					const float Kc = (p == RP::Chs || p == RP::ShL || p == RP::ShR) ? 16.f : 10.f;
					A.X += (Go.X - G.V[p].X) * Kc; A.Y += (Go.Y - G.V[p].Y) * Kc;
				}
			}
			G.V[p] += A * h;
			if (bLoose) { G.V[p] *= 1.f - 0.35f * h; G.V[p] = G.V[p].GetClampedToMaxSize(bUp ? 5200.f : 9000.f); }
			G.X[p] += G.V[p] * h;
		}
		// somebody's hand has him by a point of his body
		if (G.PinPoint >= 0 && Now < G.PinUntil) { G.X[G.PinPoint] += (G.PinAt - G.X[G.PinPoint]) * 0.45f; }
		for (int32 It = 0; It < 9; ++It)
		{
			for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(GLinks); ++i)
			{
				const int32 A = GLinks[i].A, B = GLinks[i].B;
				const float Wt = Inv[A] + Inv[B];
				if (Wt <= 0.f) { continue; }
				const FVector D = G.X[B] - G.X[A];
				const float L = FMath::Max(1.f, (float)D.Size());
				const FVector C = D * ((L - Rest[i]) / L / Wt);
				G.X[A] += C * Inv[A]; G.X[B] -= C * Inv[B];
			}
			if (!bLoose) { continue; }
			for (const FRange& Rg : GRanges)
			{
				const float Std = (float)FVector::Dist(G.Rest[Rg.A], G.Rest[Rg.B]);
				const FVector D = G.X[Rg.B] - G.X[Rg.A];
				const float L = FMath::Max(1.f, (float)D.Size());
				const float Want = FMath::Clamp(L, Std * Rg.Min, Std * Rg.Max);
				if (FMath::IsNearlyEqual(L, Want, 0.5f)) { continue; }
				const FVector C = D * ((L - Want) / L / (Inv[Rg.A] + Inv[Rg.B]) * 0.6f);
				G.X[Rg.A] += C * Inv[Rg.A]; G.X[Rg.B] -= C * Inv[Rg.B];
			}
			// knees fold forward, elbows back
			const FVector Hy = (G.X[RP::HipR] - G.X[RP::HipL]).GetSafeNormal(), Up = (G.X[RP::Chs] - G.X[RP::Pel]).GetSafeNormal();
			const FVector Fr = FVector::CrossProduct(Hy, Up).GetSafeNormal();
			// every correction is shared by both sides of the joint by their weight, so the limits never push him along by themselves
			auto Hinge = [&](int32 A, int32 M, int32 B, float C, const FVector& N, float K)
			{
				const float Lam = C * K / (Inv[M] + 0.25f * (Inv[A] + Inv[B]));
				G.X[M] -= N * Lam * Inv[M]; G.X[A] += N * Lam * 0.5f * Inv[A]; G.X[B] += N * Lam * 0.5f * Inv[B];
			};
			auto Pair = [&](int32 A, int32 B, float C, const FVector& N, float K)
			{
				const float Lam = C * K / (Inv[A] + Inv[B]);
				G.X[B] -= N * Lam * Inv[B]; G.X[A] += N * Lam * Inv[A];
			};
			for (int32 s = 0; s < 2; ++s)
			{
				const float Kd = (float)FVector::DotProduct(G.X[RP::KnL + s] - (G.X[RP::HipL + s] + G.X[RP::AnL + s]) * 0.5f, Fr);
				if (Kd < 0.f && !IsBroken(2 + s)) { Hinge(RP::HipL + s, RP::KnL + s, RP::AnL + s, Kd, Fr, 0.7f); }
				const float Ed = (float)FVector::DotProduct(G.X[RP::ElL + s] - (G.X[RP::ShL + s] + G.X[RP::WrL + s]) * 0.5f, Fr);
				if (Ed > 0.f && !IsBroken(s)) { Hinge(RP::ShL + s, RP::ElL + s, RP::WrL + s, Ed, Fr, 0.6f); }
				// the thigh: not far behind the trunk, not out to the side like a doll's; the upper arm goes behind him only so far
				const float Lt = (float)FVector::Dist(G.Rest[RP::HipL], G.Rest[RP::KnL]), La = (float)FVector::Dist(G.Rest[RP::ShL], G.Rest[RP::ElL]);
				const FVector Side = Hy * (s == 0 ? -1.f : 1.f);
				const FVector Th = G.X[RP::KnL + s] - G.X[RP::HipL + s];
				const float Bk = (float)FVector::DotProduct(Th, Fr) + 0.38f * Lt, Os = (float)FVector::DotProduct(Th, Side);
				if (Bk < 0.f) { Pair(RP::HipL + s, RP::KnL + s, Bk, Fr, 0.35f); }
				if (Os > 0.72f * Lt) { Pair(RP::HipL + s, RP::KnL + s, Os - 0.72f * Lt, Side, 0.35f); }
				if (Os < -0.42f * Lt) { Pair(RP::HipL + s, RP::KnL + s, Os + 0.42f * Lt, Side, 0.35f); }
				const float Ab = (float)FVector::DotProduct(G.X[RP::ElL + s] - G.X[RP::ShL + s], Fr) + 0.62f * La;
				if (Ab < 0.f) { Pair(RP::ShL + s, RP::ElL + s, Ab, Fr, 0.35f); }
			}
		}
		for (int32 p = 0; p < RP::N; ++p)
		{
			if (Inv[p] == 0.f) { continue; }
			G.V[p] = ((G.X[p] - P0[p]) / h).GetClampedToMaxSize(bLoose ? 9000.f : 60000.f);
			const bool bGone = LostLimbs != 0 && ((p == RP::Hed && (LostLimbs & 16)) || (p == RP::WrL && (LostLimbs & 1)) || (p == RP::WrR && (LostLimbs & 2)) || ((p == RP::AnL || p == RP::ToL) && (LostLimbs & 4)) || ((p == RP::AnR || p == RP::ToR) && (LostLimbs & 8)));
			if (!bCollide || GRad[p] <= 0.f || bGone) { continue; }
			const float Ra = GRad[p] * FK;
			FHitResult Hit;
			const FVector To = G.X[p];
			if ((To - P0[p]).SizeSquared() > 1.f && W->SweepSingleByChannel(Hit, P0[p], To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Ra), Q, Resp))
			{
				UPrimitiveComponent* C = Hit.GetComponent();
				AActor* HA = Hit.GetActor();
				if (C && (C->ComponentHasTag(TEXT("AntsOnly")) || Cast<AKitchenLoot>(HA) || Cast<AKitchenProp>(HA)))
				{
					// small stuff is swept aside, not landed on
					Q.AddIgnoredComponent(C);
					if (bAuth)
					{
						if (AKitchenLoot* L = Cast<AKitchenLoot>(HA)) { L->Kick(G.V[p] * 0.7f + FVector(0.f, 0.f, 300.f), Hit.ImpactPoint); }
						else if (AKitchenProp* Pr = Cast<AKitchenProp>(HA)) { Pr->Jolt(G.V[p] * 0.7f + FVector(0.f, 0.f, 300.f), this); }
					}
				}
				else
				{
					const FVector N = Hit.bStartPenetrating ? (Hit.Normal.IsNearlyZero() ? FVector::UpVector : FVector(Hit.Normal)) : FVector(Hit.ImpactNormal);
					G.X[p] = Hit.bStartPenetrating ? P0[p] + N * FMath::Min(Hit.PenetrationDepth + 2.f, 60.f) : FVector(Hit.Location) + N * 1.5f;
					const float Vn = -(float)FVector::DotProduct(G.V[p], N);
					if (Vn > 0.f)
					{
						const FVector Before = G.V[p];
						const FVector Tan = G.V[p] + N * Vn;
						G.V[p] = Tan * (1.f - FMath::Min(0.5f, 9.f * h)) + N * Vn * (Vn > 900.f ? 0.24f : 0.f);
						G.TouchAt = Now;
						if (Vn > 700.f) { RagImpact(p, Hit, Before, N, Vn); }
					}
				}
			}
			if (G.X[p].Z < G.Floor + Ra * 0.75f)
			{
				// never through the floor
				G.X[p].Z = G.Floor + Ra * 0.75f;
				if (G.V[p].Z < 0.f) { G.V[p].Z *= -0.15f; G.V[p].X *= 0.94f; G.V[p].Y *= 0.94f; }
				G.TouchAt = Now;
			}
			if (G.X[p].ContainsNaN() || G.V[p].ContainsNaN()) { G.bInit = false; return; }
		}
	}
	for (int32 p = 0; p < RP::N; ++p) { G.T[p] = T[p]; if (!bLoose && Inv[p] > 0.f) { G.V[p] = G.V[p].GetClampedToMaxSize(12000.f); } }

	// ---- the capsule goes with him; the clients keep to the server's pelvis
	if (bRag)
	{
		if (bAuth) { RagPos = G.X[RP::Pel]; }
		else if (!FVector(RagPos).IsZero())
		{
			const FVector E = FVector(RagPos) - G.X[RP::Pel];
			if (E.Size() > 160.f) { for (int32 p = 0; p < RP::N; ++p) { G.X[p] += E * FMath::Min(1.f, Dt * (E.Size() > 1500.f ? 14.f : 4.f)); } }
		}
		if (bAuth || IsLocallyControlled())
		{
			SetActorLocation(FVector(G.X[RP::Pel].X, G.X[RP::Pel].Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		}
		R.Feet[0].bInit = R.Feet[1].bInit = false;
		if (bAuth)
		{
			const bool bStill = G.V[RP::Pel].Size() < 450.f && G.V[RP::Chs].Size() < 550.f;
			G.StillFor = bStill ? G.StillFor + Dt : 0.f;
			const float Ta = ActTime();
			const bool bWish = IsPlayerControlled() ? (G.StillFor > 0.12f && Ta > 0.75f && (!FVector(RagInput).IsNearlyZero() || bRagWish || Ta > 3.5f)) : G.StillFor > 0.5f;
			if (!bManDead && Now >= RagMin && !CantStand() && (bWish || Ta > 8.f + (RagMin - Act.Start))) { bRagWish = false; RagGetUp(); }
		}
	}

	// ---- the segments follow the points
	const FTransform B2 = BodyFrame();
	auto D0 = [&](int32 A, int32 B) { return (T0[B] - T0[A]).GetSafeNormal(); };
	auto D1 = [&](int32 A, int32 B) { return (G.X[B] - G.X[A]).GetSafeNormal(); };
	const FQuat dPel = Frame(D1(RP::HipL, RP::HipR), D1(RP::Pel, RP::Chs)) * Frame(D0(RP::HipL, RP::HipR), D0(RP::Pel, RP::Chs)).Inverse();
	const FQuat dChs = Frame(D1(RP::ShL, RP::ShR), D1(RP::Chs, RP::Nck)) * Frame(D0(RP::ShL, RP::ShR), D0(RP::Chs, RP::Nck)).Inverse();
	const FQuat dHed = Swing(dChs, D0(RP::Nck, RP::Hed), D1(RP::Nck, RP::Hed));
	auto Put = [&](int32 Seg, const FVector& P, const FQuat& dQ)
	{
		if (P.ContainsNaN() || dQ.ContainsNaN()) { return; }
		R.SegPos[Seg] = B2.InverseTransformPosition(P);
		R.SegRot[Seg] = (B2.GetRotation().Inverse() * dQ * Q0[Seg]).GetNormalized();
		Segs[Seg]->SetRelativeLocationAndRotation(R.SegPos[Seg], R.SegRot[Seg]);
	};
	Put(Pelvis, G.X[RP::Pel], dPel);
	Put(Belly, G.X[RP::Pel] + dPel.RotateVector(S0[Belly] - S0[Pelvis]), FQuat::Slerp(dPel, dChs, 0.5f));
	Put(Chest, G.X[RP::Chs], dChs);
	Put(Neck, G.X[RP::Nck], FQuat::Slerp(dChs, dHed, 0.6f));
	Put(Head, G.X[RP::Nck] + dHed.RotateVector(S0[Head] - S0[Neck]), dHed);
	for (int32 s = 0; s < 2; ++s)
	{
		const int32 Ua = s == 0 ? UpperArmL : UpperArmR, Th = s == 0 ? ThighL : ThighR;
		const FQuat dU = Swing(dChs, D0(RP::ShL + s, RP::ElL + s), D1(RP::ShL + s, RP::ElL + s));
		const FQuat dF = Swing(dU, D0(RP::ElL + s, RP::WrL + s), D1(RP::ElL + s, RP::WrL + s));
		Put(Ua, G.X[RP::ShL + s], dU);
		Put(Ua + 1, G.X[RP::ElL + s], dF);
		Put(Ua + 2, G.X[RP::WrL + s], dF);
		Put(Ua + 3, G.X[RP::WrL + s] + dF.RotateVector(S0[Ua + 3] - S0[Ua + 2]), dF);
		const FQuat dT = Swing(dPel, D0(RP::HipL + s, RP::KnL + s), D1(RP::HipL + s, RP::KnL + s));
		const FQuat dS = Swing(dT, D0(RP::KnL + s, RP::AnL + s), D1(RP::KnL + s, RP::AnL + s));
		Put(Th, G.X[RP::HipL + s], dT);
		Put(Th + 1, G.X[RP::KnL + s], dS);
		Put(Th + 2, G.X[RP::AnL + s], Swing(dS, D0(RP::AnL + s, RP::ToL + s), D1(RP::AnL + s, RP::ToL + s)));
	}
}

/** v15.18: up from the floor: he gathers himself on one knee, a hand on the floor, then straightens. Every joint turns, nothing stretches. */
void AHumanCharacter::RiseLayer(const FTransform& Body, const FVector* S0, const FQuat* Q0)
{
	using namespace HumanSeg;
	FHumanRag& G = Rig.Rag;
	const TConstArrayView<FHumanSegDef> D = HumanBody::Segs(Fig);
	const float FK = FigScale, T = FMath::Clamp(ActTime() / RagUpDur, 0.f, 1.f);
	auto Bend = [](float Deg) { return FQuat(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(Deg)); };
	auto Ease = [](float a, float b, float x) { return FMath::SmoothStep(a, b, x); };
	FQuat Kn[HumanSeg::Count];
	for (FQuat& q : Kn) { q = FQuat::Identity; }
	Kn[Belly] = Bend(16.f); Kn[Chest] = Bend(14.f); Kn[Neck] = Bend(-14.f); Kn[Head] = Bend(-12.f);
	Kn[UpperArmL] = Bend(-34.f); Kn[ForearmL] = Bend(-62.f); Kn[UpperArmR] = Bend(-70.f); Kn[ForearmR] = Bend(-16.f); Kn[HandR] = Bend(-40.f);
	Kn[ThighL] = Bend(-112.f); Kn[ShinL] = Bend(96.f); Kn[ThighR] = Bend(-30.f); Kn[ShinR] = Bend(112.f); Kn[FootR] = Bend(38.f);
	const float a = Ease(0.f, 0.56f, T), b = Ease(0.46f, 1.f, T);
	FQuat W[HumanSeg::Count]; FVector P[HumanSeg::Count];
	const FQuat Yaw = FRotator(0.f, Body.Rotator().Yaw, 0.f).Quaternion();
	for (int32 i = 0; i < HumanSeg::Count; ++i)
	{
		const int32 Pa = D[i].Parent;
		if (Pa < 0)
		{
			W[i] = FQuat::Slerp(FQuat::Slerp(LayPel.GetRotation(), Yaw * Bend(34.f), a), Q0[i], b).GetNormalized();
			P[i] = FVector::ZeroVector;
			continue;
		}
		// the trunk comes up first, the limbs a moment later
		const bool bLimb = i >= UpperArmL;
		const float ai = bLimb ? Ease(0.06f, 0.56f, T) : a;
		const FQuat L1 = (Q0[Pa].Inverse() * Q0[i]).GetNormalized();
		W[i] = (W[Pa] * FQuat::Slerp(FQuat::Slerp(LayLocal[i], Kn[i], ai), L1, b)).GetNormalized();
		P[i] = P[Pa] + W[Pa].RotateVector((D[i].Joint - D[Pa].Joint) * FK);
	}
	// what is lowest stands on the floor
	float Low = 1.e9f;
	auto Under = [&](int32 i, const FVector& Off, float R) { if (HasSeg(i)) { Low = FMath::Min(Low, (float)(P[i] + W[i].RotateVector(Off * FK)).Z - R * FK); } };
	Under(FootL, FVector(250.f, 0.f, -100.f), 45.f); Under(FootL, FVector(-70.f, 0.f, -100.f), 45.f); Under(FootR, FVector(250.f, 0.f, -100.f), 45.f); Under(FootR, FVector(-70.f, 0.f, -100.f), 45.f);
	Under(ShinL, FVector::ZeroVector, 105.f); Under(ShinR, FVector::ZeroVector, 105.f); Under(Pelvis, FVector::ZeroVector, 180.f); Under(Chest, FVector(0.f, 0.f, 200.f), 190.f); Under(Head, FVector(0.f, 0.f, 150.f), 180.f);
	Under(HandL, FVector(0.f, 0.f, -120.f), 50.f); Under(HandR, FVector(0.f, 0.f, -120.f), 50.f); Under(ForearmL, FVector::ZeroVector, 70.f); Under(ForearmR, FVector::ZeroVector, 70.f);
	const float Zf = FeetZ() - Low;
	const FVector Pel(FMath::Lerp(LayPel.GetLocation().X, S0[Pelvis].X, Ease(0.05f, 0.9f, T)), FMath::Lerp(LayPel.GetLocation().Y, S0[Pelvis].Y, Ease(0.05f, 0.9f, T)),
		FMath::Lerp(FMath::Lerp((float)LayPel.GetLocation().Z, Zf, Ease(0.f, 0.25f, T)), (float)S0[Pelvis].Z, Ease(0.8f, 1.f, T)));
	for (int32 i = 0; i < HumanSeg::Count; ++i)
	{
		const FVector At = P[i] + Pel;
		if (At.ContainsNaN() || W[i].ContainsNaN()) { return; }
		Rig.SegPos[i] = Body.InverseTransformPosition(At);
		Rig.SegRot[i] = (Body.GetRotation().Inverse() * W[i]).GetNormalized();
		Segs[i]->SetRelativeLocationAndRotation(Rig.SegPos[i], Rig.SegRot[i]);
	}
	G.bInit = false;   // on his feet the muscles start from the pose he has come to
}

void AHumanCharacter::EndBodies() { if (Bodies) { Bodies->Destroy(); Bodies = nullptr; } }

/** v15.18: he is down: the engine's bodies carry him, the points and the segments follow them. */
void AHumanCharacter::RagBodies(float Dt)
{
	using namespace HumanSeg;
	UWorld* W = GetWorld();
	FHumanRag& G = Rig.Rag;
	const float Now = W->GetTimeSeconds(), Ta = ActTime();
	const bool bAuth = HasAuthority();
	// what somebody did to the points since the last frame goes to the bodies
	FVector Dv[AHumanBodies::NumParts]; int32 Nv[AHumanBodies::NumParts] = {};
	for (FVector& d : Dv) { d = FVector::ZeroVector; }
	for (int32 p = 0; p < RP::N; ++p) { const FVector d = G.V[p] - RagLastV[p]; if (d.SizeSquared() > 400.f) { const int32 b = AHumanBodies::PartOfPoint(p); Dv[b] += d; ++Nv[b]; } }
	for (int32 b = 0; b < AHumanBodies::NumParts; ++b) { if (Nv[b] > 0 && Bodies->Has(b)) { Bodies->Part(b)->SetPhysicsLinearVelocity(Dv[b] / Nv[b], true); } }
	if (Carve.IsValid())
	{
		for (int32 s = 0; s < HumanSeg::Count; ++s) { const int32 b = AHumanBodies::PartOfSeg(s); if (b != AHumanBodies::Pelvis && Bodies->Has(b) && s != HumanSeg::Neck && !HasSeg(s)) { Bodies->Drop(b); } }
	}
	// ---- the muscles: the legs give, the hands go out, then he lets go
	const bool bAwake = !bManDead && !bKnockedOut;
	float Tone; uint8 Pose;
	const bool bTouched = Now - G.TouchAt < 0.4f;
	if (bManDead) { Tone = FMath::Max(0.f, 0.45f - Ta * 1.1f); Pose = AHumanBodies::Crouch; }
	else if (!bAwake) { Tone = FMath::Max(0.04f, 0.55f - Ta * 1.0f); Pose = Ta < 0.5f ? AHumanBodies::Crouch : AHumanBodies::Limp; }
	else if (Act.Arg == 3 && Ta < 0.30f) { Tone = 0.75f; Pose = AHumanBodies::Crouch; }
	else if (!bTouched || Ta < 0.35f) { Tone = Act.Arg == 2 ? 0.8f : 0.62f; Pose = AHumanBodies::Brace; }
	else if ((EHumanMood)MoodNet.Mood == EHumanMood::Pain || (EHumanMood)MoodNet.Mood == EHumanMood::Fear) { Tone = 0.34f; Pose = AHumanBodies::Curl; }
	else { Tone = FMath::Max(0.16f, 0.5f - Ta * 0.25f); Pose = AHumanBodies::Limp; }
	Tone = FMath::RoundToFloat(Tone * 20.f) / 20.f;
	Bodies->Drive(Dt, Tone, Pose, FVector(RagVel));
	// ---- held by somebody, crawling, squirming, the last throes
	if (G.PinPoint >= 0 && Now < G.PinUntil)
	{
		const int32 b = AHumanBodies::PartOfPoint(G.PinPoint);
		if (Bodies->Has(b))
		{
			const FVector D = G.PinAt - G.X[G.PinPoint];
			const FVector Want = (D * 9.f).GetClampedToMaxSize(4200.f);
			UPrimitiveComponent* C = Bodies->Part(b);
			C->WakeAllRigidBodies();
			C->AddForceAtLocation((Want - G.V[G.PinPoint]) * 46.f * FMath::Min(30.f, C->GetMass() * 3.f), G.X[G.PinPoint]);
		}
	}
	const FVector In = FVector(RagInput).GetClampedToMaxSize(1.f);
	const bool bCrawl = !bManDead && (CantStand() || (bKnockedOut && Fig == HumanFig::Grandma)) && !In.IsNearlyZero();
	if (!bManDead && !In.IsNearlyZero())
	{
		const float Pull = 0.35f + 0.65f * FMath::Max(0.f, FMath::Sin(Now * 5.f));
		for (int32 b : { (int32)AHumanBodies::Pelvis, (int32)AHumanBodies::Belly, (int32)AHumanBodies::Chest })
		{
			if (!Bodies->Has(b)) { continue; }
			UPrimitiveComponent* C = Bodies->Part(b);
			C->WakeAllRigidBodies();
			if (bCrawl) { if (bTouched) { const FVector Go = In * 2300.f * Pull; const FVector V = C->GetPhysicsLinearVelocity(); C->AddForce(FVector((Go.X - V.X) * 14.f, (Go.Y - V.Y) * 14.f, 0.f), NAME_None, true); } }
			else { C->AddForce(In * (bTouched ? 7000.f : 1700.f), NAME_None, true); }
		}
	}
	if (!bManDead) { DeadSince = -1.f; } else if (DeadSince < 0.f) { DeadSince = Now; }
	if (bManDead && Now - DeadSince < 4.f && HasSeg(HumanSeg::Head))
	{
		const float Th = FMath::Square(1.f - (Now - DeadSince) / 4.f) * (FMath::PerlinNoise1D(Now * 2.3f) > 0.1f ? 1.f : 0.f);
		if (Th > 0.f) { for (int32 b : { (int32)AHumanBodies::FArmL, (int32)AHumanBodies::FArmR, (int32)AHumanBodies::ShinL, (int32)AHumanBodies::ShinR }) { if (Bodies->Has(b)) { Bodies->Part(b)->AddTorqueInRadians(FVector(FMath::PerlinNoise1D(Now * 11.f + b * 7.f), FMath::PerlinNoise1D(Now * 11.f + b * 3.f + 40.f), 0.f) * 60.f * Th, NAME_None, true); } } }
	}
	// ---- read them
	Bodies->Points(G.X, G.V);
	for (int32 p = 0; p < RP::N; ++p) { if (G.X[p].ContainsNaN() || G.V[p].ContainsNaN()) { EndBodies(); G.bInit = false; return; } RagLastV[p] = G.V[p]; G.T[p] = G.X[p]; }
	FTransform Sg[HumanSeg::Count];
	Bodies->Read(Sg);
	if (bAuth) { RagPos = G.X[RP::Pel]; }
	else if (!FVector(RagPos).IsZero())
	{
		const FVector E = FVector(RagPos) - G.X[RP::Pel];
		if (E.Size() > 1500.f) { Bodies->MoveAll(E); }
		else if (E.Size() > 160.f) { for (int32 b = 0; b < AHumanBodies::NumParts; ++b) { if (Bodies->Has(b)) { Bodies->Part(b)->WakeAllRigidBodies(); Bodies->Part(b)->SetPhysicsLinearVelocity(E * FMath::Min(1.f, Dt * 6.f), true); } } }
	}
	if (bAuth || IsLocallyControlled()) { SetActorLocation(FVector(G.X[RP::Pel].X, G.X[RP::Pel].Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics); }
	Rig.Feet[0].bInit = Rig.Feet[1].bInit = false;
	const FTransform B2 = BodyFrame();
	{
		const TConstArrayView<FHumanSegDef> Df = HumanBody::Segs(Fig);
		for (int32 i = 0; i < HumanSeg::Count; ++i) { LayLocal[i] = Df[i].Parent >= 0 ? (Sg[Df[i].Parent].GetRotation().Inverse() * Sg[i].GetRotation()).GetNormalized() : Sg[i].GetRotation(); }
		LayPel = Sg[Pelvis]; bLay = true;
	}
	for (int32 i = 0; i < HumanSeg::Count; ++i)
	{
		Rig.SegPos[i] = B2.InverseTransformPosition(Sg[i].GetLocation());
		Rig.SegRot[i] = (B2.GetRotation().Inverse() * Sg[i].GetRotation()).GetNormalized();
		Segs[i]->SetRelativeLocationAndRotation(Rig.SegPos[i], Rig.SegRot[i]);
	}
	if (bAuth)
	{
		const bool bStill = G.V[RP::Pel].Size() < 500.f && G.V[RP::Chs].Size() < 600.f;
		G.StillFor = bStill ? G.StillFor + Dt : 0.f;
		const bool bWish = IsPlayerControlled() ? (G.StillFor > 0.12f && Ta > 0.9f && (!In.IsNearlyZero() || bRagWish || Ta > 3.5f)) : (G.StillFor > (Fig == HumanFig::Grandma ? 1.6f : 0.9f) && Ta > (Fig == HumanFig::Grandma ? 4.5f : 2.2f));
		if (!bManDead && Now >= RagMin && !CantStand() && (bWish || Ta > 9.f + (RagMin - Act.Start))) { bRagWish = false; RagGetUp(); }
	}
}

void AHumanCharacter::EndRag()
{
	EndBodies();
	Rig.Rag.bDown = false;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (HasAuthority() || IsLocallyControlled()) { GetCharacterMovement()->SetMovementMode(MOVE_Walking); }
}

void AHumanCharacter::RagImpact(int32 P, const FHitResult& Hit, const FVector& Vel, const FVector& N, float Vn)
{
	FHumanRag& G = Rig.Rag;
	const float Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || Now - G.HitAt[P] < 0.14f)
	{
		return;
	}
	G.HitAt[P] = Now;
	UWorld* W = GetWorld();
	const FVector At = Hit.ImpactPoint;
	const float S = FMath::Sqrt(FMath::Max(0.25f, BodyMassK)) * FigScale;
	const float Kg = GKg[P] * S;
	UPrimitiveComponent* C = Hit.GetComponent();
	AActor* A = Hit.GetActor();
	// what he crashed into takes it
	if (N.Z < 0.85f || At.Z > G.Floor + 200.f)
	{
		const FVector J = Vel.GetSafeNormal() * Kg * Vn / AntWreck::UuPerM * 1.6f;
		const float Dmg = FMath::Max(0.f, (Vn - 900.f) / 700.f) * Kg * 0.8f;
		if (AAntWreckBody* Bd = Cast<AAntWreckBody>(A)) { Bd->TakeHit(At, J, Dmg, this); }
		else if (AKitchenFixture* Fx = Cast<AKitchenFixture>(A)) { if (Fx->State == AKitchenFixture::Fixed && Vn > 900.f) { Fx->Fall(Vel.GetSafeNormal2D(), nullptr, TEXT("туша")); } }
		else if (C)
		{
			const int32 Inst = AntWreck::PieceOfComponent(W, C);
			if (Inst >= 0)
			{
				AAntWreckBody* Bd2 = AntWreck::HitPiece(W, Inst, At, J, Dmg, this);
				const AntWreck::FPiece* Pc = AntWreck::PieceOf(W, Inst);
				if (Bd2 && Pc && !Pc->bFixed && Pc->Mass < 60.f && Vn > 1100.f && !Bd2->bAwake) { Bd2->Wake(J, At); }
			}
		}
	}
	BoneLanding(P, Vn, N);   // (HumanBones.cpp)
	if (P == RP::Hed && Vn > 2300.f)
	{
		HeadBang(Vn, N);
	}
	AntAudio::Everyone(this, EAntSfx::SoftThud, At, FMath::Clamp(Vn / 2600.f * (Kg > 30.f ? 1.3f : 0.7f), 0.25f, 1.7f));
	if (Vn > 1000.f) { Feel(EHumanFeel::Land, FMath::Clamp(Vn / 4200.f * (Kg > 14.f ? 1.f : 0.35f), 0.1f, 1.3f), At, -N); }
	// The trunk comes down: whoever is under it, the floor jumps.
	if ((P == RP::Pel || P == RP::Chs) && Vn > 1300.f && Now - G.SlamAt > 0.45f)
	{
		G.SlamAt = Now;
		const float K = FMath::Clamp(Vn / 3600.f, 0.3f, 1.4f) * S;
		if (AAntSwarm* Swarm = AAntSwarm::Get(W)) { Swarm->KillInSphere(At, 420.f * FigScale); }
		int32 Dead = 0;
		for (TActorIterator<AAntCharacter> It(W); It; ++It)
		{
			AAntCharacter* Ant = *It;
			if (!Ant || Ant->bDead || Ant->IsInNest() || InCover(W, Ant->GetActorLocation())) { continue; }
			const FVector To = Ant->GetActorLocation() - At;
			const float D = (float)To.Size();
			if (Ant->GetRiddenHuman() == this)
			{
				if (FMath::FRand() < 0.35f * K) { Ant->ApplyLaunch((FVector(0.f, 0.f, 800.f) + FMath::VRand() * 500.f) * AntKit::SpeedK); }
				continue;
			}
			if (D < 440.f * FigScale) { UGameplayStatics::ApplyDamage(Ant, 400.f, GetController(), this, UDamageType::StaticClass()); ++Dead; }
			else if (D < 1700.f && !Ant->IsAttached())
			{
				const float F = 1.f - D / 1700.f;
				Ant->ApplyLaunch((To.GetSafeNormal2D() * (400.f + 900.f * F) + FVector(0.f, 0.f, 420.f + 500.f * F)) * AntKit::SpeedK * FMath::Min(1.f, K));
			}
		}
		Shockwave(FVector(At.X, At.Y, G.Floor), 2600.f * K, 1.2f * K, TEXT("упал"));
		for (TActorIterator<ACritter> It(W); It; ++It) { if (FVector::Dist2D(It->GetActorLocation(), At) < 5000.f) { It->Scare(At, TEXT("грохот")); } }
		AntSfx::Everyone(this, AntSfx::Stomp, At, FMath::Lerp(0.8f, 0.6f, FMath::Min(1.f, K)));
		MulticastSlam(At, K);
		AntAudio::Everyone(this, EAntSfx::BodyFall, At, FMath::Clamp(0.6f + 0.6f * K, 0.6f, 1.5f));
		if (AAntKitchenGameMode* GM = W->GetAuthGameMode<AAntKitchenGameMode>()) { GM->MakeNoise(At, FMath::Min(1.f, K), AntNoise::Crash, this, nullptr); }
		UE_LOG(LogTemp, Display, TEXT("ANTRAG slam at %s vn %.0f k %.2f: %d ants under him"), *At.ToCompactString(), Vn, K, Dead);
	}
}

void AHumanCharacter::MulticastSlam_Implementation(FVector_NetQuantize At, float K)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	AntFx::StompDust(this, FVector(At) + FVector(0.f, 0.f, 6.f));
	AntFx::LandDust(this, FVector(At) + FVector(0.f, 0.f, 6.f), FVector::UpVector, 900.f * K);
	AntFilm::Shake(this, At, 0.9f * FMath::Min(1.f, K), 7000.f);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (AAntCharacter* Me = Cast<AAntCharacter>(PC->GetPawn())) { Me->AddTrauma(FMath::Clamp(1.f - (float)FVector::Dist(Me->GetActorLocation(), At) / 5000.f, 0.f, 1.f) * FMath::Min(1.f, K)); }
	}
}

void AHumanCharacter::Landed(const FHitResult& Hit)
{
	const float Vz = -(float)GetCharacterMovement()->Velocity.Z;
	Super::Landed(Hit);
	if (!HasAuthority() || Fig != HumanFig::Dad || Vz < 1500.f || IsDown()) { return; }
	const FVector P(GetActorLocation().X, GetActorLocation().Y, FeetZ());
	if (AAntSwarm* Swarm = AAntSwarm::Get(GetWorld())) { Swarm->KillInSphere(P, 380.f); }
	for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
	{
		AAntCharacter* Ant = *It;
		if (!Ant || Ant->bDead || Ant->IsInNest() || Ant->GetRiddenHuman() == this || InCover(GetWorld(), Ant->GetActorLocation())) { continue; }
		if (FVector::Dist(Ant->GetActorLocation(), P) < 400.f) { UGameplayStatics::ApplyDamage(Ant, 250.f, GetController(), this, UDamageType::StaticClass()); }
	}
	Shockwave(P, 1800.f, 0.7f, TEXT("прыжок"));
	Jolt(FVector::DownVector, 0.5f, 0);
	Feel(EHumanFeel::Land, FMath::Clamp(Vz / 3000.f, 0.4f, 1.5f), P, FVector::DownVector);
	AntSfx::Everyone(this, AntSfx::Stomp, P, 0.85f);
	MulticastSlam(P, 0.5f);
}

// ---------------------------------------------------------------------------------------------
// The hands (server): gripping, hauling, flinging, punching
// ---------------------------------------------------------------------------------------------

FVector AHumanCharacter::HandNow(int32 Side) const
{
	return Rig.Rag.bInit ? Rig.Rag.X[RP::WrL + Side] : GetPalmLocation(Side);
}

bool AHumanCharacter::TryGrip(int32 Side, const FVector& Goal)
{
	const FVector P = HandNow(Side);
	const FVector Look = FVector::Dist(P, Goal) < (bGripAnts ? 760.f : 520.f) ? Goal : P;
	FGrip B;
	return FindThing(Look, 230.f, Side, false, B) < 1.e8f && GripThing(Side, B);
}

float AHumanCharacter::FindThing(const FVector& Look, float R, int32 Side, bool bTake, FGrip& B) const
{
	UWorld* W = GetWorld();
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanGrip), false, this);
	FCollisionObjectQueryParams OQ;
	OQ.AddObjectTypesToQuery(ECC_WorldStatic); OQ.AddObjectTypesToQuery(ECC_WorldDynamic); OQ.AddObjectTypesToQuery(ECC_PhysicsBody); OQ.AddObjectTypesToQuery(ECC_Pawn);
	W->OverlapMultiByObjectType(Hits, Look, FQuat::Identity, OQ, FCollisionShape::MakeSphere(R), Q);
	float Best = 1.e9f;
	for (const FOverlapResult& O : Hits)
	{
		UPrimitiveComponent* C = O.GetComponent();
		AActor* A = O.GetActor();
		if (bGripAnts && !Cast<AAntCharacter>(A)) { continue; }
		if (!C || !A || A == this || C->ComponentHasTag(TEXT("AntsOnly")) || (!bTake && A == Grips[1 - Side].A.Get()) || (bTake && (A == Grips[0].A.Get() || A == Grips[1].A.Get() || A->IsA<AHumanWeapon>()))) { continue; }
		FVector Pt;
		if (C->GetClosestPointOnCollision(Look, Pt) <= 0.f) { Pt = C->Bounds.GetBox().GetClosestPointTo(Look); if (FVector::Dist(Pt, Look) < 1.f) { Pt = Look; } }
		float D = (float)FVector::Dist(Pt, Look);
		uint8 Type = 0;
		int32 Inst = -1;
		if (AAntCharacter* Ant = Cast<AAntCharacter>(A)) { if (Ant->bDead || Ant->IsInNest() || Ant->IsAttached()) { continue; } Type = FGrip::Ant; D -= 60.f; }
		else if (AHumanCharacter* H = Cast<AHumanCharacter>(A)) { if (H->Fig == HumanFig::Kid) { continue; } Type = FGrip::Person; }
		else if (Cast<APawn>(A)) { continue; }
		else if (AKitchenLoot* L = Cast<AKitchenLoot>(A)) { if (L->bHeld || L->bIsGear) { continue; } Type = FGrip::Phys; D -= 40.f; }
		else if (Cast<AKitchenProp>(A) || Cast<AHumanGib>(A)) { Type = FGrip::Phys; D -= 40.f; }
		else if (AAntWreckBody* Bd = Cast<AAntWreckBody>(A)) { if (Bd->IsBroken()) { continue; } Type = FGrip::Wreck; D -= 20.f; }
		else
		{
			Inst = AntWreck::PieceOfComponent(W, C);
			const AntWreck::FPiece* Pc = Inst >= 0 ? AntWreck::PieceOf(W, Inst) : nullptr;
			if (Pc && !Pc->bFixed && Pc->Carcass < 0) { Type = FGrip::Wreck; if (bTake && Pc->Mass > 30.f) { continue; } }
			else if (bTake) { continue; }
			else { if (C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block || Pt.Z < FeetZ() + 260.f || C->Bounds.GetBox().Max.Z < FeetZ() + 500.f) { continue; } Type = FGrip::Fixed; D += 160.f; }
		}
		if (D < Best) { Best = D; B.A = A; B.C = C; B.Type = Type; B.Inst = Inst; B.At = Pt; }
	}
	return Best;
}

bool AHumanCharacter::GripThing(int32 Side, FGrip B)
{
	UWorld* W = GetWorld();
	const FVector P = HandNow(Side);
	FGrip& G = Grips[Side];
	if (IsBroken(Side) && B.Type != FGrip::Ant && (B.Type != FGrip::Phys || GripKg(B.A.Get()) > 1.f)) { if (W->GetTimeSeconds() > NextPain) { NextPain = W->GetTimeSeconds() + 2.f; SetMood(EHumanMood::Pain, 1.2f, false); AntAudio::Everyone(this, EAntSfx::HurtGrunt, P, 1.f); } return false; }   // a cracked arm lifts nothing
	if (B.Type == FGrip::Wreck)
	{
		AAntWreckBody* Bd = Cast<AAntWreckBody>(B.A.Get());
		if (!Bd) { Bd = AntWreck::HitPiece(W, B.Inst, B.At, FVector::UpVector * 0.01f, 0.f, this); }
		if (!Bd) { return false; }
		if (!Bd->bAwake) { Bd->Wake(FVector::ZeroVector, B.At, true); }
		B.A = Bd; B.C = Bd->Root;
	}
	else if (B.Type == FGrip::Phys) { B.C = BodyOf(B.A.Get()); if (!B.C.IsValid() || !B.C->IsSimulatingPhysics()) { return false; } }
	else if (B.Type == FGrip::Ant)
	{
		AAntCharacter* Ant = CastChecked<AAntCharacter>(B.A.Get());
		Ant->LetGo();
		Ant->SetNpcHold(Segs[Side == 0 ? HumanSeg::HandL : HumanSeg::HandR], FVector(0.f, Side == 0 ? 60.f : -60.f, -170.f) / HumanBody::Scale);
	}
	else if (B.Type == FGrip::Person)
	{
		AHumanCharacter* H = CastChecked<AHumanCharacter>(B.A.Get());
		H->StartRag((GetActorLocation() - H->GetActorLocation()).GetSafeNormal2D() * 300.f, 1.2f, 3, TEXT("схватили"));
		float Bd = 1.e9f;
		for (int32 p : { (int32)RP::Chs, (int32)RP::Hed, (int32)RP::WrL, (int32)RP::WrR, (int32)RP::AnL, (int32)RP::AnR, (int32)RP::Pel })
		{
			const float D = H->Rig.Rag.bInit ? (float)FVector::Dist(H->Rig.Rag.X[p], P) : (p == RP::Chs ? 0.f : 1.e8f);
			if (D < Bd) { Bd = D; B.Inst = p; }
		}
	}
	G = B;
	G.Since = W->GetTimeSeconds();
	if (B.C.IsValid() && (B.Type == FGrip::Phys || B.Type == FGrip::Wreck)) { G.PawnWas = B.C->GetCollisionResponseToChannel(ECC_Pawn); B.C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); G.YawOff = (float)(B.C->GetComponentRotation().Yaw - GetActorRotation().Yaw); }   // (what he carries does not fight his own legs)
	if (B.C.IsValid()) { G.Local = B.C->GetComponentTransform().InverseTransformPosition(B.At); }
	AntAudio::Everyone(this, EAntSfx::GripHand, B.At, 0.9f);
	Feel(EHumanFeel::Grip, FMath::Clamp(0.5f + GripKg(B.A.Get()) / 40.f, 0.5f, 1.4f), B.At, B.At - P);
	UE_LOG(LogTemp, Display, TEXT("ANTHAND %d grips %s (type %d)"), Side, *GetNameSafe(B.A.Get()), (int32)B.Type);
	return true;
}

void AHumanCharacter::ReleaseGrip(int32 Side, const FVector& Fling)
{
	FGrip& G = Grips[Side];
	if (G.Type == FGrip::None) { return; }
	const FVector HV = Rig.Rag.bInit ? Rig.Rag.V[RP::WrL + Side] : GetVelocity();
	if (!Fling.IsNearlyZero()) { Feel(EHumanFeel::Throw, FMath::Clamp(0.6f + GripKg(G.A.Get()) / 40.f, 0.6f, 1.4f), HandNow(Side), Fling); AntAudio::Everyone(this, EAntSfx::EffortGrunt, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.f); }
	if (AActor* A = G.A.Get())
	{
		if (G.Type == FGrip::Ant)
		{
			AAntCharacter* Ant = CastChecked<AAntCharacter>(A);
			if (!Ant->bDead) { Ant->SetNpcHold(nullptr, FVector::ZeroVector); Ant->ApplyLaunch((Fling.IsNearlyZero() ? HV * 0.5f : Fling * 3000.f).GetClampedToMaxSize(3500.f) * AntKit::SpeedK); }
		}
		else if (G.Type == FGrip::Person)
		{
			AHumanCharacter* H = CastChecked<AHumanCharacter>(A);
			H->Rig.Rag.PinUntil = -1.f;
			if (!Fling.IsNearlyZero()) { H->StartRag(Fling * 4200.f + FVector(0.f, 0.f, 900.f), 1.2f, 2, TEXT("швырнули")); }
		}
		else if (UPrimitiveComponent* C = G.C.Get(); C && C->IsSimulatingPhysics())
		{
			const float Kg = G.Type == FGrip::Wreck ? CastChecked<AAntWreckBody>(A)->Mass : GripKg(A);
			const float K = FMath::Clamp(14.f / FMath::Max(1.f, Kg), 0.15f, 1.f);
			if (G.GhostUntil > 0.f) { C->SetCollisionResponseToChannels(G.Resp); }
			C->SetCollisionResponseToChannel(ECC_Pawn, G.PawnWas);
			if (!Fling.IsNearlyZero())
			{
				C->SetPhysicsLinearVelocity(FlingVel.IsZero() ? Fling * 6500.f * K * StrengthK + FVector(0.f, 0.f, 700.f * K) : FlingVel);
				C->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Fling).GetSafeNormal() * FMath::FRandRange(240.f, 520.f) * K);
				if (G.Type == FGrip::Phys) { FHeavyFly Hf; Hf.C = C; Hf.Until = GetWorld()->GetTimeSeconds() + 2.5f; const AKitchenLoot* Pt = Cast<AKitchenLoot>(A); Hf.Add = (Pt && Pt->Part > 0) ? 0.f : FMath::Max(0.f, AntWreck::Gravity * 0.7f + (float)GetWorld()->GetGravityZ()); HeavyFly.Add(Hf); }
			}
			if (AKitchenLoot* L = Cast<AKitchenLoot>(A))
			{
				L->Kick(FVector(0.f, 0.f, 210.f), L->GetActorLocation());   // (counts as thrown by him)
				FThrownThing T; T.What = L; T.Until = GetWorld()->GetTimeSeconds() + 3.f; T.Kg = Kg; ThrownThings.Add(T);
			}
		}
	}
	if (G.bTaken) { if (AActor* Was = G.A.Get()) { TWeakObjectPtr<AActor> Wk(Was); FTimerHandle Th; GetWorldTimerManager().SetTimer(Th, FTimerDelegate::CreateWeakLambda(this, [this, Wk]() { if (Wk.IsValid() && Grips[0].A != Wk && Grips[1].A != Wk) { GetCapsuleComponent()->IgnoreActorWhenMoving(Wk.Get(), false); } }), 0.8f, false); } }
	G = FGrip();
	HandBits &= ~(uint8)(4 << Side);
	if ((HoldBits >> Side) & 1) { HoldBits &= ~(uint8)(1 << Side); HandBits &= ~(uint8)(1 << Side); NextGripTry[Side] = GetWorld()->GetTimeSeconds() + 0.5f; }
}

float AHumanCharacter::GripKg(const AActor* A) const
{
	if (const AKitchenLoot* L = Cast<AKitchenLoot>(A); L && L->Part > 0) { return 5.f; }
	if (const AKitchenLoot* L = Cast<AKitchenLoot>(A)) { return FMath::Max(1, L->Weight) * AKitchenLoot::KgPerWeight; }
	if (const AKitchenProp* P = Cast<AKitchenProp>(A)) { return FMath::Max(0.3f, P->Mass); }
	if (const AAntWreckBody* B = Cast<AAntWreckBody>(A)) { return B->Mass; }
	if (Cast<AHumanGib>(A)) { return 4.f; }
	return 5.f;
}

void AHumanCharacter::TickHands(float Dt)
{
	if (Fig != HumanFig::Dad || !bNewBody || RagOff() || bManDead) { return; }
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	// ---- the owner's machine: the mouse
	if (IsLocallyControlled() && IsPlayerControlled() && DevHandUntil < 0.f)
	{
		TickFocus();
		const float RT = W->GetRealTimeSeconds();
		uint8 Bits = 0;
		FVector P, D;
		const bool bAim = AimPoint(P, D);
		for (int32 s = 0; s < 2; ++s)
		{
			if (HandDownAt[s] >= 0.f && RT - HandDownAt[s] > 0.16f) { Bits |= (1 << s) | (16 << s); }
			else if (RT < JabUntil[s]) { Bits |= (1 << s) | (16 << s); }
			else if ((HoldBits >> s) & 1) { Bits |= 1 << s; }
		}
		FVector Goal[2] = { FVector::ZeroVector, FVector::ZeroVector };
		if (bAim)
		{
			for (int32 s = 0; s < 2; ++s)
			{
				const FVector Sh = Segs[s == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
				const bool bGrip = (HandBits >> (s + 2)) & 1;
				const bool bLed = (Bits >> (s + 4)) & 1;
				if (((HoldBits >> s) & 1) && !bLed) { Goal[s] = CarryGoal(s, Sh); continue; }
				if (RT < JabUntil[s]) { Goal[s] = Sh + D * 1080.f + FVector(0.f, 0.f, 60.f); continue; }
				if (HandAim.SizeSquared() > 36.f)
				{
					// led by the mouse
					const FRotator CR = Controller->GetControlRotation();
					Goal[s] = Sh + FRotator(FMath::Clamp((float)FRotator::NormalizeAxis(CR.Pitch) + (float)HandAim.Y, -80.f, 85.f), (float)(CR.Yaw + HandAim.X), 0.f).Vector() * 960.f + FVector(0.f, 0.f, 90.f);
					continue;
				}
				Goal[s] = (!bGrip && FVector::Dist(P, Sh) < 2300.f) ? P : Sh + D * 1150.f + FVector(0.f, 0.f, 130.f);
			}
		}
		FVector In = GetLastMovementInputVector();
		if (DevInputUntil > GetWorld()->GetTimeSeconds()) { In = GetActorRotation().RotateVector(FVector(DevInput.X, DevInput.Y, 0.f)); }
	if (HasAuthority()) { ApplyHands(Bits, Goal[0], Goal[1], In); }
		else if (RT > NextHandSend || Bits != SentBits)
		{
			NextHandSend = RT + 0.04f;
			if (Bits != 0 || SentBits != 0 || Act.Kind == HumanAct::Rag) { ServerHands(Bits, Goal[0], Goal[1], In); }
			SentBits = Bits;
			HandGoalL = Goal[0]; HandGoalR = Goal[1];
		}
	}
	else if (HasAuthority() && DevHandUntil > Now)
	{
		ApplyHands(DevHandBits, DevHandGoal[0], DevHandGoal[1], FVector::ZeroVector);
	}
	else if (HasAuthority() && DevHandUntil > 0.f) { DevHandUntil = -1.f; ApplyHands(0, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector); }
	if (!HasAuthority()) { return; }
	for (int32 i = HeavyFly.Num() - 1; i >= 0; --i)
	{
		UPrimitiveComponent* C = HeavyFly[i].C.Get();
		if (!C || Now > HeavyFly[i].Until || !C->IsSimulatingPhysics()) { HeavyFly.RemoveAtSwap(i); continue; }
		C->AddForce(FVector(0.f, 0.f, -HeavyFly[i].Add), NAME_None, true);   // (the engine's gravity is a moon's at this scale)
	}

	// ---- the server: what the hands hold
	const bool bCan = !IsDown() && !bKnockedOut && !bStunned && Act.Kind != HumanAct::Sit;
	{
		// the load he has now, and the groan when it does not want to come
		float Kg = 0.f, Pull = 0.f;
		for (int32 s = 0; s < 2; ++s)
		{
			const FGrip& G = Grips[s];
			if (G.Type == FGrip::None || (s == 1 && Grips[0].A == G.A)) { continue; }
			Kg += G.Type == FGrip::Person ? 60.f : G.Type == FGrip::Fixed ? 40.f : G.Type == FGrip::Ant ? 0.1f : GripKg(G.A.Get());
			const FVector Sh0 = Segs[s == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
			Pull = FMath::Max(Pull, (float)FVector::Dist(Sh0 + (FVector(s == 0 ? HandGoalL : HandGoalR) - Sh0).GetClampedToMaxSize(1080.f), FVector(s == 0 ? GripAtL : GripAtR)));
		}
		HeldKg = Kg;
		StrainFor = (Kg > 9.f && Pull > 420.f) ? StrainFor + Dt : 0.f;
		if (StrainFor > 0.45f) { StrainFor = -2.4f; AntAudio::Everyone(this, EAntSfx::StrainGroan, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.f); }
	}
	for (int32 s = 0; s < 2; ++s)
	{
		FGrip& G = Grips[s];
		const bool bReach = ((HandBits >> s) & 1) && bCan && HasArm(s);
		if (G.Type != FGrip::None && (!bReach || !G.A.IsValid() || (G.Type != FGrip::Ant && G.Type != FGrip::Person && !G.C.IsValid()))) { ReleaseGrip(s, FVector::ZeroVector); }
		if (!bReach) { continue; }
		const FVector Goal = s == 0 ? HandGoalL : HandGoalR;
		if (AntWeapons::InHand(this, s)) { continue; }   // the hand is taken
		if (G.Type == FGrip::None)
		{
			if (Now >= NextGripTry[s]) { NextGripTry[s] = Now + 0.06f; if (!TryGrip(s, Goal)) { continue; } }
			else { continue; }
		}
		HandBits |= 4 << s;
		const FVector Sh = Rig.Rag.bInit ? Rig.Rag.X[RP::ShL + s] : Segs[s == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
		const FVector Want = Sh + (Goal - Sh).GetClampedToMaxSize(1080.f);
		FVector Gp = Want;
		if (G.Type == FGrip::Ant) { Gp = Want; }
		else if (G.Type == FGrip::Person)
		{
			AHumanCharacter* H = CastChecked<AHumanCharacter>(G.A.Get());
			FHumanRag& R2 = H->Rig.Rag;
			H->RagMin = FMath::Max(H->RagMin, Now + 0.8f);
			if (H->Act.Kind != HumanAct::Rag || !R2.bInit) { if (Now - G.Since > 0.5f) { ReleaseGrip(s, FVector::ZeroVector); } continue; }
			R2.PinPoint = G.Inst; R2.PinAt = FMath::VInterpTo(R2.X[G.Inst], Want, Dt, 14.f); R2.PinUntil = Now + 0.1f;
			Gp = R2.X[G.Inst];
			// both hands on one body, pulling apart: something gives
			const FGrip& O = Grips[1 - s];
			if (O.A == G.A && O.Inst != G.Inst && s == 1 && FVector::Dist(Want, HandNow(0)) > 1150.f * H->FigScale)
			{
				if (G.NextTug <= 0.f) { G.NextTug = Now + 0.7f; }
				else if (Now > G.NextTug)
				{
					auto LimbAt = [](int32 p) { return p == RP::WrL ? 0 : p == RP::WrR ? 1 : p == RP::AnL ? 2 : p == RP::AnR ? 3 : p == RP::Hed ? 4 : -1; };
					const int32 L = LimbAt(G.Inst) >= 0 ? LimbAt(G.Inst) : LimbAt(O.Inst);
					if (L >= 0 && L < 4 && !H->IsOpenBreak(L)) { H->BreakBone(L, H->IsBroken(L), (Want - Gp).GetSafeNormal()); G.NextTug = Now + 0.8f; }
					else if (L >= 0 && (L < 4 || H->bKnockedOut)) { H->Sever(L, (Want - Gp).GetSafeNormal(), GetController()); ReleaseGrip(s, FVector::ZeroVector); continue; }
				}
			}
		}
		else if (G.Type == FGrip::Fixed)
		{
			Gp = G.C->GetComponentTransform().TransformPosition(G.Local);
			// hauling at something built in: it gives, bit by bit
			const FVector Pull = Want - Gp;
			if (Pull.Size() > 420.f && Now >= G.NextTug)
			{
				G.NextTug = Now + 0.35f;
				const int32 Inst = AntWreck::PieceOfComponent(W, G.C.Get());
				if (Inst >= 0) { AntWreck::HitPiece(W, Inst, Gp, Pull.GetSafeNormal() * 14.f * StrengthK, 12.f * StrengthK, this); }
			}
		}
		else
		{
			UPrimitiveComponent* C = G.C.Get();
			if (G.GhostUntil > 0.f && Now > G.GhostUntil) { G.GhostUntil = -1.f; C->SetCollisionResponseToChannels(G.Resp); }
			if (AAntWreckBody* Bd = Cast<AAntWreckBody>(G.A.Get()))
			{
				if (Bd->IsBroken()) { UE_LOG(LogTemp, Display, TEXT("ANTHAND %d: it broke in his hand"), s); ReleaseGrip(s, FVector::ZeroVector); continue; }
				if (!Bd->bAwake) { Bd->Wake(FVector::ZeroVector, Gp, true); }
			}
			if (AKitchenLoot* L = Cast<AKitchenLoot>(G.A.Get()); L && L->IsCarried() && Now - G.Since > 0.6f) { L->ReleaseAll(); }   // he wins the tug-of-war in the end
			if (!C->IsSimulatingPhysics()) { ReleaseGrip(s, FVector::ZeroVector); continue; }
			const FTransform CT = C->GetComponentTransform();
			Gp = CT.TransformPosition(G.Local);
			const float Kg = GripKg(G.A.Get());
			const float Str = StrengthK * (Grips[1 - s].A == G.A ? 0.8f : 1.f);
			// the hand's strength: a light thing keeps up with the hand, a wardrobe comes along slowly
			const FVector Vd = ((Want - Gp) * (G.bTaken ? 16.f : 11.f) + GetVelocity()).GetClampedToMaxSize(FMath::Lerp(1300.f, 8500.f, FMath::Clamp(10.f * Str / Kg, 0.f, 1.f)));
			const FVector Vp = C->GetPhysicsLinearVelocityAtPoint(Gp);
			const float AMax = FMath::Clamp(26000.f * 18.f * Str / Kg, 12000.f, 90000.f);
			const FVector Dv = (Vd - Vp).GetClampedToMaxSize(AMax * Dt);
			const FVector Com = C->GetCenterOfMass();
			C->AddImpulseAtLocation(Dv * C->GetMass(), FMath::Lerp(Com, Gp, 0.35f));
			if (G.bTaken && Kg < 14.f && !LeadsHandNow(s))
			{
				// carried: upright and steady, turning with him
				const FQuat Qn = C->GetComponentQuat();
				const FVector Up = Qn.GetUpVector();
				FQuat Qw = FRotator(0.f, GetActorRotation().Yaw + G.YawOff, 0.f).Quaternion();
				if (G.Type == FGrip::Wreck) { Qw = Qn; }
				FQuat Dq = Qw * Qn.Inverse(); if (Dq.W < 0.f) { Dq = Dq * -1.f; }
				FVector Ax; float An; Dq.ToAxisAndAngle(Ax, An);
				C->SetPhysicsAngularVelocityInDegrees(FMath::Lerp(C->GetPhysicsAngularVelocityInDegrees(), (Ax * FMath::RadiansToDegrees(An) * 9.f).GetClampedToMaxSize(620.f), FMath::Min(1.f, 14.f * Dt)));
			}
			else { C->SetPhysicsAngularVelocityInDegrees(C->GetPhysicsAngularVelocityInDegrees() * FMath::Max(0.f, 1.f - 4.f * Dt)); }
			// and it pulls back: what is heavy holds him
			const FVector Hang = (Gp - Sh) * FVector(1.f, 1.f, 0.f);
			if (Kg > 12.f && Hang.Size() > 900.f)
			{
				UCharacterMovementComponent* CM = GetCharacterMovement();
				const FVector Dir = Hang.GetSafeNormal();
				const float Away = -(float)FVector::DotProduct(CM->Velocity, Dir);
				if (Away > 0.f) { CM->Velocity += Dir * Away * FMath::Clamp(Kg / 90.f, 0.1f, 0.9f) * FMath::Min(1.f, 14.f * Dt); }
			}
		}
		if (FVector::Dist(Gp, Sh) > (G.bTaken && Now - G.Since < 1.2f ? 4600.f : 2100.f)) { UE_LOG(LogTemp, Display, TEXT("ANTHAND %d: out of his hand, %.0f away"), s, FVector::Dist(Gp, Sh)); ReleaseGrip(s, FVector::ZeroVector); continue; }
		(s == 0 ? GripAtL : GripAtR) = Gp;
	}
	SwingHands(Dt);
}

void AHumanCharacter::ApplyHands(uint8 Bits, const FVector& L, const FVector& R, const FVector& In)
{
	HandBits = (HandBits & 0xC) | (Bits & 0x33) | (HoldBits & 3);
	HandGoalL = L; HandGoalR = R;
	RagInput = In;
}

void AHumanCharacter::ServerHands_Implementation(uint8 Bits, FVector_NetQuantize L, FVector_NetQuantize R, FVector_NetQuantizeNormal In)
{
	ApplyHands(Bits, L, R, In);
}

void AHumanCharacter::TryPunch(int32 Side, const FVector& Point)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || RagOff() || Fig != HumanFig::Dad || bKnockedOut || bStunned || !HasArm(Side) || IsDown() || IsBodyBusy() || Now < NextPunch[Side] || Grips[Side].Type != FGrip::None) { return; }
	if (!AntVersus::Spend(this, 6.f)) { return; }
	NextPunch[Side] = Now + 0.38f;
	NextPunch[1 - Side] = FMath::Max(NextPunch[1 - Side], Now + 0.16f);
	const FVector Sh = Segs[Side == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
	const FVector D = (Point - Sh).GetSafeNormal();
	const FVector To = Sh + D * FMath::Clamp((float)FVector::Dist(Point, Sh), 700.f, 1650.f);
	MulticastPunch((uint8)Side, To);
	const float Run = 1.f + FMath::Clamp((float)FVector::DotProduct(GetVelocity(), D) / 1500.f, 0.f, 0.8f);
	const float S = StrengthK * Run;
	if (GetCharacterMovement()->MovementMode == MOVE_Walking && IsLocallyControlled()) { GetCharacterMovement()->Velocity += D.GetSafeNormal2D() * 260.f; }
	AntAudio::Everyone(this, EAntSfx::ArmWhoosh, To, 0.9f);
	if (FMath::FRand() < 0.45f) { AntAudio::Everyone(this, EAntSfx::EffortGrunt, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 0.8f); }
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, To, D, S]()
	{
		if (IsDown()) { return; }
		UWorld* W = GetWorld();
		const int32 N = AntWreck::Hit(W, To, 330.f, D * 17.f * S, 20.f * S, this, TEXT("кулак"));
		int32 Ants = 0;
		if (AAntSwarm* Swarm = AAntSwarm::Get(W)) { Swarm->KillInSphere(To, 240.f); }
		for (TActorIterator<AAntCharacter> It(W); It; ++It)
		{
			AAntCharacter* Ant = *It;
			if (!Ant || Ant->bDead || Ant->IsInNest() || Ant->GetRiddenHuman() == this || FVector::Dist(Ant->GetActorLocation(), To) > 330.f || InCover(W, Ant->GetActorLocation())) { continue; }
			UGameplayStatics::ApplyDamage(Ant, 90.f * S, GetController(), this, UDamageType::StaticClass());
			if (!Ant->bDead && !Ant->IsAttached()) { Ant->ApplyLaunch((D * 1300.f + FVector(0.f, 0.f, 350.f)) * AntKit::SpeedK); }
			++Ants;
		}
		for (TActorIterator<AKitchenLoot> It(W); It; ++It) { if (!It->bHeld && FVector::Dist(It->GetActorLocation(), To) < 420.f) { It->Kick(D * 1500.f * S + FVector(0.f, 0.f, 350.f), To); } }
		for (TActorIterator<AKitchenProp> It(W); It; ++It) { if (FVector::Dist(It->GetActorLocation(), To) < 420.f) { It->Jolt(D * 1500.f * S + FVector(0.f, 0.f, 350.f), this); } }
		const int32 Folk = HitHousehold(To, 480.f, D, S);
		if (N + Ants + Folk > 0) { AntAudio::Everyone(this, Folk > 0 ? EAntSfx::PunchFlesh : EAntSfx::SlipperSlap, To, 1.1f); }
		Feel(Folk > 0 ? EHumanFeel::HitFlesh : N + Ants > 0 ? EHumanFeel::HitThing : EHumanFeel::Swing, 0.9f * FMath::Min(S, 1.6f), To, D);
		UE_LOG(LogTemp, Display, TEXT("ANTHAND punch at %s: %d things, %d ants, %d household"), *To.ToCompactString(), N, Ants, Folk);
	}), 0.13f, false);
}

void AHumanCharacter::ServerPunch_Implementation(uint8 Side, FVector_NetQuantize Point) { TryPunch(Side & 1, Point); }

void AHumanCharacter::MulticastPunch_Implementation(uint8 Side, FVector_NetQuantize To)
{
	if (IsLocallyControlled() && !HasAuthority() && GetWorld()->GetTimeSeconds() - PunchAt[Side & 1] < 0.32f) { return; }   // shown already (HandReleased)
	PunchAt[Side & 1] = GetWorld()->GetTimeSeconds();
	PunchTo[Side & 1] = To;
	Rig.PTwistV += (Side ? -1.f : 1.f) * 260.f;
}

// ---------------------------------------------------------------------------------------------
// The keys of the live body (the owning machine)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::HandPressed(int32 Side)
{
	if (Side == 1 && Tool == 2) { ServerSetSpray(true); return; }
	if (Side == 1 && Tool == 1 && !AntWeapons::Held(this) && !HandFull(1)) { FireDownAt = GetWorld()->GetRealTimeSeconds(); ServerCharge(true); return; }   // the newspaper or the weapon: a blow, held: charged
	HandDownAt[Side] = GetWorld()->GetRealTimeSeconds();
	Rig.PTwistV += (Side ? 1.f : -1.f) * 110.f;   // the shoulder goes back with the fist
}

void AHumanCharacter::HandReleased(int32 Side)
{
	if (Side == 1 && bSpraying) { ServerSetSpray(false); }
	if (Side == 1 && FireDownAt >= 0.f) { OnFireReleased(); return; }
	const float Was = HandDownAt[Side];
	HandDownAt[Side] = -1.f;
	if (AntWeapons::InHand(this, Side) && Side == 0) { if (Was >= 0.f && GetWorld()->GetRealTimeSeconds() - Was <= 0.18f) { JabUntil[0] = GetWorld()->GetRealTimeSeconds() + 0.24f; } return; }
	if ((HoldBits >> Side) & 1) { if (Was >= 0.f && GetWorld()->GetRealTimeSeconds() - Was <= 0.18f) { JabUntil[Side] = GetWorld()->GetRealTimeSeconds() + 0.24f; } return; }
	if (Side == 1 && Tool == 1 && AntWeapons::Held(this))
	{
		// a click: the old blow; held, the weapon went where the mouse led it (SwingHands)
		FVector P0, D0;
		if (Was >= 0.f && GetWorld()->GetRealTimeSeconds() - Was <= 0.18f && AimPoint(P0, D0)) { ServerSwing(P0, 0.f); }
		return;
	}
	if (Was < 0.f || GetWorld()->GetRealTimeSeconds() - Was > 0.18f) { return; }
	FVector P, D;
	if (AimPoint(P, D))
	{
		const FVector Sh = Segs[Side == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
		const FVector To = FVector::Dist(P, Sh) < 2600.f ? P : Sh + D * 1600.f;
		if (!HasAuthority() && !IsDown() && !IsBodyBusy() && HasArm(Side)) { MulticastPunch_Implementation((uint8)Side, Sh + (To - Sh).GetSafeNormal() * FMath::Clamp((float)FVector::Dist(To, Sh), 700.f, 1650.f)); }   // at once here
		ServerPunch((uint8)Side, To);
	}
}

void AHumanCharacter::OnToolNext() { ServerSetTool((uint8)((Tool + 1) % 3)); }
void AHumanCharacter::OnToolPrev() { ServerSetTool((uint8)((Tool + 2) % 3)); }

void AHumanCharacter::ServerSetTool_Implementation(uint8 New)
{
	New %= 3;
	if (New != 1 && AntWeapons::Held(this)) { AntWeapons::Drop(this, TEXT("сменил"), 1); }
	if (New != 2) { SetSpraying(false); }
	bCharging = false;
	Tool = New;
	ReleaseGrip(1, FVector::ZeroVector);
}

void AHumanCharacter::OnDivePressed()
{
	ServerDive(GetLastMovementInputVector());
}

void AHumanCharacter::ServerDive_Implementation(FVector_NetQuantizeNormal In)
{
	if (bManDead) { return; }
	if (Act.Kind == HumanAct::Rag) { bRagWish = true; return; }
	if (IsDown() || bKnockedOut || bStunned) { return; }
	const FVector V = GetVelocity();
	const FVector Dir = FVector(In).IsNearlyZero() ? GetActorForwardVector() : FVector(In).GetSafeNormal2D();
	const float Sp = (float)V.Size2D();
	if (Sp < 250.f && FVector(In).IsNearlyZero()) { StartRag(Dir * 250.f, 0.4f, 3, TEXT("обмяк")); return; }
	StartRag(Dir * FMath::Max(1900.f, Sp * 1.45f) + FVector(0.f, 0.f, 2500.f), 0.5f, 2, TEXT("нырок"));
}

void AHumanCharacter::Hop()
{
	// A jump of a 90 kg man: up, and down with a thump (Landed).
	UCharacterMovementComponent* CM = GetCharacterMovement();
	if (Fig != HumanFig::Dad || CM->MovementMode != MOVE_Walking || IsDown() || IsBodyBusy() || IsStaggered()) { return; }
	LaunchCharacter(FVector(0.f, 0.f, 3300.f), false, true);
}

void AHumanCharacter::HeadBang(float Vn, const FVector& N)
{
	// head first into something hard
	if (bManDead) { return; }
	Feel(EHumanFeel::HeadBang, FMath::Clamp(Vn / 5000.f, 0.5f, 1.4f), GetActorLocation(), N);
	AntAudio::Everyone(this, EAntSfx::HurtGrunt, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.f);
	UGameplayStatics::ApplyDamage(this, (Vn - 2300.f) * 0.06f, nullptr, this, UDamageType::StaticClass());
	UE_LOG(LogTemp, Display, TEXT("ANTRAG head bang at %.0f uu/s"), Vn);
}
