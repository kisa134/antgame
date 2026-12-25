#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/NetSerialization.h"
#include "HumanBody.h"
#include "HumanCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

/** What the Human's body is doing: HumanAct::EId, since when (server world time), at what. */
USTRUCT()
struct FHumanActState
{
	GENERATED_BODY()

	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() uint8 Arg = 0;
	UPROPERTY() float Start = -100.f;
	UPROPERTY() FVector_NetQuantize Target;
};

/** What he feels (HumanHeart.cpp). */
enum class EHumanMood : uint8 { Calm, Joy, Surprise, Confused, Fear, Pain, Rage, Sad, Cry, Out, Dead, Count };
USTRUCT()
struct FHumanMoodNet
{
	GENERATED_BODY()
	UPROPERTY() uint8 Mood = 0;
	UPROPERTY() uint8 Voice = 0;
	UPROPERTY() uint8 VoiceNo = 0;
	UPROPERTY() uint8 TalkNo = 0;
	UPROPERTY() uint8 TalkLen = 0;   // tenths of a second
};

/** What happened to a body besides wounds (HumanFlesh.cpp), 0..255. */
USTRUCT()
struct FHumanFlesh
{
	GENERATED_BODY()
	UPROPERTY() uint8 Wet = 0;
	UPROPERTY() uint8 Fire = 0;
	UPROPERTY() uint8 Char = 0;
	UPROPERTY() uint8 Frost = 0;
};

/** What the player of the giant feels (HumanFeel.cpp). */
enum class EHumanFeel : uint8 { HitFlesh, HitThing, Swing, Grip, Throw, Stomp, Land, Step, Bump, HeadBang };

/**
 * The Human: a giant who stomps ants with slippers and sprays bug spray.
 * Controlled by AHumanAIController, or by a player who pressed H.
 */
UCLASS()
class ANTKITCHEN_API AHumanCharacter : public ACharacter
{
	GENERATED_BODY()
	friend class AHumanBodies;
	friend class AHumanAIController;   // his head works his hands (HumanMind.cpp)

public:
	AHumanCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	/** Ants ride him. (A character is not a base for other characters by default: the engine made every ant that got a grip on him jump straight off.) */
	virtual bool CanBeBaseForCharacter(APawn* Pawn) const override { return true; }

	static constexpr float StompRadius = 420.f;
	static constexpr float SprayRange = 2300.f;

	UPROPERTY(Replicated) float Health = 2500.f;
	float MaxHealth = 2500.f;
	UPROPERTY(Replicated) float SprayFuel = 100.f;
	UPROPERTY(Replicated) bool bSpraying = false;
	UPROPERTY(ReplicatedUsing = OnRep_KnockedOut) bool bKnockedOut = false;
	UPROPERTY(Replicated) float StompReadyTime = 0.f;  // server world time
	/** 0..3: the more food the ants steal, the angrier (faster, longer spray, quicker stomps). */
	UPROPERTY(ReplicatedUsing = OnRep_Rage) uint8 Rage = 0;

	void SetRage(uint8 NewRage);
	float GetSprayRange() const { return SprayRange * (1.f + 0.25f * Rage); }
	float GetWalkSpeed() const { return (bStunned || IsDown()) ? 1.f : bKnockedOut ? (Fig == HumanFig::Kid ? 1000.f : 260.f) : HumanBody::Style(Fig).WalkSpeed * ((Fig == HumanFig::Dad && IsPlayerControlled()) ? 1.6f : 1.f) * (1.f + 0.12f * Rage) * (bDuck ? 0.5f : 1.f) * (HasBackAche() ? 0.5f : 1.f) * (LostLegs() == 0 ? 1.f : LostLegs() == 1 ? 0.45f : 0.2f) * BoneSpeed() / (1.f + HeldKg / 55.f) * (1.f + (SprintMax - 1.f) * SprintRamp); }

