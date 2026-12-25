#include "HumanCharacter.h"
#include "KitchenSlick.h"
#include "HumanAIController.h"
#include "HumanBody.h"
#include "AntWeapon.h"
#include "HumanGore.h"
#include "HumanCarve.h"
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
#include "KitchenArt.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "AntLook.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// =============================================================================================
// The heavy body (docs/FEATURES.md, section 31): the Human is a 90 kg giant with momentum.
//  - Movement with mass: slow to get going, a sprint that winds up, braking that takes a moment, a turn that lags (a player Human).
//  - What his body runs into is shoved by his momentum (AntWreck's own load path): a chair flies, a table slides and tips,
//    food is punted; something that does not give stops him and he reels back (at a run he can go down).
//  - The semi-ragdoll: springs on top of the posed body (HumanBody.cpp): the torso rocks with acceleration, the arms swing
//    with momentum, hits make him lurch, a bitten hand jerks.
//  - The player's keys: LMB a blow (hold: charged; a rhythm: a combo of three), Space a stomp (hold: a jump-stomp), Ctrl/C a kick,
//    Q a throw. Server-authoritative; every machine poses the same body from replicated state.
// =============================================================================================

namespace
{
	constexpr float UuPerM = AntWreck::UuPerM;
	float SpringStep(float& X, float& V, float Target, float K, float C, float Dt)
	{
		const float A = K * (Target - X) - C * V;
		V += A * Dt;
		X += V * Dt;
		return X;
	}
	AHumanWeapon* WeaponOf(const AHumanCharacter* H)
	{
		if (!H) { return nullptr; }
		for (TActorIterator<AHumanWeapon> It(H->GetWorld()); It; ++It)
		{
			if (It->Holder == H && !It->IsActorBeingDestroyed()) { return *It; }
		}
		return nullptr;
	}
}

// ---------------------------------------------------------------------------------------------
// The keys (the owning machine)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::OnFirePressed()
{
	FireDownAt = GetWorld()->GetRealTimeSeconds();
	ServerCharge(true);
}

void AHumanCharacter::OnFireReleased()
{
	if (FireDownAt < 0.f)
	{
		return;
	}
	const float HeldFor = GetWorld()->GetRealTimeSeconds() - FireDownAt;
	FireDownAt = -1.f;
	FVector P, D;
	if (!AimPoint(P, D))
	{
		ServerCharge(false);
		return;
	}
	// A click: a blow (a rhythm of them: the combo). Held past 0.3 s: charged, full at 0.9 s.
	ServerSwing(P, FMath::Clamp((HeldFor - 0.3f) / 0.6f, 0.f, 1.f));
}

void AHumanCharacter::OnJumpPressed()
{
	JumpDownAt = GetWorld()->GetRealTimeSeconds();
	bJumpFired = false;
}

void AHumanCharacter::OnJumpReleased()
{
	if (JumpDownAt < 0.f)
	{
		return;
	}
	JumpDownAt = -1.f;
	if (bJumpFired)
	{
		return;   // the hold already made it a jump-stomp
	}
	if (Act.Kind == HumanAct::Rag) { OnDivePressed(); return; }   // down: up he gets
	Hop();
}

void AHumanCharacter::OnStompAimed()
{
	FVector P, D;
	if (AimPoint(P, D)) { ServerStompAt(P); }
}

void AHumanCharacter::OnKickPressed() { ServerKick(); }

void AHumanCharacter::OnDuckPressed()
{
	DuckAt = GetWorld()->GetRealTimeSeconds();
	bDuck = true;
	ServerDuck(true);
}

void AHumanCharacter::OnDuckReleased()
{
	bDuck = false;
	ServerDuck(false);
	if (DuckAt >= 0.f && GetWorld()->GetRealTimeSeconds() - DuckAt < 0.19f) { ServerKick(); }
	DuckAt = -1.f;
}

void AHumanCharacter::ServerDuck_Implementation(bool bOn) { bDuck = bOn; }

/** Server: what he did to somebody is on him: his fists, his sleeves, his face. */
void AHumanCharacter::Bloody(float S)
{
	const float Now = GetWorld()->GetTimeSeconds();
	BloodyUntil = Now + 6.f;
	if (HumanGore::Level() < 1 || !HasAuthority()) { return; }
	const int32 Where[] = { HumanSeg::HandR, HumanSeg::HandL, HumanSeg::ForearmR, HumanSeg::ForearmL, HumanSeg::Chest, HumanSeg::Chest, HumanSeg::Head };
	for (int32 i = 0; i < 1 + (S > 0.9f ? 1 : 0); ++i)
	{
		const int32 Sg = Where[FMath::RandHelper(UE_ARRAY_COUNT(Where))];
		if (!HasSeg(Sg)) { continue; }
		const FTransform ST = Segs[Sg]->GetComponentTransform();
		const FVector In = -(GetActorForwardVector() + FMath::VRand() * 0.5f).GetSafeNormal();
		const FVector On = Segs[Sg]->Bounds.GetBox().GetClosestPointTo(Segs[Sg]->Bounds.Origin - In * 900.f + FMath::VRand() * 260.f);
		MulticastWound((uint8)Sg, ST.InverseTransformPosition(On), ST.InverseTransformVectorNoScale(In), 5, FMath::FRandRange(60.f, 190.f) * FMath::Min(1.4f, 0.6f + 0.5f * S), FVector::UpVector);
	}
}

void AHumanCharacter::OnSprintPressed()
{
	bSprinting = true;   // at once here (the owner moves him); the server is told
	ServerSprint(true);
}

void AHumanCharacter::OnSprintReleased()
{
	bSprinting = false;
	ServerSprint(false);
}

void AHumanCharacter::OnThrowPressed()
{
	FVector P, D;
	if (AimPoint(P, D))
	{
		ServerThrow(D);
	}
}

void AHumanCharacter::ServerSwing_Implementation(FVector_NetQuantize Point, float Charge) { TrySwing(Point, FMath::Clamp(Charge, 0.f, 1.f)); }
void AHumanCharacter::ServerCharge_Implementation(bool bOn) { bCharging = bOn && !bKnockedOut && !IsDown(); }
void AHumanCharacter::ServerStompAt_Implementation(FVector_NetQuantize Point) { TryStompAt(Point); }
void AHumanCharacter::ServerJumpStomp_Implementation() { TryJumpStomp(); }
void AHumanCharacter::ServerKick_Implementation() { TryKick(); }
void AHumanCharacter::ServerThrow_Implementation(FVector_NetQuantizeNormal Dir) { ThrowHeld(Dir); }
void AHumanCharacter::ServerSprint_Implementation(bool bOn) { bSprinting = bOn; }

void AHumanCharacter::ClientStagger_Implementation(FVector_NetQuantize10 Vel, float Seconds)
{
	if (Seconds < 0.f)
	{
		// Down on the floor (a topple): face the way he fell and stop here too (this machine moves him).
		const FRotator Face(0.f, (float)FVector(Vel).Rotation().Yaw, 0.f);
		SetActorRotation(Face);
		if (Controller) { Controller->SetControlRotation(Face); }
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	LaunchCharacter(FVector(Vel), true, false);
}

// ---------------------------------------------------------------------------------------------
// The blows (server)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::TrySwing(const FVector& Point, float Charge)
{
	if (!HasAuthority())
	{
		return;
	}
	bCharging = false;
	const float Now = GetWorld()->GetTimeSeconds();
	if (bKnockedOut || bStunned || IsDown() || IsBodyBusy())
	{
		return;
	}
	const bool bCharged = Charge > 0.f;
	// A rhythm of clicks: the right-sided swing, the backhand, the overhead smash (heavier). A charged blow starts over.
	const bool bChain = !bCharged && Now < ComboUntil;
	const uint8 Step = bChain ? (uint8)((Combo + 1) % 3) : 0;
	if (bChain)
	{
		SwatReadyTime = FMath::Min(SwatReadyTime, Now);
	}
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D(), Right = GetActorRightVector().GetSafeNormal2D();
	SwingArg = bCharged ? 4 : Step;
	SwingPower = bCharged ? 1.f + Charge : (Step == 2 ? 1.35f : 1.f);
	SwingDir = (bCharged || Step == 2) ? (Fwd * 0.8f + FVector(0.f, 0.f, -0.6f)).GetSafeNormal()
		: Step == 0 ? (-Right * 0.85f + Fwd * 0.5f).GetSafeNormal() : (Right * 0.85f + Fwd * 0.5f).GetSafeNormal();
	const float Before = SwatReadyTime;
	TrySwat(Point, -1);
	const bool bStarted = SwatReadyTime != Before;
	SwingArg = 0;
	SwingPower = 1.f;
	SwingDir = FVector::ZeroVector;
	if (!bStarted)
	{
		return;
	}
	Combo = Step;
	const float Wind = AntWeapons::SwingWindup(this, HumanBody::Style(Fig).SwatHit);
	if (bCharged || Step == 2)
	{
		AntAudio::Everyone(this, EAntSfx::HumanGrumble, GetActorLocation() + FVector(0.f, 0.f, 2800.f), 0.8f + 0.4f * Charge);   // the grunt of a big one
	}
	if (!bCharged && Step < 2)
	{
		// The next click may follow right after this blow lands.
		SwatReadyTime = Now + Wind + 0.12f;
		ComboUntil = SwatReadyTime + 0.75f;
	}
	else
	{
		// The combo's last blow (or a charged one): a breath before the next.
		SwatReadyTime = Now + Wind + 0.85f;
		ComboUntil = 0.f;
	}
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY swing %s at %s: %s, power %.2f, wind-up %.2f s"), AntWeapons::Held(this) ? AntWeapons::Held(this)->Name : TEXT("газета"),
		*Point.ToCompactString(), bCharged ? *FString::Printf(TEXT("charged %.2f"), Charge) : *FString::Printf(TEXT("combo %d"), (int32)Step), bCharged ? 1.f + Charge : (Step == 2 ? 1.35f : 1.f), Wind);
}

FVector AHumanCharacter::StompAimFrom(const FVector& Point, int32& OutLeg) const
{
	// Where a foot gets: in front of him, 250..1050 ahead and a stride to either side, on the floor he stands on.
	const FVector Loc = GetActorLocation();
	const FRotator Yaw(0.f, GetActorRotation().Yaw, 0.f);
	FVector Rel = Yaw.UnrotateVector(Point - Loc);
	Rel.X = FMath::Clamp((float)Rel.X, 250.f * FigScale, 1050.f * FigScale);
	Rel.Y = FMath::Clamp((float)Rel.Y, -600.f * FigScale, 600.f * FigScale);
	OutLeg = Rel.Y < 0.f ? 0 : 1;
	const FVector P = Loc + Yaw.RotateVector(FVector(Rel.X, Rel.Y, 0.f));
	return FVector(P.X, P.Y, FeetZ());
}

void AHumanCharacter::TryStompAt(const FVector& Point)
{
	if (!HasAuthority())
	{
		return;
	}
	int32 Leg = 0;
	PendingAim = StompAimFrom(Point, Leg);
	bPendingAim = true;
	TryStomp(Leg);
	bPendingAim = false;
}

void AHumanCharacter::TryJumpStomp()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || Fig != HumanFig::Dad || !bNewBody || bKnockedOut || bStunned || IsDown() || IsBodyBusy() || bStompPending || Now < StompReadyTime)
	{
		return;
	}
	if (!AntVersus::Spend(this, AntVersus::JumpStompCost))
	{
		return;
	}
	StompReadyTime = Now + 2.2f * (1.f - 0.15f * Rage);
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector At = FVector(GetActorLocation().X, GetActorLocation().Y, FeetZ()) + Fwd * 350.f * FigScale;
	StartAct(HumanAct::JumpStomp, 0, At);
	bSpraying = false;
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { DoJumpImpact(); }), HumanAct::JumpHit, false);
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY jump-stomp: up at %s"), *At.ToCompactString());
}

