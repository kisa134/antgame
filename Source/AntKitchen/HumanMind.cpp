// v15.6: what goes on in the Dad's head (server). Short scenes on top of the hunt (HumanAIController.cpp): he dives at an ant, grabs one
// and looks it in the eye, throws whatever is at hand, slaps himself where he is bitten, rolls on the floor, panics when he is badly hurt,
// mourns grandma and goes berserk, tends his wounds, ambushes, wrecks the room; and what the ants can do to his body: the trip, the eyes,
// the throat, the electricity. -AntNoMind: none of it. Dev: -AntDo "heavy mind N" (EMind below).
#include "HumanAIController.h"
#include "HumanCharacter.h"
#include "HumanGore.h"
#include "AntCharacter.h"
#include "AntAudio.h"
#include "AntReact.h"
#include "AntRun.h"
#include "AntRaid.h"
#include "AntKitchenGameMode.h"
#include "AntTypes.h"
#include "KitchenBuilder.h"
#include "KitchenInteractables.h"
#include "KitchenLoot.h"
#include "NpcRoutine.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	enum EMind : uint8 { MNone, MDive, MGrab, MThrow, MSlap, MRoll, MPanic, MMourn, MHelp, MAid, MTantrum, MAmbush, MBackOff, MBlind, MNum };
	const TCHAR* const MindName[MNum] = { TEXT("-"), TEXT("dive"), TEXT("grab"), TEXT("throw"), TEXT("slap himself"), TEXT("roll"), TEXT("panic"), TEXT("mourn"), TEXT("help gran"), TEXT("first aid"), TEXT("tantrum"), TEXT("ambush"), TEXT("back off"), TEXT("blind rage") };
	const TCHAR* const MindGoal[MNum] = { TEXT(""), TEXT("прыгает на муравья"), TEXT("ловит муравья рукой"), TEXT("ищет, чем бы кинуть"), TEXT("лупит сам себя"), TEXT("катается по полу"), TEXT("в панике"), TEXT("бежит к бабушке"), TEXT("поднимает бабушку"), TEXT("промывает раны"), TEXT("крушит всё подряд"), TEXT("затаился и ждёт"), TEXT("пятится и отбивается"), TEXT("ничего не видит и машет руками") };

	void DadSays(UWorld* W, std::initializer_list<const TCHAR*> L)
	{
		NpcRoutine::Say(W, NpcRoutine::Dad, *(L.begin() + FMath::RandHelper((int32)L.size())));
	}
	AHumanCharacter* GranOf(UWorld* W)
	{
		for (TActorIterator<AHumanCharacter> It(W); It; ++It) { if (It->Fig == HumanFig::Grandma) { return *It; } }
		return nullptr;
	}
	int32 RidersOf(const AHumanCharacter* H, TArray<AAntCharacter*>& Out)
	{
		for (TActorIterator<AAntCharacter> It(H->GetWorld()); It; ++It) { if (!It->bDead && It->GetRiddenHuman() == H) { Out.Add(*It); } }
		return Out.Num();
	}
}

bool AHumanAIController::StartMind(AHumanCharacter* H, uint8 Scene, float Secs, AAntCharacter* Ant)
{
	if (!H || Scene == MNone || Scene >= MNum) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	EndMind(H);
	if (RtPhase == 1 || RtPhase == 2 || ReactStage > 0) { BreakRoutine(H, TEXT("something came over him")); }
	if (!Ant)
	{
		float Best = 1.e9f;
		for (TActorIterator<AAntCharacter> It(GetWorld()); It; ++It)
		{
			const float D = (float)FVector::Dist(It->GetActorLocation(), H->GetActorLocation());
			if (!It->bDead && !It->IsInNest() && D < Best) { Best = D; Ant = *It; }
		}
	}
	Md = Scene; MdStage = 0; MdAt = Now; MdEnd = Now + Secs; MdAnt = Ant; MdThing = nullptr; MdPoint = FVector::ZeroVector; MdHealth = H->Health;
	MdSide = H->HasArm(0) ? 0 : 1;
	H->SetSpraying(false);
	switch (Scene)
	{
	case MPanic: H->SetMood(EHumanMood::Fear, Secs, true); break;
	case MMourn: H->Beats.Reset(); H->SetMood(EHumanMood::Surprise, 0.8f, true); H->Beats.Add({ EHumanMood::Confused, 2.f, false }); H->Beats.Add({ EHumanMood::Cry, 12.f, true }); H->Beats.Add({ EHumanMood::Rage, 5.f, true }); break;
	case MTantrum: H->SetMood(EHumanMood::Rage, Secs, true); break;
	case MRoll: case MSlap: H->SetMood(EHumanMood::Pain, Secs, false); break;
	case MBackOff: H->SetMood(EHumanMood::Fear, Secs, false); break;
	case MBlind: H->SetMood(EHumanMood::Pain, Secs, true); break;
	case MHelp: H->SetMood(EHumanMood::Sad, Secs, false); break;
	case MGrab: H->SetMood(EHumanMood::Joy, Secs, false); break;
	default: break;
	}
	if (AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>()) { GM->SetHumanGoal(AntHumanGoal::Hunt, MindGoal[Scene], H->GetActorLocation()); }
	UE_LOG(LogTemp, Display, TEXT("ANTMIND dad: %s (health %.0f, rage %d)"), MindName[Scene], H->Health, (int32)H->Rage);
	return true;
}

