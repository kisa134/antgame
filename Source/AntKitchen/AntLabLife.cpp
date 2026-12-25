#include "AntLabLife.h"
#include "AntLab.h"
#include "AntMovementComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// v15.15: a flat somebody has lived in for forty years. The models are built in the flat's own metres (Tools/levellab/home_build.py),
// so each one stands at the flat's origin; the wear is laid on as decals. Nothing here is replicated: it is the same on every machine.

namespace
{
	struct FThing { const TCHAR* Mesh; bool bClimb; bool bShadow; const TCHAR* Mat; };
	const FThing Things[] = {
		{ TEXT("SM_HM_Carpet"), true, false, TEXT("AntMat_cloth") }, { TEXT("SM_HM_Tulle"), false, false, nullptr }, { TEXT("SM_HM_Heating"), true, true, TEXT("AntMat_metal") },
		{ TEXT("SM_HM_Pipes"), true, true, TEXT("AntMat_metal") }, { TEXT("SM_HM_Shade"), false, false, nullptr }, { TEXT("SM_HM_Laundry"), true, true, TEXT("AntMat_cloth") },
		{ TEXT("SM_HM_OnWardrobe"), true, true, nullptr }, { TEXT("SM_HM_Electric"), false, true, nullptr }, { TEXT("SM_HM_Elephants"), false, true, nullptr },
		{ TEXT("SM_HM_Runner"), false, false, nullptr }, { TEXT("SM_HM_KitchenHooks"), false, true, nullptr } };

