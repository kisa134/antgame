#include "AntTypes.h"
#include "AntAudio.h"
#include "AntLabFinish.h"
#include "Engine/StaticMesh.h"
#include "Sound/SoundBase.h"
#include "Misc/PackageName.h"
#include "Sound/SoundAttenuation.h"
#include "Kismet/GameplayStatics.h"
#include "AntGameState.h"
#include "Map4Look.h"
#include "AntFood.h"
#include "Engine/World.h"
#include "Engine/CollisionProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "Engine/StaticMesh.h"

namespace AntKit
{

UStaticMesh* ShapeMesh(EAntShape Shape)
{
	static const TCHAR* Paths[] =
	{
		TEXT("/Engine/BasicShapes/Cube.Cube"),
		TEXT("/Engine/BasicShapes/Sphere.Sphere"),
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
		TEXT("/Engine/BasicShapes/Cone.Cone")
	};
	const int32 Index = FMath::Clamp((int32)Shape, 0, 3);
	if (Map4Look::Enabled())
	{
		if (UStaticMesh* M = Map4Look::Shape(Index)) { return M; }   // map v4: bevelled, UV'd, the same size and pivot
	}
	return LoadObject<UStaticMesh>(nullptr, Paths[Index]);
}

UMaterialInstanceDynamic* Paint(UStaticMeshComponent* Comp, const FLinearColor& Color)
{
	if (!Comp)
	{
		return nullptr;
	}
	if (Map4Look::Enabled())
	{
		if (UMaterialInstanceDynamic* M = Map4Look::Paint(Comp, Color))   // map v4: painted enamel / plastic, same "Color" parameter
		{
			Comp->SetMaterial(0, M);
			return M;
		}
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Comp);
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	Comp->SetMaterial(0, MID);
	return MID;
}

UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, EAntShape Shape, const FVector& Loc,
	const FVector& Scale, const FLinearColor& Color, const FRotator& Rot, bool bCollision, bool bStatic)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetMobility(bStatic ? EComponentMobility::Static : EComponentMobility::Movable);
	C->SetStaticMesh(ShapeMesh(Shape));
	if (Shape == EAntShape::Cylinder && Map4Look::Enabled() && FMath::Max(Scale.X, Scale.Y) <= 0.09f && Scale.Z >= 4.f * FMath::Max(Scale.X, Scale.Y))
	{
		if (UStaticMesh* T = Map4Look::Prop(TEXT("SM_M4_Thread"))) { C->SetStaticMesh(T); C->ComponentTags.AddUnique(TEXT("M4Thread")); }   // map v4: a thread is a thread
	}
	C->SetupAttachment(Parent);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	if (bCollision)
	{
		C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
	}
	C->SetCanEverAffectNavigation(false);
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	Paint(C, Color);
	return C;
}

USceneComponent* AddPivot(AActor* Owner, USceneComponent* Parent, const FVector& Loc, const FRotator& Rot)
{
	USceneComponent* P = NewObject<USceneComponent>(Owner);
	P->SetMobility(EComponentMobility::Movable);
	P->SetupAttachment(Parent);
	P->SetRelativeLocationAndRotation(Loc, Rot);
	P->RegisterComponent();
	Owner->AddInstanceComponent(P);
	return P;
}

FLinearColor RarityColor(int32 Rarity)
{
	switch (Rarity)
	{
	case 1: return FLinearColor(0.10f, 0.45f, 1.00f);
	case 2: return FLinearColor(0.65f, 0.15f, 1.00f);
	case 3: return FLinearColor(1.00f, 0.55f, 0.05f);
	default: return FLinearColor(0.75f, 0.75f, 0.75f);
	}
}

FString RarityName(int32 Rarity)
{
	switch (Rarity)
	{
	case 1: return TEXT("Редкий");
	case 2: return TEXT("Эпический");
	case 3: return TEXT("Легендарный");
	default: return TEXT("Обычный");
	}
}

FAntWeapon StarterWeapon()
{
	FAntWeapon W;
	W.Name = TEXT("Кислотный плевок [Обычный]");
	W.ProjectileSpeed *= AntKit::SpeedK;
	return W;
}

