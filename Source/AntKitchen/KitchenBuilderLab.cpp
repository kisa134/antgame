#include "KitchenBuilder.h"
#include "AntLook.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "HAL/IConsoleManager.h"
#include "LevelV3.h"
#include "AntGameState.h"
#include "AntLab.h"
#include "AntLabFinish.h"
#include "AntLabLife.h"
#include "AntTypes.h"
#include "Map4.h"
#include "KitchenArt.h"
#include "AntFluidWorld.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/PostProcessComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Shader Model 6 is on: Lumen and Virtual Shadow Maps work. On old cards (SM5) the flat keeps its old, evenly lit look.
// The same when the graphics settings switch Lumen off (global illumination on low): without the bounce the new light would be too dark.
static bool AntRealLight()
{
	static const IConsoleVariable* Gi = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.DiffuseIndirect.Allow"));
	return GMaxRHIFeatureLevel >= ERHIFeatureLevel::SM6 && (!Gi || Gi->GetInt() != 0);
}

// KAN-37 «Лаборатория уровней»: the grey-box flat of the active lab variant (AntLab.h). Every box of the data becomes an engine
// cube on this machine (server and clients alike, like the kitchen). Ants climb all of it (KAN-44). Under -AntLabNoClimb what the
// data does not mark as climbable (walls, furniture bodies, glass) carries the tag AntNoClimb, which the ant's harness respects
// (UAntMovementComponent::IsStickable). No art, plain lights.