void AHumanAIController::EndMind(AHumanCharacter* H)
{
	if (Md == MNone) { return; }
	if (Md == MAid) { H->EndBusy(); }
	Md = MNone;
	H->bGripAnts = false;
	H->bSprinting = false;
	H->bWild = false;
	H->ReleaseGrip(0, FVector::ZeroVector); H->ReleaseGrip(1, FVector::ZeroVector);
	H->ApplyHands(0, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector);
}

/** Picks a scene for the moment he is in. */
void AHumanAIController::PickMind(AHumanCharacter* H, AAntCharacter* T)
{
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	const FVector Me = H->GetActorLocation();
	const bool bVenge = Now < VengeUntil;
	const float Slow = bVenge ? 0.45f : H->Rage >= 2 ? 0.7f : H->Rage == 1 ? 1.f : 1.7f;
	auto Ready = [&](uint8 S, float Every, float Chance) { if (Now < MdCool[S] || FMath::FRand() > Chance) { return false; } MdCool[S] = Now + Every * Slow * FMath::FRandRange(0.8f, 1.3f); return true; };

	// ---- things that come over him whatever he does
	AHumanCharacter* Gran = GranOf(W);
	if (Gran && !Gran->bManDead) { bMourned = false; }
	if (H->LostLimbs != MdLost)
	{
		const bool bMore = (H->LostLimbs & ~MdLost) != 0;
		MdLost = H->LostLimbs;
		if (bMore) { DadSays(W, { TEXT("А-А-А! МОЯ РУКА! МОЯ... ЧТО ЭТО?!"), TEXT("ОНО ОТВАЛИЛОСЬ! ОНО ОТВАЛИЛОСЬ!"), TEXT("Нет-нет-нет-нет!") }); StartMind(H, MPanic, 8.f, T); return; }
	}
	if (H->Health > 0.55f * H->MaxHealth) { bPanicked = false; }
	if (!bPanicked && H->Health < 0.3f * H->MaxHealth)
	{
		bPanicked = true;
		DadSays(W, { TEXT("Помогите! Меня едят!"), TEXT("Это не муравьи, это демоны!"), TEXT("Скорую! Кто-нибудь, скорую!") });
		StartMind(H, MPanic, 6.f, T);
		return;
	}
	if (H->FleshNet.Fire > 0 && Ready(MPanic, 8.f, 1.f)) { DadSays(W, { TEXT("ГОРЮ! Я ГОРЮ!"), TEXT("Воды! ВОДЫ!") }); StartMind(H, MPanic, 7.f, T); return; }
	if (AntReact::IsBlind(H) && Ready(MBlind, 9.f, 1.f)) { DadSays(W, { TEXT("Глаза! Мои глаза!"), TEXT("Я ничего не вижу! Где вы, твари?!") }); StartMind(H, MBlind, 4.f, T); return; }
	if (Gran && Gran->bManDead && !bMourned && FVector::Dist2D(Gran->GetActorLocation(), Me) < 9000.f)
	{
		bMourned = true;
		DadSays(W, { TEXT("Мама?.."), TEXT("Мам, ты чего? Мам?!") });
		StartMind(H, MMourn, 18.f, T);
		return;
	}
	TArray<AAntCharacter*> Riders;
	const int32 NR = RidersOf(H, Riders);
	if (NR >= 3 && Ready(MRoll, 16.f, 0.5f)) { DadSays(W, { TEXT("Слезьте с меня!"), TEXT("Раздавлю всех разом!") }); StartMind(H, MRoll, 2.f, Riders[0]); return; }
	if (NR >= 1 && Ready(MSlap, 6.f, 0.4f)) { StartMind(H, MSlap, 2.2f, Riders[FMath::RandHelper(NR)]); return; }

	if (T)
	{
		const FVector TL = T->GetActorLocation();
		const FVector To = TL - Me;
		const float D = (float)To.Size2D(), Up = (float)TL.Z - H->FeetZ();
		const bool bFront = FVector::DotProduct(To.GetSafeNormal2D(), H->GetActorForwardVector()) > 0.8f;
		int32 Near = 0;
		for (TActorIterator<AAntCharacter> It(W); It; ++It) { if (!It->bDead && !It->IsInNest() && FVector::Dist2D(It->GetActorLocation(), Me) < 1300.f) { ++Near; } }
		if (Near >= 4 && H->Health < 0.5f * H->MaxHealth && !bVenge && Ready(MBackOff, 14.f, 0.6f)) { DadSays(W, { TEXT("Назад! Назад, я сказал!"), TEXT("Их тут сотни!") }); StartMind(H, MBackOff, 3.5f, T); return; }
		if (Up < 260.f)
		{
			if (D < 800.f && Near >= 2 && Ready(MNum, 11.f, 0.35f)) { H->TryJumpStomp(); return; }
			if (D > 450.f && D < 1150.f && bFront && Ready(MNone, 5.f, 0.35f)) { H->TryKick(); return; }
			if (D < 1500.f && (H->HasArm(0) || H->HasArm(1)) && Ready(MGrab, 20.f, 0.3f)) { StartMind(H, MGrab, 5.5f, T); return; }
			if (D > 1300.f && D < 3200.f && (H->Rage >= 1 || bVenge) && H->LostLegs() == 0 && Ready(MDive, 17.f, 0.3f)) { StartMind(H, MDive, 2.6f, T); return; }
		}
		else if (Up < 2600.f && D < 1500.f && bFront && !H->IsBodyBusy() && Ready(MNum + 1, 2.6f, 0.4f)) { H->TryPunch(FMath::RandBool() && H->HasArm(1) ? 1 : 0, TL); return; }
		if (D > 1900.f && D < 6500.f && Ready(MThrow, 15.f, 0.3f)) { StartMind(H, MThrow, 4.5f, T); return; }
		return;
	}

	// ---- nobody in sight
	if (H->IsBusyPose() || H->Act.Kind == HumanAct::Sit) { return; }
	if (Gran && Gran->IsKnockedOut() && !Gran->bManDead && FVector::Dist2D(Gran->GetActorLocation(), Me) < 9000.f && Ready(MHelp, 12.f, 1.f)) { DadSays(W, { TEXT("Мам, ты чего разлеглась?"), TEXT("Мама! Держись, я иду!") }); StartMind(H, MHelp, 14.f, nullptr); return; }
	if ((H->Health < 0.55f * H->MaxHealth || H->Bleed > 0.f) && Now - H->LastHurtTime > 3.f && Ready(MAid, 50.f, 0.5f)) { DadSays(W, { TEXT("Надо промыть... Ох, как больно..."), TEXT("Кровь... Это всё моя кровь?") }); StartMind(H, MAid, 30.f, nullptr); return; }
	if (Now - LastSeenTime < 14.f && H->Rage >= 1 && Ready(MAmbush, 40.f, 0.12f)) { StartMind(H, MAmbush, 8.f, LastTarget.Get()); return; }
	if ((H->Rage >= 2 || bVenge) && Ready(MTantrum, 55.f, 0.08f)) { DadSays(W, { TEXT("ДА ЧТОБ ВАС ВСЕХ!"), TEXT("ГДЕ ВЫ, МЕЛКИЕ СВОЛОЧИ?!"), TEXT("Я этот дом по кирпичу разберу!") }); StartMind(H, MTantrum, 5.f, nullptr); }
}

