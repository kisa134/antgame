// The Dad as a MetaHuman (v15.3). The 19 jointed segments stay exactly what they were for the game - what ants crawl on, bite
// and get hit by - but are no longer drawn. A skinned body follows them: every frame its bones are placed from the segments' pose.
// Made by MH_Test (mh_make.py, asm.py, trim.py) in /Game/MetaHumans/Dad. -AntOldDad: the old body is drawn again.
#include "HumanCharacter.h"
#include "HumanBody.h"
#include "HumanGore.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// component frame of a MetaHuman: +Y forward, +X his left, Z up, centimetres. Body frame of the game: +X forward, +Y right, uu.
	const FQuat CompToBody = FQuat(FVector::UpVector, FMath::DegreesToRadians(-90.f));

	template <class T> T* LoadDad(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/Dad/%s"), Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** A frame of a limb: Z against the bone, X as near to Front as it goes. */
	FQuat LimbFrame(const FVector& Dir, const FVector& Front)
	{
		return FRotationMatrix::MakeFromZX(-Dir, Front).ToQuat();
	}

	FQuat Scaled(const FQuat& Q, float K)
	{
		FVector Axis; float Angle;
		FQuat N = Q; if (N.W < 0.f) { N = N * -1.f; }
		N.ToAxisAndAngle(Axis, Angle);
		return FQuat(Axis, Angle * K);
	}
}

/** The skeleton's rest pose in the component frame, and which bone does what. */
struct FMetaRig
{
	enum EBone { Pelvis, Spine1, Spine2, Spine3, Spine4, Spine5, Neck1, Neck2, Head, ClavL, ClavR, UpArmL, UpArmR, LoArmL, LoArmR, HandL, HandR, ThighL, ThighR, CalfL, CalfR, FootL, FootR, NumNamed };
	TArray<FTransform> Rest;       // component space
	TArray<int32> Parent;
	TArray<int32> Role;            // bone -> EBone, or -1
	TArray<float> Curl;            // bone -> how much of the fingers' curl it takes (0: none), sign: left +, right -
	int32 Bone[NumNamed];
	FQuat Limb[NumNamed];          // the rest frame of the limb bones
	float K = HumanBody::Scale;    // uu per centimetre of this body
	FVector HipMid = FVector::ZeroVector;
	bool bOk = false;

	bool Init(const USkeletalMesh* M)
	{
		static const TCHAR* Names[NumNamed] = { TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head"),
			TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"),
			TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r") };
		const FReferenceSkeleton& S = M->GetRefSkeleton();
		const int32 N = S.GetNum();
		Rest.SetNum(N); Parent.SetNum(N); Role.Init(-1, N); Curl.Init(0.f, N);
		for (int32 b = 0; b < N; ++b)
		{
			Parent[b] = S.GetParentIndex(b);
			Rest[b] = Parent[b] >= 0 ? S.GetRefBonePose()[b] * Rest[Parent[b]] : S.GetRefBonePose()[b];
			const FString Nm = S.GetBoneName(b).ToString();
			const float Sgn = Nm.EndsWith(TEXT("_l")) ? 1.f : -1.f;
			for (const TCHAR* F : { TEXT("index_0"), TEXT("middle_0"), TEXT("ring_0"), TEXT("pinky_0"), TEXT("thumb_0") })
			{
				if (!Nm.StartsWith(F)) { continue; }
				const bool bThumb = Nm.StartsWith(TEXT("thumb"));
				const TCHAR D = Nm[FCString::Strlen(F)];
				Curl[b] = Sgn * (bThumb ? 0.25f : D == TEXT('1') ? 0.7f : D == TEXT('2') ? 1.3f : 1.6f);
			}
		}
		for (int32 i = 0; i < NumNamed; ++i)
		{
			Bone[i] = S.FindBoneIndex(Names[i]);
			if (Bone[i] == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("ANTMETA no bone %s"), Names[i]); return false; }
			Role[Bone[i]] = i;
			Limb[i] = FQuat::Identity;
		}
		const FVector Fwd(0.f, 1.f, 0.f);
		auto Along = [&](int32 A, int32 B) { Limb[A] = LimbFrame((At(B) - At(A)).GetSafeNormal(), Fwd); };
		for (int32 s = 0; s < 2; ++s)
		{
			Along(UpArmL + s, LoArmL + s); Along(LoArmL + s, HandL + s); Along(ThighL + s, CalfL + s); Along(CalfL + s, FootL + s);
			const int32 Mid = S.FindBoneIndex(s == 0 ? TEXT("middle_01_l") : TEXT("middle_01_r"));
			Limb[HandL + s] = Mid != INDEX_NONE ? LimbFrame((Rest[Mid].GetLocation() - At(HandL + s)).GetSafeNormal(), Fwd) : Limb[LoArmL + s];
		}
		HipMid = (At(ThighL) + At(ThighR)) * 0.5f;
		const TConstArrayView<FHumanSegDef> D = HumanBody::Segs();
		K = float((D[HumanSeg::ThighL].Joint.Z - D[HumanSeg::FootL].Joint.Z) / FMath::Max(1.0, HipMid.Z - At(FootL).Z));
		bOk = true;
		return true;
	}
	FVector At(int32 Named) const { return Rest[Bone[Named]].GetLocation(); }
	int32 CutBone(int32 Lm) const { return Bone[Lm == 0 ? LoArmL : Lm == 1 ? LoArmR : Lm == 2 ? CalfL : Lm == 3 ? CalfR : Head]; }
	bool Under(int32 b, int32 Top) const { while (b > Top) { b = Parent[b]; } return b == Top; }
};

