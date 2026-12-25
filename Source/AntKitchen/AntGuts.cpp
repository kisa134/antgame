// v15.17: the gut (see AntGuts.h).
#include "AntGuts.h"
#include "HumanBody.h"
#include "HumanCharacter.h"
#include "HumanGore.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

namespace { constexpr int32 GN = 64, GSd = 9; constexpr float GStep = 62.f, GRad = 31.f; }   // uu: 2 m of gut, 3.3 cm thick

AAntGuts::AAntGuts()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Gut"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(true);
	Mesh->BoundsScale = 2.f;
	RootComponent = Mesh;
}

void AAntGuts::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAntGuts, From); DOREPLIFETIME(AAntGuts, At); DOREPLIFETIME(AAntGuts, Side);
}

void AAntGuts::Spill(AHumanCharacter* H, const FVector& InAt, const FVector& InSide)
{
	AAntGuts* G = H->GetWorld()->SpawnActorDeferred<AAntGuts>(AAntGuts::StaticClass(), FTransform(InAt), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!G) { return; }
	G->From = H; G->At = InAt; G->Side = InSide;
	G->FinishSpawning(FTransform(InAt));
}

void AAntGuts::Begin()
{
	bBegun = true;
	FRandomStream R(7 + (int32)FVector(At).X);
	X.SetNum(GN); Old.SetNum(GN); Floor.Init(-1.e9f, GN);
	const FVector S = FVector(Side), F = FVector::CrossProduct(FVector::UpVector, S);
	for (int32 i = 0; i < GN; ++i)
	{
		// folded in the belly, the free end first out
		const float t = (float)i / GN;
		X[i] = FVector(At) + S * (FMath::Sin(i * 0.95f) * 135.f + t * 90.f) + F * (FMath::Cos(i * 0.55f) * 95.f) + FVector(0.f, 0.f, 40.f * FMath::Sin(i * 0.31f)) + R.VRand() * 12.f;
		Old[i] = X[i] - (S * 5.f * t + FVector(0.f, 0.f, 2.f) + R.VRand() * 1.5f);
	}
	if (From && From->GetSegment(HumanSeg::Belly)) { RootLocal = From->GetSegment(HumanSeg::Belly)->GetComponentTransform().InverseTransformPosition(FVector(At)); }
	Mesh->SetWorldTransform(FTransform(FVector(At)));
	Draw(true);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mess/M_Meat.M_Meat"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { Mesh->SetMaterial(0, M); }
}

void AAntGuts::Tick(float Dt)
{
	Super::Tick(Dt);
	if (GetNetMode() == NM_DedicatedServer) { return; }
	if (!bBegun) { Begin(); }
	const UStaticMeshComponent* Seg = From ? From->GetSegment(HumanSeg::Belly) : nullptr;
	const FVector Root = Seg ? Seg->GetComponentTransform().TransformPosition(RootLocal) : X[0];
	if (FVector::DistSquared(Root, X[0]) > 25.f) { Still = 0.f; }
	if (Still > 2.5f) { return; }   // it lies
	FCollisionQueryParams Q(SCENE_QUERY_STAT(AntGuts), false, this);
	if (From) { Q.AddIgnoredActor(From); }
	const FCollisionObjectQueryParams OQ(ECC_WorldStatic);
	for (int32 k = 0; k < 14; ++k)
	{
		// what is under it: a few points a frame
		const int32 i = NextTrace; NextTrace = (NextTrace + 1) % GN;
		FHitResult H;
		Floor[i] = GetWorld()->LineTraceSingleByObjectType(H, X[i] + FVector(0.f, 0.f, 45.f), X[i] - FVector(0.f, 0.f, 5000.f), OQ, Q) ? (float)H.ImpactPoint.Z + GRad * 0.9f : -1.e9f;
	}
	Clock += FMath::Min(Dt, 0.05f);
	const float h = 1.f / 90.f;
	float Moved = 0.f;
	for (int32 st = 0; Clock >= h && st < 5; ++st)
	{
		Clock -= h;
		for (int32 i = 0; i < GN; ++i)
		{
			const bool bDown = X[i].Z <= Floor[i] + 1.f;
			FVector V = (X[i] - Old[i]) * (bDown ? 0.80f : 0.992f);
			Moved = FMath::Max(Moved, (float)V.Size());
			Old[i] = X[i];
			X[i] += V + FVector(0.f, 0.f, -9500.f * h * h);
		}
		for (int32 it = 0; it < 9; ++it)
		{
			X[0] = Root;
			for (int32 i = 0; i + 1 < GN; ++i)
			{
				const FVector d = X[i + 1] - X[i]; const float L = (float)d.Size();
				if (L < 1.f) { continue; }
				const FVector c = d * ((L - GStep) / L * 0.5f);
				if (i > 0) { X[i] += c; X[i + 1] -= c; } else { X[i + 1] -= c * 2.f; }
			}
			// it does not fold flat and does not lie in itself
			for (int32 i = 0; i + 2 < GN; ++i) { const FVector d = X[i + 2] - X[i]; const float L = (float)d.Size(); if (L < GStep * 1.25f && L > 1.f) { const FVector c = d * ((GStep * 1.25f - L) / L * 0.22f); if (i > 0) { X[i] -= c; } X[i + 2] += c; } }
			if (it % 4 == 0)
			{
				for (int32 i = 0; i < GN; ++i) { for (int32 j = i + 3; j < GN; ++j) { const FVector d = X[j] - X[i]; const float L2 = (float)d.SizeSquared(); if (L2 < 3300.f && L2 > 1.f) { const float L = FMath::Sqrt(L2); const FVector c = d * ((57.5f - L) / L * 0.4f); X[i] -= c; X[j] += c; } } }
			}
			for (int32 i = 0; i < GN; ++i) { if (X[i].Z < Floor[i]) { X[i].Z = Floor[i]; } }
		}
	}
	Still = Moved < 1.1f ? Still + Dt : 0.f;
	Draw(false);
}