void AHumanCharacter::DoJumpImpact()
{
	if (Act.Kind != HumanAct::JumpStomp || IsDown() || bKnockedOut)
	{
		return;
	}
	UWorld* W = GetWorld();
	const FVector P = FVector(Act.Target);
	const float SR = GetStompRadius() * 1.6f;
	const float Wave = GetStompRadius() * 7.f;
	const float S = StrengthK * FMath::Sqrt(FMath::Max(0.25f, BodyMassK));
	if (AAntSwarm* Swarm = AAntSwarm::Get(W))
	{
		Swarm->KillInSphere(P, SR);
	}
	int32 Killed = 0, Thrown = 0;
	for (TActorIterator<AAntCharacter> It(W); It; ++It)
	{
		AAntCharacter* Ant = *It;
		if (!Ant || Ant->bDead || Ant->IsInNest() || Ant->GetRiddenHuman() == this || InCover(W, Ant->GetActorLocation()))
		{
			continue;
		}
		const FVector A = Ant->GetActorLocation();
		const float D = (float)FVector::Dist2D(A, P);
		if (FMath::Abs(A.Z - P.Z) > 500.f)
		{
			continue;
		}
		if (D < SR)
		{
			UGameplayStatics::ApplyDamage(Ant, 300.f * S, GetController(), this, UDamageType::StaticClass());
			++Killed;
		}
		else if (D < Wave && !Ant->IsAttached())
		{
			const float K = 1.f - (D - SR) / (Wave - SR);
			Ant->ApplyLaunch(((A - P).GetSafeNormal2D() * (700.f + 1300.f * K) + FVector(0.f, 0.f, 600.f + 700.f * K)) * AntKit::SpeedK);
			if (Ant->Carrying && K > 0.25f)
			{
				Ant->LetGo();
				Ant->Toast(TEXT("Человек прыгнул — груз выбило!"));
			}
			++Thrown;
		}
	}
	for (TActorIterator<AKitchenLoot> It(W); It; ++It)
	{
		AKitchenLoot* L = *It;
		const FVector To = L->GetActorLocation() - P;
		if (!L->bHeld && To.Size2D() < Wave && FMath::Abs(To.Z) < 2000.f)
		{
			const float K = 1.f - (float)To.Size2D() / Wave;
			if (L->IsCarried() && K > 0.3f) { L->ReleaseAll(); }
			L->Kick(To.GetSafeNormal2D() * 700.f * K * S + FVector(0.f, 0.f, 900.f * (0.3f + K)), L->GetActorLocation() + FMath::VRand() * 10.f);
		}
	}
	Shockwave(P, Wave, 2.2f * S, TEXT("прыжок"));
	for (TActorIterator<ACritter> It(W); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), P) < 7000.f) { It->Scare(P, TEXT("грохота")); }
	}
	AntSfx::Everyone(this, AntSfx::Stomp, P, 0.62f);   // + the sound module (AntAudio.h): a heavy landing, the music jumps
	AntAudio::Everyone(this, EAntSfx::SoftThud, P, 1.8f * FMath::Min(S, 2.f));
	AntAudio::Excite(this, 0.8f, P);
	AntSfx::Everyone(this, AntSfx::Drop, P, 0.5f);
	MulticastJolt(FVector::DownVector, 1.2f, 5);
	Feel(EHumanFeel::Land, 1.5f, P, FVector::DownVector);
	if (AAntKitchenGameMode* GM = W->GetAuthGameMode<AAntKitchenGameMode>())
	{
		GM->MakeNoise(P, 1.f, AntNoise::Crash, this, nullptr);
	}
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY jump-stomp lands at %s: %d ants squashed, %d thrown (wave %.0f)"), *P.ToCompactString(), Killed, Thrown, Wave);
}

FVector AHumanCharacter::KickPoint() const
{
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	return FVector(GetActorLocation().X, GetActorLocation().Y, FeetZ() + 420.f * FigScale) + Fwd * 950.f * FigScale;
}

void AHumanCharacter::TryKick()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || Fig != HumanFig::Dad || !bNewBody || bKnockedOut || bStunned || IsDown() || IsBodyBusy() || Now < KickReadyTime)
	{
		return;
	}
	if (!AntVersus::Spend(this, AntVersus::KickCost))
	{
		return;
	}
	KickReadyTime = Now + 0.95f;
	StartAct(HumanAct::Kick, 1, KickPoint());
	AntAudio::Everyone(this, EAntSfx::BatWhoosh, KickPoint(), 0.7f);
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { DoKickImpact(); }), HumanAct::KickHit, false);
}

int32 AHumanCharacter::HitHousehold(const FVector& P, float Radius, const FVector& Dir, float S)
{
	if (!HasAuthority() || (!IsPlayerControlled() && !bWild)) { return 0; }   // (his AI swats at ants beside grandma all day: only a player means it)
	UWorld* W = GetWorld();
	int32 N = 0;
	const FVector D2 = Dir.GetSafeNormal2D().IsNearlyZero() ? GetActorForwardVector() : Dir.GetSafeNormal2D();
	for (TActorIterator<AHumanCharacter> It(W); It; ++It)
	{
		AHumanCharacter* H = *It;
		if (!H || H == this || H->Fig == HumanFig::Kid || FVector::Dist2D(H->GetActorLocation(), P) > Radius + (H->IsDown() ? 1500.f : 500.f)) { continue; }   // (the kid is out of this)
		if (H->IsDown())
		{
			// down already: the blow counts where it lands on the body
			float Near = 1.e9f;
			for (int32 i = 0; i < H->Segs.Num(); ++i) { Near = FMath::Min(Near, (float)FVector::Dist(H->Segs[i]->Bounds.Origin, P)); }
			if (Near > Radius + 250.f) { continue; }
		}
		H->Jolt(D2, FMath::Clamp(1.2f * S, 0.8f, 2.5f), 2);
		H->HurtAt(P, D2, 130.f * S, 1, GetController());
		if (S > 0.35f) { Bloody(S); }
		AntAudio::Everyone(this, EAntSfx::PunchFlesh, P, FMath::Clamp(S, 0.8f, 1.8f));
		if (H->IsDown()) { H->StartRag(D2 * 1300.f * S + FVector(0.f, 0.f, 700.f), 0.5f, 2, TEXT("лежачего")); ++N; continue; }
		H->Topple(D2, TEXT("ударили"));
		++N;
	}
	for (TActorIterator<ACritter> It(W); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), P) > Radius + It->BodyLength() * 0.5f) { continue; }
		It->Punt(D2 * 9000.f * FMath::Clamp(S, 0.6f, 2.f));
		++N;
	}
	if (N > 0) { UE_LOG(LogTemp, Display, TEXT("ANTHEAVY a blow at %s landed on %d of the household (x%.2f)"), *P.ToCompactString(), N, S); }
	return N;
}

void AHumanCharacter::DoKickImpact()
{
	if (Act.Kind != HumanAct::Kick || IsDown() || bKnockedOut)
	{
		return;
	}
	UWorld* W = GetWorld();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector P = KickPoint();
	// A running kick carries his momentum.
	const float Run = 1.f + FMath::Clamp((float)FVector::DotProduct(GetVelocity(), Fwd) / 1400.f, 0.f, 0.6f);
	const float S = StrengthK * Run * FMath::Sqrt(FMath::Max(0.25f, BodyMassK));
	const int32 N = AntWreck::Hit(W, P, 700.f, (Fwd + FVector(0.f, 0.f, 0.45f)).GetSafeNormal() * 22.f * S, 25.f * S, this, TEXT("пинок"));
	if (AAntSwarm* Swarm = AAntSwarm::Get(W))
	{
		Swarm->KillInSphere(FVector(P.X, P.Y, FeetZ()), 300.f);
	}
	int32 Ants = 0;
	for (TActorIterator<AAntCharacter> It(W); It; ++It)
	{
		AAntCharacter* Ant = *It;
		if (!Ant || Ant->bDead || Ant->IsInNest() || Ant->IsAttached() || Ant->GetRiddenHuman() == this || InCover(W, Ant->GetActorLocation()))
		{
			continue;
		}
		const FVector A = Ant->GetActorLocation();
		if (FVector::Dist2D(A, P) < 650.f && A.Z - FeetZ() < 900.f)
		{
			UGameplayStatics::ApplyDamage(Ant, 60.f * S, GetController(), this, UDamageType::StaticClass());
			if (!Ant->bDead)
			{
				Ant->ApplyLaunch((Fwd * 1600.f * FMath::Min(S, 2.f) + FVector(0.f, 0.f, 700.f)) * AntKit::SpeedK);
				if (Ant->Carrying) { Ant->LetGo(); }
			}
			++Ants;
		}
	}
	const int32 KickFolk = HitHousehold(P, 650.f, Fwd, S);
	Feel(KickFolk > 0 ? EHumanFeel::HitFlesh : N + Ants > 0 ? EHumanFeel::HitThing : EHumanFeel::Swing, 0.9f * FMath::Min(S, 1.6f), P, Fwd + FVector(0.f, 0.f, 0.3f));
	// A punt into something that does not give: the foot stops dead and the body lurches back.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanKick), false, this);
	const FVector From = FVector(GetActorLocation().X, GetActorLocation().Y, P.Z);
	if (N == 0 && W->LineTraceSingleByChannel(Hit, From, P + Fwd * 150.f, ECC_Pawn, Q))
	{
		Jolt(-Fwd, 0.6f, 1);
	}
	else
	{
		Jolt(Fwd, 0.35f, 0);
	}
	AntAudio::Everyone(this, EAntSfx::SlipperSlap, P, FMath::Clamp(0.8f * S, 0.6f, 1.8f));   // the punt (what it hits rings by its own material: AntWreck)
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY kick at %s: %d things, %d ants (x%.2f)"), *P.ToCompactString(), N, Ants, S);
}

void AHumanCharacter::ThrowHeld(const FVector& InDir)
{
	if (!HasAuthority() || bKnockedOut || IsDown() || bStunned)
	{
		return;
	}
	const FVector Dir = (InDir.GetSafeNormal() + FVector(0.f, 0.f, 0.12f)).GetSafeNormal();
	if (IsGripping())
	{
		// what the hands hold (HumanRag.cpp) goes flying
		ReleaseGrip(0, Dir); ReleaseGrip(1, Dir);
		NextGripTry[0] = NextGripTry[1] = GetWorld()->GetTimeSeconds() + 0.7f;
		AntAudio::Everyone(this, EAntSfx::BatWhoosh, GetActorLocation() + FVector(0.f, 0.f, 900.f), 1.1f);
		return;
	}
	if (Held)
	{
		// Food: the left arm throws it (GrabOrThrow) and it is watched in flight: what it hits takes the blow.
		AKitchenLoot* L = Held;
		GrabOrThrow(GetActorLocation(), Dir);
		FThrownThing T;
		T.What = L;
		T.Until = GetWorld()->GetTimeSeconds() + 3.f;
		T.Kg = FMath::Max(1, L->Weight) * AKitchenLoot::KgPerWeight;
		ThrownThings.Add(T);
		UE_LOG(LogTemp, Display, TEXT("ANTHEAVY throw: food %s (%.0f kg)"), *L->LootName, T.Kg);
		return;
	}
	AHumanWeapon* Wp = WeaponOf(this);
	if (!Wp)
	{
		if (AAntPlayerController* PC = Cast<AAntPlayerController>(GetController())) { PC->ClientToast(TEXT("Нечего бросать: E — взять еду или оружие")); }
		return;
	}
	if (IsBodyBusy() || !AntVersus::Spend(this, AntVersus::SwingCost(this)))
	{
		return;
	}
	// The weapon: the right arm goes back over the shoulder and lets it fly (the swing's motion, released at its top).
	StartAct(HumanAct::Swat, 0, GetActorLocation() + FVector(0.f, 0.f, 900.f * FigScale) + Dir * 3000.f);
	const float Release = FMath::Max(0.4f, AntWeapons::SwingWindup(this, HumanBody::Style(Fig).SwatHit)) * 0.85f;
	TWeakObjectPtr<AHumanWeapon> WeakWp(Wp);
	const float S = FMath::Sqrt(FMath::Max(0.25f, StrengthK));
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, WeakWp, Dir, S]()
	{
		AHumanWeapon* Mine = WeakWp.Get();
		if (!Mine || Mine->Holder != this)
		{
			return;
		}
		const FVector From = GetPalmLocation(1) + Dir * 200.f;
		Mine->Launch(this, From, Dir * 3400.f * S + FVector(0.f, 0.f, 500.f));
		AntAudio::Everyone(this, EAntSfx::BatWhoosh, From, 1.2f);
	}), Release, false);
	SwatReadyTime = GetWorld()->GetTimeSeconds() + Release + 0.6f;
}

