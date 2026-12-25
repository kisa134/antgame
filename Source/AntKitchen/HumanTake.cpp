// v15.10: taking things. [Q] is the left hand, [E] the right one: what the crosshair is on goes into that hand and stays there.
// The same key again: a tap puts it down where he looks, held it is thrown. Doors, taps, knobs and switches are used with either.
#include "HumanCharacter.h"
#include "AntAudio.h"
#include "AntPlayerController.h"
#include "AntWeapon.h"
#include "AntWreck.h"
#include "AntCharacter.h"
#include "HumanGore.h"
#include "KitchenGadgets.h"
#include "KitchenInteractables.h"
#include "KitchenLoot.h"
#include "KitchenMover.h"
#include "KitchenArt.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	AKitchenInteractable* GadgetAt(UWorld* W, const FVector& P, float& BestD)
	{
		AKitchenInteractable* Best = nullptr;
		for (TActorIterator<AKitchenInteractable> It(W); It; ++It)
		{
			AKitchenInteractable* I = *It;
			const bool bMine = I->IsA<AKitchenMover>() || I->IsA<AKitchenDoor>() || I->IsA<AKitchenKnob>() || I->IsA<AKitchenFaucet>() || I->IsA<AKitchenSwitch>();
			if (!bMine || I->IsHidden()) { continue; }
			float D;
			if (I->WreckPart) { D = FMath::Sqrt((float)I->WreckPart->Bounds.GetBox().ComputeSquaredDistanceToPoint(P)); }
			else { D = I->DistanceTo(P); }
			if (I->IsA<AKitchenMover>() || I->IsA<AKitchenDoor>()) { D += 25.f; }   // a knob on a door is a knob
			if (D < BestD) { BestD = D; Best = I; }
		}
		return Best;
	}

	/** What a piece of the house is called, from its model's name. */
	FString PieceName(int32 Inst)
	{
		const TConstArrayView<FKitchenArtInst> All = KitchenArt::Instances();
		if (!All.IsValidIndex(Inst)) { return FString(); }
		const FString N = All[Inst].Name;
		struct FW { const TCHAR* K; const TCHAR* R; };
		static const FW T[] = {
			{ TEXT("Elephant"), TEXT("Фарфоровый слоник") }, { TEXT("Suitcase"), TEXT("Чемодан") }, { TEXT("OnionString"), TEXT("Связка лука") }, { TEXT("BagOfBags"), TEXT("Пакет с пакетами") }, { TEXT("LampShade"), TEXT("Абажур") },
			{ TEXT("HP_Iron"), TEXT("Утюг") }, { TEXT("LaundryTowel"), TEXT("Полотенце") }, { TEXT("LaundryFloral"), TEXT("Халат") }, { TEXT("LaundryLinen"), TEXT("Наволочка") }, { TEXT("AlarmClock"), TEXT("Будильник") },
			{ TEXT("CoffeeTable"), TEXT("Столик") }, { TEXT("Table"), TEXT("Стол") }, { TEXT("Stool"), TEXT("Табурет") }, { TEXT("Armchair"), TEXT("Кресло") }, { TEXT("Chair"), TEXT("Стул") },
			{ TEXT("Plate"), TEXT("Тарелка") }, { TEXT("Bowl"), TEXT("Миска") }, { TEXT("Mug"), TEXT("Кружка") }, { TEXT("Cup"), TEXT("Чашка") }, { TEXT("Glass"), TEXT("Стакан") }, { TEXT("Bottle"), TEXT("Бутылка") },
			{ TEXT("Jar"), TEXT("Банка") }, { TEXT("Can"), TEXT("Банка") }, { TEXT("Kettle"), TEXT("Чайник") }, { TEXT("Teapot"), TEXT("Заварник") }, { TEXT("Pan"), TEXT("Сковорода") }, { TEXT("Pot"), TEXT("Кастрюля") },
			{ TEXT("Remote"), TEXT("Пульт") }, { TEXT("Book"), TEXT("Книга") }, { TEXT("Magazine"), TEXT("Журнал") }, { TEXT("Newspaper"), TEXT("Газета") }, { TEXT("Cushion"), TEXT("Подушка") }, { TEXT("Pillow"), TEXT("Подушка") },
			{ TEXT("Vase"), TEXT("Ваза") }, { TEXT("Lamp"), TEXT("Лампа") }, { TEXT("Clock"), TEXT("Часы") }, { TEXT("Plant"), TEXT("Цветок") }, { TEXT("Frame"), TEXT("Фотография") }, { TEXT("Pic"), TEXT("Картина") }, { TEXT("Photo"), TEXT("Фотография") },
			{ TEXT("Toaster"), TEXT("Тостер") }, { TEXT("Microwave"), TEXT("Микроволновка") }, { TEXT("Basket"), TEXT("Корзина") }, { TEXT("Box"), TEXT("Коробка") }, { TEXT("Bucket"), TEXT("Ведро") }, { TEXT("Bin"), TEXT("Ведро") },
			{ TEXT("Slipper"), TEXT("Тапок") }, { TEXT("Shoe"), TEXT("Ботинок") }, { TEXT("Boot"), TEXT("Ботинок") }, { TEXT("Towel"), TEXT("Полотенце") }, { TEXT("Blanket"), TEXT("Плед") }, { TEXT("Phone"), TEXT("Телефон") },
			{ TEXT("Radio"), TEXT("Радио") }, { TEXT("TV"), TEXT("Телевизор") }, { TEXT("Truck"), TEXT("Машинка") }, { TEXT("Train"), TEXT("Паровоз") }, { TEXT("Bear"), TEXT("Мишка") }, { TEXT("Ball"), TEXT("Мяч") }, { TEXT("Yarn"), TEXT("Клубок") },
			{ TEXT("Board"), TEXT("Доска") }, { TEXT("Rack"), TEXT("Полка") }, { TEXT("Shelf"), TEXT("Полка") }, { TEXT("Iron"), TEXT("Утюг") }, { TEXT("Soap"), TEXT("Мыло") }, { TEXT("Brush"), TEXT("Щётка") } };
		for (const FW& W : T) { if (N.Contains(W.K, ESearchCase::CaseSensitive)) { return W.R; } }
		return FString();
	}

	AHumanWeapon* WeaponAt(UWorld* W, const FVector& P, float& BestD)
	{
		AHumanWeapon* Best = nullptr;
		for (TActorIterator<AHumanWeapon> It(W); It; ++It)
		{
			if (It->Holder || It->bStashed || It->bFlying) { continue; }
			const float D = It->DistanceTo(P);
			if (D < BestD) { BestD = D; Best = *It; }
		}
		return Best;
	}
}

