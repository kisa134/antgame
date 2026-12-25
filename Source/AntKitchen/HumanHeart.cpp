// v15.9: what they feel. The server picks a mood (from what happens to them and from what they see happen), it comes out as a voice;
// every machine draws the face. The new Dad's face is posed here bone by bone (no animation asset): the jaw, the lips, the lids, the brows, the eyes.
#include "HumanCharacter.h"
#include "HumanGore.h"
#include "AntAudio.h"
#include "FolkCharacters.h"
#include "NpcRoutine.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

namespace
{
	struct FFace { float Jaw, Smile, BrowIn, BrowOut, Lid, Wry; };   // degrees; -1..1; cm-ish -1..1; lid -1 wide .. 1 shut; Wry: one brow against the other
	const FFace GFace[] = {
		{ 0.5f, 0.10f, 0.f, 0.f, 0.05f, 0.f },       // Calm
		{ 6.f, 0.95f, 0.1f, 0.25f, 0.22f, 0.f },     // Joy
		{ 13.f, 0.f, 0.9f, 1.f, -0.8f, 0.f },        // Surprise
		{ 2.5f, -0.25f, 0.4f, -0.2f, 0.05f, 0.8f },  // Confused
		{ 11.f, -0.55f, 1.f, 0.25f, -1.f, 0.f },     // Fear
		{ 14.f, -0.65f, -0.5f, -0.3f, 0.65f, 0.f },  // Pain
		{ 7.f, -0.5f, -1.f, 0.1f, -0.2f, 0.f },      // Rage
		{ 0.5f, -0.6f, 0.8f, -0.3f, 0.28f, 0.f },    // Sad
		{ 8.f, -0.85f, 0.95f, -0.35f, 0.6f, 0.f },   // Cry
		{ 4.f, 0.f, 0.f, 0.f, 1.f, 0.f },            // Out
		{ 9.f, -0.1f, 0.2f, 0.f, 0.5f, 0.f } };      // Dead
	const TCHAR* const MoodName[] = { TEXT("calm"), TEXT("joy"), TEXT("surprise"), TEXT("confused"), TEXT("fear"), TEXT("pain"), TEXT("rage"), TEXT("sad"), TEXT("cry"), TEXT("out"), TEXT("dead") };
	static_assert(UE_ARRAY_COUNT(GFace) == (int32)EHumanMood::Count && UE_ARRAY_COUNT(MoodName) == (int32)EHumanMood::Count, "a face per mood");

	/** What the voice does with the mouth: how long, how wide, how often. */
	struct FVoice { EAntSfx Dad, Gran; float Secs, Jaw, Hz; };
	enum EVoice : uint8 { VNone, VScream, VPain, VCry, VGasp, VHuh, VLaugh, VPanic, VHum, VSigh, VFury, VNum };
	const FVoice GVoice[VNum] = {
		{ EAntSfx::Count, EAntSfx::Count, 0.f, 0.f, 0.f },
		{ EAntSfx::DadScream, EAntSfx::GranScream, 3.4f, 20.f, 0.f },
		{ EAntSfx::DadPain, EAntSfx::GranMoan, 3.0f, 15.f, 0.7f },
		{ EAntSfx::DadCry, EAntSfx::GranCry, 4.6f, 11.f, 2.1f },
		{ EAntSfx::DadGasp, EAntSfx::GranGasp, 1.0f, 12.f, 0.f },
		{ EAntSfx::DadHuh, EAntSfx::GranHuh, 1.0f, 3.f, 0.f },
		{ EAntSfx::DadLaugh, EAntSfx::GranLaugh, 2.6f, 11.f, 4.5f },
		{ EAntSfx::DadPanic, EAntSfx::GranPanic, 2.8f, 8.f, 3.f },
		{ EAntSfx::DadHum, EAntSfx::GranHum, 2.8f, 1.5f, 1.2f },
		{ EAntSfx::DadSigh, EAntSfx::Count, 2.0f, 6.f, 0.f },
		{ EAntSfx::DadFury, EAntSfx::Count, 2.6f, 17.f, 0.f } };

