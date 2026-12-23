#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerEncounter.h"
#include "TowerPhone.h"
#include "TowerPieces.h"
#include "GameFramework/Pawn.h"

namespace
{
	using SpotId = ETowerSpot;
	using Item = ETowerItem;
	using PageType = ETowerPage;
}

int32 UTowerRun::Put(SpotId Type, FVector Ground, FName Shape, TArray<Item> Contents)
{
	FTowerSpot Spot{Type, Ground, {}, MoveTemp(Contents)};
	if (!Shape.IsNone())
	{
		Spot.Model = PC->Pieces->Create(Shape, Ground, Type == SpotId::Loose ? 200.f : (Ground.X > 0 ? 180.f : 0.f));
		if (Spot.Model.IsValid()) Spot.Model->SetActorHiddenInGame(!PC->IsPointVisible(Ground));
	}
	switch (Type)
	{
	case SpotId::Phone: Spot.Height = 76; Spot.Range = 265; break;
	case SpotId::Rift: Spot.Height = 115; Spot.Range = 220; break;
	case SpotId::Switch: Spot.Height = 96; break;
	case SpotId::Lift: case SpotId::Exit: Spot.Height = 83; Spot.Range = 190; break;
	case SpotId::Loose: Spot.Height = 27; break;
	default: Spot.Height = 55; break;
	}
	return Spots.Add(MoveTemp(Spot));
}

void UTowerRun::Populate()
{
	// Guaranteed routes to both clues and a reusable distraction. Extra finds vary per run.
	const auto Loose = [this](FVector Point, Item Id)
	{
		Put(SpotId::Loose, Point, FName(TowerItems::Info(Id).Kind), {Id});
	};
	Put(SpotId::Crate, {-526,-968,1}, TEXT("Crate"), {Item::Lamp,Item::Cell});
	Loose({-865,-1089,2}, Item::Aid);
	Put(SpotId::Drawer, {-1065,-1218,1}, TEXT("Cache"), {Item::Calm,Item::Chalk});
	Put(SpotId::Drawer, {-565,73,1}, TEXT("Cache"), {Item::Alarm,Item::Memo});
	Loose({-810,-52,1}, Item::Key);
	Put(SpotId::Phone, {-819,1511,0}, NAME_None);
	Put(SpotId::Crate, {-490,1122,1}, TEXT("Crate"), {Item::Mirror});
	Put(SpotId::Crate, {833,-975,1}, TEXT("Crate"), {Item::Aid,Item::Cell});
	Put(SpotId::Locked, {510,70,1}, TEXT("Cache"), {Item::Recorder,Item::Calm,Item::Cell});
	Loose({800,-62,1}, Item::Mirror);
	Put(SpotId::Crate, {826,1093,1}, TEXT("Crate"), {Item::Recorder,Item::Calm});
	Put(SpotId::Switch, {-115,280,0}, TEXT("Beacon"));
	Put(SpotId::Lift, {-650,-1760,0}, NAME_None);
	Put(SpotId::Exit, {432,1760,0}, NAME_None);

	TArray<Item> Extras{Item::Aid, Item::Chalk, Item::Cell, Item::Calm, Item::Alarm, Item::Cell};
	for (int32 I = 0; I < 6; ++I)
	{
		const float X = (I < 3 ? -1.f : 1.f) * Dice.FRandRange(955.f, 1050.f);
		const float Y = ((I % 3) - 1) * 1040.f + Dice.FRandRange(-65.f, 68.f);
		const int32 Slot = Dice.RandRange(0, Extras.Num()-1);
		// Move 104's existing roll to the far window without changing the loot
		// pool, the seed sequence or supplies in the front room's crate.
		const auto* Link = I == 3 ? PC->GetSight().FindLink(TEXT("104")) : nullptr;
		Loose(Link ? Link->ToFloor({840,65,1}) : FVector(X,Y,1), Extras[Slot]);
		Extras.RemoveAt(Slot);
	}
}

bool UTowerRun::SpotVisible(int32 Id) const
{
	return Spots.IsValidIndex(Id) && !Spots[Id].bDone && PC->IsPointVisible(Spots[Id].Ground);
}

FVector UTowerRun::Anchor(int32 Id) const
{
	return Spots[Id].Ground + FVector(0,0,Spots[Id].Height);
}

