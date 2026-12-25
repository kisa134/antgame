// v15.18: the weight of a falling body (see HumanWeight.h).
#include "HumanWeight.h"
#include "AntCharacter.h"
#include "HumanCharacter.h"
#include "KitchenInteractables.h"
#include "KitchenLoot.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"

namespace
{
	using RP = FHumanRag;
	using B = AHumanBodies;
	constexpr float BodyGravity = 14500.f;     // uu/s^2: heavier than the things about him (AntWreck::Gravity 9000)

	enum EShape : uint8 { Box, Cap, Ball };
	/** Seg: whose joint it hangs on; To: the joint at its other end (-1: Len gives it); sizes for the Dad, uu. */
	struct FPart { int32 Seg, Up; EShape Shape; FVector Half; FVector Off; float Kg; };
	const FPart GP[B::NumParts] =
	{
		{ HumanSeg::Pelvis,    -1,        Box,  { 165.f, 255.f, 175.f }, { 10.f, 0.f, 40.f },    15.f },
		{ HumanSeg::Belly,     B::Pelvis, Box,  { 160.f, 225.f, 175.f }, { 20.f, 0.f, 190.f },   12.f },
		{ HumanSeg::Chest,     B::Belly,  Box,  { 175.f, 270.f, 225.f }, { 10.f, 0.f, 215.f },   20.f },
		{ HumanSeg::Neck,      B::Chest,  Ball, { 185.f, 0.f, 0.f },     { 35.f, 0.f, 330.f },    6.f },
		{ HumanSeg::UpperArmL, B::Chest,  Cap,  { 88.f, 0.f, 290.f },    { 0.f, 0.f, -290.f },    3.f },
		{ HumanSeg::ForearmL,  B::UArmL,  Cap,  { 72.f, 0.f, 255.f },    { 0.f, 0.f, -256.f },    2.4f },
		{ HumanSeg::HandL,     B::FArmL,  Box,  { 78.f, 40.f, 150.f },   { 0.f, 0.f, -170.f },    1.8f },
		{ HumanSeg::UpperArmR, B::Chest,  Cap,  { 88.f, 0.f, 290.f },    { 0.f, 0.f, -290.f },    3.f },
		{ HumanSeg::ForearmR,  B::UArmR,  Cap,  { 72.f, 0.f, 255.f },    { 0.f, 0.f, -256.f },    2.4f },
		{ HumanSeg::HandR,     B::FArmR,  Box,  { 78.f, 40.f, 150.f },   { 0.f, 0.f, -170.f },    1.8f },
		{ HumanSeg::ThighL,    B::Pelvis, Cap,  { 140.f, 0.f, 399.f },   { 0.f, 0.f, -399.f },   10.f },
		{ HumanSeg::ShinL,     B::ThighL, Cap,  { 100.f, 0.f, 394.f },   { 0.f, 0.f, -394.f },    5.f },
		{ HumanSeg::FootL,     B::ShinL,  Box,  { 215.f, 85.f, 62.f },   { 120.f, 0.f, -85.f },   2.2f },
		{ HumanSeg::ThighR,    B::Pelvis, Cap,  { 140.f, 0.f, 399.f },   { 0.f, 0.f, -399.f },   10.f },
		{ HumanSeg::ShinR,     B::ThighR, Cap,  { 100.f, 0.f, 394.f },   { 0.f, 0.f, -394.f },    5.f },
		{ HumanSeg::FootR,     B::ShinR,  Box,  { 215.f, 85.f, 62.f },   { 120.f, 0.f, -85.f },   2.2f },
	};