bool AHumanAIController::TickMind(AHumanCharacter* H, AAntCharacter* T, float Dt)
{
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("AntNoMind"));
	if (bOff || !H->HasJointedBody() || H->Fig != HumanFig::Dad) { return false; }
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	const FVector Me = H->GetActorLocation();
	const FVector Fwd = H->GetActorForwardVector().GetSafeNormal2D();
	if (Md == MNone)
	{
		if (Now < MdNext) { return false; }
		MdNext = Now + 0.4f;
		if (H->IsBodyBusy() || H->IsDown()) { return false; }
		PickMind(H, T);
		if (Md == MNone) { return false; }
	}
	if (H->Act.Kind == HumanAct::Rise && H->IsBodyBusy()) { MdAt = Now; return true; }   // getting up first
	const float Age = Now - MdAt;
	auto Next = [&]() { ++MdStage; MdAt = Now; };
	auto Face = [&](const FVector& P, float Pitch) { DesiredRotation.Yaw = (float)(P - Me).Rotation().Yaw; DesiredRotation.Pitch = Pitch; };
	auto Hand = [&](const FVector& P) { H->ApplyHands((uint8)(1 << MdSide), P, P, FVector::ZeroVector); };
	AAntCharacter* Ant = MdAnt.Get();
	if (Now > MdEnd) { EndMind(H); return false; }
	const bool bAntGone = !Ant || Ant->bDead || Ant->IsInNest();

	switch (Md)
	{
	case MDive:
	{
		if (bAntGone) { EndMind(H); return false; }
		const FVector To = Ant->GetActorLocation() - Me;
		const float D = (float)To.Size2D();
		H->bSprinting = true;
		Face(Ant->GetActorLocation(), -25.f);
		if (D < 1700.f && FVector::DotProduct(To.GetSafeNormal2D(), Fwd) > 0.92f)
		{
			// belly first: whoever is under him is a pancake, and he hurts himself on what he hits
			EndMind(H);
			H->StartRag(To.GetSafeNormal2D() * FMath::Clamp(D * 1.5f, 1500.f, 2500.f) + FVector(0.f, 0.f, 2200.f), 0.5f, 2, TEXT("нырнул за муравьём"));
			return true;
		}
		MoveTowards(H, Ant->GetActorLocation(), 1.f);
		return true;
	}
	case MGrab:
	{
		const int32 S = MdSide;
		if (MdStage < 2 && bAntGone) { EndMind(H); return false; }
		if (MdStage == 0)
		{
			const FVector AL = Ant->GetActorLocation();
			const float D = (float)FVector::Dist2D(AL, Me);
			Face(AL, -35.f);
			if (D > 620.f && Age < 3.f) { MoveTowards(H, AL, 0.8f); }
			else { Next(); }
		}
		else if (MdStage == 1)
		{
			Face(Ant->GetActorLocation(), -40.f);
			H->bGripAnts = true;
			Hand(Ant->GetActorLocation());
			if (H->Grips[S].Type == AHumanCharacter::FGrip::Ant)
			{
				MdAnt = Cast<AAntCharacter>(H->Grips[S].A.Get());
				MdHealth = H->Health;
				Next();
				DadSays(W, { TEXT("Попался, шестиногий!"), TEXT("Иди-ка сюда, дружочек."), TEXT("Ага! Ну и рожа...") });
			}
			else if (H->Grips[S].Type != AHumanCharacter::FGrip::None) { H->ReleaseGrip(S, FVector::ZeroVector); }
			else if (Age > 1.8f) { UE_LOG(LogTemp, Display, TEXT("ANTMIND dad misses it: hand %.0f from the ant"), FVector::Dist(H->HandNow(S), Ant->GetActorLocation())); EndMind(H); return true; }
		}
		else if (MdStage == 2)
		{
			// up to his face: they look at each other
			const FVector Eyes = H->GetSegment(HumanSeg::Head)->Bounds.Origin;
			Hand(Eyes + Fwd * 620.f + H->GetActorRightVector() * (S == 0 ? -180.f : 180.f) - FVector(0.f, 0.f, 90.f));
			DesiredRotation.Pitch = 0.f;
			if (bAntGone || H->Grips[S].Type != AHumanCharacter::FGrip::Ant) { EndMind(H); return true; }
			if (H->Health < MdHealth - 1.f)
			{
				DadSays(W, { TEXT("АЙ! Укусил, гад!"), TEXT("Ай! Он кусается!") });
				H->Jolt(-Fwd, 0.7f, 1);
				EndMind(H);
				return true;
			}
			if (Age > 1.9f)
			{
				const float Roll = FMath::FRand();
				if (Roll < 0.3f && FVector::Dist(H->HandNow(S), Eyes) < 1300.f)
				{
					const FString Who = Ant->GetDisplayName();
					H->ReleaseGrip(S, FVector::ZeroVector);
					UGameplayStatics::ApplyDamage(Ant, 1000.f, this, H, UDamageType::StaticClass());
					AntAudio::Everyone(H, EAntSfx::RipOff, Eyes, 0.8f);
					if (AAntKitchenGameMode* GM = W->GetAuthGameMode<AAntKitchenGameMode>()) { GM->Broadcast(FString::Printf(TEXT("Человек съел муравья %s"), *Who), FLinearColor(1.f, 0.4f, 0.3f)); }
					DadSays(W, { TEXT("М-м... кисленький."), TEXT("Белок, между прочим.") });
				}
				else { H->ReleaseGrip(S, (Fwd + H->GetActorRightVector() * FMath::FRandRange(-0.6f, 0.6f) + FVector(0.f, 0.f, 0.35f)).GetSafeNormal()); }
				EndMind(H);
			}
		}
		return true;
	}
	case MThrow:
	{
		if (bAntGone) { EndMind(H); return false; }
		const int32 S = MdSide;
		if (MdStage == 0)
		{
			float Best = 1800.f;
			for (TActorIterator<AKitchenProp> It(W); It; ++It)
			{
				const float D = (float)FVector::Dist2D(It->GetActorLocation(), Me);
				if (D < Best && It->GetActorLocation().Z < H->FeetZ() + 2600.f && It->Mass < 12.f) { Best = D; MdThing = *It; }
			}
			for (TActorIterator<AKitchenLoot> It(W); It; ++It)
			{
				const float D = (float)FVector::Dist2D(It->GetActorLocation(), Me) + 200.f;
				if (D < Best && !It->bHeld && !It->bIsGear && It->GetActorLocation().Z < H->FeetZ() + 2600.f) { Best = D; MdThing = *It; }
			}
			if (!MdThing.IsValid()) { EndMind(H); return false; }
			Next();
			return true;
		}
		AActor* Th = MdThing.Get();
		if (!Th) { EndMind(H); return true; }
		if (MdStage == 1)
		{
			const FVector P = Th->GetActorLocation();
			Face(P, -25.f);
			if (FVector::Dist2D(P, Me) > 1100.f) { MoveTowards(H, P, 1.f); }
			else
			{
				Hand(P);
				if (H->Grips[S].Type == AHumanCharacter::FGrip::Fixed) { H->ReleaseGrip(S, FVector::ZeroVector); }
				if (H->Grips[S].Type != AHumanCharacter::FGrip::None) { Next(); }
			}
			if (Age > 2.4f) { EndMind(H); }
			return true;
		}
		// drawn back over the shoulder, then at the ant
		Face(Ant->GetActorLocation(), -10.f);
		Hand(H->GetSegment(HumanSeg::Head)->Bounds.Origin - Fwd * 250.f + FVector(0.f, 0.f, 350.f));
		if (Age > 0.7f && FVector::DotProduct((Ant->GetActorLocation() - Me).GetSafeNormal2D(), Fwd) > 0.85f)
		{
			const FVector From = H->HandNow(S);
			const FVector To = Ant->GetActorLocation() - From;
			H->ReleaseGrip(S, (To.GetSafeNormal() + FVector(0.f, 0.f, (float)To.Size() / 30000.f)).GetSafeNormal());
			UE_LOG(LogTemp, Display, TEXT("ANTMIND dad throws %s at %s"), *Th->GetName(), *Ant->GetDisplayName());
			AntAudio::Everyone(H, EAntSfx::BatWhoosh, From, 1.f);
			EndMind(H);
		}
		return true;
	}
	case MSlap:
	{
		// where it bites he hits: himself first of all
		if (Age > 0.5f || MdStage == 0)
		{
			Next();
			TArray<AAntCharacter*> R;
			if (RidersOf(H, R) == 0 || MdStage > 4) { EndMind(H); return true; }
			AAntCharacter* A = R[FMath::RandHelper(R.Num())];
			const FVector P = A->GetActorLocation();
			const int32 S = H->HasArm(MdStage & 1) ? (MdStage & 1) : MdSide;
			if (!H->HasArm(S)) { EndMind(H); return true; }
			H->MulticastPunch((uint8)S, P);
			UE_LOG(LogTemp, Display, TEXT("ANTMIND dad slaps himself (hand %d)"), S);
			TWeakObjectPtr<AAntCharacter> WA(A);
			FTimerHandle Th;
			W->GetTimerManager().SetTimer(Th, FTimerDelegate::CreateWeakLambda(H, [H, WA, P]()
			{
				if (H->IsDown() || H->IsKnockedOut()) { return; }
				AntAudio::Everyone(H, EAntSfx::SlipperSlap, P, 1.f);
				if (WA.IsValid() && !WA->bDead && WA->GetRiddenHuman() == H && FVector::Dist(WA->GetActorLocation(), P) < 260.f) { UGameplayStatics::ApplyDamage(WA.Get(), 45.f, H->GetController(), H, UDamageType::StaticClass()); }
				H->HurtAt(P, (H->GetActorLocation() - P).GetSafeNormal(), 32.f, 1, nullptr);
			}), 0.14f, false);
		}
		DesiredRotation.Pitch = -20.f;
		return true;
	}
	case MRoll:
	{
		EndMind(H);
		H->StartRag(-Fwd * 800.f + FVector(0.f, 0.f, 1900.f), 1.3f, 3, TEXT("рухнул на спину, давит тех, кто на нём"));
		FTimerHandle Th;
		W->GetTimerManager().SetTimer(Th, FTimerDelegate::CreateWeakLambda(H, [H]()
		{
			TArray<AAntCharacter*> R;
			RidersOf(H, R);
			for (AAntCharacter* A : R) { if (FMath::FRand() < 0.4f) { UGameplayStatics::ApplyDamage(A, 110.f, H->GetController(), H, UDamageType::StaticClass()); } }
		}), 0.85f, false);
		return true;
	}
	case MPanic:
	{
		H->bSprinting = true;
		if (MdPoint.IsZero() || FVector::Dist2D(MdPoint, Me) < 900.f || Age > 1.6f)
		{
			MdPoint = PickWander(H); MdPoint.Z = Me.Z;
			FVector Free;
			if (Nav && Nav->IsBuilt() && Nav->NearestFree(MdPoint, Free)) { MdPoint = FVector(Free.X, Free.Y, Me.Z); }
			Follow.Reset();
			if (MdStage > 0 && H->GetVelocity().Size2D() > 700.f && FMath::FRand() < 0.25f)
			{
				H->StartRag(H->GetVelocity() * 1.1f + FVector(0.f, 0.f, 700.f), 0.8f, 0, TEXT("запнулся в панике"));
				return true;
			}
			Next();
		}
		MoveTowards(H, MdPoint, 1.f);
		DesiredRotation.Pitch = 5.f;
		// the arms in the air
		const FVector Top = H->GetSegment(HumanSeg::Head)->Bounds.Origin + FVector(0.f, 0.f, 650.f);
		const FVector Side = H->GetActorRightVector() * (330.f + 170.f * FMath::Sin(Now * 11.f));
		H->ApplyHands(3, Top - Side + Fwd * 200.f * FMath::Sin(Now * 9.f), Top + Side + Fwd * 200.f * FMath::Cos(Now * 9.f), FVector::ZeroVector);
		for (int32 s = 0; s < 2; ++s) { if (H->Grips[s].Type != AHumanCharacter::FGrip::None) { H->ReleaseGrip(s, FVector::ZeroVector); } }
		return true;
	}
	case MMourn:
	case MHelp:
	{
		AHumanCharacter* Gran = GranOf(W);
		if (!Gran || (Md == MHelp && !Gran->IsKnockedOut())) { EndMind(H); return false; }
		const FVector GL = Gran->GetSegment(HumanSeg::Chest)->Bounds.Origin;
		Face(GL, -40.f);
		if (MdStage == 0)
		{
			H->bSprinting = true;
			if (FVector::Dist2D(GL, Me) > 1500.f && Age < 11.f) { MoveTowards(H, GL, 1.f); }
			else
			{
				H->bSprinting = false;
				H->PlayPeer(GL, Md == MMourn ? 4.f : 1.6f);
				if (Md == MMourn) { DadSays(W, { TEXT("Мама... Мамочка..."), TEXT("Мам, вставай. Ну вставай же...") }); }
				Next();
			}
			return true;
		}
		if (Age < (Md == MMourn ? 4.2f : 1.7f)) { return true; }
		if (Md == MHelp)
		{
			Gran->KnockoutEnd = FMath::Min(Gran->KnockoutEnd, Now + 0.4f);
			Gran->RagMin = FMath::Min(Gran->RagMin, Now + 0.6f);
			DadSays(W, { TEXT("Вставай, мам. Это всего лишь муравьи."), TEXT("Поднялась? Вот тапок, прикрывай меня.") });
			EndMind(H);
			return true;
		}
		// nobody will get out of this kitchen alive
		VengeUntil = Now + 75.f;
		H->SetRage(3);
		AntAudio::Everyone(H, EAntSfx::HumanRoar, Me + FVector(0.f, 0.f, 1000.f), 1.6f);
		DadSays(W, { TEXT("ВСЕХ. ПЕРЕДАВЛЮ."), TEXT("ВЫ. УБИЛИ. МОЮ. МАТЬ.") });
		if (AAntKitchenGameMode* GM = W->GetAuthGameMode<AAntKitchenGameMode>()) { GM->Broadcast(TEXT("МЕСТЬ: Человек в бешенстве, 75 секунд он не остановится"), FLinearColor(1.f, 0.15f, 0.1f)); }
		UE_LOG(LogTemp, Display, TEXT("ANTMIND dad: vengeance"));
		EndMind(H);
		return true;
	}
	case MAid:
	{
		if (H->Health < MdHealth - 25.f || (T && FVector::Dist2D(T->GetActorLocation(), Me) < 1600.f)) { EndMind(H); return false; }
		MdHealth = FMath::Min(MdHealth, H->Health);
		if (MdStage == 0)
		{
			const int32 Wash = NpcRoutine::FindStep(TEXT("h_wash"));
			if (Wash < 0) { EndMind(H); return false; }
			const NpcRoutine::FStep& St = NpcRoutine::Steps()[Wash];
			const FVector P(St.X, St.Y, Me.Z);
			if (FVector::Dist2D(P, Me) > 450.f && Age < 20.f) { MoveTowards(H, P, 0.8f); return true; }
			MdPoint = P + FRotator(0.f, St.Yaw, 0.f).Vector() * 1400.f;
			DesiredRotation.Yaw = St.Yaw;
			H->PlayBusy(HumanBusy::Wash, MdPoint);
			Next();
			return true;
		}
		Face(MdPoint, -30.f);
		if (Age > 5.f)
		{
			H->Bleed = 0.f;
			H->Health = FMath::Min(0.75f * H->MaxHealth, H->Health + 0.25f * H->MaxHealth);
			H->MulticastClean();
			DadSays(W, { TEXT("Жить буду. А вот вы — нет."), TEXT("Так. Перевязал. Где они?") });
			EndMind(H);
		}
		return true;
	}
	case MTantrum:
	{
		if (T) { EndMind(H); return false; }
		if (MdStage == 0)
		{
			// the nearest thing that stands
			float Best = 3500.f;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(HumanTantrum), false, H);
			for (int32 i = 0; i < 16; ++i)
			{
				const FVector D = FRotator(0.f, i * 22.5f, 0.f).Vector();
				FHitResult Hit;
				const FVector From(Me.X, Me.Y, H->FeetZ() + 650.f);
				if (W->LineTraceSingleByChannel(Hit, From, From + D * 3500.f, ECC_Pawn, Q) && Hit.Distance < Best) { Best = Hit.Distance; MdPoint = Hit.ImpactPoint; }
			}
			if (MdPoint.IsZero()) { EndMind(H); return false; }
			Next();
			return true;
		}
		Face(MdPoint, -20.f);
		if (FVector::Dist2D(MdPoint, Me) > 760.f && MdStage == 1 && Age < 2.2f) { MoveTowards(H, MdPoint, 1.f); return true; }
		if (Age > 0.45f && !H->IsBodyBusy())
		{
			Next();
			if (MdStage % 4 == 3) { H->TryKick(); }
			else { H->TryPunch(H->HasArm(MdStage & 1) ? (MdStage & 1) : MdSide, FVector(MdPoint.X, MdPoint.Y, H->FeetZ() + FMath::FRandRange(450.f, 850.f))); }
		}
		return true;
	}
	case MAmbush:
	{
		Face(LastSeen, -30.f);
		if (T && FVector::Dist2D(T->GetActorLocation(), Me) < 2400.f)
		{
			DadSays(W, { TEXT("АГА!"), TEXT("Вот ты где!") });
			StartMind(H, MDive, 2.6f, T);
		}
		return true;
	}
	case MBackOff:
	{
		FVector C = FVector::ZeroVector; int32 N = 0;
		for (TActorIterator<AAntCharacter> It(W); It; ++It) { if (!It->bDead && !It->IsInNest() && FVector::Dist2D(It->GetActorLocation(), Me) < 1800.f) { C += It->GetActorLocation(); ++N; } }
		if (N == 0) { EndMind(H); return false; }
		C /= N;
		Face(C, -30.f);
		H->AddMovementInput((Me - C).GetSafeNormal2D(), 0.9f);
		if (Age > 0.7f && !H->IsBodyBusy()) { Next(); if (MdStage & 1) { H->TryKick(); } else { H->TryStomp(-1); } }
		return true;
	}
	case MBlind:
	{
		// swings at everything, grandma included
		H->bWild = true;
		DesiredRotation.Yaw = FRotator::NormalizeAxis((float)DesiredRotation.Yaw + 150.f * Dt);
		H->AddMovementInput(Fwd, 0.5f);
		if (Age > 0.4f && !H->IsBodyBusy()) { Next(); H->TryPunch(H->HasArm(MdStage & 1) ? (MdStage & 1) : MdSide, Me + Fwd * 1400.f + FVector(0.f, 0.f, FMath::FRandRange(-500.f, 300.f))); }
		return true;
	}
	default: break;
	}
	EndMind(H);
	return false;
}