	/** The face mesh: its rest pose, what holds each bone (a bone of the body), and how much each group moves it. */
	struct FFaceRig
	{
		struct FB { FTransform Rest; int32 Anchor = 0, Body = 0; float Jaw = 0.f, Corner = 0.f, BrowIn = 0.f, BrowOut = 0.f, LidUp = 0.f, LidLo = 0.f, Eye = 0.f, Cheek = 0.f, Side = 0.f; };
		TArray<FB> B;
		TArray<FTransform> AnchorRestInv;
		FVector JawAt = FVector::ZeroVector, EyeAt[2] = { FVector::ZeroVector, FVector::ZeroVector };
		bool bOk = false;

		bool Init(const USkeletalMesh* Face, const USkeletalMesh* Body)
		{
			const FReferenceSkeleton& S = Face->GetRefSkeleton();
			const FReferenceSkeleton& BS = Body->GetRefSkeleton();
			const int32 N = S.GetNum();
			B.SetNum(N); AnchorRestInv.SetNum(N);
			auto Set = [](float& V, float W) { V = FMath::Max(V, W); };
			for (int32 i = 0; i < N; ++i)
			{
				const int32 Pa = S.GetParentIndex(i);
				FB& X = B[i];
				X.Rest = Pa >= 0 ? S.GetRefBonePose()[i] * B[Pa].Rest : S.GetRefBonePose()[i];
				const int32 In = BS.FindBoneIndex(S.GetBoneName(i));
				X.Body = In != INDEX_NONE ? In : Pa >= 0 ? B[Pa].Body : 0;
				X.Anchor = In != INDEX_NONE ? i : Pa >= 0 ? B[Pa].Anchor : 0;
				AnchorRestInv[i] = X.Rest.Inverse();
				const FString Nm = S.GetBoneName(i).ToString();
				if (!Nm.StartsWith(TEXT("FACIAL"))) { continue; }
				X.Side = Nm.Contains(TEXT("_L_")) ? 1.f : Nm.Contains(TEXT("_R_")) ? -1.f : 0.f;
				auto Has = [&](const TCHAR* K) { return Nm.Contains(K, ESearchCase::CaseSensitive); };
				if (Nm == TEXT("FACIAL_C_Jaw")) { JawAt = X.Rest.GetLocation(); }
				if (Nm == TEXT("FACIAL_L_Eye")) { EyeAt[0] = X.Rest.GetLocation(); }
				if (Nm == TEXT("FACIAL_R_Eye")) { EyeAt[1] = X.Rest.GetLocation(); }
				if (Nm == TEXT("FACIAL_C_Jaw") || Has(TEXT("LipLower")) || Has(TEXT("MouthLower")) || Has(TEXT("MouthInteriorLower")) || Has(TEXT("TeethLower")) || Has(TEXT("Chin")) || Has(TEXT("Tongue"))) { X.Jaw = 1.f; }
				if (Has(TEXT("LipLowerOuter"))) { X.Jaw = 0.78f; }
				if (Has(TEXT("Jawline"))) { X.Jaw = X.Side == 0.f ? 1.f : 0.75f; }
				if (Has(TEXT("UnderChin"))) { X.Jaw = 0.6f; }
				if (Has(TEXT("LipCorner"))) { X.Jaw = 0.45f; X.Corner = 1.f; }
				if (Has(TEXT("CheekLower")) || Has(TEXT("CheekL"))) { Set(X.Jaw, 0.45f); X.Corner = 0.45f; }
				if (Has(TEXT("JawBulge"))) { X.Jaw = 0.45f; }
				if (Has(TEXT("JawRecess"))) { X.Jaw = 0.25f; }
				if (Has(TEXT("LipUpperOuter")) || Has(TEXT("LipLowerOuter"))) { X.Corner = 0.6f; }
				else if ((Has(TEXT("LipUpper")) || Has(TEXT("LipLower"))) && X.Side != 0.f) { X.Corner = 0.22f; }
				if (Has(TEXT("Nasolabial"))) { X.Corner = 0.5f; X.Cheek = 0.4f; }
				if (Has(TEXT("CheekInner"))) { X.Cheek = 1.f; }
				if (Has(TEXT("CheekOuter"))) { X.Cheek = 0.7f; }
				if (Has(TEXT("EyesackLower")) || Has(TEXT("EyesackL"))) { X.Cheek = 0.4f; }
				const float Skin = Has(TEXT("Skin")) ? 0.4f : 1.f;
				if (Has(TEXT("ForeheadIn"))) { X.BrowIn = Skin; X.BrowOut = 0.1f * Skin; }
				else if (Has(TEXT("ForeheadMid"))) { X.BrowIn = 0.5f * Skin; X.BrowOut = 0.5f * Skin; }
				else if (Has(TEXT("ForeheadOut"))) { X.BrowOut = Skin; }
				else if (Has(TEXT("Forehead"))) { X.BrowIn = 0.35f * Skin; X.BrowOut = 0.15f * Skin; }
				if (Has(TEXT("EyesackUpper")) || Has(TEXT("EyesackU"))) { X.BrowIn = 0.4f; X.BrowOut = 0.4f; }
				if (Has(TEXT("EyelidUpperA")) || Has(TEXT("EyelashesUpper"))) { X.LidUp = 1.f; }
				if (Has(TEXT("EyelidUpperB"))) { X.LidUp = 0.62f; }
				if (Has(TEXT("EyelidUpperFurrow"))) { X.LidUp = 0.25f; X.BrowOut = 0.2f; }
				if (Has(TEXT("EyelidLowerA"))) { X.LidLo = 1.f; }
				if (Has(TEXT("EyelidLowerB"))) { X.LidLo = 0.5f; }
				if (Nm == TEXT("FACIAL_L_Eye") || Nm == TEXT("FACIAL_R_Eye") || Has(TEXT("EyeParallel")) || Has(TEXT("Pupil"))) { X.Eye = 1.f; }
			}
			bOk = !JawAt.IsZero() && !EyeAt[0].IsZero();
			UE_LOG(LogTemp, Display, TEXT("ANTHEART face rig %d: %d bones, jaw %s, eye %s"), bOk ? 1 : 0, N, *JawAt.ToCompactString(), *EyeAt[0].ToCompactString());
			return bOk;
		}