// ---------------------------------------------------------------------------------------------
// Going down, lurching
// ---------------------------------------------------------------------------------------------

bool AHumanCharacter::Topple(const FVector& Dir, const TCHAR* Why)
{
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	if (HasAuthority() && Fig != HumanFig::Kid && !IsDown() && StartRag(Dir.GetSafeNormal2D() * FMath::Max(1000.f, (float)GetVelocity().Size2D()) + FVector(0.f, 0.f, 500.f), IsPlayerControlled() ? 0.6f : 2.f, 0, Why))
	{
		AntWeapons::Drop(this, TEXT("упал"));
		return true;
	}
	if (!HasAuthority() || !bNewBody || Fig != HumanFig::Dad || bKnockedOut || bStunned || IsDown() || Act.Kind == HumanAct::Sit)
	{
		return false;
	}
	FVector Fwd = Dir.GetSafeNormal2D();
	if (Fwd.IsNearlyZero())
	{
		Fwd = GetActorForwardVector().GetSafeNormal2D();
	}
	// The slip's fall (HumanAct::Fall): he goes down backwards, the feet shoot forward; he lies, sits up and gets up.
	const FRotator Face(0.f, (float)Fwd.Rotation().Yaw, 0.f);
	SetActorRotation(Face);
	if (Controller) { Controller->SetControlRotation(Face); }
	GetCharacterMovement()->StopMovementImmediately();
	if (IsPlayerControlled() && !IsLocallyControlled())
	{
		ClientStagger(Fwd, -1.f);
	}
	const FVector Floor(GetActorLocation().X, GetActorLocation().Y, FeetZ());
	StartAct(HumanAct::Fall, 0, Floor - Fwd * 2300.f * FigScale);
	bSpraying = false;
	bStompPending = false;
	bCharging = false;
	bTowel = false;
	FallImpactAt = Now + HumanAct::FallHit;
	NextFallTime = Now + HumanAct::FallUp + 20.f;
	BackAcheUntil = Now + HumanAct::FallUp + 6.f;
	if (Held)
	{
		AKitchenLoot* L = Held;
		Held = nullptr;
		if (IsValid(L) && L->bHeld) { L->Throw(Fwd * 900.f + FVector(0.f, 0.f, 1500.f)); }
	}
	AntWeapons::Drop(this, TEXT("упал"));
	AntAudio::Everyone(this, EAntSfx::HumanSlip, GetActorLocation() + FVector(0.f, 0.f, 600.f), 1.f);   // slip and heavy fall
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY topple: the Human goes down at %s (%s)"), *GetActorLocation().ToCompactString(), Why ? Why : TEXT("-"));
	return true;
}

void AHumanCharacter::Jolt(const FVector& Dir, float Strength, uint8 Kind)
{
	if (!HasAuthority())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Kind >= 3 && Kind <= 4)
	{
		if (Now < NextHandJolt) { return; }   // a swarm on the hand: not a jerk per bite
		NextHandJolt = Now + 0.3f;
	}
	MulticastJolt(Dir.GetSafeNormal(), FMath::Clamp(Strength, 0.f, 3.f), Kind);
}

void AHumanCharacter::MulticastJolt_Implementation(FVector_NetQuantizeNormal Dir, float Strength, uint8 Kind)
{
	FHumanRig& R = Rig;
	const FVector DB = GetActorTransform().InverseTransformVectorNoScale(FVector(Dir));
	const float S = Strength;
	if (Kind <= 2) { FeelNow(EHumanFeel::Bump, FMath::Min(1.2f, S * (Kind == 2 ? 0.9f : 0.5f)), Dir); }
	if (Kind == 3 || Kind == 4)
	{
		// A bitten hand jerks away (and the arm shakes a little).
		R.PHandV[Kind - 3] += 1400.f * S;
		R.PArmV[Kind - 3] += 120.f * S * (FMath::RandBool() ? 1.f : -1.f);
		return;
	}
	// The push goes into the springs of the body: the torso lurches the way it was pushed, the pelvis is shoved, it twists a little.
	R.PLeanV += (float)DB.X * 170.f * S;
	R.PSideV += (float)-DB.Y * 120.f * S;
	R.POffV += FVector(DB.X, DB.Y, 0.f) * 900.f * S;
	R.PTwistV += FMath::FRandRange(-70.f, 70.f) * S;
	for (int32 s = 0; s < 2; ++s) { R.PArmV[s] += (float)-DB.X * 140.f * S; }
	if (Kind == 2)
	{
		R.PFlail = FMath::Min(1.f, R.PFlail + 0.9f * S);   // the arms go out: he is trying not to go down
	}
	if (Kind == 5 && GetNetMode() != NM_DedicatedServer)
	{
		// The jump-stomp's landing, here (cosmetic): dust, the cameras jolt.
		const FVector P = FVector(Act.Target);
		AntFx::StompDust(this, P + FVector(0.f, 0.f, 6.f));
		AntFx::LandDust(this, P + FVector(0.f, 0.f, 6.f), FVector::UpVector, 1400.f * FigScale);
		AntFilm::Shake(this, P, 1.f, 9000.f);
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (AAntCharacter* Me = Cast<AAntCharacter>(PC->GetPawn()))
			{
				Me->AddTrauma(FMath::Clamp(1.f - (float)FVector::Dist(Me->GetActorLocation(), P) / 7000.f, 0.f, 1.f));
			}
		}
	}
	if (Kind == 2 && IsLocallyControlled())
	{
		AntFilm::Shake(this, GetActorLocation(), 0.5f * FMath::Min(S, 1.5f), 4000.f);
	}
}