void AKitchenBuilder::BuildLab()
{
	const FAntLabVariant* V = AntLab::Get();
	if (!V)
	{
		return;
	}
	// KAN-44: the owner's rule is that an ant crawls on EVERYTHING, as in the old kitchen: walls, the ceiling, glass, every piece of
	// furniture and its moving parts. The data's "climb" marks only matter under -AntLabNoClimb (the smooth flat of KAN-37).
	const bool bClimbAll = !AntLab::NoClimb();
	const bool bNoCeiling = FParse::Param(FCommandLine::Get(), TEXT("AntLabNoCeiling"));
	int32 Solid = 0, NoClimb = 0, Stood = 0;
	TMap<FString, UStaticMeshComponent*> ProxyByGroup;   // the unseen climbing box of a group of hanging cloth
	const bool bRealWater = UAntFluidWorld::Wanted();
	for (const FAntLabBox& B : V->Boxes)
	{
		// KAN-40: a box whose model is there steps aside; the painted water of the tub gives way to the real one
		// (a "bowl" box stays under its model as an unseen solid: the bath set's tub has no bowl in its collision, the water ran out of it)
		const bool bStoodAside = !B.Art.IsEmpty() && V->ArtBuilt.Contains(B.Art);
		// (KAN-41 pass 2: a "proxy" box stays the same way under hanging cloth - a curtain, the sheet on the loggia: the cloth sways
		//  and has no grip, the ants climb the unseen box, as they climb the curtains' proxies in the kitchen)
		const bool bProxy = bStoodAside && B.Tag == TEXT("proxy");
		const bool bBowl = bStoodAside && (B.Tag == TEXT("bowl") || bProxy);
		if ((bStoodAside && !bBowl) || (bRealWater && B.Tag == TEXT("fluid")))
		{
			++Stood;
			continue;
		}
		UStaticMeshComponent* C = AntKit::AddPart(this, Root, EAntShape::Cube, B.C - GetActorLocation(), B.S / 100.f, B.Col, B.R, B.bCollide, true);
		if (!C)
		{
			continue;
		}
		C->ComponentTags.Add(TEXT("AntLab"));
		if (bBowl) { C->SetVisibility(false); C->SetCastShadow(false); }
		if (bProxy) { C->ComponentTags.AddUnique(TEXT("Surf_Fabric")); ProxyByGroup.Add(B.Art, C); }
		// KAN-40: what the grey box stands for, for fire, water and current (without it the box mesh reads as cardboard and the floor burns)
		if (B.Kind == TEXT("glass"))
		{
			C->ComponentTags.Add(TEXT("AntMat_glass"));
			// (v14.30) the panes of the outer walls are clear: the yard is seen through them
			const float Ym = (float)((B.C.Y - V->Origin.Y) / V->M);
			static UMaterialInterface* Clear = [] { UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FoodV2/M_FoodV2_Glass.M_FoodV2_Glass"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (G) { G->AddToRoot(); } return G; }();   // rooted: the static outlives the map
			if (Ym < 0.35f || Ym > 6.6f) { C->SetVisibility(false); C->SetCastShadow(false); C->ComponentTags.Add(TEXT("LabClear")); }
			UE_LOG(LogTemp, Display, TEXT("ANTGLASS %s y %.2f m clear %d"), *B.Art, Ym, C->ComponentHasTag(TEXT("LabClear")) ? 1 : 0);
		}
		else if (B.Kind == TEXT("furn") || B.Kind == TEXT("top") || B.Kind == TEXT("door")) { C->ComponentTags.Add(TEXT("AntMat_wood")); }
		else { C->ComponentTags.Add(TEXT("AntMat_stone")); }   // (walls, the floor, and the painted marks on them)
		Map4::MarkDebug(C);   // (the art audit has nothing to say about a grey box)
		if (B.bCollide)
		{
			++Solid;
			if (!B.bClimb && !bClimbAll && B.Kind != TEXT("floor") && B.Kind != TEXT("ceiling"))
			{
				C->ComponentTags.Add(TEXT("AntNoClimb"));
				++NoClimb;
			}
		}
		if (B.Kind == TEXT("decal") || B.Kind == TEXT("glass"))
		{
			C->SetCastShadow(false);
		}
		if (B.Tag == TEXT("ceiling"))
		{
			C->ComponentTags.Add(TEXT("LabCeiling"));
			C->SetCastShadow(V->Id == TEXT("B") || AntRealLight());   // (lit from inside: the ceiling must not shade the rooms from the sky light; the loft: the sun comes in at its big window only)
			if (bNoCeiling) { C->SetVisibility(false); }
		}
		AntLabFinish::DressBox(B, C);   // KAN-45: the finish (the structure is hidden behind its panels; collision and tags stay as they are)
	}
	AntLabFinish::Build(this, Root, bNoCeiling);   // KAN-45: the panels of walls, floors and ceilings, the joinery
	AntLabLife::Build(this, Root);   // v15.15: the things and the wear of people who live here

	// KAN-40: the game's own models where the variant has them (the same rows and the same KitchenArt::Add as the kitchen, so
	// AntWreck's catalog, the movers and the gadgets find them through ArtComponent()).
	const TConstArrayView<FKitchenArtInst> All = KitchenArt::Instances();
	ArtByInst.Init(nullptr, All.Num());
	int32 Models = 0;
	for (int32 n = 0; n < All.Num(); ++n)
	{
		const FKitchenArtInst& I = All[n];
		if (I.Role != KitchenArt::Static || !V->ArtGroups.IsValidIndex(n) || !V->ArtBuilt.Contains(V->ArtGroups[n]))
		{
			continue;
		}
		UStaticMeshComponent* C = KitchenArt::Add(this, Root, I.Name, I.Index, KitchenArt::WorldTransform(I).GetRelativeTransform(Root->GetComponentTransform()), KitchenArt::ESolid::Static, true);
		ArtByInst[n] = C;
		if (!C)
		{
			continue;
		}
		++Models;
		C->ComponentTags.Add(TEXT("AntLabArt"));
		if (V->ArtGhost.Contains(V->ArtGroups[n]))
		{
			// hanging cloth: no collision of its own; its proxy is what AntCloth leaves out of the cloth's own collision and
			// switches off when the cloth falls (CurtainProxy(row), as in the kitchen)
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (UStaticMeshComponent** Px = ProxyByGroup.Find(V->ArtGroups[n])) { CurtainProxies.Add(n, *Px); }
		}
		if (!bClimbAll && !V->ArtClimb.Contains(V->ArtGroups[n]))
		{
			C->ComponentTags.Add(TEXT("AntNoClimb"));   // smooth furniture, like the box it replaces
		}
		if (FString(I.Name).EndsWith(TEXT("_CeilingLamp")))
		{
			LampShades.Add(C);
		}
	}

	BuildSpiderWeb(0.8f);   // KAN-47: the spider's web, low in the corner of the toilet (AKitchenBuilder::SpiderLair)

	// Plain light: a soft sun from above, the sky, one shadowless lamp under the ceiling of every room.
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetupAttachment(Root);
	Sun->SetRelativeRotation(FRotator(-55.f, 60.f, 0.f));
	Sun->Intensity = 3.f;
	Sun->CastShadows = true;
	Sun->bAtmosphereSunLight = true;
	Sun->RegisterComponent();
	AddInstanceComponent(Sun);
	Fill = Sun;
	USkyAtmosphereComponent* Sky = NewObject<USkyAtmosphereComponent>(this);
	Sky->SetupAttachment(Root);
	Sky->RegisterComponent();
	AddInstanceComponent(Sky);
	USkyLightComponent* SkyL = NewObject<USkyLightComponent>(this);
	SkyL->SetMobility(EComponentMobility::Movable);
	SkyL->SetupAttachment(Root);
	SkyL->bRealTimeCapture = true;
	SkyL->Intensity = 1.f;
	SkyL->RegisterComponent();
	AddInstanceComponent(SkyL);
	SkyFill = SkyL;
	for (const FAntLabRoom& R : V->Rooms)
	{
		const FVector2D C = R.Rect.GetCenter();
		const float Radius = (float)R.Rect.GetSize().Size() * 0.9f + 1500.f;
		float LampZ = V->Ceiling - 300.f;
		if (V->Id == TEXT("B")) { LampZ = (R.Id == TEXT("bath") || R.Id == TEXT("hall")) ? 1.75f * V->M : 2.9f * V->M; }   // (the loft: under the mezzanine, or low enough to light the tall ceiling)
		MainLamps.Add(Lamp(FVector(C.X, C.Y, V->Origin.Z + LampZ) - GetActorLocation(), 18.f, FLinearColor(1.f, 0.95f, 0.88f), Radius, AntRealLight()));
		MainLampBase.Add(18.f);
		LampInner.Add((R.Id == TEXT("bath") || R.Id == TEXT("wc")) ? 2 : (R.Id == TEXT("hall") || R.Id == TEXT("corridor")) ? 1 : (V->Id == TEXT("A") && R.Id == TEXT("bedroom")) ? 3 : 0);   // 3: its window looks north, the day comes in grey
	}
	if (V->Id == TEXT("B"))   // the mezzanine's own lamp
	{
		MainLamps.Add(Lamp(V->W(FVector(2.2f, 5.0f, 3.7f)) - GetActorLocation(), 14.f, FLinearColor(1.f, 0.93f, 0.84f), 9000.f, AntRealLight()));
		MainLampBase.Add(14.f);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		// v15.13: air: the dust in it shows the sun
		UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this);
		Fog->SetupAttachment(Root);
		Fog->FogDensity = 0.004f;
		Fog->FogHeightFalloff = 0.0001f;
		Fog->FogMaxOpacity = 0.7f;
		Fog->SetVolumetricFog(true);
		Fog->VolumetricFogScatteringDistribution = 0.45f;
		Fog->VolumetricFogExtinctionScale = 1.f;
		Fog->VolumetricFogDistance = 20000.f;
		Fog->RegisterComponent();
		AddInstanceComponent(Fog);
		Haze = Fog;
		if (Fill) { Fill->SetVolumetricScatteringIntensity(1.6f); }
		UPostProcessComponent* Pp = NewObject<UPostProcessComponent>(this);
		Pp->SetupAttachment(Root);
		Pp->bUnbound = true;
		Pp->Settings.bOverride_AutoExposureMinBrightness = true;
		Pp->Settings.AutoExposureMinBrightness = 0.6f;
		Pp->Settings.bOverride_AutoExposureMaxBrightness = true;
		Pp->Settings.AutoExposureMaxBrightness = 2.f;
		Pp->RegisterComponent();
		AddInstanceComponent(Pp);
		TodGrade = Pp;   // (the time of day sets its exposure: ApplyFlatLight)
	}
	bBuilt = true;
	UE_LOG(LogTemp, Display, TEXT("ANTLAB built variant %s «%s» on this machine (%s): %d boxes, %d solid, %d without climbing%s, %d room lamps; %d models of %d rows, %d boxes stood aside for them"),
		*V->Id, *V->Name, GetNetMode() == NM_Client ? TEXT("client") : TEXT("server/standalone"), V->Boxes.Num(), Solid, NoClimb, bClimbAll ? TEXT(" (ants climb everything)") : TEXT(" (-AntLabNoClimb)"), V->Rooms.Num(),
		Models, All.Num(), Stood);
}

