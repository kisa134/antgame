// KAN-46. The flat of the lab (-AntLab=A) comes alive: what carries a picture or glows in a real flat does so here.
// The places are DATA: Tools/levellab/build_lab.py (flat_media) writes them into the variant ("media": where, how big, which
// room, and the pool of pictures a place can show); one picture of a pool is taken by the seed (AntLife::MediaSeed), two places
// of the same pool never show the same one. Pictures: /Game/Media/Textures/T_Media_<name> (Tools/media/make_media.py from
// Higgsfield pictures, the lettering set with the project's fonts; Tools/media/import_media.py).
//   print   a printed sheet on a wall or lying on furniture (paintings in frames, photos, posters, the calendar, drawings,
//           magnets, stickers, covers, box labels): SM_Life_Quad with the print material, lit by the room
//   screen  a small glowing screen (phone, washing machine, router): M_Life_Display, a light flicker; Blink >= 2: lamps that wink
//   tablet  the kid's tablet (SM_Life_Tablet) with its screen
// The TV is AAntLifeTV (the same actor and channels as the kitchen's); the microwave's clock and the fridge's panel are
// AAntLifeWorld::BuildDisplays (they find their models wherever the flat has them).
#include "AntLife.h"
#include "AntLab.h"
#include "LevelV3.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	UTexture* MediaTex(const FString& Name)
	{
		static TMap<FString, UTexture*> Cache;
		if (UTexture** F = Cache.Find(Name)) { return *F; }
		UTexture* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Media/Textures/T_Media_%s.T_Media_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (T) { T->AddToRoot(); } else { UE_LOG(LogTemp, Warning, TEXT("ANTMEDIA texture T_Media_%s missing"), *Name); }
		return Cache.Add(Name, T);
	}

	/** SM_Life_Quad's print reads right along +X, up along -Y, front +Z (as in AntLifeWorld.cpp). */
	FQuat MediaFacing(const FVector& N, const FVector& Up)
	{
		const FVector Nn = N.GetSafeNormal();
		FVector U = (Up - Nn * FVector::DotProduct(Up, Nn)).GetSafeNormal();
		if (U.IsNearlyZero()) { U = FMath::Abs(Nn.Z) > 0.9f ? FVector(0.f, 1.f, 0.f) : FVector::UpVector; }
		return FRotationMatrix::MakeFromXY(-FVector::CrossProduct(Nn, U), U).ToQuat();   // (24.12: they hung upside down; turned half a turn in their plane)
	}

	// The yard behind the windows: one big picture on each side of the house (SourceArt/Media/hf/yard_*.png).
	TWeakObjectPtr<UMaterialInstanceDynamic> GYard[2];
	int32 GYardTod = -1;

	uint32 PoolHash(int32 Seed, const FString& Pool)
	{
		uint32 H = (uint32)Seed * 2654435761u + 0x7f4a7c15u;
		for (const TCHAR C : Pool) { H = (H ^ (uint32)C) * 16777619u; }
		H ^= H >> 13; H *= 0x5bd1e995u; H ^= H >> 15;
		return H;
	}
}

int32 AntLife::MediaSeed(const UWorld*)
{
	static int32 Cmd = MIN_int32;
	if (Cmd == MIN_int32)
	{
		int32 P = 0;
		Cmd = FParse::Value(FCommandLine::Get(), TEXT("AntMediaSeed="), P) ? FMath::Abs(P) : -1;
	}
	if (Cmd >= 0) { return Cmd; }
	const FLevelV3Seed* S = LevelV3::Enabled() ? LevelV3::Current() : nullptr;
	return S ? FMath::Abs((int32)S->Seed) : 0;
}

int32 AntLife::MediaPick(int32 Seed, const FString& Pool, int32 Slot, int32 Num)
{
	return Num > 0 ? (int32)((PoolHash(Seed, Pool) + (uint32)FMath::Max(0, Slot)) % (uint32)Num) : 0;
}