static FMetaRig& MetaRig() { static FMetaRig R; return R; }

static int32 AddDadHair(AActor* Owner, USkeletalMeshComponent* FaceC, TArray<UPrimitiveComponent*>* Out)
{
	int32 Hairs = 0;
	if (!FaceC) { return 0; }
	static const bool bBald = FParse::Param(FCommandLine::Get(), TEXT("AntBald"));
	for (const TCHAR* G : { TEXT("Hair_S_HairLoss"), TEXT("Mustache_L_Full"), TEXT("Eyebrows_M_Thick") })
	{
		UGroomAsset* A = bBald ? nullptr : LoadDad<UGroomAsset>(*FString::Printf(TEXT("Grooms/%s"), G));
		UGroomBindingAsset* B = bBald ? nullptr : LoadDad<UGroomBindingAsset>(*FString::Printf(TEXT("Game/%s_Bind"), G));
		if (!A || !B || !FaceC) { continue; }
		UGroomComponent* H = NewObject<UGroomComponent>(Owner, FName(*FString::Printf(TEXT("Meta_%s"), G)));
		H->SetupAttachment(FaceC);
		H->SetGroomAsset(A, B);
		H->BoundsScale = 3.f;
		H->SetForcedLOD(3);   // the first level made of cards (0-2 are strands, which this game does not draw)
		H->SetVisibility(false);
		H->RegisterComponent();
		H->PrecachePSOs();    // made at run time: nobody else asks for them, and the proxy insists
		H->SetVisibility(true);
		Owner->AddInstanceComponent(H);
		if (Out) { Out->Add(H); }
		++Hairs;
	}
	return Hairs;
}

void AHumanCharacter::SetupMetaBody()
{
	static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("AntOldDad"));
	if (bOld || MetaBody || Fig != HumanFig::Dad || !bNewBody || GetNetMode() == NM_DedicatedServer) { return; }
	USkeletalMesh* Body = LoadDad<USkeletalMesh>(TEXT("Game/SK_Dad_Body"));
	USkeletalMesh* Face = LoadDad<USkeletalMesh>(TEXT("Game/SK_Dad_Face"));
	USkeletalMesh* Outfit = LoadDad<USkeletalMesh>(TEXT("Game/SK_Dad_Outfit"));
	FMetaRig& R = MetaRig();
	if (!Body || !Face || !(R.bOk || R.Init(Body)))
	{
		UE_LOG(LogTemp, Warning, TEXT("ANTMETA the new Dad is not here (body %d face %d): the old one is drawn"), Body ? 1 : 0, Face ? 1 : 0);
		return;
	}
	MetaBody = NewObject<UHumanSkinComponent>(this, TEXT("MetaBody"));
	MetaBody->SetupAttachment(BodyPivot);
	MetaBody->SetSkinnedAssetAndUpdate(Body);
	MetaBody->SetRelativeTransform(FTransform(CompToBody, FVector::ZeroVector, FVector(R.K)));
	auto Common = [](USkinnedMeshComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(true);
		C->BoundsScale = 3.f;
		C->bUseAttachParentBound = false;
	};
	Common(MetaBody);
	MetaBody->RegisterComponent();
	AddInstanceComponent(MetaBody);
	auto Follow = [&](USkeletalMesh* M, const TCHAR* Name) -> USkeletalMeshComponent*
	{
		if (!M) { return nullptr; }
		USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(this, Name);
		C->SetupAttachment(MetaBody);
		C->SetSkeletalMeshAsset(M);
		Common(C);
		C->RegisterComponent();
		C->SetLeaderPoseComponent(MetaBody);
		AddInstanceComponent(C);
		MetaParts.Add(C);
		return C;
	};
	USkeletalMeshComponent* FaceC = Follow(Face, TEXT("MetaFace"));
	Follow(Outfit, TEXT("MetaOutfit"));
	FaceLead = MakeFaceLead(this, MetaBody, FaceC, nullptr);
	const int32 Hairs = AddDadHair(this, FaceC, &MetaHair);
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		if (i == HumanSeg::FootL || i == HumanSeg::FootR) { continue; }   // his pink slippers stay on
		// Not SetVisibility: what asks "is he visible" (the climbing, the inside of him, the AI) must go on getting a yes.
		Segs[i]->SetRenderInMainPass(false);
		Segs[i]->SetRenderInDepthPass(false);
		Segs[i]->SetCastShadow(false);
		Segs[i]->SetAffectDynamicIndirectLighting(false);
		Segs[i]->SetAffectDistanceFieldLighting(false);
	}
	PoseMetaBody();
	UE_LOG(LogTemp, Display, TEXT("ANTMETA the Dad is a MetaHuman: %d bones, %.2f uu/cm, outfit %d, hair %d of 3"), R.Rest.Num(), R.K, Outfit ? 1 : 0, Hairs);
}