		void Pose(const TArray<FTransform>& BodyComp, const FFace& F, const FVector2D& Look, TArray<FTransform>& Out) const
		{
			Out.SetNum(B.Num());
			const FQuat JawQ(FVector::XAxisVector, FMath::DegreesToRadians(-F.Jaw));
			const float Shut = F.Lid >= 0.f ? F.Lid : F.Lid * 0.36f;
			const FQuat Up(FVector::XAxisVector, FMath::DegreesToRadians(-40.f * Shut)), Lo(FVector::XAxisVector, FMath::DegreesToRadians(9.f * FMath::Max(0.f, F.Lid)));
			const FQuat EyeQ = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Look.X)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Look.Y));
			for (int32 i = 0; i < B.Num(); ++i)
			{
				const FB& X = B[i];
				if (!BodyComp.IsValidIndex(X.Body)) { Out[i] = X.Rest; continue; }
				if (X.Anchor == i) { Out[i] = BodyComp[X.Body]; continue; }
				FVector P = X.Rest.GetLocation(); FQuat Q = X.Rest.GetRotation();
				const int32 e = X.Side >= 0.f ? 0 : 1;
				auto Spin = [&](const FVector& C, const FQuat& T, float W) { const FQuat R = W >= 0.999f ? T : FQuat::Slerp(FQuat::Identity, T, W); P = C + R.RotateVector(P - C); Q = R * Q; };
				if (X.Eye > 0.f) { Spin(EyeAt[e], EyeQ, 1.f); }
				if (X.LidUp > 0.f) { Spin(EyeAt[e], Up, X.LidUp); }
				if (X.LidLo > 0.f) { Spin(EyeAt[e], Lo, X.LidLo); }
				if (X.Corner > 0.f) { P += FVector(X.Side * (F.Smile > 0.f ? 0.75f : 0.25f) * FMath::Abs(F.Smile), -0.30f * FMath::Abs(F.Smile), (F.Smile > 0.f ? 0.95f : 0.75f) * F.Smile) * X.Corner; }
				if (X.Cheek > 0.f) { P += FVector(0.f, 0.18f, 0.42f) * (X.Cheek * FMath::Max(0.f, F.Smile)); }
				const float Wry = X.Side * F.Wry;
				if (X.BrowIn > 0.f) { P.Z += X.BrowIn * 0.75f * (F.BrowIn + Wry); P.X -= X.Side * X.BrowIn * 0.25f * FMath::Max(0.f, -F.BrowIn); }
				if (X.BrowOut > 0.f) { P.Z += X.BrowOut * 0.75f * (F.BrowOut + Wry); }
				if (X.Jaw > 0.f) { Spin(JawAt, JawQ, X.Jaw); }
				Out[i] = FTransform(Q, P, X.Rest.GetScale3D()) * AnchorRestInv[X.Anchor] * BodyComp[X.Body];
			}
		}
	};
	FFaceRig& FaceRig(bool bGran) { static FFaceRig R[2]; return R[bGran ? 1 : 0]; }

	FFace Mix(const FFace& A, const FFace& B, float K)
	{
		auto L = [K](float a, float b) { return FMath::Lerp(a, b, K); };
		return { L(A.Jaw, B.Jaw), L(A.Smile, B.Smile), L(A.BrowIn, B.BrowIn), L(A.BrowOut, B.BrowOut), L(A.Lid, B.Lid), L(A.Wry, B.Wry) };
	}
}

