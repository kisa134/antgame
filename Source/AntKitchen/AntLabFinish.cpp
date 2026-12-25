#include "AntLabFinish.h"
#include "PhysicsEngine/BodySetup.h"
#include "AntLab.h"
#include "AntState.h"
#include "Map4Look.h"
#include "AntKitchenGameMode.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "UObject/Package.h"

#include "AntLabFinishData.inl"

// KAN-45: the finish of a lab flat. See AntLabFinish.h.

namespace
{
	struct FLook
	{
		FString Name, Set, Mat, Step, Det;
		float Tile = 0.5f, Ds = 45.f, Dk = 0.14f, Rm = 1.f, Ra = 0.f, Ns = 1.f, Dust = 0.f, Grime = 0.f, Metal = 0.f;
		FLinearColor Tint = FLinearColor::White;
		bool bWall = false;
	};
	struct FRef { int32 Look = INDEX_NONE; FLinearColor Tint = FLinearColor::White; bool bTint = false; };
	struct FPanel { FVector C = FVector::ZeroVector; uint8 Axis = 0; bool bPos = true; FVector2D S = FVector2D::ZeroVector; uint8 Cls = 0, Room = 0; };
	struct FTrim { FString Mesh; FVector At = FVector::ZeroVector; float Yaw = 0.f; FVector Scale = FVector::OneVector; uint8 Room = 0; bool bSolid = true; };
	struct FPaintRule { FString Prefix; uint8 Room = 0, Cls = 0; };
	struct FData
	{
		FString Id;
		int32 Sets = 0, CheckBoxes = 0;
		TArray<FString> Classes, Rooms, Keep, Struct;
		TArray<FLook> Looks;
		TArray<TArray<TArray<FRef>>> Finish;      // [room][set][class]
		TArray<FPanel> Panels;
		TArray<FTrim> Trims;
		TArray<FPaintRule> Paint;
		int32 Class(const TCHAR* Name) const { return Classes.IndexOfByKey(FString(Name)); }
		int32 Room(const FString& Name) const { return Rooms.IndexOfByKey(Name); }
	};

	// what stands in a built flat (for a change of set on the spot, and for "what finish is at this point")
	enum ELive : uint8 { Panel, Trim, Painted, Host, FloorDecal };
	struct FLive
	{
		TWeakObjectPtr<UStaticMeshComponent> C;
		ELive Kind = Panel;
		uint8 Room = 0, Cls = 0;
		FBox Box = FBox(ForceInit);                    // a panel's rectangle in the world, a little thick
		TWeakObjectPtr<UMaterialInterface> Orig;        // a painted box: what it wore
		bool bSolid = false;
	};
	struct FHost { TWeakObjectPtr<UStaticMeshComponent> C; FBox Box; };