// ---- the flat's light follows the raid seed's time of day (day 14:00, evening 19:30, night 23:00) -------------------------------
void AKitchenBuilder::UpdateFlatLight(float Dt)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	int32 Want = 0;
	static int32 Pinned = -2;   // -AntTime=0|1|2 (the kitchen reads it where a flat never gets to)
	if (Pinned == -2) { Pinned = -1; int32 P = 0; if (FParse::Value(FCommandLine::Get(), TEXT("AntTime="), P)) { Pinned = FMath::Clamp(P, 0, 2); } }
	if (Pinned >= 0) { Want = Pinned; }
	else if (const AAntGameState* FS = GetWorld()->GetGameState<AAntGameState>()) { Want = FS->FlatSeed < 0 ? 0 : FS->FlatSeed % 3; }   // the flat's own raid seed: day, evening, night
	if (TodIndex < 0)
	{
		TodIndex = Want;
		Tod = TodFrom = TimeOfDay(Want);
		TodBlend = 1.f;
		ApplyFlatLight();
		return;
	}
	if (Want != TodIndex)
	{
		TodIndex = Want;
		TodFrom = Tod;
		TodBlend = 0.f;
	}
	if (LookSeen != AntLook::Stamp()) { LookSeen = AntLook::Stamp(); ApplyFlatLight(); }
	if (TodBlend < 1.f)
	{
		TodBlend = FMath::Min(1.f, TodBlend + Dt / 6.f);
		Tod = Blend(TodFrom, TimeOfDay(TodIndex), FMath::SmoothStep(0.f, 1.f, TodBlend));
		ApplyFlatLight();
	}
}