FAntWeapon RollWeapon(int32 Rarity, FRandomStream& R)
{
	Rarity = FMath::Clamp(Rarity, 0, 3);
	FAntWeapon W;
	W.Rarity = (uint8)Rarity;
	W.Archetype = (uint8)R.RandRange(0, 4);

	FString Base;
	switch (W.Archetype)
	{
	case 0:
		Base = TEXT("Кислотный плевок");
		W.Damage = 12.f; W.FireRate = 4.f; W.ProjectileSpeed = 2600.f; W.Spread = 1.5f; W.Pellets = 1; W.Gravity = 0.15f; W.Size = 0.12f;
		break;
	case 1:
		Base = TEXT("Муравьиный дробовик");
		W.Damage = 7.f; W.FireRate = 1.3f; W.ProjectileSpeed = 2400.f; W.Spread = 7.f; W.Pellets = 6; W.Gravity = 0.2f; W.Size = 0.08f;
		break;
	case 2:
		Base = TEXT("Жвало-пулемёт");
		W.Damage = 5.f; W.FireRate = 11.f; W.ProjectileSpeed = 3200.f; W.Spread = 3.f; W.Pellets = 1; W.Gravity = 0.05f; W.Size = 0.07f;
		break;
	case 3:
		Base = TEXT("Ядовитая мортира");
		W.Damage = 45.f; W.FireRate = 0.9f; W.ProjectileSpeed = 1500.f; W.Spread = 1.f; W.Pellets = 1; W.Gravity = 1.f; W.Splash = 350.f; W.Size = 0.25f;
		break;
	default:
		Base = TEXT("Прыгучая капля");
		W.Damage = 16.f; W.FireRate = 2.5f; W.ProjectileSpeed = 2000.f; W.Spread = 2.f; W.Pellets = 1; W.Gravity = 0.8f; W.bBounce = true; W.Size = 0.15f;
		break;
	}

	W.ProjectileSpeed *= AntKit::SpeedK;
	W.Splash *= AntKit::AntShrink;
	const float Mult = 1.f + 0.3f * Rarity + R.FRandRange(-0.08f, 0.12f);
	W.Damage *= Mult;
	W.FireRate *= 1.f + 0.1f * Rarity + R.FRandRange(-0.05f, 0.05f);
	W.ProjectileSpeed *= 1.f + 0.05f * Rarity;

	if (Rarity >= 2 && R.FRand() < 0.35f)
	{
		W.Pellets += (W.Archetype == 1) ? 2 : 1;
	}
	if (Rarity >= 3)
	{
		if (R.FRand() < 0.5f) { W.bBounce = true; }
		else { W.Splash += 150.f; }
	}

	if (Rarity == 3)
	{
		static const TCHAR* Titles[] = { TEXT("Сахарный"), TEXT("Медовый"), TEXT("Королевский"), TEXT("Святой Крошки") };
		W.Name = FString::Printf(TEXT("%s «%s»"), *Base, Titles[R.RandRange(0, 3)]);
	}
	else
	{
		W.Name = FString::Printf(TEXT("%s [%s]"), *Base, *RarityName(Rarity));
	}
	return W;
}

static FAntFoodDef MakeFood(const TCHAR* Name, int32 Value, int32 Weight, const FLinearColor& Color, EAntShape Shape, const FVector& Scale)
{
	FAntFoodDef D;
	D.Name = Name;
	D.Value = Value;
	D.Weight = Weight;
	D.Color = Color;
	D.Shape = Shape;
	D.Scale = Scale;
	return D;
}