bool AHumanAIController::DevMind(int32 Scene)
{
	AHumanCharacter* H = Cast<AHumanCharacter>(GetPawn());
	if (H) { H->bDevPuppet = false; }
	return H && StartMind(H, (uint8)FMath::Clamp(Scene, 0, MNum - 1), Scene == MPanic ? 8.f : Scene == MAid ? 30.f : Scene == MMourn || Scene == MHelp ? 16.f : 6.f, nullptr);
}

// ---------------------------------------------------------------------------------------------
// What ants can do to a body this size (server, from TickGore)
// ---------------------------------------------------------------------------------------------

void AHumanCharacter::TickPlots(float Dt)
{
	UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	AAntKitchenGameMode* GM = W->GetAuthGameMode<AAntKitchenGameMode>();
	// ---- the blood he loses
	if (Bleed > 0.f && !bManDead)
	{
		const float Loss = Bleed * Dt;
		Bleed = FMath::Max(0.f, Bleed - 0.8f * Dt);
		if (bKnockedOut) { FinishHurt += Loss * 0.5f; }
		else { Health = FMath::Max(0.f, Health - Loss); LastHurtTime = FMath::Max(LastHurtTime, Now - 3.f); }
		if (Now > NextSpurt)
		{
			NextSpurt = Now + 0.9f;
			if (HumanGore::Level() > 0) { MulticastBlood(BleedSeg < Segs.Num() ? Segs[BleedSeg]->Bounds.Origin : GetActorLocation(), GetActorForwardVector() + FVector(0.f, 0.f, 0.5f), (uint8)FMath::Clamp(Bleed * 0.5f, 4.f, 14.f)); AntAudio::Everyone(this, EAntSfx::BloodSpurt, GetActorLocation(), 0.8f); }
		}
		if (Health <= 0.f && !bKnockedOut) { Die(nullptr, TEXT("истёк кровью")); return; }
	}
	if (Now < NextPlot || bManDead || bKnockedOut) { return; }
	NextPlot = Now + 0.25f;
	// ---- two or more ants on one foot of a man in a hurry: over he goes
	if (!IsDown() && GetVelocity().Size2D() > 550.f && Now > NextFallTime)
	{
		int32 N[2] = { 0, 0 };
		for (TActorIterator<AAntCharacter> It(W); It; ++It)
		{
			if (It->bDead || It->GetRiddenHuman() != this) { continue; }
			for (int32 s = 0; s < 2; ++s)
			{
				const int32 F = s == 0 ? HumanSeg::FootL : HumanSeg::FootR;
				if (Segs[F]->Bounds.GetBox().ComputeSquaredDistanceToPoint(It->GetActorLocation()) < FMath::Square(260.f)) { ++N[s]; break; }
			}
		}
		const int32 Best = FMath::Max(N[0], N[1]);
		if (Best >= 2 && FMath::FRand() < 0.12f * Best)
		{
			if (GM) { GM->Broadcast(FString::Printf(TEXT("ПОДНОЖКА! Муравьи повисли на ноге, и %s летит на пол"), Fig == HumanFig::Dad ? TEXT("Человек") : TEXT("бабушка")), FLinearColor(0.6f, 1.f, 0.5f)); GM->AddScore(0, 40); }
			StartRag(GetVelocity() * 1.15f + FVector(0.f, 0.f, 600.f), 1.6f, 0, TEXT("подножка"));
		}
	}
}