void AHumanCharacter::PoseMetaBody()
{
	FMetaRig& R = MetaRig();
	if (!MetaBody || !R.bOk || MetaBody->BoneSpaceTransforms.Num() != R.Rest.Num()) { return; }
	using M = FMetaRig;
	const FQuat A = CompToBody, Ai = CompToBody.Inverse();
	FVector P[HumanSeg::Count];
	FQuat Q[HumanSeg::Count];   // turns away from the rest pose, component frame
	for (int32 i = 0; i < HumanSeg::Count; ++i)
	{
		P[i] = Ai.RotateVector(Segs[i]->GetRelativeLocation()) / R.K;
		Q[i] = Ai * Segs[i]->GetRelativeRotation().Quaternion() * A;
	}
	const FVector Fwd(0.f, 1.f, 0.f);
	static TArray<FTransform> C;
	const int32 N = R.Rest.Num();
	C.SetNum(N);
	FQuat LimbNow[M::NumNamed];
	float Stretch[M::NumNamed];
	for (int32 i = 0; i < M::NumNamed; ++i) { LimbNow[i] = FQuat::Identity; Stretch[i] = 1.f; }

	/** Two bones from Root to Target, the joint towards Hint; a target out of reach stretches the limb a little, so what the hand holds stays in the hand. */
	auto Solve = [&](int32 Up, int32 Lo, int32 End, const FVector& Root, const FVector& Target, const FVector& Hint, const FVector& FrontUp, const FVector& FrontLo)
	{
		const float L1 = (float)FVector::Dist(R.At(Up), R.At(Lo)), L2 = (float)FVector::Dist(R.At(Lo), R.At(End));
		const FVector To = Target - Root;
		const float D = FMath::Max(1.f, (float)To.Size());
		const float S = FMath::Clamp(D / ((L1 + L2) * 0.995f), 1.f, 1.45f);
		const float a = L1 * S, b = L2 * S, d = FMath::Clamp(D, FMath::Abs(a - b) + 0.5f, a + b - 0.01f);
		const FVector Dir = To / D;
		FVector Side = (Hint - Root) - Dir * FVector::DotProduct(Hint - Root, Dir);
		if (!Side.Normalize(0.05f)) { Side = (FrontUp - Dir * FVector::DotProduct(FrontUp, Dir)).GetSafeNormal(); }
		const float x = (a * a - b * b + d * d) / (2.f * d);
		const FVector Joint = Root + Dir * x + Side * FMath::Sqrt(FMath::Max(0.f, a * a - x * x));
		Stretch[Up] = S; Stretch[Lo] = S;
		LimbNow[Up] = LimbFrame((Joint - Root).GetSafeNormal(), FrontUp);
		LimbNow[Lo] = LimbFrame((Root + Dir * d - Joint).GetSafeNormal(), FrontLo);
	};

	for (int32 b = 0; b < N; ++b)
	{
		const int32 Pa = R.Parent[b];
		const FQuat Rest = R.Rest[b].GetRotation();
		if (Pa < 0) { C[b] = R.Rest[b]; continue; }
		const FTransform Local = R.Rest[b].GetRelativeTransform(R.Rest[Pa]);
		const float St = R.Role[Pa] >= 0 ? Stretch[R.Role[Pa]] : 1.f;
		FVector Loc = C[Pa].GetLocation() + C[Pa].GetRotation().RotateVector(Local.GetLocation() * St);
		FQuat Rot = C[Pa].GetRotation() * Local.GetRotation();
		const int32 Bn = R.Role[b];
		auto Turn = [&](const FQuat& T) { Rot = T * Rest; };
		switch (Bn)
		{
		case M::Pelvis: Turn(Q[HumanSeg::Pelvis]); Loc = P[HumanSeg::Pelvis] + Q[HumanSeg::Pelvis].RotateVector(R.At(M::Pelvis) - R.HipMid); break;
		case M::Spine1: Turn(FQuat::Slerp(Q[HumanSeg::Pelvis], Q[HumanSeg::Belly], 0.5f)); break;
		case M::Spine2: Turn(Q[HumanSeg::Belly]); break;
		case M::Spine3: Turn(FQuat::Slerp(Q[HumanSeg::Belly], Q[HumanSeg::Chest], 0.5f)); break;
		case M::Spine4: case M::Spine5: case M::ClavL: case M::ClavR: Turn(Q[HumanSeg::Chest]); break;
		case M::Neck1: Turn(FQuat::Slerp(Q[HumanSeg::Chest], Q[HumanSeg::Neck], 0.7f)); break;
		case M::Neck2: Turn(FQuat::Slerp(Q[HumanSeg::Neck], Q[HumanSeg::Head], 0.5f)); break;
		case M::Head: Turn(Q[HumanSeg::Head]); break;
		case M::UpArmL: case M::UpArmR:
		{
			const int32 s = Bn - M::UpArmL, U = s == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR;
			Solve(Bn, M::LoArmL + s, M::HandL + s, Loc, P[U + 2], P[U + 1], Q[U].RotateVector(Fwd), Q[U + 1].RotateVector(Fwd));
			Rot = LimbNow[Bn] * R.Limb[Bn].Inverse() * Rest;
			break;
		}
		case M::ThighL: case M::ThighR:
		{
			const int32 s = Bn - M::ThighL, U = s == 0 ? HumanSeg::ThighL : HumanSeg::ThighR;
			Solve(Bn, M::CalfL + s, M::FootL + s, Loc, P[U + 2], P[U + 1], Q[U].RotateVector(Fwd), Q[U + 1].RotateVector(Fwd));
			Rot = LimbNow[Bn] * R.Limb[Bn].Inverse() * Rest;
			break;
		}
		case M::LoArmL: case M::LoArmR: case M::CalfL: case M::CalfR: Rot = LimbNow[Bn] * R.Limb[Bn].Inverse() * Rest; break;
		case M::HandL: case M::HandR:
		{
			const FQuat& H = Q[Bn == M::HandL ? HumanSeg::HandL : HumanSeg::HandR];
			Rot = LimbFrame(H.RotateVector(FVector::DownVector), H.RotateVector(Fwd)) * R.Limb[Bn].Inverse() * Rest;
			break;
		}
		case M::FootL: Turn(Q[HumanSeg::FootL]); break;
		case M::FootR: Turn(Q[HumanSeg::FootR]); break;
		default:
			if (R.Curl[b] != 0.f)
			{
				// the fingers: the whole curl of the old one-piece fingers, shared out over the joints
				const bool bL = R.Curl[b] > 0.f;
				const int32 HS = bL ? HumanSeg::HandL : HumanSeg::HandR;
				const FQuat Bend = Q[HS] * Scaled(Q[HS].Inverse() * Q[HS + 1], FMath::Abs(R.Curl[b])) * Q[HS].Inverse();
				const int32 Hb = R.Bone[bL ? M::HandL : M::HandR];
				Rot = Bend * C[Hb].GetRotation() * R.Rest[Hb].GetRotation().Inverse() * Rest;
			}
			break;
		}
		C[b] = FTransform(Rot.GetNormalized(), Loc);
	}
	for (int32 b = 0; b < N; ++b)
	{
		if (C[b].ContainsNaN()) { return; }
	}
	for (int32 l = 0; LostLimbs != 0 && l < HumanGore::NumLimbs; ++l)
	{
		// a limb that is gone: its bones shrink to nothing at the cut
		if (!((LostLimbs >> l) & 1)) { continue; }
		const int32 Cut = R.CutBone(l);
		const FVector At = C[Cut].GetLocation();
		for (int32 b = Cut; b < N; ++b) { if (R.Under(b, Cut)) { C[b].SetLocation(At); C[b].SetScale3D(FVector::ZeroVector); } }
	}
	CastChecked<UHumanSkinComponent>(MetaBody)->Comp = C;
	MetaBody->RefreshBoneTransforms();
	MetaBody->UpdateBounds();
	MetaBody->MarkRenderDynamicDataDirty();
	PoseFace(C);
	for (USkeletalMeshComponent* S : MetaParts)
	{
		if (S) { S->UpdateBounds(); S->MarkRenderDynamicDataDirty(); }
	}
}

