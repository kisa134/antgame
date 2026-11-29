#include "KitchenBuilder.h"
#include "LevelV3.h"
#include "AntGameState.h"
#include "AntLab.h"
#include "AntLabFinish.h"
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
		if (B.Kind == TEXT("glass")) { C->ComponentTags.Add(TEXT("AntMat_glass")); }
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
			C->SetCastShadow(false);   // (lit from inside: the ceiling must not shade the rooms from the sky light)
			if (bNoCeiling) { C->SetVisibility(false); }
		}
		AntLabFinish::DressBox(B, C);   // KAN-45: the finish (the structure is hidden behind its panels; collision and tags stay as they are)
	}
	AntLabFinish::Build(this, Root, bNoCeiling);   // KAN-45: the panels of walls, floors and ceilings, the joinery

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
		MainLamps.Add(Lamp(FVector(C.X, C.Y, V->Origin.Z + V->Ceiling - 300.f) - GetActorLocation(), 18.f, FLinearColor(1.f, 0.95f, 0.88f), Radius, false));
		MainLampBase.Add(18.f);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		UPostProcessComponent* Pp = NewObject<UPostProcessComponent>(this);
		Pp->SetupAttachment(Root);
		Pp->bUnbound = true;
		Pp->Settings.bOverride_AutoExposureMinBrightness = true;
		Pp->Settings.AutoExposureMinBrightness = 0.6f;
		Pp->Settings.bOverride_AutoExposureMaxBrightness = true;
		Pp->Settings.AutoExposureMaxBrightness = 2.f;
		Pp->RegisterComponent();
		AddInstanceComponent(Pp);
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
	if (ForcedTod >= 0) { Want = ForcedTod; }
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
	if (TodBlend < 1.f)
	{
		TodBlend = FMath::Min(1.f, TodBlend + Dt / 6.f);
		Tod = Blend(TodFrom, TimeOfDay(TodIndex), FMath::SmoothStep(0.f, 1.f, TodBlend));
		ApplyFlatLight();
	}
}

void AKitchenBuilder::ApplyFlatLight()
{
	// The flat's plain light (sun 3, sky 1, lamps 18) is its day: the time of day scales it by how much the kitchen's own
	// light of that hour differs from the kitchen's day, and tints it.
	const FTimeOfDay Day = TimeOfDay(0);
	const float SunK = Day.SunLux > 0.01f ? Tod.SunLux / Day.SunLux : 1.f;
	const float SkyK = Day.Sky > 0.01f ? Tod.Sky / Day.Sky : 1.f;
	if (Fill)
	{
		Fill->SetRelativeRotation(Tod.SunRot);
		Fill->SetLightColor(Tod.SunColor);
		Fill->SetIntensity(3.f * FMath::Clamp(SunK, 0.03f, 1.5f));
	}
	if (SkyFill) { SkyFill->SetIntensity(FMath::Clamp(SkyK, 0.08f, 1.5f)); }
	// lamps: by day they are the room's fill, towards the evening they are the light, warmer
	const float LampK = TodIndex == 0 ? 0.55f : (TodIndex == 1 ? 1.f : 1.25f);
	for (int32 i = 0; i < MainLamps.Num(); ++i)
	{
		if (UPointLightComponent* L = MainLamps[i])
		{
			L->SetIntensity((MainLampBase.IsValidIndex(i) ? MainLampBase[i] : 18.f) * LampK);
			L->SetLightColor(TodIndex == 0 ? FLinearColor(1.f, 0.95f, 0.88f) : FLinearColor(1.f, 0.82f, 0.6f));
		}
	}
}