/** A hidden mesh that carries the pose of the face; the drawn one (and its hair) follows it. */
USkinnedMeshComponent* AHumanCharacter::MakeFaceLead(AActor* Owner, USkinnedMeshComponent* BodySkin, USkeletalMeshComponent* FaceC, const TArray<FTransform>* Fixed)
{
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("AntStillFace"));
	USkeletalMesh* Face = FaceC ? FaceC->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMesh* Body = BodySkin ? Cast<USkeletalMesh>(BodySkin->GetSkinnedAsset()) : nullptr;
	const bool bGran = Face && Face->GetName().Contains(TEXT("Babka"));
	if (bOff || !Face || !Body || !(FaceRig(bGran).bOk || FaceRig(bGran).Init(Face, Body))) { return nullptr; }
	UHumanSkinComponent* L = NewObject<UHumanSkinComponent>(Owner, Fixed ? TEXT("LimbFaceLead") : TEXT("MetaFaceLead"));
	L->SetupAttachment(BodySkin);
	L->SetSkinnedAssetAndUpdate(Face);
	L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	L->SetCanEverAffectNavigation(false);
	L->BoundsScale = 3.f;
	L->SetVisibility(false);
	L->RegisterComponent();
	Owner->AddInstanceComponent(L);
	if (Fixed) { FaceRig(bGran).Pose(*Fixed, GFace[(int32)EHumanMood::Dead], FVector2D(6.f, 8.f), L->Comp); L->RefreshBoneTransforms(); }
	FaceC->SetLeaderPoseComponent(L);
	return L;
}

bool AHumanCharacter::FaceEyes(FVector* Out) const
{
	const FFaceRig& R = FaceRig(Fig == HumanFig::Grandma);
	Out[0] = R.EyeAt[0]; Out[1] = R.EyeAt[1];
	return R.bOk;
}

