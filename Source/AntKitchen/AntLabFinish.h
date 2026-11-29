#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class UWorld;
class AAntKitchenGameMode;
struct FAntLabBox;

/**
 * KAN-45. The finish of a lab flat (AntLab.h): wallpaper, paint and tiles on the walls, laminate, parquet, tiles and linoleum
 * on the floors, the ceilings, skirting, door frames and leaves, window frames, thresholds.
 *
 * DATA. docs/level/lab/finish_<X>.json (Tools/levellab/build_finish.py, embedded as AntLabFinishData.inl), beside the variant's
 * own lab_<X>.json and made from the same layout:
 *   looks   - the materials: one of our own texture sets (/Game/Map4/Textures/T_M4_<Set>_{C,N,R}), metres per repeat, tint,
 *             gloss, the ant-scale detail normal, the matter id (tile, wood, wallpaper, linoleum, stone...) and the footstep;
 *   finish  - per room THREE sets: which look every class of surface wears (wall, dado, apron, floor, ceiling, trim, door...);
 *   panels  - the skin: one flat panel per visible face of the structure, cut by room and by zone;
 *   trims   - the modelled joinery (/Game/Map4/Props/SM_Fin_*) and where it stands;
 *   paint   - grey boxes that are finish already (the bedroom's skirting bar, a sill, the balcony thresholds).
 *
 * HOW IT IS DRAWN. The grey boxes of the structure (walls, shells, the floor slab, the ceiling) are NOT changed: they keep
 * their collision, their tags and their shadow, so climbing, routes and physics are what they were. They are only hidden, and
 * the panels are drawn on their faces - without collision of their own - through the kitchen's own surface material
 * (M_M4, and M_M4_W which lays a picture upright on a wall). So the finish shows the state layer (AntState: wet, dirt,
 * char...) exactly as the kitchen does: a panel is a "skin" of the box behind it (AntState::AddSkin) and shows what lands on
 * that box. No AntNoClimb tag is added anywhere here.
 *
 * WHICH SET. 1..NumSets() (0 = no finish: the grey boxes, for comparison).
 *   -AntLabFinish=N                 the set of the whole flat (default 1)
 *   SetRoomChoice / SetRoomChoices  THE ENTRY POINT FOR A SEEDED SHUFFLE: one set per room. Call it on every machine (the
 *                                   choice is not replicated by this file: derive it from a replicated seed) before the
 *                                   flat is built, or any time after - then call Refresh() and the built flat changes its
 *                                   looks in place.
 *   -AntDo "lab finish N" | "lab finish room <id> N" | "lab finish info"
 *
 * MATTER AND FOOTSTEPS. Every panel and trim carries AntMat_<id> of its look and the look's Surf_ tag. A panel has no
 * collision, so what a trace hits is still the box behind it; MatAt() and StepAt() answer "what finish is at this point of
 * that box" (the footsteps of AntSfx::StepFor and the dev read-out "mat info" use them).
 */
namespace AntLabFinish
{
	/** How many sets the active variant has per room (0: no finish data). */
	ANTKITCHEN_API int32 NumSets();
	/** The set of the whole flat: -AntLabFinish=N, else 1. 0 = the grey boxes. */
	ANTKITCHEN_API int32 FlatChoice();
	ANTKITCHEN_API void SetFlatChoice(int32 Set);
	/** The set of one room (room ids of the variant: "kitchen", "living"...). Set 0 or less: back to the flat's set. */
	ANTKITCHEN_API void SetRoomChoice(const FString& RoomId, int32 Set);
	ANTKITCHEN_API void SetRoomChoices(const TMap<FString, int32>& Sets);
	ANTKITCHEN_API void ClearRoomChoices();
	/** What a room wears now (its own choice, else the flat's), clamped to the sets there are. */
	ANTKITCHEN_API int32 RoomChoice(const FString& RoomId);
	/** There is finish data for the active variant, it fits its boxes, and the flat's set is not 0. */
	ANTKITCHEN_API bool On();

	/** AKitchenBuilder::BuildLab, for every grey box it has just built (C may be null: a box that stood aside). */
	ANTKITCHEN_API void DressBox(const FAntLabBox& Box, UStaticMeshComponent* C);
	/** AKitchenBuilder::BuildLab, after the boxes: the panels and the trims, attached to Root. */
	ANTKITCHEN_API void Build(AActor* Owner, USceneComponent* Root, bool bNoCeiling);
	/** Puts the current choices on everything built in World (after SetRoomChoice on a flat that stands). */
	ANTKITCHEN_API void Refresh(UWorld* World);
	/** A raid's seed picks a set for every room (unless -AntLabFinish=N or a room command fixed it) and redraws the built flat. Call on every machine from the replicated seed. */
	ANTKITCHEN_API void ApplySeed(UWorld* World, int32 Seed);

	/** The matter id ("tile", "wood", "wallpaper"...) of the finish at a point of a hidden structural box; false if Surface is not one. */
	ANTKITCHEN_API bool MatAt(const UPrimitiveComponent* Surface, const FVector& At, FString& OutMatId);
	/** The footstep tag (Surf_Wood...; NAME_None = the plain hard step) of the finish at a point of a hidden structural box. */
	ANTKITCHEN_API bool StepAt(const UPrimitiveComponent* Surface, const FVector& At, FName& OutTag);

	ANTKITCHEN_API bool DevCommand(AAntKitchenGameMode* GM, const TArray<FString>& A);
}
