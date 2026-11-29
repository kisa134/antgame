#pragma once

#include "CoreMinimal.h"
#include "AntTypes.generated.h"

class AActor;
class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;
class UMaterialInstanceDynamic;

/** Engine basic shapes we build everything from (no custom assets needed). */
UENUM()
enum class EAntShape : uint8
{
	Cube,
	Sphere,
	Cylinder,
	Cone
};

/** A rolled ant weapon. Looter-shooter style: rarity scales the stats. */
USTRUCT(BlueprintType)
struct FAntWeapon
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) uint8 Rarity = 0;        // 0 common .. 3 legendary
	UPROPERTY(BlueprintReadOnly) uint8 Archetype = 0;
	UPROPERTY(BlueprintReadOnly) float Damage = 12.f;
	UPROPERTY(BlueprintReadOnly) float FireRate = 4.f;     // shots per second
	UPROPERTY(BlueprintReadOnly) float ProjectileSpeed = 2600.f;
	UPROPERTY(BlueprintReadOnly) float Spread = 1.5f;      // degrees
	UPROPERTY(BlueprintReadOnly) uint8 Pellets = 1;
	UPROPERTY(BlueprintReadOnly) float Gravity = 0.15f;
	UPROPERTY(BlueprintReadOnly) float Splash = 0.f;       // radius, 0 = none
	UPROPERTY(BlueprintReadOnly) float Size = 0.12f;       // visual scale of the blob
	UPROPERTY(BlueprintReadOnly) bool bBounce = false;
	UPROPERTY(BlueprintReadOnly) bool bWeb = false;        // spider silk: sticks targets in place
};

/** Ant classes (castes). */
UENUM(BlueprintType)
enum class EAntClass : uint8
{
	Worker,     // Фуражир: strong carrier, fast trails
	Soldier,    // Солдат: tanky, hits hard
	Scout,      // Разведчик: fast, jumps high, weak
	Nurse,      // Бочка: heals nearby allies
	Sapper,     // Сапёр: fasteners, cloth, the inside of people (docs/FIGHTER.md)
};

struct FAntClassDef
{
	const TCHAR* Name = TEXT("");
	float Strength = 10.f;     // how much weight it can carry alone
	float Health = 100.f;
	float Speed = 1.f;         // walk speed multiplier
	float JumpZ = 620.f;
	float Damage = 1.f;        // weapon damage multiplier
	float BodyScale = 1.f;
	float HealRadius = 0.f;    // > 0: heals allies around
	float HealPerSec = 0.f;
};

/** A piece of food lying in the kitchen. */
struct FAntFoodDef
{
	FString Name;
	int32 Value = 5;
	int32 Weight = 1;
	FLinearColor Color = FLinearColor::White;
	EAntShape Shape = EAntShape::Sphere;
	FVector Scale = FVector(0.2f);
};

namespace AntKit
{
	/** The ant is ~8 mm: a second shrink of the 0.48 ant. Body-sized distances tuned for it are multiplied by this. */
	constexpr float AntShrink = 0.33f;
	/** Speeds shrink less than the body (~2x a real ant), jumps by sqrt (height ~ v^2). */
	constexpr float SpeedK = 0.6f;
	constexpr float JumpK = 0.58f;

	ANTKITCHEN_API UStaticMesh* ShapeMesh(EAntShape Shape);
	ANTKITCHEN_API UMaterialInstanceDynamic* Paint(UStaticMeshComponent* Comp, const FLinearColor& Color);

	/** Creates, attaches and registers a colored shape. Scale is relative to a 100-unit shape. */
	ANTKITCHEN_API UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, EAntShape Shape,
		const FVector& Loc, const FVector& Scale, const FLinearColor& Color,
		const FRotator& Rot = FRotator::ZeroRotator, bool bCollision = false, bool bStatic = false);

	ANTKITCHEN_API USceneComponent* AddPivot(AActor* Owner, USceneComponent* Parent, const FVector& Loc,
		const FRotator& Rot = FRotator::ZeroRotator);

	ANTKITCHEN_API FLinearColor RarityColor(int32 Rarity);
	ANTKITCHEN_API FString RarityName(int32 Rarity);
	ANTKITCHEN_API FAntWeapon StarterWeapon();
	ANTKITCHEN_API FAntWeapon RollWeapon(int32 Rarity, FRandomStream& Rng);
	ANTKITCHEN_API FAntFoodDef RollFood(int32 Tier, FRandomStream& Rng);
	ANTKITCHEN_API float WeaponDps(const FAntWeapon& W);
	/** Big prizes placed between the nests: need 2-4 ants to carry (Index wraps). */
	ANTKITCHEN_API FAntFoodDef HeavyFood(int32 Index);
	ANTKITCHEN_API const FAntClassDef& ClassDef(EAntClass C);
	/** Team colors: 0 = player colony (black), 1 = rival fire ants (red). */
	ANTKITCHEN_API FLinearColor TeamColor(uint8 Team, int32 Index);
}