	TArray<FLive> GLive;
	TArray<FHost> GBuildHosts;          // the structural boxes of the flat being built (between DressBox and Build)
	int32 GFlat = -1;
	TMap<FString, int32> GRoomSets;
bool GFlatFixed = false;   // -AntLabFinish=N or "lab finish N": no shuffle by the raid's seed
	TMap<FString, TSharedPtr<FData>> GData;
	bool GStaleLogged = false;

	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Name, double Def = 0.0)
	{
		double V = Def;
		O->TryGetNumberField(Name, V);
		return V;
	}
	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Name)
	{
		FString S;
		O->TryGetStringField(Name, S);
		return S;
	}
	void Strings(const TSharedPtr<FJsonObject>& O, const TCHAR* Name, TArray<FString>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(Name, A)) { for (const TSharedPtr<FJsonValue>& J : *A) { Out.Add(J->AsString()); } }
	}

	TSharedPtr<FData> Parse(const FString& Json)
	{
		TSharedPtr<FJsonObject> R;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, R) || !R.IsValid()) { return nullptr; }
		TSharedPtr<FData> D = MakeShared<FData>();
		D->Id = Str(R, TEXT("variant"));
		D->Sets = (int32)Num(R, TEXT("sets"));
		const TSharedPtr<FJsonObject>* Check = nullptr;
		if (R->TryGetObjectField(TEXT("check"), Check)) { D->CheckBoxes = (int32)Num(*Check, TEXT("boxes")); }
		Strings(R, TEXT("classes"), D->Classes);
		Strings(R, TEXT("rooms"), D->Rooms);
		Strings(R, TEXT("keep"), D->Keep);
		Strings(R, TEXT("struct"), D->Struct);
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (R->TryGetArrayField(TEXT("looks"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& J : *Arr)
			{
				const TSharedPtr<FJsonObject> O = J->AsObject();
				FLook L;
				L.Name = Str(O, TEXT("name")); L.Set = Str(O, TEXT("set")); L.Mat = Str(O, TEXT("mat")); L.Step = Str(O, TEXT("step")); L.Det = Str(O, TEXT("det"));
				L.Tile = (float)Num(O, TEXT("tile"), 0.5); L.Ds = (float)Num(O, TEXT("ds"), 45.0); L.Dk = (float)Num(O, TEXT("dk"), 0.14);
				L.Rm = (float)Num(O, TEXT("rm"), 1.0); L.Ra = (float)Num(O, TEXT("ra"), 0.0); L.Ns = (float)Num(O, TEXT("ns"), 1.0);
				L.Dust = (float)Num(O, TEXT("dust")); L.Grime = (float)Num(O, TEXT("grime")); L.Metal = (float)Num(O, TEXT("metal"));
				L.bWall = Num(O, TEXT("w")) > 0.5;
				const TArray<TSharedPtr<FJsonValue>>* T = nullptr;
				if (O->TryGetArrayField(TEXT("tint"), T) && T->Num() >= 3) { L.Tint = FLinearColor((float)(*T)[0]->AsNumber(), (float)(*T)[1]->AsNumber(), (float)(*T)[2]->AsNumber()); }
				D->Looks.Add(L);
			}
		}
		if (R->TryGetArrayField(TEXT("finish"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& JRoom : *Arr)
			{
				TArray<TArray<FRef>>& Room = D->Finish.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& JSet : JRoom->AsArray())
				{
					TArray<FRef>& Set = Room.AddDefaulted_GetRef();
					for (const TSharedPtr<FJsonValue>& JRef : JSet->AsArray())
					{
						FRef Ref;
						if (JRef->Type == EJson::Array)
						{
							const TArray<TSharedPtr<FJsonValue>>& A = JRef->AsArray();
							if (A.Num() >= 4)
							{
								Ref.Look = (int32)A[0]->AsNumber();
								Ref.Tint = FLinearColor((float)A[1]->AsNumber(), (float)A[2]->AsNumber(), (float)A[3]->AsNumber());
								Ref.bTint = true;
							}
						}
						else if (JRef->Type == EJson::Number) { Ref.Look = (int32)JRef->AsNumber(); }
						if (!D->Looks.IsValidIndex(Ref.Look)) { Ref.Look = INDEX_NONE; }
						Set.Add(Ref);
					}
				}
			}
		}
		if (R->TryGetArrayField(TEXT("panels"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& J : *Arr)
			{
				const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
				if (A.Num() < 8) { continue; }
				FPanel P;
				P.C = FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber());
				const int32 Face = (int32)A[3]->AsNumber();
				P.Axis = (uint8)FMath::Clamp(Face / 2, 0, 2);
				P.bPos = (Face % 2) == 1;
				P.S = FVector2D(A[4]->AsNumber(), A[5]->AsNumber());
				P.Cls = (uint8)A[6]->AsNumber();
				P.Room = (uint8)A[7]->AsNumber();
				D->Panels.Add(P);
			}
		}
		auto V3 = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Name, const FVector& Def)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			return (O->TryGetArrayField(Name, A) && A->Num() >= 3) ? FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) : Def;
		};
		if (R->TryGetArrayField(TEXT("trims"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& J : *Arr)
			{
				const TSharedPtr<FJsonObject> O = J->AsObject();
				FTrim T;
				T.Mesh = Str(O, TEXT("m"));
				T.At = V3(O, TEXT("at"), FVector::ZeroVector);
				T.Scale = V3(O, TEXT("s"), FVector::OneVector);
				T.Yaw = (float)Num(O, TEXT("yaw"));
				T.Room = (uint8)Num(O, TEXT("room"));
				T.bSolid = Num(O, TEXT("solid"), 1.0) > 0.5;
				D->Trims.Add(T);
			}
		}
		if (R->TryGetArrayField(TEXT("paint"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& J : *Arr)
			{
				const TArray<TSharedPtr<FJsonValue>>& A = J->AsArray();
				if (A.Num() < 3) { continue; }
				FPaintRule Rule;
				Rule.Prefix = A[0]->AsString();
				const int32 Room = D->Room(A[1]->AsString()), Cls = D->Class(*A[2]->AsString());
				if (Room == INDEX_NONE || Cls == INDEX_NONE) { continue; }
				Rule.Room = (uint8)Room; Rule.Cls = (uint8)Cls;
				D->Paint.Add(Rule);
			}
		}
		return D;
	}

	/** The finish data of the active variant (parsed once), or null. */
	const FData* Data()
	{
		const FAntLabVariant* V = AntLab::Get();
		if (!V || V->Id.IsEmpty()) { return nullptr; }
		if (const TSharedPtr<FData>* F = GData.Find(V->Id)) { return F->Get(); }
		FString Json, File;
		if (FParse::Value(FCommandLine::Get(), TEXT("AntLabFinishFile="), File) && FFileHelper::LoadFileToString(Json, *File))   // dev: try a finish without a rebuild
		{
			UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH data from %s"), *File);
		}
		else
		{
			for (const FAntLabFinishEmbedded& E : GAntLabFinishEmbedded)
			{
				if (V->Id == E.Id)
				{
					const FUTF8ToTCHAR Conv((const ANSICHAR*)E.Data, E.Size);
					Json = FString(Conv.Length(), Conv.Get());
					break;
				}
			}
		}
		TSharedPtr<FData> D = Json.IsEmpty() ? nullptr : Parse(Json);
		if (D.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH variant %s: %d looks, %d sets per room, %d rooms, %d panels, %d trims"), *V->Id, D->Looks.Num(), D->Sets, D->Rooms.Num(), D->Panels.Num(), D->Trims.Num());
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH variant %s has no finish data: the flat stays in grey boxes"), *V->Id);
		}
		return GData.Add(V->Id, D).Get();
	}

	UMaterialInterface* BaseMat(bool bWall)
	{
		static UMaterialInterface* M[2] = { nullptr, nullptr };
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			M[0] = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Map4/Materials/M_M4.M_M4"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			M[1] = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Map4/Materials/M_M4_W.M_M4_W"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			for (UMaterialInterface* X : M) { if (X) { X->AddToRoot(); } }
			if (!M[1]) { UE_LOG(LogTemp, Warning, TEXT("ANTLABFINISH /Game/Map4/Materials/M_M4_W is missing: wall pictures lie as M_M4 lays them (Tools/map4/import_flat_finish.py)")); }
		}
		return (bWall && M[1]) ? M[1] : M[0];
	}

	UTexture* Tex(const FString& Set, const TCHAR* Kind)
	{
		static TMap<FString, UTexture*> Cache;
		const FString N = FString::Printf(TEXT("T_M4_%s_%s"), *Set, Kind);
		if (UTexture** F = Cache.Find(N)) { return *F; }
		UTexture* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Map4/Textures/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (T) { T->AddToRoot(); }
		else { UE_LOG(LogTemp, Warning, TEXT("ANTLABFINISH texture %s is missing"), *N); }
		return Cache.Add(N, T);
	}

	/** The shared material of a look in a tint (rooted, cached): the kitchen's surface material with the look's set. */
	UMaterialInterface* MatFor(const FData& D, const FRef& R, float FloorZ)
	{
		if (!D.Looks.IsValidIndex(R.Look)) { return nullptr; }
		const FLook& L = D.Looks[R.Look];
		const FLinearColor T = R.bTint ? R.Tint : L.Tint;
		static TMap<FString, UMaterialInstanceDynamic*> Cache;
		const FString Key = FString::Printf(TEXT("%s|%s|%.3f,%.3f,%.3f|%.0f"), *D.Id, *L.Name, T.R, T.G, T.B, FloorZ);
		if (UMaterialInstanceDynamic** F = Cache.Find(Key)) { return *F; }
		UMaterialInterface* Base = BaseMat(L.bWall);
		UMaterialInstanceDynamic* M = Base ? UMaterialInstanceDynamic::Create(Base, GetTransientPackage()) : nullptr;
		if (M)
		{
			M->AddToRoot();
			if (UTexture* C = Tex(L.Set, TEXT("C"))) { M->SetTextureParameterValue(TEXT("C"), C); }
			if (UTexture* N = Tex(L.Set, TEXT("N"))) { M->SetTextureParameterValue(TEXT("N"), N); }
			if (UTexture* Rt = Tex(L.Set, TEXT("R"))) { M->SetTextureParameterValue(TEXT("R"), Rt); }
			if (UTexture* Dt = Tex(L.Det.IsEmpty() ? FString(TEXT("Detail")) : L.Det, TEXT("N"))) { M->SetTextureParameterValue(TEXT("D"), Dt); }
			M->SetScalarParameterValue(TEXT("TileSize"), FMath::Max(10.f, L.Tile * 1900.f));
			M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(T.R, T.G, T.B, 1.f));
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor::White);
			M->SetScalarParameterValue(TEXT("RoughMul"), L.Rm);
			M->SetScalarParameterValue(TEXT("RoughAdd"), L.Ra);
			M->SetScalarParameterValue(TEXT("Metal"), L.Metal);
			M->SetScalarParameterValue(TEXT("NormalStrength"), L.Ns);
			M->SetScalarParameterValue(TEXT("Dust"), L.Dust);
			M->SetScalarParameterValue(TEXT("Grime"), L.Grime);
			M->SetScalarParameterValue(TEXT("GrimeBase"), FloorZ);
			M->SetVectorParameterValue(TEXT("Glow"), FLinearColor(0.f, 0.f, 0.f, 1.f));
			M->SetScalarParameterValue(TEXT("DetailSize"), FMath::Max(5.f, L.Ds));
			M->SetScalarParameterValue(TEXT("DetailStrength"), L.Dk);
		}
		return Cache.Add(Key, M);
	}

	/** What a class of surface of a room wears now; a class the room's set does not name falls back to the common room "*". */
	const FRef* RefFor(const FData& D, int32 Room, int32 Cls)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 R = Pass == 0 ? Room : D.Room(TEXT("*"));
			if (!D.Finish.IsValidIndex(R) || !D.Rooms.IsValidIndex(R) || D.Finish[R].Num() == 0) { continue; }
			const int32 Set = FMath::Clamp(AntLabFinish::RoomChoice(D.Rooms[R]), 1, D.Finish[R].Num()) - 1;
			const TArray<FRef>& S = D.Finish[R][Set];
			if (S.IsValidIndex(Cls) && S[Cls].Look != INDEX_NONE) { return &S[Cls]; }
		}
		return nullptr;
	}

	void TagLook(UStaticMeshComponent* C, const FLook& L)
	{
		C->ComponentTags.RemoveAll([](const FName& T) { const FString S = T.ToString(); return S.StartsWith(TEXT("AntMat_")) || S.StartsWith(TEXT("Surf_")); });
		if (!L.Mat.IsEmpty()) { C->ComponentTags.Add(FName(*(TEXT("AntMat_") + L.Mat))); }
		if (!L.Step.IsEmpty()) { C->ComponentTags.Add(FName(*L.Step)); }
	}

	/** The class a material slot of a joinery model wears (Tools/map4/blender_flat_finish.py names the slots). */
	int32 SlotClass(const FData& D, const FName& Slot)
	{
		const FString S = Slot.ToString();
		if (S.StartsWith(TEXT("FinTrim"))) { return D.Class(TEXT("trim")); }
		if (S.StartsWith(TEXT("FinDoor"))) { return D.Class(TEXT("door")); }
		if (S.StartsWith(TEXT("FinSill"))) { return D.Class(TEXT("sill")); }
		if (S.StartsWith(TEXT("FinThresh"))) { return D.Class(TEXT("thresh")); }
		if (S.StartsWith(TEXT("FinMetal"))) { return D.Class(TEXT("metal")); }
		if (S.StartsWith(TEXT("FinGlass"))) { return D.Class(TEXT("glass")); }
		return D.Class(TEXT("trim"));
	}

	/** Puts the current look on one live thing. */
	void Wear(const FData& D, FLive& L, float FloorZ)
	{
		UStaticMeshComponent* C = L.C.Get();
		if (!C) { return; }
		if (L.Kind == Panel || L.Kind == Painted)
		{
			// The panes of the outer walls are clear (v14.30): they were painted enamel and the yard behind them was never seen.
			if (L.Cls == D.Class(TEXT("glass")))
			{
				static UMaterialInterface* Clear = [] { UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FoodV2/M_FoodV2_Glass.M_FoodV2_Glass"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (G) { G->AddToRoot(); } return G; }();   // rooted: the static outlives the map
				const FAntLabVariant* LV = AntLab::Get();
				const float Ym = LV ? (float)((C->Bounds.Origin.Y - LV->Origin.Y) / LV->M) : 100.f;
				if (C->ComponentHasTag(TEXT("LabClear")) || Ym < 0.35f || Ym > 6.6f) { C->SetVisibility(false); C->SetCastShadow(false); return; }
			}
			if (const FRef* R = RefFor(D, L.Room, L.Cls))
			{
				if (UMaterialInterface* M = MatFor(D, *R, FloorZ)) { C->SetMaterial(0, M); }
				TagLook(C, D.Looks[R->Look]);
			}
		}
		else if (L.Kind == Trim)
		{
			const UStaticMesh* Mesh = C->GetStaticMesh();
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				// The panes of the windows and the balcony doors are clear (v14.30): until then they were painted enamel and the yard was never seen.
				if (Slots[i].MaterialSlotName.ToString().StartsWith(TEXT("FinGlass")) && (Mesh->GetName().Contains(TEXT("Window")) || Mesh->GetName().Contains(TEXT("Balc"))))
				{
					static UMaterialInterface* Clear = [] { UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FoodV2/M_FoodV2_Glass.M_FoodV2_Glass"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (G) { G->AddToRoot(); } return G; }();   // rooted: the static outlives the map
					if (Clear) { C->SetMaterial(i, Clear); continue; }
				}
				const FRef* R = RefFor(D, L.Room, SlotClass(D, Slots[i].MaterialSlotName));
				if (!R) { continue; }
				if (UMaterialInterface* M = MatFor(D, *R, FloorZ)) { C->SetMaterial(i, M); }
				if (i == 0) { TagLook(C, D.Looks[R->Look]); }
			}
		}
	}

	/** The data, if the finish is on and fits the boxes of the active variant. */
	const FData* OnData()
	{
		const FData* D = Data();
		const FAntLabVariant* V = AntLab::Get();
		if (!D || !V || D->Sets <= 0 || AntLabFinish::FlatChoice() <= 0 || !Map4Look::Enabled() || !BaseMat(false)) { return nullptr; }
		if (D->CheckBoxes != V->Boxes.Num())
		{
			if (!GStaleLogged)
			{
				GStaleLogged = true;
				UE_LOG(LogTemp, Warning, TEXT("ANTLABFINISH the finish data was made for %d boxes, the variant has %d: run Tools/levellab/build_finish.py. The flat stays in grey boxes."), D->CheckBoxes, V->Boxes.Num());
			}
			return nullptr;
		}
		return D;
	}

	const FLive* PanelAt(const UPrimitiveComponent* Surface, const FVector& At)
	{
		if (!Surface || !Surface->ComponentHasTag(TEXT("AntLabHost"))) { return nullptr; }
		const UWorld* W = Surface->GetWorld();
		const FLive* Best = nullptr;
		double BestD = 1.e12;
		for (const FLive& L : GLive)
		{
			if (L.Kind != Panel || !L.Box.IsValid) { continue; }
			const UStaticMeshComponent* C = L.C.Get();
			if (!C || C->GetWorld() != W) { continue; }
			const double Dist = L.Box.ComputeSquaredDistanceToPoint(At);
			if (Dist < BestD) { BestD = Dist; Best = &L; }
		}
		return (Best && BestD < 30.0 * 30.0) ? Best : nullptr;
	}
}