	FQuat Bend(float Deg) { return FQuat(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(Deg)); }   // + : what hangs down goes back
	FQuat Side(float Deg) { return FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(Deg)); }   // + : what hangs down goes to his left (-Y)... see Out()
	/** Away from the body: s 0 the left, 1 the right. */
	FQuat Out(int32 s, float Deg) { const FQuat Q = Side(Deg); return Q.RotateVector(FVector(0.f, 0.f, -1.f)).Y * (s == 0 ? -1.f : 1.f) >= 0.f ? Q : Q.Inverse(); }

	bool Hinge(int32 P) { return P == B::FArmL || P == B::FArmR || P == B::ShinL || P == B::ShinR; }
	int32 SideOf(int32 P) { return (P >= B::UArmL && P <= B::HandL) || (P >= B::ThighL && P <= B::FootL) ? 0 : 1; }

	struct FLimit { FQuat Mid; float Twist, S1, S2; };   // S1: about his front-back axis (sideways), S2: about the side axis (to and fro)
	FLimit LimitOf(int32 P)
	{
		const int32 s = SideOf(P);
		switch (P)
		{
		case B::Belly: return { Bend(8.f), 16.f, 16.f, 26.f };
		case B::Chest: return { Bend(6.f), 22.f, 16.f, 24.f };
		case B::Head: return { Bend(6.f), 48.f, 34.f, 44.f };
		case B::UArmL: case B::UArmR: return { Bend(-48.f) * Out(s, 38.f), 62.f, 66.f, 88.f };
		case B::FArmL: case B::FArmR: return { Bend(-70.f), 68.f, 0.f, 0.f };
		case B::HandL: case B::HandR: return { FQuat::Identity, 38.f, 24.f, 48.f };
		case B::ThighL: case B::ThighR: return { Bend(-48.f) * Out(s, 14.f), 26.f, 26.f, 64.f };
		case B::ShinL: case B::ShinR: return { Bend(66.f), 68.f, 0.f, 0.f };
		case B::FootL: case B::FootR: return { Bend(8.f), 12.f, 12.f, 28.f };
		default: return { FQuat::Identity, 10.f, 10.f, 10.f };
		}
	}

	/** Where the muscles would like a part, turned from how it hangs when he stands, in the frame of the part it hangs on. */
	FQuat Wish(int32 P, uint8 Pose)
	{
		const int32 s = SideOf(P);
		if (Pose == B::Brace)
		{
			// hands out in front of the fall, chin in
			switch (P)
			{
			case B::UArmL: case B::UArmR: return Bend(-82.f) * Out(s, 22.f);
			case B::FArmL: case B::FArmR: return Bend(-38.f);
			case B::HandL: case B::HandR: return Bend(35.f);
			case B::Head: return Bend(-22.f);
			case B::ThighL: case B::ThighR: return Bend(-24.f);
			case B::ShinL: case B::ShinR: return Bend(36.f);
			case B::Belly: case B::Chest: return Bend(8.f);
			default: return FQuat::Identity;
			}
		}
		if (Pose == B::Curl)
		{
			// round the hurt: knees up, arms in
			switch (P)
			{
			case B::Belly: case B::Chest: return Bend(24.f);
			case B::Head: return Bend(28.f);
			case B::UArmL: case B::UArmR: return Bend(-38.f);
			case B::FArmL: case B::FArmR: return Bend(-112.f);
			case B::ThighL: case B::ThighR: return Bend(-84.f);
			case B::ShinL: case B::ShinR: return Bend(98.f);
			default: return FQuat::Identity;
			}
		}
		if (Pose == B::Crouch)
		{
			// the knees go first
			switch (P)
			{
			case B::ThighL: case B::ThighR: return Bend(-70.f);
			case B::ShinL: case B::ShinR: return Bend(104.f);
			case B::Belly: case B::Chest: return Bend(10.f);
			case B::Head: return Bend(12.f);
			case B::UArmL: case B::UArmR: return Bend(-12.f) * Out(s, 12.f);
			case B::FArmL: case B::FArmR: return Bend(-30.f);
			default: return FQuat::Identity;
			}
		}
		// lying easy
		switch (P)
		{
		case B::UArmL: case B::UArmR: return Bend(-14.f) * Out(s, 26.f);
		case B::FArmL: case B::FArmR: return Bend(-28.f);
		case B::ThighL: case B::ThighR: return Bend(-10.f) * Out(s, 8.f);
		case B::ShinL: case B::ShinR: return Bend(18.f);
		default: return FQuat::Identity;
		}
	}

	/** The joint's own axes at rest: the twist axis along the limb, or along the hinge. */
	FQuat JointAxes(int32 P) { return Hinge(P) ? FRotationMatrix::MakeFromXZ(FVector(0.f, 1.f, 0.f), FVector::UpVector).ToQuat() : FRotationMatrix::MakeFromXZ(FVector(0.f, 0.f, -1.f), FVector(1.f, 0.f, 0.f)).ToQuat(); }
}