void AHumanCharacter::PoseFace(const TArray<FTransform>& BodyComp)
{
	UHumanSkinComponent* L = Cast<UHumanSkinComponent>(FaceLead);
	if (!L) { return; }
	const float Now = GetWorld()->GetTimeSeconds(), Dt = FMath::Min(0.1f, Now - FaceAt);
	FaceAt = Now;
	static_assert(sizeof(FFace) == sizeof(float) * 6, "FaceNow");
	FFace& Cur = *reinterpret_cast<FFace*>(FaceNow);
	const EHumanMood M = (EHumanMood)FMath::Min<uint8>(MoodNet.Mood, (uint8)EHumanMood::Count - 1);
	Cur = Mix(Cur, GFace[(int32)M], 1.f - FMath::Exp(-Dt * (M == EHumanMood::Surprise || M == EHumanMood::Pain ? 16.f : 6.f)));
	FFace F = Cur;
	if (MoodNet.VoiceNo != SeenVoice) { SeenVoice = MoodNet.VoiceNo; VoiceAt = Now; }
	if (MoodNet.TalkNo != SeenTalk) { SeenTalk = MoodNet.TalkNo; TalkAt = Now; }
	const bool bAlive = M != EHumanMood::Dead && M != EHumanMood::Out;
	const FVoice& V = GVoice[FMath::Min<uint8>(MoodNet.Voice, VNum - 1)];
	const float VT = Now - VoiceAt;
	if (V.Secs > 0.f && VT < V.Secs)
	{
		const float Env = FMath::Clamp(VT / 0.12f, 0.f, 1.f) * FMath::Clamp((V.Secs - VT) / 0.5f, 0.f, 1.f);
		const float Beat = V.Hz > 0.f ? 0.55f + 0.45f * FMath::Sin(VT * V.Hz * UE_TWO_PI) : 0.92f + 0.08f * FMath::Sin(VT * 38.f);
		F.Jaw = FMath::Max(F.Jaw, V.Jaw * Env * Beat + 2.f);
		F.Smile += 0.12f * Env * FMath::Sin(VT * 9.f);
	}
	else if (bAlive && Now - TalkAt < MoodNet.TalkLen * 0.1f) { F.Jaw += 7.f * FMath::Abs(FMath::Sin(Now * 11.f) * FMath::Sin(Now * 4.7f + 1.f)); }
	if (bAlive)
	{
		if (Now > NextBlink) { BlinkAt = Now; NextBlink = Now + FMath::FRandRange(1.6f, 5.5f); }
		const float B = (Now - BlinkAt) / 0.17f;
		if (B < 1.f) { F.Lid = FMath::Lerp(F.Lid, 1.f, FMath::Sin(B * UE_PI)); }
		if (Now > NextGlance) { NextGlance = Now + FMath::FRandRange(0.4f, M == EHumanMood::Fear ? 0.8f : 2.8f); Glance = FVector2D(FMath::FRandRange(-9.f, 9.f), FMath::FRandRange(-6.f, 3.f)); }
		F.Jaw += 0.4f * FMath::Sin(Now * 1.3f);
	}
	F.Jaw = FMath::Clamp(F.Jaw, 0.f, 27.f);
	EyeLook = FMath::Lerp(EyeLook, Glance, FMath::Min(1.f, Dt * 22.f));
	FaceRig(Fig == HumanFig::Grandma).Pose(BodyComp, F, EyeLook, L->Comp);
	L->RefreshBoneTransforms();
}