	// ---- The heavy body (HumanPhys.cpp): mass and inertia, momentum that shoves the flat about, the semi-ragdoll, the player's keys ----
	/** kg: what his momentum is made of (x BodyMassK, the admin's "масса тела"). */
	static constexpr float BodyKg = 90.f;
	/** Running (Shift): the top speed is this many times the walk, reached after a wind-up. */
	static constexpr float SprintMax = 1.9f;
	UPROPERTY(Replicated) bool bSprinting = false;
	/** 0..1: how far into the sprint's wind-up he is (local on every machine, eased from bSprinting and the speed). */
	float SprintRamp = 0.f;
	/** LMB held: the swing is being wound up (a charged blow on release). */
	UPROPERTY(Replicated) bool bCharging = false;
	/** Server world time until which he reels back from something he ran into (no walking). */
	UPROPERTY(Replicated) float StaggerUntil = -100.f;
	float NextBiteJolt = 0.f;   // (v14.34) server: a bite flinches the body at most twice a second
	/** Admin: x the weight of his body (inertia, what he shoves) and x the force of his blows. */
	UPROPERTY(Replicated) float BodyMassK = 1.f;
	UPROPERTY(Replicated) float StrengthK = 1.f;
	UPROPERTY(Replicated) float KickReadyTime = 0.f;
	/** The swing in flight (server): x its impulse and damage (charged, the combo's last blow) and which way it sweeps (zero: down onto the point). */
	float SwingPower = 1.f;
	FVector SwingDir = FVector::ZeroVector;
	bool IsStaggered() const { return NetNow() < StaggerUntil; }
	/** Server: a blow with LMB (player): Charge 0..1 (how long it was held). A rhythm of clicks makes a combo of three. */
	void TrySwing(const FVector& Point, float Charge);
	/** Server: the stomp at a point near his feet (the player aims it: clamped to where a foot gets). */
	void TryStompAt(const FVector& Point);
	/** Server: both feet: a heavy jump and a landing with a shockwave (hold Space). */
	void TryJumpStomp();
	/** Server: a punt with the right foot along where he faces (Ctrl / C). */
	void TryKick();
	/** Server: throws what is in his hands (food, or the weapon: it flies and smashes what it hits). */
	void ThrowHeld(const FVector& Dir);
	/** Server: he goes down (ran into something at a run): the slip's fall, without a puddle. Dir: where he was going. */
	bool Topple(const FVector& Dir, const TCHAR* Why);
	// ---- The live body and the hands (HumanRag.cpp) ----
	/** Server: he goes loose: gravity, collisions, momentum. How: see HumanAct::Rag. Down at least MinSeconds. */
	bool StartRag(const FVector& Vel, float MinSeconds, uint8 How, const TCHAR* Why);
	UPROPERTY(Replicated) FVector_NetQuantize RagVel;
	UPROPERTY(Replicated) FVector_NetQuantize10 RagPos;
	/** bits 0-1: the hand reaches (left, right), 2-3: it holds something. */
	UPROPERTY(Replicated) uint8 HandBits = 0;
	UPROPERTY(Replicated) FVector_NetQuantize HandGoalL;
	UPROPERTY(Replicated) FVector_NetQuantize HandGoalR;
	UPROPERTY(Replicated) FVector_NetQuantize10 GripAtL;
	UPROPERTY(Replicated) FVector_NetQuantize10 GripAtR;
	/** What the right hand is for: 0 bare, 1 the newspaper or the weapon, 2 the spray. */
	UPROPERTY(Replicated) uint8 Tool = 1;
	UPROPERTY(Replicated) bool bManDead = false;
	struct FGrip
	{
		enum EType : uint8 { None, Phys, Wreck, Fixed, Ant, Person };
		TWeakObjectPtr<AActor> A;
		TWeakObjectPtr<UPrimitiveComponent> C;
		FVector Local = FVector::ZeroVector, At = FVector::ZeroVector;
		uint8 Type = None;
		int32 Inst = -1;
		float Since = 0.f, NextTug = 0.f;
		bool bTaken = false;
		float Half = 0.f;
	TEnumAsByte<ECollisionResponse> PawnWas = ECR_Block;
		FCollisionResponseContainer Resp;   // on its way into the hand it passes through what it stood on
		float GhostUntil = -1.f;
		float YawOff = 0.f;
	};
	FGrip Grips[2];
	// ---- wounds, limbs, death (HumanGore.cpp). The kid has none of it.
	/** Server: hurt at a place of the body. Kind 0 a bite, 1 a blow, 2 torn. */
	void HurtAt(const FVector& At, const FVector& Dir, float Damage, uint8 Kind, AController* By);
	void Sever(int32 Limb, const FVector& Dir, AController* By);
	void Die(AController* By, const TCHAR* Why);
	void Revive();
	// ---- v15.7 (HumanFeel.cpp): the giant in the player's hands
	/** Server: tell the one who plays him that something landed. */
	void Feel(EHumanFeel Kind, float Power, const FVector& At, const FVector& Dir);
	void FeelNow(EHumanFeel Kind, float Power, const FVector& Dir);
	UFUNCTION(Client, Unreliable) void ClientFeel(uint8 Kind, float Power, FVector_NetQuantize At, FVector_NetQuantizeNormal Dir);
	bool InHitStop() const;
	void TickFeel(float Dt);
	FVector FeelShakeRot() const;
	float MouseWeight() const;
	void TurnWeighted(float V);
	void LookWeighted(float V);
	/** kg in his hands now. */
	UPROPERTY(Replicated) float HeldKg = 0.f;
	struct FFeelState { FVector Rot = FVector::ZeroVector, RotV = FVector::ZeroVector, Off = FVector::ZeroVector, OffV = FVector::ZeroVector, Socket = FVector::ZeroVector; float Fov = 0.f, FovV = 0.f, FovBase = 0.f, StopUntil = -1.f, Strain = 0.f, NextRumble = 0.f, Close = 0.f, Arm = 0.f, NextKnock = 0.f, LastKnock = 0.f; };
	FFeelState Fl;
	float StrainFor = 0.f;
	// ---- v15.12: down on his haunches ([Ctrl] held), throws that go where he aims, blood that stays on him
	UPROPERTY(Replicated) bool bDuck = false;
	UFUNCTION(Server, Reliable) void ServerDuck(bool bOn);
	void OnDuckPressed();
	void OnDuckReleased();
	float DuckAt = -1.f;
	/** The throw of what this hand holds: how fast, how it falls, and the velocity that takes it from From to To. */
	bool ThrowOf(int32 Side, float K, float& Speed, float& Grav) const;
	static FVector ThrowSolve(const FVector& From, const FVector& To, float Speed, float Grav);
	FVector FlingVel = FVector::ZeroVector;
	struct FHeavyFly { TWeakObjectPtr<UPrimitiveComponent> C; float Until = 0.f, Add = 0.f; };
	TArray<FHeavyFly> HeavyFly;
	void Bloody(float S);
	float BloodyUntil = -1.f, NextFling = 0.f, SoleBlood = 0.f, DeadSince = -1.f;
	// ---- v15.11 (HumanBones.cpp): bit 0/1 the forearms, 2/3 the shins, 4 the back
	UPROPERTY(ReplicatedUsing = OnRep_Broken) uint8 Broken = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Broken) uint8 OpenBreak = 0;
	UFUNCTION() void OnRep_Broken();
	bool IsBroken(int32 B) const { return (Broken >> B) & 1; }
	bool IsOpenBreak(int32 B) const { return (OpenBreak >> B) & 1; }
	void BoneBlow(int32 Seg, float Damage, const FVector& Dir);
	void BoneLanding(int32 Point, float Vn, const FVector& N);
	void BreakBone(int32 B, bool bOpen, const FVector& Dir);
	void TickBones();
	bool CantStand() const;
	/** What broken legs and a broken back leave of his speed. */
	float BoneSpeed() const { const int32 L = ((Broken >> 2) & 1) + ((Broken >> 3) & 1); return (L == 0 ? 1.f : L == 1 ? 0.5f : 0.2f) * (IsBroken(4) ? 0.6f : 1.f); }
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BoneOut[4];
	float BoneHurt[5] = { 0.f, 0.f, 0.f, 0.f, 0.f }, BoneMend[5] = { 0.f, 0.f, 0.f, 0.f, 0.f };
	float NextBreak = 0.f, SpineUntil = 0.f;
	uint8 MoodBroken = 0;
	// ---- v15.10 (HumanTake.cpp)
	struct FTakeFocus { enum EKind : uint8 { None, Take, Use, Far }; uint8 Kind = None; TWeakObjectPtr<AActor> A; FVector At = FVector::ZeroVector, BO = FVector::ZeroVector, BE = FVector::ZeroVector; FString Name; float Kg = 0.f; };
	FTakeFocus Focus;
	TWeakObjectPtr<AActor> LastFocus;
	static constexpr float TakeReach = 2600.f;
	/** Bit per hand: what it holds was taken with its key and stays in it. */
	UPROPERTY(Replicated) uint8 HoldBits = 0;
	bool HandFull(int32 Side) const;
	void TickFocus();
	void TakePressed(int32 Side);
	void TakeReleased(int32 Side);
	void OnTakeLeft() { TakePressed(0); }
	void OnTakeLeftUp() { TakeReleased(0); }
	void OnTakeRight() { TakePressed(1); }
	void OnTakeRightUp() { TakeReleased(1); }
	UFUNCTION(Server, Reliable) void ServerTake(uint8 Side, FVector_NetQuantize At, bool bUse);
	UFUNCTION(Server, Reliable) void ServerPut(uint8 Side, float Throw, FVector_NetQuantize At, FVector_NetQuantizeNormal Dir);
	FVector CarryGoal(int32 Side, const FVector& Shoulder) const;
	/** The nearest thing a hand can take by Look (1e9: nothing). bTake: with the key (no walls, no weight added). */
	float FindThing(const FVector& Look, float R, int32 Side, bool bTake, FGrip& B) const;
	bool GripThing(int32 Side, FGrip B);
	float NextFocus = 0.f, TakeDownAt[2] = { -1.f, -1.f }, JabUntil[2] = { -1.f, -1.f };
	bool bTakeDone[2] = { true, true };
	// ---- v15.9 (HumanHeart.cpp)
	UPROPERTY(Replicated) FHumanMoodNet MoodNet;
	struct FBeat { EHumanMood Mood; float Secs; bool bLoud; };
	TArray<FBeat> Beats;
	void SetMood(EHumanMood M, float Secs, bool bLoud);
	void Voice(uint8 V);
	void Witness(AHumanCharacter* Who, float Bad);
	void TickMood(float Dt);
	/** He has just seen something and stands there. */
	bool IsShaken() const;
	static void Speaks(UWorld* W, bool bDad, int32 Chars);
	void PoseFace(const TArray<FTransform>& BodyComp);
	static class USkinnedMeshComponent* MakeFaceLead(AActor* Owner, class USkinnedMeshComponent* BodySkin, USkeletalMeshComponent* FaceC, const TArray<FTransform>* Fixed);
	UPROPERTY() TObjectPtr<class USkinnedMeshComponent> FaceLead;
	FVector WitnessAt = FVector::ZeroVector;
	FVector2D Glance = FVector2D::ZeroVector, EyeLook = FVector2D::ZeroVector;
	float FaceNow[6] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float MoodHp = -1.f, MoodEnd = 0.f, NextMood = 0.f, NextVoice = 0.f, VoiceFree = 0.f, NextIdle = 0.f, NextPain = 0.f, NextWitness = 0.f, WitnessBad = 0.f;
	float FaceAt = 0.f, VoiceAt = -99.f, TalkAt = -99.f, NextBlink = 0.f, BlinkAt = -9.f, NextGlance = 0.f;
	uint8 MoodLost = 0, SeenVoice = 0, SeenTalk = 0;
	bool bMoodDead = false;
	// ---- v15.8 (HumanFlesh.cpp)
	UPROPERTY(Replicated) FHumanFlesh FleshNet;
	void TickFlesh(float Dt);
	void Ignite(const TCHAR* Why);
	bool BladeHit(class AHumanWeapon* Wp, const FVector& A0, const FVector& B0, const FVector& A1, const FVector& B1, float Dt);
	void CutAt(int32 Seg, const FVector& At, const FVector& Dir, const FVector& Along, float S, bool bStab, AController* By);
	bool HasSeg(int32 Seg) const;
	// ---- v15.18 (HumanWeight.cpp): rigid bodies while he is down
	UPROPERTY() TObjectPtr<class AHumanBodies> Bodies;
	/** The last blow: where it met him and which way, for the fall that may follow. */
	FVector BlowAt = FVector::ZeroVector, BlowDir = FVector::ZeroVector;
	float BlowTime = -10.f, BlowHard = 0.f;
	void RagBodies(float Dt);
	void EndBodies();
	FVector RagLastV[FHumanRag::N];
	/** Getting up: how he lay (every part from the one it hangs on), the pelvis in the world; through one knee to his feet. */
	FQuat LayLocal[HumanSeg::Count];
	FTransform LayPel;
	bool bLay = false;
	void RiseLayer(const FTransform& Body, const FVector* S0, const FQuat* Q0);
	// ---- v15.17 (HumanCarve.cpp): cut anywhere
	TSharedPtr<struct FHumanCarve> Carve;
	UPROPERTY() TObjectPtr<class UProceduralMeshComponent> CarveMesh;
	bool CarveReady();
	void CarvePose(bool bForce);
	bool CarveLocal(const FVector& At, const FVector& N, uint8 Reg, int32 BaseId);
	void CarveReset();
	void TakeSkirt(const TArray<FTransform>& C);
	UFUNCTION(NetMulticast, Reliable) void MulticastCarve(FVector_NetQuantize10 At, FVector_NetQuantizeNormal N, uint8 Reg, int32 BaseId);
	bool CarveAt(uint8 Reg, const FVector& At, const FVector& N, const FVector& Dir, AController* By);
	bool KerfAt(int32 Seg, const FVector& At, const FVector& N, const FVector& Dir, float Cm, AController* By);
	void AfterLimbs(uint8 New, const FVector& At, const FVector& Dir);
	static void HairOn(AActor* Owner, USceneComponent* Parent, uint8 InFig, const TArray<FTransform>& Pose, const FTransform& Rel);
	/** The blade that is in him: how deep it went (cm), across what. */
	float CutCm = 0.f;
	FVector CutN = FVector::UpVector;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> FleshMid;
	struct FRun { TWeakObjectPtr<class UMaterialInstanceDynamic> Mid; float Start = 0.f, Time = 4.f; };
	TArray<FRun> Runs;
	FVector CutAlong = FVector::UpVector, BladeA[2] = { FVector::ZeroVector, FVector::ZeroVector }, BladeB[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float NextFlesh = 0.f, NextIgnite = 0.f, BurnFor = 0.f, FlameAcc = 0.f, FleshDry = 0.f;
	/** [V]: out of his own eyes. */
	bool bFirstPerson = false;
	float EyesK = 0.f;
	float CamArmZ = 1400.f;
	/** The camera's own height, eased: steps up, wobbling furniture underfoot do not jerk the picture. */
	float CamZ = 0.f; bool bCamZ = false;
	/** v15.16: an open cabinet door or a thing in the air between his head and the camera is not drawn (its shadow stays). */
	void ClearView();
	TArray<TWeakObjectPtr<UPrimitiveComponent>> InTheWay;
	float ArmK = 1.f;   // how much of the arm there is room for behind him
	FVector EyeLocal = FVector::ZeroVector;
	void ToggleEyes();
	/** The hand is led by the mouse (a button held): degrees off the view. The faster it is thrown, the harder it lands. */
	FVector2D HandAim = FVector2D::ZeroVector;
	bool LeadsHand() const;
	/** Server: this hand is led by the mouse now. */
	bool LeadsHandNow(int32 Side) const { return (HandBits >> (Side + 4)) & 1; }
	void SwingHands(float Dt);
	FVector SwPrev[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float SwCool[2] = { 0.f, 0.f };
	float SwSince[2] = { -1.f, -1.f };
	FVector2D DevMouse = FVector2D::ZeroVector;
	float DevMouseUntil = -1.f;
	/** AI: only ants are gripped (HumanMind.cpp). */
	bool bGripAnts = false;
	// ---- v15.6 (HumanMind.cpp): what else ants can do to him (server)
	void TickPlots(float Dt);
	void BiteSpecials(int32 Seg, const FVector& At, float Damage);
	void StartBleed(float Rate, int32 Seg);
	void Shock(float Damage, const TCHAR* Why);
	/** Health lost a second, dying down by itself. */
	float Bleed = 0.f;
	int32 BleedSeg = 0;
	float NeckHurt = 0.f, NextEyes = 0.f, NextPlot = 0.f, NextSpurt = 0.f;
	/** The AI swings at everything, the family too (blinded). */
	bool bWild = false;
	/** Bits: HumanGore::ELimb. */
	UPROPERTY(ReplicatedUsing = OnRep_LostLimbs) uint8 LostLimbs = 0;
	UFUNCTION() void OnRep_LostLimbs();
	bool HasArm(int32 Side) const { return !((LostLimbs >> Side) & 1) && !((OpenBreak >> Side) & 1); }
	int32 LostLegs() const { return ((LostLimbs >> 2) & 1) + ((LostLimbs >> 3) & 1); }
	/** The piece of the MetaHuman's skin that goes with a limb, hung on Parent (HumanMeta.cpp). */
	static void BuildMetaLimb(AActor* Owner, USceneComponent* Parent, uint8 Limb, uint8 InFig, const FQuat& Q, const FVector& Mid);
	void TryPunch(int32 Side, const FVector& Point);
	void ReleaseGrip(int32 Side, const FVector& Fling);
	bool IsGripping() const { return Grips[0].Type != FGrip::None || Grips[1].Type != FGrip::None; }
	void Hop();
	FVector HandNow(int32 Side) const;
	virtual void Landed(const FHitResult& Hit) override;
	float RagMin = 0.f;
	/** Server: a hit on the body (every machine sees it): Dir world, Strength 0..1+, Kind 0 a bump, 1 a recoil, 2 a stagger, 3 a hand jerked (Side in Kind 3/4). */
	void Jolt(const FVector& Dir, float Strength, uint8 Kind);
	/** (v14.34) Server: a player Human's blow lands on the family (they reel and go down) and the pets (they are sent sliding). */
	int32 HitHousehold(const FVector& P, float Radius, const FVector& Dir, float S);
	/** Where the kick lands (in front of him, shin high). */
	FVector KickPoint() const;
	/** The aimed stomp: Point clamped to where a foot gets (and which foot). The HUD marks it. */
	FVector StompAimFrom(const FVector& Point, int32& OutLeg) const;
	/** Dev (-AntDo): the player's keys and movement for a scripted Human (hin ...). */
	static bool HeavyDevCommand(class AAntKitchenGameMode* GM, const TArray<FString>& A);
	/** Q on the keyboard: the player controller has Q for the squad; it hands it over when the pawn is the Human. */
	void OnThrowPressed();
	/** Dev: scripted input (forward / right -1..1) as if the player held the keys. */
	FVector2D DevInput = FVector2D::ZeroVector;
	float DevInputUntil = -1.f;

	// ---- The family: grandma and the kid are this same jointed figure with their own tables, size and habits (FolkCharacters.h) ----
	/** HumanFig: who wears the figure. Set in the constructor of the subclass (InitFigure). */
	uint8 Fig = HumanFig::Dad;
	/** The whole figure's size on top of its model (the Dad 1). */
	float FigScale = 1.f;
	/** The family: what they are looking at (zero: nothing in particular). The head turns to it before the body does. */
	UPROPERTY(Replicated) FVector_NetQuantize FolkLook;
	/** The left hand is held up in front with something small in its fingers (the kid carrying an ant). */
	UPROPERTY(Replicated) bool bCarryPose = false;
	float GetStompRadius() const { return StompRadius * FigScale; }
	float FeetZ() const;
	/** Server: runs about with the hands in the air for that long (the kid, bitten). */
	void Panic(float Seconds);

	/** Server: something heavy landed on him. He reels for a moment (there is a cooldown) and gets angrier. False = no effect. */
	bool Stun(float Seconds, class AAntCharacter* By, const FString& What, uint8 Kind = 0);
	bool IsStunned() const { return bStunned; }

	// ---- Slipping on a puddle (KitchenSlick.h) ----
	/** Server: his feet go out from under him at At (a puddle). Chance 0..1; bForce ignores the chance and the 45 s rest. True if he falls. */
	bool TrySlip(const FVector& At, float Chance, bool bForce = false, AActor* By = nullptr);
	/** Down on the floor after a slip (from the slip until he stands again): no walking, no attacks. */
	bool IsDown() const;
	/** After a fall: one hand on his back, slow (every machine, from the replicated time). */
	bool HasBackAche() const;
	/** Server: down on his haunches wiping the floor at Point with the towel. */
	void PlayWipe(const FVector& Point, float Seconds);
	bool IsWiping() const;
	/** Server world time until which his back hurts. */
	UPROPERTY(Replicated) float BackAcheUntil = -100.f;
	/** A towel in the left hand (he is about to wipe a puddle). */
	UPROPERTY(Replicated) bool bTowel = false;
	/** Level v3: the routine step and the reaction to a mess (NpcRoutine.h), replicated. */
	UPROPERTY(Replicated) FNpcTask Task;
	/** Server: stands at a chore with the hands busy (HumanBusy) facing Target. */
	void PlayBusy(uint8 Busy, const FVector& Target);
	/** Server: whatever the body is doing for the routine stops (up from a seat, hands down). */
	void EndBusy();
	bool IsBusyPose() const { return Act.Kind == HumanAct::Busy; }
	/** Server: sit down onto Seat (world, the seat's top) facing Yaw: the feet go in front of it (teleported: the capsule may stand in the furniture while seated). */
	void SitAt(const FVector& Seat, float Yaw, uint8 How);
	/** Server, level v3: in a sticky pool (cola, jam): slow and loud steps. */
	float StickyK = 1.f;
	/** Server: out of the flat (the rubbish), hidden with no collision; false puts him back at At. */
	void SetAway(bool bAway, const FVector& At);
	bool IsAway() const { return bAway; }
	/** Where he stood before he sat down (the AI steps back there once he is up). */
	FVector SitFrom = FVector::ZeroVector;
	/** Local: the hall door's leaf, eased (the Dad only); the last routine state logged on this machine. */
	float HallDoorK = 0.f;
	uint8 LoggedStep = 254, LoggedPhase = 254, LoggedReact = 254;
	/** Server: the puddle he slipped in (the AI goes and wipes it). */
	TWeakObjectPtr<class AKitchenSlick> SlippedOn;
	/** Server: not before this world time again (45 s after he is up). */
	float NextFallTime = 0.f;
	/** The world time on this machine: the server's clock on clients. */
	float NetNow() const;
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.f) override;
	UPROPERTY(ReplicatedUsing = OnRep_KnockedOut) bool bStunned = false;
	/** Where the sole of that foot is right now: a squashed ant rides on it. */
	FVector GetSoleLocation(int32 Leg) const;
	/** What squashed the ant just now: 0 / 1 a slipper, 2 the bare left palm, 3 the rolled newspaper. The pancake sticks to it (GetSoleLocation takes the same number). */
	uint8 GetLastStompLeg() const;

	// ---- The jointed body (HumanBody.h / HumanBody.cpp) ----
	/** What his body is doing, since when and at what. Replicated (only when it changes): late joiners see the right pose. */
	UPROPERTY(Replicated) FHumanActState Act;
	/** How he takes a stun: 0 it landed on his head (he reels, holding it), 1 on his foot (he hops, holding it). */
	UPROPERTY(Replicated) uint8 StunKind = 0;
	bool HasJointedBody() const { return bNewBody; }
	/** Seconds since the current action started (the server's clock on every machine). */
	float ActTime() const;
	/** Server: the left hand goes out to a handle or a switch at Point (the caller does the thing HumanAct::ReachTouch later). */
	void PlayReach(const FVector& Point);
	/** Server: crouch and peer under the furniture at Point for Seconds. */
	void PlayPeer(const FVector& Point, float Seconds);
	bool IsPeering() const;
	void StopPeer();
	/** One thing at a time: a stomp, a swat, a grab or a throw that has not landed yet keeps the body busy. */
	bool IsBodyBusy() const;
	/** Bent down to the floor with a hand out (slap, grab, reach): the AI stands still until he is up again. */
	bool IsRooted() const;
	/** The middle of a palm right now. 0 left, 1 right. */
	FVector GetPalmLocation(int32 Side) const;
	class UStaticMeshComponent* GetSegment(int32 Seg) const { return Segs.IsValidIndex(Seg) ? Segs[Seg] : nullptr; }
	/** Dev (-AntDo): hold the current action at this many seconds from its start (< 0: let go). */
	float DevFreezeAt = -1.f;
	/** Dev: a puppet for screenshots. The AI leaves him alone; DevWalk is where he walks to (zero: stands). */
	bool bDevPuppet = false;

	/** The cover rule (level v2). True where an ant is out of his reach whoever plays him: inside the fridge, the oven, under
	 *  the sink, in the corridor behind the cabinets, behind a shut door, and in every designed hiding place of the level
	 *  (LevelV2::CoverAt). His AI does not pick such an ant; his stomp, floor slap and newspaper do not hurt it. */
	static bool InCover(const UWorld* World, const FVector& P);
	bool bLetThrough = false;
	float StepOverAt = 1.f;
	FVector DevWalk = FVector::ZeroVector;
	float DevWalkScale = 1.f;
	virtual void DevAct(const FString& What, const FVector& Target);
	FString DevDescribe() const;

	/** Server: start a stomp with leg 0 (left) / 1 (right), -1 = alternate. */
	void TryStomp(int32 Leg = -1);
	/** Server: rolled newspaper slap at a point (walls, tables, anywhere in reach). Force: -1 by height, 0 the bare palm, 1 the newspaper. */
	void TrySwat(const FVector& Point, int32 Force = -1);
	/** Server: grab the food nearest to Point, or throw what's in the hand along Dir. */
	void GrabOrThrow(const FVector& Point, const FVector& Dir);
	UPROPERTY(Replicated) class AKitchenLoot* Held = nullptr;
	UPROPERTY(Replicated) float SwatReadyTime = 0.f;
	static constexpr float SwatRadius = 300.f;
	static constexpr float SwatRange = 3200.f;

	/** Server: shake off every ant/spider crawling on the body (AI does it on its own, a player presses F). */
	void TryShakeOff();
	UPROPERTY(Replicated) float ShakeReadyTime = 0.f;
	/** Ants (and the spider) crawling on the Human right now. */
	int32 CountClimbers() const;

	/** Server: turn the bug spray on/off. */
	void SetSpraying(bool bOn);
	/** Server: full heal + teleport (new round). */
	void ResetHuman(const FVector& Location);

	FVector GetSprayOrigin() const;
	FVector GetSprayDirection() const;
	FVector GetStompPoint(int32 Leg) const;
	bool IsKnockedOut() const { return bKnockedOut; }
	FString GetDisplayName() const;

protected:
	/** For the constructors of the family: the figure's own capsule, size and speed. */
	void InitFigure(uint8 InFig);
	/** Server: the family are hurt (an ant bit an ankle). They do not get knocked out by it: they react. */
	virtual void OnFolkHurt(float Damage, AController* By) {}
	void StartAct(uint8 Kind, uint8 Arg, const FVector& Target);
	/** One component per HumanSeg, made in the constructor: a base ants ride needs the same name on every machine. */
	UPROPERTY(VisibleAnywhere) TArray<UStaticMeshComponent*> Segs;
	bool bNewBody = false;
	FHumanRig Rig;
	UPROPERTY() USceneComponent* SwatterPivot = nullptr;
	UPROPERTY() USceneComponent* BroomPivot = nullptr;
	UPROPERTY() TArray<UStaticMeshComponent*> NeedleArt;
	/** Level v3, the routine's things in the hands (local): 0 the rubbish bag, 1 a ladle, 2 a phone, 3 a watering can, 4 a dustpan, 5 a plate, 6 a crayon. */
	UPROPERTY() TArray<UStaticMeshComponent*> PropArt;
	void BuildRoutineProps();
	void ShowRoutineProps();
	bool bAway = false;
	FVector AwayFrom = FVector::ZeroVector;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void TurnRate(float Value);
	void LookUpRate(float Value);
	void OnStompPressed();
	void OnSprayPressed();
	void OnSprayReleased();

	UFUNCTION(Server, Reliable) void ServerStomp();
	UFUNCTION(Server, Reliable) void ServerSetSpray(bool bOn);
	UFUNCTION(Server, Reliable) void ServerSwat(FVector_NetQuantize Point);
	UFUNCTION(Server, Reliable) void ServerGrabOrThrow(FVector_NetQuantize Point, FVector_NetQuantizeNormal Dir);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSwat(FVector_NetQuantize Point);
	void OnSwatPressed();
	void OnGrabPressed();
	void OnShakePressed();
	UFUNCTION(Server, Reliable) void ServerShake();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShake();
	bool AimPoint(FVector& OutPoint, FVector& OutDir) const;

	// ---- the player's keys (HumanPhys.cpp)
	void OnFirePressed();
	void OnFireReleased();
	void OnJumpPressed();
	void OnJumpReleased();
	void OnKickPressed();
	void OnSprintPressed();
	void OnSprintReleased();
	float FireDownAt = -1.f;
	float JumpDownAt = -1.f;
	bool bJumpFired = false;
	UFUNCTION(Server, Reliable) void ServerSwing(FVector_NetQuantize Point, float Charge);
	UFUNCTION(Server, Reliable) void ServerCharge(bool bOn);
	UFUNCTION(Server, Reliable) void ServerStompAt(FVector_NetQuantize Point);
	UFUNCTION(Server, Reliable) void ServerJumpStomp();
	UFUNCTION(Server, Reliable) void ServerKick();
	UFUNCTION(Server, Reliable) void ServerThrow(FVector_NetQuantizeNormal Dir);
	UFUNCTION(Server, Reliable) void ServerSprint(bool bOn);
	/** The owner's machine moves a player Human (client-authoritative movement): the reel back is applied there. */
	UFUNCTION(Client, Reliable) void ClientStagger(FVector_NetQuantize10 Vel, float Seconds);
	UFUNCTION(NetMulticast, Unreliable) void MulticastJolt(FVector_NetQuantizeNormal Dir, float Strength, uint8 Kind);

	// ---- the live body (HumanRag.cpp)
	void RagLayer(float Dt);
	void EndRag();
	void RagGetUp();
	FVector RagStandSpot(const FVector& From) const;
	void RagImpact(int32 P, const FHitResult& Hit, const FVector& Vel, const FVector& N, float Vn);
	void HeadBang(float Vn, const FVector& N);
	void TickHands(float Dt);
	bool TryGrip(int32 Side, const FVector& Goal);
	float GripKg(const AActor* A) const;
	void ApplyHands(uint8 Bits, const FVector& L, const FVector& R, const FVector& In);
	void HandPressed(int32 Side);
	void HandReleased(int32 Side);
	void OnLeftPressed() { HandPressed(0); }
	void OnLeftReleased() { HandReleased(0); }
	void OnRightPressed() { HandPressed(1); }
	void OnRightReleased() { HandReleased(1); }
	void OnToolNext();
	void OnToolPrev();
	void OnDivePressed();
	void OnStompAimed();
	UFUNCTION(Server, Unreliable) void ServerHands(uint8 Bits, FVector_NetQuantize L, FVector_NetQuantize R, FVector_NetQuantizeNormal In);
	UFUNCTION(Server, Reliable) void ServerPunch(uint8 Side, FVector_NetQuantize Point);
	UFUNCTION(Server, Reliable) void ServerSetTool(uint8 New);
	UFUNCTION(Server, Reliable) void ServerDive(FVector_NetQuantizeNormal In);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPunch(uint8 Side, FVector_NetQuantize To);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSlam(FVector_NetQuantize At, float K);
	void TickGore(float Dt);
	void ShowMetaHead(bool bShow);
	UFUNCTION(NetMulticast, Unreliable) void MulticastWound(uint8 Seg, FVector_NetQuantize100 Local, FVector_NetQuantizeNormal In, uint8 Kind, float Size, FVector_NetQuantizeNormal Along);
	UFUNCTION(NetMulticast, Unreliable) void MulticastBlood(FVector_NetQuantize At, FVector_NetQuantizeNormal Dir, uint8 Amount);
	UFUNCTION(NetMulticast, Reliable) void MulticastClean();
	UPROPERTY() TArray<class UDecalComponent*> Wounds;
	UPROPERTY() UStaticMeshComponent* Stumps[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
	uint8 ShownLost = 0;
	float LimbHurt[5] = { 0.f, 0.f, 0.f, 0.f, 0.f };
	float FinishHurt = 0.f, NextWound = 0.f, BleedClock = 0.f, PoolSize = 0.f;
	FVector PoolAt = FVector::ZeroVector;
	int32 KoCount = 0;
	FVector RagFrom = FVector::ZeroVector;
	FVector RagInput = FVector::ZeroVector;
	bool bRagPass = false, bRagWish = false;
	float PunchAt[2] = { -10.f, -10.f };
	FVector PunchTo[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float NextPunch[2] = { 0.f, 0.f }, NextGripTry[2] = { 0.f, 0.f };
	float HandDownAt[2] = { -1.f, -1.f };
	float NextHandSend = 0.f;
	float FaceCamUntil = 0.f;
	uint8 SentBits = 0;
	float DevHandUntil = -1.f;
	uint8 DevHandBits = 0;
	FVector DevHandGoal[2] = { FVector::ZeroVector, FVector::ZeroVector };

	// ---- the heavy body, every tick (HumanPhys.cpp)
	void TickHeavyBody(float Dt);
	/** Server: what his body runs into (furniture, chairs, food, fixtures): shoved by his momentum, or he reels back. */
	void BodyContacts(float Dt);
	/** Server: the thrown things in flight (food, the weapon): what they hit. */
	void TickThrown(float Dt);
	void DoKickImpact();
	void DoJumpImpact();
	/** Server: things on the floor/tables round P jump; light ones hop, pieces are shoved out radially (stomps). */
	void Shockwave(const FVector& P, float Radius, float Power, const TCHAR* Why);
	/** Local: the camera of the one who plays him (sway, bob, the run's FOV). */
	void TickCamera(float Dt);
	/** Local, dev: -AntHumanDo="t:op;..." presses the local player's Human keys (any machine; HumanPhys.cpp). */
	void TickKeyScript();
	float KeyFireUpAt = -1.f;
	float KeyJumpUpAt = -1.f;
	/** Local, PoseBody: the semi-ragdoll springs. */
	void TickPhysLayer(float Dt, const FTransform& Body);
	/** The stomp's landing point (server): the aimed one, or GetStompPoint. */
	FVector StompAim = FVector::ZeroVector;
	FVector PendingAim = FVector::ZeroVector;
	bool bPendingAim = false;
	/** The next TrySwat's Act.Arg: bits 0-1 the combo's blow, bit 2 charged (see SwingWindK). */
	uint8 SwingArg = 0;
public:
	/** The wind-up of a swing with Act.Arg A, times the weapon's own: charged longer, the combo's follow-ups quicker. */
	static float SwingWindK(uint8 A) { return (A & 4) ? 1.35f : (A & 3) ? 0.8f : 1.f; }
protected:
	FVector PrevBodyVel = FVector::ZeroVector;
	float PrevBodySpeed = 0.f;
	TMap<TWeakObjectPtr<UObject>, float> ContactCool;
	float NextContactLog = 0.f;
	struct FThrownThing { TWeakObjectPtr<AActor> What; float Until = 0.f; FVector LastVel = FVector::ZeroVector; float Kg = 1.f; };
	TArray<FThrownThing> ThrownThings;
	uint8 Combo = 0;
	float ComboUntil = 0.f;
	float CamBob = 0.f;
	float BaseFov = 90.f;
	FVector BaseSocket = FVector::ZeroVector;
	bool bCamInit = false;
	float LastSprintSent = -1.f;
	float NextHandJolt = 0.f;
	float NextStaggerAt = 0.f;
	float BlockArmedUntil = 0.f;
	float BlockSpeed = 0.f;
	FVector BlockDir = FVector::ZeroVector;
	FVector BlockPoint = FVector::ZeroVector;
	int32 BumpCount = 0;
	UFUNCTION(NetMulticast, Unreliable) void MulticastStomp(uint8 Leg);
	UFUNCTION() void OnRep_KnockedOut();
	UFUNCTION() void OnRep_Rage();

private:
	// ---- the jointed body ----
	void SetupJointedBody();
	/** The Dad's skinned MetaHuman body that is drawn over the hidden segments (HumanMeta.cpp). Cosmetic, local. */
	void SetupMetaBody();
	void PoseMetaBody();
	/** v15.14: Grandma's housecoat and glasses over the MetaHuman body. */
	void BuildGranWear();
	void PoseGranWear(const TArray<FTransform>& C);
	bool FaceEyes(FVector* Out) const;
	UPROPERTY() class UProceduralMeshComponent* GranSkirt = nullptr;
	UPROPERTY() class UProceduralMeshComponent* GranGlasses = nullptr;
	UPROPERTY() UPoseableMeshComponent* MetaBody = nullptr;
	UPROPERTY() TArray<USkeletalMeshComponent*> MetaParts;
	UPROPERTY() TArray<UPrimitiveComponent*> MetaHair;
	void BuildHeldThings();
	/** Places every segment for this frame. Runs on every machine, the server too: ants ride the same pose. */
	void PoseBody(float DeltaSeconds);
	/** Cosmetic, local: the spray cloud and hiss, what is shown in the hands. */
	void BodyEffects(float DeltaSeconds);
	void OnFootfall(int32 Leg, float Strength);
	/** Server: a foot came down (Leg) - in a puddle? */
	void CheckSlip(int32 Leg, bool bAttack);
	/** Server: the back hits the floor: ants under him squashed, the rest thrown, things on the low surfaces nearby jump. */
	void DoFallImpact();
	float FallImpactAt = -1.f;
	float LocalFallFx = -100.f;   // cosmetic: the Act.Start whose landing has been shown here
	UPROPERTY() UStaticMeshComponent* TowelArt = nullptr;
	FTransform BodyFrame() const;
	/** The nozzle of the spray can when the arm is out, body space: where the cloud and the damage cone start. */
	FVector SprayNozzleBody() const;
	FVector SwatHitPoint = FVector::ZeroVector;
	FTimerHandle GrabTimer;
	FTimerHandle ThrowTimer;

	void BuildBody();
	void DoStompImpact();
	void DoSprayDamage(float Dt);
	void KnockOut(AController* By);
	void UpdateVisuals(float DeltaSeconds);
	/** Sets up the body model + its climbable collision (on every machine, the server too). */
	void SetupBody();
	/** Waddle / stomp lean / knockout sway / shake of the body. Runs everywhere so ants ride the same pose. */
	void AnimateBody(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere) USpringArmComponent* SpringArm;
	UPROPERTY(VisibleAnywhere) UCameraComponent* Camera;
	UPROPERTY(VisibleAnywhere) USceneComponent* VisualRoot;

	UPROPERTY() TArray<USceneComponent*> LegPivots;
	UPROPERTY() TArray<USceneComponent*> ArmPivots;

	// Generated art: the whole body is one static model (no skeleton yet), a giant slipper slams for stomps.
	// Both are created in the constructor: the body is a moving surface ants ride on, and a base
	// must have a stable network name so the ant's position can replicate relative to it.
	UPROPERTY(VisibleAnywhere) USceneComponent* BodyPivot = nullptr;
	UPROPERTY(VisibleAnywhere) UStaticMeshComponent* BodyMesh = nullptr;
	USceneComponent* ModelPivot = nullptr;   // = BodyPivot once the model is loaded
	UPROPERTY() UStaticMeshComponent* SlipperArt = nullptr;
	UPROPERTY() UStaticMeshComponent* SprayArt = nullptr;
	FTransform SlipperFit;
	UPROPERTY() class UAudioComponent* SprayAudio = nullptr;
	UPROPERTY() UStaticMeshComponent* PaperArt = nullptr;
	FVector SwatPoint = FVector::ZeroVector;
	float SwatLocalStart = -100.f;
	/** Turn the model if it faces the wrong way (multiples of 90). */
	static constexpr float ModelYaw = 0.f;

	bool bStompPending = false;
	float StompImpactTime = 0.f;
	uint8 PendingLeg = 0;
	uint8 NextLeg = 0;
	float KnockoutEnd = 0.f;
	float StunEnd = 0.f;
	float NextStunTime = 0.f;
	float LastHurtTime = -100.f;
	float SprayAccum = 0.f;
	float SprayFxAccum = 0.f;   // cosmetic: the spray cloud
	float LocalStompStart = -100.f;
	uint8 LocalStompLeg = 0;
	float WalkPhase = 0.f;
	float PrevWalkPhase = 0.f;
	float ClimberTime = 0.f;          // server, AI: how long (weighted by count) ants have been on him
	float ShakeLocalStart = -100.f;
};