/** Server: an ant bit him in the face or the throat (HurtAt). */
void AHumanCharacter::BiteSpecials(int32 Seg, const FVector& At, float Damage)
{
	const float Now = GetWorld()->GetTimeSeconds();
	AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>();
	if (Seg == HumanSeg::Head && Now > NextEyes)
	{
		const FVector HeadAt = Segs[HumanSeg::Head]->Bounds.Origin;
		const FVector To = (At - HeadAt).GetSafeNormal();
		if (FVector::DotProduct(To, Segs[HumanSeg::Head]->GetForwardVector()) > 0.45f && FMath::FRand() < 0.35f)
		{
			NextEyes = Now + 16.f;
			if (AAntReactNet* Net = AAntReactNet::Get(GetWorld())) { Net->Mark(this, AntMark::Blind, 4.5f); }
			Jolt(-GetActorForwardVector(), 0.9f, 1);
			if (GM) { GM->Broadcast(Fig == HumanFig::Dad ? TEXT("УКУС В ГЛАЗ! Человек ничего не видит") : TEXT("УКУС В ГЛАЗ! Бабушка ничего не видит"), FLinearColor(0.6f, 1.f, 0.5f)); }
			UE_LOG(LogTemp, Display, TEXT("ANTGORE bitten in the eye"));
		}
	}
	if (Seg == HumanSeg::Neck)
	{
		NeckHurt += Damage;
		if (NeckHurt > 90.f && Bleed < 10.f)
		{
			NeckHurt = 0.f;
			StartBleed(26.f, HumanSeg::Neck);
			if (GM) { GM->Broadcast(Fig == HumanFig::Dad ? TEXT("ПЕРЕГРЫЗЛИ ВЕНУ НА ШЕЕ! Человек истекает кровью") : TEXT("ПЕРЕГРЫЗЛИ ВЕНУ НА ШЕЕ! Бабушка истекает кровью"), FLinearColor(1.f, 0.3f, 0.2f)); }
		}
	}
}