// ---------------------------------------------------------------------------------------------
// What they feel (server)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::Voice(uint8 V)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (V == VNone || V >= VNum || Now < VoiceFree) { return; }
	const EAntSfx Id = Fig == HumanFig::Grandma ? GVoice[V].Gran : GVoice[V].Dad;
	if (Id == EAntSfx::Count) { return; }
	VoiceFree = Now + GVoice[V].Secs * 0.85f;
	MoodNet.Voice = V; ++MoodNet.VoiceNo;
	AntAudio::Everyone(this, Id, Segs[HumanSeg::Head]->Bounds.Origin, 1.f);
}

void AHumanCharacter::SetMood(EHumanMood M, float Secs, bool bLoud)
{
	if (!HasAuthority() || Fig == HumanFig::Kid) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (MoodNet.Mood != (uint8)M) { UE_LOG(LogTemp, Display, TEXT("ANTHEART %s: %s"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), MoodName[(int32)M]); }
	MoodNet.Mood = (uint8)M;
	MoodEnd = Now + Secs;
	NextVoice = Now + FMath::FRandRange(3.5f, 6.f);
	if (!bLoud) { return; }
	switch (M)
	{
	case EHumanMood::Joy: Voice(VLaugh); break;
	case EHumanMood::Surprise: Voice(VGasp); break;
	case EHumanMood::Confused: Voice(VHuh); break;
	case EHumanMood::Fear: VoiceFree = 0.f; Voice(VScream); break;
	case EHumanMood::Pain: VoiceFree = 0.f; Voice(VPain); break;
	case EHumanMood::Rage: Voice(VFury); break;
	case EHumanMood::Sad: Voice(VSigh); break;
	case EHumanMood::Cry: Voice(VCry); break;
	default: break;
	}
}

/** Something happened before his eyes: he does not get it at once. */
void AHumanCharacter::Witness(AHumanCharacter* Who, float Bad)
{
	if (bManDead || bKnockedOut || Fig == HumanFig::Kid || IsPlayerControlled()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextWitness && Bad <= WitnessBad) { return; }
	const FVector Eye = Segs[HumanSeg::Head]->Bounds.Origin, At = Who->Segs[HumanSeg::Chest]->Bounds.Origin;
	if (FVector::Dist(Eye, At) > 11000.f) { return; }
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(Witness), false, this);
	Q.AddIgnoredActor(Who);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Eye, At, FCollisionObjectQueryParams(ECC_WorldStatic), Q) && FVector::Dist(Eye, At) > 2500.f) { return; }
	NextWitness = Now + 14.f; WitnessBad = Bad; WitnessAt = At;
	Beats.Reset();
	Beats.Add({ EHumanMood::Surprise, 0.9f, true });
	Beats.Add({ EHumanMood::Confused, Bad >= 3.f ? 0.9f : 2.0f, Bad < 3.f });
	if (Bad >= 2.f) { Beats.Add({ EHumanMood::Fear, 4.2f, true }); }
	if (Bad >= 3.f) { Beats.Add({ EHumanMood::Cry, 11.f, true }); Beats.Add({ EHumanMood::Sad, 25.f, true }); }
	else if (Bad < 2.f) { Beats.Add({ EHumanMood::Sad, 4.f, false }); }
	MoodEnd = 0.f;
	UE_LOG(LogTemp, Display, TEXT("ANTHEART %s sees it (%.0f)"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), Bad);
}

void AHumanCharacter::Speaks(UWorld* W, bool bDad, int32 Chars)
{
	for (TActorIterator<AHumanCharacter> It(W); It; ++It)
	{
		if (It->Fig == (bDad ? HumanFig::Dad : HumanFig::Grandma)) { ++It->MoodNet.TalkNo; It->MoodNet.TalkLen = (uint8)FMath::Clamp(Chars * 6 / 10 + 4, 6, 50); }
	}
}

bool AHumanCharacter::IsShaken() const
{
	const EHumanMood M = (EHumanMood)MoodNet.Mood;
	return Beats.Num() > 0 || (GetWorld()->GetTimeSeconds() < NextWitness && (M == EHumanMood::Surprise || M == EHumanMood::Confused || M == EHumanMood::Fear || M == EHumanMood::Cry));
}