AHumanBodies::AHumanBodies()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Shapes.SetNum(NumParts); Joints.SetNum(NumParts);
	for (FVector& V : PrevV) { V = FVector::ZeroVector; }
}

int32 AHumanBodies::PartOfPoint(int32 P)
{
	switch (P)
	{
	case RP::Pel: case RP::HipL: case RP::HipR: return Pelvis;
	case RP::Chs: case RP::Nck: case RP::ShL: case RP::ShR: return Chest;
	case RP::Hed: return Head;
	case RP::ElL: return FArmL; case RP::ElR: return FArmR; case RP::WrL: return HandL; case RP::WrR: return HandR;
	case RP::KnL: return ShinL; case RP::KnR: return ShinR; case RP::AnL: case RP::ToL: return FootL; default: return FootR;
	}
}

int32 AHumanBodies::PartOfSeg(int32 S)
{
	using namespace HumanSeg;
	static const int32 M[HumanSeg::Count] = { AHumanBodies::Pelvis, AHumanBodies::Belly, AHumanBodies::Chest, AHumanBodies::Head, AHumanBodies::Head, UArmL, FArmL, AHumanBodies::HandL, AHumanBodies::HandL, UArmR, FArmR, AHumanBodies::HandR, AHumanBodies::HandR,
		AHumanBodies::ThighL, AHumanBodies::ShinL, AHumanBodies::FootL, AHumanBodies::ThighR, AHumanBodies::ShinR, AHumanBodies::FootR };
	return M[FMath::Clamp(S, 0, HumanSeg::Count - 1)];
}