void AHumanCharacter::StartBleed(float Rate, int32 Seg)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || HumanGore::Level() < 1) { return; }
	Bleed = FMath::Min(45.f, Bleed + Rate);
	BleedSeg = Seg;
	UE_LOG(LogTemp, Display, TEXT("ANTGORE bleeding %.0f/s"), Bleed);
}

/** Server: electricity through the body. */
void AHumanCharacter::Shock(float Damage, const TCHAR* Why)
{
	if (!HasAuthority() || Fig == HumanFig::Kid || bManDead || !bNewBody) { return; }
	const FVector Foot = Segs[HumanSeg::FootL]->Bounds.Origin;
	AntAudio::Everyone(this, EAntSfx::Zap, GetActorLocation(), 1.7f);
	AntAudio::Everyone(this, EAntSfx::HumanRoar, GetActorLocation() + FVector(0.f, 0.f, 1000.f), 1.3f);
	if (AAntKitchenGameMode* GM = GetWorld()->GetAuthGameMode<AAntKitchenGameMode>()) { GM->Broadcast(Fig == HumanFig::Dad ? TEXT("ЧЕЛОВЕКА УДАРИЛО ТОКОМ!") : TEXT("БАБУШКУ УДАРИЛО ТОКОМ!"), FLinearColor(0.6f, 0.8f, 1.f)); GM->AddScore(0, 120); }
	HurtAt(Foot, FVector::UpVector, Damage, 1, nullptr);
	if (!bManDead && !bKnockedOut) { StartRag(FVector(FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f), 2600.f), 2.4f, 3, Why); }
	// he twitches for a moment
	for (int32 i = 1; i <= 7; ++i)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { if (Act.Kind == HumanAct::Rag) { for (int32 p = 0; p < FHumanRag::N; ++p) { Rig.Rag.V[p] += FMath::VRand() * 1500.f; } } }), 0.16f * i, false);
	}
	UE_LOG(LogTemp, Display, TEXT("ANTGORE electrocuted (%s): health %.0f dead %d"), Why, Health, bManDead ? 1 : 0);
}