void AHumanCharacter::TickMood(float Dt)
{
	if (!HasAuthority() || Fig == HumanFig::Kid) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextMood) { return; }
	NextMood = Now + 0.12f;
	const EHumanMood M = (EHumanMood)MoodNet.Mood;
	if (MoodHp < 0.f) { MoodHp = Health; MoodLost = LostLimbs; bMoodDead = bManDead; NextIdle = Now + FMath::FRandRange(12.f, 30.f); }
	// ---- to himself
	const float Lost = MoodHp - Health;
	const bool bSnap = (Broken & ~MoodBroken) != 0;
	MoodBroken = Broken;
	const bool bTorn = (LostLimbs & ~MoodLost) != 0, bDied = bManDead && !bMoodDead;
	MoodHp = Health; MoodLost = LostLimbs; bMoodDead = bManDead;
	const float Bad = bDied || bTorn ? 3.f : bSnap || Lost > 0.09f * MaxHealth ? 2.f : Lost > 0.035f * MaxHealth ? 1.f : 0.f;
	if (Bad > 0.f) { for (TActorIterator<AHumanCharacter> It(GetWorld()); It; ++It) { if (*It != this) { It->Witness(this, Bad); } } }
	if (bManDead) { Beats.Reset(); MoodNet.Mood = (uint8)EHumanMood::Dead; return; }
	if (bKnockedOut) { Beats.Reset(); MoodNet.Mood = (uint8)EHumanMood::Out; return; }
	if (M == EHumanMood::Dead || M == EHumanMood::Out) { SetMood(EHumanMood::Confused, 3.f, true); return; }
	if (bTorn) { Beats.Reset(); SetMood(EHumanMood::Fear, 7.f, true); return; }
	if (FleshNet.Fire > 0) { if (M != EHumanMood::Pain || Now > MoodEnd) { Beats.Reset(); SetMood(EHumanMood::Pain, 3.2f, true); } return; }
	if (bSnap) { return; }   // (BreakBone has set his mood)
	if (Bad >= 2.f && Now > NextPain) { NextPain = Now + 2.5f; Beats.Reset(); SetMood(EHumanMood::Pain, 2.6f, true); return; }
	if (Bad >= 1.f && Beats.Num() == 0 && M != EHumanMood::Fear && M != EHumanMood::Cry) { SetMood(EHumanMood::Pain, 0.9f, false); return; }
	// ---- the next beat of a story
	if (Now > MoodEnd)
	{
		if (Beats.Num() > 0) { const FBeat B = Beats[0]; Beats.RemoveAt(0); SetMood(B.Mood, B.Secs, B.bLoud); return; }
		const EHumanMood Base = Rage >= 2 ? EHumanMood::Rage : EHumanMood::Calm;
		if (M != Base) { SetMood(Base, 1.f, false); NextIdle = Now + FMath::FRandRange(15.f, 35.f); }
	}
	// ---- it goes on: again and again while it lasts
	if (Now > NextVoice)
	{
		NextVoice = Now + FMath::FRandRange(4.f, 7.f);
		if (M == EHumanMood::Fear) { Voice(VPanic); }
		else if (M == EHumanMood::Cry) { Voice(VCry); }
		else if (M == EHumanMood::Sad && FMath::FRand() < 0.4f) { Voice(VSigh); }
	}
	// ---- an ordinary day
	if (M == EHumanMood::Calm && Now > NextIdle && !IsPlayerControlled())
	{
		NextIdle = Now + FMath::FRandRange(28.f, 65.f);
		const float R = FMath::FRand();
		if (R < 0.5f) { Voice(VHum); MoodNet.Mood = (uint8)EHumanMood::Joy; MoodEnd = Now + 3.f; }
		else if (R < 0.7f) { SetMood(EHumanMood::Joy, 3.f, true); }
		else { Voice(VSigh); }
	}
}