bool AHumanCharacter::HandFull(int32 Side) const { return ((HandBits >> (Side + 2)) & 1) || AntWeapons::InHand(this, Side) != nullptr; }

/** The owning machine: what the crosshair is on, for the frame around it and the two keys. */
void AHumanCharacter::TickFocus()
{
	const float RT = GetWorld()->GetRealTimeSeconds();
	if (RT < NextFocus) { return; }
	NextFocus = RT + 0.07f;
	Focus = FTakeFocus();
	FVector P, D;
	if (IsDown() || bKnockedOut || !AimPoint(P, D)) { return; }
	const FVector Chest = GetActorLocation() + FVector(0.f, 0.f, 500.f);
	// v15.12: he need not aim exactly: what is nearest to the crosshair within his reach is what he means
	auto Magnet = [&](float Reach) -> bool
	{
		FVector Cam; FRotator CamR;
		Controller->GetPlayerViewPoint(Cam, CamR);
		float Best = 0.17f;   // rad: about 10 degrees
		FVector To = FVector::ZeroVector;
		AActor* Pick = nullptr;
		auto Try = [&](AActor* A, const FBoxSphereBounds& Bo)
		{
			const FVector C = Bo.Origin;
			const float Dc = (float)FVector::Dist(C, Cam);
			if (Dc < 50.f || FVector::Dist2D(C, Chest) > Reach || FMath::Abs(C.Z - Chest.Z) > 2600.f) { return; }
			float Sc = FMath::Acos(FMath::Clamp((float)FVector::DotProduct((C - Cam) / Dc, D), -1.f, 1.f)) - FMath::Atan(FMath::Min(420.f, (float)Bo.SphereRadius) * 0.6f / Dc);
			if (A == LastFocus.Get()) { Sc -= 0.03f; }   // what was framed stays framed
			if (Sc >= Best) { return; }
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanMagnet), false, this);
			Q.AddIgnoredActor(A);
			if (GetWorld()->LineTraceSingleByChannel(H, Cam, C + FVector(0.f, 0.f, 20.f), ECC_Visibility, Q) && FVector::Dist(H.ImpactPoint, C) > 260.f) { return; }
			Best = Sc; To = C; Pick = A;
		};
		TArray<FOverlapResult> Hits;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanReach), false, this);
		FCollisionObjectQueryParams OQ; OQ.AddObjectTypesToQuery(ECC_PhysicsBody); OQ.AddObjectTypesToQuery(ECC_WorldDynamic); OQ.AddObjectTypesToQuery(ECC_WorldStatic);
		GetWorld()->OverlapMultiByObjectType(Hits, Chest + D * Reach * 0.45f, FQuat::Identity, OQ, FCollisionShape::MakeSphere(Reach * 0.85f), Q);
		for (const FOverlapResult& O : Hits)
		{
			AActor* A = O.GetActor();
			UPrimitiveComponent* C = O.GetComponent();
			if (!A || !C || A == Grips[0].A.Get() || A == Grips[1].A.Get()) { continue; }
			if (const AKitchenLoot* L = Cast<AKitchenLoot>(A)) { if (!L->bHeld && !L->bIsGear) { Try(A, C->Bounds); } }
			else if (A->IsA<AKitchenProp>()) { Try(A, C->Bounds); }
			else if (const AAntWreckBody* Bd = Cast<AAntWreckBody>(A)) { if (!Bd->IsBroken() && !Bd->bFixed && Bd->Mass < 7.f) { Try(A, C->Bounds); } }
			else if (C->Bounds.SphereRadius < 900.f)
			{
				// the crockery, the books, the remote: pieces of the house until somebody takes them
				const int32 Inst = AntWreck::PieceOfComponent(GetWorld(), C);
				const AntWreck::FPiece* Pc = Inst >= 0 ? AntWreck::PieceOf(GetWorld(), Inst) : nullptr;
				if (Pc && !Pc->bFixed && Pc->Carcass < 0 && Pc->Mass < 7.f) { Try(A, C->Bounds); }
			}
		}
		for (TActorIterator<AHumanWeapon> It(GetWorld()); It; ++It) { if (!It->Holder && !It->bStashed && !It->bFlying) { FVector Bo, Be; It->GetActorBounds(false, Bo, Be); Try(*It, FBoxSphereBounds(Bo, Be, Be.Size())); } }
		if (!Pick) { return false; }
		P = To;
		return true;
	};
	{
		// straight on something: that; else the nearest to it
		float G0 = 130.f, W0 = 200.f; FGrip B0;
		const bool bFar = FVector::Dist2D(P, Chest) > TakeReach;
		const bool bOn = !bFar && (GadgetAt(GetWorld(), P, G0) || WeaponAt(GetWorld(), P, W0) || FindThing(P, 90.f, 0, true, B0) < 1.e8f);
		// on a table with a bowl by the crosshair he means the bowl
		const AntWreck::FPiece* P0 = bOn && B0.Inst >= 0 ? AntWreck::PieceOf(GetWorld(), B0.Inst) : nullptr;
		const AAntWreckBody* W1 = bOn ? Cast<AAntWreckBody>(B0.A.Get()) : nullptr;
		if ((P0 && P0->Mass > 7.f) || (W1 && W1->Mass > 7.f)) { Magnet(TakeReach); }
		if (!bOn && !Magnet(TakeReach))
		{
			LastFocus = nullptr;
			if (!bFar) { return; }
			// too far: he sees what it is, and that he has to come nearer
			FGrip Bf;
			if (Magnet(TakeReach * 2.2f) && FindThing(P, 190.f, 0, true, Bf) < 1.e8f)
			{
				Focus.Kind = FTakeFocus::Far; Focus.A = Bf.A; Focus.At = P;
				if (const AKitchenLoot* L = Cast<AKitchenLoot>(Bf.A.Get())) { Focus.Name = L->LootName; }
				else if (const AKitchenProp* Pr = Cast<AKitchenProp>(Bf.A.Get())) { Focus.Name = Pr->PropName; }
				else if (const AAntWreckBody* Bw2 = Cast<AAntWreckBody>(Bf.A.Get())) { Focus.Name = PieceName(Bw2->Inst); }
				else if (Bf.Inst >= 0) { Focus.Name = PieceName(Bf.Inst); }
				if (Focus.Name.IsEmpty()) { Focus = FTakeFocus(); }
			}
			return;
		}
	}
	float Gd = 130.f, Wd = 300.f;
	AKitchenInteractable* G = GadgetAt(GetWorld(), P, Gd);
	AHumanWeapon* Wp = WeaponAt(GetWorld(), P, Wd);
	FGrip B;
	const float Td = FindThing(P, 190.f, 0, true, B);
	const float Bw = Wp ? Wd * 0.6f : 1.e9f;
	if (Td > 1.e8f && !G && !Wp) { return; }
	Focus.At = P;
	if (G && Gd < Td + 40.f && Gd < Bw)
	{
		Focus.Kind = FTakeFocus::Use; Focus.A = G;
		Focus.Name = G->IsA<AKitchenFaucet>() ? (CastChecked<AKitchenFaucet>(G)->bOn ? TEXT("Закрыть воду") : TEXT("Открыть воду")) : G->GetPrompt(nullptr);
		if (Focus.Name.IsEmpty()) { Focus = FTakeFocus(); return; }
		if (G->WreckPart) { Focus.BO = G->WreckPart->Bounds.Origin; Focus.BE = G->WreckPart->Bounds.BoxExtent; } else { G->GetActorBounds(true, Focus.BO, Focus.BE); }
		return;
	}
	if (Wp && Bw <= Td)
	{
		LastFocus = Wp;
		Focus.Kind = FTakeFocus::Take; Focus.A = Wp; Focus.Name = Wp->D().Name; Focus.Kg = Wp->D().Kg;
		Wp->GetActorBounds(false, Focus.BO, Focus.BE);
		return;
	}
	Focus.Kind = FTakeFocus::Take; Focus.A = B.A; LastFocus = B.A;
	if (B.C.IsValid()) { Focus.BO = B.C->Bounds.Origin; Focus.BE = B.C->Bounds.BoxExtent; }
	const AActor* A = B.A.Get();
	if (const AKitchenLoot* L = Cast<AKitchenLoot>(A)) { Focus.Name = L->LootName; Focus.Kg = GripKg(A); }
	else if (const AKitchenProp* Pr = Cast<AKitchenProp>(A)) { Focus.Name = Pr->PropName; Focus.Kg = GripKg(A); }
	else if (const AHumanCharacter* H = Cast<AHumanCharacter>(A)) { Focus.Name = H->Fig == HumanFig::Grandma ? TEXT("Бабушка") : TEXT("Человек"); Focus.Kg = 60.f; }
	else if (Cast<AAntCharacter>(A)) { Focus.Name = TEXT("Муравей"); }
	else if (const AAntWreckBody* Bd = Cast<AAntWreckBody>(A)) { Focus.Kg = Bd->Mass; Focus.Name = PieceName(Bd->Inst); }
	else if (const AntWreck::FPiece* Pc = B.Inst >= 0 ? AntWreck::PieceOf(GetWorld(), B.Inst) : nullptr) { Focus.Kg = Pc->Mass; Focus.Name = PieceName(B.Inst); }
}

