#include "AntCharacter.h"
#include "AntLook.h"
#include "AntTutorial.h"
#include "AntMovementComponent.h"
#include "AcidProjectile.h"
#include "KitchenLoot.h"
#include "KitchenBuilder.h"
#include "KitchenArt.h"
#include "KitchenInteractables.h"
#include "AntSwarm.h"
#include "AntKitchenGameMode.h"
#include "AntRaid.h"
#include "AntSquad.h"
#include "AntPlayerController.h"
#include "AntPlayerState.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/DamageType.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Components/PointLightComponent.h"
#include "HumanCharacter.h"
#include "AntGameState.h"
#include "AntArmy.h"
#include "AntBotController.h"
#include "AntChain.h"
#include "Critters.h"
#include "NpcBody.h"
#include "AntGibs.h"
#include "AntFx.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/IConsoleManager.h"
#include "AntRun.h"
#include "AntCarry.h"
#include "AntCloth.h"
#include "AntInside.h"
#include "AntBody.h"
#include "AntFilm.h"
#include "AntSnowball.h"
#include "AntTrail.h"
#include "AntFighter.h"
#include "AntCosmetics.h"
#include "AntDifficulty.h"
#include "RenderCore.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"

AAntCharacter::AAntCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UAntMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	SetNetCullDistanceSquared(1.0e9f);

	// A sphere: the collision never needs to rotate when the ant is on a wall or ceiling.
	GetCapsuleComponent()->InitCapsuleSize(BodyRadius, BodyRadius);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->MaxWalkSpeed = 480.f * SpeedK;
	CM->MaxAcceleration = 4000.f * SpeedK;
	CM->JumpZVelocity = 560.f * JumpK;
	CM->AirControl = 0.7f;
	CM->GravityScale = 1.4f;
	CM->MaxStepHeight = 12.f * AntShrink;
	CM->SetWalkableFloorAngle(55.f);
	CM->bOrientRotationToMovement = false;
	CM->bEnablePhysicsInteraction = true;
	CM->PushForceFactor = 30000.f;      // shove crumbs around, not launch them
	CM->InitialPushForceFactor = 60.f;
	// Casual co-op: trust the client's position so crawling never rubber-bands.
	CM->bIgnoreClientMovementErrorChecksAndCorrection = true;
	CM->bServerAcceptClientAuthoritativePosition = true;

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->TargetArmLength = 125.f * AntShrink;
	SpringArm->SocketOffset = FVector(0.f, 0.f, 45.f * AntShrink);
	SpringArm->bUsePawnControlRotation = true;
	SpringArm->ProbeSize = 2.f;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 18.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->FieldOfView = 95.f;

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(RootComponent);

	Weapon = AntKit::StarterWeapon();
}

void AAntCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAntCharacter, Health);
	DOREPLIFETIME(AAntCharacter, Acid);
	DOREPLIFETIME(AAntCharacter, Carrying);
	DOREPLIFETIME(AAntCharacter, Team);
	DOREPLIFETIME(AAntCharacter, AntClass);
	DOREPLIFETIME(AAntCharacter, bDead);
	DOREPLIFETIME(AAntCharacter, Weapon);
	DOREPLIFETIME(AAntCharacter, BodyColor);
	DOREPLIFETIME(AAntCharacter, bSprinting);
	DOREPLIFETIME(AAntCharacter, Temperature);
	DOREPLIFETIME(AAntCharacter, StatusFlags);
	DOREPLIFETIME(AAntCharacter, TrailPoints);
	DOREPLIFETIME(AAntCharacter, bLayingTrail);
	DOREPLIFETIME(AAntCharacter, Chain);
	DOREPLIFETIME(AAntCharacter, HeldBy);
	DOREPLIFETIME(AAntCharacter, NpcHold);
	DOREPLIFETIME(AAntCharacter, NpcHoldAt);
	DOREPLIFETIME(AAntCharacter, HoldingAnt);
	DOREPLIFETIME(AAntCharacter, LostLegs);
	DOREPLIFETIME(AAntCharacter, DeathKind);
	DOREPLIFETIME(AAntCharacter, DeathDir);
	DOREPLIFETIME(AAntCharacter, GrippedBy);
	DOREPLIFETIME(AAntCharacter, VetName);
	DOREPLIFETIME(AAntCharacter, VetRank);
	DOREPLIFETIME(AAntCharacter, VetTraits);
	DOREPLIFETIME(AAntCharacter, VetDoctrine);
	DOREPLIFETIME(AAntCharacter, Emote);
	DOREPLIFETIME(AAntCharacter, EmoteAt);
	DOREPLIFETIME(AAntCharacter, Pulling);
	DOREPLIFETIME(AAntCharacter, StuckTo);
	DOREPLIFETIME(AAntCharacter, StuckLeg);
	DOREPLIFETIME(AAntCharacter, bCorpseGone);
	DOREPLIFETIME(AAntCharacter, BodyAct);
	DOREPLIFETIME(AAntCharacter, AdminFlags);
	DOREPLIFETIME(AAntCharacter, AdminSpeed);
}

// ---- Admin mode (AntAdmin.h)

void AAntCharacter::SetAdmin(uint8 Flags, float Speed)
{
	AdminFlags = Flags;
	AdminSpeed = Speed;
	ApplyAdmin();
	ForceNetUpdate();
}

void AAntCharacter::OnRep_Admin()
{
	ApplyAdmin();
}

void AAntCharacter::ApplyAdmin()
{
	UCharacterMovementComponent* CM = GetCharacterMovement();
	const bool bFly = (AdminFlags & 4) != 0, bWasFly = (AdminApplied & 4) != 0;
	AdminApplied = AdminFlags;
	if (CM && bFly != bWasFly)
	{
		if (bFly)
		{
			// Through walls: no collision, the engine's flying mode (no crawling, no gravity); the input flies where the camera looks.
			SetActorEnableCollision(false);
			CM->bCheatFlying = true;
			CM->SetMovementMode(MOVE_Flying);
		}
		else
		{
			SetActorEnableCollision(true);
			CM->bCheatFlying = false;
			CM->SetMovementMode(MOVE_Falling);
		}
	}
	if (CM)
	{
		CM->MaxFlySpeed = 900.f * SpeedK * FMath::Max(0.1f, AdminSpeed) * 2.f;
		CM->BrakingDecelerationFlying = 4000.f;
	}
	UpdateSpeed();
}

float AAntCharacter::GetStrength() const
{
	if (AdminFlags & 8)
	{
		return 100000.f;   // admin: carries anything alone
	}
	const float S = StrengthOverride >= 0.f ? StrengthOverride : GetClassDef().Strength;
	return ((Team == 0 && Creature == 0 && AntCard::Has(this, AntCard::Jaws)) ? S * 1.25f : S) * AntSnowball::CarryMul(this) * AntFighter::Mul(this, AntStat::Strength)
		* AntDifficulty::CarryMul(this);   // casual: the food is lighter, hard: heavier (KAN-30)
}

float AAntCharacter::AcidCost() const
{
	if (AdminFlags & 2)
	{
		return 0.f;
	}
	const float Cost = Weapon.bWeb ? 18.f : 7.f + Weapon.Damage * 0.25f;
	return ((Team == 0 && AntCard::Has(this, AntCard::Acid)) ? Cost * 0.65f : Cost) * AntSnowball::AcidMul(this) * AntFighter::Mul(this, AntStat::AcidCost);
}

float AAntCharacter::DashCooldown() const
{
	if (AdminFlags & 2)
	{
		return 0.15f;
	}
	return ((Team == 0 && AntCard::Has(this, AntCard::Spring)) ? 1.f : 1.6f) * AntFighter::Mul(this, AntStat::DashCd);
}

void AAntCharacter::OnRep_BodyAct()
{
	if (Rig)
	{
		Rig->OnAct(BodyAct);
	}
}

void AAntCharacter::NoteBodyAct(uint8 Kind, const FVector& Dir, float Power)
{
	if (bDead || !GetWorld())
	{
		return;
	}
	FAntBodyAct A;
	A.Kind = Kind;
	A.Power = (uint8)FMath::Clamp(FMath::RoundToInt(Power * 255.f), 0, 255);
	A.Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector());
	if (HasAuthority())
	{
		// (a flinch never replaces the knock it came with, and damage over time is not a stream of flinches)
		const float Now = GetWorld()->GetTimeSeconds();
		if (Kind == AntAct::Flinch && Now - BodyAct.Start < (BodyAct.Kind == AntAct::Knock ? 0.3f : 0.15f))
		{
			return;
		}
		A.Start = Now;
		BodyAct = A;
		OnRep_BodyAct();
	}
	else if (Rig && IsLocallyControlled())
	{
		A.Start = NpcRig::ServerNow(this);
		Rig->OnAct(A);
	}
}

void AAntCharacter::OnRep_Corpse()
{
	if (Rig && bCorpseGone && bDead)
	{
		Rig->CorpseToLoot();   // the jointed body: the corpse itself is what gets carried home
		return;
	}
	if (bCorpseGone && bDead && VisualRoot)
	{
		VisualRoot->SetVisibility(false, true);
	}
}

void AAntCharacter::BeginPlay()
{
	Super::BeginPlay();
	BuildBody();
	OnRep_Carry();
	OnRep_Weapon();
	ApplyClassStats();
	ApplyCameraLook();
	AntCosmetics::Attach(this);   // helmets, insignia, shell colour, emotes (AntCosmetics.h)
}

void AAntCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	ApplyCameraLook();
}

void AAntCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (AAntPlayerState* PS = GetPlayerState<AAntPlayerState>())
	{
		BodyColor = PS->AntColor;
		OnRep_BodyColor();
		if (Creature == 0)
		{
			Team = PS->Team;
			SetClass(PS->AntClass, true);
		}
		else
		{
			if (Creature != 2) { Team = PS->Team; }   // a player-fly works for its colony; spiders hunt everyone
			ApplyClassStats();
		}
	}
}

int32 AAntCharacter::CarriedWeight() const
{
	return Carrying ? FMath::Max(1, Carrying->Weight) : 0;
}

void AAntCharacter::OnRep_Class()
{
	ApplyClassStats();
}

void AAntCharacter::ApplyClassStats()
{
	const FAntClassDef& D = GetClassDef();
	const float Frac = MaxHealth > 0.f ? Health / MaxHealth : 1.f;
	MaxHealth = (HealthOverride > 0.f ? HealthOverride : D.Health) * AntFighter::Mul(this, AntStat::Health);   // perks, a veteran's rank (AntFighter.h)
	if (HasAuthority())
	{
		Health = FMath::Clamp(Frac, 0.05f, 1.f) * MaxHealth;
	}
	GetCharacterMovement()->JumpZVelocity = D.JumpZ * 0.9f * JumpK * AntFighter::Mul(this, AntStat::Jump);
	if (VisualRoot)
	{
		VisualRoot->SetRelativeScale3D(FVector(D.BodyScale * AntScale * ExtraScale));
	}
}

void AAntCharacter::SetClass(EAntClass NewClass, bool bForce)
{
	if (!HasAuthority())
	{
		return;
	}
	if (!bForce && !IsInNest())
	{
		Toast(TEXT("Сменить касту можно только в своём муравейнике"));
		return;
	}
	if (!bForce)
	{
		Health = MaxHealth;   // fresh body
	}
	AntClass = NewClass;
	ApplyClassStats();
	if (AAntPlayerState* PS = GetPlayerState<AAntPlayerState>())
	{
		PS->AntClass = NewClass;
	}
	if (!bForce)
	{
		const FAntClassDef& D = GetClassDef();
		Toast(FString::Printf(TEXT("Ты теперь %s: сила %.0f, здоровье %.0f"), D.Name, D.Strength, D.Health));
	}
}

// Keys 1-3 vote for a card while the vote between shifts is on; otherwise they pick the caste.
void AAntCharacter::PickClass1() { AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()); if (!PC || !PC->TryVote(0)) { ServerSetClass(0); } }
void AAntCharacter::PickClass2() { AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()); if (!PC || !PC->TryVote(1)) { ServerSetClass(1); } }
void AAntCharacter::PickClass3() { AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()); if (!PC || !PC->TryVote(2)) { ServerSetClass(2); } }
void AAntCharacter::PickClass4() { ServerSetClass(3); }

void AAntCharacter::ServerSetClass_Implementation(uint8 NewClass)
{
	if (!bDead)
	{
		SetClass((EAntClass)FMath::Min<uint8>(NewClass, 4), false);   // 4: the Sapper (AntFighter.h)
	}
}

void AAntCharacter::TickNurse(float Dt)
{
	const FAntClassDef& D = GetClassDef();
	if (D.HealRadius <= 0.f)
	{
		return;
	}
	NurseTimer += Dt;
	if (NurseTimer < 0.5f)
	{
		return;
	}
	const float Step = NurseTimer;
	NurseTimer = 0.f;
	const float Boost = (Team == 0 && AntCard::Has(this, AntCard::Nurse)) ? 1.6f : 1.f;
	const float RadiusK = AntFighter::Mul(this, AntStat::HealRadius), RateK = AntFighter::Mul(this, AntStat::HealRate);   // perks (AntFighter.h)
	for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
	{
		AAntCharacter* A = *It;
		if (A && !A->bDead && A->Team == Team && A->Health < A->MaxHealth
			&& FVector::Dist(A->GetActorLocation(), GetActorLocation()) < D.HealRadius * Boost * RadiusK)
		{
			const float Before = A->Health;
			A->Health = FMath::Min(A->MaxHealth, A->Health + D.HealPerSec * Boost * RateK * Step * (A == this ? 0.5f : 1.f));
			if (HasAuthority()) { AntFighter::OnHealed(this, A, A->Health - Before); }
		}
	}
}

AHumanCharacter* AAntCharacter::GetRiddenHuman() const
{
	const UAntMovementComponent* M = GetAntMovement();
	const UPrimitiveComponent* C = M ? M->GetRiddenComponent() : nullptr;
	return C ? Cast<AHumanCharacter>(C->GetOwner()) : nullptr;
}

UAntMovementComponent* AAntCharacter::GetAntMovement() const
{
	return Cast<UAntMovementComponent>(GetCharacterMovement());
}

bool AAntCharacter::IsCrawling() const
{
	const UAntMovementComponent* M = GetAntMovement();
	return M && M->IsCrawling();
}

bool AAntCharacter::IsClimbing() const
{
	return IsCrawling() && VisNormal.Z < 0.6f;
}

// ---------------------------------------------------------------------------------------------
// Body made of spheres and cylinders; legs are procedural.
// ---------------------------------------------------------------------------------------------

