#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntGuts.generated.h"

class AHumanCharacter;
class UProceduralMeshComponent;

/** v15.17: a gut that falls out of a cut trunk: a rope of points under gravity with one end still inside. Made on every machine from the same start. */
UCLASS()
class ANTKITCHEN_API AAntGuts : public AActor
{
	GENERATED_BODY()
public:
	AAntGuts();
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Server. */
	static void Spill(AHumanCharacter* H, const FVector& At, const FVector& Side);

	UPROPERTY(Replicated) AHumanCharacter* From = nullptr;
	UPROPERTY(Replicated) FVector_NetQuantize At;
	UPROPERTY(Replicated) FVector_NetQuantizeNormal Side;
	UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* Mesh;

private:
	void Begin();
	void Draw(bool bNew);
	TArray<FVector> X, Old;
	TArray<float> Floor;
	FVector RootLocal = FVector::ZeroVector;
	float Still = 0.f, Clock = 0.f;
	int32 NextTrace = 0;
	bool bBegun = false;
};
