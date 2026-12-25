#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HumanBody.h"
#include "HumanWeight.generated.h"

class AHumanCharacter;
class UPhysicsConstraintComponent;
class UShapeComponent;
class UPhysicalMaterial;

#define ECC_HumanBody ECC_GameTraceChannel2

/**
 * v15.18: the weight of a falling body (HumanWeight.cpp). Fifteen rigid bodies of the engine, one for every part of him, joined by joints that
 * bend only the way a man's do, with muscles that hold for a moment and let go. Not drawn and not replicated: every machine has its own, the
 * server's pelvis is the one that counts. The 19 segments (what ants crawl on, what is drawn and cut) follow them. -AntOldRag: the points.
 */
UCLASS()
class ANTKITCHEN_API AHumanBodies : public AActor
{
	GENERATED_BODY()
public:
	enum EPart : uint8 { Pelvis, Belly, Chest, Head, UArmL, FArmL, HandL, UArmR, FArmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR, NumParts };

	AHumanBodies();

	/** Builds them in the standing pose, then puts them where the segments are. World transforms of the 19 segments, the velocity of the 18 points. */
	void Begin(AHumanCharacter* InMan, const FTransform* Seg, const FVector* PointVel);
	/** A blow: pushes the part nearest to At. DV: uu/s that the part gets (the rest is dragged along by the joints). */
	void Push(const FVector& At, const FVector& DV);
	void PushPart(int32 Part, const FVector& DV, const FVector& At);
	/** Before the physics step. Tone 0..1: how much of his muscles is left; Pose: what they try to do. */
	void Drive(float Dt, float Tone, uint8 Pose, const FVector& FallDir);
	/** Where the 19 segments are now. */
	void Read(FTransform* Seg) const;
	/** The 18 points (FHumanRag) and their velocities. */
	void Points(FVector* X, FVector* V) const;
	FVector PartVel(int32 Part) const;
	UShapeComponent* Part(int32 P) const { return Shapes[P]; }
	static int32 PartOfPoint(int32 Point);
	static int32 PartOfSeg(int32 Seg);
	/** A part that was cut off. */
	void Drop(int32 Part);
	bool Has(int32 P) const { return Shapes[P] != nullptr; }
	void MoveAll(const FVector& By);
	/** Something small near him is not to be landed on. */
	void MindSurroundings();
	float Lying() const { return StillFor; }

	enum EPose : uint8 { Limp, Brace, Curl, Crouch };

	UPROPERTY() TObjectPtr<AHumanCharacter> Man;

private:
	UFUNCTION() void OnHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
	UPROPERTY() TArray<TObjectPtr<UShapeComponent>> Shapes;
	UPROPERTY() TArray<TObjectPtr<UPhysicsConstraintComponent>> Joints;   // by the outer part
	UPROPERTY() TObjectPtr<UPhysicalMaterial> Skin;
	FTransform SegToShape[NumParts];      // the shape in the frame of its segment
	FVector RestOff[NumParts];            // the shape's middle from its joint, standing
	FVector PrevV[NumParts];
	FVector Good[NumParts];               // where its middle was last, on the right side of the floor and the walls
	/** Nothing of him goes through the floor, however hard he comes down. */
	void KeepOut();
	float FK = 1.f, StillFor = 0.f, NextMind = 0.f, WasTone = -1.f;
	uint8 WasPose = 255;
};