FString UTowerRun::SpotText(int32 Id) const
{
	if (!Spots.IsValidIndex(Id)) return {};
	const FTowerSpot& Spot = Spots[Id];
	switch (Spot.Type)
	{
	case SpotId::Loose:
		if (!Spot.Loot.IsEmpty()) return FString(TowerItems::Info(Spot.Loot[0]).Title) + TEXT(" 줍기");
		return {};
	case SpotId::Crate: return Spot.bOpened ? TEXT("남은 물품 줍기") : TEXT("상자 조사");
	case SpotId::Drawer: return Spot.bOpened ? TEXT("남은 물품 줍기") : TEXT("서랍 조사");
	case SpotId::Locked: return TEXT("잠긴 서랍");
	case SpotId::Phone: return bAnswered ? TEXT("다시 전화 걸기") : TEXT("전화 받기");
	case SpotId::Switch: return TEXT("비상벨 울리기");
	case SpotId::Rift: return TEXT("잔상 조사");
	case SpotId::Lift: return TEXT("승강기 조사");
	case SpotId::Exit: return TEXT("비상계단으로");
	}
	return {};
}

int32 UTowerRun::ActionCost(int32 Id) const
{
	if (!InFight() || !Spots.IsValidIndex(Id)) return 0;
	const SpotId Type = Spots[Id].Type;
	if (Type == SpotId::Phone || Type == SpotId::Exit) return 0;
	return 2;
}

int32 UTowerRun::Nearest() const
{
	int32 Best = INDEX_NONE;
	double DistanceToBest = 1000.;
	for (int32 Id = 0; Id < Spots.Num(); ++Id)
	{
		const double Dist = FVector::Dist2D(LastFeet, Spots[Id].Ground);
		if (Dist > Spots[Id].Range || Dist >= DistanceToBest || !SpotVisible(Id)) continue;
		Best = Id;
		DistanceToBest = Dist;
	}
	return Best;
}

void UTowerRun::UpdateFocus()
{
	Hover = INDEX_NONE;
	bHoverEnemy = false;
	bHighlight = PC->IsInputKeyDown(EKeys::LeftAlt) || PC->IsInputKeyDown(EKeys::RightAlt);
	FVector2D Cursor;
	if (Target != Item::None || !PC->ReadPointer(Cursor)) return;
	int32 Width, Height;
	PC->GetViewportSize(Width, Height);
	const float S = FMath::Min(Width / 1440.f, Height / 810.f);
	float Best = 46.f * S;
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		FTowerSpot& Spot = Spots[I];
		if (!SpotVisible(I)) continue;
		FVector2D Center;
		if (!PC->ProjectWorldLocationToScreen(Anchor(I) - FVector(0,0,Spot.Height*.30f), Center)) continue;
		const float Gap = FVector2D::Distance(Cursor, Center);
		if (Gap < Best) { Best = Gap; Hover = I; }
	}
	if (AActor* Enemy = Foes()->Walker(); Enemy && !Enemy->IsHidden() && PC->IsPointVisible(Enemy->GetActorLocation()))
	{
		FVector2D Middle;
		if (PC->ProjectWorldLocationToScreen(Enemy->GetActorLocation() + FVector(0,0,75), Middle))
			bHoverEnemy = FVector2D::Distance(Cursor, Middle) < 55.f * S;
	}
}

bool UTowerRun::Click(FVector2D Mouse)
{
	if (!Enabled) return false;
	if (Page == PageType::Explore && InTransition()) return true;
	for (int32 I = Buttons.Num()-1; I >= 0; --I)
	{
		const FTowerButton Button = Buttons[I];
		if (Button.Page != Page || !Button.Bounds.IsInside(Mouse)) continue;
		if (!Button.bEnabled) return true;
		if (Button.Action == ETowerAction::Interact && Button.Index == INDEX_NONE) PC->Interact();
		else Act(Button.Action, Button.Index);
		return true;
	}
	if (!CanWalk()) return true;
	if (Target != Item::None)
	{
		FVector Point;
		if (!PC->CursorFloor(Point) || !Place(Point)) Notice(TEXT("보이는 바닥을 선택하자. 최대 거리 8 m"));
		return true;
	}
	UpdateFocus();
	if (bHoverEnemy) { Act(ETowerAction::Attack); return true; }
	if (Hover == INDEX_NONE) return false;
	Interact(Hover);
	return true;
}