FAntFoodDef RollFood(int32 Tier, FRandomStream& R)
{
	FAntFoodDef New;
	if (AntFood::RollNew(Tier, R, New))
	{
		return New;   // -AntFoodV2 only: the new foods (sponge, gum, sausage, grape, jam, butter, ice, wafer, watermelon...) join the rolls
	}
	switch (FMath::Clamp(Tier, 0, 3))
	{
	case 0:
		switch (R.RandRange(0, 5))
		{
		case 0: return MakeFood(TEXT("Хлебная крошка"), 5, 3, FLinearColor(0.75f, 0.55f, 0.30f), EAntShape::Sphere, FVector(0.18f));
		case 1: return MakeFood(TEXT("Крошка печенья"), 8, 4, FLinearColor(0.45f, 0.25f, 0.10f), EAntShape::Cube, FVector(0.15f));
		case 2: return MakeFood(TEXT("Семечка"), 9, 3, FLinearColor(0.35f, 0.33f, 0.30f), EAntShape::Cone, FVector(0.14f, 0.09f, 0.3f));
		case 3: return MakeFood(TEXT("Макаронина"), 9, 4, FLinearColor(0.95f, 0.85f, 0.45f), EAntShape::Cylinder, FVector(0.1f, 0.1f, 0.5f));
		case 4: return MakeFood(TEXT("Горошина"), 6, 3, FLinearColor(0.35f, 0.70f, 0.25f), EAntShape::Sphere, FVector(0.16f));
		default: return MakeFood(TEXT("Рисинка"), 6, 2, FLinearColor(0.95f, 0.95f, 0.90f), EAntShape::Sphere, FVector(0.22f, 0.10f, 0.10f));
		}
	case 1:
		switch (R.RandRange(0, 6))
		{
		case 0: return MakeFood(TEXT("Кубик сахара"), 25, 9, FLinearColor(1.f, 1.f, 1.f), EAntShape::Cube, FVector(0.3f));
		case 1: return MakeFood(TEXT("Кусочек сыра"), 45, 22, FLinearColor(1.f, 0.80f, 0.15f), EAntShape::Cube, FVector(0.4f, 0.3f, 0.2f));
		case 2: return MakeFood(TEXT("Кошачий корм"), 20, 8, FLinearColor(0.40f, 0.20f, 0.08f), EAntShape::Sphere, FVector(0.3f));
		case 3: return MakeFood(TEXT("Изюминка"), 22, 6, FLinearColor(0.25f, 0.10f, 0.20f), EAntShape::Sphere, FVector(0.24f, 0.18f, 0.18f));
		case 4: return MakeFood(TEXT("Собачий корм"), 18, 9, FLinearColor(0.45f, 0.28f, 0.12f), EAntShape::Cylinder, FVector(0.3f, 0.3f, 0.18f));
		case 5: return MakeFood(TEXT("Попкорн"), 20, 4, FLinearColor(0.98f, 0.95f, 0.80f), EAntShape::Sphere, FVector(0.36f, 0.32f, 0.30f));   // big and light
		default: return MakeFood(TEXT("Хлопья"), 15, 5, FLinearColor(1.f, 0.55f, 0.10f), EAntShape::Sphere, FVector(0.3f, 0.3f, 0.12f));
		}
	case 2:
		switch (R.RandRange(0, 6))
		{
		case 0: return MakeFood(TEXT("Мармеладка"), 60, 12, FLinearColor(R.FRand(), 0.2f, R.FRand()), EAntShape::Sphere, FVector(0.35f));
		case 1: return MakeFood(TEXT("Капля мёда"), 50, 10, FLinearColor(1.f, 0.55f, 0.05f), EAntShape::Sphere, FVector(0.32f));
		case 2: return MakeFood(TEXT("Кусочек торта"), 140, 36, FLinearColor(1.f, 0.55f, 0.70f), EAntShape::Cube, FVector(0.5f));
		case 3: return MakeFood(TEXT("Кусочек яблока"), 55, 16, FLinearColor(0.85f, 0.95f, 0.60f), EAntShape::Cube, FVector(0.4f, 0.4f, 0.22f));
		case 4: return MakeFood(TEXT("Зефирка"), 45, 7, FLinearColor(1.f, 0.90f, 0.93f), EAntShape::Cylinder, FVector(0.42f, 0.42f, 0.36f));       // fluffy: huge, weighs nothing
		case 5: return MakeFood(TEXT("Орех в шоколаде"), 70, 15, FLinearColor(0.30f, 0.15f, 0.08f), EAntShape::Sphere, FVector(0.3f));
		default: return MakeFood(TEXT("Чипсина"), 40, 6, FLinearColor(1.f, 0.85f, 0.30f), EAntShape::Cube, FVector(0.5f, 0.4f, 0.05f));
		}
	default:
		switch (R.RandRange(0, 4))
		{
		case 0: return MakeFood(TEXT("Золотой мармеладный мишка"), 260, 48, FLinearColor(1.f, 0.75f, 0.10f), EAntShape::Sphere, FVector(0.55f));
		case 1: return MakeFood(TEXT("Карамелька"), 120, 18, FLinearColor(0.9f, 0.10f, 0.10f), EAntShape::Sphere, FVector(0.45f));
		case 2: return MakeFood(TEXT("Леденец"), 150, 20, FLinearColor(0.95f, 0.15f, 0.35f), EAntShape::Sphere, FVector(0.5f, 0.5f, 0.2f));
		case 3: return MakeFood(TEXT("Кусок мороженого"), 200, 40, FLinearColor(1.f, 0.85f, 0.90f), EAntShape::Cube, FVector(0.55f, 0.55f, 0.4f));
		default: return MakeFood(TEXT("Долька шоколада"), 180, 30, FLinearColor(0.25f, 0.12f, 0.05f), EAntShape::Cube, FVector(0.6f, 0.4f, 0.15f));
		}
	}
}