void AHumanBodies::Begin(AHumanCharacter* InMan, const FTransform* Seg, const FVector* PointVel)
{
	Man = InMan;
	FK = Man->FigScale;
	const TConstArrayView<FHumanSegDef> D = HumanBody::Segs(Man->Fig);
	const TConstArrayView<FHumanSegDef> Dad = HumanBody::Segs(HumanFig::Dad);
	Skin = NewObject<UPhysicalMaterial>(this);
	Skin->Friction = 0.95f; Skin->StaticFriction = 1.05f; Skin->Restitution = 0.f;
	Skin->bOverrideRestitutionCombineMode = true; Skin->RestitutionCombineMode = EFrictionCombineMode::Min;
	Skin->bOverrideFrictionCombineMode = true; Skin->FrictionCombineMode = EFrictionCombineMode::Max;
	const FTransform At(Seg[HumanSeg::Pelvis].GetRotation(), Seg[HumanSeg::Pelvis].GetLocation());
	const FVector Pel0 = D[HumanSeg::Pelvis].Joint * FK;
	auto RestSeg = [&](int32 S) { return FTransform(FQuat::Identity, D[S].Joint * FK - Pel0) * At; };   // standing, about where he is
	const float Kg = Man->Fig == HumanFig::Grandma ? 0.78f : 1.f;
	for (int32 p = 0; p < NumParts; ++p)
	{
		const FPart& G = GP[p];
		// her bones are a little shorter: the length goes by her own joints
		float Lk = 1.f;
		if (G.Shape == Cap) { const int32 Nx = G.Seg + 1; Lk = float((D[G.Seg].Joint.Z - D[Nx].Joint.Z) / FMath::Max(1.0, Dad[G.Seg].Joint.Z - Dad[Nx].Joint.Z)); }
		UShapeComponent* C = nullptr;
		if (G.Shape == Box) { UBoxComponent* X = NewObject<UBoxComponent>(this); X->InitBoxExtent(G.Half * FK); C = X; }
		else if (G.Shape == Ball) { USphereComponent* X = NewObject<USphereComponent>(this); X->InitSphereRadius((float)G.Half.X * FK); C = X; }
		else { UCapsuleComponent* X = NewObject<UCapsuleComponent>(this); X->InitCapsuleSize((float)G.Half.X * FK, (float)G.Half.Z * FK * Lk); C = X; }
		RestOff[p] = FVector(G.Off.X, G.Off.Y, G.Off.Z * Lk) * FK;
		SegToShape[p] = FTransform(FQuat::Identity, RestOff[p]);
		C->SetupAttachment(RootComponent);
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
		C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		C->SetCollisionObjectType(ECC_HumanBody);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		C->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		C->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		C->SetCanEverAffectNavigation(false);
		C->SetGenerateOverlapEvents(false);
		C->SetHiddenInGame(true);
		C->SetPhysMaterialOverride(Skin);
		C->SetNotifyRigidBodyCollision(true);
		C->BodyInstance.bUseCCD = true;
		C->BodyInstance.PositionSolverIterationCount = 16;
		C->BodyInstance.VelocitySolverIterationCount = 4;
		C->BodyInstance.ProjectionSolverIterationCount = 3;
		C->BodyInstance.SetMaxDepenetrationVelocity(900.f);
		C->BodyInstance.InertiaTensorScale = G.Kg < 4.f ? FVector(2.6f) : FVector(1.35f);
		C->SetWorldTransform(SegToShape[p] * RestSeg(G.Seg));
		C->RegisterComponent();
		AddInstanceComponent(C);
		C->SetMassOverrideInKg(NAME_None, G.Kg * Kg * FMath::Max(0.5f, Man->BodyMassK), true);
		C->SetEnableGravity(false);           // (its own, in Drive)
		C->SetLinearDamping(0.06f);
		C->SetAngularDamping(G.Kg < 4.f ? 1.6f : 0.9f);
		C->OnComponentHit.AddDynamic(this, &AHumanBodies::OnHit);
		Shapes[p] = C;
	}
	for (int32 p = 1; p < NumParts; ++p)
	{
		UPhysicsConstraintComponent* J = NewObject<UPhysicsConstraintComponent>(this);
		J->SetupAttachment(RootComponent);
		J->SetUsingAbsoluteLocation(true); J->SetUsingAbsoluteRotation(true); J->SetUsingAbsoluteScale(true);
		const FVector Jw = RestSeg(GP[p].Seg).GetLocation();
		J->SetWorldLocation(Jw);
		J->SetDisableCollision(true);
		const FLimit L = LimitOf(p);
		J->SetLinearXLimit(LCM_Locked, 0.f); J->SetLinearYLimit(LCM_Locked, 0.f); J->SetLinearZLimit(LCM_Locked, 0.f);
		J->SetAngularTwistLimit(ACM_Limited, L.Twist);
		J->SetAngularSwing1Limit(Hinge(p) ? ACM_Locked : ACM_Limited, L.S2);
		J->SetAngularSwing2Limit(Hinge(p) ? ACM_Locked : ACM_Limited, L.S1);
		// limits that give a little: a joint does not knock
		J->ConstraintInstance.ProfileInstance.TwistLimit.bSoftConstraint = true; J->ConstraintInstance.ProfileInstance.TwistLimit.Stiffness = 900.f; J->ConstraintInstance.ProfileInstance.TwistLimit.Damping = 60.f;
		J->ConstraintInstance.ProfileInstance.ConeLimit.bSoftConstraint = true; J->ConstraintInstance.ProfileInstance.ConeLimit.Stiffness = 900.f; J->ConstraintInstance.ProfileInstance.ConeLimit.Damping = 60.f;
		J->ConstraintInstance.ProfileInstance.bEnableProjection = true;
		J->ConstraintInstance.ProfileInstance.ProjectionLinearAlpha = 1.f; J->ConstraintInstance.ProfileInstance.ProjectionAngularAlpha = 0.1f;
		J->ConstraintInstance.ProfileInstance.bEnableMassConditioning = true;
		J->RegisterComponent();
		AddInstanceComponent(J);
		J->SetConstrainedComponents(Shapes[p], NAME_None, Shapes[GP[p].Up], NAME_None);
		// the frames: they agree when the part is in the middle of its range, not as he stands
		const FQuat Ax = JointAxes(p);
		J->SetConstraintReferenceFrame(EConstraintFrame::Frame1, FTransform(Ax, -RestOff[p]));
		J->SetConstraintReferenceFrame(EConstraintFrame::Frame2, FTransform(L.Mid * Ax, (D[GP[p].Seg].Joint - D[GP[GP[p].Up].Seg].Joint) * FK - RestOff[GP[p].Up]));
		J->SetAngularDriveMode(Hinge(p) ? EAngularDriveMode::TwistAndSwing : EAngularDriveMode::SLERP);
		Joints[p] = J;
	}
	// from the standing pose to the one he is in
	FVector VPel = FVector::ZeroVector;
	for (int32 p = 0; p < NumParts; ++p)
	{
		Shapes[p]->SetWorldTransform(SegToShape[p] * FTransform(Seg[GP[p].Seg].GetRotation(), Seg[GP[p].Seg].GetLocation()), false, nullptr, ETeleportType::TeleportPhysics);
		Shapes[p]->SetSimulatePhysics(true);
	}
	for (int32 p = 0; p < NumParts; ++p)
	{
		// the speed of its two ends: how it goes and how it turns
		static const int32 Ends[NumParts][2] = { { RP::Pel, RP::Pel }, { RP::Pel, RP::Chs }, { RP::Chs, RP::Nck }, { RP::Nck, RP::Hed }, { RP::ShL, RP::ElL }, { RP::ElL, RP::WrL }, { RP::WrL, RP::WrL }, { RP::ShR, RP::ElR }, { RP::ElR, RP::WrR }, { RP::WrR, RP::WrR },
			{ RP::HipL, RP::KnL }, { RP::KnL, RP::AnL }, { RP::AnL, RP::ToL }, { RP::HipR, RP::KnR }, { RP::KnR, RP::AnR }, { RP::AnR, RP::ToR } };
		const FVector Va = PointVel[Ends[p][0]], Vb = PointVel[Ends[p][1]];
		PrevV[p] = (Va + Vb) * 0.5f;
		Shapes[p]->SetPhysicsLinearVelocity(PrevV[p]);
		Good[p] = Shapes[p]->GetComponentLocation();
		const FVector Arm = Shapes[p]->GetComponentLocation() - Seg[GP[p].Seg].GetLocation();
		if (Arm.SizeSquared() > 100.f) { Shapes[p]->SetPhysicsAngularVelocityInRadians((FVector::CrossProduct(Arm, PrevV[p] - Va) / Arm.SizeSquared()).GetClampedToMaxSize(9.f)); }
	}
	MindSurroundings();
}