void AAntCharacter::BuildBody()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// >>> The jointed ant (AntBody.cpp). Everything below is the old one: -AntOldAnt, and the fallback when /Game/Ant is missing.
	if (Creature == 0)
	{
		Rig = UAntBodyComponent::Build(this, VisualRoot);
		if (Rig)
		{
			BuildStatusFx();
			OnRep_BodyColor();
			return;
		}
	}
	// <<<

	const FLinearColor Body = BodyColor;
	const FLinearColor Leg = Body * 0.6f;
	const FLinearColor Eye(0.01f, 0.01f, 0.01f);

	auto AddBody = [this, &Body](USceneComponent* Parent, EAntShape S, const FVector& L, const FVector& Sc, const FRotator& R)
	{
		UStaticMeshComponent* C = AntKit::AddPart(this, Parent, S, L, Sc, Body, R);
		C->SetCastShadow(true);
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)))
		{
			BodyMIDs.Add(M);
		}
		return C;
	};
	auto AddLeg = [this, &Leg](EAntShape S, const FVector& Sc)
	{
		UStaticMeshComponent* C = AntKit::AddPart(this, VisualRoot, S, FVector::ZeroVector, Sc, Leg);
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)))
		{
			LegMIDs.Add(M);
		}
		return C;
	};

	// Generated art (Meshy) when imported, engine shapes otherwise.
	const AntArt::FPart& ArtBody = AntArt::Get(TEXT("SM_Ant_Body"));
	const AntArt::FPart& ArtScape = AntArt::Get(TEXT("SM_Ant_Antenna_Scape"));
	const AntArt::FPart& ArtFlag = AntArt::Get(TEXT("SM_Ant_Antenna_Flagellum"));
	const AntArt::FPart& ArtFemur = AntArt::Get(TEXT("SM_Ant_Femur"));
	const AntArt::FPart& ArtTibia = AntArt::Get(TEXT("SM_Ant_Tibia"));
	const AntArt::FPart& ArtCoxa = AntArt::Get(TEXT("SM_Ant_Coxa"));
	const AntArt::FPart& ArtGland = AntArt::Get(TEXT("SM_Ant_AcidGland"));
	auto AddArtPart = [this](USceneComponent* Parent, const AntArt::FPart& P)
	{
		UStaticMeshComponent* C = AntArt::AddArt(this, Parent, P);
		if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0))
		{
			ArtMIDs.Add(M);
		}
		return C;
	};
	bArtLegs = ArtFemur.IsValid() && ArtTibia.IsValid();

	if (ArtBody.IsValid())
	{
		UStaticMeshComponent* B = AddArtPart(VisualRoot, ArtBody);
		B->SetRelativeTransform(AntArt::Fit(ArtBody, FVector(-6.f, 0.f, 6.f), 98.f, ArtFlipBody));
		B->SetCastShadow(true);
	}
	else
	{
		AddBody(VisualRoot, EAntShape::Sphere, FVector(-30.f, 0.f, 2.f), FVector(0.48f, 0.34f, 0.30f), FRotator(8.f, 0.f, 0.f)); // abdomen
		AddBody(VisualRoot, EAntShape::Sphere, FVector(-8.f, 0.f, 0.f), FVector(0.12f), FRotator::ZeroRotator);                  // petiole
		AddBody(VisualRoot, EAntShape::Sphere, FVector(4.f, 0.f, 2.f), FVector(0.32f, 0.20f, 0.20f), FRotator::ZeroRotator);    // thorax
		AddBody(VisualRoot, EAntShape::Sphere, FVector(26.f, 0.f, 6.f), FVector(0.30f, 0.26f, 0.24f), FRotator::ZeroRotator);   // head
	}

	for (int32 s = -1; s <= 1; s += 2)
	{
		if (!ArtBody.IsValid())
		{
			AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(34.f, 9.f * s, 10.f), FVector(0.08f), Eye);
			AddBody(VisualRoot, EAntShape::Cube, FVector(42.f, 5.f * s, 1.f), FVector(0.13f, 0.03f, 0.04f), FRotator(0.f, -25.f * s, 0.f)); // mandible
		}

		// Elbowed antenna: scape + flagellum on a swaying pivot.
		USceneComponent* P = AntKit::AddPivot(this, VisualRoot, FVector(34.f, 6.f * s, 14.f), FRotator(40.f, 25.f * s, 0.f));
		USceneComponent* Elbow = AntKit::AddPivot(this, P, FVector(16.f, 0.f, 0.f), FRotator(-70.f, 0.f, 0.f));
		if (ArtScape.IsValid() && ArtFlag.IsValid())
		{
			AntArt::PlaceAlong(AddArtPart(P, ArtScape), ArtScape, FVector::ZeroVector, FVector(17.f, 0.f, 0.f), FVector::UpVector, 3.4f, false, true);
			AntArt::PlaceAlong(AddArtPart(Elbow, ArtFlag), ArtFlag, FVector::ZeroVector, FVector(24.f, 0.f, 0.f), FVector::UpVector, 3.2f, ArtFlipFlagellum, true);
		}
		else
		{
			AddBody(P, EAntShape::Cylinder, FVector(8.f, 0.f, 0.f), FVector(0.022f, 0.022f, 0.16f), FRotator(90.f, 0.f, 0.f));
			AddBody(Elbow, EAntShape::Cylinder, FVector(11.f, 0.f, 0.f), FVector(0.026f, 0.026f, 0.22f), FRotator(90.f, 0.f, 0.f));
		}
		AntennaPivots.Add(P);
	}

	// Six legs: femur + tibia + knee joint, placed every frame by UpdateLegs.
	const float HipX[3] = { 10.f, 2.f, -6.f };
	const float RestX[3] = { 36.f, 4.f, -30.f };
	for (int32 i = 0; i < 3; ++i)
	{
		for (int32 s = -1; s <= 1; s += 2)
		{
			FAntLeg L;
			L.HipLocal = FVector(HipX[i], 6.f * s, -2.f);
			L.RestLocal = FVector(RestX[i], 40.f * s, -24.f);
			L.Side = s;
			L.Group = (i + (s > 0 ? 1 : 0)) % 2;
			Legs.Add(L);
			if (bArtLegs)
			{
				LegFemurs.Add(AddArtPart(VisualRoot, ArtFemur));
				LegTibias.Add(AddArtPart(VisualRoot, ArtTibia));
				LegKnees.Add(nullptr);
				LegCoxas.Add(ArtCoxa.IsValid() ? AddArtPart(VisualRoot, ArtCoxa) : nullptr);
			}
			else
			{
				LegFemurs.Add(AddLeg(EAntShape::Cylinder, FVector(0.07f)));
				LegTibias.Add(AddLeg(EAntShape::Cylinder, FVector(0.05f)));
				LegKnees.Add(AddLeg(EAntShape::Sphere, FVector(0.075f)));
				LegCoxas.Add(nullptr);
			}
		}
	}

	// Acid gland at the tip of the abdomen, glows in the weapon's rarity color.
	if (ArtGland.IsValid())
	{
		UStaticMeshComponent* G = AntArt::AddArt(this, VisualRoot, ArtGland);
		G->SetRelativeTransform(AntArt::Fit(ArtGland, FVector(-57.f, 0.f, 6.f), 18.f, false));
		GlandArtMID = G->CreateDynamicMaterialInstance(0);
	}
	else
	{
		UStaticMeshComponent* Gland = AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(-55.f, 0.f, 4.f), FVector(0.13f), AntKit::RarityColor(Weapon.Rarity));
		GlandMID = Cast<UMaterialInstanceDynamic>(Gland->GetMaterial(0));
	}

	BuildStatusFx();
}

void AAntCharacter::BuildStatusFx()
{
	// Food chunk carried on the back.
	CarryChunk = AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(-20.f, 0.f, 30.f), FVector(0.2f), FLinearColor(1.f, 0.75f, 0.2f));
	CarryChunk->SetVisibility(false);   // the real food is carried now; kept for old saves

	// Ice crust shown when frozen.
	FrostShell = AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(-6.f, 0.f, 4.f), FVector(0.95f, 0.55f, 0.5f), FLinearColor(0.75f, 0.9f, 1.f));
	FrostShell->SetVisibility(false);
	FlameShell = AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(-6.f, 0.f, 22.f), FVector(0.7f, 0.55f, 0.75f), FLinearColor(4.f, 1.2f, 0.1f));
	FlameShell->SetCastShadow(false);
	FlameShell->SetVisibility(false);
	WebShell = AntKit::AddPart(this, VisualRoot, EAntShape::Sphere, FVector(-8.f, 0.f, 6.f), FVector(1.05f, 0.7f, 0.6f), FLinearColor(0.92f, 0.92f, 0.95f));
	WebShell->SetCastShadow(false);
	WebShell->SetVisibility(false);
	FlameLight = NewObject<UPointLightComponent>(this);
	FlameLight->SetupAttachment(VisualRoot);
	FlameLight->SetRelativeLocation(FVector(0.f, 0.f, 40.f));
	FlameLight->IntensityUnits = ELightUnits::Unitless;
	FlameLight->bUseInverseSquaredFalloff = false;
	FlameLight->LightFalloffExponent = 2.f;
	FlameLight->AttenuationRadius = 260.f;
	FlameLight->SetLightColor(FLinearColor(1.f, 0.45f, 0.1f));
	FlameLight->CastShadows = false;
	FlameLight->SetVisibility(false);
	FlameLight->RegisterComponent();
}

void AAntCharacter::OnRep_BodyColor()
{
	for (UMaterialInstanceDynamic* M : BodyMIDs)
	{
		if (M) { M->SetVectorParameterValue(TEXT("Color"), BodyColor); }
	}
	for (UMaterialInstanceDynamic* M : LegMIDs)
	{
		if (M) { M->SetVectorParameterValue(TEXT("Color"), BodyColor * 0.6f); }
	}
	// Generated art: tint the chitin towards the player's color (the default color keeps the texture as is).
	const float MaxC = FMath::Max3(BodyColor.R, BodyColor.G, BodyColor.B);
	FLinearColor Tint = FLinearColor::White;
	if (MaxC > 0.f && !BodyColor.Equals(FLinearColor(0.12f, 0.04f, 0.03f), 0.01f))
	{
		Tint = FMath::Lerp(FLinearColor::White, BodyColor / MaxC, 0.7f) * 1.3f;
	}
	Tint *= MessTint;   // a coat of jam or cream (AntMess.cpp)
	Tint *= ShellTint;  // the shell colour the player picked (AntCosmetics.cpp)
	for (UMaterialInstanceDynamic* M : ArtMIDs)
	{
		if (M) { M->SetVectorParameterValue(TEXT("Tint"), Tint); }
	}
}

void AAntCharacter::OnRep_Weapon()
{
	if (GlandMID)
	{
		GlandMID->SetVectorParameterValue(TEXT("Color"), AntKit::RarityColor(Weapon.Rarity));
	}
	if (GlandArtMID)
	{
		GlandArtMID->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor::White, AntKit::RarityColor(Weapon.Rarity), Weapon.Rarity > 0 ? 0.8f : 0.f));
		GlandArtMID->SetScalarParameterValue(TEXT("Glow"), 1.5f + Weapon.Rarity * 1.5f);
	}
}

void AAntCharacter::OnRep_Carry()
{
	if (CarryChunk)
	{
		CarryChunk->SetVisibility(false);
	}
	UpdateSpeed();
}

void AAntCharacter::OnRep_Dead()
{
	if (bDead && Rig)
	{
		// The jointed body: its pose becomes a ragdoll corpse (AntRagdoll.cpp).
		bWantsFire = false;
		Rig->Die();
		for (UStaticMeshComponent* Shell : { FrostShell, FlameShell, WebShell })
		{
			if (Shell) { Shell->SetVisibility(false); }
		}
		if (FlameLight) { FlameLight->SetVisibility(false); }
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		return;
	}
	if (bDead)
	{
		bWantsFire = false;
		// Legs, feelers and (when torn) the body halves fly off first: they are copied from the live pose.
		SpawnDeathGibs();
		if (DeathKind == 1)
		{
			VisualRoot->SetWorldLocationAndRotation(GetActorLocation() - VisNormal * 20.f, FRotationMatrix::MakeFromZX(VisNormal, VisHeading).ToQuat());
			VisualRoot->SetRelativeScale3D(FVector(1.4f, 1.4f, 0.15f) * AntScale);   // squashed flat
		}
		else if (DeathKind == 2)
		{
			VisualRoot->SetVisibility(false, true);   // nothing left in one piece
		}
		else
		{
			// Falls on its back where it stood.
			VisualRoot->SetWorldRotation(FRotationMatrix::MakeFromZX(-VisNormal, VisHeading).ToQuat());
			VisualRoot->SetRelativeScale3D(FVector(VisScale()));
		}
		for (USceneComponent* P : AntennaPivots) { if (P) P->SetVisibility(false, true); }
		for (UStaticMeshComponent* C : LegFemurs) { if (C) C->SetVisibility(false); }
		for (UStaticMeshComponent* C : LegTibias) { if (C) C->SetVisibility(false); }
		for (UStaticMeshComponent* C : LegKnees) { if (C) C->SetVisibility(false); }
		for (UStaticMeshComponent* C : LegCoxas) { if (C) C->SetVisibility(false); }
		if (FrostShell) { FrostShell->SetVisibility(false); }
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void AAntCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);

	Input->BindAxis("MoveForward", this, &AAntCharacter::MoveForward);
	Input->BindAxis("MoveRight", this, &AAntCharacter::MoveRight);
	Input->BindAxis("Turn", this, &APawn::AddControllerYawInput);
	Input->BindAxis("LookUp", this, &APawn::AddControllerPitchInput);
	Input->BindAxis("TurnRate", this, &AAntCharacter::TurnRate);
	Input->BindAxis("LookUpRate", this, &AAntCharacter::LookUpRate);

	Input->BindAction("Jump", IE_Pressed, this, &AAntCharacter::DoJump);
	Input->BindAction("Jump", IE_Released, this, &AAntCharacter::DoStopJump);
	Input->BindAction("Fire", IE_Pressed, this, &AAntCharacter::StartFire);
	Input->BindAction("Fire", IE_Released, this, &AAntCharacter::StopFire);
	Input->BindAction("Interact", IE_Pressed, this, &AAntCharacter::Interact);
	Input->BindAction("Interact", IE_Released, this, &AAntCharacter::StopInteract);
	Input->BindAction("Sprint", IE_Pressed, this, &AAntCharacter::StartSprint);
	Input->BindKey(EKeys::LeftControl, IE_Pressed, this, &AAntCharacter::Dash);
	Input->BindAction("Sprint", IE_Released, this, &AAntCharacter::StopSprint);
	Input->BindAction("LayTrail", IE_Pressed, this, &AAntCharacter::ToggleTrail);
	Input->BindAction("RecallSwarm", IE_Pressed, this, &AAntCharacter::RecallSwarm);
	// Caste selection, inside the nest.
	Input->BindAction("AltFire", IE_Pressed, this, &AAntCharacter::AltFirePressed);
	Input->BindAction("AltFire", IE_Released, this, &AAntCharacter::AltFireReleased);
	Input->BindKey(EKeys::G, IE_Pressed, this, &AAntCharacter::LinkPressed);
	Input->BindKey(EKeys::V, IE_Pressed, this, &AAntCharacter::ToggleBodycam);
	Input->BindKey(EKeys::F, IE_Pressed, this, &AAntCharacter::CmdArmy);
	Input->BindKey(EKeys::R, IE_Pressed, this, &AAntCharacter::CmdArmyTarget);
	Input->BindKey(EKeys::Z, IE_Pressed, this, &AAntCharacter::CmdFollow);
	Input->BindKey(EKeys::X, IE_Pressed, this, &AAntCharacter::CmdAttack);
	Input->BindKey(EKeys::C, IE_Pressed, this, &AAntCharacter::CmdFree);
	Input->BindKey(EKeys::One, IE_Pressed, this, &AAntCharacter::PickClass1);
	Input->BindKey(EKeys::Two, IE_Pressed, this, &AAntCharacter::PickClass2);
	Input->BindKey(EKeys::Three, IE_Pressed, this, &AAntCharacter::PickClass3);
	Input->BindKey(EKeys::Four, IE_Pressed, this, &AAntCharacter::PickClass4);
}

void AAntCharacter::SurfaceAxes(FVector& OutForward, FVector& OutRight) const
{
	const UAntMovementComponent* M = GetAntMovement();
	const FVector N = M ? M->GetSurfaceNormal() : FVector::UpVector;
	const FRotator CR = Controller ? Controller->GetControlRotation() : GetActorRotation();
	const FRotationMatrix CM(CR);
	const FVector CamF = CM.GetUnitAxis(EAxis::X);
	const FVector CamR = CM.GetUnitAxis(EAxis::Y);
	const FVector CamU = CM.GetUnitAxis(EAxis::Z);

	if (N.Z > 0.95f)
	{
		// Plain floor: classic third-person controls.
		const FRotator Yaw(0.f, CR.Yaw, 0.f);
		OutForward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
		OutRight = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
		return;
	}

	// On walls/ceilings: "forward" is where the camera looks, projected on the surface.
	// Looking straight at a wall, forward blends towards camera-up (= up the wall).
	const FVector PF = FVector::VectorPlaneProject(CamF, N);
	const float W = FMath::Clamp(1.f - (float)PF.Size(), 0.f, 1.f);
	OutForward = (PF + FVector::VectorPlaneProject(CamU, N) * W).GetSafeNormal();
	OutRight = FVector::VectorPlaneProject(CamR, N).GetSafeNormal();
	if (OutForward.IsNearlyZero())
	{
		OutForward = FVector::CrossProduct(OutRight, N).GetSafeNormal();
	}
}