FAntFoodDef HeavyFood(int32 Index)
{
	switch (((Index % 4) + 4) % 4)
	{
	case 0: return MakeFood(TEXT("Кусочек торта"), 140, 36, FLinearColor(1.f, 0.55f, 0.70f), EAntShape::Cube, FVector(0.5f));
	case 1: return MakeFood(TEXT("Золотой мармеладный мишка"), 260, 48, FLinearColor(1.f, 0.75f, 0.10f), EAntShape::Sphere, FVector(0.55f));
	case 2: return MakeFood(TEXT("Долька шоколада"), 180, 30, FLinearColor(0.25f, 0.12f, 0.05f), EAntShape::Cube, FVector(0.6f, 0.4f, 0.15f));
	default: return MakeFood(TEXT("Кусочек сыра"), 45, 22, FLinearColor(1.f, 0.80f, 0.15f), EAntShape::Cube, FVector(0.4f, 0.3f, 0.2f));
	}
}

float WeaponDps(const FAntWeapon& W)
{
	return W.Damage * (float)FMath::Max<int32>(1, W.Pellets) * W.FireRate;
}

const FAntClassDef& ClassDef(EAntClass C)
{
	static FAntClassDef Defs[5];
	static bool bInit = false;
	if (!bInit)
	{
		bInit = true;
		Defs[0] = { TEXT("Фуражир"), 14.f, 100.f, 1.0f, 620.f, 1.0f, 1.0f, 0.f, 0.f };
		Defs[1] = { TEXT("Солдат"), 20.f, 170.f, 0.85f, 560.f, 1.5f, 1.2f, 0.f, 0.f };
		Defs[2] = { TEXT("Разведчик"), 7.f, 70.f, 1.35f, 950.f, 0.85f, 0.85f, 0.f, 0.f };
		Defs[3] = { TEXT("Бочка"), 10.f, 110.f, 0.95f, 600.f, 0.8f, 1.05f, 300.f, 7.f };
		Defs[4] = { TEXT("Сапёр"), 11.f, 95.f, 1.0f, 600.f, 0.9f, 0.95f, 0.f, 0.f };   // fasteners x1.5, cloth x1.5 (AntFighter.cpp)
	}
	return Defs[FMath::Clamp((int32)C, 0, 4)];
}

FLinearColor TeamColor(uint8 Team, int32 Index)
{
	static const FLinearColor Colony[] =
	{
		FLinearColor(0.12f, 0.04f, 0.03f), FLinearColor(0.10f, 0.20f, 0.45f), FLinearColor(0.15f, 0.40f, 0.10f), FLinearColor(0.40f, 0.10f, 0.45f),
	};
	static const FLinearColor Fire[] =
	{
		FLinearColor(0.75f, 0.12f, 0.04f), FLinearColor(0.85f, 0.25f, 0.05f), FLinearColor(0.65f, 0.08f, 0.06f), FLinearColor(0.90f, 0.35f, 0.08f),
	};
	return Team == 0 ? Colony[Index % 4] : Fire[Index % 4];
}

} // namespace AntKit