void UTowerRun::Interact(int32 Id)
{
	if (!CanWalk() || !SpotVisible(Id)) return;
	const FTowerSpot& Spot = Spots[Id];
	if (InFight() && (Spot.Type == SpotId::Phone || Spot.Type == SpotId::Exit))
	{
		Notice(TEXT("전투를 끝내거나 추적을 따돌려야 한다."));
		return;
	}
	const int32 Cost = ActionCost(Id);
	if (!PointsFor(Cost)) return;
	if (FVector::Dist2D(LastFeet, Spot.Ground) > Spot.Range)
	{
		// Choose a short reachable approach, including around the dining table and sofa.
		const FVector Toward = (LastFeet - Spot.Ground).GetSafeNormal2D();
		float Best = BIG_NUMBER;
		FVector Destination = Spot.Ground;
		for (double Scale : {.82, .53, .18})
		{
			for (int32 I = 0; I < 16; ++I)
			{
				FVector Point = Spot.Ground + Toward.RotateAngleAxis(I*22.5, FVector::UpVector) * (Scale * Spot.Range);
				Point.Z = 0;
				if (!PC->Sight->CanTrace(Point, Spot.Ground)) continue;
				const float Length = PC->RouteLength(Point);
				if (Length >= 0 && Length < Best) { Best = Length; Destination = Point; }
			}
		}
		if (Best == BIG_NUMBER) { Notice(TEXT("가까이 다가갈 수 없다. 다른 방향을 찾아보자.")); return; }
		if (!PointsFor(Cost + PathCost(Best)) || !PC->MoveToFloor(Destination)) return;
		Pending = Id;
		return;
	}
	PC->CancelMove();
	Search(Id);
}

void UTowerRun::Arrived()
{
	if (Pending == INDEX_NONE) return;
	const int32 Id = Pending;
	Pending = INDEX_NONE;
	if (CanWalk() && SpotVisible(Id) && FVector::Dist2D(LastFeet, Spots[Id].Ground) <= Spots[Id].Range
		&& PointsFor(ActionCost(Id))) Search(Id);
}

void UTowerRun::Search(int32 Id)
{
	FTowerSpot& Spot = Spots[Id];
	const int32 Cost = ActionCost(Id);
	if (Spot.Type == SpotId::Phone || Spot.Type == SpotId::Exit)
	{
		if (InFight()) { Notice(TEXT("전투를 끝내거나 시야에서 벗어나자.")); return; }
		if (Spot.Type == SpotId::Phone)
		{
			bRinging = false;
			bAnswered = true;
			Change(PageType::Dialogue);
			Call()->Open(Seed, Bag.Has(Item::Memo), Bag.Has(Item::Mirror), FMath::RoundToInt(Sanity));
		}
		else if (Foes()->ExitBlocked()) Notice(TEXT("청취자가 계단을 가로막고 있다."), true);
		else Change(PageType::Exit);
		return;
	}
	if (Spot.Type == SpotId::Switch)
	{
		if (SignalRemaining > 0.f) { Notice(TEXT("비상벨이 이미 울리고 있다.")); return; }
		SignalRemaining = 15.f;
		Noise(Spot.Ground + FVector(100,0,0), 15.f, Item::None);
	}
	else if (Spot.Type == SpotId::Lift)
	{
		Notice(TEXT("승강기는 멈췄다. 계단 반대쪽에서 비상벨을 울려라."), true);
		bKnow = true;
		Sound(3);
	}
	else if (Spot.Type == SpotId::Rift) DismissRift(Bag.Has(Item::Mirror));
	else
	{
		if (Spot.Type == SpotId::Locked)
		{
			if (!Bag.Has(Item::Key)) { Notice(TEXT("황동 열쇠가 필요하다. 102호를 찾아보자.")); return; }
			Bag.Take(Item::Key);
			Spot.Type = SpotId::Drawer;
		}
		FString Found;
		for (int32 I = 0; I < Spot.Loot.Num();)
		{
			const Item IdFound = Spot.Loot[I];
			if (!Bag.Add(IdFound)) { ++I; continue; }
			if (!Found.IsEmpty()) Found += TEXT(" · ");
			Found += TowerItems::Info(IdFound).Title;
			Spot.Loot.RemoveAt(I);
			++Collected;
		}
		if (Found.IsEmpty()) { Notice(TEXT("가방에 빈칸이 없다. Tab 키로 가방을 정리하자.")); return; }
		Spot.bOpened = true;
		Spot.bDone = Spot.Loot.IsEmpty();
		if (Spot.bDone && Spot.Model.IsValid())
		{
			if (Spot.Type == SpotId::Loose) Spot.Model->Destroy();
			else Spot.Model->SetActorScale3D(FVector(1,1,.72));
		}
		Notice(TEXT("획득   /   ") + Found + (Spot.bDone ? TEXT("") : TEXT("   ·   가방 가득 참")), true);
		Sound(4);
	}
	Pay(Cost);
}