void AHumanCharacter::TakePressed(int32 Side)
{
	const float RT = GetWorld()->GetRealTimeSeconds();
	TakeDownAt[Side] = RT;
	bTakeDone[Side] = false;
	if (HandFull(Side)) { return; }   // on release: down or away
	bTakeDone[Side] = true;
	NextFocus = 0.f;
	TickFocus();
	UE_LOG(LogTemp, Display, TEXT("ANTTAKE key %d: focus %d %s"), Side, (int32)Focus.Kind, *Focus.Name);
	static const bool bDbg = FParse::Param(FCommandLine::Get(), TEXT("AntTakeLog"));
	if (bDbg && Controller)
	{
		FVector Cam; FRotator CamR; Controller->GetPlayerViewPoint(Cam, CamR);
		const FVector D = CamR.Vector(), Chest = GetActorLocation() + FVector(0.f, 0.f, 500.f);
		TArray<FOverlapResult> Hits; FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanReachDbg), false, this);
		FCollisionObjectQueryParams OQ(FCollisionObjectQueryParams::AllObjects);
		GetWorld()->OverlapMultiByObjectType(Hits, Chest + D * 900.f, FQuat::Identity, OQ, FCollisionShape::MakeSphere(TakeReach), Q);
		FVector P, Dd; AimPoint(P, Dd);
		UE_LOG(LogTemp, Display, TEXT("ANTTAKE aim %s, %.0f from him, %d around"), *P.ToCompactString(), FVector::Dist2D(P, Chest), Hits.Num());
		for (const FOverlapResult& O : Hits)
		{
			const UPrimitiveComponent* C = O.GetComponent(); if (!C || C->Bounds.SphereRadius > 700.f) { continue; }
			const FVector To = C->Bounds.Origin - Cam;
			const float An = FMath::Acos((float)FVector::DotProduct(To.GetSafeNormal(), D));
			if (An > 0.25f) { continue; }
			const int32 Inst = AntWreck::PieceOfComponent(GetWorld(), C);
			const AntWreck::FPiece* Pc = Inst >= 0 ? AntWreck::PieceOf(GetWorld(), Inst) : nullptr;
			UE_LOG(LogTemp, Display, TEXT("ANTTAKE  %.2f rad %s.%s r %.0f type %d inst %d fixed %d carcass %d mass %.1f, %.0f away"), An, *GetNameSafe(O.GetActor()), *C->GetName(), C->Bounds.SphereRadius, (int32)C->GetCollisionObjectType(), Inst, Pc ? Pc->bFixed : -1, Pc ? Pc->Carcass : -9, Pc ? Pc->Mass : -1.f, FVector::Dist2D(C->Bounds.Origin, Chest));
		}
	}
	if (Focus.Kind == FTakeFocus::Take || Focus.Kind == FTakeFocus::Use) { ServerTake((uint8)Side, Focus.At, Focus.Kind == FTakeFocus::Use); }
}