void AHumanBodies::MindSurroundings()
{
	NextMind = 0.2f;
	if (!Shapes[Pelvis]) { return; }
	TArray<FOverlapResult> O;
	FCollisionObjectQueryParams Q; Q.AddObjectTypesToQuery(ECC_WorldStatic); Q.AddObjectTypesToQuery(ECC_WorldDynamic); Q.AddObjectTypesToQuery(ECC_PhysicsBody);
	GetWorld()->OverlapMultiByObjectType(O, Shapes[Pelvis]->GetComponentLocation(), FQuat::Identity, Q, FCollisionShape::MakeSphere(2600.f * FK), FCollisionQueryParams(SCENE_QUERY_STAT(HumanBodiesNear), false, this));
	for (const FOverlapResult& R : O)
	{
		UPrimitiveComponent* C = R.GetComponent();
		AActor* A = R.GetActor();
		if (!C || C->GetCollisionResponseToChannel(ECC_HumanBody) == ECR_Ignore) { continue; }
		// ants' own bridges, food, small things, people and ants: he goes through them, or they get out of his way
		if (C->ComponentHasTag(TEXT("AntsOnly")) || Cast<AKitchenLoot>(A) || Cast<AKitchenProp>(A) || Cast<APawn>(A) || A->IsA<AHumanBodies>()) { C->SetCollisionResponseToChannel(ECC_HumanBody, ECR_Ignore); }
	}
}

