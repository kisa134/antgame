#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/PoseableMeshComponent.h"
#include "HumanGore.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;

/** v15.5: the gore of the adults of the flat (HumanGore.cpp): 0 none, 1 blood and bruises, 2 limbs come off too. -AntGore=N, the admin panel. The kid has none of it. */
namespace HumanGore
{
	ANTKITCHEN_API int32& Level();
	enum ELimb : uint8 { ArmL, ArmR, LegL, LegR, HeadOff, NumLimbs };
	/** The limb a segment belongs to (below the elbow, below the knee, the head), or -1. */
	int32 LimbOf(int32 Seg);
	/** The first and one past the last segment that go with a limb. */
	void SegsOf(int32 Limb, int32& First, int32& End);
	/** A splash on whatever is there (local). */
	void Splat(const UObject* Ctx, const FVector& At, const FVector& Normal, float Size, float Life = 240.f, bool bPool = false);
}

/** A skinned mesh whose bones are given in component space (so that a bone can be shrunk to nothing without its parents). */
UCLASS()
class ANTKITCHEN_API UHumanSkinComponent : public UPoseableMeshComponent
{
	GENERATED_BODY()
public:
	TArray<FTransform> Comp;
	virtual void RefreshBoneTransforms(FActorComponentTickFunction* TickFunction = nullptr) override;
};

/** A limb that came off: a physics body on the server, the same piece of the body on every machine. */
UCLASS()
class ANTKITCHEN_API AHumanGib : public AActor
{
	GENERATED_BODY()
public:
	AHumanGib();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_What) uint8 Limb = 255;
	UPROPERTY(Replicated) uint8 Fig = 0;
	UPROPERTY(Replicated) bool bSkin = false;
	UFUNCTION() void OnRep_What();
	/** Server: how big and heavy it is. */
	void Setup(uint8 InLimb, uint8 InFig, bool bInSkin);

	UPROPERTY(VisibleAnywhere) UCapsuleComponent* Body;

private:
	void Build();
	bool bBuilt = false;
	float NextDrip = 0.f;
	float Drips = 0.f;
};