namespace AntLabFinish
{

int32 NumSets()
{
	const FData* D = Data();
	return D ? D->Sets : 0;
}

int32 FlatChoice()
{
	if (GFlat < 0)
	{
		GFlat = 1;
		int32 N = 1;
		if (FParse::Value(FCommandLine::Get(), TEXT("AntLabFinish="), N)) { GFlat = FMath::Max(0, N); GFlatFixed = true; }
	}
	return GFlat;
}

void SetFlatChoice(int32 Set)
{
	GFlatFixed = true;   // a command or the command line chose: the seed leaves the sets alone
	GFlat = FMath::Max(0, Set);
}

void SetRoomChoice(const FString& RoomId, int32 Set)
{
	if (Set <= 0) { GRoomSets.Remove(RoomId); }
	else { GRoomSets.Add(RoomId, Set); }
}

void SetRoomChoices(const TMap<FString, int32>& Sets)
{
	GRoomSets.Reset();
	for (const TPair<FString, int32>& P : Sets) { SetRoomChoice(P.Key, P.Value); }
}

void ClearRoomChoices()
{
	GRoomSets.Reset();
}

int32 RoomChoice(const FString& RoomId)
{
	const int32* Own = GRoomSets.Find(RoomId);
	const int32 S = (Own && *Own > 0) ? *Own : FlatChoice();
	return FMath::Clamp(S, 1, FMath::Max(1, NumSets()));
}

bool On()
{
	return OnData() != nullptr;
}

void DressBox(const FAntLabBox& Box, UStaticMeshComponent* C)
{
	const FData* D = C ? OnData() : nullptr;
	const FAntLabVariant* V = AntLab::Get();
	if (!D || !V) { return; }
	const float FloorZ = (float)V->Origin.Z;
	const bool bKeep = D->Keep.ContainsByPredicate([&Box](const FString& K) { return Box.Id.StartsWith(K); });
	if (D->Struct.Contains(Box.Kind) && !bKeep && Box.R.IsNearlyZero())
	{
		// the structure: hidden, everything else of it as it was (collision, tags, its shadow, its part in the bounced light)
		C->SetVisibility(false);
		C->SetCastHiddenShadow(C->CastShadow);
		C->SetAffectIndirectLightingWhileHidden(true);
		C->ComponentTags.Remove(TEXT("LabCeiling"));   // ("lab ceiling 1" must not show the grey slab again: the ceiling's panels carry the tag)
		C->ComponentTags.Add(TEXT("AntLabHost"));
		const FBox B(Box.C - Box.S * 0.5, Box.C + Box.S * 0.5);
		GBuildHosts.Add({ C, B });
		FLive L; L.C = C; L.Kind = Host;
		GLive.Add(L);
		return;
	}
	if (Box.Kind == TEXT("decal") && Box.Id.StartsWith(TEXT("floor_")))
	{
		C->SetVisibility(false);        // the room's floor colour of the grey plan: the floor panels take its place
		FLive L; L.C = C; L.Kind = FloorDecal;
		GLive.Add(L);
		return;
	}
	int32 Room = INDEX_NONE, Cls = INDEX_NONE;
	if (Box.Kind == TEXT("shell_in"))
	{
		Room = D->Room(TEXT("*")); Cls = D->Class(TEXT("raw"));      // the inside of the shafts: bare concrete
	}
	for (const FPaintRule& R : D->Paint)
	{
		if (Box.Id.StartsWith(R.Prefix)) { Room = R.Room; Cls = R.Cls; break; }
	}
	if (Room != INDEX_NONE && Cls != INDEX_NONE)
	{
		FLive L; L.C = C; L.Kind = Painted; L.Room = (uint8)Room; L.Cls = (uint8)Cls; L.Orig = C->GetMaterial(0);
		Wear(*D, L, FloorZ);
		GLive.Add(L);
	}
}

void Build(AActor* Owner, USceneComponent* Root, bool bNoCeiling)
{
	const FData* D = OnData();
	const FAntLabVariant* V = AntLab::Get();
	TArray<FHost> Hosts = MoveTemp(GBuildHosts);
	GBuildHosts.Reset();
	GLive.RemoveAll([](const FLive& L) { return !L.C.IsValid(); });
	if (!D || !V || !Owner || !Root) { return; }
	const float FloorZ = (float)V->Origin.Z;
	const float M = V->M;
	const FVector Base = Owner->GetActorLocation();
	UStaticMesh* Plane = Map4Look::Shape(4);
	const float PlaneSize = Plane ? FMath::Max(1.f, (float)Plane->GetBoundingBox().GetSize().X) : 100.f;
	const int32 ClsCeiling = D->Class(TEXT("ceiling"));
	int32 Panels = 0, Skinned = 0, Trims = 0, Missing = 0;
	TSet<FString> MissingNames;
	if (Plane)
	{
		for (const FPanel& P : D->Panels)
		{
			FVector N = FVector::ZeroVector, U = FVector::ZeroVector;
			N[P.Axis] = P.bPos ? 1.0 : -1.0;
			U[P.Axis == 0 ? 1 : 0] = 1.0;                    // the data's first in-plane axis
			const FVector Wc = V->W(P.C);
			const FRotator Rot = FRotationMatrix::MakeFromZX(N, U).Rotator();
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
			C->SetMobility(EComponentMobility::Static);
			C->SetStaticMesh(Plane);
			C->SetupAttachment(Root);
			C->SetRelativeLocationAndRotation(Wc - Base, Rot);
			C->SetRelativeScale3D(FVector(P.S.X * M / PlaneSize, P.S.Y * M / PlaneSize, 1.0));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);      // the box behind it is what the game touches
			C->SetGenerateOverlapEvents(false);
			C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(false);                                     // (the hidden box casts it)
			C->ComponentTags.Add(TEXT("AntLab"));
			C->ComponentTags.Add(TEXT("AntLabFinish"));
			C->ComponentTags.Add(TEXT("AntLabSkin"));
			if (P.Cls == ClsCeiling)
			{
				C->ComponentTags.Add(TEXT("LabCeiling"));
				if (bNoCeiling) { C->SetVisibility(false); }
			}
			FLive L; L.C = C; L.Kind = Panel; L.Room = P.Room; L.Cls = P.Cls;
			FVector Half = FVector::ZeroVector;
			const int32 A0 = P.Axis == 0 ? 1 : 0, A1 = P.Axis == 2 ? 1 : 2;
			Half[A0] = P.S.X * M * 0.5; Half[A1] = P.S.Y * M * 0.5; Half[P.Axis] = 2.0;
			L.Box = FBox(Wc - Half, Wc + Half);
			Wear(*D, L, FloorZ);
			C->RegisterComponent();
			Owner->AddInstanceComponent(C);
			GLive.Add(L);
			++Panels;
			// the box whose face this is: what lands on it shows on the panel
			const FVector In = Wc - N * 3.0;
			for (const FHost& H : Hosts)
			{
				if (H.C.IsValid() && H.Box.ExpandBy(1.0).IsInside(In))
				{
					AntState::AddSkin(H.C.Get(), C);
					++Skinned;
					break;
				}
			}
		}
	}
	for (const FTrim& T : D->Trims)
	{
		UStaticMesh* Mesh = Map4Look::Prop(*T.Mesh);
		if (!Mesh)
		{
			++Missing;
			MissingNames.Add(T.Mesh);
			continue;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(Root);
		C->SetRelativeLocationAndRotation(V->W(T.At) - Base, FRotator(0.f, T.Yaw, 0.f));
		C->SetRelativeScale3D(T.Scale);
		// A frame's (door, arch, balcony, loggia, window) simple collision is one hull over the whole opening: it shut the doorway.
		// The wall boxes round the opening are what the game touches there; a threshold is a bar on the floor nobody should trip on.
		// (v14.35) ...so since v14.24 they had no collision at all and the ants walked through door jambs ("transparent" frames). Now such a
		// piece collides by its own triangles: the opening stays open, the jambs, the sashes and the threshold are there to touch and climb.
		const bool bExact = T.bSolid && (T.Mesh.Contains(TEXT("Frame")) || T.Mesh.Contains(TEXT("Window")) || T.Mesh.Contains(TEXT("Threshold")));
		if (bExact)
		{
			if (UBodySetup* BS = Mesh->GetBodySetup()) { BS->CollisionTraceFlag = CTF_UseComplexAsSimple; }
		}
		const bool bSolid = T.bSolid;
		if (bSolid) { C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); }
		else { C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false); }
		C->SetCanEverAffectNavigation(false);
		C->ComponentTags.Add(TEXT("AntLabFinish"));
		C->ComponentTags.Add(TEXT("AntLabTrim"));
		FLive L; L.C = C; L.Kind = Trim; L.Room = T.Room; L.bSolid = bSolid;
		Wear(*D, L, FloorZ);
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		GLive.Add(L);
		++Trims;
	}
	FString Rooms;
	for (const FString& R : D->Rooms) { Rooms += FString::Printf(TEXT(" %s=%d"), *R, RoomChoice(R)); }
	UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH built variant %s, set %d of %d (%s): %d panels (%d on their boxes), %d structural boxes hidden, %d joinery pieces%s;%s"),
		*V->Id, FlatChoice(), D->Sets, Owner->GetNetMode() == NM_Client ? TEXT("client") : TEXT("server/standalone"), Panels, Skinned, Hosts.Num(), Trims,
		Missing ? *FString::Printf(TEXT(", %d MISSING (%s)"), Missing, *FString::Join(MissingNames.Array(), TEXT(", "))) : TEXT(""), *Rooms);
}

