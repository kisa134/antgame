#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class AKitchenLoot;
class AHumanCharacter;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USceneComponent;

/**
 * v15.17: a body cut anywhere, into any number of pieces (HumanCarve.cpp). The skin, the clothes and the face are taken as triangles with
 * their bone weights; a blade's plane divides them in the pose they are in; the cut is closed with a section (bone, meat, fat, skin); what
 * comes off becomes a piece of food like the rest and can be cut again. -AntOldCut: limbs come off at the joints as before.
 */
namespace HumanCarve
{
	enum ERegion : uint8 { Trunk, HeadNeck, UArmL, FArmL, HandL, UArmR, FArmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR, NumReg };
	constexpr uint8 PartId = 50;      // AKitchenLoot::Part of a carved piece

	struct FCarveVert
	{
		FVector3f P, N, X;            // rest pose of the skin (cm), or the piece's own frame
		float Sg = 1.f;
		FVector2f UV, UV1;
		FColor C = FColor::White;
		uint16 B[4] = { 0, 0, 0, 0 };
		float W[4] = { 1.f, 0.f, 0.f, 0.f };
		uint8 Reg = 0;
	};
	struct FCarveSec { UMaterialInterface* Mat = nullptr; /* rooted */ bool bSkin = false, bCap = false, bFace = false; TArray<int32> T; };
	struct FSoup { TArray<FCarveVert> V; TArray<FCarveSec> S; int32 Tris() const { int32 n = 0; for (const FCarveSec& s : S) { n += s.T.Num() / 3; } return n; } };
	struct FPiece
	{
		FSoup S;
		FVector Half = FVector(10.f);         // cm
		FTransform At;                         // where it was cut, world, no scale
		float K = 19.f;                        // uu per cm
		uint8 Fig = 0, Kind = 0, MainReg = 0;
		bool bHair = false;                    // a whole head: its hair comes too
		FTransform CompToPiece;
		TArray<FTransform> Pose;
		FString Name;
		TArray<TPair<int32, FTransform>> Shoe; // the slippers are the old mesh
	};
	struct FKerf { uint8 Reg; FVector P, N; int32 Seg; float Depth; float At; };

	bool Enabled();
	uint8 RegionOf(int32 Seg);
	const TCHAR* RegionName(uint8 Reg);
	/** How much flesh there is to go through, cm. */
	float Thickness(uint8 Reg);
	/** Server: a piece that lies about is cut again. True if it came apart. */
	bool CutPiece(AKitchenLoot* L, const FVector& P, const FVector& N);
	/** Draws the piece under Parent; returns half its box, uu (zero: its shape is not here yet). */
	FVector BuildPiece(AKitchenLoot* L, USceneComponent* Parent);
	/** Wet, burnt, frozen, boiled: a skin of M_FleshState over a carved mesh. */
	void State(UProceduralMeshComponent* PM, UMaterialInstanceDynamic* Mid, bool bShow);
	/** Server: the insides fall out: bits 1 guts, 2 liver, 4 stomach, 8 heart, 16 lungs, 32 kidneys, 64 brain. */
	void Spill(AHumanCharacter* H, uint8 Bits, const FVector& At, const FVector& Dir);
	void Forget(UWorld* W);
}

/** What is left of a body that was cut. */
struct FHumanCarve
{
	HumanCarve::FSoup S;
	TArray<FTransform> Rest, Drawn;
	uint16 Here = 0x3fff;
	uint8 Spilt = 0;
	bool bHead = false;                        // the head was touched: it is drawn from the triangles too
	TArray<int32> Fresh;                       // pieces of the last cut
	TArray<HumanCarve::FKerf> Kerfs;
};