void AAntCharacter::MoveForward(float Value)
{
	if (!Controller || bDead || IsAttached() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	if (AdminFlags & 4)
	{
		AddMovementInput(Controller->GetControlRotation().Vector(), Value);   // admin flight: where the camera looks
		return;
	}
	FVector F, R;
	SurfaceAxes(F, R);
	AddMovementInput(F, Value);
}

void AAntCharacter::MoveRight(float Value)
{
	if (!Controller || bDead || IsAttached() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	if (AdminFlags & 4)
	{
		AddMovementInput(FRotationMatrix(FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y), Value);
		return;
	}
	FVector F, R;
	SurfaceAxes(F, R);
	AddMovementInput(R, Value);
}

void AAntCharacter::TurnRate(float Value)
{
	AddControllerYawInput(Value * 60.f * GetWorld()->GetDeltaSeconds());
}

void AAntCharacter::LookUpRate(float Value)
{
	AddControllerPitchInput(Value * 45.f * GetWorld()->GetDeltaSeconds());
}

void AAntCharacter::StartFire() { if (!bDead) { bWantsFire = true; } }
void AAntCharacter::StopFire() { bWantsFire = false; }

void AAntCharacter::Interact()
{
	if (!bDead)
	{
		ServerInteract();
	}
}

void AAntCharacter::StopInteract()
{
	// Letting go of [E] lets go of the door (heavy doors only open while enough ants hold on).
	ServerStopPull();
}

void AAntCharacter::ServerStopPull_Implementation()
{
	Pulling = nullptr;
}

void AAntCharacter::RamCheck()
{
	const FVector Me = GetActorLocation();
	const FVector Dir = GetVelocity().GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector());
	const float Reach = BodyRadius * 2.f + 60.f * AntShrink;
	for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
	{
		AAntCharacter* O = *It;
		if (!O || O == this || O->bDead || !IsEnemy(O) || O->IsInNest() || O->IsAttached())
		{
			continue;
		}
		const FVector To = O->GetActorLocation() - Me;
		if (To.Size() > Reach || FVector::DotProduct(To.GetSafeNormal(), Dir) < 0.f)
		{
			continue;
		}
		RamUntil = 0.f;
		const bool bHadLoad = O->Carrying != nullptr && !AntSnowball::Grip(O);
		if (bHadLoad)
		{
			O->LetGo();
			O->Toast(TEXT("Тебя протаранили — груз выпал!"));
		}
		O->Stagger(0.6f, (Dir * 700.f + O->GetVisualUp() * 320.f) * SpeedK);
		UGameplayStatics::ApplyDamage(O, 8.f * DamageMult(), GetController(), this, UDamageType::StaticClass());
		AntSfx::Everyone(this, AntSfx::Hit, O->GetActorLocation(), 0.8f);
		Toast(bHadLoad ? TEXT("Таран! Враг выронил груз") : TEXT("Таран!"));
		if (AAntPlayerState* RamPS = GetPlayerState<AAntPlayerState>())
		{
			RamPS->Rams++;
		}
		UE_LOG(LogTemp, Display, TEXT("ANTRAM %s rammed %s (dropped load: %d)"), *GetDisplayName(), *O->GetDisplayName(), bHadLoad ? 1 : 0);
		return;
	}
	// A dash into a mug, a jar, a pot lid shoves it: that is how things go over the edge (walking into one just climbs it).
	for (TActorIterator<AKitchenProp> It(GetWorld()); It; ++It)
	{
		if (It->TryShove(this, Me, Dir, Reach))
		{
			RamUntil = 0.f;
			if (!It->PropName.IsEmpty())
			{
				Toast(FString::Printf(TEXT("Толкнул: %s"), *It->PropName));
			}
			return;
		}
	}
}

void AAntCharacter::StartSprint()
{
	bSprinting = true;
	UpdateSpeed();
	ServerSetSprint(true);
}

void AAntCharacter::StopSprint()
{
	bSprinting = false;
	UpdateSpeed();
	ServerSetSprint(false);
}

void AAntCharacter::ServerSetSprint_Implementation(bool bNewSprint)
{
	bSprinting = bNewSprint;
	UpdateSpeed();
}

void AAntCharacter::DoJump()
{
	if (!bDead && IsAttached())
	{
		LinkPressed();   // wriggle free / let go of the chain
		return;
	}
	if (!bDead)
	{
		Jump();
		AntSfx::Play(this, AntSfx::Jump, GetActorLocation(), 0.5f);
	}
}

void AAntCharacter::DoStopJump()
{
	StopJumping();
}

void AAntCharacter::ToggleTrail()
{
	if (!bDead)
	{
		ServerToggleTrail();
	}
}

void AAntCharacter::RecallSwarm()
{
	ServerRecallSwarm();
}

// ---------------------------------------------------------------------------------------------
// Pheromone trails: start at food, crawl home; the swarm follows the trail.
// ---------------------------------------------------------------------------------------------

void AAntCharacter::ServerToggleTrail_Implementation()
{
	if (bDead)
	{
		return;
	}
	if (AntTrail::OnToggleKey(this))
	{
		return;   // the snowball raid: trails from the nest with workers that fetch crumbs (AntTrail.cpp)
	}
	if (bLayingTrail)
	{
		CancelTrail(TEXT("Тропа отменена"));
		return;
	}
	if (IsInNest())
	{
		Toast(TEXT("Тропу начинают у еды и ведут домой, в муравейник"));
		return;
	}
	AKitchenLoot* Food = nullptr;
	float Best = 480.f;
	for (TActorIterator<AKitchenLoot> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (!It->bIsGear && D < Best)
		{
			Best = D;
			Food = *It;
		}
	}
	if (!Food)
	{
		Toast(TEXT("Рядом нет еды. Встань у еды и нажми T, потом ползи в муравейник"));
		return;
	}
	TrailFood = Food;
	TrailPoints.Reset();
	TrailNormals.Reset();
	TrailPoints.Add(Food->GetActorLocation() - FVector(0.f, 0.f, 30.f));
	TrailNormals.Add(FVector::UpVector);
	bLayingTrail = true;
	Toast(FString::Printf(TEXT("Метка феромона у «%s». Ползи в муравейник — рой пойдёт по твоему следу"), *Food->LootName));
}

void AAntCharacter::ServerRecallSwarm_Implementation()
{
	if (AntTrail::OnRecallKey(this))
	{
		return;
	}
	if (AAntSwarm* Swarm = AAntSwarm::Get(GetWorld()))
	{
		const int32 N = Swarm->RecallStreams(GetDisplayName());
		Toast(N > 0 ? FString::Printf(TEXT("Твои тропы стёрты, %d рабочих вернулись в гнездо"), N) : FString(TEXT("У тебя нет троп")));
	}
}

void AAntCharacter::CancelTrail(const TCHAR* Why)
{
	bLayingTrail = false;
	TrailPoints.Reset();
	TrailNormals.Reset();
	TrailFood = nullptr;
	if (Why)
	{
		Toast(Why);
	}
}

void AAntCharacter::TickTrail()
{
	if (!bLayingTrail)
	{
		return;
	}
	if (!TrailFood.IsValid())
	{
		CancelTrail(TEXT("Еду унесли — тропа пропала"));
		return;
	}
	const FVector P = GetActorLocation();
	const UAntMovementComponent* M = GetAntMovement();
	const FVector N = (M && M->IsCrawling()) ? M->GetSurfaceNormal() : FVector::UpVector;
	if (FVector::Dist(P, TrailPoints.Last()) >= TrailStep && (M && M->IsCrawling()))
	{
		TrailPoints.Add(P - N * (BodyRadius - 2.f));
		TrailNormals.Add(N);
		if (TrailPoints.Num() > TrailMaxPoints)
		{
			CancelTrail(TEXT("Тропа слишком длинная, феромон выветрился"));
			return;
		}
	}

	if (IsInNest())
	{
		TArray<FVector> Pts;
		TArray<FVector> Nrm;
		Pts.Add(AKitchenBuilder::NestLocation() + FVector(0.f, 0.f, 2.f));
		Nrm.Add(FVector::UpVector);
		for (int32 i = TrailPoints.Num() - 1; i >= 0; --i)
		{
			Pts.Add(TrailPoints[i]);
			Nrm.Add(TrailNormals.IsValidIndex(i) ? TrailNormals[i] : FVector::UpVector);
		}
		AKitchenLoot* Food = TrailFood.Get();
		const FString FoodName = Food ? Food->LootName : FString();
		CancelTrail(nullptr);

		FString Why;
		AAntSwarm* Swarm = AAntSwarm::Get(GetWorld());
		const int32 Sent = Swarm ? Swarm->CreateStream(Pts, Nrm, Food, this, Why) : 0;
		if (Sent > 0)
		{
			Toast(FString::Printf(TEXT("Тропа готова! %d рабочих пошли за «%s»"), Sent, *FoodName));
			if (AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>())
			{
				GM->Broadcast(FString::Printf(TEXT("%s проложил тропу: %d муравьёв идут за «%s»"), *GetDisplayName(), Sent, *FoodName), FLinearColor(0.5f, 1.f, 0.6f));
			}
		}
		else
		{
			Toast(Why);
		}
	}
}

void AAntCharacter::SetTrailTint(const FLinearColor& C)
{
	if (TrailTint.Equals(C, 0.002f)) { return; }
	TrailTint = C;
	for (UStaticMeshComponent* D : TrailDots) { if (D) { AntKit::Paint(D, C); } }
}

void AAntCharacter::UpdateTrailDots()
{
	const int32 Want = bDead ? 0 : TrailPoints.Num();
	while (TrailDots.Num() < Want)
	{
		UStaticMeshComponent* D = AntKit::AddPart(this, RootComponent, EAntShape::Sphere, FVector::ZeroVector, FVector(0.12f), TrailTint);   // the trail colour (AntCosmetics.cpp)
		D->SetUsingAbsoluteLocation(true);
		D->SetUsingAbsoluteRotation(true);
		D->SetCastShadow(false);
		TrailDots.Add(D);
	}
	for (int32 i = 0; i < TrailDots.Num(); ++i)
	{
		const bool bShow = i < Want;
		TrailDots[i]->SetVisibility(bShow);
		if (bShow)
		{
			const float Pulse = 0.10f + 0.04f * FMath::Sin(AnimTime * 6.f - i * 0.5f);
			TrailDots[i]->SetWorldLocation(FVector(TrailPoints[i]) + FVector(0.f, 0.f, 4.f));
			TrailDots[i]->SetWorldScale3D(FVector(Pulse));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Launch / teleport (movement is client-authoritative, so the server asks the owner to do it)
// ---------------------------------------------------------------------------------------------

void AAntCharacter::ApplyLaunch(const FVector& V)
{
	if (bDead)
	{
		return;
	}
	if (UAntMovementComponent* M = GetAntMovement())
	{
		M->BlockSticking(0.35f);
	}
	if (HasAuthority() && !bSelfLaunch)
	{
		NoteBodyAct(AntAct::Knock, V, (float)V.Size() / (1300.f * SpeedK));   // knocked about: the body tumbles (AntBody.cpp)
	}
	LaunchCharacter(V, true, true);
	if (!IsLocallyControlled())
	{
		ClientLaunch(V);
	}
}

void AAntCharacter::Stagger(float Seconds, const FVector& Knock)
{
	if (!HasAuthority() || bDead || IsAttached())
	{
		return;
	}
	StaggerTime = FMath::Max(StaggerTime, Seconds);
	StatusFlags |= AntStatus::Staggered;
	if (!Knock.IsNearlyZero())
	{
		ApplyLaunch(Knock);
	}
}

void AAntCharacter::Dash()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDead || Now < NextDash || IsAttached() || Carrying || HoldingAnt || Creature == 1 || (AdminFlags & 4) || HasStatus(AntStatus::Webbed) || HasStatus(AntStatus::Sticky))
	{
		return;
	}
	NextDash = Now + DashCooldown();
	if (HasAuthority())
	{
		RamUntil = Now + 0.45f;
		AntTut::Note(this, AntTut::EvDash, this);
	}
	// Along the movement input (or forward), in the plane of the surface you stand on.
	FVector Dir = GetLastMovementInputVector();
	if (Dir.IsNearlyZero())
	{
		Dir = GetActorForwardVector();
	}
	const FVector Up = IsCrawling() ? GetVisualUp() : FVector::UpVector;
	Dir = FVector::VectorPlaneProject(Dir, Up).GetSafeNormal();
	bSelfLaunch = true;
	ApplyLaunch(Dir * 1500.f * SpeedK + Up * 180.f * SpeedK);
	bSelfLaunch = false;
	NoteBodyAct(AntAct::Dash, Dir, 1.f);
	AddTrauma(0.12f);
	AntSfx::Play(this, AntSfx::Jump, GetActorLocation(), 0.5f, 1.4f);
	if (!HasAuthority())
	{
		ServerDash();
	}
}

void AAntCharacter::ServerDash_Implementation()
{
	// The client already moved itself (owner-authoritative); the server just marks the cooldown for bots' sake.
	NextDash = GetWorld()->GetTimeSeconds() + DashCooldown();
	RamUntil = GetWorld()->GetTimeSeconds() + 0.5f;
	AntTut::Note(this, AntTut::EvDash, this);
	NoteBodyAct(AntAct::Dash, GetVelocity().GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector()), 1.f);
}

void AAntCharacter::ClientLaunch_Implementation(FVector_NetQuantize10 V)
{
	if (UAntMovementComponent* M = GetAntMovement())
	{
		M->BlockSticking(0.35f);
	}
	LaunchCharacter(V, true, true);
}

void AAntCharacter::ApplyTeleport(const FVector& Location)
{
	if (bDead)
	{
		return;
	}
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (!IsLocallyControlled())
	{
		ClientTeleport(Location);
	}
	for (FAntLeg& L : Legs)
	{
		L.bInit = false;
	}
}

void AAntCharacter::ClientTeleport_Implementation(FVector_NetQuantize Location)
{
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	for (FAntLeg& L : Legs)
	{
		L.bInit = false;
	}
}

// ---------------------------------------------------------------------------------------------
// Environment: temperature, honey, water, electricity
// ---------------------------------------------------------------------------------------------

void AAntCharacter::ApplyEnvironment(const FAntEnv& Env, float Dt)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}

	FAntEnv E = Env;
	if (IsInNest())
	{
		E.Temp(24.f, 30.f);    // the nest is cozy
		E.Dps = 0.f;
	}

	Temperature = FMath::FInterpConstantTo(Temperature, E.TargetTemp, Dt, E.Rate);
	// Fire: catch it on very hot spots, water puts it out, it spreads to ants you touch.
	if (Temperature > 85.f && BurnTime <= 0.f)
	{
		Ignite(5.f);
	}
	if ((E.Flags & AntStatus::Wet) && BurnTime > 0.f)
	{
		BurnTime = 0.f;
		AntSfx::Everyone(this, AntSfx::Splash, GetActorLocation(), 1.4f);
		Toast(TEXT("Пшшш! Вода потушила огонь"));
	}
	if (BurnTime > 0.f)
	{
		BurnTime -= Dt;
		E.Flags |= AntStatus::Burning;
		E.Hurt(14.f, TEXT("Ты ГОРИШЬ! Беги к воде"));
		E.Temp(90.f, 25.f);
		for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
		{
			AAntCharacter* O = *It;
			if (O && O != this && !O->bDead && O->BurnTime <= 0.f && !O->IsInNest()
				&& FVector::Dist(O->GetActorLocation(), GetActorLocation()) < BodyRadius * 5.f)
			{
				O->Ignite(4.f);
				if (IsEnemy(O)) { Toast(FString::Printf(TEXT("Поджёг: %s!"), *O->GetDisplayName())); }
			}
		}
	}
	if (WebTime > 0.f)
	{
		WebTime -= Dt;
		E.Flags |= AntStatus::Webbed;
	}
	if (StaggerTime > 0.f)
	{
		StaggerTime -= Dt;
		E.Flags |= AntStatus::Staggered;
	}
	StatusFlags = E.Flags;
	AntFighter::OnEnv(this, (StatusFlags & AntStatus::Drowning) != 0);   // «Утонул и выплыл» (AntFighter.h)

	float Dps = E.Dps;
	const TCHAR* Cause = *E.Cause;
	if (BurnTime > 0.f)
	{
		LastHazard = TEXT("сгорел заживо");
	}
	if (Temperature > 55.f)
	{
		Dps += (Temperature - 55.f) * 0.6f;
		Cause = TEXT("Горячо! Убирайся с огня");
	}
	else if (Temperature < -4.f)
	{
		Dps += 1.5f + (-4.f - Temperature) * 0.3f;
		Cause = TEXT("Ты замерзаешь! Беги к теплу");
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (Dps > 0.f)
	{
		LastHazard = BurnTime > 0.f ? TEXT("сгорел заживо") : Temperature > 55.f ? TEXT("поджарился") : (Temperature < -4.f ? TEXT("замёрз насмерть") :
			(HasStatus(AntStatus::Drowning) ? TEXT("утонул в раковине") : TEXT("не пережил кухню")));
		LastHazardTime = Now;
		DamageAccum += Dps * Dt;
		if (DamageAccum >= 1.f)
		{
			const float Whole = FMath::FloorToFloat(DamageAccum);
			DamageAccum -= Whole;
			UGameplayStatics::ApplyDamage(this, Whole, nullptr, nullptr, UDamageType::StaticClass());
		}
		if (Now - LastEnvToast > 3.f && Cause && *Cause)
		{
			LastEnvToast = Now;
			Toast(Cause);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------------------------

void AAntCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bDead)
	{
		if (IsLocallyControlled())
		{
			if ((AdminFlags & 4) && Controller)
			{
				// Admin flight: Space up, Ctrl down. Keep the flying mode (a teleport or a landing may have changed it).
				if (const APlayerController* MyPC = Cast<APlayerController>(Controller))
				{
					if (MyPC->IsInputKeyDown(EKeys::SpaceBar)) { AddMovementInput(FVector::UpVector, 1.f); }
					if (MyPC->IsInputKeyDown(EKeys::LeftControl)) { AddMovementInput(FVector::UpVector, -1.f); }
				}
				if (GetCharacterMovement() && GetCharacterMovement()->MovementMode != MOVE_Flying) { GetCharacterMovement()->SetMovementMode(MOVE_Flying); }
			}
			TickFire();
			if (bDevGo && Controller)
			{
				// Straight at the point, in world space (the crawl movement lays it onto whatever surface the ant is on: down a
				// wall as well as up it).
				const FVector Dir = (DevGoTo - GetActorLocation()).GetSafeNormal();
				const FRotator To = Dir.Rotation();
				Controller->SetControlRotation(FRotator(FMath::Clamp((float)To.Pitch, -70.f, 70.f), To.Yaw, 0.f));
				// On a face that stands between the ant and the point (a lip, a rail, a threshold) it does what a player holding
				// "forward" does: goes over it, up when the point is not below, down otherwise.
				FVector Move = Dir;
				const UAntMovementComponent* DevM = GetAntMovement();
				const FVector DevN = (DevM && DevM->IsCrawling()) ? DevM->GetSurfaceNormal() : FVector::UpVector;
				if (DevN.Z < 0.9f)
				{
					FVector Flat = FVector::VectorPlaneProject(Dir, DevN);
					if ((Dir | DevN) < -0.25f)
					{
						Flat += FVector::VectorPlaneProject(FVector::UpVector, DevN).GetSafeNormal() * 1.5f;   // a face in the way: over it
					}
					else if (DevN.Z < 0.5f && (Dir | DevN) > 0.6f && DevGoTo.Z < GetActorLocation().Z - 60.f && !Carrying && GetWorld()->GetTimeSeconds() > DevGoJumpAt)   // (strictly below: a point level with the ant out on the ceiling is reached over the corner, not by a leap; map v4 test)
					{
						// the point is straight off this wall, level with the ant or lower: push off it (Space), as a player would
						DevGoJumpAt = GetWorld()->GetTimeSeconds() + 0.8f;
						Jump();
					}
					else if (Flat.Size() < 0.5f)
					{
						// on a face that looks towards the point (stepping off a rail, a kerb): down it, or up it when the point is higher
						Flat = FVector::VectorPlaneProject(FVector::UpVector * (DevGoTo.Z > GetActorLocation().Z + 30.f ? 1.f : -1.f), DevN);
					}
					Move = Flat.GetSafeNormal(UE_SMALL_NUMBER, Dir);
				}
				// With a load it walks like a player who watches it: it waits when the load falls behind (else the jaws lose it).
				FVector DevBite;
				const bool bWaitForLoad = Carrying && Carrying->GrabPointOf(this, DevBite) && FVector::Dist2D(DevBite, GetHoldPoint()) > 90.f;
				if (!bWaitForLoad)
				{
					AddMovementInput(Move, 1.f);
				}
			}
		}

		if (HasAuthority())
		{
			TickNurse(DeltaSeconds);

			if (GetWorld()->GetTimeSeconds() - LastDamageTime > 5.f && Health < MaxHealth)
			{
				Health = FMath::Min(MaxHealth, Health + 6.f * DeltaSeconds);
			}
			if (AdminFlags & 2)
			{
				Acid = MaxAcid;   // admin: endless acid
			}
			if (AdminFlags & 4)
			{
				if (GetCharacterMovement() && GetCharacterMovement()->MovementMode != MOVE_Flying) { GetCharacterMovement()->SetMovementMode(MOVE_Flying); }
				if (GetActorEnableCollision()) { SetActorEnableCollision(false); }
			}
			if (Acid < MaxAcid)
			{
				// The glands refill: quickly when you hold your fire for a moment.
				const bool bResting = GetWorld()->GetTimeSeconds() > ServerNextFireTime + 1.2f;
				Acid = FMath::Min(MaxAcid, Acid + (bResting ? 30.f : 12.f) * DeltaSeconds);
			}

			if (GetActorLocation().Z < -800.f)
			{
				// Fell through the world (playtest 23.12: red clan bots, nine times by their hill): never the ant's fault, it goes home.
				UE_LOG(LogTemp, Warning, TEXT("ANTFELL: %s fell through the world at %s, sent home"), *GetDisplayName(), *GetActorLocation().ToCompactString());
				ApplyTeleport(AKitchenBuilder::NestLocation(Team) + (Team == 0 ? FVector(300.f, 0.f, 60.f) : FVector(800.f, 0.f, 400.f)));
			}
			TickTrail();
			if (HoldingAnt && (!IsValid(HoldingAnt) || HoldingAnt->bDead || HoldingAnt->HeldBy != this))
			{
				HoldingAnt = nullptr;
			}
			if (GrippedBy && (GetWorld()->GetTimeSeconds() > GripUntil || !IsValid(GrippedBy) || GrippedBy->bDead))
			{
				GrippedBy = nullptr;
			}
			if (LostLegs != 0 && IsInNest())
			{
				LostLegs = 0;   // legs grow back at home
			}
			if (Pulling && (!IsValid(Pulling) || Pulling->IsDoorOpen() || Pulling->DistanceTo(GetActorLocation()) > Pulling->InteractRadius * 2.f))
			{
				Pulling = nullptr;   // walked off, or the door is open
			}
			if (RamUntil > GetWorld()->GetTimeSeconds())
			{
				RamCheck();
			}
			if (Team == 0 && GetRiddenHuman())
			{
				if (AAntPlayerState* RidePS = GetPlayerState<AAntPlayerState>())
				{
					RidePS->RideTime += DeltaSeconds;
				}
			}
		}
		ApplyAttachedPose();
		if (GetNetMode() != NM_DedicatedServer && !Rig)   // (the jointed body shows the grip and the lost legs itself)
		{
			// Mandibles locked on us: the body stretches like rubber (and tears if a second one pulls the other way).
			if (GrippedBy && IsValid(GrippedBy) && !GrippedBy->bDead)
			{
				const float Wobble = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 38.f);
				VisualRoot->SetRelativeScale3D(FVector(1.3f + 0.3f * Wobble, 0.84f, 0.84f) * VisScale());
				bStretched = true;
			}
			else if (bStretched)
			{
				VisualRoot->SetRelativeScale3D(FVector(VisScale()));
				bStretched = false;
			}
			if (ShownLostLegs != LostLegs && LegFemurs.Num() > 0)
			{
				ShowLostLegs();
			}
		}
	}
	if (bDead && StuckTo)
	{
		// Flattened under the slipper: the pancake is stuck to the sole and goes where the Human goes.
		if (HasAuthority() && (GetWorld()->GetTimeSeconds() > StuckUntil || !IsValid(StuckTo)))
		{
			StuckTo = nullptr;
		}
		else if (IsValid(StuckTo))
		{
			SetActorLocation(StuckTo->GetSoleLocation(StuckLeg) + FVector(0.f, 0.f, BodyRadius), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateTrailDots();
	}

	UpdateSpeed();
	UpdateVisuals(DeltaSeconds);
}

void AAntCharacter::TickFire()
{
	if (!bWantsFire || !Controller)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextFireTime)
	{
		return;
	}
	const float ColdMult = Temperature < 8.f ? 0.6f : 1.f;
	NextFireTime = Now + 1.f / FMath::Max(0.2f, Weapon.FireRate * ColdMult);

	const FVector Origin = GetMuzzleLocation();
	FVector CamLoc;
	FRotator CamRot;
	Controller->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector Aim = CamRot.Vector();
	const FVector End = CamLoc + Aim * 30000.f;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AntAim), false, this);
	const FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, End, ECC_Visibility, Params) ? FVector(Hit.ImpactPoint) : End;

	FVector Dir = (Target - Origin).GetSafeNormal();
	if (FVector::DotProduct(Target - Origin, Aim) < 50.f)
	{
		Dir = Aim;
	}
	ServerFire(Origin, Dir);
}

