#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Engine/NetSerialization.h"
#include "AntTypes.h"
#include "AntBody.h"
#include "AntCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AKitchenLoot;
class AKitchenInteractable;
class UAntMovementComponent;
class AAntChain;

/** Status bits replicated to everyone (HUD, visuals, client-side movement speed). */
namespace AntStatus
{
	constexpr uint8 Wet = 1 << 0;
	constexpr uint8 Sticky = 1 << 1;
	constexpr uint8 Drowning = 1 << 2;
	constexpr uint8 Shocked = 1 << 3;
	constexpr uint8 Stream = 1 << 4;
	constexpr uint8 Burning = 1 << 5;
	constexpr uint8 Webbed = 1 << 6;
	constexpr uint8 Staggered = 1 << 7;   // just took a hard hit: slow for a moment
}

/** What the kitchen does to an ant right now (filled on the server by the zones and hazards). */
struct FAntEnv
{
	float TargetTemp = 22.f;
	float Rate = 4.f;          // degrees per second towards TargetTemp
	uint8 Flags = 0;
	float Dps = 0.f;
	FString Cause;

	/** A stronger temperature source wins. */
	void Temp(float Target, float InRate)
	{
		if (InRate > Rate)
		{
			TargetTemp = Target;
			Rate = InRate;
		}
	}
	void Hurt(float InDps, const TCHAR* InCause)
	{
		Dps += InDps;
		Cause = InCause;
	}
};

/** One procedural leg: the foot is planted in the world and steps when it lags behind the body. */
struct FAntLeg
{
	FVector HipLocal = FVector::ZeroVector;
	FVector RestLocal = FVector::ZeroVector;
	int32 Side = 1;
	int32 Group = 0;            // tripod gait: legs of one group step together
	FVector Foot = FVector::ZeroVector;
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	float T = 1.f;              // < 1 while stepping
	bool bInit = false;
};

/**
 * The playable ant. Crawls on any surface, shoots acid, loots food and gear,
 * carries food back to the nest for team score, uses kitchen gadgets.
 */