void UTowerRun::Drop()
{
	const Item Id = Bag.Slots[Selected].Item;
	if (Id == Item::None) return;
	FVector Point = LastFeet;
	Point.Z = 1;
	const FVector Ahead = Point + PC->GetPawn()->GetActorForwardVector() * 65.;
	if (PC->RouteLength(Ahead) >= 0) Point = Ahead;
	Bag.Take(Id);
	Put(SpotId::Loose, Point, FName(TowerItems::Info(Id).Kind), {Id});
	Notice(FString(TowerItems::Info(Id).Title) + TEXT("  한 개를 내려놓았다."));
}

void UTowerRun::Use()
{
	const Item Id = Bag.Slots[Selected].Item;
	const FTowerItem& Data = TowerItems::Info(Id);
	if (Id == Item::None || !PointsFor(Data.Cost)) return;
	if (TowerItems::Targeted(Id))
	{
		Change(PageType::Explore);
		Target = Id;
		NoticeTime = 0;
		return;
	}
	switch (Id)
	{
	case Item::Aid:
		if (HP == 100) { Notice(TEXT("체력이 가득 차 있다.")); return; }
		HP = FMath::Min(100, HP+40);
		Notice(TEXT("구급 상자로 체력을 회복했다."));
		break;
	case Item::Calm:
		if (Sanity >= 100) { Notice(TEXT("이미 평온하다.")); return; }
		AdjustSanity(35);
		Notice(TEXT("호흡이 차분해졌다. 정신력을 회복했다."));
		break;
	case Item::Cell:
		Notice(TEXT("손전등을 사용하면 건전지가 자동으로 소모된다."));
		return;
	case Item::Lamp:
		if (!Bag.Has(Item::Cell)) { Notice(TEXT("건전지가 없다.")); return; }
		if (!Foes()->Flash()) { Notice(TEXT("지금은 비출 만한 대상이 없다.")); return; }
		TurnSync();
		Bag.Take(Item::Cell);
		FlashTime = bReduced ? .12f : .54f;
		Notice(TEXT("빛이 닿자 배회자가 그 자리에 멈춰 섰다."));
		break;
	case Item::Memo:
		bKnow = true;
		Notice(TEXT("경비 일지  /  청취자는 소리만 좇는다. 비상벨로 계단에서 유인하라."), true);
		Change(PageType::Log);
		return;
	case Item::Key: case Item::Mirror:
		for (int32 I = 0; I < Spots.Num(); ++I)
		{
			if (Spots[I].Type != (Id == Item::Key ? SpotId::Locked : SpotId::Rift) ||
				!SpotVisible(I) || FVector::Dist2D(LastFeet, Spots[I].Ground) > Spots[I].Range) continue;
			Change(PageType::Explore);
			Search(I);
			return;
		}
		Notice(Id == Item::Key ? TEXT("105호의 잠긴 서랍 곁에서 사용하자.") : TEXT("가까이에 비춰 볼 만한 대상이 없다."));
		return;
	default: return;
	}
	Pay(Data.Cost);
	if (Data.bConsumed) Bag.Take(Id);
	Change(PageType::Explore);
	Sound(4);
}

bool UTowerRun::Place(FVector Point)
{
	if (!CanWalk() || !TowerItems::Targeted(Target) || !Bag.Has(Target) || !PC->IsPointVisible(Point)
		|| FVector::Dist2D(Point, LastFeet) > 800. || PC->RouteLength(Point) < 0) return false;
	const int32 Cost = TowerItems::Info(Target).Cost;
	if (!PointsFor(Cost)) return false;
	Point.Z = 2;
	if (Target == Item::Chalk)
	{
		PC->Pieces->Create(TEXT("Mark"), Point);
		Notice(TEXT("바닥에 분필로 돌아올 곳을 표시했다."));
	}
	else Noise(Point, Target == Item::Alarm ? 18.f : 15.f, Target);
	Pay(Cost);
	Bag.Take(Target);
	Target = Item::None;
	return true;
}
