#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerEncounter.h"
#include "TowerPhone.h"
#include "TowerPieces.h"
#include "WorldScanComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	using SpotId = ETowerSpot;
	using Item = ETowerItem;
	using PageType = ETowerPage;
}

int32 UTowerRun::Put(SpotId Type, FVector Ground, FName Shape, TArray<Item> Contents, float Yaw)
{
	FTowerSpot Spot{Type, Ground, {}, MoveTemp(Contents)};
	if (Type == SpotId::Loose && Shape.IsNone() && !Spot.Loot.IsEmpty())
		Shape = FName(TowerItems::Info(Spot.Loot[0]).Kind);
	if (!Shape.IsNone())
	{
		Spot.Model = PC->Pieces->Create(Shape, Ground, Yaw);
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
	const FTowerFloor& Floor = GetFloor();
	for (const FTowerPlacement& Placement : Floor.Placements)
	{
		const int32 Index = Put(Placement.Type, Placement.Ground, Placement.Shape, Placement.Loot, Placement.Yaw);
		Spots[Index].SoundOffset = Placement.SoundOffset;
	}

	TArray<Item> Extras = Floor.ExtraLoot;
	for (const FTowerDropZone& Zone : Floor.DropZones)
	{
		if (Extras.IsEmpty()) break;
		const float X = Dice.FRandRange(Zone.From.X, Zone.To.X);
		const float Y = Dice.FRandRange(Zone.From.Y, Zone.To.Y);
		const int32 Slot = Dice.RandRange(0, Extras.Num() - 1);
		const TowerSpace::FLink* Link = Zone.LinkId.IsEmpty() ? nullptr : PC->GetSight().FindLink(Zone.LinkId);
		const FVector Drop = Link ? Link->ToFloor(Zone.LinkedPoint) : FVector(X,Y,1);
		Put(SpotId::Loose, Drop, NAME_None, {Extras[Slot]});
		Extras.RemoveAt(Slot);
	}
	SetupFixtures();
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
	case SpotId::Fixture: return FixtureText(Id);
	case SpotId::Loose:
		if (!Spot.Loot.IsEmpty()) return FString(TowerItems::Info(Spot.Loot[0]).Title) + TEXT(" 줍기");
		return {};
	case SpotId::Crate: return Spot.bOpened ? TEXT("남은 물품 줍기") : TEXT("상자 조사");
	case SpotId::Drawer: return Spot.bOpened ? TEXT("남은 물품 줍기") : TEXT("서랍 조사");
	case SpotId::Locked: return TEXT("잠긴 서랍");
	case SpotId::Phone: return bAnswered ? TEXT("다시 전화 걸기") : TEXT("전화 받기");
	case SpotId::Switch: return TEXT("비상벨 울리기");
	case SpotId::Rift: return TEXT("잔상 조사");
	case SpotId::Lift: return GetFloor().Text.LiftAction;
	case SpotId::Exit: return GetFloor().Text.ExitAction;
	}
	return {};
}

int32 UTowerRun::ActionCost(int32 Id) const
{
	if (!InFight() || !Spots.IsValidIndex(Id)) return 0;
	const SpotId Type = Spots[Id].Type;
	if (Type == SpotId::Phone || Type == SpotId::Exit) return 0;
	if (Type == SpotId::Loose) return 1;
	if (Type == SpotId::Fixture) return FixtureCost(Id);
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
	if (FixtureAim != INDEX_NONE) { Hover = FixtureAim; return; }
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
	if (StrikeLeg > 0) return true;
	if (ClickPropAim()) return true;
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
	const FTowerSpotPlan Plan = PlanSpot(Id);
	if (!Plan.bValid)
	{
		Notice(Plan.Reason);
		return;
	}
	if (SpotQuote.SpotId == Id && SpotQuote.bValid && (SpotQuote.MoveAP != Plan.MoveAP ||
		SpotQuote.ActionAP != Plan.ActionAP || !SpotQuote.Destination.Equals(Plan.Destination, 10.)))
	{
		SpotQuote = Plan;
		Notice(TEXT("접근 경로가 달라졌다. 다시 확인하자."));
		return;
	}
	if (Spot.Type == SpotId::Fixture && BeginFixtureAim(Id)) return;
	if (Plan.Distance > 0.f)
	{
		if (!PC->MoveToFloor(Plan.Destination, Plan.ActionAP)) return;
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
	if (Spot.Type == SpotId::Fixture) { UseFixture(Id); return; }
	if (Spot.Type == SpotId::Phone || Spot.Type == SpotId::Exit)
	{
		if (InFight()) { Notice(TEXT("전투를 끝내거나 시야에서 벗어나자.")); return; }
		if (Spot.Type == SpotId::Phone)
		{
			bRinging = false;
			bAnswered = true;
			Change(PageType::Dialogue);
			Call()->Open(Seed, Bag.Has(Item::Memo), Bag.Has(Item::Mirror), FMath::RoundToInt(Sanity), GetFloor().Phone);
		}
		else if (Foes()->ExitBlocked()) Notice(GetFloor().Text.ExitBlocked, true);
		else Change(PageType::Exit);
		return;
	}
	if (Spot.Type == SpotId::Switch)
	{
		if (SignalRemaining > 0.f) { Notice(TEXT("비상벨이 이미 울리고 있다.")); return; }
		SignalRemaining = 15.f;
		Noise(Spot.SoundOrigin(), SignalRemaining, Item::None);
	}
	else if (Spot.Type == SpotId::Lift)
	{
		Notice(GetFloor().Text.LiftHint, true);
		bKnow = true;
		Sound(3);
	}
	else if (Spot.Type == SpotId::Rift) DismissRift(Bag.Has(Item::Mirror));
	else
	{
		if (Spot.Type == SpotId::Locked)
		{
			if (!Bag.Has(Item::Key)) { Notice(GetFloor().Text.Locked); return; }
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
			if (!Spot.bRecovered) ++Collected;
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
	const int32 Dropped = Put(SpotId::Loose, Point, FName(TowerItems::Info(Id).Kind), {Id});
	Spots[Dropped].bRecovered = true;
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
	case Item::Scanner:
		if (Bag.Slots[Selected].Count <= 0 || !PC->GetPawn()) return;
		if (!PC->Sight->StartWorldScan(*PC->GetWorldScan(), PC->GetNavAgentLocation(), *Foes()))
		{
			Notice(PC->GetWorldScan()->IsScanning() ? TEXT("이미 주변을 스캔하고 있다.") : TEXT("범위 안에 스캔할 대상이 없다."));
			return;
		}
		Notice(TEXT("월드스캔   /   가려진 구조물과 적을 감지한다."));
		break;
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
		Notice(GetFloor().Text.Memo, true);
		Change(PageType::Log);
		return;
	case Item::Key: case Item::Mirror:
		for (int32 I = 0; I < Spots.Num(); ++I)
		{
			if (Spots[I].Type != (Id == Item::Key ? SpotId::Locked : SpotId::Rift) ||
				!SpotVisible(I) || FVector::Dist2D(LastFeet, Spots[I].Ground) > Spots[I].Range) continue;
			Change(PageType::Explore);
			Interact(I);
			return;
		}
		Notice(Id == Item::Key ? GetFloor().Text.KeyHint : FString(TEXT("가까이에 비춰 볼 만한 대상이 없다.")));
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