void AAntLifeWorld::BuildFlat()
{
	const FAntLabVariant* V = AntLab::Get();
	bBuilt = true;
	if (!V) { return; }
	UWorld* W = GetWorld();
	const int32 Seed = AntLife::MediaSeed(W);
	UMaterialInterface* Disp = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Life/Materials/M_Life_Display.M_Life_Display"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	int32 Prints = 0, Screens = 0, Missing = 0, Hosted = 0;
	FString Shown;
	for (const FAntLabMedia& Md : V->Media)
	{
		if (Md.Pics.Num() == 0) { continue; }
		const FString& Pic = Md.Pics[AntLife::MediaPick(Seed, Md.Pool, Md.Slot, Md.Pics.Num())];
		UTexture* Tex = MediaTex(Pic);
		if (!Tex) { ++Missing; continue; }
		FVector At = Md.At, N = Md.N;
		if (Md.bDrop)
		{
			// lies on whatever stands there: the point is given above it
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(AntMediaDrop), false, this);
			if (W->LineTraceSingleByChannel(H, At, At - FVector(0.f, 0.f, 1.5f * V->M), ECC_Visibility, Q)) { At = H.ImpactPoint; }
			N = FVector::UpVector;
		}
		UStaticMeshComponent* Host = Md.Host.IsEmpty() ? nullptr : FindArt(*Md.Host, At, 0.6f * V->M);
		if (!Host && Md.Host.StartsWith(TEXT("SM_"))) { Host = FindArt(*(TEXT("SM_M4R_") + Md.Host.Mid(3)), At, 0.6f * V->M); }   // (map v4's remake of the same model)
		if (Host) { ++Hosted; }
		float Wd = Md.W, Ht = Md.H, Off = Md.Off;
		if (Host && Md.Host.Contains(TEXT("PictureFrame")))
		{
			// A framed picture measures the opening of its frame on the model itself (the frame may be map v4's remake, whose
			// opening is not the drawn one): the depth of the photo in the middle, then outwards until the bars begin.
			const FVector Nn = N.GetSafeNormal();
			const FVector U = (Md.Up - Nn * FVector::DotProduct(Md.Up, Nn)).GetSafeNormal();
			const FVector Rt = FVector::CrossProduct(Nn, U);
			const float Reach = 160.f;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(AntMediaFrame), true);
			auto Depth = [&](const FVector& P) -> float
			{
				FHitResult H;
				return Host->LineTraceComponent(H, P + Nn * Reach, P - Nn * Reach, Q) ? Reach - H.Distance : -1.e9f;
			};
			const float D0 = Depth(At);
			if (D0 > -1.e8f)
			{
				const float Tol = FMath::Max(4.f, 0.012f * Wd);
				auto Edge = [&](const FVector& Dir, float Half) -> float
				{
					const float Step = Half / 40.f;
					for (int32 k = 1; k <= 56; ++k)
					{
						const float D = Depth(At + Dir * (k * Step));
						if (D < -1.e8f || FMath::Abs(D - D0) > Tol) { return (k - 1) * Step; }
					}
					return 56 * Step;
				};
				const float Er = Edge(Rt, Wd * 0.5f), El = Edge(-Rt, Wd * 0.5f), Eu = Edge(U, Ht * 0.5f), Ed = Edge(-U, Ht * 0.5f);
				const float W2 = (Er + El) * 0.99f, H2 = (Eu + Ed) * 0.99f;
				const bool bFits = W2 > 0.5f * Wd && H2 > 0.5f * Ht;
				if (bFits)
				{
					At += Rt * ((Er - El) * 0.5f) + U * ((Eu - Ed) * 0.5f);
					Wd = W2; Ht = H2;
				}
				At += Nn * D0;
				Off = 1.5f;
				UE_LOG(LogTemp, Display, TEXT("ANTMEDIA frame %s on %s: photo %.0f uu off the data's plane, opening %.0f x %.0f (data %.0f x %.0f)%s"), *Md.Id, *Host->GetStaticMesh()->GetName(),
					D0, W2, H2, Md.W, Md.H, bFits ? TEXT("") : TEXT(" - not measured, the data's size kept"));
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("ANTMEDIA frame %s: no hit on %s, the data's place kept"), *Md.Id, *Host->GetStaticMesh()->GetName());
			}
		}
		Shown += FString::Printf(TEXT(" %s=%s"), *Md.Id, *Pic);
		if (Md.Kind == TEXT("tablet"))
		{
			UStaticMeshComponent* Tb = Mesh(TEXT("SM_Life_Tablet"), FTransform(FRotator(0.f, Md.Yaw, 0.f), At + FVector(0.f, 0.f, 1.f), FVector(1.f)), nullptr, true);
			UStaticMeshComponent* Scr = Tb ? Mesh(TEXT("SM_Life_Quad"), FTransform::Identity, nullptr, false, Tb) : nullptr;
			if (Scr && Disp)
			{
				// (the screen of SM_Life_Tablet, as in the kitchen: 22.4 x 15.6 cm on its top face)
				Scr->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 0.96f * 19.f + 0.3f), FVector(22.4f * 0.19f, 15.6f * 0.19f, 1.f)));
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Disp, this);
				M->SetTextureParameterValue(TEXT("Tex"), Tex);
				M->SetScalarParameterValue(TEXT("Bright"), Md.Glow);
				Scr->SetMaterial(0, M);
				Scr->SetCastShadow(false);
				Scr->ComponentTags.Add(TEXT("M4Skin"));
				FlatMids.Add(M);
				FlatScreens.Add({ M, Md.Glow, Md.Blink, (float)(FlatScreens.Num() * 1.7) });
				++Screens;
			}
			continue;
		}
		const FTransform T(MediaFacing(N, Md.Up), At + N * Off, FVector(-Wd / 100.f, Ht / 100.f, 1.f));   // (v14.36: -X, the print is not mirrored)
		if (Md.Kind == TEXT("screen") && Disp)
		{
			if (UStaticMeshComponent* Q = Mesh(TEXT("SM_Life_Quad"), T, nullptr, false, Host))
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Disp, this);
				M->SetTextureParameterValue(TEXT("Tex"), Tex);
				M->SetScalarParameterValue(TEXT("Bright"), Md.Glow);
				Q->SetMaterial(0, M);
				Q->SetCastShadow(false);
				Q->ComponentTags.Add(TEXT("M4Skin"));
				FlatMids.Add(M);
				FlatScreens.Add({ M, Md.Glow, Md.Blink, (float)(FlatScreens.Num() * 1.7) });
				++Screens;
			}
		}
		else if (PrintQuad(Tex, T, false, Host, false))
		{
			++Prints;
		}
	}
	if (Disp)
	{
		const bool bLoft = V->Id == TEXT("B");   // (a window up to the ceiling: a larger picture)
		const float YW = (bLoft ? 84.f : 38.f) * V->M, YH = YW * 9.f / 16.f;   // 25 m away, a 75 degree view
		for (int32 s = 0; s < 2; ++s)
		{
			const FVector N = s == 0 ? FVector(0.f, 1.f, 0.f) : FVector(0.f, -1.f, 0.f);
			const FVector At = V->W(FVector(4.2f, s == 0 ? -26.4f : 31.9f, bLoft ? 6.f : -0.2f));
			if (UStaticMeshComponent* Q = Mesh(TEXT("SM_Life_Quad"), FTransform(MediaFacing(N, FVector::UpVector), At, FVector(-YW / 100.f, YH / 100.f, 1.f)), nullptr, false))
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Disp, this);
				Q->SetMaterial(0, M);
				Q->SetCastShadow(false);
				Q->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				FlatMids.Add(M);
				GYard[s] = M;
			}
		}
		GYardTod = -1;
	}
	BuildDisplays();
	UE_LOG(LogTemp, Display, TEXT("ANTMEDIA flat %s: %d places in the data, %d prints, %d screens, %d on a model, %d textures missing, seed %d (-AntMediaSeed=N)"),
		*V->Id, V->Media.Num(), Prints, Screens, Hosted, Missing, Seed);
	UE_LOG(LogTemp, Display, TEXT("ANTMEDIA shows:%s"), *Shown);
}