/** Sound effects (generated WAVs in /Game/Sounds). */
namespace AntSfx
{
	enum EId : uint8 { Spit, Splat, Hit, Crit, Kill, Grab, Drop, Deliver, Crunch, Stomp, Spray, Squish, Jump, Zap, Sizzle, Splash, Rage, Bite, Buzz, Web, Hiss, Step, Ambience,
		Swat, HumanStep, Faucet, FridgeDoor, Toaster, ArmyMarch, ArmyCharge, PickupGear, Legendary, SpiderStep, HumanPanic,
		StepWood, StepMetal, StepFabric, StepSoil, StepGrass, Count };
	/** Footstep id for the surface the foot is on (components tagged Surf_* by the kitchen builder; default: hard tile). */
	ANTKITCHEN_API uint8 StepFor(const class UPrimitiveComponent* Surface);
	/** KAN-45: the same, where the foot lands: one floor slab of a lab flat wears a different finish in every room. */
	ANTKITCHEN_API uint8 StepFor(const class UPrimitiveComponent* Surface, const FVector& At);
	ANTKITCHEN_API class USoundBase* Get(uint8 Id);
	/** Shared distance falloff for looping world sounds. */
	ANTKITCHEN_API class USoundAttenuation* Attenuation();
	/** Local: plays at a world location with distance falloff. */
	ANTKITCHEN_API void Play(const UObject* WorldContext, uint8 Id, const FVector& Location, float Volume = 1.f, float Pitch = 1.f);
	/** Local: plays without position (UI). */
	ANTKITCHEN_API void Play2D(const UObject* WorldContext, uint8 Id, float Volume = 1.f, float Pitch = 1.f);
	/** Server: everyone hears it. */
	ANTKITCHEN_API void Everyone(const UObject* WorldContext, uint8 Id, const FVector& Location, float Pitch = 1.f);
}

/**
 * Generated art (Meshy) imported to /Game/Meshy/<Name>/<Name>.
 * Everything falls back to engine shapes when an asset is missing.
 */
namespace AntArt
{
	struct FPart
	{
		UStaticMesh* Mesh = nullptr;
		class UMaterialInterface* Material = nullptr;
		FBox Bounds = FBox(ForceInit);
		int32 LongAxis = 0;              // 0 X, 1 Y, 2 Z: the axis the part is longest along
		bool IsValid() const { return Mesh != nullptr; }
	};

	/** Loads (and caches) /Game/Meshy/<Name>/<Name> with MI_<Name without SM_>. */
	ANTKITCHEN_API const FPart& Get(const TCHAR* Name);

	/** Rotation that turns the part's long axis into +X (bFlip: into -X). */
	ANTKITCHEN_API FQuat AxisFix(const FPart& P, bool bFlip);

	/**
	 * Place a part so its long axis spans A -> B (in the parent's space if bRelative, else world),
	 * Up chooses the roll, Thickness is the size across.
	 */
	ANTKITCHEN_API void PlaceAlong(USceneComponent* C, const FPart& P, const FVector& A, const FVector& B, const FVector& Up,
		float Thickness, bool bFlip, bool bRelative);

	/** Relative transform that fits the part centered at Center with its longest side = Length, long axis along +X. */
	ANTKITCHEN_API FTransform Fit(const FPart& P, const FVector& Center, float Length, bool bFlip, const FRotator& Extra = FRotator::ZeroRotator);

	/** Transform that stretches the part to fill the box Min..Max (parent space), after turning it by Yaw (multiples of 90). */
	ANTKITCHEN_API FTransform FitBox(const FPart& P, const FVector& Min, const FVector& Max, float Yaw = 0.f);

	/** Creates a static mesh component showing the part (no collision). */
	ANTKITCHEN_API UStaticMeshComponent* AddArt(AActor* Owner, USceneComponent* Parent, const FPart& P);

	/** Adds the art stretched into the box (parent space). nullptr if the asset is missing. */
	ANTKITCHEN_API UStaticMeshComponent* Dress(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, const FVector& Min, const FVector& Max, float Yaw = 0.f, bool bSolid = true);
	/** Real collision from the model's own triangles: ants crawl on exactly what you see. */
	ANTKITCHEN_API void MakeSolid(UStaticMeshComponent* C);

	/**
	 * Like Dress, but turns the part (0 or 90 degrees) so its thin side matches the box's thin side
	 * (doors, panels), then by ExtraYaw (use 180 if it faces the wrong way). Inflate grows the box.
	 */
	ANTKITCHEN_API UStaticMeshComponent* DressAuto(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, const FVector& Min, const FVector& Max, float ExtraYaw = 0.f, float Inflate = 0.f, bool bSolid = true);
	/** Hides the given placeholder shapes and turns their collision off (the solid art replaces them). */
	ANTKITCHEN_API void HideAll(std::initializer_list<UStaticMeshComponent*> Comps);

	/** Food art by loot name, or nullptr name if none. */
	ANTKITCHEN_API const TCHAR* FoodArtName(const FString& LootName);
}