void AHumanBodies::KeepOut()
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanBodiesKeep), false, this);
	if (Man) { Q.AddIgnoredActor(Man); }
	const FCollisionObjectQueryParams OQ(ECC_WorldStatic);
	for (int32 p = 0; p < NumParts; ++p)
	{
		UShapeComponent* C = Shapes[p];
		if (!C || !C->IsAnyRigidBodyAwake()) { continue; }
		const FVector X = C->GetComponentLocation();
		const float R = (float)(GP[p].Shape == Box ? GP[p].Half.GetMin() : GP[p].Half.X) * FK;
		auto Solid = [&](const FHitResult& H) { return H.GetComponent() && H.GetComponent()->GetCollisionResponseToChannel(ECC_HumanBody) == ECR_Block; };
		FHitResult H;
		FVector N = FVector::ZeroVector, To = X;
		if (FVector::DistSquared(Good[p], X) > 1.f && FVector::DistSquared(Good[p], X) < FMath::Square(1800.f) && GetWorld()->LineTraceSingleByObjectType(H, Good[p], X, OQ, Q) && !H.bStartPenetrating && Solid(H)) { N = H.ImpactNormal; To = FVector(H.ImpactPoint) + N * R; }
		else if (GetWorld()->LineTraceSingleByObjectType(H, X, X - FVector(0.f, 0.f, R * 0.85f), OQ, Q) && !H.bStartPenetrating && Solid(H) && H.ImpactNormal.Z > 0.7f) { N = H.ImpactNormal; To = X + FVector(0.f, 0.f, R * 0.9f - H.Distance); }
		if (!N.IsNearlyZero())
		{
			const FVector V = C->GetPhysicsLinearVelocity(); const float Vn = (float)FVector::DotProduct(V, N);
			C->SetWorldLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
			if (Vn < 0.f)
			{
				C->SetPhysicsLinearVelocity(V - N * Vn);
				if (Vn < -1200.f) { OnHit(C, H.GetActor(), H.GetComponent(), FVector::ZeroVector, H); }
			}
			Good[p] = To;
		}
		else { Good[p] = X; }
	}
}

void AHumanBodies::PushPart(int32 P, const FVector& DV, const FVector& At)
{
	if (!Shapes[P]) { return; }
	Shapes[P]->WakeAllRigidBodies();
	StillFor = 0.f;
	// the blow goes through him: most to the part it met, some to what it hangs on
	Shapes[P]->AddImpulseAtLocation(DV * Shapes[P]->GetMass(), At);
	const int32 U = GP[P].Up;
	if (U >= 0 && Shapes[U]) { Shapes[U]->AddImpulse(DV * 0.35f * Shapes[P]->GetMass()); }
}

void AHumanBodies::Push(const FVector& At, const FVector& DV)
{
	int32 Best = -1; float D = 1.e12f;
	for (int32 p = 0; p < NumParts; ++p)
	{
		if (!Shapes[p]) { continue; }
		const float d = (float)Shapes[p]->Bounds.GetBox().ComputeSquaredDistanceToPoint(At) + 0.02f * (float)FVector::DistSquared(Shapes[p]->Bounds.Origin, At);
		if (d < D) { D = d; Best = p; }
	}
	if (Best >= 0) { PushPart(Best, DV, FMath::Lerp(FVector(Shapes[Best]->Bounds.Origin), At, 0.6f)); }
}

void AHumanBodies::Drop(int32 P)
{
	if (!Shapes[P]) { return; }
	for (int32 q = 1; q < NumParts; ++q) { if (Joints[q] && (q == P || GP[q].Up == P)) { Joints[q]->BreakConstraint(); Joints[q]->DestroyComponent(); Joints[q] = nullptr; } }
	Shapes[P]->DestroyComponent();
	Shapes[P] = nullptr;
}