void AHumanCharacter::TakeReleased(int32 Side)
{
	const float Held0 = TakeDownAt[Side] >= 0.f ? GetWorld()->GetRealTimeSeconds() - TakeDownAt[Side] : 0.f;
	TakeDownAt[Side] = -1.f;
	if (bTakeDone[Side] || !HandFull(Side)) { return; }
	FVector P, D;
	if (!AimPoint(P, D)) { return; }
	if (Held0 < 0.22f)
	{
		NextFocus = 0.f;
		TickFocus();
		if (Focus.Kind == FTakeFocus::Use) { ServerTake((uint8)Side, Focus.At, true); return; }   // a door opens with the hands full too
		ServerPut((uint8)Side, 0.f, P, D);
	}
	else { ServerPut((uint8)Side, FMath::Clamp((Held0 - 0.22f) / 0.55f, 0.2f, 1.f), P, D); }
}

void AHumanCharacter::ServerTake_Implementation(uint8 InSide, FVector_NetQuantize At, bool bUse)
{
	const int32 Side = InSide & 1;
	const FVector P = At;
	if (Fig != HumanFig::Dad || IsDown() || bKnockedOut || bStunned || bManDead || !HasArm(Side) || FVector::Dist2D(P, GetActorLocation()) > TakeReach + 300.f) { return; }
	UWorld* W = GetWorld();
	if (bUse)
	{
		float D = 160.f;
		AKitchenInteractable* G = GadgetAt(W, P, D);
		if (!G) { return; }
		if (AKitchenFaucet* F = Cast<AKitchenFaucet>(G)) { F->SetWater(!F->bOn, F->bHot); }
		else if (AKitchenSwitch* S = Cast<AKitchenSwitch>(G)) { S->SetLights(!S->bLightsOn); }
		else { G->Interact(nullptr); }
		PunchAt[Side] = W->GetTimeSeconds() - 0.1f; PunchTo[Side] = P;   // the hand goes there
		AntAudio::Everyone(this, EAntSfx::GripHand, P, 0.7f);
		UE_LOG(LogTemp, Display, TEXT("ANTTAKE %s uses %s"), Side ? TEXT("right") : TEXT("left"), *G->GetName());
		return;
	}
	float Wd = 340.f;
	AHumanWeapon* Wp = WeaponAt(W, P, Wd);
	FGrip B;
	const float Td = FindThing(P, 210.f, Side, true, B);
	if (Side == 1)
	{
		// the newspaper and the spray go away: the hand is his
		if (Tool == 2) { SetSpraying(false); }
		bCharging = false;
	}
	if (Wp && Wd * 0.6f <= Td)
	{
		if (Side == 1) { Tool = 1; }
		Wp->PickUp(this, (uint8)Side);
		AntAudio::Everyone(this, EAntSfx::GripHand, P, 0.9f);
		Feel(EHumanFeel::Grip, 0.6f, P, FVector::UpVector);
		return;
	}
	if (Td > 1.e8f) { return; }
	if (Side == 1) { Tool = 0; }
	if (!GripThing(Side, B)) { return; }
	FGrip& G = Grips[Side];
	G.bTaken = true;
	HoldBits |= 1 << Side;
	HandBits |= (1 << Side) | (4 << Side);
	const FVector Sh = Segs[Side == 0 ? HumanSeg::UpperArmL : HumanSeg::UpperArmR]->GetComponentLocation();
	const FVector Goal = CarryGoal(Side, Sh);
	(Side == 0 ? HandGoalL : HandGoalR) = Goal;
	if (UPrimitiveComponent* C = G.C.Get(); C && (G.Type == FGrip::Phys || G.Type == FGrip::Wreck))
	{
		G.Resp = C->GetCollisionResponseToChannels();
		G.GhostUntil = W->GetTimeSeconds() + 0.5f;
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetEnableGravity(true);
		if (C->Bounds.SphereRadius < 420.f) { G.Local = C->GetComponentTransform().InverseTransformPosition(C->Bounds.Origin); }   // small: by its middle
		G.Half = FMath::Min(520.f, (float)C->Bounds.SphereRadius);
	}
	if (AActor* A = G.A.Get()) { GetCapsuleComponent()->IgnoreActorWhenMoving(A, true); }   // what he carries does not stop him
	ForceNetUpdate();
}