UCLASS()
class ANTKITCHEN_API AAntCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AAntCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void PawnClientRestart() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Ants are small: everything about the body is scaled by this (the kitchen stays the same). */
	/** Second shrink (a real ~8 mm ant): every body-sized distance tuned for the 0.48 ant is multiplied by this. */
	static constexpr float AntShrink = AntKit::AntShrink;
	static constexpr float AntScale = 0.48f * AntShrink;
	static constexpr float SpeedK = AntKit::SpeedK;
	static constexpr float JumpK = AntKit::JumpK;
	static constexpr float InteractRadius = 140.f * AntShrink;
	static constexpr float BodyRadius = 26.f * AntScale;
	// Orientation of the generated (Meshy) parts: flip if a part shows up backwards.
	static constexpr bool ArtFlipBody = false;
	static constexpr bool ArtFlipFemur = false;
	static constexpr bool ArtFlipTibia = false;
	static constexpr bool ArtFlipFlagellum = false;

	UPROPERTY(Replicated, BlueprintReadOnly) float Health = 100.f;
	/** Acid in the glands: every spit costs some, it refills by itself (faster when you hold fire). */
	UPROPERTY(Replicated) float Acid = 100.f;
	static constexpr float MaxAcid = 100.f;
	/** Server: a hard hit (from behind, a crit) knocks the ant about and staggers it for a moment. */
	void Stagger(float Seconds, const FVector& Knock);
	/** Server: what this spit would cost. */
	float AcidCost() const;
	/** [Ctrl] a short dash in the direction you move: dodge the spit, close the gap (bots use it too). */
	void Dash();
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 100.f;
	/** Food this ant is holding in its mandibles (dragged together with other ants). */
	UPROPERTY(ReplicatedUsing = OnRep_Carry) AKitchenLoot* Carrying = nullptr;
	/** 0 = our colony, 1 = rival fire ants. */
	UPROPERTY(Replicated) uint8 Team = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Class) EAntClass AntClass = EAntClass::Worker;
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	UPROPERTY(ReplicatedUsing = OnRep_Weapon) FAntWeapon Weapon;
	UPROPERTY(ReplicatedUsing = OnRep_BodyColor) FLinearColor BodyColor = FLinearColor(0.12f, 0.04f, 0.03f);
	UPROPERTY(Replicated) bool bSprinting = false;

	/** Body temperature, °C. Cold slows you down, heat burns. */
	UPROPERTY(Replicated) float Temperature = 22.f;
	UPROPERTY(Replicated) uint8 StatusFlags = 0;

	/** Pheromone trail being laid right now (food -> nest). Everyone sees the glowing dots. */
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> TrailPoints;
	UPROPERTY(Replicated) bool bLayingTrail = false;
	static constexpr float TrailStep = 140.f;
	static constexpr int32 TrailMaxPoints = 160;

	UAntMovementComponent* GetAntMovement() const;
	bool IsCrawling() const;
	/** The Human this ant is crawling on right now (climbed up his leg), or null. */
	class AHumanCharacter* GetRiddenHuman() const;
	bool IsClimbing() const;     // on a wall or ceiling
	bool IsFrozen() const { return Temperature < -5.f; }
	bool HasStatus(uint8 Bit) const { return (StatusFlags & Bit) != 0; }
	bool IsInNest() const;
	bool IsCarrying() const { return Carrying != nullptr; }
	/** 0 when not carrying; the load's weight otherwise. */
	int32 CarriedWeight() const;
	bool IsEnemy(const AAntCharacter* Other) const { return Other && Other->Team != Team; }
	const FAntClassDef& GetClassDef() const { return AntKit::ClassDef(AntClass); }
	/** Carrying / pulling strength (the «Крепкие жвала» card makes the colony's ants stronger). */
	float GetStrength() const;

	// ---- Doors, ramming, the pancake on the slipper, the body left behind ----
	/** The door this ant is pulling at: [E] is held. */
	UPROPERTY(Replicated) AKitchenInteractable* Pulling = nullptr;
	/** Squashed by the slipper: the pancake rides on the Human's sole for a while, and the dead player's camera with it. */
	UPROPERTY(Replicated) class AHumanCharacter* StuckTo = nullptr;
	UPROPERTY(Replicated) uint8 StuckLeg = 0;
	/** The body was carried off as loot ("bring the body home"): this corpse is no longer drawn. */
	UPROPERTY(ReplicatedUsing = OnRep_Corpse) bool bCorpseGone = false;
	UFUNCTION() void OnRep_Corpse();
	float DashCooldown() const;

	// ---- The jointed body (AntBody.h). Null for the fly and the spider, with -AntOldAnt, and on a dedicated server ----
	UPROPERTY() class UAntBodyComponent* Rig = nullptr;
	/** What just happened to the body (a blow from there, a knock, a dash, a bite): every machine plays the reaction from it. */
	UPROPERTY(ReplicatedUsing = OnRep_BodyAct) FAntBodyAct BodyAct;
	UFUNCTION() void OnRep_BodyAct();
	/** Server: replicates it. The owning client: shows it at once (its own dash). Power 0..1. */
	void NoteBodyAct(uint8 Kind, const FVector& Dir, float Power);
	/** The ant launches itself (a dash): not a blow. */
	bool bSelfLaunch = false;
	friend class UAntBodyComponent;

	// ---- Creatures (fly, spider) reuse the ant: same health, teams, legs, crawling, AI ----
	/** 0 ant, 1 fly, 2 spider. Set by the subclass. */
	uint8 Creature = 0;
	bool IsMonster() const { return Team >= 2; }
	float ExtraScale = 1.f;        // body size on top of the caste
	float SpeedScale = 1.f;
	float DamageScale = 1.f;
	float HealthOverride = 0.f;    // > 0: ignores the caste
	float StrengthOverride = -1.f; // >= 0: ignores the caste (0 = can't carry)
	/** Admin mode (AntAdmin.h), set by the server: 1 no harm, 2 endless acid and dash, 4 flies through walls, 8 carries anything. */
	UPROPERTY(ReplicatedUsing = OnRep_Admin) uint8 AdminFlags = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Admin) float AdminSpeed = 1.f;
	/** Server: new admin flags / speed (applies the fly mode and the speed at once). */
	void SetAdmin(uint8 Flags, float Speed);
	UFUNCTION() void OnRep_Admin();
	void ApplyAdmin();
	uint8 AdminApplied = 0;
	float LegLength = 1.f;
	float LegThickness = 1.f;
	const TCHAR* LegUpperArt = TEXT("SM_Ant_Femur");
	const TCHAR* LegLowerArt = TEXT("SM_Ant_Tibia");
	float DamageMult() const { return GetClassDef().Damage * DamageScale; }
	/** Where carried food is held (mandibles; under the body for a fly). */
	virtual FVector GetHoldPoint() const;
	/** Server: stuck in spider silk for a while. */
	void Webbed(float Seconds);
	/** Server: bite (players: right mouse; AI calls this directly). */
	void BotBite();
	/** Server: AI shoots in this direction (same rate limits as players). */
	void BotFire(const FVector& Direction);
	/** Server: change caste (only inside the own nest unless bForce). */
	void SetClass(EAntClass NewClass, bool bForce);
	/** Server, called by the loot. */
	void SetCarrying(AKitchenLoot* Loot);
	/** Server: grab / let go of the nearest food (bots use this too). */
	bool GrabLoot(AKitchenLoot* Loot);
	void LetGo();
	void DevInteract();
	/** Dev (-AntDo "go ..."): the local player's ant walks towards this point by itself. */
	FVector DevGoTo = FVector::ZeroVector;
	bool bDevGo = false;
	float DevGoJumpAt = 0.f;
	/** Dev (scripted test runs): a commander order without the keyboard. */
	void DevCommand(uint8 Cmd, const FVector& Point);
	/** Mess (AntMess.cpp): a cosmetic multiplier on the chitin's tint (a coat of jam reddens it, cream pales it). White: clean. Local. */
	void SetMessTint(const FLinearColor& Mul) { if (!MessTint.Equals(Mul, 0.004f)) { MessTint = Mul; OnRep_BodyColor(); } }
	FLinearColor MessTint = FLinearColor::White;
	/** Local camera shake (0..1, adds up, decays). */
	void AddTrauma(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }
	/** Server: set on fire for a few seconds (spreads to ants nearby, water puts it out). */
	void Ignite(float Seconds);
	bool IsBurning() const { return HasStatus(AntStatus::Burning); }
	float VisScale() const { return AntScale * GetClassDef().BodyScale * ExtraScale; }
	bool bBodycam = false;
	/** KAN-44: 0 third person .. 1 the lens sits on the head (the blend of [V]). */
	float BodycamAlpha = 0.f;
	/** KAN-44: the bodycam's lens as an offset from the actor's centre (world): on top of the head piece, pulled in where a wall is in the way. */
	FVector BodycamLens() const;
	/** KAN-44 dev (-AntDo "bodycam info"): where the lens is against the pieces of the body. */
	FString DescribeBodycam() const;
	/** KAN-44 dev (-AntDo "bodycam log S"): DescribeBodycam into the log every S seconds (0 off). */
	float BodycamLogEvery = 0.f;
	float BodycamLogAt = 0.f;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Filming mode (AntFilm.h): the bodycam on or off without the toast dance of [V]. */
	void SetBodycam(bool bOn) { if (bBodycam != bOn) { ToggleBodycam(); } }
	/** The macro-lens depth of field is on (off with -AntNoDOF). */
	bool bMiniDof = false;
	/** The bodycam's lens in the ant's own frame, eased (v15.7). */
	FVector LensLocal = FVector::ZeroVector;
	AKitchenLoot* FindNearestLoot(float Radius) const;
	AKitchenInteractable* FindNearestInteractable(float* OutDistance = nullptr) const;
	/** (v14.31) How good a target for [E] a thing at Target, Dist away, is: lower wins. A player's look counts: what is under the
	 *  crosshair beats what is merely nearer. A bot has no look, for it this is the distance. */
	float AimScore(const FVector& Target, float Dist) const;
	/** (v14.33) the squad wheel's "bridge": the same as [G]. */
	void WheelLink() { LinkPressed(); }
	FVector GetMuzzleLocation() const;
	FVector GetGroundLocation() const;
	FVector GetVisualUp() const { return VisNormal; }
	FString GetDisplayName() const;

	/** Server: drop carried food on the ground (death, becoming the Human...). */
	void DropEverything();
	/** Server: knock the ant around. Works with client-side movement. */
	void ApplyLaunch(const FVector& Velocity);
	/** Server: move the ant somewhere else (vents, drains). */
	void ApplyTeleport(const FVector& Location);
	/** Server, called by the kitchen 4x per second. */
	void ApplyEnvironment(const FAntEnv& Env, float Dt);
	/** Server: show a message to this ant's player. */
	void Toast(const FString& Msg) const;
	/** Server: damage from a kitchen hazard; Hazard is used in the kill feed ("попал в мышеловку"). */
	void HurtBy(float Damage, const FString& Hazard);

	// ---- Holding each other: carry a friend, fly with an ant, living chains and bridges ----
	/** The chain/bridge this ant is a link of. */
	UPROPERTY(ReplicatedUsing = OnRep_Link) AAntChain* Chain = nullptr;
	/** Who carries this ant (an ant in its mandibles, a fly in its legs). */
	UPROPERTY(ReplicatedUsing = OnRep_Link) AAntCharacter* HeldBy = nullptr;
	/** The ant this one is carrying. */
	UPROPERTY(Replicated) AAntCharacter* HoldingAnt = nullptr;
	/** Held by something of the house that is not an ant (the cat's paw, the dog's tongue, the kid's fingers): the ant hangs at that point of it and cannot move. [Space] struggles. */
	UPROPERTY(ReplicatedUsing = OnRep_Link) USceneComponent* NpcHold = nullptr;
	/** In NpcHold's own space. */
	UPROPERTY(Replicated) FVector_NetQuantize100 NpcHoldAt;
	/** Server: Comp null lets go. */
	void SetNpcHold(USceneComponent* Comp, const FVector& LocalPoint);
	bool IsAttached() const { return Chain != nullptr || HeldBy != nullptr || NpcHold != nullptr; }
	/** How heavy this ant is to lift. */
	float AntWeight() const;
	/** Server. */
	bool GrabAnt(AAntCharacter* Other);
	void ReleaseAnt(bool bThrow);
	void SetChain(AAntChain* NewChain);
	/** Server: the [G] action (also used by bots). */
	void DoLink(const FVector& Aim);
	/** Ally ant close enough to grab, or null. */
	AAntCharacter* FindGrabbableAlly(float Radius) const;
	/** Server: switch colony (only in the nest or while dead). */
	bool CanSwitchTeam() const;

	// ---- Dismemberment ----
	/** Legs torn off, a bit per leg (same order as Legs). Each one slows the ant; they grow back in the nest. */
	UPROPERTY(Replicated) uint8 LostLegs = 0;
	/** How it died: 0 fell apart, 1 squashed flat, 2 torn in two. */
	UPROPERTY(Replicated) uint8 DeathKind = 0;
	UPROPERTY(Replicated) FVector_NetQuantizeNormal DeathDir;
	/** The enemy whose mandibles are locked on this ant. A second enemy biting from the other side tears it in two. */
	UPROPERTY(Replicated) AAntCharacter* GrippedBy = nullptr;
	int32 NumLostLegs() const { return FMath::CountBits((uint64)LostLegs); }
	/** Server: a bite from this side rips a leg off (the last two always stay). */
	void TearLegOff(const FVector& From);
	/** Server: two enemies pulled it apart. */
	void TearApart(AAntCharacter* A, AAntCharacter* B);

	/** Last kitchen hazard that hurt us (server), for the kill feed. */
	FString LastHazard;
	float LastHazardTime = -100.f;

	// ---- The fighter (AntFighter.h): a squad veteran's name, rank and quirks; the emote; the cosmetic tints ----
	/** "Ефрейтор Изюм": a squad veteran (empty: none). Shown over him on aim. */
	UPROPERTY(Replicated) FString VetName;
	UPROPERTY(Replicated) uint8 VetRank = 0;
	/** AntTrait bits. */
	UPROPERTY(Replicated) uint8 VetTraits = 0;
	/** AntDoctrine of his squad. */
	UPROPERTY(Replicated) uint8 VetDoctrine = 0;
	/** The emote playing (AntCosm emote item) and the server time it started. */
	UPROPERTY(Replicated) uint8 Emote = 0;
	UPROPERTY(Replicated) float EmoteAt = -100.f;
	/** Server: the roster id of the veteran this squad ant is (-1: none). */
	int32 VetId = -1;
	bool bFighterLuckUsed = false;
	bool bFighterWasDrowning = false;
	float FighterChased = 0.f;
	bool Has(int32 Trait) const { return (VetTraits & (1 << Trait)) != 0; }
	/** Perks and quirks changed: max health, jump, speed again. */
	void RefreshStats() { ApplyClassStats(); UpdateSpeed(); }
	/** Cosmetics (AntCosmetics.cpp): the shell colour on top of the colony's, the colour of his own pheromone trail. Local. */
	FLinearColor ShellTint = FLinearColor::White;
	FLinearColor TrailTint = FLinearColor(0.3f, 1.f, 0.35f);
	void RefreshBodyColor() { OnRep_BodyColor(); }
	void SetTrailTint(const FLinearColor& C);