void Refresh(UWorld* World)
{
	const FData* D = Data();
	const FAntLabVariant* V = AntLab::Get();
	if (!D || !V) { return; }
	const bool bOn = OnData() != nullptr;
	const float FloorZ = (float)V->Origin.Z;
	int32 N = 0;
	for (FLive& L : GLive)
	{
		UStaticMeshComponent* C = L.C.Get();
		if (!C || (World && C->GetWorld() != World)) { continue; }
		++N;
		switch (L.Kind)
		{
		case Host: case FloorDecal:
			C->SetVisibility(!bOn);
			break;
		case Panel:
			C->SetVisibility(bOn);
			if (bOn) { Wear(*D, L, FloorZ); }
			break;
		case Trim:
			C->SetVisibility(bOn);
			if (L.bSolid) { C->SetCollisionEnabled(bOn ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision); }
			if (bOn) { Wear(*D, L, FloorZ); }
			break;
		case Painted:
			if (bOn) { Wear(*D, L, FloorZ); }
			else if (L.Orig.IsValid()) { C->SetMaterial(0, L.Orig.Get()); }
			break;
		}
	}
	FString Rooms;
	for (const FString& R : D->Rooms) { Rooms += FString::Printf(TEXT(" %s=%d"), *R, RoomChoice(R)); }
	UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH refreshed %d things: %s, flat set %d;%s"), N, bOn ? TEXT("on") : TEXT("off (grey boxes)"), FlatChoice(), *Rooms);
}