void AHumanCharacter::ServerPut_Implementation(uint8 InSide, float Throw, FVector_NetQuantize At, FVector_NetQuantizeNormal Dir)
{
	const int32 Side = InSide & 1;
	const FVector D = (FVector(Dir) + FVector(0.f, 0.f, 0.10f)).GetSafeNormal();
	const FVector P = At;
	const bool bNear = FVector::Dist2D(P, GetActorLocation()) < TakeReach;
	if (AHumanWeapon* Wp = AntWeapons::InHand(this, Side))
	{
		if (Throw > 0.f)
		{
			const FVector From = HandNow(Side) + D * 250.f;
			float Sp = 0.f, Gr = 0.f;
			ThrowOf(Side, Throw, Sp, Gr);
			Wp->Launch(this, From, ThrowSolve(From, P, Sp, Gr));
			PunchAt[Side] = GetWorld()->GetTimeSeconds(); PunchTo[Side] = From + D * 900.f;
			AntAudio::Everyone(this, EAntSfx::BatWhoosh, From, 1.2f);
			Feel(EHumanFeel::Throw, 0.6f + 0.6f * Throw, From, D);
		}
		else { Wp->LayDown(bNear ? P + FVector(0.f, 0.f, 40.f) : HandNow(Side) + GetActorForwardVector() * 300.f, (float)GetActorRotation().Yaw + 70.f); }
		if (Side == 1) { Tool = 0; }
		return;
	}
	FGrip& G = Grips[Side];
	if (G.Type == FGrip::None) { HoldBits &= ~(uint8)(1 << Side); return; }
	if (Throw > 0.f)
	{
		AntAudio::Everyone(this, EAntSfx::BatWhoosh, HandNow(Side), 1.1f);
		float Sp = 0.f, Gr = 0.f;
		if (ThrowOf(Side, Throw, Sp, Gr) && G.C.IsValid()) { FlingVel = ThrowSolve(G.C->Bounds.Origin, P, Sp, Gr); }
		PunchAt[Side] = GetWorld()->GetTimeSeconds(); PunchTo[Side] = HandNow(Side) + D * 900.f;   // the arm goes after it
		ReleaseGrip(Side, D * FMath::Lerp(0.45f, 1.f, Throw));
		FlingVel = FVector::ZeroVector;
		return;
	}
	UPrimitiveComponent* C = G.C.Get();
	AActor* A = G.A.Get();
	const uint8 Type = G.Type;
	ReleaseGrip(Side, FVector::ZeroVector);
	if (C && A && bNear && (Type == FGrip::Phys || Type == FGrip::Wreck) && C->IsSimulatingPhysics())
	{
		// where he looks, standing on it
		const FVector Off = C->GetComponentLocation() - C->Bounds.Origin;
		C->SetWorldLocation(P + FVector(0.f, 0.f, C->Bounds.BoxExtent.Z + 12.f) + Off, false, nullptr, ETeleportType::ResetPhysics);
		C->SetPhysicsLinearVelocity(FVector::ZeroVector);
		C->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		AntAudio::Everyone(this, EAntSfx::SoftThud, P, 0.4f);
	}
}