void AAntCharacter::BotFire(const FVector& Direction)
{
	if (HasAuthority())
	{
		ServerFire_Implementation(GetMuzzleLocation(), Direction.GetSafeNormal());
	}
}

void AAntCharacter::ServerFire_Implementation(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction)
{
	if (bDead)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < ServerNextFireTime)
	{
		return;
	}
	const float Cost = AcidCost();
	if (Acid < Cost)
	{
		if (Now > NextDryToast)
		{
			NextDryToast = Now + 1.5f;
			Toast(TEXT("Кислота кончилась — пару секунд без стрельбы, железы наполнятся"));
		}
		ServerNextFireTime = Now + 0.25f;
		return;
	}
	Acid -= Cost;
	AntTut::Note(this, AntTut::EvSpit, this);
	ServerNextFireTime = Now + 0.8f / FMath::Max(0.2f, Weapon.FireRate);

	FVector Start = Origin;
	if (FVector::Dist(Start, GetActorLocation()) > 200.f * AntShrink)
	{
		Start = GetMuzzleLocation();
	}

	AntSfx::Everyone(this, Weapon.bWeb ? AntSfx::Web : AntSfx::Spit, Start, FMath::Clamp(1.3f - Weapon.Damage * 0.01f, 0.6f, 1.3f));
	const int32 Pellets = FMath::Max<int32>(1, Weapon.Pellets);
	for (int32 i = 0; i < Pellets; ++i)
	{
		const FVector D = FMath::VRandCone(FVector(Direction), FMath::DegreesToRadians(Weapon.Spread));
		const FTransform SpawnTM(D.Rotation(), Start);
		AAcidProjectile* P = GetWorld()->SpawnActorDeferred<AAcidProjectile>(AAcidProjectile::StaticClass(), SpawnTM, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (P)
		{
			FAntWeapon W = Weapon;
			W.Damage *= DamageMult();
			P->Setup(W, D);
			P->Team = Team;
			P->FinishSpawning(SpawnTM);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Looting and gadgets
// ---------------------------------------------------------------------------------------------

float AAntCharacter::AimScore(const FVector& Target, float Dist) const
{
	const float D = FMath::Max(Dist, 25.f * AntShrink);
	const AController* C = GetController();
	if (!C || !C->IsPlayerController()) { return D; }
	FVector Eye; FRotator Rot;
	C->GetPlayerViewPoint(Eye, Rot);
	const float Cos = FVector::DotProduct(Rot.Vector(), (Target - Eye).GetSafeNormal());
	return D * (1.f + 1.6f * (1.f - FMath::Clamp(Cos, 0.f, 1.f)));
}

AKitchenLoot* AAntCharacter::FindNearestLoot(float Radius) const
{
	AKitchenLoot* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();   // (v14.31: a score, AimScore)
	const FVector Me = GetActorLocation();
	for (TActorIterator<AKitchenLoot> It(GetWorld()); It; ++It)
	{
		// Big food: measured from its edge, not its middle.
		const float D = FVector::Dist(It->GetActorLocation(), Me) - (It->bIsGear ? 0.f : It->GetRadius() * 0.7f);
		const float Score = D < Radius ? AimScore(It->GetActorLocation(), D) : TNumericLimits<float>::Max();
		if (Score < BestDist)
		{
			BestDist = Score;
			Best = *It;
		}
	}
	return Best;
}

AKitchenInteractable* AAntCharacter::FindNearestInteractable(float* OutDistance) const
{
	AKitchenInteractable* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	float BestScore = TNumericLimits<float>::Max();
	const FVector Me = GetActorLocation();
	for (TActorIterator<AKitchenInteractable> It(GetWorld()); It; ++It)
	{
		AKitchenInteractable* I = *It;
		if (!I || I->IsWrecked() || !I->CanInteract(this))   // (KAN-44: a door that went with its cabinet is not there to use)
		{
			continue;
		}
		const float D = I->DistanceTo(Me);
		const float Score = D < I->InteractRadius ? AimScore(I->GetActorLocation(), D) : TNumericLimits<float>::Max();
		if (Score < BestScore)
		{
			BestScore = Score;
			BestDist = D;
			Best = I;
		}
	}
	if (OutDistance)
	{
		*OutDistance = BestDist;
	}
	return Best;
}

void AAntCharacter::ServerInteract_Implementation()
{
	if (bDead)
	{
		return;
	}
	if (HoldingAnt)
	{
		ReleaseAnt(false);
		return;
	}
	if (AntInside::OnInteract(this))
	{
		return;   // inside a resident: [E] crawls out (AntInside.h)
	}
	if (IsAttached())
	{
		return;
	}
	if (Carrying)
	{
		Toast(FString::Printf(TEXT("Отпустил «%s»"), *Carrying->LootName));
		LetGo();
		return;
	}
	// A fly picks up ants of its colony (and drops them wherever).
	if (Creature == 1)
	{
		if (AAntCharacter* Ally = FindGrabbableAlly(InteractRadius + 80.f * AntShrink))
		{
			AKitchenLoot* L = FindNearestLoot(InteractRadius + 30.f * AntShrink);
			if (!L || FVector::Dist(Ally->GetActorLocation(), GetActorLocation()) < FVector::Dist(L->GetActorLocation(), GetActorLocation()))
			{
				GrabAnt(Ally);
				return;
			}
		}
	}

	float GadgetDist = 0.f;
	AKitchenInteractable* Gadget = FindNearestInteractable(&GadgetDist);
	AKitchenLoot* Loot = FindNearestLoot(InteractRadius + 30.f * AntShrink);
	UE_LOG(LogTemp, Display, TEXT("ANTCARRY interact loot=%s gadget=%s"), Loot ? *Loot->LootName : TEXT("-"), Gadget ? *Gadget->GetName() : TEXT("-"));
	const float LootDist = Loot ? FVector::Dist(Loot->GetActorLocation(), GetActorLocation()) : TNumericLimits<float>::Max();

	if (Gadget && (!Loot || AimScore(Gadget->GetActorLocation(), GadgetDist) < AimScore(Loot->GetActorLocation(), LootDist)))
	{
		if (Gadget->DoorClass() > 0)
		{
			if (!Gadget->IsDoorOpen())
			{
				// A shut door: pull. Heavy ones only give when enough ants hold [E] together.
				Gadget->Pull(this);
			}
			else
			{
				const int32 Class = Gadget->DoorClass();
				Gadget->Interact(this);   // shutting is always easy
				if (Class >= AntDoor::Heavy && !Gadget->IsDoorOpen())
				{
					if (AAntKitchenGameMode* NoiseGM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>())
					{
						NoiseGM->MakeNoise(Gadget->GetActorLocation(), 0.6f, AntNoise::Door, nullptr, this);   // a heavy door slams
					}
				}
			}
			return;
		}
		Gadget->Interact(this);
		return;
	}
	if (!Loot)
	{
		return;
	}

	AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>();

	if (Loot->bIsGear && Creature != 0)
	{
		Toast(TEXT("Это оружие для муравьёв"));
		return;
	}
	if (Loot->bIsGear)
	{
		const FAntWeapon Old = Weapon;
		Weapon = Loot->Gear;
		OnRep_Weapon();
		AntSfx::Everyone(this, Weapon.Rarity >= 3 ? AntSfx::Legendary : AntSfx::PickupGear, GetActorLocation(), 1.f);
		const FVector DropAt = Loot->GetActorLocation();
		Loot->Destroy();
		if (GM)
		{
			GM->SpawnGear(DropAt, Old);
		}
		Toast(FString::Printf(TEXT("Экипировано: %s"), *Weapon.Name));
		return;
	}

	GrabLoot(Loot);
}

FVector AAntCharacter::GetHoldPoint() const
{
	FVector CarryJaws;
	if (AntCarry::HoldPoint(this, CarryJaws))
	{
		return CarryJaws;   // carrying: the jaws reach towards the grip (AntCarry.h)
	}
	const FVector Up = VisNormal;
	FVector Fwd = GetActorForwardVector();
	Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
	const float S = VisScale() / AntScale;
	// The jointed ant (AntBody.h) holds its load in its jaws, lower than the old one did: the load hung in the air above its head.
	// The same on every machine (the flag, not the rig, decides: a dedicated server has no rig). -AntHoldUp= tunes it.
	static const float HoldUp = [] { float V = AntRig::Enabled() ? 20.f : 30.f; FParse::Value(FCommandLine::Get(), TEXT("AntHoldUp="), V); return V; }();
	return GetActorLocation() + (Up * (Creature == 0 ? HoldUp : 30.f) + Fwd * 18.f) * AntScale * S * 1.3f;
}

void AAntCharacter::Webbed(float Seconds)
{
	if (!HasAuthority() || bDead || Creature == 2)
	{
		return;
	}
	if (WebTime <= 0.f)
	{
		Toast(TEXT("Тебя опутала паутина! Не двинуться..."));
	}
	WebTime = FMath::Max(WebTime, Seconds);
	StatusFlags |= AntStatus::Webbed;
	if (Carrying) { LetGo(); }
}

void AAntCharacter::BotBite()
{
	if (HasAuthority())
	{
		ServerBite_Implementation();
	}
}

void AAntCharacter::Ignite(float Seconds)
{
	if (!HasAuthority() || bDead || IsInNest() || HasStatus(AntStatus::Wet))
	{
		return;
	}
	if (BurnTime <= 0.f)
	{
		AntSfx::Everyone(this, AntSfx::Sizzle, GetActorLocation(), 1.f);
		Toast(TEXT("ТЫ ГОРИШЬ! В воду, быстро! (и поджигай врагов, пока горишь)"));
	}
	BurnTime = FMath::Max(BurnTime, Seconds);
	StatusFlags |= AntStatus::Burning;
}

void AAntCharacter::Bite()
{
	if (bDead || GetWorld()->GetTimeSeconds() < NextBiteTime)
	{
		return;
	}
	NextBiteTime = GetWorld()->GetTimeSeconds() + 0.7f;
	// Lunge forward along the surface (client-side movement).
	if (UAntMovementComponent* M = GetAntMovement())
	{
		FVector F = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
		F = FVector::VectorPlaneProject(F, VisNormal).GetSafeNormal();
		M->Velocity += F * 650.f;
	}
	AddTrauma(0.15f);
	ServerBite();
}

void AAntCharacter::ServerBite_Implementation()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDead || Now < ServerNextBiteTime)
	{
		return;
	}
	ServerNextBiteTime = Now + 0.55f;
	if (AntInside::OnBite(this))
	{
		return;   // inside a resident: the bite is his (AntInside.h)
	}
	AntCloth::OnBite(this);   // cloth in front of the jaws gets a cut (AntCloth.h)
	NoteBodyAct(AntAct::Bite, GetActorForwardVector(), 1.f);
	AntTut::Note(this, AntTut::EvBite, this);
	AntSfx::Everyone(this, AntSfx::Bite, GetActorLocation(), FMath::FRandRange(0.9f, 1.2f));
	const FVector Me = GetActorLocation();
	FVector Fwd = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
	const float Reach = 95.f * AntShrink;
	const float Dmg = 30.f * DamageMult() * AntSnowball::BiteMul(this);
	bool bHit = false;
	AAntPlayerController* PC = Cast<AAntPlayerController>(GetController());

	// Enemy ants in front.
	for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
	{
		AAntCharacter* O = *It;
		if (!O || O == this || O->bDead || !IsEnemy(O))
		{
			continue;
		}
		const FVector To = O->GetActorLocation() - Me;
		if (To.Size() < Reach && FVector::DotProduct(To.GetSafeNormal(), Fwd) > 0.2f)
		{
			// Two of us on one enemy, pulling from opposite sides: it comes apart.
			AAntCharacter* Partner = O->GrippedBy;
			const FVector Victim = O->GetActorLocation();
			if (Partner && Partner != this && IsValid(Partner) && !Partner->bDead && Partner->IsEnemy(O) && Now < O->GripUntil
				&& FVector::DotProduct((Me - Victim).GetSafeNormal(), (Partner->GetActorLocation() - Victim).GetSafeNormal()) < 0.25f)
			{
				if (PC) { PC->ClientDamageNumber(Victim, FMath::RoundToInt(O->Health), true); }
				O->TearApart(this, Partner);
				bHit = true;
				continue;
			}
			O->GrippedBy = this;
			O->GripUntil = Now + 1.8f;
			O->TearLegOff(Me);
			UGameplayStatics::ApplyDamage(O, Dmg, GetController(), this, UDamageType::StaticClass());
			O->ApplyLaunch((To.GetSafeNormal() * 520.f + O->GetVisualUp() * 260.f) * SpeedK);
			if (O->Carrying && !AntSnowball::Grip(O)) { O->LetGo(); O->Toast(TEXT("Тебя укусили — груз выпал!")); }
			if (PC) { PC->ClientDamageNumber(O->GetActorLocation(), FMath::RoundToInt(Dmg), false); }
			bHit = true;
		}
	}
	// Riding the Human: chew on whatever is under your feet (more painful than the ankles).
	AHumanCharacter* Ridden = GetRiddenHuman();
	if (Ridden && !Ridden->IsKnockedOut())
	{
		UGameplayStatics::ApplyDamage(Ridden, Dmg * 1.5f, GetController(), this, UDamageType::StaticClass());
		if (PC) { PC->ClientDamageNumber(Me + Fwd * 40.f * AntShrink, FMath::RoundToInt(Dmg * 1.5f), false); }
		bHit = true;
	}
	// The Human's ankles.
	for (TActorIterator<AHumanCharacter> It(GetWorld()); It; ++It)
	{
		AHumanCharacter* H = *It;
		if (H == Ridden)
		{
			continue;
		}
		const FVector Foot = H->GetActorLocation() - FVector(0.f, 0.f, H->GetSimpleCollisionHalfHeight());
		if (FVector::Dist2D(Foot, Me) < H->GetSimpleCollisionRadius() + 140.f * AntShrink && Me.Z - Foot.Z < 400.f)
		{
			UGameplayStatics::ApplyDamage(H, Dmg * 0.8f, GetController(), this, UDamageType::StaticClass());
			if (PC) { PC->ClientDamageNumber(Me + Fwd * 40.f * AntShrink, FMath::RoundToInt(Dmg * 0.8f), false); }
			bHit = true;
		}
	}
	// The pets and the family: a bite on a paw (or on the back while riding one, or on whatever holds you).
	if (NpcWorld::AntBites(this, Reach))
	{
		bHit = true;
	}
	// Big food: bite a piece off it that you can carry alone.
	if (!bHit && !Carrying)
	{
		AKitchenLoot* L = FindNearestLoot(InteractRadius);
		if (L && !L->bIsGear && !L->IsCarried())
		{
			if (AKitchenLoot* Piece = L->BiteOff(this))
			{
				AntSfx::Everyone(this, AntSfx::Crunch, L->GetActorLocation(), 1.5f);
				GrabLoot(Piece);
			}
		}
	}
}

namespace
{
	/** Dev, -AntBodycamOld: the bodycam as it was before KAN-44 (to compare). */
	bool AntBodycamOld()
	{
		static const bool b = FParse::Param(FCommandLine::Get(), TEXT("AntBodycamOld"));
		return b;
	}
	constexpr float BodycamNear = 0.4f;
	/** The near plane of this machine's views: close for the lens on the head, the project's own otherwise. */
	void SetBodycamNear(bool bOn)
	{
		static const float ProjectNear = GNearClippingPlane;
		const float Want = (bOn && !AntBodycamOld()) ? FMath::Min(ProjectNear, BodycamNear) : ProjectNear;
		if (!FMath::IsNearlyEqual(GNearClippingPlane, Want)) { SetNearClipPlaneGlobals(Want); }
	}
}

FVector AAntCharacter::BodycamLens() const
{
	const FVector C = GetActorLocation();
	// The old ball ant: its head is a ball at (26, 0, 6) of the body frame, 12 high.
	FVector Lens = C + (VisNormal * 19.f + VisHeading * 30.f) * VisScale();
	const UStaticMeshComponent* H = Rig ? Rig->GetPiece(1) : nullptr;
	if (H && H->GetStaticMesh() && H->IsVisible())
	{
		// The jointed ant: over the head piece wherever it is and however it is turned - clear of its top by a little more than
		// the near plane, a third of the way from its middle to its front.
		const FBoxSphereBounds B = H->GetStaticMesh()->GetBounds();
		const FTransform T = H->GetComponentTransform();
		const FVector E = B.BoxExtent * T.GetScale3D().GetAbs();
		auto Reach = [&T, &E](const FVector& D)
		{
			return (float)(FMath::Abs(FVector::DotProduct(D, T.GetUnitAxis(EAxis::X))) * E.X + FMath::Abs(FVector::DotProduct(D, T.GetUnitAxis(EAxis::Y))) * E.Y
				+ FMath::Abs(FVector::DotProduct(D, T.GetUnitAxis(EAxis::Z))) * E.Z);
		};
		Lens = T.TransformPosition(B.Origin) + VisNormal * (Reach(VisNormal) + BodycamNear + 0.35f) + VisHeading * (Reach(VisHeading) * 0.35f);
	}
	// Never through a wall or a ceiling: a ball the size of the near plane is swept from the centre of the ant (always in the
	// open: its collision ball is 4 uu) to the lens, and the lens stops where the ball does.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(AntBodycam), false, this);
	if (Carrying) { Q.AddIgnoredActor(Carrying); }
	if (GetWorld() && GetWorld()->SweepSingleByObjectType(Hit, C, Lens, FQuat::Identity, UAntMovementComponent::SurfaceObjects(), FCollisionShape::MakeSphere(BodycamNear + 0.3f), Q))
	{
		Lens = Hit.bStartPenetrating ? C : Hit.Location;
	}
	return Lens - C;
}

FString AAntCharacter::DescribeBodycam() const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const FVector C = GetActorLocation();
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : C;
	const FVector Rel = Cam - C;
	// Which pieces of the body the lens is in (their own boxes), and how far the nearest box is.
	static const TCHAR* Names[] = { TEXT("thorax"), TEXT("head"), TEXT("jaw"), TEXT("petiole"), TEXT("gaster") };
	FString Inside;
	float Nearest = 1.e9f;
	for (int32 i = 0; Rig && i < 5; ++i)
	{
		const UStaticMeshComponent* P = Rig->GetPiece(i);
		if (!P || !P->GetStaticMesh()) { continue; }
		const FBox Lb = P->GetStaticMesh()->GetBoundingBox();
		const FTransform T = P->GetComponentTransform();
		const FVector L = T.InverseTransformPosition(Cam);
		if (Lb.IsInside(L)) { Inside += FString(Names[i]) + TEXT(" "); }
		Nearest = FMath::Min(Nearest, FMath::Sqrt((float)Lb.ComputeSquaredDistanceToPoint(L)) * (float)T.GetScale3D().GetAbsMax());
	}
	const UAntMovementComponent* M = Cast<UAntMovementComponent>(GetCharacterMovement());
	const FVector N = M ? M->GetSurfaceNormal() : FVector::UpVector;
	return FString::Printf(TEXT("bodycam %d (blend %.2f%s) on a %s, speed %.0f: lens %.2f ahead and %.2f above the centre of the ant, %.2f from its place on the head, arm lag %s, near plane %.2f, inside: %s, nearest piece %.2f uu"),
		bBodycam ? 1 : 0, BodycamAlpha, AntBodycamOld() ? TEXT(", -AntBodycamOld") : TEXT(""), !M || !M->IsCrawling() ? TEXT("FALL") : (N.Z > 0.7f ? TEXT("FLOOR") : (N.Z < -0.7f ? TEXT("CEILING") : TEXT("WALL"))),
		(float)GetVelocity().Size(), (float)FVector::DotProduct(Rel, VisHeading), (float)FVector::DotProduct(Rel, VisNormal), (float)FVector::Dist(Cam, C + BodycamLens()),
		SpringArm && SpringArm->bEnableCameraLag ? TEXT("ON") : TEXT("off"), GNearClippingPlane, Inside.IsEmpty() ? TEXT("nothing") : *Inside, Nearest);
}

void AAntCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bBodycam) { SetBodycamNear(false); }   // (the near plane is this machine's, not this ant's: it goes back with the ant)
	Super::EndPlay(Reason);
}

void AAntCharacter::ToggleBodycam()
{
	bBodycam = !bBodycam;
	ApplyCameraLook();
	if (AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()))
	{
		PC->ClientToast(bBodycam ? TEXT("BODYCAM: камера на голове муравья (V — обратно)") : TEXT("Камера от третьего лица (V — bodycam)"));
	}
}

void AAntCharacter::ApplyCameraLook()
{
	if (!Camera || !IsLocallyControlled())
	{
		return;
	}
	// A cheap action-camera look: lens fringe, grain, vignette, motion blur, punchy contrast.
	FPostProcessSettings& P = Camera->PostProcessSettings;
	P.bOverride_VignetteIntensity = true;      P.VignetteIntensity = bBodycam ? 0.38f : 0.32f;   // (v15.7: the bodycam is a clean lens now)
	// The lens fringe (red/cyan edges) belongs to the bodycam only: in the normal view it read as a rendering defect.
	P.bOverride_SceneFringeIntensity = true;   P.SceneFringeIntensity = bBodycam ? 0.25f : 0.f;
	P.bOverride_FilmGrainIntensity = true;     P.FilmGrainIntensity = 0.05f;
	P.bOverride_MotionBlurAmount = true;       P.MotionBlurAmount = bBodycam ? 0.18f : 0.3f;
	P.bOverride_BloomIntensity = true;         P.BloomIntensity = 1.1f;
	P.bOverride_ColorSaturation = true;        P.ColorSaturation = FVector4(1.f, 1.f, 1.f, 1.05f);
	P.bOverride_ColorContrast = true;          P.ColorContrast = FVector4(1.f, 1.f, 1.f, bBodycam ? 1.15f : 1.05f);
	if (AntLook::Real())
	{
		// (v15.13: the picture is graded for everybody in one place: AntLook.cpp)
		P.bOverride_VignetteIntensity = P.bOverride_SceneFringeIntensity = P.bOverride_FilmGrainIntensity = P.bOverride_MotionBlurAmount = false;
		P.bOverride_BloomIntensity = P.bOverride_ColorSaturation = P.bOverride_ColorContrast = false;
	}
	// Miniature feel: a macro lens. The focus follows what you aim at (UpdateVisuals), only what lies far BEHIND it
	// goes soft, and the foreground blur is switched off - so the ant, its cargo and the aim point are never blurred.
	// -AntNoDOF turns it off.
	static const bool bNoDof = FParse::Param(FCommandLine::Get(), TEXT("AntNoDOF"));
	bMiniDof = !bNoDof && !bBodycam;   // (v15.7: from the head everything is sharp)
	P.bOverride_DepthOfFieldFocalDistance = true;  P.DepthOfFieldFocalDistance = bMiniDof ? FocusDist : 0.f;
	P.bOverride_DepthOfFieldFstop = true;          P.DepthOfFieldFstop = 1.2f;
	P.bOverride_DepthOfFieldSensorWidth = true;    P.DepthOfFieldSensorWidth = 120.f;
	P.bOverride_DepthOfFieldMinFstop = true;       P.DepthOfFieldMinFstop = 1.2f;
	if (bMiniDof)
	{
		// Global and harmless for the other cameras (the Human, the fly, the spider have no focal distance = no DOF).
		if (IConsoleVariable* Fg = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DOF.Kernel.MaxForegroundRadius")))
		{
			Fg->Set(0.0005f, ECVF_SetByConsole);
		}
		if (IConsoleVariable* Bg = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DOF.Kernel.MaxBackgroundRadius")))
		{
			Bg->Set(0.0035f, ECVF_SetByConsole);
		}
	}
	Camera->PostProcessBlendWeight = 1.f;
	Camera->SetFieldOfView(bBodycam ? 104.f : 95.f);
	SetBodycamNear(bBodycam);   // KAN-44: the lens sits a hair above the head; the project's 2 uu near plane cut the head and the wall in front open
	// Fisheye-ish lens for the bodycam.
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ConsoleCommand(bBodycam ? TEXT("r.Upscale.Panini.D 0.3") : TEXT("r.Upscale.Panini.D 0"), false);
	}
}

FVector AAntCharacter::AimPoint() const
{
	FVector CamLoc;
	FRotator CamRot;
	if (!Controller)
	{
		return GetActorLocation();
	}
	Controller->GetPlayerViewPoint(CamLoc, CamRot);
	FHitResult Hit;
	FCollisionQueryParams P(SCENE_QUERY_STAT(AntCmdAim), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, CamLoc + CamRot.Vector() * 20000.f, ECC_Visibility, P))
	{
		return Hit.ImpactPoint;
	}
	return CamLoc + CamRot.Vector() * 3000.f;
}

void AAntCharacter::CmdArmy() { ServerCommand(0, GetActorLocation()); }
void AAntCharacter::CmdArmyTarget() { ServerCommand(1, AimPoint()); }
void AAntCharacter::CmdFollow() { ServerCommand(2, GetActorLocation()); }
void AAntCharacter::CmdAttack() { ServerCommand(3, AimPoint()); }
void AAntCharacter::CmdFree() { ServerCommand(4, GetActorLocation()); }

void AAntCharacter::ServerCommand_Implementation(uint8 Cmd, FVector_NetQuantize Point)
{
	if (bDead || Creature != 0 || Team > 1)
	{
		return;
	}
	if (AntSquad::HandleCommand(this, Cmd, Point))
	{
		return;   // a raid: F / R / Z / X / C command the squad (AntSquad.cpp)
	}
	AAntArmy* Army = AAntArmy::FindFor(this);
	if (Cmd == 0)
	{
		if (Army)
		{
			Army->Disband();
			Toast(TEXT("Армия возвращается в муравейник"));
			return;
		}
		// Take workers out of the nest.
		int32 Avail = 0;
		AAntSwarm* Swarm = AAntSwarm::Get(GetWorld());
		AAntGameState* GS = GetWorld()->GetGameState<AAntGameState>();
		const bool bWar = GS && GS->bWarMode;
		if (bWar) { Avail = GS->WarPool(Team); }
		else if (Team == 0 && Swarm) { Avail = Swarm->Idle; }
		else if (GS) { Avail = GS->RivalWorkers; }
		const int32 N = bWar ? FMath::Min(Avail, 48) : FMath::Min(Avail, FMath::Clamp(Avail / 2, 150, 4000));
		if (N < (bWar ? 8 : 30))
		{
			Toast(bWar ? TEXT("Резерв армии пуст — держите территории и кассы, придёт подкрепление")
				: TEXT("В муравейнике почти нет свободных рабочих — тащите еду, они вылупятся"));
			return;
		}
		if (bWar)
		{
			if (AAntKitchenGameMode* WGM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>()) { WGM->AddPool(Team, -N); }
		}
		else if (Team == 0 && Swarm) { Swarm->Idle -= N; } else if (GS) { GS->RivalWorkers -= N; }
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Start = AKitchenBuilder::NestLocation(Team) + FVector(0.f, 0.f, 10.f);
		AAntArmy* A = GetWorld()->SpawnActorDeferred<AAntArmy>(AAntArmy::StaticClass(), FTransform(Start), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (A)
		{
			A->Team = Team;
			A->Count = N;
			A->Commander = this;
			A->Mode = EArmyMode::Follow;
			A->FinishSpawning(FTransform(Start));
		}
		Toast(FString::Printf(TEXT("АРМИЯ: %d муравьёв вышли из муравейника за тобой! R — в атаку на прицел"), N));
		AntSfx::Everyone(this, AntSfx::ArmyCharge, GetActorLocation(), 1.f);
		return;
	}
	if (Cmd == 1)
	{
		if (!Army)
		{
			Toast(TEXT("Нет армии — нажми F"));
			return;
		}
		if (FVector::Dist(Point, GetActorLocation()) < 350.f)
		{
			Army->Mode = EArmyMode::Follow;
			Toast(TEXT("Армия: за мной!"));
		}
		else
		{
			Army->Mode = EArmyMode::Attack;
			Army->Target = Point;
			Toast(TEXT("Армия: В АТАКУ!"));
			AntSfx::Everyone(this, AntSfx::ArmyCharge, GetActorLocation(), 1.1f);
		}
		return;
	}
	// Orders for the bots of my colony.
	int32 N = 0;
	for (TActorIterator<AAntBotController> It(GetWorld()); It; ++It)
	{
		AAntCharacter* B = Cast<AAntCharacter>(It->GetPawn());
		if (B && B->Team == Team && B->Creature == 0)
		{
			It->SetOrder(Cmd == 2 ? 1 : Cmd == 3 ? 2 : 0, this, Point);
			++N;
		}
	}
	Toast(Cmd == 2 ? FString::Printf(TEXT("Отряд (%d): за мной!"), N) : Cmd == 3 ? FString::Printf(TEXT("Отряд (%d): атакуем точку!"), N) : TEXT("Отряд: свободная охота за едой"));
}

void AAntCharacter::DevInteract()
{
	ServerInteract_Implementation();
}

void AAntCharacter::DevCommand(uint8 Cmd, const FVector& Point)
{
	ServerCommand_Implementation(Cmd, Point);
}

bool AAntCharacter::GrabLoot(AKitchenLoot* Loot)
{
	if (!HasAuthority() || !Loot || bDead || Loot->bIsGear || GetStrength() <= 0.f)
	{
		return false;
	}
	if (Carrying && Carrying != Loot)
	{
		LetGo();
	}
	FString Why;
	if (!Loot->TryGrab(this, Why))
	{
		if (!Why.IsEmpty()) { Toast(Why); }
		return false;
	}
	const float Ratio = Loot->CarryRatio();
	if (Loot->CarryTeam() != Team)
	{
		Toast(FString::Printf(TEXT("Перетягивание! Чужие держат «%s»"), *Loot->LootName));
	}
	else if (Ratio >= 1.f)
	{
		Toast(FString::Printf(TEXT("Тащим «%s» (+%d) в муравейник!"), *Loot->LootName, Loot->Value));
	}
	else if (Ratio >= 0.5f)
	{
		Toast(FString::Printf(TEXT("«%s» тяжёлый: волочём медленно. Позови помощь!"), *Loot->LootName));
	}
	else
	{
		Toast(FString::Printf(TEXT("«%s» не сдвинуть! Нужно ещё %d муравья"), *Loot->LootName,
			FMath::Max(1, Loot->AntsNeeded(GetStrength()) - Loot->NumCarriers())));
	}
	return true;
}

void AAntCharacter::LetGo()
{
	if (HasAuthority() && Carrying)
	{
		AKitchenLoot* L = Carrying;
		Carrying = nullptr;
		L->Release(this);
		OnRep_Carry();
	}
}

void AAntCharacter::SetCarrying(AKitchenLoot* Loot)
{
	Carrying = Loot;
	if (Loot && bSprinting)
	{
		bSprinting = false;
	}
	OnRep_Carry();
}

void AAntCharacter::DropEverything()
{
	LetGo();
}

// ---------------------------------------------------------------------------------------------
// Damage and death
// ---------------------------------------------------------------------------------------------

float AAntCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead || IsInNest())
	{
		return 0.f;   // the own nest is a safe zone
	}
	if (const AAntCharacter* By = EventInstigator ? Cast<AAntCharacter>(EventInstigator->GetPawn()) : nullptr)
	{
		if (By != this && !IsEnemy(By))
		{
			return 0.f;   // no friendly fire
		}
	}
	if ((AdminFlags & 1) || (AntFilm::NoHarm() && !(EventInstigator && Cast<AAntCharacter>(EventInstigator->GetPawn()))))
	{
		// Filming mode, "no attacks": the blow plays (the body flinches) but nothing in the house harms an ant.
		const FVector From = DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation() + FVector(VisNormal);
		NoteBodyAct(AntAct::Flinch, GetActorLocation() - From, FMath::Min(1.f, DamageAmount / 40.f));
		return 0.f;
	}
	if (AntFighter::VetDodge(this, DamageCauser, DamageAmount))
	{
		return 0.f;   // «ветеран тапка», «счастливчик» (AntFighter.h)
	}
	DamageAmount *= AntFighter::Mul(this, AntStat::DamageTaken);   // perks and the «Черепаха» doctrine
	DamageAmount *= AntDifficulty::DamageMul(this, DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr));   // residents' blows (KAN-30)
	const float Actual = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Actual <= 0.f)
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - Actual);
	LastDamageTime = GetWorld()->GetTimeSeconds();
	if (Actual >= 4.f && Health > 0.f)
	{
		// a blow the body shows: it is pushed away from whatever hit it (AntBody.cpp)
		const FVector From = DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation() + FVector(VisNormal);
		NoteBodyAct(AntAct::Flinch, GetActorLocation() - From, Actual / 40.f);
	}
	if (Health <= 0.f)
	{
		Die(EventInstigator, DamageCauser);
	}
	return Actual;
}