namespace AntArt
{

const FPart& Get(const TCHAR* Name)
{
	static TMap<FString, FPart> Cache;
	if (const FPart* Found = Cache.Find(Name))
	{
		return *Found;
	}
	// Generated furniture that didn't fit the kitchen (wrong proportions, odd collision):
	// the clean, textured procedural versions are used instead.
	static const TCHAR* Disabled[] = { TEXT("SM_Fridge_Body"), TEXT("SM_Fridge_Door"), TEXT("SM_Oven_Body"), TEXT("SM_Oven_Door"),
		TEXT("SM_Drawer"), TEXT("SM_CerealBox"), TEXT("SM_Cabinet_Door"), TEXT("SM_Cabinet_Base") };
	for (const TCHAR* D : Disabled)
	{
		if (FCString::Stricmp(D, Name) == 0)
		{
			return Cache.Add(Name, FPart());
		}
	}
	FPart P;
	FString N(Name);
	if (Map4Look::Enabled())
	{
		// map v4: the creature art the code always asked for, now made (Higgsfield bodies, Blender wings and legs)
		static const TCHAR* const Alias[][2] =
		{
			{ TEXT("SM_Fly_Body"), TEXT("SM_M4_FlyBody") }, { TEXT("SM_Spider_Body"), TEXT("SM_M4_SpiderBody") },
			{ TEXT("SM_Fly_Wing"), TEXT("SM_M4_Wing@FlyWing") },
			{ TEXT("SM_Fly_LegUpper"), TEXT("SM_M4_LegSeg@FlyLeg") }, { TEXT("SM_Fly_LegLower"), TEXT("SM_M4_LegSeg@FlyLeg") },
			{ TEXT("SM_Spider_LegUpper"), TEXT("SM_M4_LegSeg@SpiderLeg") }, { TEXT("SM_Spider_LegLower"), TEXT("SM_M4_LegSeg@SpiderLegDark") },
		};
		for (const auto& A : Alias)
		{
			if (N.Equals(A[0]))
			{
				const FPart Q = Get(A[1]);   // a copy: adding to the cache below may move its entries
				return Cache.Add(Name, Q);
			}
		}
	}
	const FString Short = N.StartsWith(TEXT("SM_")) ? N.Mid(3) : N;
	FString MeshName = N, LookName;
	if (N.Split(TEXT("@"), &MeshName, &LookName)) {}
	if (N.StartsWith(TEXT("SM_FoodV2_")))
	{
		// -AntFoodV2: the Blender food (Tools/food/food_v2.py), /Game/FoodV2/<Name>/<Name> with MI_FoodV2_<Id>
		const FString Id = N.Mid(10);
		P.Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/FoodV2/%s/%s.%s"), *N, *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
		P.Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/FoodV2/%s/MI_FoodV2_%s.MI_FoodV2_%s"), *N, *Id, *Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	else if (N.StartsWith(TEXT("SM_M4_")))
	{
		// map v4: a generated prop (/Game/Map4/Props) with its own material, or "SM_M4_<shape>@<look>": a base shape in a named look
		P.Mesh = Map4Look::Prop(*MeshName);
		if (P.Mesh)
		{
			const Map4Look::FLook* L = LookName.IsEmpty() ? nullptr : Map4Look::Named(*LookName);
			P.Material = L ? Map4Look::Get(*L) : P.Mesh->GetMaterial(0);
		}
	}
	else
	{
		P.Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Meshy/%s/%s.%s"), *N, *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (P.Mesh)
	{
		if (!P.Material) { P.Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Meshy/%s/MI_%s.MI_%s"), *N, *Short, *Short), nullptr, LOAD_NoWarn | LOAD_Quiet); }
		P.Bounds = P.Mesh->GetBoundingBox();
		const FVector E = P.Bounds.GetSize();
		P.LongAxis = (E.X >= E.Y && E.X >= E.Z) ? 0 : ((E.Y >= E.Z) ? 1 : 2);
		// This cache outlives the map: nothing else holds the assets between two loads, so without the root
		// the garbage collector frees them on travel and the next kitchen gets dangling pointers.
		P.Mesh->AddToRoot();
		if (P.Material) { P.Material->AddToRoot(); }
	}
	return Cache.Add(N, P);
}

FQuat AxisFix(const FPart& P, bool bFlip)
{
	FQuat Q = FQuat::Identity;
	if (P.LongAxis == 1) { Q = FRotator(0.f, -90.f, 0.f).Quaternion(); }       // Y -> X
	else if (P.LongAxis == 2) { Q = FRotator(-90.f, 0.f, 0.f).Quaternion(); }  // Z -> X
	if (bFlip)
	{
		Q = FRotator(0.f, 180.f, 0.f).Quaternion() * Q;
	}
	return Q;
}

static FVector PartScale(const FPart& P, float Length, float Thickness)
{
	const FVector E = P.Bounds.GetSize().ComponentMax(FVector(0.01f));
	FVector S;
	for (int32 i = 0; i < 3; ++i)
	{
		S[i] = (i == P.LongAxis) ? Length / E[i] : Thickness / E[i];
	}
	return S;
}

void PlaceAlong(USceneComponent* C, const FPart& P, const FVector& A, const FVector& B, const FVector& Up, float Thickness, bool bFlip, bool bRelative)
{
	if (!C || !P.IsValid())
	{
		return;
	}
	const FVector D = B - A;
	const float Len = FMath::Max(1.f, (float)D.Size());
	const FQuat Q = FRotationMatrix::MakeFromXZ(D / Len, Up).ToQuat() * AxisFix(P, bFlip);
	const FVector S = PartScale(P, Len, Thickness);
	const FVector Loc = (A + B) * 0.5f - Q.RotateVector(S * P.Bounds.GetCenter());
	const FTransform T(Q, Loc, S);
	if (bRelative) { C->SetRelativeTransform(T); }
	else { C->SetWorldTransform(T); }
}

FTransform Fit(const FPart& P, const FVector& Center, float Length, bool bFlip, const FRotator& Extra)
{
	if (!P.IsValid())
	{
		return FTransform(Center);
	}
	const FVector E = P.Bounds.GetSize().ComponentMax(FVector(0.01f));
	const float S = Length / E.GetMax();
	const FQuat Q = Extra.Quaternion() * AxisFix(P, bFlip);
	return FTransform(Q, Center - Q.RotateVector(P.Bounds.GetCenter() * S), FVector(S));
}

FTransform FitBox(const FPart& P, const FVector& Min, const FVector& Max, float Yaw)
{
	const FVector Target = (Max - Min).ComponentMax(FVector(1.f));
	const FVector Center = (Min + Max) * 0.5f;
	if (!P.IsValid())
	{
		return FTransform(Center);
	}
	const FVector E = P.Bounds.GetSize().ComponentMax(FVector(0.01f));
	const int32 Quarter = ((FMath::RoundToInt(Yaw / 90.f) % 4) + 4) % 4;
	const bool bSwap = (Quarter % 2) == 1;
	// Size the mesh has to have along its own axes so that, once turned, it fills the box.
	const FVector WantLocal(bSwap ? Target.Y : Target.X, bSwap ? Target.X : Target.Y, Target.Z);
	const FVector S(WantLocal.X / E.X, WantLocal.Y / E.Y, WantLocal.Z / E.Z);
	const FQuat Q = FRotator(0.f, Quarter * 90.f, 0.f).Quaternion();
	return FTransform(Q, Center - Q.RotateVector(S * P.Bounds.GetCenter()), S);
}

void MakeSolid(UStaticMeshComponent* C)
{
	if (!C)
	{
		return;
	}
	C->SetCollisionObjectType(ECC_WorldStatic);
	C->SetCollisionResponseToAllChannels(ECR_Block);
	C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->bReturnMaterialOnMove = true;
}

UStaticMeshComponent* Dress(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, const FVector& Min, const FVector& Max, float Yaw, bool bSolid)
{
	const FPart& P = Get(Name);
	if (!P.IsValid())
	{
		return nullptr;
	}
	UStaticMeshComponent* C = AddArt(Owner, Parent, P);
	if (C)
	{
		C->SetRelativeTransform(FitBox(P, Min, Max, Yaw));
		if (bSolid)
		{
			MakeSolid(C);
		}
	}
	return C;
}

UStaticMeshComponent* DressAuto(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, const FVector& InMin, const FVector& InMax, float ExtraYaw, float Inflate, bool bSolid)
{
	const FPart& P = Get(Name);
	if (!P.IsValid())
	{
		return nullptr;
	}
	const FVector Min = InMin - FVector(Inflate), Max = InMax + FVector(Inflate);
	const FVector E = P.Bounds.GetSize();
	const FVector T = Max - Min;
	const bool bMeshThinX = E.X < E.Y;
	const bool bBoxThinX = T.X < T.Y;
	const float Yaw = (bMeshThinX == bBoxThinX ? 0.f : 90.f) + ExtraYaw;
	return Dress(Owner, Parent, Name, Min, Max, Yaw, bSolid);
}

void HideAll(std::initializer_list<UStaticMeshComponent*> Comps)
{
	for (UStaticMeshComponent* C : Comps)
	{
		if (C)
		{
			C->SetVisibility(false);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

UStaticMeshComponent* AddArt(AActor* Owner, USceneComponent* Parent, const FPart& P)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(P.Mesh);
	if (P.Material)
	{
		C->SetMaterial(0, P.Material);
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetupAttachment(Parent);
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	return C;
}

const TCHAR* FoodArtName(const FString& LootName)
{
	if (AntFood::V2())
	{
		// -AntFoodV2: the new Blender model of the food (AntFood's table), when it has been imported
		static TArray<FString> Names;
		const TConstArrayView<AntFood::FFood> T = AntFood::Table();
		if (Names.Num() != T.Num()) { Names.Reset(); for (const AntFood::FFood& F : T) { Names.Add(FString::Printf(TEXT("SM_FoodV2_%s"), F.Id)); } }
		if (const AntFood::FFood* F = AntFood::Find(LootName); F && F->bNew)   // (an old food keeps its old model)
		{
			const FString& N = Names[(int32)(F - T.GetData())];
			if (Get(*N).IsValid()) { return *N; }
		}
	}
	if (Map4Look::Enabled())
	{
		// map v4: every food has a model (generated props, Meshy food, or a base shape in a real food look)
		static const TCHAR* const Map[][2] =
		{
			{ TEXT("Полбутерброда"), TEXT("SM_M4_Sandwich") }, { TEXT("Котлета"), TEXT("SM_M4_Cutlet") }, { TEXT("Печенье с противня"), TEXT("SM_M4_Cookie") },
			{ TEXT("мороженого"), TEXT("SM_M4_IceCream") }, { TEXT("пломбира"), TEXT("SM_M4_IceCream") }, { TEXT("яблока"), TEXT("SM_M4_AppleSlice") },
			{ TEXT("Попкорн"), TEXT("SM_M4_Popcorn") }, { TEXT("Зефирка"), TEXT("SM_M4_Zefir") }, { TEXT("Карамелька"), TEXT("SM_M4_Caramel") },
			{ TEXT("Леденец"), TEXT("SM_M4_Lollipop") }, { TEXT("сгущёнки"), TEXT("SM_M4_CondensedMilk") }, { TEXT("Пачка печенья"), TEXT("SM_M4_BiscuitPack") },
			{ TEXT("Хлебная крошка"), TEXT("SM_M4_Crumb@Toast") }, { TEXT("Крошка печенья"), TEXT("SM_M4_Crumb@Biscuit") }, { TEXT("Семечка"), TEXT("SM_M4_Droplet@Seed") },
			{ TEXT("Макаронина"), TEXT("SM_M4_Macaroni") }, { TEXT("Горошина"), TEXT("SM_M4_Pea@Pea") }, { TEXT("Рисинка"), TEXT("SM_M4_Rice@Rice") },
			{ TEXT("Кошачий корм"), TEXT("SM_M4_Pebble@Kibble") }, { TEXT("Собачий корм"), TEXT("SM_M4_Pebble@Kibble") }, { TEXT("Изюминка"), TEXT("SM_M4_Crumb@Raisin") },
			{ TEXT("Хлопья"), TEXT("SM_M4_Speck@Cornflake") }, { TEXT("Орех в шоколаде"), TEXT("SM_M4_Pebble@ChocoNut") }, { TEXT("Чипсина"), TEXT("SM_M4_Speck@Crisps") },
			{ TEXT("Шоколадный батончик"), TEXT("SM_Food_Chocolate") }, { TEXT("шоколадка"), TEXT("SM_Food_Chocolate") }, { TEXT("Плитка шоколада"), TEXT("SM_Food_Chocolate") },
			{ TEXT("крошка хлеба"), TEXT("SM_M4_Crumb@Toast") }, { TEXT("корм"), TEXT("SM_M4_Pebble@Kibble") },
			// scattered loot is named in lower case (IgnoreCase folds only Latin letters)
			{ TEXT("горошина"), TEXT("SM_M4_Pea@Pea") }, { TEXT("крошка печенья"), TEXT("SM_M4_Crumb@Biscuit") }, { TEXT("хлопья"), TEXT("SM_M4_Speck@Cornflake") },
			{ TEXT("попкорн"), TEXT("SM_M4_Popcorn") }, { TEXT("чипсина"), TEXT("SM_M4_Speck@Crisps") }, { TEXT("семечка"), TEXT("SM_M4_Droplet@Seed") },
			{ TEXT("изюминка"), TEXT("SM_M4_Crumb@Raisin") }, { TEXT("рисинка"), TEXT("SM_M4_Rice@Rice") }, { TEXT("макаронина"), TEXT("SM_M4_Macaroni") },
			{ TEXT("хлебная крошка"), TEXT("SM_M4_Crumb@Toast") }, { TEXT("карамелька"), TEXT("SM_M4_Caramel") }, { TEXT("зефирка"), TEXT("SM_M4_Zefir") },
		};
		for (const auto& M : Map)
		{
			if (LootName.Contains(M[0], ESearchCase::IgnoreCase))   // (scattered loot is named in lower case: "горошина", "хлопья")
			{
				const FPart& P = Get(M[1]);
				if (P.IsValid()) { return M[1]; }
			}
		}
	}
	if (LootName.Contains(TEXT("мишка"))) return TEXT("SM_Food_GummyBearGold");
	if (LootName.Contains(TEXT("Мармелад"))) return TEXT("SM_Food_Gummy");
	if (LootName.Contains(TEXT("сыр"))) return TEXT("SM_Food_CheeseChunk");
	if (LootName.Contains(TEXT("мёд"))) return TEXT("SM_Food_HoneyDrop");
	if (LootName.Contains(TEXT("торт"))) return TEXT("SM_Food_CakePiece");
	if (LootName.Contains(TEXT("шоколад"))) return TEXT("SM_Food_Chocolate");
	if (LootName.Contains(TEXT("сахар"))) return TEXT("SM_Food_SugarCube");
	if (LootName.Contains(TEXT("муха"))) return TEXT("SM_Food_DeadFly");
	if (LootName.Contains(TEXT("Паучья"))) return TEXT("SM_Food_SpiderLeg");
	return nullptr;
}

} // namespace AntArt

namespace AntSfx
{
// The sounds themselves (files, variations, falloff, mix, voice limits) live in AntAudio.cpp; these are the old entry points.

uint8 StepFor(const UPrimitiveComponent* Surface)
{
	if (!Surface)
	{
		return Step;
	}
	static const FName Wood(TEXT("Surf_Wood")), Metal(TEXT("Surf_Metal")), Fabric(TEXT("Surf_Fabric")), Soil(TEXT("Surf_Soil")), Grass(TEXT("Surf_Grass"));
	for (const FName& T : Surface->ComponentTags)
	{
		if (T == Wood) { return StepWood; }
		if (T == Metal) { return StepMetal; }
		if (T == Fabric) { return StepFabric; }
		if (T == Soil) { return StepSoil; }
		if (T == Grass) { return StepGrass; }
	}
	return Step;
}

uint8 StepFor(const UPrimitiveComponent* Surface, const FVector& At)
{
	FName Tag;
	if (Surface && AntLabFinish::StepAt(Surface, At, Tag))   // (a hidden structural box of a lab flat: the finish at this point)
	{
		static const FName Wood(TEXT("Surf_Wood")), Metal(TEXT("Surf_Metal")), Fabric(TEXT("Surf_Fabric"));
		return Tag == Wood ? StepWood : Tag == Metal ? StepMetal : Tag == Fabric ? StepFabric : Step;
	}
	return StepFor(Surface);
}

USoundBase* Get(uint8 Id)
{
	return AntAudio::Get(Id);
}

USoundAttenuation* Attenuation() { return AntAudio::AttenuationFor((uint8)EAntSfx::Faucet); }

void Play(const UObject* Ctx, uint8 Id, const FVector& Location, float Volume, float Pitch)
{
	AntAudio::PlayRaw(Ctx, Id, Location, Volume, Pitch, false);
}

void Play2D(const UObject* Ctx, uint8 Id, float Volume, float Pitch)
{
	AntAudio::PlayRaw(Ctx, Id, FVector::ZeroVector, Volume, Pitch, true);
}

void Everyone(const UObject* Ctx, uint8 Id, const FVector& Location, float Pitch)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	if (AAntGameState* GS = W ? W->GetGameState<AAntGameState>() : nullptr)
	{
		GS->MulticastSfx(Id, Location, Pitch);
	}
}
}