// ---------------------------------------------------------------------------------------------
// The floor jumps (stomps): pieces round the point are shoved out, light things hop, fixtures go over
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::Shockwave(const FVector& P, float Radius, float Power, const TCHAR* Why)
{
	UWorld* W = GetWorld();
	if (!HasAuthority() || !AntWreck::Enabled() || Power <= 0.f)
	{
		return;
	}
	struct FCand { int32 Inst; float D; FVector C; float Mass; uint8 Mat; };
	TArray<FCand> Cands;
	const float Floor = (float)P.Z;
	for (const AntWreck::FPiece& Pc : AntWreck::Pieces(W))
	{
		if (Pc.bFixed || Pc.Box.Min.Z > Floor + 1800.f || Pc.Mass > 40.f)
		{
			continue;   // built in, high on the wall, or too heavy to jump
		}
		const FVector C = Pc.Box.GetCenter();
		const float D = (float)FVector::Dist2D(C, P);
		if (D < Radius)
		{
			Cands.Add({ Pc.Inst, D, C, Pc.Mass, Pc.Mat });
		}
	}
	// Bodies already awake / moved: their own place.
	for (TActorIterator<AAntWreckBody> It(W); It; ++It)
	{
		for (FCand& Cd : Cands)
		{
			if (Cd.Inst == It->Inst) { Cd.C = It->WorldBox().GetCenter(); Cd.D = (float)FVector::Dist2D(Cd.C, P); }
		}
	}
	Cands.Sort([](const FCand& A, const FCand& B) { return A.D < B.D; });
	int32 N = 0;
	for (const FCand& Cd : Cands)
	{
		if (N >= 14 || Cd.D >= Radius)
		{
			continue;
		}
		const float K = 1.f - Cd.D / Radius;
		const bool bLight = Cd.Mass < 4.f;
		// m/s: a light thing hops, a heavier one is shoved out along the floor.
		const FVector Out = (Cd.C - P).GetSafeNormal2D();
		const FVector V = (Out * (bLight ? 0.5f : 0.45f) + FVector(0.f, 0.f, bLight ? 1.1f : 0.25f)) * K * Power;
		const FVector J = V * Cd.Mass;
		const float Dmg = (Cd.Mat == AntWreck::Glass || Cd.Mat == AntWreck::China) ? 6.f * K * Power : 0.f;
		if ((float)J.Size() > AntWreck::Class(Cd.Mat).WakeK * Cd.Mass || Dmg >= 1.f)
		{
			AntWreck::HitPiece(W, Cd.Inst, Cd.C + FVector(0.f, 0.f, -30.f), J, Dmg, this);
			++N;
		}
	}
	int32 Props = 0, Fx = 0;
	for (TActorIterator<AKitchenProp> It(W); It; ++It)
	{
		const FVector Q = It->GetActorLocation();
		const float D = (float)FVector::Dist2D(Q, P);
		if (D < Radius && Q.Z - Floor < 2000.f)
		{
			const float K = 1.f - D / Radius;
			It->Jolt((FVector(Q - P).GetSafeNormal2D() * 160.f * K + FVector(0.f, 0.f, 240.f + 260.f * K)) * FMath::Min(Power, 2.5f) + FMath::VRand() * 50.f, this);
			++Props;
		}
	}
	for (TActorIterator<AKitchenFixture> It(W); It; ++It)
	{
		AKitchenFixture* F = *It;
		const float D = F->DistanceTo(P);
		if (D < Radius * 0.5f && F->State == AKitchenFixture::Fixed && (1.f - D / (Radius * 0.5f)) * Power > 0.9f && F->GetActorLocation().Z - Floor < 1900.f)
		{
			F->Fall((F->GetActorLocation() - P).GetSafeNormal2D(), nullptr, Why);
			++Fx;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY shockwave %s at %s r=%.0f x%.2f: %d pieces, %d props, %d fixtures (awake %d)"), Why, *P.ToCompactString(), Radius, Power, N, Props, Fx, AAntWreckBody::NumAwake(W));
}

// ---------------------------------------------------------------------------------------------
// What his body runs into (server)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::BodyContacts(float Dt)
{
	UWorld* W = GetWorld();
	const FVector V = GetVelocity() * FVector(1.f, 1.f, 0.f);
	const float Speed = (float)V.Size();
	// The momentum he brings: last tick's velocity when this tick's is lower (a blocking hit has already eaten this tick's).
	// (capped at his top speed: a shove out of an overlap by a woken table is not his momentum)
	// (v15.10: a player is quicker than what the thresholds below were made for)
	const FVector MV = (PrevBodySpeed > Speed ? PrevBodyVel : V).GetClampedToMaxSize(GetWalkSpeed() * 1.15f + 100.f) * (IsPlayerControlled() ? 0.66f : 1.f);
	const float MS = (float)MV.Size();
	const float DropK = PrevBodySpeed > 1.f ? Speed / PrevBodySpeed : 1.f;
	PrevBodyVel = V;
	PrevBodySpeed = Speed;
	if (!HasAuthority() || Fig != HumanFig::Dad || !bNewBody || bAway || IsDown() || Act.Kind == HumanAct::Sit || MS < 120.f)
	{
		return;
	}
	const float Now = W->GetTimeSeconds();
	// A player, an angry Human (rage 2+, his rampage) or a scripted puppet shoves the furniture about; the calm AI only nudges food.
	const bool bRough = IsPlayerControlled() || Rage >= 2 || bDevPuppet;
	const FVector Dir = MV / MS;
	const FVector Loc = GetActorLocation();
	const float Feet = FeetZ();
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const float CR = Cap->GetScaledCapsuleRadius(), CH = Cap->GetScaledCapsuleHalfHeight();
	const FVector Probe = Loc + Dir * FMath::Min(MS * 0.12f, 220.f);
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanBody), false, this);
	FCollisionObjectQueryParams OQ;
	OQ.AddObjectTypesToQuery(ECC_WorldStatic);
	OQ.AddObjectTypesToQuery(ECC_WorldDynamic);
	OQ.AddObjectTypesToQuery(ECC_PhysicsBody);
	W->OverlapMultiByObjectType(Hits, Probe, FQuat::Identity, OQ, FCollisionShape::MakeCapsule(CR + 70.f, CH - 40.f), Q);
	const float Mh = BodyKg * FMath::Max(0.25f, BodyMassK);
	bool bBlocked = false;
	FVector BlockAt = FVector::ZeroVector;
	TSet<UObject*> Seen;
	for (const FOverlapResult& O : Hits)
	{
		UPrimitiveComponent* C = O.GetComponent();
		AActor* A = O.GetActor();
		if (!C || !A || A == this || Cast<APawn>(A) || C->ComponentHasTag(TEXT("AntsOnly")))
		{
			continue;
		}
		const FBox B = C->Bounds.GetBox();
		if (B.Min.Z > Feet + 2600.f || B.Max.Z < Feet + 25.f)
		{
			continue;   // over his head, or flat on the floor
		}
		// The contact: the nearest point of it at about his hips (or its top, if lower: a table is pushed at its edge and tips).
		const float Z = FMath::Clamp(Feet + 1500.f * FigScale, (float)B.Min.Z, (float)B.Max.Z);
		const FVector Pt = B.GetClosestPointTo(FVector(Loc.X, Loc.Y, Z));
		FVector To = (Pt - Loc) * FVector(1.f, 1.f, 0.f);
		To = To.IsNearlyZero() ? Dir : To.GetSafeNormal();
		const float Approach = (float)FVector::DotProduct(MV, To);
		if (Approach < 100.f)
		{
			continue;   // not going into it
		}
		AAntWreckBody* Body = Cast<AAntWreckBody>(A);
		const int32 Inst = Body ? Body->Inst : AntWreck::PieceOfComponent(W, C);
		UObject* Key = Body ? (UObject*)Body : Inst >= 0 ? (UObject*)C : (UObject*)A;
		if (Seen.Contains(Key))
		{
			continue;
		}
		Seen.Add(Key);
		const float* Last = ContactCool.Find(Key);
		const bool bCool = Last && Now - *Last < 0.3f;
		if (AKitchenLoot* L = Cast<AKitchenLoot>(A))
		{
			if (L->bHeld || L->bIsGear || bCool)
			{
				continue;
			}
			// Food is punted along: a little faster than he goes, a hop at a run.
			const float K = bRough ? 1.f : 0.5f;
			if (bRough && L->IsCarried() && Approach > 650.f) { L->ReleaseAll(); }
			L->Kick((To * Approach * 1.3f + FVector(0.f, 0.f, 150.f + 0.25f * Approach)) * K, Pt);
			ContactCool.Add(Key, Now);
			continue;
		}
		if (AKitchenProp* Pr = Cast<AKitchenProp>(A))
		{
			if (!bCool)
			{
				Pr->Jolt(To * Approach * (bRough ? 0.9f : 0.4f) + FVector(0.f, 0.f, 200.f), this);
				ContactCool.Add(Key, Now);
			}
			continue;
		}
		if (AKitchenFixture* Fx = Cast<AKitchenFixture>(A))
		{
			if (!bCool && bRough && Approach > 450.f)
			{
				if (Fx->State == AKitchenFixture::Fixed) { Fx->PushDir = To; Fx->Fall(To, nullptr, TEXT("человек задел")); }
				else if (Fx->State == AKitchenFixture::Lying && Fx->IsBreakable() && Approach > 900.f) { Fx->BreakNow(nullptr); }
				ContactCool.Add(Key, Now);
			}
			continue;
		}
		if (Inst < 0)
		{
			// The walls, the built-in architecture: it stops him (blocking stuff only).
			if (C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && Approach > 0.6f * MS)
			{
				bBlocked = true;
				BlockAt = Pt;
			}
			continue;
		}
		const AntWreck::FPiece* Pc = AntWreck::PieceOf(W, Inst);
		if (!Pc)
		{
			continue;
		}
		const float Mo = Body ? Body->Mass : Pc->Mass;
		const bool bFixed = Body ? Body->bFixed : Pc->bFixed;
		if (!bRough)
		{
			continue;   // the calm AI does not wreck his own kitchen
		}
		if (Body && Body->IsBroken())
		{
			continue;
		}
		if (bCool)
		{
			continue;
		}
		// A heavy body into a lighter one: it goes off at about his speed (x2 m/(M+m), a little lost in the crash); light ones fly.
		const float Ratio = 2.f * Mh / (Mh + Mo) * 0.75f * (Mo < 8.f ? 1.25f : 1.f);
		const float VT = Approach * Ratio;
		const float VObj = (Body && Body->bAwake && Body->Root) ? (float)FVector::DotProduct(Body->Root->GetPhysicsLinearVelocity(), To) : 0.f;
		const float Dv = FMath::Max(0.f, VT - VObj);
		const FVector JDir = (To + FVector(0.f, 0.f, (Mo < 8.f && Approach > 800.f) ? 0.35f : 0.05f)).GetSafeNormal();
		const FVector J = JDir * Mo * Dv / UuPerM;   // kg m/s
		const float Dmg = bRough ? 30.f * FMath::Max(0.25f, BodyMassK) * FMath::Max(0.f, (Approach - 750.f) / 700.f) : 0.f;
		const AntWreck::FClassDef& Cl = AntWreck::Class(Body ? Body->Mat : Pc->Mat);
		// Walking into a table pushes it along (lighter than him, not an appliance): it wakes even under the strike's threshold.
		const bool bPush = bRough && Approach > 300.f && !bFixed && Mo < Mh && Cl.WakeK < 1.f;
		const bool bGives = !bFixed && ((Body && Body->bAwake) || (float)J.Size() > Cl.WakeK * Mo || bPush);
		if (bGives || Dmg >= 1.f)
		{
			AAntWreckBody* Hit = Body;
			if (Body) { Body->TakeHit(Pt, J, Dmg, this); }
			else { Hit = AntWreck::HitPiece(W, Inst, Pt, J, Dmg, this); }
			if (bPush && Hit && !Hit->bAwake && !Hit->IsBroken())
			{
				Hit->Wake(J, Pt);
			}
			ContactCool.Add(Key, Now);
			++BumpCount;
			if (Now >= NextContactLog || Approach > 900.f)
			{
				NextContactLog = Now + 0.5f;
				const TConstArrayView<FKitchenArtInst> All = KitchenArt::Instances();
				UE_LOG(LogTemp, Display, TEXT("ANTHEAVY body hits %s (%s %.1f kg) at %.0f uu/s: %s, impulse %.1f, damage %.0f (awake %d)"), All.IsValidIndex(Inst) ? All[Inst].Name : TEXT("?"),
					Cl.Name, Mo, Approach, bGives ? TEXT("shoved") : TEXT("held"), (float)J.Size(), Dmg, AAntWreckBody::NumAwake(W));
			}
			if (Hit && Mo > 15.f && Approach > 850.f)
			{
				// A table hit at a run: what stands on it jumps, some of it goes over the edge.
				const float K = FMath::Clamp((Approach - 850.f) / 600.f, 0.2f, 1.f);
				const FBox Top = Hit->WorldBox().ExpandBy(FVector(60.f, 60.f, 400.f));
				const int32 Spilled = AntWreck::ShakeRiders(Hit, To * Approach * 0.5f + FVector(0.f, 0.f, 500.f * K), 0.35f + 0.5f * K);
				for (TActorIterator<AKitchenProp> It(W); It; ++It)
				{
					if (Top.IsInside(It->GetActorLocation())) { It->Jolt(To * 300.f * K + FVector(0.f, 0.f, 350.f * K) + FMath::VRand() * 60.f, this); }
				}
				for (TActorIterator<AKitchenLoot> It(W); It; ++It)
				{
					if (!It->bHeld && !It->IsCarried() && Top.IsInside(It->GetActorLocation())) { It->Kick(To * 500.f * K + FVector(0.f, 0.f, 600.f * K) + FMath::VRand() * 80.f, It->GetActorLocation()); }
				}
				UE_LOG(LogTemp, Display, TEXT("ANTHEAVY the top of it jumps: %d riders spilled (k %.2f)"), Spilled, K);
			}
			if (Mo > 6.f && Approach > 450.f)
			{
				AntAudio::Everyone(this, EAntSfx::SoftThud, Pt, FMath::Clamp(Approach / 1300.f, 0.4f, 1.5f));   // his body into it (the piece rings by its material)
			}
			if (bGives && Mo > 6.f)
			{
				Jolt(-To, FMath::Clamp(Approach / 1500.f, 0.15f, 0.6f) * FMath::Min(1.f, Mo / Mh * 2.f), 0);   // the shove goes back into him a little
			}
		}
		if (!bGives && Approach > 0.6f * MS)
		{
			bBlocked = true;
			BlockAt = Pt;
		}
	}
	// Ran into something that does not give: he reels back (and at a run he may go down). The probe sees it a moment before the
	// capsule meets it: the blow is armed with the speed he had, and fires when his speed really drops.
	if (bBlocked && MS > 850.f && (Now >= BlockArmedUntil || MS > BlockSpeed))
	{
		BlockArmedUntil = Now + 0.45f;
		BlockSpeed = MS;
		BlockDir = Dir;
		BlockPoint = BlockAt;
	}
	if (Now < BlockArmedUntil && BlockSpeed > 850.f && DropK < 0.6f && Speed < 0.6f * BlockSpeed && Now >= NextStaggerAt)
	{
		BlockArmedUntil = 0.f;
		const float MSb = BlockSpeed;
		const FVector Dirb = BlockDir;
		BlockAt = BlockPoint;
		NextStaggerAt = Now + 1.2f;
		const float K = FMath::Clamp((MSb - 850.f) / 700.f, 0.f, 1.f);
		Jolt(-Dirb, 0.6f + 0.9f * K, 2);
		StaggerUntil = Now + (IsPlayerControlled() ? 0.15f + 0.2f * K : 0.4f + 0.5f * K);
		const FVector Back = -Dirb * (450.f + 650.f * K);
		if (IsPlayerControlled() && !IsLocallyControlled()) { ClientStagger(Back, 0.4f + 0.5f * K); }
		else { LaunchCharacter(Back, true, false); }
		AntAudio::Everyone(this, EAntSfx::SoftThud, BlockAt, 1.f + K);
		AntAudio::Everyone(this, EAntSfx::HumanGrumble, GetActorLocation() + FVector(0.f, 0.f, 2800.f), 1.f);
		AntAudio::Excite(this, 0.35f + 0.3f * K, BlockAt);
		UE_LOG(LogTemp, Display, TEXT("ANTHEAVY stagger: ran into something solid at %.0f uu/s (k %.2f) at %s"), MSb, K, *BlockAt.ToCompactString());
		if (bRough && IsPlayerControlled() && MSb > 1350.f)
		{
			// at full tilt into a wall: he bounces off it, loose
			StaggerUntil = -100.f;
			StartRag(-Dirb * MSb * 0.55f + FVector(0.f, 0.f, 900.f), 0.5f, 2, TEXT("влетел в стену"));
		}
		else if (bRough && MSb > 1150.f && FMath::FRand() < 0.3f + 0.5f * K)
		{
			FTimerHandle H;
			const FVector D = Dirb;
			GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, D]() { Topple(D, TEXT("врезался на бегу")); }), 0.25f, false);
		}
	}
	if (ContactCool.Num() > 64)
	{
		for (auto It = ContactCool.CreateIterator(); It; ++It) { if (!It.Key().IsValid() || Now - It.Value() > 2.f) { It.RemoveCurrent(); } }
	}
}