	enum EWear : uint8 { Water, Hand, Soot, Scuff, Base, Mold, Crack, Seam };
	const TCHAR* WearName[] = { TEXT("Water"), TEXT("Hand"), TEXT("Soot"), TEXT("Scuff"), TEXT("Base"), TEXT("Mold"), TEXT("Crack"), TEXT("Seam") };
	/** Where it is (metres), which way that surface looks (0 +x, 1 -x, 2 +y, 3 -y, 4 up, 5 down), width and height, a turn in its plane. */
	struct FWear { EWear Kind; float X, Y, Z; uint8 Look; float W, H, Turn; };
	const FWear Wear[] = {
		// a neighbour flooded them once: the ceilings
		{ Water, 1.15f, 6.35f, 2.60f, 5, 1.10f, 0.95f, 20.f }, { Water, 0.75f, 2.95f, 2.60f, 5, 0.80f, 0.70f, 110.f }, { Water, 7.75f, 0.55f, 2.60f, 5, 0.95f, 0.80f, 200.f }, { Water, 8.42f, 0.36f, 2.36f, 1, 0.55f, 0.60f, 0.f },
		{ Crack, 4.0f, 0.8f, 2.60f, 5, 1.5f, 1.5f, 0.f }, { Crack, 7.6f, 6.2f, 2.60f, 5, 1.3f, 1.3f, 180.f }, { Crack, 2.2f, 4.3f, 2.60f, 5, 1.1f, 1.1f, 90.f }, { Crack, 2.55f, 3.60f, 2.30f, 3, 0.55f, 0.55f, 0.f },
		// damp in the bathroom's corners
		{ Mold, 0.34f, 6.90f, 2.28f, 3, 0.68f, 0.62f, 0.f }, { Mold, 0.00f, 6.60f, 2.30f, 0, 0.60f, 0.60f, 0.f }, { Mold, 1.45f, 6.90f, 0.72f, 3, 0.55f, 0.40f, 180.f },
		// the stove, the sink
		{ Soot, 1.74f, 3.60f, 1.22f, 3, 0.75f, 0.70f, 0.f }, { Hand, 1.14f, 3.60f, 1.05f, 3, 0.55f, 0.35f, 0.f }, { Soot, 0.30f, 3.00f, 2.30f, 3, 0.40f, 0.35f, 0.f },
		// hands: the switches, the edges of the doorways, the wall over the bed and the sofa's end
		{ Hand, 2.03f, 3.60f, 1.42f, 3, 0.30f, 0.34f, 0.f }, { Hand, 4.36f, 3.72f, 1.42f, 2, 0.30f, 0.34f, 0.f }, { Hand, 3.43f, 3.60f, 1.42f, 3, 0.28f, 0.34f, 0.f }, { Hand, 4.60f, 4.90f, 1.42f, 0, 0.30f, 0.36f, 0.f },
		{ Hand, 1.60f, 5.00f, 1.42f, 3, 0.28f, 0.34f, 0.f }, { Hand, 2.72f, 5.00f, 1.42f, 3, 0.28f, 0.34f, 0.f }, { Hand, 2.98f, 6.28f, 1.42f, 0, 0.30f, 0.36f, 0.f }, { Hand, 8.42f, 5.00f, 1.22f, 1, 1.30f, 0.45f, 0.f },
		{ Hand, 8.42f, 3.20f, 0.95f, 1, 0.50f, 0.60f, 0.f }, { Hand, 4.48f, 5.35f, 1.10f, 1, 0.45f, 0.90f, 0.f }, { Hand, 2.98f, 5.55f, 0.85f, 0, 0.80f, 0.40f, 0.f },
		// feet: the ways people take
		{ Scuff, 2.45f, 3.10f, 0.f, 4, 1.10f, 0.90f, 90.f }, { Scuff, 1.55f, 2.62f, 0.f, 4, 1.30f, 0.80f, 0.f }, { Scuff, 3.90f, 3.05f, 0.f, 4, 1.00f, 1.00f, 90.f }, { Scuff, 7.05f, 1.75f, 0.f, 4, 0.90f, 1.70f, 0.f },
		{ Scuff, 4.35f, 1.80f, 0.f, 4, 1.00f, 1.50f, 0.f }, { Scuff, 3.72f, 6.35f, 0.f, 4, 1.10f, 1.00f, 90.f }, { Scuff, 5.30f, 4.75f, 0.f, 4, 1.20f, 1.20f, 30.f }, { Scuff, 3.75f, 5.35f, 0.f, 4, 1.10f, 0.80f, 90.f }, { Scuff, 0.95f, 5.75f, 0.f, 4, 0.80f, 0.70f, 0.f },
		// the paper has opened at its seams
		{ Seam, 7.05f, 3.60f, 1.45f, 3, 0.50f, 2.10f, 0.f }, { Seam, 7.98f, 3.60f, 1.30f, 3, 0.50f, 2.30f, 0.f }, { Seam, 3.12f, 0.62f, 1.40f, 0, 0.50f, 2.20f, 0.f }, { Seam, 5.55f, 3.72f, 1.40f, 2, 0.50f, 2.20f, 0.f }, { Seam, 7.60f, 3.72f, 1.40f, 2, 0.50f, 2.30f, 0.f },
		{ Seam, 4.60f, 5.55f, 1.40f, 0, 0.50f, 2.20f, 0.f }, { Seam, 1.55f, 3.72f, 1.40f, 2, 0.50f, 2.10f, 0.f }, { Seam, 8.42f, 6.35f, 1.40f, 1, 0.50f, 2.20f, 0.f }, { Seam, 4.48f, 5.45f, 1.70f, 1, 0.50f, 1.60f, 0.f },
	};
	/** The grey along the skirting: a wall from A to B, the way it looks. */
	struct FRun { float X0, Y0, X1, Y1; uint8 Look; };
	const FRun Runs[] = {
		{ 3.12f, 2.75f, 3.12f, 3.60f, 0 }, { 6.65f, 3.60f, 8.42f, 3.60f, 3 }, { 8.42f, 0.00f, 8.42f, 3.60f, 1 }, { 3.12f, 0.00f, 4.10f, 0.00f, 2 }, { 7.00f, 0.00f, 8.42f, 0.00f, 2 },
		{ 0.90f, 3.72f, 2.10f, 3.72f, 2 }, { 4.35f, 3.72f, 4.48f, 3.72f, 2 }, { 0.90f, 5.00f, 0.92f, 5.00f, 3 }, { 1.50f, 5.00f, 2.05f, 5.00f, 3 }, { 4.60f, 4.85f, 4.60f, 6.30f, 0 }, { 5.90f, 6.90f, 8.42f, 6.90f, 3 },
		{ 4.60f, 3.72f, 8.42f, 3.72f, 2 }, { 8.42f, 5.80f, 8.42f, 6.90f, 1 }, { 2.98f, 5.12f, 2.98f, 6.90f, 0 }, { 4.48f, 5.12f, 4.48f, 6.90f, 1 }, { 3.00f, 0.00f, 3.00f, 3.60f, 1 }, { 1.86f, 5.12f, 1.86f, 6.90f, 0 }, { 2.86f, 5.12f, 2.86f, 6.90f, 1 } };
	const FVector LookDir[] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector(0, 0, -1) };
}