protected:
	virtual void MoveForward(float Value);
	virtual void MoveRight(float Value);
	void TurnRate(float Value);
	void LookUpRate(float Value);
	void StartFire();
	void StopFire();
	void Interact();
	void StopInteract();
	UFUNCTION(Server, Reliable) void ServerStopPull();
	/** Server: a dash that runs into an enemy ant knocks it back and makes it drop its load. */
	void RamCheck();
	float RamUntil = 0.f;      // server
	float StuckUntil = 0.f;    // server
	bool bChitinUsed = false;  // server: the «Хитин» card already saved a leg this life
	void StartSprint();
	UFUNCTION(Server, Unreliable) void ServerDash();
	float NextDash = -100.f;
	float NextDryToast = -100.f;
	float StaggerTime = 0.f;
	void StopSprint();
	virtual void DoJump();
	virtual void DoStopJump();
	void ToggleTrail();
	void RecallSwarm();

	UFUNCTION(Server, Unreliable) void ServerFire(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction);
	UFUNCTION(Server, Reliable) void ServerInteract();
	UFUNCTION(Server, Reliable) void ServerSetSprint(bool bNewSprint);
	UFUNCTION(Server, Reliable) void ServerToggleTrail();
	UFUNCTION(Server, Reliable) void ServerRecallSwarm();
	UFUNCTION(Server, Reliable) void ServerSetClass(uint8 NewClass);
	UFUNCTION(Server, Reliable) void ServerBite();
	UFUNCTION(Server, Reliable) void ServerLink(FVector_NetQuantize Aim);
	void LinkPressed();
	/** Right mouse: bite for ants and flies, web-swing for the spider. */
	virtual void AltFirePressed();
	virtual void AltFireReleased() {}
	UFUNCTION() void OnRep_Link();
	void ApplyAttachedPose();
	bool StartChainHere(const FVector& Aim);
	/** Commander: 0 summon/dismiss army, 1 army to point (or follow), 2 bots follow me, 3 bots attack point, 4 bots free. */
	UFUNCTION(Server, Reliable) void ServerCommand(uint8 Cmd, FVector_NetQuantize Point);
	void CmdArmy();
	void CmdArmyTarget();
	void CmdFollow();
	void CmdAttack();
	void CmdFree();
	FVector AimPoint() const;
	void Bite();
	void ToggleBodycam();
	void ApplyCameraLook();
	void PickClass1();
	void PickClass2();
	void PickClass3();
	void PickClass4();
	UFUNCTION(Client, Reliable) void ClientLaunch(FVector_NetQuantize10 Velocity);
	UFUNCTION(Client, Reliable) void ClientTeleport(FVector_NetQuantize Location);

	UFUNCTION() void OnRep_Carry();
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void OnRep_Weapon();
	UFUNCTION() void OnRep_BodyColor();
	UFUNCTION() void OnRep_Class();