void AHumanCharacter::ShowMetaHead(bool bShow)
{
	for (UPrimitiveComponent* H : MetaHair) { if (H) { H->SetVisibility(bShow); } }
}

void AHumanCharacter::BuildMetaLimb(AActor* Owner, USceneComponent* Parent, uint8 Limb, const FQuat& Q, const FVector& Mid)
{
	FMetaRig& R = MetaRig();
	USkeletalMesh* Body = LoadDad<USkeletalMesh>(TEXT("Game/SK_Dad_Body"));
	if (!R.bOk || !Body || !Owner) { return; }
	const TConstArrayView<FHumanSegDef> D = HumanBody::Segs();
	// the cut and the way the limb runs, in the standing body's frame (as LimbLine in HumanGore.cpp), brought into the skin's
	const int32 A = Limb == 0 ? HumanSeg::ForearmL : Limb == 1 ? HumanSeg::ForearmR : Limb == 2 ? HumanSeg::ShinL : Limb == 3 ? HumanSeg::ShinR : HumanSeg::Head;
	const int32 Cut = R.CutBone(Limb);
	const int32 Next = Limb == 0 ? R.Bone[FMetaRig::HandL] : Limb == 1 ? R.Bone[FMetaRig::HandR] : Limb == 2 ? R.Bone[FMetaRig::FootL] : Limb == 3 ? R.Bone[FMetaRig::FootR] : INDEX_NONE;
	const FVector Jc = CompToBody.Inverse().RotateVector(D[A].Joint) / R.K;
	const FVector J0 = R.Rest[Cut].GetLocation();
	const FQuat Sw = Next == INDEX_NONE ? FQuat::Identity : FQuat::FindBetweenVectors((R.Rest[Next].GetLocation() - J0).GetSafeNormal(), FVector::DownVector);
	UHumanSkinComponent* Skin = NewObject<UHumanSkinComponent>(Owner, TEXT("LimbSkin"));
	Skin->SetupAttachment(Parent);
	Skin->SetSkinnedAssetAndUpdate(Body);
	Skin->SetRelativeTransform(FTransform(Q * CompToBody, -Q.RotateVector(Mid), FVector(R.K)));
	Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skin->BoundsScale = 3.f;
	Skin->ComponentTags.Add(TEXT("Part"));
	Skin->RegisterComponent();
	Owner->AddInstanceComponent(Skin);
	Skin->Comp.SetNum(R.Rest.Num());
	for (int32 b = 0; b < R.Rest.Num(); ++b)
	{
		if (b >= Cut && R.Under(b, Cut)) { Skin->Comp[b] = FTransform(Sw * R.Rest[b].GetRotation(), Jc + Sw.RotateVector(R.Rest[b].GetLocation() - J0)); }
		else { Skin->Comp[b] = FTransform(FQuat::Identity, Jc, FVector::ZeroVector); }
	}
	Skin->RefreshBoneTransforms();
	if (Limb != HumanGore::HeadOff) { return; }
	if (USkeletalMesh* Face = LoadDad<USkeletalMesh>(TEXT("Game/SK_Dad_Face")))
	{
		USkeletalMeshComponent* F = NewObject<USkeletalMeshComponent>(Owner, TEXT("LimbFace"));
		F->SetupAttachment(Skin);
		F->SetSkeletalMeshAsset(Face);
		F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		F->BoundsScale = 3.f;
		F->ComponentTags.Add(TEXT("Part"));
		F->RegisterComponent();
		F->SetLeaderPoseComponent(Skin);
		MakeFaceLead(Owner, Skin, F, &Skin->Comp);
		Owner->AddInstanceComponent(F);
		AddDadHair(Owner, F, nullptr);
	}
}