void AntLabLife::Build(AActor* Owner, USceneComponent* Root)
{
	const FAntLabVariant* V = AntLab::Get();
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("AntNoHome"));
	if (!Owner || !V || V->Id != TEXT("A") || bOff) { return; }
	const float M = V->M;
	int32 Models = 0, Marks = 0;
	for (const FThing& T : Things)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Home/%s.%s"), T.Mesh, T.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh) { UE_LOG(LogTemp, Warning, TEXT("ANTHOME %s is missing"), T.Mesh); continue; }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Mesh);
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
		C->SetRelativeLocation(V->Origin);
		C->SetRelativeScale3D(FVector(M / 100.f));
		C->SetCastShadow(T.bShadow);
		C->SetCanEverAffectNavigation(false);
		if (T.bClimb) { UAntMovementComponent::MakeClimbable(C); }
		else { C->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		if (T.Mat) { C->ComponentTags.Add(FName(T.Mat)); }
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		++Models;
	}
	if (Owner->GetNetMode() == NM_DedicatedServer) { return; }
	auto Mark = [&](EWear Kind, const FVector& At, uint8 Look, float W, float H, float Turn)
	{
		UMaterialInterface* Mt = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Home/MI_HD_%s.MI_HD_%s"), WearName[Kind], WearName[Kind]), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mt) { return; }
		const FVector N = LookDir[Look];
		// the decal looks along its X into the surface; its picture's top is up the wall
		const FVector Up = Look >= 4 ? FVector(0, 1, 0) : FVector::UpVector;
		const FQuat Q = FQuat(N, FMath::DegreesToRadians(Turn)) * FRotationMatrix::MakeFromXZ(-N, Up).ToQuat() * FQuat(FVector::ForwardVector, -UE_HALF_PI);
		UDecalComponent* D = NewObject<UDecalComponent>(Owner);
		D->SetupAttachment(Root);
		D->SetUsingAbsoluteLocation(true); D->SetUsingAbsoluteRotation(true); D->SetUsingAbsoluteScale(true);
		D->SetDecalMaterial(Mt);
		D->DecalSize = FVector(0.045f * M, H * 0.5f * M, W * 0.5f * M);
		D->SetRelativeLocationAndRotation(V->Origin + At * M, Q);
		D->SetFadeScreenSize(0.002f);
		D->RegisterComponent();
		Owner->AddInstanceComponent(D);
		++Marks;
	};
	for (const FWear& W : Wear) { Mark(W.Kind, FVector(W.X, W.Y, W.Z), W.Look, W.W, W.H, W.Turn); }
	for (const FRun& R : Runs)
	{
		const FVector A(R.X0, R.Y0, 0.f), B(R.X1, R.Y1, 0.f);
		const float L = (float)FVector::Dist(A, B);
		const int32 N = FMath::Max(1, FMath::RoundToInt(L / 1.1f));
		for (int32 i = 0; i < N && L > 0.1f; ++i) { Mark(Base, FMath::Lerp(A, B, (i + 0.5f) / N) + FVector(0.f, 0.f, 0.27f), R.Look, L / N * 1.22f, 0.42f, 0.f); }
	}
	UE_LOG(LogTemp, Display, TEXT("ANTHOME the flat is lived in: %d models, %d marks of wear"), Models, Marks);
}