void AHumanCharacter::TickThrown(float Dt)
{
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 i = ThrownThings.Num() - 1; i >= 0; --i)
	{
		FThrownThing& T = ThrownThings[i];
		AKitchenLoot* L = Cast<AKitchenLoot>(T.What.Get());
		if (!L || Now > T.Until)
		{
			ThrownThings.RemoveAt(i);
			continue;
		}
		if (L->bHeld)
		{
			continue;   // still in the hand (the arm has not let go yet)
		}
		const FVector V = L->GetVelocity();
		const float Was = (float)T.LastVel.Size();
		if (Was > 900.f && (float)V.Size() < Was * 0.5f)
		{
			// It hit something: what is there takes the blow.
			const FVector At = L->GetActorLocation();
			const int32 N = AntWreck::Hit(GetWorld(), At, 380.f, T.LastVel.GetSafeNormal() * T.Kg * Was / UuPerM * 1.5f, T.Kg * Was / 1000.f * 3.f * StrengthK, this, TEXT("брошенная еда"));
			UE_LOG(LogTemp, Display, TEXT("ANTHEAVY thrown %s hit at %s at %.0f uu/s: %d things"), *L->LootName, *At.ToCompactString(), Was, N);
			ThrownThings.RemoveAt(i);
			continue;
		}
		T.LastVel = V;
	}
}

// ---------------------------------------------------------------------------------------------
// Every tick: the movement's weight, the sprint, the contacts, the camera
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::TickHeavyBody(float Dt)
{
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	UCharacterMovementComponent* CM = GetCharacterMovement();
	const bool bDad = Fig == HumanFig::Dad && bNewBody;
	const bool bDevDrive = DevInputUntil > Now;
	const bool bPlayer = IsPlayerControlled() || bDevDrive;
	const float Speed = (float)GetVelocity().Size2D();
	// The sprint winds up: it takes a second and a half of running to reach its top speed (every machine, from the replicated flag).
	const bool bRun = bSprinting && Speed > 200.f && !IsDown() && !bKnockedOut && !bStunned && !IsStaggered() && !IsRooted();
	SprintRamp = FMath::FInterpConstantTo(SprintRamp, bRun ? 1.f : 0.f, Dt, bRun ? (bPlayer ? 2.2f : 0.7f) : (bPlayer ? 3.2f : 1.8f));
	if (bDad)
	{
		if (bPlayer)
		{
			if (HasAuthority() && (Act.Kind == HumanAct::Sit || Act.Kind == HumanAct::Busy)) { EndBusy(); }   // taken over in his armchair: up he gets
			// A 90 kg giant: slow to get going, slow to stop (no stopping on a dime), a change of direction carries the old one for a moment.
			const float MK = FMath::Sqrt(FMath::Max(0.25f, BodyMassK));
			// (v15.4: livelier off the mark, and he slides: turns and stops cost distance)
			// (v15.10: light on his feet: off at once, stops in a step; the load in his hands slows him)
			const float LK = MK * (1.f + HeldKg / 45.f);
			CM->MaxAcceleration = 7200.f / LK;
			CM->BrakingDecelerationWalking = 5200.f / LK;
			CM->GroundFriction = 6.5f / LK;
			CM->MaxStepHeight = 420.f;
			CM->GravityScale = 7.f;
			CM->AirControl = 0.35f;
			CM->bUseSeparateBrakingFriction = true;
			CM->BrakingFriction = 1.6f;
			// The body turns after the camera, not with it: the heavier and the faster, the slower.
			bUseControllerRotationYaw = false;
			// He runs where he runs; hands, blows and aiming turn him to the camera.
			const bool bFree = !IsDown() && !IsStaggered() && Act.Kind != HumanAct::Sit;
			if ((HandBits & (HoldBits ? 0x30 : 15)) || bCharging || bSpraying || IsBodyBusy() || Now - FMath::Max(PunchAt[0], PunchAt[1]) < 0.8f) { FaceCamUntil = Now + 0.7f; }
			const bool bFaceCam = bFirstPerson || Now < FaceCamUntil || GetLastMovementInputVector().IsNearlyZero();
			CM->bOrientRotationToMovement = bFree && !bFaceCam;
			CM->bUseControllerDesiredRotation = bFree && bFaceCam;
			// v15.12: the turn eases out: fast while there is far to go, slow at the end of it
			{
				const FVector Mv = CM->GetCurrentAcceleration();
				const float WantYaw = (CM->bOrientRotationToMovement && !Mv.IsNearlyZero()) ? (float)Mv.Rotation().Yaw : Controller ? (float)Controller->GetControlRotation().Yaw : (float)GetActorRotation().Yaw;
				const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees((float)GetActorRotation().Yaw, WantYaw));
				CM->RotationRate = FRotator(0.f, FMath::Clamp(Off * (bFirstPerson ? 14.f : 9.f), 25.f, FMath::Lerp(900.f, 560.f, SprintRamp)) / LK, 0.f);
			}
		}
		else if (!bUseControllerRotationYaw)
		{
			// Back to the AI: his movement as it always was.
			CM->MaxAcceleration = 2048.f;
			CM->BrakingDecelerationWalking = 2048.f;
			CM->GroundFriction = 8.f;
			CM->bUseSeparateBrakingFriction = false;
			CM->bUseControllerDesiredRotation = false;
			CM->bOrientRotationToMovement = false;
			CM->GravityScale = 1.f;
			Tool = 1;
			bUseControllerRotationYaw = true;
		}
	}
	if (bDevDrive && Controller && !IsRooted() && !IsStaggered() && !IsDown())
	{
		const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), DevInput.X);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), DevInput.Y);
	}
	// Space held: the stomp becomes a jump-stomp (the owner's machine decides).
	if (JumpDownAt >= 0.f && !bJumpFired && W->GetRealTimeSeconds() - JumpDownAt > 0.38f)
	{
		bJumpFired = true;
		ServerJumpStomp();
	}
	BodyContacts(Dt);
	if (HasAuthority())
	{
		TickThrown(Dt);
	}
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		TickCamera(Dt);
		TickKeyScript();
		static const bool bJit = FParse::Param(FCommandLine::Get(), TEXT("AntJit"));
		if (bJit && Camera && Rig.Rag.bInit)
		{
			// dev: how smooth it is, a line a frame -> Saved/jit.csv
			static FString Csv; static int32 N = 0;
			const APlayerController* Pj = Cast<APlayerController>(GetController());
			if (!Pj || !Pj->PlayerCameraManager) { return; }
			const FVector C = Pj->PlayerCameraManager->GetCameraLocation(), A = GetActorLocation();   // (what was drawn: the arm settles after this tick)
			const FRotator R = Pj->PlayerCameraManager->GetCameraRotation();
			const FVector H = Rig.Rag.X[FHumanRag::Hed] - A, L = Rig.Rag.X[FHumanRag::WrL] - A, Rr = Rig.Rag.X[FHumanRag::WrR] - A;
			Csv += FString::Printf(TEXT("%.4f,%.5f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%d\n"), Now, Dt, C.X, C.Y, C.Z, R.Pitch, R.Yaw, R.Roll, H.X, H.Y, H.Z, L.X, L.Y, L.Z, Rr.X, Rr.Y, Rr.Z, GetActorRotation().Yaw, (int32)Act.Kind);
			if (++N % 300 == 0) { FFileHelper::SaveStringToFile(Csv, *(FPaths::ProjectSavedDir() / TEXT("jit.csv"))); }
		}
	}
}

void AHumanCharacter::TickKeyScript()
{
	// Dev: -AntHumanDo="t:op args;..." on ANY machine (a client too): the local player's Human presses his own keys at those seconds
	// of this world (the same handlers and server RPCs as the keyboard): move f r secs | sprint 1|0 | fire [hold s] | jump [hold s]
	// | kick | throw | grab | aim yaw [pitch] | shot name. For two-copy network tests.
	struct FStep { float T; FString Op; TArray<FString> A; };
	static TArray<FStep> Steps;
	static bool bParsed = false;
	static int32 Next = 0;
	if (!bParsed)
	{
		bParsed = true;
		FString Script;
		if (FParse::Value(FCommandLine::Get(), TEXT("AntHumanDo="), Script, false))
		{
			TArray<FString> Parts;
			Script.ParseIntoArray(Parts, TEXT(";"));
			for (const FString& P : Parts)
			{
				FString L, R;
				if (!P.Split(TEXT(":"), &L, &R)) { continue; }
				FStep S;
				S.T = FCString::Atof(*L);
				R.TrimStartAndEnd().ParseIntoArrayWS(S.A);
				if (S.A.Num() == 0) { continue; }
				S.Op = S.A[0].ToLower();
				Steps.Add(S);
			}
			UE_LOG(LogTemp, Display, TEXT("ANTHEAVY key script: %d steps"), Steps.Num());
		}
	}
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	static bool bStarted = false;
	if (!bStarted)
	{
		bStarted = true;
		while (Steps.IsValidIndex(Next) && Steps[Next].T < Now - 0.5f) { ++Next; }   // what was due before he was the Human is skipped
	}
	if (FireDownAt >= 0.f && KeyFireUpAt > 0.f && Now >= KeyFireUpAt) { KeyFireUpAt = -1.f; OnFireReleased(); }
	if (JumpDownAt >= 0.f && KeyJumpUpAt > 0.f && Now >= KeyJumpUpAt) { KeyJumpUpAt = -1.f; OnJumpReleased(); }
	while (Steps.IsValidIndex(Next) && Steps[Next].T <= Now)
	{
		const FStep& S = Steps[Next++];
		auto Num = [&S](int32 i, float Def) { return S.A.IsValidIndex(i) ? FCString::Atof(*S.A[i]) : Def; };
		UE_LOG(LogTemp, Display, TEXT("ANTHEAVY key %.1f: %s (%s)"), Now, *S.Op, GetNetMode() == NM_Client ? TEXT("client") : TEXT("host"));
		if (S.Op == TEXT("move")) { DevInput = FVector2D(Num(1, 1.f), Num(2, 0.f)); DevInputUntil = Now + Num(3, 2.f); }
		else if (S.Op == TEXT("sprint")) { if (Num(1, 1.f) > 0.5f) { OnSprintPressed(); } else { OnSprintReleased(); } }
		else if (S.Op == TEXT("fire")) { OnFirePressed(); KeyFireUpAt = Now + Num(1, 0.1f); }
		else if (S.Op == TEXT("jump")) { OnJumpPressed(); KeyJumpUpAt = Now + Num(1, 0.1f); }
		else if (S.Op == TEXT("kick")) { OnKickPressed(); }
		else if (S.Op == TEXT("dive")) { OnDivePressed(); }
		else if (S.Op == TEXT("duck")) { if (Num(1, 1.f) > 0.5f) { OnDuckPressed(); } else { DuckAt = -1.f; OnDuckReleased(); } }
		else if (S.Op == TEXT("tool")) { ServerSetTool((uint8)Num(1, 0.f)); }
		else if (S.Op == TEXT("lhand") || S.Op == TEXT("rhand")) { const int32 Sd = S.Op == TEXT("rhand") ? 1 : 0; if (Num(1, 1.f) > 0.5f) { HandPressed(Sd); } else { HandReleased(Sd); } }
		else if (S.Op == TEXT("throw")) { OnThrowPressed(); }
		else if (S.Op == TEXT("take")) { const int32 Sd = (int32)Num(1, 0.f) & 1; if (Num(2, 1.f) > 0.5f) { TakePressed(Sd); } else { TakeReleased(Sd); } }
			else if (S.Op == TEXT("eyes")) { ToggleEyes(); }
		else if (S.Op == TEXT("mouse")) { DevMouse = FVector2D(Num(1, 0.f), Num(2, 0.f)); DevMouseUntil = Now + Num(3, 0.3f); }
		else if (S.Op == TEXT("grab")) { OnGrabPressed(); }
		else if (S.Op == TEXT("aim") && Controller) { Controller->SetControlRotation(FRotator(Num(2, -12.f), Num(1, 0.f), 0.f)); }
		else if (S.Op == TEXT("shot"))
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("wreck") / (S.A.IsValidIndex(1) ? S.A[1] : FString(TEXT("key"))) + TEXT(".png"), true, false);
		}
	}
}

