#include "AntLook.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	int32 GReal = -1, GStamp = 0, GTod = 0;
	TWeakObjectPtr<APostProcessVolume> GVolume;
	float Arg(const TCHAR* Name, float Def) { FParse::Value(FCommandLine::Get(), Name, Def); return Def; }

	void Fill(FPostProcessSettings& G)
	{
		// ---- colours as they are
		G.bOverride_ColorSaturation = true; const float Sat = Arg(TEXT("LookSat="), 0.70f); G.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
		G.bOverride_ColorContrast = true; const float Con = Arg(TEXT("LookCon="), 1.10f); G.ColorContrast = FVector4(Con, Con, Con, 1.f);
		G.bOverride_ColorGain = true; G.ColorGain = FVector4(1.f, 1.f, 1.f, 1.f);
		G.bOverride_ColorGainMidtones = true; G.ColorGainMidtones = FVector4(1.f, 1.f, 1.f, 1.f);
		G.bOverride_ColorGammaShadows = true; G.ColorGammaShadows = FVector4(0.985f, 1.f, 1.015f, 1.f);
		G.bOverride_WhiteTemp = true; G.WhiteTemp = Arg(TEXT("LookTemp="), GTod == 0 ? 5300.f : 4500.f);
		// ---- the sensor: one exposure for the whole picture, late to follow
		G.bOverride_AutoExposureMinBrightness = true; G.AutoExposureMinBrightness = Arg(TEXT("LookMin="), -2.2f);
		G.bOverride_AutoExposureMaxBrightness = true; G.AutoExposureMaxBrightness = Arg(TEXT("LookMax="), 1.6f);
		G.bOverride_AutoExposureBias = true; G.AutoExposureBias = Arg(TEXT("LookBias="), GTod == 0 ? 1.5f : GTod == 1 ? 0.15f : GTod == 2 ? -0.2f : 0.9f);
		G.bOverride_AutoExposureSpeedUp = true; G.AutoExposureSpeedUp = 2.2f;
		G.bOverride_AutoExposureSpeedDown = true; G.AutoExposureSpeedDown = 0.9f;
		G.bOverride_LocalExposureHighlightContrastScale = true; G.LocalExposureHighlightContrastScale = 0.92f;
		G.bOverride_LocalExposureShadowContrastScale = true; G.LocalExposureShadowContrastScale = 0.86f;
		G.bOverride_FilmGrainIntensity = true; G.FilmGrainIntensity = 0.30f;
		G.bOverride_FilmGrainIntensityHighlights = true; G.FilmGrainIntensityHighlights = 0.25f;
		// ---- the lens
		G.bOverride_VignetteIntensity = true; G.VignetteIntensity = 0.55f;
		G.bOverride_SceneFringeIntensity = true; G.SceneFringeIntensity = 0.45f;
		G.bOverride_BloomIntensity = true; G.BloomIntensity = 0.55f;
		G.bOverride_MotionBlurAmount = true; G.MotionBlurAmount = 0.28f;
		G.bOverride_Sharpen = true; G.Sharpen = 0.7f;
		G.bOverride_AmbientOcclusionIntensity = true; G.AmbientOcclusionIntensity = 0.8f;
		static UMaterialInterface* Lens = nullptr;
		if (!Lens)
		{
			Lens = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Look/M_BodyLens.M_BodyLens"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Lens) { Lens->AddToRoot(); } else { UE_LOG(LogTemp, Warning, TEXT("ANTLOOK no lens material")); }
		}
		if (Lens) { G.AddBlendable(Lens, 1.f); }
	}
}

bool AntLook::Real()
{
	if (GReal < 0) { GReal = FParse::Param(FCommandLine::Get(), TEXT("AntOldLook")) ? 0 : 1; }
	return GReal != 0;
}

int32 AntLook::Stamp() { return GStamp; }

void AntLook::Setup(UWorld* W)
{
	if (!W || W->GetNetMode() == NM_DedicatedServer || (GVolume.IsValid() && GVolume->GetWorld() == W) || FParse::Param(FCommandLine::Get(), TEXT("AntNoPP"))) { return; }
	if (APostProcessVolume* V = W->SpawnActor<APostProcessVolume>())
	{
		V->bUnbound = true;
		V->Priority = 100.f;
		Fill(V->Settings);
		V->bEnabled = Real();
		GVolume = V;
		UE_LOG(LogTemp, Display, TEXT("ANTLOOK the picture: %s"), Real() ? TEXT("a real camera") : TEXT("the old one"));
	}
}

void AntLook::Tod(int32 Index)
{
	GTod = FMath::Clamp(Index, 0, 3);
	if (GVolume.IsValid()) { GVolume->Settings.AutoExposureBias = Arg(TEXT("LookBias="), GTod == 0 ? 1.5f : GTod == 1 ? 0.15f : GTod == 2 ? -0.2f : 0.9f); GVolume->Settings.WhiteTemp = Arg(TEXT("LookTemp="), GTod == 0 ? 5300.f : 4500.f); }
}

void AntLook::Toggle(UWorld* W)
{
	GReal = Real() ? 0 : 1;
	++GStamp;
	Setup(W);
	if (GVolume.IsValid()) { GVolume->bEnabled = Real(); }
	UE_LOG(LogTemp, Display, TEXT("ANTLOOK switched: %d"), GReal);
}
