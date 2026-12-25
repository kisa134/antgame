// v15.17: a body cut anywhere (see HumanCarve.h).
#include "HumanCarve.h"
#include "HumanCharacter.h"
#include "HumanBody.h"
#include "HumanGore.h"
#include "AntAudio.h"
#include "AntFood.h"
#include "AntGuts.h"
#include "AntTypes.h"
#include "AntWeapon.h"
#include "KitchenLoot.h"
#include "Async/ParallelFor.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

using namespace HumanCarve;

namespace
{
	const int32 ParentOf[NumReg] = { -1, Trunk, Trunk, UArmL, FArmL, Trunk, UArmR, FArmR, Trunk, ThighL, ShinL, Trunk, ThighR, ShinR };
	const TCHAR* JointBone[NumReg] = { TEXT("pelvis"), TEXT("neck_01"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
		TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") };
	const TCHAR* EndBone[NumReg] = { TEXT("spine_05"), TEXT("head"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("middle_01_l"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("middle_01_r"),
		TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") };

	struct FBase { FSoup S; TArray<FTransform> Rest; int32 Joint[NumReg]; int32 End[NumReg]; TArray<uint8> BoneReg; bool bTried = false, bOk = false; };
	FBase GBase[2];
	TMap<int32, TSharedPtr<FPiece>> GPieces;
	int32 GNextId = 1;

	UMaterialInterface* Rooted(UMaterialInterface* M) { if (M && !M->IsRooted()) { M->AddToRoot(); } return M; }

	UMaterialInterface* MeatMat()
	{
		static UMaterialInterface* M = nullptr;
		if (!M) { M = Rooted(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mess/M_Meat.M_Meat"), nullptr, LOAD_NoWarn | LOAD_Quiet)); }
		return M;
	}

	/** The triangles of one skinned mesh, its bones renamed into the body's. */
	bool Take(FBase& Bs, USkeletalMesh* M, const FReferenceSkeleton& Sk, bool bFace, bool bSkin)
	{
		FSkeletalMeshRenderData* RD = M ? M->GetResourceForRendering() : nullptr;
		if (!RD) { return false; }
		const FReferenceSkeleton& Mine = M->GetRefSkeleton();
		TArray<int32> Map; Map.SetNum(Mine.GetNum());
		for (int32 b = 0; b < Mine.GetNum(); ++b)
		{
			int32 q = b, f = INDEX_NONE;
			while (q >= 0 && f == INDEX_NONE) { f = Sk.FindBoneIndex(Mine.GetBoneName(q)); q = Mine.GetParentIndex(q); }
			Map[b] = FMath::Max(0, f);
		}
		for (int32 l = 0; l < RD->LODRenderData.Num(); ++l)
		{
			const FSkeletalMeshLODRenderData& L = RD->LODRenderData[l];
			const FPositionVertexBuffer& PB = L.StaticVertexBuffers.PositionVertexBuffer;
			const FStaticMeshVertexBuffer& TB = L.StaticVertexBuffers.StaticMeshVertexBuffer;
			const FSkinWeightVertexBuffer* WB = L.GetSkinWeightVertexBuffer();
			const int32 N = (int32)L.GetNumVertices();
			if (N > 22000 && l + 1 < RD->LODRenderData.Num()) { continue; }
			if (!PB.GetVertexData() || !TB.GetTangentData() || !WB || !WB->GetNeedsCPUAccess() || !L.MultiSizeIndexContainer.IsIndexBufferValid()) { continue; }
			const int32 V0 = Bs.S.V.Num();
			Bs.S.V.SetNum(V0 + N);
			const FRawStaticIndexBuffer16or32Interface* IB = L.MultiSizeIndexContainer.GetIndexBuffer();
			for (const FSkelMeshRenderSection& Rs : L.RenderSections)
			{
				if (Rs.bDisabled) { continue; }
				for (uint32 i = Rs.BaseVertexIndex; i < Rs.BaseVertexIndex + Rs.NumVertices; ++i)
				{
					FCarveVert& V = Bs.S.V[V0 + i];
					V.P = PB.VertexPosition(i);
					const FVector4f Z = TB.VertexTangentZ(i), X = TB.VertexTangentX(i);
					V.N = FVector3f(Z.X, Z.Y, Z.Z); V.X = FVector3f(X.X, X.Y, X.Z); V.Sg = Z.W < 0.f ? -1.f : 1.f;
					V.UV = TB.GetNumTexCoords() > 0 ? TB.GetVertexUV(i, 0) : FVector2f::ZeroVector;
					TArray<TPair<float, int32>, TInlineAllocator<12>> W;
					for (uint32 k = 0; k < WB->GetMaxBoneInfluences(); ++k)
					{
						const float w = WB->GetBoneWeight(i, k) / 65535.f;
						if (w <= 0.f) { continue; }
						const int32 Local = WB->GetBoneIndex(i, k);
						const int32 b = Map[Rs.BoneMap.IsValidIndex(Local) ? Rs.BoneMap[Local] : 0];
						bool bHad = false;
						for (auto& p : W) { if (p.Value == b) { p.Key += w; bHad = true; break; } }
						if (!bHad) { W.Emplace(w, b); }
					}
					W.Sort([](const auto& a, const auto& b) { return a.Key > b.Key; });
					float Sum = 0.f; for (int32 k = 0; k < FMath::Min(4, W.Num()); ++k) { Sum += W[k].Key; }
					for (int32 k = 0; k < 4; ++k) { V.B[k] = k < W.Num() ? (uint16)W[k].Value : 0; V.W[k] = k < W.Num() && Sum > 0.f ? W[k].Key / Sum : (k == 0 && W.Num() == 0 ? 1.f : 0.f); }
					V.Reg = Bs.BoneReg[V.B[0]];
				}
				FCarveSec& S = Bs.S.S.AddDefaulted_GetRef();
				const TArray<FSkeletalMaterial>& Ms = M->GetMaterials();
				S.Mat = Rooted(Ms.IsValidIndex(Rs.MaterialIndex) ? Ms[Rs.MaterialIndex].MaterialInterface.Get() : nullptr);
				S.bSkin = bSkin; S.bFace = bFace;
				S.T.Reserve(Rs.NumTriangles * 3);
				for (uint32 t = 0; t < Rs.NumTriangles * 3; ++t) { S.T.Add(V0 + (int32)IB->Get(Rs.BaseIndex + t)); }
			}
			UE_LOG(LogTemp, Display, TEXT("ANTCARVE took %s lod %d: %d vertices"), *M->GetName(), l, N);
			return true;
		}
		UE_LOG(LogTemp, Warning, TEXT("ANTCARVE %s keeps no triangles for the CPU"), *M->GetName());
		return false;
	}

	FMatrix44f SkinM(const FTransform& Rest, const FTransform& Now) { return FMatrix44f((Rest.Inverse() * Now).ToMatrixWithScale()); }

	void Skin(const FSoup& S, const TArray<FMatrix44f>& M, TArray<FVector3f>& Q, TArray<FVector3f>* Nq, TArray<FVector3f>* Xq)
	{
		const int32 N = S.V.Num();
		Q.SetNumUninitialized(N); if (Nq) { Nq->SetNumUninitialized(N); } if (Xq) { Xq->SetNumUninitialized(N); }
		ParallelFor(TEXT("AntCarveSkin"), N, 2048, [&](int32 i)
		{
			const FCarveVert& V = S.V[i];
			FVector3f P(0.f), Nn(0.f), X(0.f);
			for (int32 k = 0; k < 4; ++k)
			{
				if (V.W[k] <= 0.f) { continue; }
				const FMatrix44f& Mk = M[V.B[k]];
				const FVector4f p = Mk.TransformPosition(V.P);
				P += FVector3f(p.X, p.Y, p.Z) * V.W[k];
				if (Nq) { const FVector4f n = Mk.TransformVector(V.N); Nn += FVector3f(n.X, n.Y, n.Z) * V.W[k]; }
				if (Xq) { const FVector4f x = Mk.TransformVector(V.X); X += FVector3f(x.X, x.Y, x.Z) * V.W[k]; }
			}
			Q[i] = P; if (Nq) { (*Nq)[i] = Nn.GetSafeNormal(); } if (Xq) { (*Xq)[i] = X.GetSafeNormal(); }
		});
	}

	FCarveVert Mix(const FCarveVert& A, const FCarveVert& B, float T)
	{
		FCarveVert R = T < 0.5f ? A : B;
		R.P = FMath::Lerp(A.P, B.P, T); R.N = FMath::Lerp(A.N, B.N, T).GetSafeNormal(); R.X = FMath::Lerp(A.X, B.X, T).GetSafeNormal();
		R.UV = FMath::Lerp(A.UV, B.UV, T); R.UV1 = FMath::Lerp(A.UV1, B.UV1, T);
		R.C = FColor((uint8)FMath::Lerp((float)A.C.R, (float)B.C.R, T), (uint8)FMath::Lerp((float)A.C.G, (float)B.C.G, T), (uint8)FMath::Lerp((float)A.C.B, (float)B.C.B, T), A.C.A);
		TArray<TPair<float, uint16>, TInlineAllocator<8>> W;
		auto Add = [&](float w, uint16 b) { if (w <= 0.f) { return; } for (auto& p : W) { if (p.Value == b) { p.Key += w; return; } } W.Emplace(w, b); };
		for (int32 k = 0; k < 4; ++k) { Add(A.W[k] * (1.f - T), A.B[k]); Add(B.W[k] * T, B.B[k]); }
		W.Sort([](const auto& a, const auto& b) { return a.Key > b.Key; });
		float Sum = 0.f; for (int32 k = 0; k < FMath::Min(4, W.Num()); ++k) { Sum += W[k].Key; }
		for (int32 k = 0; k < 4; ++k) { R.W[k] = k < W.Num() ? W[k].Key / Sum : 0.f; R.B[k] = k < W.Num() ? W[k].Value : 0; }
		return R;
	}

	struct FHalf { FSoup S; TArray<FVector3f> Q; TArray<int32> Map; };
	struct FCarveEdge { FVector3f A, B; int32 I[2][2]; bool bSkin; };

	/** The triangles go to the side they are on; those the plane crosses are divided. Side: +1 / -1 for every vertex, Clip: the plane holds for it. */
	void Divide(const FSoup& S, const TArray<FVector3f>& Q, const TArray<float>& D, const TArray<uint8>& Clip, const TArray<int8>& Side, FHalf Out[2], TArray<FCarveEdge>& Cut)
	{
		for (int32 h = 0; h < 2; ++h)
		{
			Out[h].Map.Init(-1, S.V.Num());
			Out[h].S.S.SetNum(S.S.Num());
			for (int32 s = 0; s < S.S.Num(); ++s) { Out[h].S.S[s].Mat = Rooted(S.S[s].Mat); Out[h].S.S[s].bSkin = S.S[s].bSkin; Out[h].S.S[s].bCap = S.S[s].bCap; Out[h].S.S[s].bFace = S.S[s].bFace; }
		}
		auto Old = [&](int32 h, int32 i) { int32& m = Out[h].Map[i]; if (m < 0) { m = Out[h].S.V.Add(S.V[i]); Out[h].Q.Add(Q[i]); } return m; };
		TMap<uint64, int32> New[2];
		auto Mid = [&](int32 h, int32 a, int32 b) -> int32
		{
			if (a > b) { Swap(a, b); }
			const uint64 Key = ((uint64)a << 32) | (uint32)b;
			if (const int32* F = New[h].Find(Key)) { return *F; }
			const float T = FMath::Clamp(D[a] / (D[a] - D[b]), 0.f, 1.f);
			const int32 n = Out[h].S.V.Add(Mix(S.V[a], S.V[b], T));
			Out[h].Q.Add(FMath::Lerp(Q[a], Q[b], T));
			New[h].Add(Key, n);
			return n;
		};
		for (int32 s = 0; s < S.S.Num(); ++s)
		{
			const TArray<int32>& T = S.S[s].T;
			for (int32 t = 0; t + 2 < T.Num(); t += 3)
			{
				const int32 i[3] = { T[t], T[t + 1], T[t + 2] };
				const int32 Up = (Side[i[0]] > 0) + (Side[i[1]] > 0) + (Side[i[2]] > 0);
				const bool bAll = Clip[i[0]] && Clip[i[1]] && Clip[i[2]];
				if (Up == 0 || Up == 3 || !bAll)
				{
					const int32 h = Up >= 2 ? 0 : 1;
					Out[h].S.S[s].T.Append({ Old(h, i[0]), Old(h, i[1]), Old(h, i[2]) });
					continue;
				}
				const int32 Lone = Up == 1 ? 1 : -1;
				int32 k = 0; while ((Side[i[k]] > 0 ? 1 : -1) != Lone) { ++k; }
				const int32 a = i[k], b = i[(k + 1) % 3], c = i[(k + 2) % 3];
				const int32 h = Lone > 0 ? 0 : 1, o = 1 - h;
				const int32 X = Mid(h, a, b), Y = Mid(h, a, c), Xo = Mid(o, a, b), Yo = Mid(o, a, c);
				Out[h].S.S[s].T.Append({ Old(h, a), X, Y });
				const int32 bo = Old(o, b), co = Old(o, c);
				Out[o].S.S[s].T.Append({ Xo, bo, co, Xo, co, Yo });
				FCarveEdge E; E.A = Out[h].Q[X]; E.B = Out[h].Q[Y]; E.I[h][0] = X; E.I[h][1] = Y; E.I[o][0] = Xo; E.I[o][1] = Yo; E.bSkin = S.S[s].bSkin || S.S[s].bCap;
				Cut.Add(E);
			}
		}
	}

	struct FCapIn
	{
		FVector3f P, N;                        // the plane, in the frame of Q
		uint8 Kind = 5;                        // 0 one bone, 1 two bones, 2 the trunk, 3 the neck, 4 the head, 5 plain meat, 6 an organ
		TArray<FVector3f> Bones;               // where bones go through the plane
		float BoneR = 1.2f;                    // cm
		int32 Bone = 0; uint8 Reg = 0;         // what the inside of the cap hangs on
		const TArray<FMatrix44f>* Inv = nullptr; // posed -> rest (a body), null: a piece, Q is its own frame
	};

	/** Closes the cut on both halves: a disc of meat to the skin's edge, one for every separate outline. Returns how many. */
	int32 Close(FHalf Out[2], const TArray<FCarveEdge>& All, const FCapIn& In)
	{
		TArray<FCarveEdge> Cut;
		int32 SkinN = 0; for (const FCarveEdge& E : All) { SkinN += E.bSkin ? 1 : 0; }
		for (const FCarveEdge& E : All) { if (E.bSkin || SkinN < 10) { Cut.Add(E); } }
		if (Cut.Num() < 5) { return 0; }
		const FVector3f N = In.N;
		FVector3f U, W; N.FindBestAxisVectors(U, W);
		auto To2 = [&](const FVector3f& Q) { return FVector2f((Q - In.P) | U, (Q - In.P) | W); };
		// the separate outlines: edges that share their ends
		TArray<int32> Par; TMap<FIntPoint, int32> Node; TArray<FVector2f> Pt; TArray<int32> Rep;   // Rep: edge * 2 + end
		TFunction<int32(int32)> Root = [&](int32 a) { while (Par[a] != a) { Par[a] = Par[Par[a]]; a = Par[a]; } return a; };
		auto Get = [&](const FVector3f& Q, int32 Rp)
		{
			const FVector2f q = To2(Q);
			const FIntPoint K(FMath::RoundToInt(q.X * 12.f), FMath::RoundToInt(q.Y * 12.f));
			if (const int32* F = Node.Find(K)) { return *F; }
			const int32 n = Par.Num(); Par.Add(n); Pt.Add(q); Rep.Add(Rp); Node.Add(K, n); return n;
		};
		for (int32 e = 0; e < Cut.Num(); ++e) { const int32 a = Get(Cut[e].A, e * 2), b = Get(Cut[e].B, e * 2 + 1); Par[Root(a)] = Root(b); }
		struct FLoop { FBox2f Bx = FBox2f(ForceInit); TArray<int32> I; };
		TMap<int32, FLoop> Raw;
		for (int32 n = 0; n < Pt.Num(); ++n) { FLoop& L = Raw.FindOrAdd(Root(n)); L.Bx += Pt[n]; L.I.Add(n); }
		TArray<FLoop> Lo; for (auto& R : Raw) { Lo.Add(MoveTemp(R.Value)); }
		Lo.Sort([](const FLoop& a, const FLoop& b) { return a.Bx.GetArea() > b.Bx.GetArea(); });
		// an outline inside another (a mouth, a pocket, a torn edge) belongs to it
		for (int32 a = 0; a < Lo.Num(); ++a)
		{
			for (int32 b = Lo.Num() - 1; b > a; --b)
			{
				if (Lo[a].Bx.ExpandBy(0.3f).IsInside(Lo[b].Bx.GetCenter())) { Lo[a].Bx += Lo[b].Bx; Lo[a].I.Append(Lo[b].I); Lo.RemoveAt(b); }
			}
		}
		int32 Made = 0;
		for (const FLoop& L : Lo)
		{
			const FVector2f Sz = L.Bx.GetSize();
			if (L.I.Num() < 5 || Sz.GetMax() < 0.8f) { continue; }
			// the middle: the bone, if it goes through here
			FVector2f C(0.f); for (int32 i : L.I) { C += Pt[i]; } C /= (float)L.I.Num();
			C = FMath::Lerp(C, L.Bx.GetCenter(), 0.5f);
			uint8 Kind = In.Kind;
			FVector2f Bn[2] = { C, C }; int32 NB = 0;
			for (const FVector3f& b : In.Bones) { const FVector2f q = To2(b); if (NB < 2 && L.Bx.ExpandBy(-0.12f * Sz.GetMin()).IsInside(q)) { Bn[NB++] = q; } }
			if (Kind <= 1) { if (NB == 0) { Kind = 5; } else { C = NB == 2 ? (Bn[0] + Bn[1]) * 0.5f : Bn[0]; } }
			constexpr int32 K = 44;
			float R[K]; int32 Who[K];
			for (int32 k = 0; k < K; ++k) { R[k] = -1.f; Who[k] = -1; }
			for (int32 i : L.I)
			{
				const FVector2f d = Pt[i] - C; const float r = d.Size();
				const int32 k = FMath::Clamp((int32)((FMath::Atan2(d.Y, d.X) / UE_TWO_PI + 0.5f) * K), 0, K - 1);
				if (r > R[k]) { R[k] = r; Who[k] = i; }
			}
			int32 First = -1; for (int32 k = 0; k < K; ++k) { if (Who[k] >= 0) { First = k; break; } }
			if (First < 0) { continue; }
			FVector2f Rim[K];
			for (int32 k = 0; k < K; ++k)
			{
				if (Who[k] >= 0) { Rim[k] = Pt[Who[k]]; continue; }
				int32 a = k, b = k; while (Who[(a + K) % K] < 0) { --a; } while (Who[b % K] < 0) { ++b; }
				Rim[k] = FMath::Lerp(Pt[Who[(a + K) % K]], Pt[Who[b % K]], (float)(k - a) / (float)(b - a));
			}
			float Mean = 0.f; for (int32 k = 0; k < K; ++k) { Mean += (Rim[k] - C).Size() / K; }
			const float Fr[] = { 0.f, 0.16f, 0.34f, 0.52f, 0.70f, 0.84f, 0.94f, 1.f };
			constexpr int32 NR = UE_ARRAY_COUNT(Fr);
			for (int32 h = 0; h < 2; ++h)
			{
				const FVector3f Fc = h == 0 ? -N : N;    // half 0 is above the plane: its cut looks down
				FSoup& S = Out[h].S;
				int32 Cs = INDEX_NONE; for (int32 s = 0; s < S.S.Num(); ++s) { if (S.S[s].bCap) { Cs = s; } }
				if (Cs == INDEX_NONE) { Cs = S.S.AddDefaulted(); S.S[Cs].bCap = true; S.S[Cs].Mat = Rooted(MeatMat()); }
				const int32 V0 = S.V.Num();
				auto Put = [&](const FVector3f& Q, const FVector3f& Nn, const FVector2f& Uv, const FVector2f& Uv1, uint8 Kd, float Nb)
				{
					FCarveVert V; V.P = Q; V.N = Nn; V.X = U; V.UV = Uv; V.UV1 = Uv1; V.Reg = In.Reg;
					V.C = FColor((uint8)(Kd * 28 + 8), (uint8)FMath::Clamp(Mean * 8.f, 0.f, 255.f), (uint8)FMath::Clamp(Nb * 50.f, 0.f, 255.f), 255);
					V.B[0] = (uint16)In.Bone;
					if (In.Inv) { const FMatrix44f& M = (*In.Inv)[In.Bone]; const FVector4f p = M.TransformPosition(Q), n = M.TransformVector(Nn), x = M.TransformVector(U); V.P = FVector3f(p.X, p.Y, p.Z); V.N = FVector3f(n.X, n.Y, n.Z).GetSafeNormal(); V.X = FVector3f(x.X, x.Y, x.Z).GetSafeNormal(); }
					Out[h].Q.Add(Q);
					return S.V.Add(V);
				};
				for (int32 r = 0; r < NR; ++r)
				{
					for (int32 k = 0; k <= K; ++k)
					{
						const FVector2f q = FMath::Lerp(C, Rim[k % K], Fr[r]);
						// meat stands out a little and unevenly, the fat sinks under the edge of the skin
						const float Ns = FMath::PerlinNoise2D(FVector2D(q.X * 0.55f + 3.f, q.Y * 0.55f)) + 0.5f * FMath::PerlinNoise2D(FVector2D(q.X * 1.4f, q.Y * 1.4f + 9.f));
						float Out3 = r == NR - 1 ? 0.f : FMath::Min(0.28f, Mean * 0.07f) * (Ns + (Fr[r] > 0.8f ? -0.9f : 0.35f));
						if (Kind == 2 && Fr[r] < 0.75f) { Out3 -= FMath::Min(5.f, Mean * 0.45f) * FMath::Square(1.f - Fr[r] / 0.75f); }   // the cavity
						const FVector3f Q = In.P + U * q.X + W * q.Y + Fc * Out3;
						const int32 v = Put(Q, (Fc + (U * (q - C).X + W * (q - C).Y).GetSafeNormal() * 0.25f * Ns).GetSafeNormal(), FVector2f((float)k / K, Fr[r]), q - Bn[0], Kind, NB == 2 ? (Bn[1] - Bn[0]).Size() : 0.f);
						if (r == NR - 1 && Who[k % K] >= 0)
						{
							// the edge goes with the skin it meets
							const int32 Rp = Rep[Who[k % K]]; const FCarveVert& Sv = S.V[Cut[Rp / 2].I[h][Rp & 1]];
							FCarveVert& V = S.V[v]; V.P = Sv.P; FMemory::Memcpy(V.B, Sv.B, sizeof(V.B)); FMemory::Memcpy(V.W, Sv.W, sizeof(V.W));
						}
					}
				}
				TArray<int32>& T = S.S[Cs].T;
				for (int32 r = 0; r + 1 < NR; ++r)
				{
					for (int32 k = 0; k < K; ++k)
					{
						const int32 a = V0 + r * (K + 1) + k, b = a + 1, c = a + K + 1, d = c + 1;
						if (h == 0) { T.Append({ a, c, b, b, c, d }); } else { T.Append({ a, b, c, b, d, c }); }
					}
				}
				// the end of a bone stands out of the one side
				if (h == 1 && Kind <= 1)
				{
					for (int32 b = 0; b < NB; ++b)
					{
						const float Br = In.BoneR * (NB == 2 ? (b == 0 ? 0.72f : 0.5f) : 1.f), Hh = 0.7f + 0.5f * b;
						const int32 B0 = S.V.Num();
						for (int32 r = 0; r < 3; ++r)
						{
							for (int32 k = 0; k <= 12; ++k)
							{
								const float A = UE_TWO_PI * k / 12.f; const FVector3f Dr = U * FMath::Cos(A) + W * FMath::Sin(A);
								const float Jag = 0.18f * FMath::PerlinNoise1D(k * 1.7f + b * 9.f);
								Put(In.P + U * Bn[b].X + W * Bn[b].Y + Dr * (r == 2 ? Br * 0.45f : Br) + Fc * (r == 0 ? -0.6f : r == 1 ? Hh + Jag : Hh - 0.25f), r == 0 ? Dr : (Dr * 0.5f + Fc).GetSafeNormal(), FVector2f(k / 12.f, r * 0.5f), FVector2f::ZeroVector, 7, 0.f);
							}
						}
						for (int32 r = 0; r < 2; ++r) { for (int32 k = 0; k < 12; ++k) { const int32 a = B0 + r * 13 + k, c = a + 13; T.Append({ a, a + 1, c, a + 1, c + 1, c, a, c, a + 1, a + 1, c, c + 1 }); } }
					}
				}
			}
			++Made;
		}
		return Made;
	}

	/** The separate lumps of a half (two legs under a cut at the hips are two things). */
	void Lumps(const FHalf& H, TArray<FHalf>& Out)
	{
		const float Cell = 2.6f;
		TMap<FIntVector, int32> Id; TArray<int32> Par;
		TFunction<int32(int32)> Root = [&](int32 a) { while (Par[a] != a) { Par[a] = Par[Par[a]]; a = Par[a]; } return a; };
		TArray<int32> Of; Of.SetNum(H.Q.Num());
		for (int32 i = 0; i < H.Q.Num(); ++i)
		{
			const FIntVector C(FMath::FloorToInt(H.Q[i].X / Cell), FMath::FloorToInt(H.Q[i].Y / Cell), FMath::FloorToInt(H.Q[i].Z / Cell));
			int32* F = Id.Find(C);
			if (!F) { F = &Id.Add(C, Par.Num()); Par.Add(Par.Num()); }
			Of[i] = *F;
		}
		for (const auto& E : Id)
		{
			for (int32 x = 0; x <= 1; ++x) { for (int32 y = -1; y <= 1; ++y) { for (int32 z = -1; z <= 1; ++z) { if (const int32* F = Id.Find(E.Key + FIntVector(x, y, z))) { Par[Root(*F)] = Root(E.Value); } } } }
		}
		for (const FCarveSec& S : H.S.S) { for (int32 t = 0; t + 2 < S.T.Num(); t += 3) { Par[Root(Of[S.T[t]])] = Root(Of[S.T[t + 1]]); Par[Root(Of[S.T[t]])] = Root(Of[S.T[t + 2]]); } }
		TMap<int32, int32> Ix;
		TArray<int32> Map; Map.Init(-1, H.Q.Num());
		for (int32 s = 0; s < H.S.S.Num(); ++s)
		{
			const FCarveSec& S = H.S.S[s];
			for (int32 t = 0; t + 2 < S.T.Num(); t += 3)
			{
				const int32 R = Root(Of[S.T[t]]);
				int32* F = Ix.Find(R);
				if (!F)
				{
					F = &Ix.Add(R, Out.AddDefaulted());
					FHalf& N = Out.Last(); N.S.S.SetNum(H.S.S.Num());
					for (int32 q = 0; q < H.S.S.Num(); ++q) { N.S.S[q].Mat = Rooted(H.S.S[q].Mat); N.S.S[q].bSkin = H.S.S[q].bSkin; N.S.S[q].bCap = H.S.S[q].bCap; N.S.S[q].bFace = H.S.S[q].bFace; }
				}
				FHalf& N = Out[*F];
				for (int32 k = 0; k < 3; ++k) { int32& m = Map[S.T[t + k]]; if (m < 0) { m = N.S.V.Add(H.S.V[S.T[t + k]]); N.Q.Add(H.Q[S.T[t + k]]); } N.S.S[s].T.Add(m); }
			}
		}
	}

	/** Turns a lump into a piece of its own frame (its long way along Z). ToWorld: the frame of Q, with the scale. Nq, Xq: already in that frame. */
	int32 Keep(FHalf& L, const FTransform& ToWorld, float K, TSharedPtr<FPiece> Pc)
	{
		if (L.S.Tris() < 14) { return 0; }
		FVector3f Mid(0.f); FBox3f Bx(ForceInit); for (const FVector3f& q : L.Q) { Mid += q; Bx += q; } Mid /= (float)L.Q.Num();
		if (Bx.GetSize().GetMax() < 1.2f) { return 0; }
		FVector3f Ax = Bx.GetSize().X > Bx.GetSize().Y && Bx.GetSize().X > Bx.GetSize().Z ? FVector3f(1, 0.1f, 0.1f) : Bx.GetSize().Y > Bx.GetSize().Z ? FVector3f(0.1f, 1, 0.1f) : FVector3f(0.1f, 0.1f, 1);
		for (int32 it = 0; it < 12; ++it) { FVector3f S(0.f); for (int32 i = 0; i < L.Q.Num(); i += 1 + L.Q.Num() / 1500) { const FVector3f d = L.Q[i] - Mid; S += d * (d | Ax); } Ax = S.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector); }
		const FQuat Fr = FRotationMatrix::MakeFromZ(FVector(Ax)).ToQuat();
		FBox3f Lb(ForceInit); const FQuat4f Fi = FQuat4f(Fr.Inverse());
		for (const FVector3f& q : L.Q) { Lb += Fi.RotateVector(q - Mid); }
		const FVector3f C = Lb.GetCenter();
		for (int32 i = 0; i < L.Q.Num(); ++i) { FCarveVert& V = L.S.V[i]; V.P = Fi.RotateVector(L.Q[i] - Mid) - C; V.N = Fi.RotateVector(V.N); V.X = Fi.RotateVector(V.X); }
		const FTransform PieceToQ(Fr, FVector(Mid) + Fr.RotateVector(FVector(C)));
		Pc->S = MoveTemp(L.S);
		Pc->Half = FVector(Lb.GetExtent());
		Pc->K = K;
		Pc->CompToPiece = Pc->CompToPiece * PieceToQ.Inverse();
		Pc->At = FTransform(ToWorld.GetRotation() * Fr, ToWorld.TransformPosition(PieceToQ.GetLocation()));
		return 1;
	}

	void DrawSecs(UProceduralMeshComponent* PM, const FSoup& S, const TArray<FVector3f>* Q, const TArray<FVector3f>* Nq, const TArray<FVector3f>* Xq, bool bFace, bool bUpdate)
	{
		int32 Slot = 0;
		TArray<int32> Map; Map.SetNumUninitialized(S.V.Num());
		for (const FCarveSec& Sc : S.S)
		{
			const int32 Me = Slot++;
			if (Sc.T.Num() == 0 || (Sc.bFace && !bFace)) { if (!bUpdate) { PM->ClearMeshSection(Me); } continue; }
			FMemory::Memset(Map.GetData(), 0xff, Map.Num() * sizeof(int32));
			TArray<FVector> V, N; TArray<FVector2D> U0, U1; TArray<FColor> C; TArray<FProcMeshTangent> X; TArray<int32> T;
			T.Reserve(Sc.T.Num());
			for (int32 i : Sc.T)
			{
				int32& m = Map[i];
				if (m < 0)
				{
					const FCarveVert& A = S.V[i];
					m = V.Add(FVector(Q ? (*Q)[i] : A.P)); N.Add(FVector(Nq ? (*Nq)[i] : A.N)); X.Emplace(FVector(Xq ? (*Xq)[i] : A.X), A.Sg < 0.f);
					if (!bUpdate) { U0.Add(FVector2D(A.UV)); U1.Add(FVector2D(A.UV1)); C.Add(A.C); }
				}
				if (!bUpdate) { T.Add(m); }
			}
			if (bUpdate) { PM->UpdateMeshSection(Me, V, N, TArray<FVector2D>(), TArray<FColor>(), X); }
			else { PM->CreateMeshSection(Me, V, T, N, U0, U1, TArray<FVector2D>(), TArray<FVector2D>(), C, X, false); PM->SetMaterial(Me, Sc.Mat); }
		}
	}

	UProceduralMeshComponent* NewMesh(AActor* A, USceneComponent* Parent, const TCHAR* Name)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(A, MakeUniqueObjectName(A, UProceduralMeshComponent::StaticClass(), Name));
		PM->SetupAttachment(Parent);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCanEverAffectNavigation(false);
		PM->bUseComplexAsSimpleCollision = false;
		PM->SetCastShadow(true);
		PM->BoundsScale = 1.5f;
		PM->RegisterComponent();
		A->AddInstanceComponent(PM);
		return PM;
	}

	AKitchenLoot* SpawnPiece(UWorld* W, int32 Id, const FVector& Vel)
	{
		const TSharedPtr<FPiece>* P = GPieces.Find(Id);
		if (!P) { return nullptr; }
		const FPiece& Pc = **P;
		const float Vol = (float)(Pc.Half.X * Pc.Half.Y * Pc.Half.Z) * 5.f;   // cubic cm, about a gram each
		FAntFoodDef D;
		D.Name = Pc.Name.IsEmpty() ? FString(RegionName(Pc.MainReg)) : Pc.Name;
		D.Value = FMath::Clamp((int32)(Vol / 14.f), 8, 900);
		D.Weight = FMath::Clamp((int32)(Vol / 60.f), 2, 400);
		D.Color = FLinearColor(0.45f, 0.10f, 0.08f);
		D.Shape = EAntShape::Sphere;
		D.Scale = FVector(1.f);
		AKitchenLoot* L = W->SpawnActorDeferred<AKitchenLoot>(AKitchenLoot::StaticClass(), Pc.At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!L) { return nullptr; }
		L->InitFood(D);
		L->Part = PartId; L->PartFig = Pc.Fig; L->bPartSkin = true; L->CarveId = Id;
		L->FinishSpawning(Pc.At);
		if (UPrimitiveComponent* B = Cast<UPrimitiveComponent>(L->GetRootComponent()))
		{
			B->SetUseCCD(true);
			B->SetPhysicsLinearVelocity(Vel);
			B->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::Min(260.f, (float)Vel.Size() * 0.3f));
		}
		return L;
	}
}

bool HumanCarve::Enabled() { static const bool b = !FParse::Param(FCommandLine::Get(), TEXT("AntOldCut")) && MeatMat() != nullptr; return b; }

uint8 HumanCarve::RegionOf(int32 Seg)
{
	using namespace HumanSeg;
	switch (Seg)
	{
	case Neck: case Head: return HeadNeck;
	case UpperArmL: return UArmL; case ForearmL: return FArmL; case HumanSeg::HandL: case FingersL: return HumanCarve::HandL;
	case UpperArmR: return UArmR; case ForearmR: return FArmR; case HumanSeg::HandR: case FingersR: return HumanCarve::HandR;
	case HumanSeg::ThighL: return HumanCarve::ThighL; case HumanSeg::ShinL: return HumanCarve::ShinL; case HumanSeg::FootL: return HumanCarve::FootL;
	case HumanSeg::ThighR: return HumanCarve::ThighR; case HumanSeg::ShinR: return HumanCarve::ShinR; case HumanSeg::FootR: return HumanCarve::FootR;
	default: return Trunk;
	}
}

const TCHAR* HumanCarve::RegionName(uint8 R)
{
	static const TCHAR* N[] = { TEXT("Туловище"), TEXT("Голова"), TEXT("Плечо"), TEXT("Предплечье"), TEXT("Кисть"), TEXT("Плечо"), TEXT("Предплечье"), TEXT("Кисть"), TEXT("Бедро"), TEXT("Голень"), TEXT("Стопа"), TEXT("Бедро"), TEXT("Голень"), TEXT("Стопа") };
	return N[FMath::Min<int32>(R, NumReg - 1)];
}

float HumanCarve::Thickness(uint8 R)
{
	static const float T[] = { 27.f, 13.f, 10.f, 8.f, 4.f, 10.f, 8.f, 4.f, 17.f, 11.f, 8.f, 17.f, 11.f, 8.f };
	return T[FMath::Min<int32>(R, NumReg - 1)];
}

void HumanCarve::Forget(UWorld* W) { GPieces.Reset(); }

// ---------------------------------------------------------------------------------------------
// The body
// ---------------------------------------------------------------------------------------------

bool AHumanCharacter::CarveReady()
{
	if (!HumanCarve::Enabled() || !MetaBody || Fig == HumanFig::Kid) { return false; }
	if (Carve.IsValid()) { return true; }
	FBase& Bs = GBase[Fig == HumanFig::Grandma ? 1 : 0];
	USkeletalMesh* Body = Cast<USkeletalMesh>(MetaBody->GetSkinnedAsset());
	if (!Bs.bTried && Body)
	{
		Bs.bTried = true;
		const FReferenceSkeleton& Sk = Body->GetRefSkeleton();
		const int32 N = Sk.GetNum();
		Bs.Rest.SetNum(N); Bs.BoneReg.Init(Trunk, N);
		for (int32 r = 0; r < NumReg; ++r) { Bs.Joint[r] = FMath::Max(0, Sk.FindBoneIndex(JointBone[r])); Bs.End[r] = Sk.FindBoneIndex(EndBone[r]); if (Bs.End[r] < 0) { Bs.End[r] = Bs.Joint[r]; } }
		for (int32 b = 0; b < N; ++b)
		{
			const int32 Pa = Sk.GetParentIndex(b);
			Bs.Rest[b] = Pa >= 0 ? Sk.GetRefBonePose()[b] * Bs.Rest[Pa] : Sk.GetRefBonePose()[b];
			Bs.BoneReg[b] = Pa >= 0 ? Bs.BoneReg[Pa] : (uint8)Trunk;
			for (int32 r = 1; r < NumReg; ++r) { if (Bs.Joint[r] == b) { Bs.BoneReg[b] = (uint8)r; } }
		}
		Bs.bOk = Take(Bs, Body, Sk, false, true);
		for (USkeletalMeshComponent* C : MetaParts)
		{
			if (!C) { continue; }
			const bool bFace = C->GetFName() == TEXT("MetaFace");
			Take(Bs, C->GetSkeletalMeshAsset(), Sk, bFace, bFace);
		}
		int32 Cnt[NumReg] = {}; for (const FCarveVert& V : Bs.S.V) { ++Cnt[V.Reg]; }
		UE_LOG(LogTemp, Display, TEXT("ANTCARVE body %d ready %d: %d vertices, %d triangles; trunk %d head %d arm %d %d %d leg %d %d %d"), (int32)Fig, Bs.bOk ? 1 : 0, Bs.S.V.Num(), Bs.S.Tris(), Cnt[0], Cnt[1], Cnt[2], Cnt[3], Cnt[4], Cnt[8], Cnt[9], Cnt[10]);
	}
	if (!Bs.bOk) { return false; }
	Carve = MakeShared<FHumanCarve>();
	Carve->S = Bs.S;
	Carve->Rest = Bs.Rest;
	return true;
}

void AHumanCharacter::CarvePose(bool bForce)
{
	if (!Carve.IsValid() || !CarveMesh || !MetaBody) { return; }
	const TArray<FTransform>& C = CastChecked<UHumanSkinComponent>(MetaBody)->Comp;
	if (C.Num() != Carve->Rest.Num()) { return; }
	if (!bForce && Carve->Drawn.Num() == C.Num())
	{
		bool bSame = true;
		for (int32 b = 0; b < C.Num() && bSame; b += 3) { bSame = C[b].Equals(Carve->Drawn[b], 0.004); }
		if (bSame) { return; }
	}
	Carve->Drawn = C;
	TArray<FMatrix44f> M; M.SetNumUninitialized(C.Num());
	for (int32 b = 0; b < C.Num(); ++b) { M[b] = SkinM(Carve->Rest[b], C[b]); }
	TArray<FVector3f> Q, N, X;
	Skin(Carve->S, M, Q, &N, &X);
	DrawSecs(CarveMesh, Carve->S, &Q, &N, &X, Carve->bHead, !bForce);
}

/** On every machine: the plane goes through one region of the body. What comes off is kept as pieces BaseId, BaseId + 1... */
bool AHumanCharacter::CarveLocal(const FVector& At, const FVector& Nw, uint8 Reg, int32 BaseId)
{
	if (!CarveReady() || !((Carve->Here >> Reg) & 1)) { return false; }
	FHumanCarve& Cv = *Carve;
	const FBase& Bs = GBase[Fig == HumanFig::Grandma ? 1 : 0];
	Cv.Fresh.Reset();
	PoseMetaBody();
	const TArray<FTransform>& C = CastChecked<UHumanSkinComponent>(MetaBody)->Comp;
	if (C.Num() != Cv.Rest.Num()) { return false; }
	const FTransform ToW = MetaBody->GetComponentTransform();
	const float K = (float)ToW.GetScale3D().X;
	if (!CarveMesh && GranSkirt) { TakeSkirt(C); }
	TArray<FMatrix44f> M, Inv; M.SetNumUninitialized(C.Num()); Inv.SetNumUninitialized(C.Num());
	for (int32 b = 0; b < C.Num(); ++b) { M[b] = SkinM(Cv.Rest[b], C[b]); Inv[b] = M[b].Inverse(); }
	TArray<FVector3f> Q, Nq, Xq;
	Skin(Cv.S, M, Q, &Nq, &Xq);
	const FVector3f P(ToW.InverseTransformPosition(At)), N = FVector3f(ToW.InverseTransformVectorNoScale(Nw)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
	auto Dist = [&](const FVector3f& q) { return (q - P) | N; };
	// the side of every region: those the plane does not cut go with the joint they hang on
	auto J = [&](int32 r) { return FVector3f(C[Bs.Joint[r]].GetLocation()); };
	auto E = [&](int32 r) { return FVector3f(C[Bs.End[r]].GetLocation()); };
	int8 Rs[NumReg];
	for (int32 r = 0; r < NumReg; ++r)
	{
		if (r == Reg) { Rs[r] = 0; continue; }
		int32 a = r; while (a >= 0 && ParentOf[a] != Reg) { a = ParentOf[a]; }
		FVector3f T;
		if (a >= 0) { T = J(a) + (E(a) - J(a)).GetSafeNormal() * 3.f; }     // hangs further out
		else { const FVector3f Up = ParentOf[Reg] == Trunk ? FMath::Lerp(J(Trunk), E(Trunk), 0.7f) : J(ParentOf[Reg]); T = J(Reg) + (Up - J(Reg)).GetSafeNormal() * 3.f; }
		Rs[r] = Dist(T) >= 0.f ? 1 : -1;
	}
	const int32 NV = Cv.S.V.Num();
	TArray<float> D; TArray<uint8> Clip; TArray<int8> Side;
	D.SetNumUninitialized(NV); Clip.SetNumUninitialized(NV); Side.SetNumUninitialized(NV);
	int32 Num[2] = { 0, 0 };
	for (int32 i = 0; i < NV; ++i)
	{
		float d = Dist(Q[i]); if (FMath::Abs(d) < 1.e-3f) { d = 1.e-3f; }
		D[i] = d;
		const uint8 r = Cv.S.V[i].Reg;
		Clip[i] = r == Reg; Side[i] = r == Reg ? (d > 0.f ? 1 : -1) : Rs[r];
		if (r == Reg) { ++Num[d > 0.f ? 0 : 1]; }
	}
	if (Num[0] < 8 || Num[1] < 8) { return false; }   // it only grazes him
	FHalf Out[2]; TArray<FCarveEdge> Cut;
	Divide(Cv.S, Q, D, Clip, Side, Out, Cut);
	FCapIn In;
	In.P = P; In.N = N; In.Reg = Reg; In.Bone = Bs.Joint[Reg]; In.Inv = &Inv;
	const FVector3f Ax = (E(Reg) - J(Reg)).GetSafeNormal();
	const float Across = FMath::Abs(Ax | N);
	In.Kind = Reg == Trunk ? 2 : Reg == HeadNeck ? (Dist(E(Reg)) * Dist(J(Reg)) < 0.f ? 3 : 4) : (Reg == FArmL || Reg == FArmR || Reg == ShinL || Reg == ShinR) ? 1 : 0;
	if (In.Kind <= 1)
	{
		if (Across > 0.35f)
		{
			const FVector3f At0 = J(Reg) + Ax * (((P - J(Reg)) | N) / (Ax | N));
			In.Bones.Add(At0);
			if (In.Kind == 1) { const FVector3f Sd = (FVector3f(C[In.Bone].GetRotation().GetAxisY()) - Ax * (FVector3f(C[In.Bone].GetRotation().GetAxisY()) | Ax)).GetSafeNormal(); In.Bones.Add(At0 + Sd * 2.1f); In.Bones[0] -= Sd * 0.6f; }
		}
		else { In.Kind = 5; }
		In.BoneR = (Reg == HumanCarve::ThighL || Reg == HumanCarve::ThighR) ? 1.7f : (Reg == ShinL || Reg == ShinR) ? 1.7f : 1.15f;
	}
	const int32 Caps = Close(Out, Cut, In);
	// which half is still him
	int32 Main;
	if (Reg != Trunk) { Main = Rs[Trunk] > 0 ? 0 : 1; }
	else if ((Cv.Here >> HeadNeck) & 1) { Main = Rs[HeadNeck] > 0 ? 0 : 1; }
	else { Main = Num[0] >= Num[1] ? 0 : 1; }
	const bool bHeadGoes = ((Cv.Here >> HeadNeck) & 1) && ((Reg != HeadNeck && Rs[HeadNeck] != (Main == 0 ? 1 : -1)) || (Reg == HeadNeck && In.Kind == 3));
	if (Reg == HeadNeck || bHeadGoes) { Cv.bHead = true; }
	// what comes off
	{
		FHalf& Off = Out[1 - Main];
		// its normals as they are now
		TArray<FVector3f> Q2, N2, X2; Skin(Off.S, M, Q2, &N2, &X2);
		for (int32 i = 0; i < Off.S.V.Num(); ++i) { Off.S.V[i].N = N2[i]; Off.S.V[i].X = X2[i]; }
		TArray<FHalf> Ls; Lumps(Off, Ls);
		Ls.Sort([](const FHalf& a, const FHalf& b) { return a.Q.Num() > b.Q.Num(); });
		for (FHalf& L : Ls)
		{
			if (Cv.Fresh.Num() >= 8) { break; }
			TSharedPtr<FPiece> Pc = MakeShared<FPiece>();
			int32 Cnt[NumReg] = {}; for (const FCarveVert& V : L.S.V) { ++Cnt[V.Reg]; }
			int32 Best = 0; for (int32 r = 0; r < NumReg; ++r) { if (Cnt[r] > Cnt[Best]) { Best = r; } }
			Pc->MainReg = (uint8)Best; Pc->Fig = Fig;
			Pc->Kind = Best == Trunk ? 2 : Best == HeadNeck ? 4 : (Best == FArmL || Best == FArmR || Best == ShinL || Best == ShinR) ? 1 : 0;
			Pc->bHair = bHeadGoes && Cnt[HeadNeck] > 500;
			if (Pc->bHair) { Pc->Pose = C; Pc->CompToPiece = FTransform::Identity; Pc->Name = Best == Trunk ? TEXT("Туловище") : TEXT("Голова"); }
			if (Best == Trunk && !Pc->bHair) { Pc->Name = Cnt[HumanCarve::ThighL] + Cnt[HumanCarve::ThighR] > 200 ? TEXT("Нижняя половина") : TEXT("Кусок туловища"); }
			if (!Keep(L, ToW, K, Pc)) { continue; }
			for (int32 s : { (int32)HumanSeg::FootL, (int32)HumanSeg::FootR }) { if (Cnt[RegionOf(s)] > 20 && Segs[s]->IsVisible()) { Pc->Shoe.Emplace(s, Segs[s]->GetComponentTransform().GetRelativeTransform(Pc->At)); } }
			const int32 Id = BaseId + Cv.Fresh.Num();
			GPieces.Add(Id, Pc);
			Cv.Fresh.Add(Id);
		}
	}
	// what stays
	int32 Left[NumReg] = {}; for (const FCarveVert& V : Out[Main].S.V) { ++Left[V.Reg]; }
	Cv.Here = 0; for (int32 r = 0; r < NumReg; ++r) { if (Left[r] >= 12) { Cv.Here |= 1 << r; } }
	Cv.S = MoveTemp(Out[Main].S);
	Cv.Drawn.Reset();
	if (!CarveMesh)
	{
		CarveMesh = NewMesh(this, MetaBody, TEXT("CarveMesh"));
		auto Off = [](UPrimitiveComponent* Cp) { if (Cp) { Cp->SetRenderInMainPass(false); Cp->SetRenderInDepthPass(false); Cp->SetCastShadow(false); Cp->SetAffectDynamicIndirectLighting(false); } };
		Off(MetaBody);
		for (USkeletalMeshComponent* Mp : MetaParts) { if (Mp && Mp->GetFName() != TEXT("MetaFace")) { Off(Mp); } }
		if (GranSkirt) { GranSkirt->SetVisibility(false); }
		for (UStaticMeshComponent*& St : Stumps) { if (St) { St->DestroyComponent(); St = nullptr; } }
	}
	if (Cv.bHead && MetaParts.Num() > 0 && MetaParts[0]) { MetaParts[0]->SetRenderInMainPass(false); MetaParts[0]->SetRenderInDepthPass(false); MetaParts[0]->SetCastShadow(false); }
	CarvePose(true);
	if (!((Cv.Here >> HeadNeck) & 1) || bHeadGoes) { ShowMetaHead(false); }
	for (int32 s = 0; s < Segs.Num(); ++s)
	{
		const uint8 r = RegionOf(s);
		const bool bGone = !((Cv.Here >> r) & 1) || (s == HumanSeg::Head && bHeadGoes);
		if (bGone) { Segs[s]->SetVisibility(false); Segs[s]->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	}
	UE_LOG(LogTemp, Display, TEXT("ANTCARVE %s cut through %s (kind %d): %d caps, %d pieces, stays %d triangles, here %x"), Fig == HumanFig::Dad ? TEXT("dad") : TEXT("gran"), RegionName(Reg), In.Kind, Caps, Cv.Fresh.Num(), Cv.S.Tris(), Cv.Here);
	return Cv.Fresh.Num() > 0;
}

/** The housecoat becomes cloth on her bones, so that it can be cut with the rest. */
void AHumanCharacter::TakeSkirt(const TArray<FTransform>& C)
{
	const FBase& Bs = GBase[1];
	FProcMeshSection* Sc = GranSkirt->GetProcMeshSection(0);
	if (!Sc) { return; }
	FHumanCarve& Cv = *Carve;
	const int32 V0 = Cv.S.V.Num();
	auto Near = [&](int32 r, const FVector& P) { return (float)FMath::PointDistToSegment(P, C[Bs.Joint[r]].GetLocation(), C[Bs.End[r]].GetLocation()); };
	const uint8 Rg[5] = { Trunk, HumanCarve::ThighL, HumanCarve::ThighR, HumanCarve::ShinL, HumanCarve::ShinR };
	for (const FProcMeshVertex& Pv : Sc->ProcVertexBuffer)
	{
		TArray<TPair<float, uint8>, TInlineAllocator<5>> Ds;
		for (uint8 r : Rg) { Ds.Emplace(FMath::Max(1.f, Near(r, Pv.Position) - (r == Trunk ? 3.f : 0.f)), r); }
		Ds.Sort([](const auto& a, const auto& b) { return a.Key < b.Key; });
		FCarveVert V;
		const float w0 = FMath::Pow(1.f / Ds[0].Key, 4.f), w1 = FMath::Pow(1.f / Ds[1].Key, 4.f);
		V.B[0] = (uint16)Bs.Joint[Ds[0].Value]; V.B[1] = (uint16)Bs.Joint[Ds[1].Value]; V.W[0] = 1.f; V.W[1] = 0.f;   // (one bone each: halfway between two legs that lie apart there is no way back to the rest pose)
		V.Reg = Ds[0].Value;
		const FMatrix44f A = SkinM(Cv.Rest[V.B[0]], C[V.B[0]]) , B = SkinM(Cv.Rest[V.B[1]], C[V.B[1]]);
		FMatrix44f M; for (int32 i = 0; i < 4; ++i) { for (int32 j = 0; j < 4; ++j) { M.M[i][j] = A.M[i][j] * V.W[0] + B.M[i][j] * V.W[1]; } }
		const FMatrix44f Mi = M.Inverse();
		const FVector4f p = Mi.TransformPosition(FVector3f(Pv.Position)), n = Mi.TransformVector(FVector3f(Pv.Normal));
		V.P = FVector3f(p.X, p.Y, p.Z); V.N = FVector3f(n.X, n.Y, n.Z).GetSafeNormal(); V.X = FVector3f(1.f, 0.f, 0.f); V.UV = FVector2f(Pv.UV0);
		Cv.S.V.Add(V);
	}
	FCarveSec& S = Cv.S.S.AddDefaulted_GetRef();
	S.Mat = Rooted(GranSkirt->GetMaterial(0));
	for (uint32 i : Sc->ProcIndexBuffer) { S.T.Add(V0 + (int32)i); }
}

void AHumanCharacter::MulticastCarve_Implementation(FVector_NetQuantize10 At, FVector_NetQuantizeNormal N, uint8 Reg, int32 BaseId)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	CarveLocal(FVector(At), FVector(N), Reg, BaseId);
}

void AHumanCharacter::CarveReset()
{
	if (!Carve.IsValid()) { return; }
	Carve.Reset();
	if (CarveMesh) { CarveMesh->DestroyComponent(); CarveMesh = nullptr; }
	auto On = [](UPrimitiveComponent* C) { if (C) { C->SetRenderInMainPass(true); C->SetRenderInDepthPass(true); C->SetCastShadow(true); C->SetAffectDynamicIndirectLighting(true); } };
	On(MetaBody);
	for (USkeletalMeshComponent* M : MetaParts) { On(M); }
	if (GranSkirt) { GranSkirt->SetVisibility(true); }
	ShowMetaHead(true);
	for (UStaticMeshComponent* C : Segs) { C->SetVisibility(true); C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); }
}

/** Server: these limbs are gone now. */
void AHumanCharacter::AfterLimbs(uint8 New, const FVector& At, const FVector& Dir)
{
	for (int32 s = 0; s < 2; ++s)
	{
		if (!((New >> s) & 1)) { continue; }
		ReleaseGrip(s, FVector::ZeroVector);
		AntWeapons::Drop(this, TEXT("оторвало руку"), s);
		if (s == 1) { SetSpraying(false); }
	}
	for (int32 l = 0; l < HumanGore::NumLimbs; ++l) { if ((New >> l) & 1) { LimbHurt[l] = 0.f; } }
	OnRep_LostLimbs();
	OnRep_Broken();
}

/** Server: the blade is through. */
bool AHumanCharacter::CarveAt(uint8 Reg, const FVector& At, const FVector& N, const FVector& Dir, AController* By)
{
	if (!HasAuthority() || HumanGore::Level() < 2 || !CarveReady() || !((Carve->Here >> Reg) & 1)) { return false; }
	const uint16 Was = Carve->Here;
	const int32 Id = GNextId; GNextId += 8;
	MulticastCarve(At, N, Reg, Id);
	if (Carve->Fresh.Num() == 0) { return false; }
	const TArray<int32> Got = Carve->Fresh;
	const bool bLies = IsDown() || bManDead;
	for (int32 g : Got) { SpawnPiece(GetWorld(), g, bLies ? Dir.GetSafeNormal() * 160.f + N * FMath::FRandRange(-120.f, 120.f) : Dir.GetSafeNormal() * 1100.f + FMath::VRand() * 300.f + FVector(0.f, 0.f, 900.f)); }
	const uint16 Lost = Was & ~Carve->Here;
	MulticastBlood(At, (Dir.GetSafeNormal() * 0.5f + FVector(0.f, 0.f, 0.7f)).GetSafeNormal(), bManDead ? 16 : 34);
	AntAudio::Everyone(this, EAntSfx::ChopBone, At, 1.3f);
	AntAudio::Everyone(this, EAntSfx::RipOff, At, 1.1f);
	// the insides
	if (Reg == Trunk)
	{
		const float DB = (float)FVector::Dist(At, Segs[HumanSeg::Belly]->Bounds.Origin), DC = (float)FVector::Dist(At, Segs[HumanSeg::Chest]->Bounds.Origin);
		uint8 Want = DB < DC + 60.f ? (1 | 4 | 32) : (2 | 8 | 16);
		if (FMath::Abs(DB - DC) < 260.f) { Want |= 1 | 2; }
		Want &= ~Carve->Spilt;
		if (Want) { Carve->Spilt |= Want; HumanCarve::Spill(this, Want, At, Dir); }
	}
	else if (Reg == HeadNeck && !(Carve->Spilt & 64) && ((Carve->Here >> HeadNeck) & 1) && FVector::Dist(At, Segs[HumanSeg::Head]->Bounds.Origin) < 170.f * FigScale) { Carve->Spilt |= 64; HumanCarve::Spill(this, 64, At, Dir); }
	// what it means for him
	uint8 Limbs = 0;
	for (int32 r : { (int32)UArmL, (int32)FArmL, (int32)HumanCarve::HandL }) { if ((Lost >> r) & 1) { Limbs |= 1 << HumanGore::ArmL; } }
	for (int32 r : { (int32)UArmR, (int32)FArmR, (int32)HumanCarve::HandR }) { if ((Lost >> r) & 1) { Limbs |= 1 << HumanGore::ArmR; } }
	for (int32 r : { (int32)HumanCarve::ThighL, (int32)HumanCarve::ShinL, (int32)HumanCarve::FootL }) { if ((Lost >> r) & 1) { Limbs |= 1 << HumanGore::LegL; } }
	for (int32 r : { (int32)HumanCarve::ThighR, (int32)HumanCarve::ShinR, (int32)HumanCarve::FootR }) { if ((Lost >> r) & 1) { Limbs |= 1 << HumanGore::LegR; } }
	if (Reg == HeadNeck || ((Lost >> HeadNeck) & 1)) { Limbs |= 1 << HumanGore::HeadOff; }
	const uint8 NewL = Limbs & ~LostLimbs;
	LostLimbs |= Limbs;
	if (NewL) { AfterLimbs(NewL, At, Dir); }
	ForceNetUpdate();
	if (bManDead) { return true; }
	if (Reg == Trunk || Reg == HeadNeck) { Die(By, TEXT("разрезали")); return true; }
	StartRag(Dir.GetSafeNormal2D() * 700.f, 2.5f, 3, TEXT("отрезали конечность"));
	Health = FMath::Max(1.f, Health - 0.25f * MaxHealth);
	StartBleed(24.f, HumanSeg::Chest);
	SetMood(EHumanMood::Pain, 4.f, true);
	return true;
}

/** Server: a blade went Cm deep at this place. When it is through, the body comes apart there. True: it did. */
bool AHumanCharacter::KerfAt(int32 Seg, const FVector& At, const FVector& N, const FVector& Dir, float Cm, AController* By)
{
	if (!HasAuthority() || !CarveReady() || HumanGore::Level() < 2) { return false; }
	const uint8 Reg = RegionOf(Seg);
	if ((Reg == Trunk || Reg == HeadNeck) && !bManDead && !bKnockedOut && !IsDown()) { return false; }
	const FTransform ST = Segs[Seg]->GetComponentTransform();
	const FVector Lp = ST.InverseTransformPosition(At), Ln = ST.InverseTransformVectorNoScale(N).GetSafeNormal();
	const float Now = GetWorld()->GetTimeSeconds();
	FKerf* K = nullptr;
	for (FKerf& k : Carve->Kerfs)
	{
		if (k.Reg == Reg && k.Seg == Seg && FMath::Abs(FVector::DotProduct(ST.TransformPosition(k.P) - At, ST.TransformVectorNoScale(k.N))) < 95.f && FMath::Abs(FVector::DotProduct(k.N, Ln)) > 0.72f) { K = &k; break; }
	}
	if (!K) { if (Carve->Kerfs.Num() > 10) { Carve->Kerfs.RemoveAt(0); } K = &Carve->Kerfs.Add_GetRef({ Reg, Lp, Ln, Seg, 0.f, Now }); }
	K->Depth += Cm; K->At = Now;
	const float Need = Thickness(Reg) * FigScale * (bManDead ? 0.8f : 1.05f);
	UE_LOG(LogTemp, Display, TEXT("ANTCARVE kerf in %s: %.1f of %.1f cm"), RegionName(Reg), K->Depth, Need);
	if (K->Depth < Need) { return false; }
	const FVector P = ST.TransformPosition(K->P), Nn = ST.TransformVectorNoScale(K->N);
	Carve->Kerfs.RemoveAll([&](const FKerf& k) { return &k == K; });
	return CarveAt(Reg, P, Nn, Dir, By);
}

// ---------------------------------------------------------------------------------------------
// The pieces
// ---------------------------------------------------------------------------------------------

bool HumanCarve::CutPiece(AKitchenLoot* L, const FVector& Pw, const FVector& Nw)
{
	const TSharedPtr<FPiece>* F = L ? GPieces.Find(L->CarveId) : nullptr;
	if (!F || !L->HasAuthority()) { return false; }
	const TSharedPtr<FPiece> Src = *F;
	const FTransform T = FTransform(L->GetActorQuat(), L->GetActorLocation(), FVector(Src->K));
	FCapIn In;
	In.P = FVector3f(T.InverseTransformPosition(Pw)); In.N = FVector3f(T.InverseTransformVectorNoScale(Nw)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
	// not past its ends
	const float Rch = FMath::Abs(In.N.X) * Src->Half.X + FMath::Abs(In.N.Y) * Src->Half.Y + FMath::Abs(In.N.Z) * Src->Half.Z;
	const float Off = In.P | In.N;
	if (Rch < 0.8f) { return false; }
	In.P -= In.N * (Off - FMath::Clamp(Off, -0.72f * Rch, 0.72f * Rch));
	const int32 NV = Src->S.V.Num();
	TArray<FVector3f> Q; TArray<float> D; TArray<uint8> Clip; TArray<int8> Side;
	Q.SetNumUninitialized(NV); D.SetNumUninitialized(NV); Clip.Init(1, NV); Side.SetNumUninitialized(NV);
	for (int32 i = 0; i < NV; ++i) { Q[i] = Src->S.V[i].P; float d = (Q[i] - In.P) | In.N; if (FMath::Abs(d) < 1.e-3f) { d = 1.e-3f; } D[i] = d; Side[i] = d > 0.f ? 1 : -1; }
	FHalf Out[2]; TArray<FCarveEdge> Cut;
	Divide(Src->S, Q, D, Clip, Side, Out, Cut);
	In.Kind = Src->Kind;
	if (In.Kind <= 1)
	{
		if (FMath::Abs(In.N.Z) > 0.4f)
		{
			// the bone goes along the piece
			const FVector3f Az(0.f, 0.f, 1.f); const FVector3f C = Az * ((In.P | In.N) / In.N.Z);
			In.Bones.Add(C); if (In.Kind == 1) { In.Bones[0].X -= 0.6f; In.Bones.Add(C + FVector3f(1.8f, 0.f, 0.f)); }
			In.BoneR = FMath::Clamp((float)Src->Half.GetMin() * 0.26f, 0.5f, 1.7f);
		}
		else { In.Kind = 5; }
	}
	if (Close(Out, Cut, In) == 0) { return false; }
	TArray<int32> Ids;
	for (int32 h = 0; h < 2; ++h)
	{
		TArray<FHalf> Ls; Lumps(Out[h], Ls);
		for (FHalf& Lm : Ls)
		{
			TSharedPtr<FPiece> Pc = MakeShared<FPiece>();
			Pc->Fig = Src->Fig; Pc->Kind = Src->Kind; Pc->MainReg = Src->MainReg; Pc->Name = Src->Name;
			Pc->bHair = Src->bHair && Lm.Q.Num() > NV * 0.7f; Pc->Pose = Pc->bHair ? Src->Pose : TArray<FTransform>(); Pc->CompToPiece = Src->CompToPiece;
			if (!Keep(Lm, T, Src->K, Pc)) { continue; }
			const int32 Id = GNextId++;
			GPieces.Add(Id, Pc); Ids.Add(Id);
		}
	}
	if (Ids.Num() < 2) { return false; }
	for (const auto& Sh : Src->Shoe)
	{
		const FTransform Wt = Sh.Value * FTransform(L->GetActorQuat(), L->GetActorLocation());
		int32 Best = Ids[0]; for (int32 Id : Ids) { if (FVector::DistSquared(GPieces[Id]->At.GetLocation(), Wt.GetLocation()) < FVector::DistSquared(GPieces[Best]->At.GetLocation(), Wt.GetLocation())) { Best = Id; } }
		GPieces[Best]->Shoe.Emplace(Sh.Key, Wt.GetRelativeTransform(GPieces[Best]->At));
	}
	UWorld* W = L->GetWorld();
	const FVector Was = L->GetVelocity();
	for (int32 Id : Ids)
	{
		const FVector Aside = (GPieces[Id]->At.GetLocation() - Pw).GetSafeNormal();
		if (AKitchenLoot* N = SpawnPiece(W, Id, Was + Aside * 130.f)) { N->FoodNet = L->FoodNet; N->PartDrips = FMath::Min(L->PartDrips, 14.f); }
	}
	AntAudio::Everyone(L, EAntSfx::SliceFlesh, Pw, 1.f);
	if (L->FoodNet.Frozen < 110) { HumanGore::Splat(L, Pw - FVector(0.f, 0.f, (float)Src->Half.GetMin() * Src->K), FVector::UpVector, 220.f); }
	UE_LOG(LogTemp, Display, TEXT("ANTCARVE a piece (%s) cut into %d"), *L->LootName, Ids.Num());
	GPieces.Remove(L->CarveId);
	L->Destroy();
	return true;
}

FVector HumanCarve::BuildPiece(AKitchenLoot* L, USceneComponent* Parent)
{
	const TSharedPtr<FPiece>* F = GPieces.Find(L->CarveId);
	if (!F) { return FVector::ZeroVector; }
	const FPiece& Pc = **F;
	if (L->GetNetMode() != NM_DedicatedServer)
	{
		UProceduralMeshComponent* PM = NewMesh(L, Parent, TEXT("Piece"));
		PM->SetRelativeScale3D(FVector(Pc.K));
		PM->ComponentTags.Add(TEXT("Carved")); PM->ComponentTags.Add(TEXT("Part"));
		DrawSecs(PM, Pc.S, nullptr, nullptr, nullptr, true, false);
		for (const auto& Sh : Pc.Shoe)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(L);
			C->SetupAttachment(Parent);
			C->SetStaticMesh(HumanBody::Mesh(Sh.Key, Pc.Fig));
			HumanBody::ApplyLook(C, Pc.Fig);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetRelativeTransform(Sh.Value);
			C->ComponentTags.Add(TEXT("Part"));
			C->RegisterComponent();
		}
		if (Pc.bHair) { AHumanCharacter::HairOn(L, PM, Pc.Fig, Pc.Pose, Pc.CompToPiece); }
	}
	return Pc.Half * Pc.K;
}

void HumanCarve::State(UProceduralMeshComponent* PM, UMaterialInstanceDynamic* Mid, bool bShow)
{
	if (!PM) { return; }
	UProceduralMeshComponent* Sh = nullptr;
	for (USceneComponent* C : PM->GetAttachChildren()) { if (C && C->ComponentHasTag(TEXT("CarveState"))) { Sh = Cast<UProceduralMeshComponent>(C); } }
	if (!Sh)
	{
		if (!bShow || !Mid) { return; }
		// a second skin, a hair's breadth out
		Sh = NewMesh(PM->GetOwner(), PM, TEXT("CarveState"));
		Sh->ComponentTags.Add(TEXT("CarveState"));
		Sh->SetCastShadow(false);
		for (int32 s = 0; s < PM->GetNumSections(); ++s)
		{
			const FProcMeshSection* S = PM->GetProcMeshSection(s);
			if (!S || S->ProcVertexBuffer.Num() == 0) { continue; }
			FProcMeshSection C = *S;
			for (FProcMeshVertex& V : C.ProcVertexBuffer) { V.Position += V.Normal * 0.06f; }
			Sh->SetProcMeshSection(s, C);
			Sh->SetMaterial(s, Mid);
		}
	}
	if (Sh->IsVisible() != bShow) { Sh->SetVisibility(bShow); }
}

// ---------------------------------------------------------------------------------------------
// The insides
// ---------------------------------------------------------------------------------------------

void HumanCarve::Spill(AHumanCharacter* H, uint8 Bits, const FVector& At, const FVector& Dir)
{
	UWorld* W = H->GetWorld();
	struct FOrg { uint8 Bit; const TCHAR* Mesh; const TCHAR* Name; int32 N; };
	static const FOrg Orgs[] = {
		{ 2, TEXT("SM_HP_OrgLiver"), TEXT("Печень"), 1 }, { 4, TEXT("SM_HP_OrgStomach"), TEXT("Желудок"), 1 }, { 8, TEXT("SM_HP_OrgHeart"), TEXT("Сердце"), 1 },
		{ 16, TEXT("SM_HP_OrgLung"), TEXT("Лёгкое"), 2 }, { 32, TEXT("SM_HP_OrgKidney"), TEXT("Почка"), 2 }, { 64, TEXT("SM_HP_OrgBrain"), TEXT("Мозг"), 1 } };
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir.GetSafeNormal2D()).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
	for (const FOrg& O : Orgs)
	{
		if (!(Bits & O.Bit)) { continue; }
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Home/%s.%s"), O.Mesh, O.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M) { UE_LOG(LogTemp, Warning, TEXT("ANTCARVE no %s"), O.Mesh); continue; }
		for (int32 n = 0; n < O.N; ++n)
		{
			FHalf L;
			for (int32 s = 0; s < M->GetNumSections(0); ++s)
			{
				TArray<FVector> V, Nn; TArray<int32> T; TArray<FVector2D> U; TArray<FProcMeshTangent> X;
				UKismetProceduralMeshLibrary::GetSectionFromStaticMesh(M, 0, s, V, T, Nn, U, X);
				const int32 V0 = L.S.V.Num();
				for (int32 i = 0; i < V.Num(); ++i)
				{
					FCarveVert A; A.P = FVector3f(V[i]); A.N = FVector3f(Nn[i]); A.X = X.IsValidIndex(i) ? FVector3f(X[i].TangentX) : FVector3f(1.f, 0.f, 0.f); A.UV = U.IsValidIndex(i) ? FVector2f(U[i]) : FVector2f::ZeroVector;
					if (n == 1) { A.P.X = -A.P.X; A.N.X = -A.N.X; }
					L.S.V.Add(A); L.Q.Add(A.P);
				}
				FCarveSec& S = L.S.S.AddDefaulted_GetRef();
				S.Mat = Rooted(M->GetMaterial(s)); S.bSkin = true;
				for (int32 t = 0; t + 2 < T.Num(); t += 3) { if (n == 1) { S.T.Append({ V0 + T[t], V0 + T[t + 2], V0 + T[t + 1] }); } else { S.T.Append({ V0 + T[t], V0 + T[t + 1], V0 + T[t + 2] }); } }
			}
			TSharedPtr<FPiece> Pc = MakeShared<FPiece>();
			Pc->Fig = H->Fig; Pc->Kind = 6; Pc->Name = O.Name;
			const FTransform T(FMath::VRand().ToOrientationQuat(), At + FMath::VRand() * 90.f + Side * FMath::FRandRange(-120.f, 120.f), FVector(HumanBody::Scale));
			if (!Keep(L, T, HumanBody::Scale, Pc)) { continue; }
			const int32 Id = GNextId++;
			GPieces.Add(Id, Pc);
			SpawnPiece(W, Id, Side * FMath::FRandRange(-260.f, 260.f) + FVector(0.f, 0.f, 200.f));
		}
	}
	if (Bits & 1) { AAntGuts::Spill(H, At, Side); }
	AntAudio::Everyone(H, EAntSfx::MeatDrop, At, 1.2f);
	UE_LOG(LogTemp, Display, TEXT("ANTCARVE the insides are out: %x"), (int32)Bits);
}