void AAntGuts::Draw(bool bNew)
{
	const FVector O = Mesh->GetComponentLocation();
	TArray<FVector> V, N; TArray<FVector2D> U0, U1; TArray<FColor> C; TArray<FProcMeshTangent> T; TArray<int32> I;
	V.Reserve(GN * 3 * (GSd + 1)); N.Reserve(V.Max());
	const int32 Rn = (GN - 1) * 3 + 1;
	FVector Up = FVector::UpVector;
	for (int32 r = 0; r < Rn; ++r)
	{
		// a smooth line through the points
		const int32 i = FMath::Min(r / 3, GN - 2); const float t = (r - i * 3) / 3.f;
		const FVector P0 = X[FMath::Max(0, i - 1)], P1 = X[i], P2 = X[i + 1], P3 = X[FMath::Min(GN - 1, i + 2)];
		const FVector P = 0.5f * ((2.f * P1) + (P2 - P0) * t + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * t * t + (3.f * P1 - P0 - 3.f * P2 + P3) * t * t * t);
		const FVector D = (0.5f * ((P2 - P0) + 2.f * (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * t + 3.f * (3.f * P1 - P0 - 3.f * P2 + P3) * t * t)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Sd = FVector::CrossProduct(D, Up).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		Up = FVector::CrossProduct(Sd, D);
		const float End = FMath::Min(1.f, (Rn - 1 - r) / 2.f);
		const float Rad = GRad * (1.f + 0.20f * FMath::Sin(r * 0.9f) + 0.13f * FMath::Sin(r * 0.37f + 1.f)) * FMath::Max(0.25f, End);
		for (int32 k = 0; k <= GSd; ++k)
		{
			const float A = UE_TWO_PI * k / GSd;
			const FVector Dr = Sd * FMath::Cos(A) + Up * FMath::Sin(A);
			V.Add(P + Dr * Rad - O); N.Add(Dr); T.Emplace(D, false);
			if (bNew) { U0.Add(FVector2D((float)k / GSd, 0.5f)); U1.Add(FVector2D(r * 1.09f, k * 1.1f)); C.Add(FColor(6 * 28 + 8, 13, 0, 255)); }
		}
	}
	if (!bNew) { Mesh->UpdateMeshSection(0, V, N, TArray<FVector2D>(), TArray<FColor>(), T); return; }
	for (int32 r = 0; r + 1 < Rn; ++r) { for (int32 k = 0; k < GSd; ++k) { const int32 a = r * (GSd + 1) + k, c = a + GSd + 1; I.Append({ a, a + 1, c, a + 1, c + 1, c }); } }
	Mesh->CreateMeshSection(0, V, I, N, U0, U1, TArray<FVector2D>(), TArray<FVector2D>(), C, T, false);
}