void AAntCharacter::Die(AController* Killer, AActor* Causer)
{
	if (bDead)
	{
		return;
	}
	if (AdminFlags & 1)
	{
		// Admin "no harm": squashed, licked, drowned or fallen out of the world - it lives on.
		Health = MaxHealth;
		DeathKind = 0;
		if (GetActorLocation().Z < -800.f) { ApplyTeleport(AKitchenBuilder::NestLocation(Team) + FVector(300.f, 0.f, 60.f)); }
		UE_LOG(LogTemp, Display, TEXT("ANTADMIN god: %s would have died (by %s), kept alive"), *GetDisplayName(), Causer ? *Causer->GetName() : TEXT("-"));
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("ANTDEATH %s (team %d, creature %d) died at %s, by %s / %s, kind %d"), *GetDisplayName(), (int32)Team, (int32)Creature,
		*GetActorLocation().ToCompactString(), Causer ? *Causer->GetName() : TEXT("-"), Killer ? *Killer->GetName() : TEXT("-"), (int32)DeathKind);
	DropEverything();
	Pulling = nullptr;
	if (HoldingAnt) { ReleaseAnt(false); }
	if (HeldBy && IsValid(HeldBy)) { HeldBy->ReleaseAnt(false); }
	if (Chain) { Chain->Leave(this); }
	if (NpcHold) { NpcHold = nullptr; OnRep_Link(); }
	if (bLayingTrail)
	{
		CancelTrail(TEXT("Ты погиб — тропа оборвалась"));
	}
	if (DeathKind != 2)
	{
		const AHumanCharacter* Human = Cast<AHumanCharacter>(Causer);
		const bool bCrushed = (Human && !Human->bSpraying) || Cast<ACritter>(Causer) != nullptr;
		DeathKind = bCrushed ? 1 : 0;
		if (bCrushed)
		{
			if (AAntPlayerState* SquashPS = GetPlayerState<AAntPlayerState>())
			{
				SquashPS->Squashed++;
			}
			if (Human && Creature == 0)
			{
				// The pancake sticks to the slipper that made it.
				StuckTo = const_cast<AHumanCharacter*>(Human);
				StuckLeg = Human->GetLastStompLeg();
				StuckUntil = GetWorld()->GetTimeSeconds() + 7.f;
				UE_LOG(LogTemp, Display, TEXT("ANTPANCAKE %s is stuck to the slipper (leg %d)"), *GetDisplayName(), (int32)StuckLeg);
			}
		}
		const FVector Away = Causer ? GetActorLocation() - Causer->GetActorLocation() : FVector(VisNormal);
		DeathDir = Away.GetSafeNormal(UE_SMALL_NUMBER, FVector(VisNormal));
	}
	AntBodyRules::ClassifyDeath(this, Killer, Causer);   // which ragdoll: flung, curled up, eaten... (AntBody.cpp)
	GrippedBy = nullptr;
	bDead = true;
	BurnTime = 0.f;
	AntSfx::Everyone(this, AntSfx::Squish, GetActorLocation(), FMath::FRandRange(0.85f, 1.15f));
	OnRep_Dead();

	if (AAntPlayerState* PS = GetPlayerState<AAntPlayerState>())
	{
		PS->Deaths++;
	}
	if (AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>())
	{
		GM->OnAntKilled(this, Killer, Causer);
	}
}

// ---------------------------------------------------------------------------------------------
// Misc
// ---------------------------------------------------------------------------------------------

bool AAntCharacter::IsInNest() const
{
	if (Team >= 2)
	{
		return false;   // monsters have no safe place
	}
	if (Team == 1 && AAntRaid::HillOpen())
	{
		return false;   // a raid: while the stolen cake is in their hill, the hill is no safe place (AntRaid.cpp)
	}
	const FVector L = GetActorLocation();
	// (level v2: the fire ants' nest is a mound 427 high in the yard: standing on it is being home)
	return FVector::Dist2D(L, AKitchenBuilder::NestLocation(Team)) < AKitchenBuilder::NestRadius(Team) && L.Z < ((Team == 1 && KitchenArt::Enabled()) ? 700.f : 400.f);
}

FVector AAntCharacter::GetMuzzleLocation() const
{
	FVector Aim = GetActorForwardVector();
	if (Controller)
	{
		Aim = Controller->GetControlRotation().Vector();
	}
	return GetActorLocation() + VisNormal * 7.f + Aim * 26.f;
}

FVector AAntCharacter::GetGroundLocation() const
{
	const FVector Start = GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AntGround), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start - FVector(0.f, 0.f, 6000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return Hit.ImpactPoint + FVector(0.f, 0.f, 35.f);
	}
	return Start;
}

FString AAntCharacter::GetDisplayName() const
{
	if (const APlayerState* PS = GetPlayerState())
	{
		return PS->GetPlayerName();
	}
	if (!VetName.IsEmpty())
	{
		return VetName;   // a squad veteran (AntFighter.h)
	}
	return Creature == 1 ? TEXT("Муха") : Creature == 2 ? TEXT("Паук") : TEXT("Муравей");
}

void AAntCharacter::HurtBy(float Damage, const FString& Hazard)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	LastHazard = Hazard;
	LastHazardTime = GetWorld()->GetTimeSeconds();
	UGameplayStatics::ApplyDamage(this, Damage, nullptr, nullptr, UDamageType::StaticClass());
}

void AAntCharacter::Toast(const FString& Msg) const
{
	if (AAntPlayerController* PC = Cast<AAntPlayerController>(GetController()))
	{
		PC->ClientToast(Msg);
	}
}

void AAntCharacter::UpdateSpeed()
{
	UAntMovementComponent* M = GetAntMovement();
	if (!M)
	{
		return;
	}
	// Carrying: the heavier the load for the ants holding it, the slower everyone goes.
	float Load = 1.f;
	bool bHeavy = false, bVeryHeavy = false;
	if (Carrying)
	{
		const float R = Carrying->CarryRatio();
		if (Carrying->CarryTeam() != Team) { Load = 0.08f; bVeryHeavy = true; }   // losing a tug of war
		else if (R >= 1.f) { Load = FMath::Clamp(0.5f + 0.25f * (R - 1.f), 0.5f, 0.9f); }
		else if (R >= 0.5f) { Load = FMath::Max(0.05f, 0.43f * (R - 0.5f) / 0.5f); bVeryHeavy = true; }
		else { Load = 0.02f; bVeryHeavy = true; }
		bHeavy = R < 1.4f;
		Load = AntCarry::SpeedMul(this, Load);   // surplus strength is speed; strain and the rhythm (AntCarry.h)
	}
	if (HoldingAnt)
	{
		Load *= 0.6f;   // a friend in the mandibles
	}
	const float ClassSpeed = GetClassDef().Speed * SpeedScale;
	M->MaxWalkSpeed = (bSprinting && !Carrying ? 760.f : 480.f) * SpeedK * Load * ClassSpeed;

	float Mult = 1.f - 0.1f * NumLostLegs();   // every torn-off leg costs speed
	if (!Carrying && Team == 0 && Creature == 0 && AntCard::Has(this, AntCard::Legs)) { Mult *= 1.15f; }
	Mult *= AntSnowball::SpeedMul(this);
	Mult *= AntFighter::SpeedMul(this);   // perks, a veteran's quirks, the squad's doctrine (AntFighter.h)
	if (HasStatus(AntStatus::Sticky)) { Mult *= 0.35f; }
	if (HasStatus(AntStatus::Wet)) { Mult *= 0.7f; }
	if (Temperature < 8.f)
	{
		Mult *= FMath::Lerp(1.f, 0.45f, FMath::Clamp((8.f - Temperature) / 13.f, 0.f, 1.f));
	}
	if (IsFrozen()) { Mult *= 0.5f; }
	if (HasStatus(AntStatus::Webbed)) { Mult *= 0.08f; }
	if (HasStatus(AntStatus::Staggered)) { Mult *= 0.45f; }
	Mult *= FMath::Max(0.1f, AdminSpeed);   // admin mode: x1..x10 (AntAdmin.h)
	if (AdminFlags & 4) { Mult = FMath::Max(0.1f, AdminSpeed); }   // flying: nothing slows it
	M->SpeedMultiplier = Mult;
	M->bNoJump = HasStatus(AntStatus::Sticky) || IsFrozen() || Carrying != nullptr || HoldingAnt != nullptr || HasStatus(AntStatus::Webbed);
	M->bNoClimb = IsFrozen() || bVeryHeavy;
	M->bHeavyLoad = bHeavy;
}

// ---------------------------------------------------------------------------------------------
// Visuals: body aligned to the surface, procedural legs, antennae
// ---------------------------------------------------------------------------------------------

FVector AAntCharacter::EstimateSurfaceNormal() const
{
	// Remote ants: find the closest surface around the body.
	static const FVector Dirs[6] = { -FVector::UpVector, FVector::UpVector, FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector };
	const FVector Me = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AntVisNormal), false, this);
	float Best = BodyRadius + 22.f * AntShrink;
	FVector N = FVector::UpVector;
	bool bAny = false;
	for (const FVector& D : Dirs)
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Me, Me + D * (BodyRadius + 22.f * AntShrink), UAntMovementComponent::SurfaceObjects(), Params))
		{
			const float Dist = Hit.Distance - (FVector::DotProduct(D, -VisNormal) > 0.7f ? 4.f : 0.f);   // prefer the current surface
			if (Dist < Best)
			{
				Best = Dist;
				N = Hit.ImpactNormal;
				bAny = true;
			}
		}
	}
	return bAny ? N : FVector::UpVector;
}