protected:
	virtual void BuildBody();
	/** Frost / fire / web shells and the old carry chunk (every creature needs them). */
	void BuildStatusFx();
	virtual void ApplyClassStats();
	void TickNurse(float Dt);
	void SurfaceAxes(FVector& OutForward, FVector& OutRight) const;
	void TickFire();
	void UpdateSpeed();
	void UpdateVisuals(float DeltaSeconds);
	void UpdateLegs(float DeltaSeconds, const FVector& N);
	FVector EstimateSurfaceNormal() const;
	void Die(AController* Killer, AActor* Causer);
	void TickTrail();
	void CancelTrail(const TCHAR* Why);
	void UpdateTrailDots();

	UPROPERTY(VisibleAnywhere) USpringArmComponent* SpringArm;
	UPROPERTY(VisibleAnywhere) UCameraComponent* Camera;
	UPROPERTY(VisibleAnywhere) USceneComponent* VisualRoot;

	UPROPERTY() TArray<UMaterialInstanceDynamic*> BodyMIDs;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> LegMIDs;
	UPROPERTY() TArray<UStaticMeshComponent*> LegFemurs;
	UPROPERTY() TArray<UStaticMeshComponent*> LegTibias;
	UPROPERTY() TArray<UStaticMeshComponent*> LegKnees;
	UPROPERTY() TArray<USceneComponent*> AntennaPivots;
	UPROPERTY() UStaticMeshComponent* CarryChunk = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* GlandMID = nullptr;
	UPROPERTY() UStaticMeshComponent* FrostShell = nullptr;
	UPROPERTY() TArray<UStaticMeshComponent*> TrailDots;
	UPROPERTY() TArray<UStaticMeshComponent*> LegCoxas;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> ArtMIDs;
	UPROPERTY() UMaterialInstanceDynamic* GlandArtMID = nullptr;
	bool bArtLegs = false;

	TArray<FVector> TrailNormals;                 // server
	TWeakObjectPtr<AKitchenLoot> TrailFood;       // server

	TArray<FAntLeg> Legs;
	FVector VisNormal = FVector::UpVector;
	FVector VisHeading = FVector::ForwardVector;
	float AnimTime = 0.f;
	/** Cosmetic: time spent in the air (dust on landing), wading ripples, where the lens is focused. */
	float AirTime = 0.f;
	float WadeFx = 0.f;
	float FocusDist = 600.f;

	bool bWantsFire = false;
	float NextFireTime = 0.f;
	float ServerNextFireTime = 0.f;
	float LastDamageTime = -100.f;
	float LastEnvToast = -100.f;
	/** What the feet stand on (for per-surface footsteps). */
	TWeakObjectPtr<UPrimitiveComponent> FootSurface;
	float DamageAccum = 0.f;
	float NurseTimer = 0.f;
	float Trauma = 0.f;
	float FootstepVolume = 0.f;
	float LastHealthSeen = -1.f;
	float NextBiteTime = 0.f;
	float ServerNextBiteTime = 0.f;
	float BurnTime = 0.f;           // server
	UPROPERTY() UStaticMeshComponent* FlameShell = nullptr;
	UPROPERTY() class UPointLightComponent* FlameLight = nullptr;
	UPROPERTY() UStaticMeshComponent* WebShell = nullptr;
	float WebTime = 0.f;            // server
	float GripUntil = 0.f;        // server
	uint8 ShownLostLegs = 0;      // which missing legs this machine has already shown flying off
	bool bStretched = false;
	void ShowLostLegs();
	void SpawnDeathGibs();
	FVector AttachedUp = FVector::UpVector;
	FVector AttachedAlong = FVector::ForwardVector;
	float AttachedSince = 0.f;
};