void AHumanCharacter::TickCamera(float Dt)
{
	if (!Camera || !SpringArm)
	{
		return;
	}
	if (!bCamInit)
	{
		BaseFov = Camera->FieldOfView;
		BaseSocket = SpringArm->SocketOffset;
		bCamInit = true;
	}
	const float Speed = (float)GetVelocity().Size2D();
	const float WalkK = FMath::Clamp(Speed / 700.f, 0.f, 1.6f);
	// A heavy stride: the view sways side to side with the steps and dips on each footfall; it lurches with the body.
	CamBob += Dt * (1.1f + 0.7f * SprintRamp) * 2.f * PI * FMath::Min(1.f, Speed / 250.f);
	TickFeel(Dt);
	const FVector Bob(0.f, FMath::Sin(CamBob * 0.5f) * 12.f * WalkK, 0.f);   // (v15.7: the dips come from the real footfalls, OnFootfall)
	const FVector Lurch(-Rig.POff.X * 0.5f, -Rig.POff.Y * 0.5f, -FMath::Abs(Rig.PLean) * 4.f);
	if (Fl.Arm <= 0.f) { Fl.Arm = SpringArm->TargetArmLength; Fl.Socket = SpringArm->SocketOffset; Fl.FovBase = Camera->FieldOfView; }
	Fl.Socket = FMath::VInterpTo(Fl.Socket, BaseSocket + Bob + Lurch + FVector(0.f, 430.f, -60.f) * Fl.Close, Dt, 12.f);
	SpringArm->SocketOffset = Fl.Socket + Fl.Off;
	SpringArm->TargetArmLength = Fl.Arm * FMath::Lerp(1.f, 0.70f, Fl.Close);
	// loose: the camera comes down to him
	const float ArmZ = (Act.Kind == HumanAct::Rag && Rig.Rag.bInit) ? FMath::Clamp((float)Rig.Rag.X[FHumanRag::Pel].Z - (float)GetActorLocation().Z + 700.f, -900.f, 1600.f) : bDuck ? 500.f : 1400.f;
	CamArmZ = FMath::FInterpTo(CamArmZ, ArmZ, Dt, 5.f);
	const float Az = (float)GetActorLocation().Z;
	if (!bCamZ || FMath::Abs(CamZ - Az) > 900.f) { CamZ = Az; bCamZ = true; }
	CamZ = FMath::FInterpTo(CamZ, Az, Dt, GetCharacterMovement()->IsFalling() ? 22.f : 9.f);
	SpringArm->SetRelativeLocation(FVector(0.f, 0.f, CamArmZ + CamZ - Az));
	{
		// v15.12: the engine's arm jumped by whole metres whenever a chair, a flag, a lamp came between; only what is built in counts now, and it
		// comes in quickly and goes out slowly
		SpringArm->bDoCollisionTest = false;
		const FRotator Cr = Controller ? Controller->GetControlRotation() : GetActorRotation();
		const FVector Piv = SpringArm->GetComponentLocation(), Off = Cr.RotateVector(SpringArm->SocketOffset) - Cr.Vector() * SpringArm->TargetArmLength;
		FCollisionQueryParams Qa(SCENE_QUERY_STAT(HumanArm), false, this);
		FHitResult Ha;
		const bool bA = GetWorld()->SweepSingleByObjectType(Ha, Piv, Piv + Off, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(70.f), Qa);
		const float Room = bA ? (Ha.bStartPenetrating ? 0.3f : FMath::Clamp((float)Ha.Time, 0.12f, 1.f)) : 1.f;
		ArmK = FMath::FInterpTo(ArmK, Room, Dt, Room < ArmK ? 16.f : 2.5f);
		SpringArm->TargetArmLength *= ArmK;
		SpringArm->SocketOffset *= ArmK;
	}
	ClearView();
	EyesK = FMath::FInterpConstantTo(EyesK, bFirstPerson ? 1.f : 0.f, Dt, 5.f);
	if (EyesK > 0.f && Controller)
	{
		// out of his eyes: the lens goes with the head, eased in the frame of the body, so that a step is a step and not a shake
		const bool bLoose = Act.Kind == HumanAct::Rag && Rig.Rag.bInit;
		const FVector HeadAt = Rig.Rag.bInit ? Rig.Rag.X[FHumanRag::Hed] : Segs[HumanSeg::Head]->Bounds.Origin;
		const FVector Loc = GetActorTransform().InverseTransformPositionNoScale(HeadAt);
		EyeLocal = EyeLocal.IsZero() ? Loc : FMath::VInterpTo(EyeLocal, Loc, Dt, bLoose ? 16.f : 8.f);
		const FVector Fw = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
		const FVector Eye = GetActorTransform().TransformPositionNoScale(EyeLocal) + Fw * 170.f + FVector(0.f, 0.f, 40.f + (bLoose ? 0.f : CamZ - Az));
		const float K = FMath::SmoothStep(0.f, 1.f, EyesK);
		SpringArm->SetWorldLocation(FMath::Lerp(SpringArm->GetComponentLocation(), Eye, K));
		SpringArm->SocketOffset = FMath::Lerp(SpringArm->SocketOffset, Fl.Off * 0.22f, K);
		SpringArm->TargetArmLength *= 1.f - K;
	}
	const float FovT = BaseFov + 10.f * SprintRamp * FMath::Min(1.f, Speed / 1000.f) + (AntLook::Real() ? 14.f : 8.f) * EyesK;
	Fl.FovBase = FMath::FInterpTo(Fl.FovBase, FovT - 6.f * Fl.Strain, Dt, 3.f);
	Camera->SetFieldOfView(Fl.FovBase + Fl.Fov);
	FVector FR = FeelShakeRot();
	if (AntLook::Real())
	{
		const float Tw = GetWorld()->GetTimeSeconds();
		const float Aw = 0.25f + 0.45f * EyesK * (0.6f + WalkK);
		FR += FVector(FMath::PerlinNoise1D(Tw * 0.9f) * Aw, FMath::PerlinNoise1D(Tw * 0.8f + 40.f) * Aw, FMath::PerlinNoise1D(Tw * 0.6f + 90.f) * Aw * 1.3f);
	}
	Camera->SetRelativeRotation(FRotator((float)FR.X, (float)FR.Y, Rig.PSide * 0.35f + FMath::Sin(CamBob * 0.5f) * 0.5f * WalkK + (float)FR.Z));
}

// ---------------------------------------------------------------------------------------------
// The semi-ragdoll springs (every machine, from PoseBody)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::ClearView()
{
	auto Draw = [](UPrimitiveComponent* C, bool bOn) { C->SetRenderInMainPass(bOn); C->SetRenderInDepthPass(bOn); };
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Now;
	if (!bFirstPerson && Camera && SpringArm)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanView), false, this);
		FCollisionObjectQueryParams Oq(FCollisionObjectQueryParams::AllDynamicObjects);
		Oq.AddObjectTypesToQuery(ECC_WorldStatic);
		const FVector Eye = Camera->GetComponentLocation(), Head = Segs[HumanSeg::Head]->Bounds.Origin, D = (Eye - Head).GetSafeNormal();
		// (a slab along the way, not a line: a door seen edge on fills half the picture too)
		const FVector A = Head + D * 330.f, B = Eye + D * 60.f;
		TArray<FOverlapResult> Ov;
		GetWorld()->OverlapMultiByObjectType(Ov, (A + B) * 0.5f, FRotationMatrix::MakeFromX(D).ToQuat(), Oq, FCollisionShape::MakeBox(FVector(FMath::Max(10.f, (float)FVector::Dist(A, B) * 0.5f), 150.f, 130.f)), Q);
		for (const FOverlapResult& O : Ov)
		{
			UPrimitiveComponent* C = O.GetComponent();
			AActor* Ow = O.GetActor();
			if (!C || !Ow || (!Ow->IsA<AKitchenInteractable>() && !Ow->IsA<AAntWreckBody>()) || (Grips[0].A.Get() == Ow) || (Grips[1].A.Get() == Ow)) { continue; }
			TArray<UPrimitiveComponent*> All;
			Ow->GetComponents(All);
			for (UPrimitiveComponent* X : All) { if (X->Bounds.GetBox().ExpandBy(20.f).IsInsideOrOn(C->Bounds.Origin)) { Now.AddUnique(X); } }
			Now.AddUnique(C);
		}
	}
	for (const TWeakObjectPtr<UPrimitiveComponent>& X : InTheWay) { if (X.IsValid() && !Now.Contains(X)) { Draw(X.Get(), true); } }
	for (const TWeakObjectPtr<UPrimitiveComponent>& X : Now) { if (X.IsValid() && !InTheWay.Contains(X)) { Draw(X.Get(), false); } }
	InTheWay = MoveTemp(Now);
}