void AAntLifeWorld::TickFlat(float Dt, float Now)
{
	const int32 YT = FMath::Clamp(AntLife::Tod(), 0, 2);
	if (YT != GYardTod)
	{
		GYardTod = YT;
		static const TCHAR* Names[3] = { TEXT("yard_day"), TEXT("yard_evening"), TEXT("yard_night") };
		static const float Bright[3] = { 1.f, 1.f, 1.f };
		UTexture* Tx = MediaTex(Names[YT]);
		for (int32 s = 0; s < 2 && Tx; ++s)
		{
			if (UMaterialInstanceDynamic* M = GYard[s].Get()) { M->SetTextureParameterValue(TEXT("Tex"), Tx); M->SetScalarParameterValue(TEXT("Bright"), Bright[YT]); }
		}
		UE_LOG(LogTemp, Display, TEXT("ANTMEDIA yard: time of day %d, picture %s"), YT, Tx ? Names[YT] : TEXT("MISSING"));
	}
	for (const FFlatScreen& S : FlatScreens)
	{
		UMaterialInstanceDynamic* M = S.Mid.Get();
		if (!M || S.Blink <= 0.f) { continue; }
		// a light flicker; a router's lamps (Blink >= 2) also wink
		float K = 0.95f + 0.035f * FMath::Sin(Now * 7.3f + S.Phase) + 0.015f * FMath::Sin(Now * 23.1f + S.Phase * 2.f);
		if (S.Blink >= 2.f && FMath::Frac(Now * 1.7f + S.Phase) > 0.82f) { K *= 0.45f; }
		M->SetScalarParameterValue(TEXT("Bright"), S.Glow * K);
	}
	TickDisplays(Dt, Now);
}