/** How fast this hand throws what it holds at K (0..1), and how that falls. */
bool AHumanCharacter::ThrowOf(int32 Side, float K, float& Speed, float& Grav) const
{
	if (AntWeapons::InHand(const_cast<AHumanCharacter*>(this), Side))
	{
		Speed = FMath::Lerp(3200.f, 7200.f, K) * FMath::Sqrt(FMath::Max(0.25f, StrengthK)); Grav = AntWreck::Gravity * 0.6f;
		return true;
	}
	const FGrip& G = Grips[Side];
	if (G.Type != FGrip::Phys && G.Type != FGrip::Wreck) { return false; }
	const float Kg = GripKg(G.A.Get());
	Speed = FMath::Lerp(2600.f, 8200.f, K) * FMath::Clamp(14.f / FMath::Max(1.f, Kg), 0.22f, 1.f) * StrengthK;
	const AKitchenLoot* L = Cast<AKitchenLoot>(G.A.Get());
	Grav = G.Type == FGrip::Wreck ? AntWreck::Gravity : (L && L->Part > 0) ? 6000.f - (float)GetWorld()->GetGravityZ() : FMath::Max(AntWreck::Gravity * 0.7f, -(float)GetWorld()->GetGravityZ());
	return true;
}

/** The low arc from From to To at this speed; out of range: as far as it goes. */
FVector AHumanCharacter::ThrowSolve(const FVector& From, const FVector& To, float Speed, float Grav)
{
	const FVector Off = To - From;
	const FVector Fl2 = Off.GetSafeNormal2D();
	const float X = FMath::Max(60.f, (float)Off.Size2D()), Y = (float)Off.Z, V2 = Speed * Speed;
	const float Dc = V2 * V2 - Grav * (Grav * X * X + 2.f * Y * V2);
	const float Tn = Dc > 0.f ? (V2 - FMath::Sqrt(Dc)) / (Grav * X) : FMath::Max(1.f, V2 / (Grav * X));
	const float Th = FMath::Atan(Tn);
	return Fl2 * Speed * FMath::Cos(Th) + FVector(0.f, 0.f, Speed * FMath::Sin(Th));
}

/** At his side, a little ahead: where a hand carries what it holds. */
FVector AHumanCharacter::CarryGoal(int32 Side, const FVector& Shoulder) const
{
	const FRotator R(0.f, (bFirstPerson && Controller) ? (float)Controller->GetControlRotation().Yaw : (float)GetActorRotation().Yaw, 0.f);
	const float Half = Grips[Side].Half;
	return Shoulder + R.RotateVector(FVector(430.f + Half * 0.75f, (Side == 0 ? -1.f : 1.f) * (60.f + Half * 0.3f), bFirstPerson ? -430.f : -560.f));
}