void AHumanCharacter::TickPhysLayer(float Dt, const FTransform& Body)
{
	FHumanRig& R = Rig;
	if (Dt <= 1.e-4f)
	{
		return;
	}
	const FVector V = GetVelocity() * FVector(1.f, 1.f, 0.f);
	if (!R.bPrevVel)
	{
		R.PrevVel = V;
		R.bPrevVel = true;
	}
	// (a teleport or a launch is not an acceleration of the body: clamped)
	const FVector Acc = ((V - R.PrevVel) / Dt).GetClampedToMaxSize(5000.f);
	R.PrevVel = V;
	const FVector AB = Body.InverseTransformVectorNoScale(Acc);
	const float Speed = (float)V.Size();
	const bool bDown = Act.Kind == HumanAct::Fall && IsDown();
	const float Free = bDown ? 0.f : 1.f;
	// Passive: braking pitches the torso forward, speeding up leaves it behind; a turn rolls it; the pelvis lags the feet.
	// Active: a run leans into it.
	const float LeanT = (FMath::Clamp(-(float)AB.X * 0.0065f, -9.f, 12.f) + 6.f * SprintRamp * FMath::Min(1.f, Speed / 900.f)) * Free;
	const float SideT = FMath::Clamp((float)AB.Y * 0.005f, -8.f, 8.f) * Free;
	SpringStep(R.PLean, R.PLeanV, LeanT, 55.f, 8.f, Dt);
	SpringStep(R.PSide, R.PSideV, SideT, 55.f, 8.f, Dt);
	SpringStep(R.PTwist, R.PTwistV, 0.f, 45.f, 8.f, Dt);
	float OX = (float)R.POff.X, OXV = (float)R.POffV.X, OY = (float)R.POff.Y, OYV = (float)R.POffV.Y;
	SpringStep(OX, OXV, FMath::Clamp(-(float)AB.X * 0.012f, -80.f, 80.f) * Free, 40.f, 7.f, Dt);
	SpringStep(OY, OYV, FMath::Clamp(-(float)AB.Y * 0.012f, -80.f, 80.f) * Free, 40.f, 7.f, Dt);
	R.POff = FVector(FMath::Clamp(OX, -400.f, 400.f), FMath::Clamp(OY, -400.f, 400.f), 0.f);
	R.POffV = FVector(OXV, OYV, 0.f);
	for (int32 s = 0; s < 2; ++s)
	{
		// The arms keep going when he brakes, and trail when he sets off.
		SpringStep(R.PArm[s], R.PArmV[s], FMath::Clamp(-(float)AB.X * 0.009f, -25.f, 25.f) * Free, 28.f, 4.5f, Dt);
		R.PArm[s] = FMath::Clamp(R.PArm[s], -60.f, 60.f);
		SpringStep(R.PHand[s], R.PHandV[s], 0.f, 110.f, 11.f, Dt);
		R.PHand[s] = FMath::Clamp(R.PHand[s], -300.f, 350.f);
	}
	R.PLean = FMath::Clamp(R.PLean, -32.f, 32.f);
	R.PSide = FMath::Clamp(R.PSide, -24.f, 24.f);
	R.PTwist = FMath::Clamp(R.PTwist, -30.f, 30.f);
	R.PFlail = FMath::FInterpTo(R.PFlail, IsStaggered() ? FMath::Max(R.PFlail, 0.6f) : 0.f, Dt, 2.5f);
	if (bDown)
	{
		R.PLean *= 0.9f; R.PSide *= 0.9f; R.PTwist *= 0.9f;
	}
	R.ChargeW = FMath::FInterpConstantTo(R.ChargeW, (bCharging && !IsBodyBusy()) ? 1.f : 0.f, Dt, bCharging ? 2.2f : 6.f);
}

// ---------------------------------------------------------------------------------------------
// Dev: -AntDo "heavy ..." (a scripted Human: his keys, his movement, the admin's knobs)
// ---------------------------------------------------------------------------------------------