void AHumanBodies::MoveAll(const FVector& By)
{
	for (UShapeComponent* C : Shapes) { if (C) { C->SetWorldLocation(C->GetComponentLocation() + By, false, nullptr, ETeleportType::TeleportPhysics); } }
	for (FVector& g : Good) { g += By; }
}

void AHumanBodies::Drive(float Dt, float Tone, uint8 Pose, const FVector& FallDir)
{
	KeepOut();
	NextMind -= Dt;
	if (NextMind <= 0.f) { MindSurroundings(); }
	const bool bNew = Pose != WasPose || FMath::Abs(Tone - WasTone) > 0.03f;
	bool bStill = true;
	for (int32 p = 0; p < NumParts; ++p)
	{
		UShapeComponent* C = Shapes[p];
		if (!C) { continue; }
		const FVector V = C->GetPhysicsLinearVelocity();
		PrevV[p] = V;
		if (V.SizeSquared() > FMath::Square(150.f) || C->GetPhysicsAngularVelocityInRadians().SizeSquared() > 0.5f) { bStill = false; }
		if (C->IsAnyRigidBodyAwake()) { C->AddForce(FVector(0.f, 0.f, -BodyGravity), NAME_None, true); }
		UPhysicsConstraintComponent* J = Joints[p];
		if (!J || !bNew) { continue; }
		// a trunk is held harder than a hand; dead flesh still resists a little, or he would jingle like a chain
		const float Big = (p == Belly || p == Chest) ? 1.6f : p == Head ? 1.1f : (p == ThighL || p == ThighR || p == ShinL || p == ShinR) ? 1.25f : 0.8f;
		const float K = Tone * Tone * 420.f * Big, Dm = 5.f + 26.f * Tone * Big;
		if (Hinge(p)) { J->SetAngularOrientationDrive(false, K > 0.5f); J->SetAngularVelocityDriveTwistAndSwing(true, false); }
		else { J->SetAngularOrientationDrive(K > 0.5f, K > 0.5f); J->SetAngularVelocityDriveSLERP(true); J->SetOrientationDriveSLERP(K > 0.5f); }
		J->SetAngularDriveParams(K, Dm, 0.f);
		const FLimit L = LimitOf(p);
		const FQuat Ax = JointAxes(p);
		// the outer part's frame seen from the inner's, when it is where the muscles want it
		J->SetAngularOrientationTarget(((L.Mid * Ax).Inverse() * (Wish(p, Pose) * Ax)).Rotator());
	}
	if (bNew) { WasTone = Tone; WasPose = Pose; for (UShapeComponent* C : Shapes) { if (C && Tone > 0.05f) { C->WakeAllRigidBodies(); } } }
	StillFor = bStill ? StillFor + Dt : 0.f;
	// he has settled: nothing creeps
	if (StillFor > 0.5f && Tone < 0.1f) { for (UShapeComponent* C : Shapes) { if (C && C->IsAnyRigidBodyAwake()) { C->PutAllRigidBodiesToSleep(); } } }
}

void AHumanBodies::Read(FTransform* Seg) const
{
	const TConstArrayView<FHumanSegDef> D = HumanBody::Segs(Man->Fig);
	auto Of = [&](int32 p) -> FTransform { const FTransform T = Shapes[p] ? FTransform(Shapes[p]->GetComponentQuat(), Shapes[p]->GetComponentLocation()) : FTransform::Identity; return SegToShape[p].Inverse() * T; };
	auto Hang = [&](const FTransform& Up, int32 UpSeg, int32 S) { return FTransform(Up.GetRotation(), Up.TransformPosition((D[S].Joint - D[UpSeg].Joint) * FK)); };
	for (int32 p = 0; p < NumParts; ++p)
	{
		const int32 S = GP[p].Seg;
		Seg[S] = Shapes[p] ? Of(p) : Hang(Seg[GP[FMath::Max(0, GP[p].Up)].Seg], GP[FMath::Max(0, GP[p].Up)].Seg, S);
	}
	// the neck bends half as much as the head, which sits on it
	const FTransform N = Seg[HumanSeg::Neck];
	Seg[HumanSeg::Head] = Hang(N, HumanSeg::Neck, HumanSeg::Head);
	Seg[HumanSeg::Neck].SetRotation(FQuat::Slerp(Seg[HumanSeg::Chest].GetRotation(), N.GetRotation(), 0.6f));
	Seg[HumanSeg::FingersL] = Hang(Seg[HumanSeg::HandL], HumanSeg::HandL, HumanSeg::FingersL);
	Seg[HumanSeg::FingersR] = Hang(Seg[HumanSeg::HandR], HumanSeg::HandR, HumanSeg::FingersR);
	// a hand at rest is half closed
	for (int32 f : { (int32)HumanSeg::FingersL, (int32)HumanSeg::FingersR }) { Seg[f].SetRotation(Seg[f].GetRotation() * Side(f == HumanSeg::FingersL ? -26.f : 26.f)); }
}