bool MatAt(const UPrimitiveComponent* Surface, const FVector& At, FString& OutMatId)
{
	const FData* D = Data();
	const FLive* L = D ? PanelAt(Surface, At) : nullptr;
	const FRef* R = L ? RefFor(*D, L->Room, L->Cls) : nullptr;
	if (!R) { return false; }
	OutMatId = D->Looks[R->Look].Mat;
	return !OutMatId.IsEmpty();
}

bool StepAt(const UPrimitiveComponent* Surface, const FVector& At, FName& OutTag)
{
	const FData* D = Data();
	const FLive* L = D ? PanelAt(Surface, At) : nullptr;
	const FRef* R = L ? RefFor(*D, L->Room, L->Cls) : nullptr;
	if (!R) { return false; }
	const FString& S = D->Looks[R->Look].Step;
	OutTag = S.IsEmpty() ? NAME_None : FName(*S);
	return true;
}

bool DevCommand(AAntKitchenGameMode* GM, const TArray<FString>& A)
{
	// A: "lab", "finish", ...
	UWorld* W = GM ? GM->GetWorld() : nullptr;
	const FData* D = Data();
	const FString Sub = A.IsValidIndex(2) ? A[2].ToLower() : TEXT("info");
	if (!D)
	{
		UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH no finish data (no lab flat, or the variant has none)"));
		return true;
	}
	if (Sub == TEXT("room") && A.IsValidIndex(4))
	{
		if (D->Room(A[3]) == INDEX_NONE) { UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH no room «%s» (rooms: %s)"), *A[3], *FString::Join(D->Rooms, TEXT(" "))); return true; }
		SetRoomChoice(A[3], FCString::Atoi(*A[4]));
		Refresh(W);
	}
	else if (Sub.IsNumeric())
	{
		SetFlatChoice(FCString::Atoi(*Sub));
		ClearRoomChoices();
		Refresh(W);
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH variant %s: %s, flat set %d of %d. Commands: lab finish <0..%d> | lab finish room <id> <1..%d> | lab finish info"),
			*D->Id, On() ? TEXT("on") : TEXT("off"), FlatChoice(), D->Sets, D->Sets, D->Sets);
		for (int32 r = 0; r < D->Rooms.Num(); ++r)
		{
			FString Line;
			for (int32 c = 0; c < D->Classes.Num(); ++c)
			{
				bool bUsed = false;
				for (const FPanel& P : D->Panels) { if (P.Room == r && P.Cls == c) { bUsed = true; break; } }
				const FRef* R = bUsed ? RefFor(*D, r, c) : nullptr;
				if (R) { Line += FString::Printf(TEXT(" %s=%s[%s]"), *D->Classes[c], *D->Looks[R->Look].Name, *D->Looks[R->Look].Mat); }
			}
			UE_LOG(LogTemp, Display, TEXT("ANTLABFINISH   %s: set %d:%s"), *D->Rooms[r], RoomChoice(D->Rooms[r]), *Line);
		}
	}
	return true;
}

void ApplySeed(UWorld* World, int32 Seed)
{
	FlatChoice();   // (reads the command line once)
	const FData* D = Data();
	if (!D || GFlatFixed || Seed < 0 || D->Sets < 2) { return; }
	TMap<FString, int32> Sets;
	for (const FString& R : D->Rooms)
	{
		const uint32 H = HashCombineFast(GetTypeHash(R), (uint32)Seed * 2654435761u);
		Sets.Add(R, 1 + (int32)(H % (uint32)D->Sets));
	}
	SetRoomChoices(Sets);
	Refresh(World);
}

}   // namespace AntLabFinish