bool AHumanCharacter::HeavyDevCommand(AAntKitchenGameMode* GM, const TArray<FString>& A)
{
	if (!GM || A.Num() == 0 || !A[0].Equals(TEXT("heavy"), ESearchCase::IgnoreCase))
	{
		return false;
	}
	UWorld* W = GM->GetWorld();
	AHumanCharacter* H = nullptr;
	for (TActorIterator<AHumanCharacter> It(W); It; ++It) { if (It->GetClass() == AHumanCharacter::StaticClass()) { H = *It; break; } }
	if (!H)
	{
		UE_LOG(LogTemp, Warning, TEXT("ANTHEAVY dev: no Human"));
		return true;
	}
	const FString Op = A.IsValidIndex(1) ? A[1].ToLower() : FString(TEXT("info"));
	auto Num = [&A](int32 i, float Def = 0.f) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : Def; };
	auto Vec = [&Num](int32 i) { return FVector(Num(i), Num(i + 1), Num(i + 2)); };
	const float Now = W->GetTimeSeconds();
	const FVector Fwd = H->GetActorForwardVector().GetSafeNormal2D();
	auto Ahead = [&](float Dist, float Up) { return H->GetActorLocation() + Fwd * Dist + FVector(0.f, 0.f, Up - H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()); };
	if (Op == TEXT("play"))
	{
		// The first local player takes the Human now (nothing if he already plays him).
		APlayerController* PC = W->GetFirstPlayerController();
		if (AAntPlayerController* APC = Cast<AAntPlayerController>(PC); APC && H->GetController() != APC)
		{
			GM->ToggleHuman(APC);
		}
	}
	else if (Op == TEXT("move"))
	{
		// heavy move fwd right seconds: as if the keys were held
		H->DevInput = FVector2D(Num(2, 1.f), Num(3, 0.f));
		H->DevInputUntil = Now + Num(4, 2.f);
		H->RagInput = FVector(Num(2, 1.f), Num(3), 0.f);
	}
	else if (Op == TEXT("stop")) { H->DevInputUntil = -1.f; H->bSprinting = false; }
	else if (Op == TEXT("aim") || Op == TEXT("face"))
	{
		// heavy aim yaw [pitch] | heavy face x y: the controller (and the body, at once with "face")
		FRotator R(Num(3, -10.f), Num(2), 0.f);
		if (Op == TEXT("face")) { R = FRotator(-10.f, (float)(FVector(Num(2), Num(3), 0.f) - H->GetActorLocation()).Rotation().Yaw, 0.f); H->SetActorRotation(FRotator(0.f, R.Yaw, 0.f)); }
		if (H->Controller) { H->Controller->SetControlRotation(R); }
	}
	else if (Op == TEXT("sprint")) { H->bSprinting = Num(2, 1.f) > 0.5f; }
	else if (Op == TEXT("swing"))
	{
		// heavy swing [charge] [x y z]: the LMB blow at a point (default: chest high, 1800 ahead)
		H->SwatReadyTime = FMath::Min(H->SwatReadyTime, Now + 0.f);
		H->TrySwing(A.Num() >= 6 ? Vec(3) : Ahead(1800.f, 1500.f), FMath::Clamp(Num(2, 0.f), 0.f, 1.f));
	}
	else if (Op == TEXT("stomp")) { H->StompReadyTime = 0.f; H->TryStompAt(A.Num() >= 5 ? Vec(2) : Ahead(700.f, 0.f)); }
	else if (Op == TEXT("jump")) { H->StompReadyTime = 0.f; H->TryJumpStomp(); }
	else if (Op == TEXT("kick")) { H->KickReadyTime = 0.f; H->TryKick(); }
	else if (Op == TEXT("throw"))
	{
		// heavy throw [yaw pitch]: what is in his hands, that way (default: where he faces)
		const FVector D = A.Num() >= 4 ? FRotator(Num(3), Num(2), 0.f).Vector() : Fwd;
		H->SwatReadyTime = 0.f;
		H->ThrowHeld(D);
	}
	else if (Op == TEXT("rag")) { H->StartRag(H->GetActorRotation().RotateVector(FVector(Num(2, 1500.f), Num(3), Num(4, 900.f))), Num(5, 1.f), (uint8)Num(6, 0.f), TEXT("dev")); }
	else if (Op == TEXT("mind")) { if (AHumanAIController* AI = Cast<AHumanAIController>(H->GetController())) { AI->DevMind((int32)Num(2)); } }
	else if (Op == TEXT("shock")) { H->Shock(Num(2, 700.f), TEXT("dev")); }
	else if (Op == TEXT("granhit"))
	{
		// heavy granhit seg damage yaw: a fist
		for (TActorIterator<AHumanCharacter> It(W); It; ++It)
		{
			if (It->Fig != HumanFig::Grandma) { continue; }
			const FVector Dr = Fwd.RotateAngleAxis(Num(4), FVector::UpVector);
			It->HurtAt(It->Segs[FMath::Clamp((int32)Num(2), 0, HumanSeg::Count - 1)]->Bounds.Origin - Dr * 150.f, Dr, Num(3, 200.f), 1, H->GetController());
			It->Topple(Dr, TEXT("dev"));
		}
	}
	else if (Op == TEXT("carve"))
	{
		// heavy carve region along(0..1 of the bone) tilt spin: grandma; heavy carve -1 n: every piece about, n times
		if (Num(2) < 0.f)
		{
			for (int32 k = 0; k < (int32)Num(3, 1.f); ++k)
			{
				TArray<AKitchenLoot*> Ls; for (TActorIterator<AKitchenLoot> It(W); It; ++It) { if (It->Part == HumanCarve::PartId) { Ls.Add(*It); } }
				for (AKitchenLoot* L : Ls) { HumanCarve::CutPiece(L, L->GetActorLocation(), (L->GetActorUpVector() + FMath::VRand() * Num(4, 0.3f)).GetSafeNormal()); }
			}
		}
		else for (TActorIterator<AHumanCharacter> It(W); It; ++It)
		{
			if (It->Fig != HumanFig::Grandma) { continue; }
			static const int32 A[] = { HumanSeg::Pelvis, HumanSeg::Neck, HumanSeg::UpperArmL, HumanSeg::ForearmL, HumanSeg::HandL, HumanSeg::UpperArmR, HumanSeg::ForearmR, HumanSeg::HandR, HumanSeg::ThighL, HumanSeg::ShinL, HumanSeg::FootL, HumanSeg::ThighR, HumanSeg::ShinR, HumanSeg::FootR };
			static const int32 B[] = { HumanSeg::Neck, HumanSeg::Head, HumanSeg::ForearmL, HumanSeg::HandL, HumanSeg::FingersL, HumanSeg::ForearmR, HumanSeg::HandR, HumanSeg::FingersR, HumanSeg::ShinL, HumanSeg::FootL, HumanSeg::FootL, HumanSeg::ShinR, HumanSeg::FootR, HumanSeg::FootR };
			const int32 R = FMath::Clamp((int32)Num(2), 0, 13);
			const FVector Pa = It->Segs[A[R]]->GetComponentLocation(), Pb = It->Segs[B[R]]->GetComponentLocation(), Ax = (Pb - Pa).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const FVector Sd = It->GetActorForwardVector().RotateAngleAxis(Num(5), Ax);
			const bool bOk = It->CarveAt((uint8)R, FMath::Lerp(Pa, Pb, Num(3, 0.5f)), Ax.RotateAngleAxis(Num(4), Sd), Fwd, H->GetController());
			UE_LOG(LogTemp, Display, TEXT("ANTCARVE dev %d: %d"), R, bOk ? 1 : 0);
		}
	}
	else if (Op == TEXT("saw") || Op == TEXT("cleaver") || Op == TEXT("hammer"))
	{
		if (AHumanWeapon* Wp = W->SpawnActorDeferred<AHumanWeapon>(AHumanWeapon::StaticClass(), H->GetActorTransform(), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn)) { Wp->Kind = Op == TEXT("saw") ? AntWeapons::Saw : Op == TEXT("cleaver") ? AntWeapons::Cleaver : AntWeapons::Hammer; Wp->FinishSpawning(H->GetActorTransform()); H->Tool = 1; Wp->PickUp(H); }
	}
	else if (Op == TEXT("knife") || Op == TEXT("fork"))
	{
		if (AHumanWeapon* Wp = W->SpawnActorDeferred<AHumanWeapon>(AHumanWeapon::StaticClass(), H->GetActorTransform(), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn)) { Wp->Kind = Op == TEXT("knife") ? AntWeapons::Knife : AntWeapons::Fork; Wp->FinishSpawning(H->GetActorTransform()); H->Tool = 1; Wp->PickUp(H); }
	}
	else if (Op == TEXT("probe"))
	{
		// heavy probe x y ztop zbottom (metres of the flat): the shelves one under another at that point
		FVector P(60000.f + Num(2) * 1900.f, Num(3) * 1900.f, Num(4) * 1900.f);
		const float Zb = Num(5) * 1900.f;
		FString Out;
		FCollisionQueryParams Qp(SCENE_QUERY_STAT(DevProbe), true);
		for (TActorIterator<APawn> It(W); It; ++It) { Qp.AddIgnoredActor(*It); }
		for (int32 i = 0; i < 24 && P.Z > Zb; ++i)
		{
			FHitResult Hp;
			if (!W->LineTraceSingleByChannel(Hp, P, FVector(P.X, P.Y, Zb), ECC_Visibility, Qp)) { break; }
			if (!Hp.bStartPenetrating && Hp.ImpactNormal.Z > 0.7f) { Out += FString::Printf(TEXT(" %.3f"), Hp.ImpactPoint.Z / 1900.f); }
			P.Z = FMath::Min((float)Hp.ImpactPoint.Z, (float)P.Z) - 55.f;
		}
		UE_LOG(LogTemp, Display, TEXT("ANTFLOOR probe %.2f %.2f:%s"), Num(2), Num(3), *Out);
	}
	else if (Op == TEXT("floor"))
	{
		// what lies on the floor within his way: pieces of the flat, food, props, weapons
		const float Fz = H->FeetZ();
		int32 N = 0;
		auto Say = [&](const TCHAR* What, const FString& Name, const FBox& B) { if (B.Min.Z > Fz + 90.f || B.Min.Z < Fz - 200.f || B.GetSize().GetMax() > 1500.f || B.GetSize().Z > 1100.f) { return; } ++N; UE_LOG(LogTemp, Display, TEXT("ANTFLOOR %s %s at %.2f %.2f size %.0f %.0f %.0f cm"), What, *Name, (B.GetCenter().X - 60000.f) / 1900.f, B.GetCenter().Y / 1900.f, B.GetSize().X / 19.f, B.GetSize().Y / 19.f, B.GetSize().Z / 19.f); };
		const TConstArrayView<FKitchenArtInst> All = KitchenArt::Instances();
		for (const AntWreck::FPiece& Pc : AntWreck::Pieces(W)) { if (Pc.Carcass < 0) { Say(Pc.bFixed ? TEXT("fixed") : TEXT("piece"), All.IsValidIndex(Pc.Inst) ? FString(All[Pc.Inst].Name) : FString::FromInt(Pc.Inst), Pc.Box); } }
		for (TActorIterator<AAntWreckBody> It(W); It; ++It) { if (It->Root) { Say(TEXT("awake"), All.IsValidIndex(It->Inst) ? FString(All[It->Inst].Name) : FString(TEXT("shard")), It->Root->Bounds.GetBox()); } }
		for (TActorIterator<AKitchenLoot> It(W); It; ++It) { Say(TEXT("food"), It->LootName, It->GetComponentsBoundingBox()); }
		for (TActorIterator<AKitchenProp> It(W); It; ++It) { Say(TEXT("prop"), It->PropName, It->GetComponentsBoundingBox()); }
		for (TActorIterator<AHumanWeapon> It(W); It; ++It) { if (!It->Holder) { Say(TEXT("weapon"), It->D().Name, It->GetComponentsBoundingBox()); } }
		for (TActorIterator<AKitchenSpillBottle> It(W); It; ++It) { Say(TEXT("bottle"), It->GetName(), It->GetComponentsBoundingBox()); }
		UE_LOG(LogTemp, Display, TEXT("ANTFLOOR total %d"), N);
	}
	else if (Op == TEXT("part"))
	{
		// heavy part limb ahead side up soak toast burn frozen (0..1): a cut-off limb as food in a state
		if (AKitchenLoot* L = HumanGore::SpawnPart(W, (int32)Num(2), H->Fig, H->MetaBody != nullptr, FTransform(H->GetActorLocation() + H->GetActorRotation().RotateVector(FVector(Num(3), Num(4), Num(5)))), FVector::ZeroVector))
		{
			auto B = [&](int32 i) { return (uint8)(255 * FMath::Clamp(Num(i), 0.f, 1.f)); };
			L->FoodNet.Soak = B(6); L->FoodNet.Toast = B(7); L->FoodNet.Burn = B(8); L->FoodNet.Frozen = B(9);
		}
	}
	else if (Op == TEXT("break"))
	{
		// heavy break bone open who(0 him, 1 grandma)
		for (TActorIterator<AHumanCharacter> It(W); It; ++It) { if ((Num(4) > 0.5f) == (It->Fig == HumanFig::Grandma) && It->Fig != HumanFig::Kid) { It->NextBreak = 0.f; It->BreakBone((int32)Num(2), Num(3) > 0.5f, Fwd); } }
	}
	else if (Op == TEXT("mood")) { for (TActorIterator<AHumanCharacter> It(W); It; ++It) { It->Beats.Reset(); It->SetMood((EHumanMood)FMath::Clamp((int32)Num(2), 0, 8), Num(3, 2.f), true); } }
	else if (Op == TEXT("ignite")) { H->Ignite(TEXT("dev")); }
	else if (Op == TEXT("flesh"))
	{
		// heavy flesh wet char frost (0..1): on him and on grandma
		for (TActorIterator<AHumanCharacter> It(W); It; ++It) { if (It->Fig != HumanFig::Kid) { It->FleshNet.Wet = (uint8)(255 * Num(2)); It->FleshNet.Char = (uint8)(255 * Num(3)); It->FleshNet.Frost = (uint8)(255 * Num(4)); } }
	}
	else if (Op == TEXT("cut"))
	{
		// heavy cut seg strength stab: on grandma
		for (TActorIterator<AHumanCharacter> It(W); It; ++It) { if (It->Fig == HumanFig::Grandma) { const int32 Sg = FMath::Clamp((int32)Num(2), 0, HumanSeg::Count - 1); It->CutAt(Sg, It->Segs[Sg]->Bounds.Origin - Fwd * 160.f, H->GetActorRightVector(), H->GetActorRightVector(), Num(3, 1.f), Num(4) > 0.5f, H->GetController()); } }
	}
	else if (Op == TEXT("wake")) { for (TActorIterator<AHumanCharacter> It(W); It; ++It) { It->bDevPuppet = false; } }
	else if (Op == TEXT("bleed")) { H->StartBleed(Num(2, 26.f), HumanSeg::Neck); }
	else if (Op == TEXT("health")) { H->Health = Num(2, 700.f); }
	else if (Op == TEXT("ride"))
	{
		// heavy ride seg: every ant is put on that segment
		int32 k = 0;
		for (TActorIterator<AAntCharacter> It(W); It; ++It) { It->SetActorLocation(H->Segs[FMath::Clamp((int32)Num(2), 0, H->Segs.Num() - 1)]->Bounds.Origin + Fwd * (190.f + 40.f * k) + FVector(0.f, 0.f, 60.f * k), false, nullptr, ETeleportType::TeleportPhysics); ++k; }
	}
	else if (Op == TEXT("ko")) { H->KnockOut(nullptr); }
	else if (Op == TEXT("sever")) { H->Sever((int32)Num(2), Fwd, nullptr); }
	else if (Op == TEXT("kill")) { H->Die(nullptr, TEXT("dev")); }
	else if (Op == TEXT("revive")) { H->Revive(); H->bKnockedOut = false; if (H->Act.Kind == HumanAct::Rag) { H->RagGetUp(); } }
	else if (Op == TEXT("hurt")) { H->HurtAt(H->Segs[FMath::Clamp((int32)Num(2), 0, H->Segs.Num() - 1)]->GetComponentLocation() + Fwd * 200.f, -Fwd, Num(3, 50.f), (uint8)Num(4, 0.f), nullptr); }
	else if (Op == TEXT("gore")) { HumanGore::Level() = FMath::Clamp((int32)Num(2, 2.f), 0, 2); }
	else if (Op == TEXT("granhere") || Op == TEXT("gransever") || Op == TEXT("grankill"))
	{
		for (TActorIterator<AHumanCharacter> It(W); It; ++It)
		{
			if (It->Fig != HumanFig::Grandma) { continue; }
			if (Op == TEXT("gransever")) { It->Sever((int32)Num(2), Fwd, nullptr); }
			else if (Op == TEXT("grankill")) { It->Die(nullptr, TEXT("dev")); }
			else { It->bDevPuppet = true; It->StartAct(HumanAct::None, 0, FVector::ZeroVector); It->GetCharacterMovement()->SetMovementMode(MOVE_Walking); It->SetActorLocation(FVector(Ahead(Num(2, 1300.f), 0.f).X, Ahead(Num(2, 1300.f), 0.f).Y, It->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics); }
		}
	}
	else if (Op == TEXT("dive")) { H->ServerDive(Fwd); }
	else if (Op == TEXT("hop")) { H->Hop(); }
	else if (Op == TEXT("tool")) { H->ServerSetTool((uint8)Num(2)); }
	else if (Op == TEXT("punch")) { H->TryPunch((int32)Num(2), H->GetActorLocation() + H->GetActorRotation().RotateVector(FVector(Num(3, 1500.f), Num(4), Num(5, 700.f)))); }
	else if (Op == TEXT("hand"))
	{
		// heavy hand bits seconds x y z: the hands reach to that point of his own frame (ahead, right, up from the floor)
		H->DevHandBits = (uint8)Num(2, 1.f);
		H->DevHandUntil = Now + Num(3, 2.f);
		H->DevHandGoal[0] = H->DevHandGoal[1] = H->GetActorLocation() + H->GetActorRotation().RotateVector(FVector(Num(4, 1300.f), Num(5), Num(6, 1500.f) - H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	}
	else if (Op == TEXT("fling")) { H->ThrowHeld((Fwd + FVector(0.f, 0.f, 0.25f)).GetSafeNormal()); }
	else if (Op == TEXT("topple")) { H->Topple(Fwd, TEXT("dev")); }
	else if (Op == TEXT("mass")) { H->BodyMassK = FMath::Clamp(Num(2, 1.f), 0.25f, 5.f); }
	else if (Op == TEXT("strength")) { H->StrengthK = FMath::Clamp(Num(2, 1.f), 0.25f, 10.f); }
	else if (Op == TEXT("patience")) { AntVersus::InfinitePatience() = A.IsValidIndex(2) ? Num(2) > 0.5f : !AntVersus::InfinitePatience(); }
	else if (Op == TEXT("jolt")) { H->Jolt(-Fwd, Num(2, 1.f), (uint8)Num(3, 2.f)); }
	UE_LOG(LogTemp, Display, TEXT("ANTHEAVY dev %s: at %s yaw %.0f speed %.0f sprint %d ramp %.2f act %d t %.2f stagger %d down %d mass x%.1f strength x%.1f patience-inf %d bumps %d | lean %.1f side %.1f twist %.1f off (%.0f,%.0f) flail %.2f | player %d"),
		*Op, *H->GetActorLocation().ToCompactString(), (float)H->GetActorRotation().Yaw, (float)H->GetVelocity().Size2D(), H->bSprinting ? 1 : 0, H->SprintRamp, (int32)H->Act.Kind, H->ActTime(),
		H->IsStaggered() ? 1 : 0, H->IsDown() ? 1 : 0, H->BodyMassK, H->StrengthK, AntVersus::InfinitePatience() ? 1 : 0, H->BumpCount,
		H->Rig.PLean, H->Rig.PSide, H->Rig.PTwist, H->Rig.POff.X, H->Rig.POff.Y, H->Rig.PFlail, H->IsPlayerControlled() ? 1 : 0);
	return true;
}