void AHumanBodies::Points(FVector* X, FVector* V) const
{
	FTransform S[HumanSeg::Count];
	Read(S);
	using namespace HumanSeg;
	X[RP::Pel] = S[HumanSeg::Pelvis].GetLocation(); X[RP::HipL] = S[HumanSeg::ThighL].GetLocation(); X[RP::HipR] = S[HumanSeg::ThighR].GetLocation(); X[RP::Chs] = S[HumanSeg::Chest].GetLocation(); X[RP::Nck] = S[Neck].GetLocation();
	X[RP::Hed] = S[HumanSeg::Head].TransformPosition(FVector(0.f, 0.f, 330.f * FK));
	X[RP::ShL] = S[UpperArmL].GetLocation(); X[RP::ShR] = S[UpperArmR].GetLocation(); X[RP::ElL] = S[ForearmL].GetLocation(); X[RP::ElR] = S[ForearmR].GetLocation(); X[RP::WrL] = S[HumanSeg::HandL].GetLocation(); X[RP::WrR] = S[HumanSeg::HandR].GetLocation();
	X[RP::KnL] = S[HumanSeg::ShinL].GetLocation(); X[RP::KnR] = S[HumanSeg::ShinR].GetLocation(); X[RP::AnL] = S[HumanSeg::FootL].GetLocation(); X[RP::AnR] = S[HumanSeg::FootR].GetLocation();
	const FVector Toe(255.f * FK, 0.f, -90.f * FK);
	X[RP::ToL] = S[HumanSeg::FootL].TransformPosition(Toe); X[RP::ToR] = S[HumanSeg::FootR].TransformPosition(Toe);
	for (int32 p = 0; p < RP::N; ++p) { const UShapeComponent* C = Shapes[PartOfPoint(p)]; V[p] = C ? const_cast<UShapeComponent*>(C)->GetPhysicsLinearVelocityAtPoint(X[p]) : FVector::ZeroVector; }
}

FVector AHumanBodies::PartVel(int32 P) const { return Shapes[P] ? Shapes[P]->GetPhysicsLinearVelocity() : FVector::ZeroVector; }

void AHumanBodies::OnHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	if (!Man) { return; }
	int32 P = -1; for (int32 p = 0; p < NumParts; ++p) { if (Shapes[p] == Mine) { P = p; } }
	if (P < 0) { return; }
	static const int32 Pt[NumParts] = { RP::Pel, RP::Pel, RP::Chs, RP::Hed, RP::ElL, RP::ElL, RP::WrL, RP::ElR, RP::ElR, RP::WrR, RP::KnL, RP::KnL, RP::AnL, RP::KnR, RP::KnR, RP::AnR };
	Man->Rig.Rag.TouchAt = GetWorld()->GetTimeSeconds();
	// how fast it came in, not how hard the solver pushed back
	const FVector N = FVector(Hit.ImpactNormal).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const float Vn = -(float)FVector::DotProduct(PrevV[P], N) / 1.38f;     // (the thresholds of the house are for the old, lighter fall)
	if (Vn > 700.f) { Man->RagImpact(Pt[P], Hit, PrevV[P], N, Vn); PrevV[P] -= N * FVector::DotProduct(PrevV[P], N); }
}