void AKitchenBuilder::ApplyFlatLight()
{
	// Day: the sun through the windows, the lamps only fill. Evening: a low orange sun, the lamps are the light. Night: the windows
	// are dark, the flat lives by its warm lamps and its screens, and the picture is a stop darker.
	struct FFlatTod { float Sun; FLinearColor SunC; FRotator Rot; float Sky; float Lamp; FLinearColor LampC; float Bias; };
	static const FFlatTod Table[3] = {
		{ 3.f, FLinearColor(1.f, 0.96f, 0.88f), FRotator(-55.f, 60.f, 0.f), 1.f, 0.55f, FLinearColor(1.f, 0.95f, 0.88f), 0.f },
		{ 1.8f, FLinearColor(1.f, 0.62f, 0.35f), FRotator(-12.f, 35.f, 0.f), 0.45f, 1.f, FLinearColor(1.f, 0.8f, 0.58f), -0.5f },
		{ 0.02f, FLinearColor(0.55f, 0.65f, 1.f), FRotator(-40.f, 120.f, 0.f), 0.04f, 0.75f, FLinearColor(1.f, 0.74f, 0.5f), -1.3f } };
	// v15.1: with Shader Model 6 Lumen really bounces the light (every build before ran on SM5 without it), so the lamps stop being
	// a flat fill: they cast shadows and burn lower, and the sun comes in low through the windows.
	static const FFlatTod Real[3] = {
		{ 9.f, FLinearColor(1.f, 0.9f, 0.74f), FRotator(-36.f, 62.f, 0.f), 1.1f, 0.2f, FLinearColor(1.f, 0.86f, 0.68f), 0.1f },
		{ 5.f, FLinearColor(1.f, 0.5f, 0.24f), FRotator(-16.f, 52.f, 0.f), 0.4f, 0.6f, FLinearColor(1.f, 0.72f, 0.45f), -0.4f },
		{ 0.15f, FLinearColor(0.5f, 0.63f, 1.f), FRotator(-38.f, 70.f, 0.f), 0.06f, 0.5f, FLinearColor(1.f, 0.66f, 0.38f), -1.1f } };
	// v15.13: one source and what it gives off the walls. By day no lamp burns; in the evening one low sun and dim bulbs; at night bulbs only.
	static const FFlatTod Cam[3] = {
		{ 13.f, FLinearColor(1.f, 0.94f, 0.86f), FRotator(-33.f, 62.f, 0.f), 1.0f, 0.f, FLinearColor(1.f, 0.86f, 0.68f), 0.f },
		{ 9.f, FLinearColor(1.f, 0.62f, 0.36f), FRotator(-15.f, 54.f, 0.f), 0.5f, 0.026f, FLinearColor(1.f, 0.82f, 0.62f), 0.f },
		{ 0.2f, FLinearColor(0.5f, 0.63f, 1.f), FRotator(-38.f, 70.f, 0.f), 0.05f, 0.036f, FLinearColor(1.f, 0.80f, 0.58f), 0.f } };
	const FFlatTod& A = (AntRealLight() ? (AntLook::Real() ? Cam : Real) : Table)[FMath::Clamp(TodIndex, 0, 2)];
	AntLook::Tod(TodIndex);
	if (Fill)
	{
		Fill->SetRelativeRotation(A.Rot);
		Fill->SetLightColor(A.SunC);
		Fill->SetIntensity(A.Sun);
	}
	if (SkyFill) { SkyFill->SetIntensity(A.Sky); }
	for (int32 i = 0; i < MainLamps.Num(); ++i)
	{
		if (UPointLightComponent* L = MainLamps[i])
		{
			// (no window there: the bulb burns all day)
			const bool bInner = AntLook::Real() && LampInner.IsValidIndex(i) && LampInner[i] != 0;
			L->SetIntensity((MainLampBase.IsValidIndex(i) ? MainLampBase[i] : 18.f) * (bInner ? FMath::Max(A.Lamp, TodIndex == 0 ? (LampInner[i] == 3 ? 0.006f : 0.013f) : LampInner[i] == 3 ? 0.f : 0.045f) : A.Lamp));
			// (the bathroom and the toilet have a cold tube: rooms of one flat never share one light)
			L->SetLightColor(bInner && (LampInner[i] == 2 || (LampInner[i] == 3 && TodIndex == 0)) ? FLinearColor(0.80f, 0.95f, 1.f) : A.LampC);
		}
	}
	if (TodGrade)
	{
		TodGrade->Settings.bOverride_AutoExposureBias = true;
		TodGrade->Settings.AutoExposureBias = A.Bias;
		if (AntRealLight())
		{
			FPostProcessSettings& G = TodGrade->Settings;
			G.bOverride_AmbientOcclusionIntensity = true; G.AmbientOcclusionIntensity = 0.7f;
			G.bOverride_ColorContrast = true; G.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.f);
			G.bOverride_BloomIntensity = true; G.BloomIntensity = 0.5f;
			G.bOverride_VignetteIntensity = true; G.VignetteIntensity = 0.35f;
		}
	}
}