void AAntCharacter::UpdateVisuals(float DeltaSeconds)
{
	if (GetNetMode() == NM_DedicatedServer || bDead || (Legs.Num() == 0 && !Rig))
	{
		return;
	}
	AnimTime += DeltaSeconds;

	// Skip the expensive part for ants far away from the local camera.
	bool bNear = true;
	if (const APlayerController* LPC = GetWorld()->GetFirstPlayerController())
	{
		if (LPC->PlayerCameraManager)
		{
			bNear = FVector::DistSquared(LPC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) < FMath::Square(9000.f);
		}
	}

	// --- Surface normal ---
	FVector TargetN = FVector::UpVector;
	const bool bCrawling = IsCrawling();
	if (bCrawling)
	{
		TargetN = IsLocallyControlled() ? GetAntMovement()->GetSurfaceNormal() : EstimateSurfaceNormal();
	}
	VisNormal = FMath::VInterpNormalRotationTo(VisNormal, TargetN, DeltaSeconds, 720.f).GetSafeNormal();
	if (VisNormal.IsNearlyZero())
	{
		VisNormal = FVector::UpVector;
	}

	// --- Heading: where we walk, or where we aim when standing/shooting ---
	const FVector VelP = FVector::VectorPlaneProject(GetVelocity(), VisNormal);
	FVector AimDir = GetActorForwardVector();
	if (Controller)
	{
		AimDir = Controller->GetControlRotation().Vector();
	}
	FVector Desired;
	if (VelP.SizeSquared() > FMath::Square(60.f) && !bWantsFire)
	{
		Desired = VelP.GetSafeNormal();
		// The jointed body walks backwards: backing away from where it looks, it does not turn its back (a sprint still turns round).
		if (Rig && !bSprinting && FVector::DotProduct(Desired, FVector::VectorPlaneProject(AimDir, VisNormal).GetSafeNormal()) < -0.5f)
		{
			Desired = -Desired;
		}
	}
	else
	{
		Desired = FVector::VectorPlaneProject(AimDir, VisNormal);
		if (Desired.SizeSquared() < 0.04f)
		{
			Desired = FVector::VectorPlaneProject(FVector::UpVector, VisNormal);
		}
		Desired = Desired.GetSafeNormal();
		if (Desired.IsNearlyZero())
		{
			Desired = VisHeading;
		}
	}
	AntCarry::Heading(this, VisNormal, Desired);   // a carrier faces its grip: backs up dragging, sidesteps along a big load
	VisHeading = FVector::VectorPlaneProject(FMath::VInterpNormalRotationTo(VisHeading, Desired, DeltaSeconds, 540.f), VisNormal).GetSafeNormal();
	if (VisHeading.IsNearlyZero())
	{
		VisHeading = FVector::VectorPlaneProject(FVector::ForwardVector, VisNormal).GetSafeNormal();
		if (VisHeading.IsNearlyZero())
		{
			VisHeading = FVector::RightVector;
		}
	}

	const float Speed = (float)GetVelocity().Size();
	const float Bob = bCrawling ? FMath::Sin(AnimTime * 22.f) * FMath::Min(1.f, Speed / 500.f) * 1.5f : 0.f;
	VisualRoot->SetWorldLocationAndRotation(GetActorLocation() - VisNormal * (2.f - Bob) * AntScale, FRotationMatrix::MakeFromZX(VisNormal, VisHeading).ToQuat());
	if (IsAttached())
	{
		// Held in someone's jaws / gripping the next ant of the chain.
		VisNormal = AttachedUp;
		VisHeading = AttachedAlong;
		VisualRoot->SetWorldLocationAndRotation(GetActorLocation(), FRotationMatrix::MakeFromXZ(AttachedAlong, AttachedUp).ToQuat());
	}

	// A puff of dust when it lands from a jump or a fall; rings on the water while it wades.
	{
		const UCharacterMovementComponent* Move = GetCharacterMovement();
		const bool bAir = Move && Move->IsFalling() && !IsAttached();
		if (bAir)
		{
			AirTime += DeltaSeconds;
		}
		else
		{
			if (AirTime > 0.2f && bNear)
			{
				AntFx::LandDust(this, GetActorLocation() - VisNormal * GetSimpleCollisionHalfHeight() * 0.9f, VisNormal, 95.f * VisScale());
			}
			AirTime = 0.f;
		}
		if (bNear && !bAir && HasStatus(AntStatus::Wet) && Speed > 40.f)
		{
			WadeFx += DeltaSeconds;
			if (WadeFx > 0.3f)
			{
				WadeFx = 0.f;
				AntFx::Ripple(this, GetActorLocation() - VisNormal * GetSimpleCollisionHalfHeight() * 0.9f, 80.f * VisScale());
			}
		}
	}

	if (WebShell)
	{
		WebShell->SetVisibility(HasStatus(AntStatus::Webbed));
	}
	// On fire: flickering flames.
	if (FlameShell)
	{
		const bool bFire = IsBurning();
		FlameShell->SetVisibility(bFire);
		FlameLight->SetVisibility(bFire);
		if (bFire)
		{
			const float F = 0.8f + 0.25f * FMath::Sin(AnimTime * 31.f) + 0.15f * FMath::Sin(AnimTime * 17.f);
			FlameShell->SetRelativeScale3D(FVector(0.7f * F, 0.55f * F, 0.75f * F + 0.1f * FMath::Sin(AnimTime * 40.f)));
			FlameLight->SetIntensity(4.f * F);
		}
	}

	if (FrostShell)
	{
		FrostShell->SetVisibility(IsFrozen());
	}

	// Camera pivot sits "above" the ant relative to the surface it crawls on, so it never digs into a ceiling.
	if (IsLocallyControlled())
	{
		SpringArm->SocketOffset = FVector::ZeroVector;
		// Bodycam: the lens on the ant's head, shaky and wide. Normal: close third person.
		// KAN-44: the lens used to fall into the body. The causes, all of them here: the arm's position lag (18/s) left it v/18
		// behind the ant - 16 uu at a run and 25 at a sprint, with a body 15 uu long; the offset was eased (8/s), so in a turn and
		// over an edge onto a wall it trailed the head; it was a constant in world units and not the head (which nods, turns and
		// grows with the caste); and it stood 5.6 uu from the centre of a 4.1 uu collision ball behind a 2 uu near plane, so a wall
		// the ant faced was cut open. Now the lens is rigid on the head piece, nothing about it lags, and a wall pushes it back in.
		BodycamAlpha = FMath::FInterpConstantTo(BodycamAlpha, bBodycam ? 1.f : 0.f, DeltaSeconds, 5.f);
		const FVector Third = VisNormal * 30.f * AntShrink;
		if (AntBodycamOld())
		{
			const FVector Head = (VisNormal * 14.f + VisHeading * 16.f) * AntShrink;
			SpringArm->TargetOffset = FMath::VInterpTo(SpringArm->TargetOffset, bBodycam ? Head * 0.8f : Third, DeltaSeconds, 8.f);
		}
		else if (BodycamAlpha <= 0.f)
		{
			SpringArm->bEnableCameraLag = true;
			SpringArm->TargetOffset = FMath::VInterpTo(SpringArm->TargetOffset, Third, DeltaSeconds, 8.f);
		}
		else
		{
			SpringArm->bEnableCameraLag = false;
			// v15.7: the lens rides on the head but does not nod with every step: its place in the ant's own frame is eased, and a wall
			// still pushes it back at once.
			const FVector Raw = BodycamLens();
			const FVector Side = FVector::CrossProduct(VisNormal, VisHeading);
			const FVector Loc(FVector::DotProduct(Raw, VisHeading), FVector::DotProduct(Raw, Side), FVector::DotProduct(Raw, VisNormal));
			LensLocal = (LensLocal.IsZero() || Loc.SizeSquared() < LensLocal.SizeSquared() * 0.72f) ? Loc : FMath::VInterpTo(LensLocal, Loc, DeltaSeconds, 7.f);
			SpringArm->TargetOffset = FMath::Lerp(Third, VisHeading * LensLocal.X + Side * LensLocal.Y + VisNormal * LensLocal.Z, FMath::SmoothStep(0.f, 1.f, BodycamAlpha));
		}
		const float WantLen = bBodycam ? 0.f : (VisNormal.Z < 0.6f ? 175.f : 125.f) * AntShrink;
		SpringArm->TargetArmLength = FMath::FInterpTo(SpringArm->TargetArmLength, WantLen, DeltaSeconds, bBodycam ? 12.f : 4.f);
		if (bBodycam && SpringArm->TargetArmLength < 0.5f && !AntBodycamOld()) { SpringArm->TargetArmLength = 0.f; }
		if (BodycamLogEvery > 0.f && GetWorld()->GetTimeSeconds() >= BodycamLogAt)
		{
			BodycamLogAt = GetWorld()->GetTimeSeconds() + BodycamLogEvery;
			UE_LOG(LogTemp, Display, TEXT("ANTCAM %s"), *DescribeBodycam());
		}
		// The lens: focused on whatever is under the crosshair, never nearer than MinFocus. Everything in front of the
		// focal plane stays sharp (no foreground blur), so looking at something close just softens the far room.
		if (bMiniDof && Controller)
		{
			FVector CamLoc;
			FRotator CamRot;
			Controller->GetPlayerViewPoint(CamLoc, CamRot);
			FCollisionQueryParams FocusParams(SCENE_QUERY_STAT(AntFocus), false, this);
			if (Carrying) { FocusParams.AddIgnoredActor(Carrying); }
			const float MinFocus = 600.f, MaxFocus = 8000.f;
			float Want = MaxFocus;
			FHitResult FocusHit;
			if (GetWorld()->LineTraceSingleByChannel(FocusHit, CamLoc, CamLoc + CamRot.Vector() * MaxFocus, ECC_Visibility, FocusParams))
			{
				Want = FocusHit.Distance;
			}
			Want = FMath::Clamp(Want, MinFocus, MaxFocus);
			// Pull focus away fast (the new target must be sharp at once), let it come back gently.
			FocusDist = FMath::FInterpTo(FocusDist, Want, DeltaSeconds, Want > FocusDist ? 14.f : 5.f);
			Camera->PostProcessSettings.DepthOfFieldFocalDistance = FocusDist;
		}
		// Handheld feel: footsteps, breathing, and trauma from hits / stomps.
		if (LastHealthSeen >= 0.f && Health < LastHealthSeen - 0.5f)
		{
			AddTrauma(FMath::Clamp((LastHealthSeen - Health) / 40.f, 0.15f, 0.8f));
		}
		LastHealthSeen = Health;
		Trauma = FMath::Max(0.f, Trauma - DeltaSeconds * 1.4f);
		const float CamSh = Trauma * Trauma * (bBodycam ? 0.4f : 0.6f);
		const float CamWalk = (Creature == 1 && !IsCrawling()) ? 0.f : FMath::Min(1.f, Speed / (400.f * SpeedK)) * (bBodycam ? 0.16f : 0.2f);   // (v15.7: calmer; a flying fly does not step)
		const float CamT = AnimTime;
		const FRotator Shake(
			CamSh * 9.f * FMath::PerlinNoise1D(CamT * 23.f) + CamWalk * 1.6f * FMath::Sin(CamT * 21.f) + (bBodycam ? 0.08f * FMath::Sin(CamT * 1.3f) : 0.f),
			CamSh * 9.f * FMath::PerlinNoise1D(CamT * 23.f + 40.f) + CamWalk * 0.8f * FMath::Sin(CamT * 10.5f),
			CamSh * 12.f * FMath::PerlinNoise1D(CamT * 23.f + 80.f) + CamWalk * 1.2f * FMath::Sin(CamT * 10.5f + 1.f));
		Camera->SetRelativeRotation(Shake);
	}

	// Antennae sway, faster when moving.
	for (int32 i = 0; i < AntennaPivots.Num(); ++i)
	{
		const float s = (i == 0) ? -1.f : 1.f;
		const float Ph = AnimTime * (3.f + Speed / 150.f) + i * 1.7f;
		AntennaPivots[i]->SetRelativeRotation(FRotator(40.f + FMath::Sin(Ph) * 10.f, 25.f * s + FMath::Sin(Ph * 0.7f) * 12.f, 0.f));
	}

	if (bNear)
	{
		// Footsteps only for ants close to the listener.
		FootstepVolume = 0.f;
		if (const APlayerController* LPC = GetWorld()->GetFirstPlayerController(); LPC && LPC->PlayerCameraManager)
		{
			const float D = (float)FVector::Dist(LPC->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
			FootstepVolume = IsLocallyControlled() ? 0.3f : FMath::Clamp(1.f - D / 600.f, 0.f, 1.f) * 0.15f;
		}
		if (!Rig)
		{
			UpdateLegs(DeltaSeconds, VisNormal);
		}
	}
	if (Rig)
	{
		Rig->Update(DeltaSeconds, bNear);   // the jointed body: gait, body dynamics, reactions (far ants update less often)
	}
}

namespace
{
	void PlaceSegment(UStaticMeshComponent* C, const FVector& A, const FVector& B, float Thickness)
	{
		if (!C)
		{
			return;
		}
		const FVector D = B - A;
		const float Len = FMath::Max(1.f, (float)D.Size());
		C->SetWorldLocationAndRotation((A + B) * 0.5f, FRotationMatrix::MakeFromZ(D).ToQuat());
		C->SetWorldScale3D(FVector(Thickness / 100.f, Thickness / 100.f, Len / 100.f));
	}
}

void AAntCharacter::UpdateLegs(float Dt, const FVector& N)
{
	const FTransform BodyTM = VisualRoot->GetComponentTransform();
	const bool bGrounded = IsCrawling();
	const FVector Vel = FVector::VectorPlaneProject(GetVelocity(), N);
	const float Speed = (float)Vel.Size();
	const float VS = VisScale();
	const float StepDur = FMath::Clamp(0.13f - Speed * 0.00009f, 0.05f, 0.13f);
	const float Threshold = (16.f + Speed * 0.03f) * VS;
	const float StepHeight = (9.f + Speed * 0.005f) * VS;
	const float L1 = 24.f * VS * LegLength;
	const float L2 = 32.f * VS * LegLength;

	bool GroupStepping[2] = { false, false };
	for (const FAntLeg& L : Legs)
	{
		if (L.T < 1.f) { GroupStepping[L.Group] = true; }
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AntFoot), false, this);

	for (int32 i = 0; i < Legs.Num(); ++i)
	{
		FAntLeg& L = Legs[i];
		const FVector RestW = BodyTM.TransformPosition(L.RestLocal);

		FVector Desired = RestW;
		bool bHit = false;
		if (bGrounded)
		{
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, RestW + N * 30.f * VS, RestW - N * 40.f * VS, UAntMovementComponent::SurfaceObjects(), Params))
			{
				Desired = Hit.ImpactPoint;
				bHit = true;
				FootSurface = Hit.GetComponent();
			}
		}

		if (!L.bInit)
		{
			L.Foot = Desired;
			L.T = 1.f;
			L.bInit = true;
		}

		if (!bGrounded || !bHit)
		{
			// Dangling in the air: legs pull in a little and wiggle.
			const FVector Tuck = BodyTM.TransformPosition(L.RestLocal * FVector(0.8f, 0.75f, 0.45f));
			const FVector Wiggle = N * FMath::Sin(AnimTime * 18.f + i) * 3.f * VS;
			L.Foot = FMath::VInterpTo(L.Foot, Tuck + Wiggle, Dt, 18.f);
			L.T = 1.f;
		}
		else if (L.T < 1.f)
		{
			L.T = FMath::Min(1.f, L.T + Dt / StepDur);
			L.Foot = FMath::Lerp(L.From, L.To, L.T) + N * FMath::Sin(L.T * PI) * StepHeight;
		}
		else
		{
			const float Dist = FVector::Dist(L.Foot, Desired);
			if (Dist > 140.f * VS)
			{
				L.Foot = Desired;   // teleported or fell far: snap
			}
			else if (Dist > Threshold && !GroupStepping[1 - L.Group])
			{
				L.From = L.Foot;
				L.To = Desired + Vel * StepDur * 0.6f;
				L.T = 0.f;
				if (!GroupStepping[L.Group] && FootstepVolume > 0.f)
				{
					// One tiny chitin tick per tripod step (louder for your own ant, pitch by size).
					// Each surface has its own tick: tile, wood, metal, fabric, soil, grass.
					AntSfx::Play(this, Creature == 2 ? AntSfx::SpiderStep : AntSfx::StepFor(FootSurface.Get(), L.To), L.To, FootstepVolume, FMath::Clamp(1.1f - VisScale() * 2.f, 0.8f, 1.3f));
				}
				GroupStepping[L.Group] = true;
			}
		}

		// Two-bone IK: knee bends up and outwards.
		const FVector Hip = BodyTM.TransformPosition(L.HipLocal);
		FVector ToFoot = L.Foot - Hip;
		float D = (float)ToFoot.Size();
		const FVector Dir = D > KINDA_SMALL_NUMBER ? ToFoot / D : -N;
		D = FMath::Clamp(D, 4.f * VS, L1 + L2 - 0.5f * VS);
		const FVector Side = BodyTM.TransformVectorNoScale(FVector(0.f, (float)L.Side, 0.f));
		FVector Pole = FVector::VectorPlaneProject(N + Side * 0.5f, Dir).GetSafeNormal();
		if (Pole.IsNearlyZero())
		{
			Pole = N;
		}
		const float A = (L1 * L1 - L2 * L2 + D * D) / (2.f * D);
		const float H = FMath::Sqrt(FMath::Max(0.f, L1 * L1 - A * A));
		const FVector Knee = Hip + Dir * A + Pole * H;
		const FVector FootDraw = Hip + Dir * FMath::Min((float)ToFoot.Size(), L1 + L2);

		if (bArtLegs)
		{
			const FVector KneeUp = FVector::VectorPlaneProject(N, Dir).GetSafeNormal();
			AntArt::PlaceAlong(LegFemurs[i], AntArt::Get(LegUpperArt), Hip, Knee, KneeUp.IsNearlyZero() ? N : KneeUp, 7.5f * VS * LegThickness, ArtFlipFemur, false);
			AntArt::PlaceAlong(LegTibias[i], AntArt::Get(LegLowerArt), Knee, FootDraw, KneeUp.IsNearlyZero() ? N : KneeUp, 5.5f * VS * LegThickness, ArtFlipTibia, false);
			if (LegCoxas.IsValidIndex(i) && LegCoxas[i])
			{
				const FVector CoxaDir = (Knee - Hip).GetSafeNormal();
				AntArt::PlaceAlong(LegCoxas[i], AntArt::Get(TEXT("SM_Ant_Coxa")), Hip - CoxaDir * 3.f * VS, Hip + CoxaDir * 6.f * VS, N, 8.f * VS, false, false);
			}
		}
		else
		{
			PlaceSegment(LegFemurs[i], Hip, Knee, 7.f * VS * LegThickness);
			PlaceSegment(LegTibias[i], Knee, FootDraw, 5.f * VS * LegThickness);
			if (LegKnees[i])
			{
				LegKnees[i]->SetWorldLocation(Knee);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Holding each other: carry a friend, a fly lifting an ant, living chains and bridges
// ---------------------------------------------------------------------------------------------

float AAntCharacter::AntWeight() const
{
	const float B = GetClassDef().BodyScale;
	return 6.f * B * B * B;
}

bool AAntCharacter::CanSwitchTeam() const
{
	return Creature == 0 && (bDead || IsInNest());
}

AAntCharacter* AAntCharacter::FindGrabbableAlly(float Radius) const
{
	AAntCharacter* Best = nullptr;
	float BestD = Radius;
	for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
	{
		AAntCharacter* O = *It;
		if (!O || O == this || O->bDead || O->Creature != 0 || O->Team != Team || O->IsAttached() || O->HoldingAnt)
		{
			continue;
		}
		const float D = (float)FVector::Dist(O->GetActorLocation(), GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = O;
		}
	}
	return Best;
}

bool AAntCharacter::GrabAnt(AAntCharacter* O)
{
	if (!HasAuthority() || bDead || !O || O == this || O->bDead || O->Creature != 0 || O->IsAttached() || O->HoldingAnt || HoldingAnt || IsAttached())
	{
		return false;
	}
	if (O->Team != Team)
	{
		Toast(TEXT("Чужих не таскают — их кусают (ПКМ)"));
		return false;
	}
	const float Cap = GetStrength() * 1.1f;
	if (O->AntWeight() > Cap)
	{
		Toast(FString::Printf(TEXT("%s слишком тяжёлый для тебя (вес %.0f, ты поднимаешь %.0f)"), *O->GetDisplayName(), O->AntWeight(), Cap));
		return false;
	}
	if (Carrying) { LetGo(); }
	if (O->Carrying) { O->LetGo(); }
	HoldingAnt = O;
	O->HeldBy = this;
	O->AttachedSince = GetWorld()->GetTimeSeconds();
	O->OnRep_Link();
	UpdateSpeed();
	AntSfx::Everyone(this, AntSfx::Grab, GetActorLocation(), 0.85f);
	Toast(Creature == 1 ? FString::Printf(TEXT("Подхватил %s в воздух! E — сбросить где надо"), *O->GetDisplayName())
		: FString::Printf(TEXT("Несёшь %s в жвалах. G — поставить"), *O->GetDisplayName()));
	O->Toast(FString::Printf(TEXT("%s несёт тебя! Пробел или G — вырваться"), *GetDisplayName()));
	return true;
}

void AAntCharacter::ReleaseAnt(bool bThrow)
{
	if (!HasAuthority() || !HoldingAnt)
	{
		return;
	}
	AAntCharacter* O = HoldingAnt;
	HoldingAnt = nullptr;
	UpdateSpeed();
	if (!IsValid(O) || O->HeldBy != this)
	{
		return;
	}
	O->HeldBy = nullptr;
	O->OnRep_Link();
	FVector V = GetVelocity();
	if (bThrow)
	{
		const FVector Aim = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
		V += Aim * 650.f + FVector(0.f, 0.f, 250.f);
	}
	if (V.SizeSquared() > FMath::Square(60.f))
	{
		O->ApplyLaunch(V);
	}
}

void AAntCharacter::SetChain(AAntChain* NewChain)
{
	if (!HasAuthority())
	{
		return;
	}
	if (NewChain)
	{
		if (Carrying) { LetGo(); }
		if (HoldingAnt) { ReleaseAnt(false); }
		AttachedSince = GetWorld()->GetTimeSeconds();
	}
	Chain = NewChain;
	OnRep_Link();
}

void AAntCharacter::SetNpcHold(USceneComponent* Comp, const FVector& LocalPoint)
{
	if (!HasAuthority() || (bDead && Comp))
	{
		return;
	}
	if (Comp)
	{
		if (Carrying) { LetGo(); }
		Pulling = nullptr;
		if (HoldingAnt) { ReleaseAnt(false); }
		if (HeldBy && IsValid(HeldBy)) { HeldBy->ReleaseAnt(false); }
		if (Chain) { Chain->Leave(this); }
		AntFighter::OnNpcHold(this, Comp->GetOwner());   // «Облизан Слюнявым Танком», «В лапе Тихой Лапы» (AntFighter.h)
	}
	NpcHold = Comp;
	NpcHoldAt = LocalPoint;
	OnRep_Link();
}

void AAntCharacter::OnRep_Link()
{
	const bool bAtt = IsAttached();
	if (UCapsuleComponent* Cap = GetCapsuleComponent())
	{
		const ECollisionResponse R = bAtt ? ECR_Ignore : ECR_Block;
		Cap->SetCollisionResponseToChannel(ECC_Pawn, R);
		Cap->SetCollisionResponseToChannel(ECC_WorldStatic, R);
		Cap->SetCollisionResponseToChannel(ECC_WorldDynamic, R);
		Cap->SetCollisionResponseToChannel(ECC_PhysicsBody, R);
	}
	UCharacterMovementComponent* CM = GetCharacterMovement();
	if (bAtt)
	{
		CM->StopMovementImmediately();
		CM->SetMovementMode(MOVE_Flying);
	}
	else if (!bDead)
	{
		CM->SetMovementMode(Creature == 1 ? MOVE_Flying : MOVE_Falling);
		if (UAntMovementComponent* M = GetAntMovement())
		{
			M->BlockSticking(0.1f);
		}
	}
	for (FAntLeg& L : Legs)
	{
		L.bInit = false;
	}
	UpdateSpeed();
}

void AAntCharacter::ApplyAttachedPose()
{
	FVector P;
	FVector Along = GetActorForwardVector();
	FVector Up = FVector::UpVector;
	if (HeldBy)
	{
		if (!IsValid(HeldBy) || HeldBy->bDead || HeldBy->HoldingAnt != this)
		{
			if (HasAuthority())
			{
				HeldBy = nullptr;
				OnRep_Link();
			}
			return;
		}
		const bool bFly = HeldBy->Creature == 1;
		Up = bFly ? FVector::UpVector : HeldBy->GetVisualUp();
		P = HeldBy->GetHoldPoint() + (bFly ? FVector(0.f, 0.f, -BodyRadius * 1.3f) : Up * BodyRadius * 0.7f);
		Along = HeldBy->GetActorForwardVector();
		Along = FVector::VectorPlaneProject(Along, Up).GetSafeNormal();
		if (!bFly)
		{
			// Carried across the jaws, like real ants carry a nestmate.
			Along = FVector::CrossProduct(Up, Along).GetSafeNormal();
		}
	}
	else if (NpcHold)
	{
		// Under the cat's paw, on the dog's tongue, between the kid's fingers: wherever that thing is right now.
		P = NpcHold->GetComponentTransform().TransformPosition(FVector(NpcHoldAt));
		Along = FVector::VectorPlaneProject(NpcHold->GetForwardVector(), Up).GetSafeNormal();
	}
	else if (Chain)
	{
		const int32 Idx = Chain->IndexOf(this);
		if (Idx == INDEX_NONE)
		{
			return;
		}
		P = Chain->LinkPoint(Idx);
		Along = (Chain->PointAt(Idx * AAntChain::LinkLen) - P).GetSafeNormal();   // head towards the one it grips
		Up = FVector::VectorPlaneProject(FVector::UpVector, Along);
		if (Up.SizeSquared() < 0.01f)
		{
			Up = FVector::VectorPlaneProject(FVector::RightVector, Along);
		}
		Up.Normalize();
		// Every second ant flips: real ant chains are a tangle of legs.
		if (Idx % 2 == 1)
		{
			Up = -Up;
		}
	}
	else
	{
		return;
	}
	if (Along.IsNearlyZero())
	{
		Along = FVector::ForwardVector;
	}
	AttachedUp = Up;
	AttachedAlong = Along;
	SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

void AAntCharacter::AltFirePressed()
{
	Bite();
}

void AAntCharacter::LinkPressed()
{
	if (!bDead)
	{
		ServerLink(AimPoint());
	}
}

void AAntCharacter::ServerLink_Implementation(FVector_NetQuantize Aim)
{
	DoLink(Aim);
}

void AAntCharacter::DoLink(const FVector& Aim)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	if (NpcHold)
	{
		if (AntInside::OnStruggle(this)) { return; }   // inside a resident: wriggle out (AntInside.h)
		NpcWorld::Struggle(this);   // whoever holds it may lose its grip
		return;
	}
	if (HeldBy)
	{
		if (IsValid(HeldBy)) { HeldBy->ReleaseAnt(false); }
		else { HeldBy = nullptr; OnRep_Link(); }
		Toast(TEXT("Вырвался!"));
		return;
	}
	if (Chain)
	{
		Chain->Leave(this);
		Toast(TEXT("Отцепился от цепочки"));
		return;
	}
	if (HoldingAnt)
	{
		ReleaseAnt(false);
		return;
	}
	if (Creature == 1)
	{
		if (AAntCharacter* A = FindGrabbableAlly(InteractRadius + 80.f * AntShrink)) { GrabAnt(A); }
		else { Toast(TEXT("Рядом нет муравьёв твоей колонии")); }
		return;
	}
	if (Creature != 0)
	{
		return;
	}
	if (Carrying)
	{
		Toast(TEXT("Сначала отпусти груз (E)"));
		return;
	}
	// 1. Someone is building a chain right here: become the next link.
	if (AAntChain* C = AAntChain::FindNearTail(GetWorld(), Team, GetActorLocation(), 190.f * AntShrink))
	{
		if (C->Join(this))
		{
			Toast(C->bBridge
				? FString::Printf(TEXT("Ты звено моста: %d/%d. G или Пробел — отцепиться"), C->NumLinks(), FMath::CeilToInt(C->Span() / AAntChain::LinkLen))
				: FString::Printf(TEXT("Ты звено лестницы (%d). По вам можно лезть. G — отцепиться"), C->NumLinks()));
			return;
		}
	}
	// 2. A friend next to you: pick him up.
	if (AAntCharacter* A = FindGrabbableAlly(InteractRadius))
	{
		GrabAnt(A);
		return;
	}
	// 3. Commander with an army: the workers pour a bridge to where you aim.
	if (AAntArmy* Army = AAntArmy::FindFor(this))
	{
		const float D = (float)FVector::Dist(Aim, GetActorLocation());
		if (D > 250.f * AntShrink && D < AAntChain::LinkLen * AAntChain::MaxLinks)
		{
			Army->BuildBridge(GetActorLocation() - EstimateSurfaceNormal() * BodyRadius, Aim);
			return;
		}
	}
	// 4. Start a chain yourself.
	StartChainHere(Aim);
}

bool AAntCharacter::StartChainHere(const FVector& Aim)
{
	if (!IsCrawling() && GetCharacterMovement()->IsFalling())
	{
		Toast(TEXT("Сцепиться можно, когда держишься за поверхность"));
		return false;
	}
	const FVector N = EstimateSurfaceNormal();
	const FVector Me = GetActorLocation();
	const FVector S = Me - N * BodyRadius;
	const FVector ToAim = Aim - S;
	const float D = (float)ToAim.Size();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(AntChainProbe), false, this);

	// Bridge: aim at the far bank across a gap or up/down to another level.
	if (D > 220.f * AntShrink && D < AAntChain::LinkLen * AAntChain::MaxLinks && FVector::DotProduct(ToAim / D, N) < 0.85f)
	{
		bool bGap = FMath::Abs(Aim.Z - S.Z) > 120.f * AntShrink;
		if (!bGap)
		{
			FHitResult Hit;
			const FVector Mid = (S + Aim) * 0.5f;
			bGap = !GetWorld()->LineTraceSingleByObjectType(Hit, Mid + FVector(0.f, 0.f, 20.f * AntShrink), Mid - FVector(0.f, 0.f, 160.f * AntShrink), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
		}
		if (bGap)
		{
			AAntChain::Start(GetWorld(), Team, this, S, ToAim / D, true, Aim);
			Toast(FString::Printf(TEXT("Ты начал ЖИВОЙ МОСТ: нужно ~%d муравьёв. Свои — к тебе на G (с армией — G построит сразу)"),
				FMath::CeilToInt(D / AAntChain::LinkLen)));
			return true;
		}
	}
	// Ladder from a ceiling.
	if (N.Z < -0.6f)
	{
		AAntChain::Start(GetWorld(), Team, this, S, FVector(0.f, 0.f, -1.f), false, S);
		Toast(TEXT("Висишь с потолка — начало живой лестницы вниз. Свои цепляются снизу (G)"));
		return true;
	}
	// Ladder over the edge of the table / shelf you stand on.
	FVector F = FVector::VectorPlaneProject(Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector(), N).GetSafeNormal();
	if (N.Z > 0.6f && !F.IsNearlyZero())
	{
		for (float Ahead = 50.f * AntShrink; Ahead <= 130.f * AntShrink; Ahead += 40.f * AntShrink)
		{
			const FVector Probe = Me + F * Ahead;
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByObjectType(Hit, Probe + N * 10.f * AntShrink, Probe - N * 350.f * AntShrink, FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			{
				const FVector Anchor = Me + F * (Ahead - 20.f * AntShrink) - N * BodyRadius;
				AAntChain::Start(GetWorld(), Team, this, Anchor, FVector(0.f, 0.f, -1.f), false, Anchor);
				Toast(TEXT("Свесился с края — начало живой лестницы вниз. Свои цепляются снизу (G)"));
				return true;
			}
		}
	}
	Toast(TEXT("Цепочку начинают: с края (лестница вниз), с потолка, или прицелься в другой берег (мост)"));
	return false;
}

// ---------------------------------------------------------------------------------------------
// Dismemberment
// ---------------------------------------------------------------------------------------------

void AAntCharacter::TearLegOff(const FVector& From)
{
	if (!HasAuthority() || bDead || NumLostLegs() >= 4 || (AdminFlags & 1))
	{
		return;
	}
	if (Team == 0 && !bChitinUsed && AntCard::Has(this, AntCard::Chitin))
	{
		bChitinUsed = true;
		Toast(TEXT("Хитин выдержал: лапа на месте"));
		return;
	}
	if (AAntPlayerState* LegPS = GetPlayerState<AAntPlayerState>())
	{
		LegPS->LegsLost++;
	}
	// Legs are stored front to back, left then right: odd index = the right side.
	const FVector Right = FVector::CrossProduct(VisNormal, VisHeading);
	const int32 Side = FVector::DotProduct(From - GetActorLocation(), Right) > 0.f ? 1 : 0;
	TArray<int32> Near, Any;
	for (int32 i = 0; i < 6; ++i)
	{
		if ((LostLegs & (1 << i)) == 0)
		{
			Any.Add(i);
			if ((i & 1) == Side) { Near.Add(i); }
		}
	}
	const TArray<int32>& Pick = Near.Num() > 0 ? Near : Any;
	if (Pick.Num() == 0)
	{
		return;
	}
	LostLegs |= (uint8)(1 << Pick[FMath::RandRange(0, Pick.Num() - 1)]);
	Toast(FString::Printf(TEXT("Тебе оторвали лапу! Осталось %d. В гнезде отрастут."), 6 - NumLostLegs()));
}

void AAntCharacter::TearApart(AAntCharacter* A, AAntCharacter* B)
{
	if (!HasAuthority() || bDead || !A || !B)
	{
		return;
	}
	DeathKind = 2;
	DeathDir = (A->GetActorLocation() - B->GetActorLocation()).GetSafeNormal(UE_SMALL_NUMBER, FVector(VisNormal));
	LastHazard = TEXT("разорван пополам");
	LastHazardTime = GetWorld()->GetTimeSeconds();
	A->Toast(TEXT("РАЗОРВАЛИ ПОПОЛАМ!"));
	B->Toast(TEXT("РАЗОРВАЛИ ПОПОЛАМ!"));
	if (AAntKitchenGameMode* TearGM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>())
	{
		TearGM->OnEnemyTorn(this, A, B);
	}
	if (AAntGameState* GS = GetWorld()->GetGameState<AAntGameState>())
	{
		GS->MulticastMessage(FString::Printf(TEXT("%s разорван пополам: тянули %s и %s"), *GetDisplayName(), *A->GetDisplayName(), *B->GetDisplayName()), FLinearColor(1.f, 0.4f, 0.25f));
	}
	Health = 0.f;
	Die(A->GetController(), A);
}

void AAntCharacter::ShowLostLegs()
{
	// A newly missing leg flies off as a gib; a regrown one just comes back.
	AAntGibs* Gibs = nullptr;
	const FVector C = GetActorLocation();
	for (int32 i = 0; i < 6; ++i)
	{
		const uint8 Bit = (uint8)(1 << i);
		const bool bLost = (LostLegs & Bit) != 0;
		UStaticMeshComponent* Parts[4] = {
			LegFemurs.IsValidIndex(i) ? LegFemurs[i] : nullptr, LegTibias.IsValidIndex(i) ? LegTibias[i] : nullptr,
			LegKnees.IsValidIndex(i) ? LegKnees[i] : nullptr, LegCoxas.IsValidIndex(i) ? LegCoxas[i] : nullptr };
		if (bLost && (ShownLostLegs & Bit) == 0 && !bDead)
		{
			if (!Gibs)
			{
				Gibs = GetWorld()->SpawnActor<AAntGibs>(AAntGibs::StaticClass(), FTransform::Identity);
			}
			for (UStaticMeshComponent* P : Parts)
			{
				if (Gibs && P)
				{
					const FVector Out = FVector::VectorPlaneProject(P->GetComponentLocation() - C, VisNormal).GetSafeNormal(UE_SMALL_NUMBER, FMath::VRand());
					Gibs->AddCopy(P, Out * FMath::FRandRange(140.f, 300.f) + VisNormal * FMath::FRandRange(160.f, 320.f), FMath::FRandRange(6.f, 18.f));
				}
			}
			if (Gibs)
			{
				for (int32 g = 0; g < 3; ++g)
				{
					Gibs->AddGoo(C, (FMath::VRand() + VisNormal).GetSafeNormal() * FMath::FRandRange(90.f, 240.f), FMath::FRandRange(1.f, 2.2f) * AntShrink * 3.f, FLinearColor(0.62f, 0.75f, 0.12f));
				}
			}
		}
		for (UStaticMeshComponent* P : Parts)
		{
			if (P) { P->SetHiddenInGame(bLost); }
		}
	}
	ShownLostLegs = LostLegs;
}

void AAntCharacter::SpawnDeathGibs()
{
	if (GetNetMode() == NM_DedicatedServer || !VisualRoot)
	{
		return;
	}
	AAntGibs* Gibs = GetWorld()->SpawnActor<AAntGibs>(AAntGibs::StaticClass(), FTransform::Identity);
	if (!Gibs)
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("AntGibs: %s died, kind %d, legs lost %d"), *GetDisplayName(), (int32)DeathKind, NumLostLegs());
	const FVector C = GetActorLocation();
	const FVector N = VisNormal;
	const FVector Dir = FVector(DeathDir);
	const bool bFlat = DeathKind == 1;
	TSet<const USceneComponent*> NotBody;
	auto Fly = [&](UStaticMeshComponent* P, float Speed, float Up)
	{
		if (!P)
		{
			return;
		}
		NotBody.Add(P);
		if (!P->IsVisible() || P->bHiddenInGame)
		{
			return;
		}
		const FVector Out = FVector::VectorPlaneProject(P->GetComponentLocation() - C, N).GetSafeNormal(UE_SMALL_NUMBER, FMath::VRand());
		Gibs->AddCopy(P, Out * Speed * FMath::FRandRange(0.6f, 1.25f) + N * Up * FMath::FRandRange(0.5f, 1.3f) + Dir * Speed * 0.4f, FMath::FRandRange(5.f, 16.f));
	};
	// Legs: squashed = splayed around the pancake, otherwise they scatter.
	for (int32 i = 0; i < 6; ++i)
	{
		const float Speed = bFlat ? 70.f : 250.f, Up = bFlat ? 25.f : 230.f;
		if (LegFemurs.IsValidIndex(i)) { Fly(LegFemurs[i], Speed, Up); }
		if (LegTibias.IsValidIndex(i)) { Fly(LegTibias[i], Speed, Up); }
		if (LegKnees.IsValidIndex(i)) { Fly(LegKnees[i], Speed, Up); }
		if (LegCoxas.IsValidIndex(i)) { Fly(LegCoxas[i], Speed, Up); }
	}
	for (USceneComponent* Pivot : AntennaPivots)
	{
		if (!Pivot)
		{
			continue;
		}
		TArray<USceneComponent*> Kids;
		Pivot->GetChildrenComponents(true, Kids);
		for (USceneComponent* K : Kids)
		{
			Fly(Cast<UStaticMeshComponent>(K), bFlat ? 60.f : 200.f, bFlat ? 20.f : 260.f);
		}
	}
	// Hemolymph. Insects bleed yellow-green.
	const int32 Drops = DeathKind == 2 ? 16 : bFlat ? 9 : 6;
	for (int32 g = 0; g < Drops; ++g)
	{
		Gibs->AddGoo(C, (FMath::VRand() * 0.9f + N * 0.7f + Dir * 0.4f).GetSafeNormal() * FMath::FRandRange(110.f, bFlat ? 260.f : 420.f),
			FMath::FRandRange(1.f, 2.6f) * AntShrink * 3.f, FLinearColor(0.62f, 0.75f, 0.12f));
	}
	if (DeathKind != 2)
	{
		return;
	}
	// Torn in two: every body part goes with one biter or the other; the big one is split down the middle.
	for (UStaticMeshComponent* S : { CarryChunk, FrostShell, FlameShell, WebShell })
	{
		if (S) { NotBody.Add(S); }
	}
	for (UStaticMeshComponent* Dot : TrailDots)
	{
		if (Dot) { NotBody.Add(Dot); }
	}
	TArray<USceneComponent*> All;
	VisualRoot->GetChildrenComponents(true, All);
	TArray<UStaticMeshComponent*> Body;
	float Biggest = 0.f;
	for (USceneComponent* K : All)
	{
		UStaticMeshComponent* P = Cast<UStaticMeshComponent>(K);
		if (P && !NotBody.Contains(P) && P->IsVisible() && !P->bHiddenInGame && P->GetStaticMesh())
		{
			Body.Add(P);
			Biggest = FMath::Max(Biggest, (float)P->Bounds.SphereRadius);
		}
	}
	const FVector Pull = Dir * 330.f;
	for (UStaticMeshComponent* P : Body)
	{
		const float R = P->Bounds.SphereRadius;
		if (R > Biggest * 0.6f)
		{
			// Two half-length copies, pushed apart along the part's own long axis.
			const FVector Axis = P->GetComponentQuat().GetAxisX();
			const float Sign = FVector::DotProduct(Axis, Dir) >= 0.f ? 1.f : -1.f;
			Gibs->AddCopy(P, Pull * FMath::FRandRange(0.8f, 1.2f) + N * 240.f, FMath::FRandRange(6.f, 12.f), FVector(0.5f, 1.f, 1.f), Axis * Sign * R * 0.3f);
			Gibs->AddCopy(P, -Pull * FMath::FRandRange(0.8f, 1.2f) + N * 240.f, FMath::FRandRange(6.f, 12.f), FVector(0.5f, 1.f, 1.f), -Axis * Sign * R * 0.3f);
		}
		else
		{
			const float Side = FVector::DotProduct(P->GetComponentLocation() - C, Dir) >= 0.f ? 1.f : -1.f;
			Gibs->AddCopy(P, Pull * Side * FMath::FRandRange(0.7f, 1.2f) + N * FMath::FRandRange(160.f, 300.f), FMath::FRandRange(5.f, 14.f));
		}
	}
}