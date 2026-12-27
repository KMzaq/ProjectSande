#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerEncounter.h"
#include "TowerPieces.h"
#include "TowerSightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace TowerThrow
{
	// The horizontal wall test is height independent. Other solids are swept in
	// 3D so that a low table can pass underneath the middle of the arc.
	static bool ClearSegment(const ATowerPlayerController& Controller, FVector A, FVector B)
	{
		const FVector Side = FVector::CrossProduct((B - A).GetSafeNormal2D(), FVector::UpVector) * TowerProps::ThrowRadius;
		const auto& Sight = Controller.GetSight();
		if (!Sight.CanTrace(A, B) || !Sight.CanTrace(A + Side, B + Side) || !Sight.CanTrace(A - Side, B - Side))
			return false;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerThrowArc), false, Controller.GetPawn());
		return !Controller.GetWorld()->SweepTestByChannel(A, B, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeSphere(float(TowerProps::ThrowRadius)), Query);
	}
}

void UTowerRun::AimThrow()
{
	if (!Enabled || Page != ETowerPage::Pack || !PointsFor(TowerItems::ThrowCost) ||
		Selected < 0 || Selected >= FTowerPack::Capacity) return;
	const FTowerStack Stack = Bag.Slots[Selected];
	if (Stack.Item == ETowerItem::None || Stack.Count <= 0) return;
	Change(ETowerPage::Explore);
	LastThrow.Reset();
	bThrowing = true;
	Target = Stack.Item;
	NoticeTime = 0.f;
	SyncHeroPose();
}

void UTowerRun::CancelPropAim()
{
	const bool bWasThrowing = bThrowing;
	if (bWasThrowing) Target = ETowerItem::None;
	bThrowing = false;
	LastThrow.Reset();
	FixtureAim = INDEX_NONE;
	// On launch the flight already exists at time zero. Otherwise restore
	// guard or locomotion immediately, including right-click and Escape.
	if (bWasThrowing) SyncHeroPose();
}

void UTowerRun::QuoteThrow(FVector Point, const FTowerPropPreview& Plan) const
{
	if (bThrowing) LastThrow = FThrowQuote{Point, Plan.Cost, Plan.bValid};
}

bool UTowerRun::ClickPropAim()
{
	if (FixtureAim != INDEX_NONE)
	{
		const int32 Id = FixtureAim;
		CancelPropAim();
		TGuardValue<bool> Confirm(bConfirmingFixture, true);
		Interact(Id); // Same plan, budget and arrival validation as the first click.
		return true;
	}
	if (!bThrowing) return false;
	FVector Point;
	if (!PC->CursorFloor(Point)) Notice(TEXT("물건을 던질 수 있는 바닥을 선택하세요."));
	else ThrowAt(Point);
	return true;
}

bool UTowerRun::ClearLanding(FVector Point, ETowerItem Kind, bool bPreview) const
{
	if (!PC->IsPointVisible(Point)) return false;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerThrowFloor), false, PC->GetPawn());
	FHitResult FloorHit;
	if (!GetWorld()->LineTraceSingleByChannel(FloorHit, Point + FVector(0,0,80), Point - FVector(0,0,20),
		ECC_Visibility, Query) || !FloorHit.GetActor() || !FloorHit.GetActor()->ActorHasTag(TEXT("TowerFloor"))
		|| FloorHit.ImpactNormal.Z < .9 || FMath::Abs(FloorHit.ImpactPoint.Z - Point.Z) > 6.) return false;
	if (GetWorld()->OverlapBlockingTestByChannel(FloorHit.ImpactPoint + FVector(0,0,15), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeSphere(13.f), Query)) return false;
	// The handmade actors have no physics shapes. A clear landing at one end of
	// a portal still isn't safe when someone is crossing the other end.
	const auto& Sight = PC->GetSight();
	FBox2D Threshold(ForceInit);
	for (int32 I = 0; I < Sight.DoorCount(); ++I)
	{
		if (!Sight.DoorPortal(I).ExpandBy(13.).IsInsideOrOn(FVector2D(Point))) continue;
		Threshold = Sight.DoorPortal(I).ExpandBy(60.);
		if (Sight.DoorMoving(I) || Threshold.IsInside(FVector2D(PC->GetNavAgentLocation()))) return false;
		break;
	}
	for (const AActor* Actor : {Foes()->Walker(), Foes()->Listener()})
	{
		if (!Actor || (bPreview && (Actor->IsHidden() || !PC->IsPointVisible(Actor->GetActorLocation())))) continue;
		if (Threshold.bIsValid && Threshold.IsInside(FVector2D(Actor->GetActorLocation()))) return false;
		if (FVector::DistSquared2D(Point, Actor->GetActorLocation()) < 55.*55.) return false;
	}
	if ((AlarmTime > 0 && FVector::DistSquared2D(Point, AlarmPoint) < 32.*32. && (!bPreview || PC->IsPointVisible(AlarmPoint))) ||
		Spots.ContainsByPredicate([this, Point, bPreview](const FTowerSpot& Spot)
		{
			return !Spot.bDone && FVector::DistSquared2D(Point, Spot.Ground) < 35.*35.
				&& (!bPreview || PC->IsPointVisible(Spot.Ground));
		})) return false;
	return !TowerItems::Recoverable(Kind) || PC->RouteLength(FloorHit.ImpactPoint) >= 0.f;
}

FTowerPropPreview UTowerRun::PreviewThrow(FVector Point) const
{
	FTowerPropPreview Out;
	auto Fail = [&](const TCHAR* Reason) { Out.Reason = Reason; return Out; };
	if (!Enabled || !PC || !PC->GetPawn() || !bThrowing || !Bag.Has(Target)) return Fail(TEXT("던질 물건을 선택하세요."));
	Out.Cost = InFight() ? TowerItems::ThrowCost : 0;
	Out.Noise = TowerItems::ThrowNoise(Target);
	if (TowerItems::Recoverable(Target)) Out.Effect = TEXT("착지 후 회수 가능");
	else if (Target == ETowerItem::Chalk) Out.Effect = TEXT("분필 표시");
	else Out.Effect = FString::Printf(TEXT("유인 %.0f초"), TowerItems::LureSeconds(Target));
	const FVector Feet = PC->GetNavAgentLocation();
	if (!PC->IsPointVisible(Point)) return Fail(TEXT("보이는 바닥을 선택하세요."));
	Out.End = Point;
	const double Range = FVector::Dist2D(Feet, Point);
	if (Range < TowerProps::MinThrow || Range > TowerProps::MaxThrow) return Fail(TEXT("투척 거리는 0.5~6m입니다."));
	const FVector Hand(Feet.X, Feet.Y, 108.);
	// The sphere comes to rest one centimetre above the floor collision surface.
	TowerProps::Arc(Hand, Point + FVector(0,0,6), Out.Points);
	for (int32 I = 1; I < Out.Points.Num(); ++I)
	{
		if (!TowerThrow::ClearSegment(*PC, Out.Points[I-1], Out.Points[I]))
		{
			Out.Points.SetNum(I, EAllowShrinking::No);
			return Fail(TEXT("던질 궤적이 막혔습니다."));
		}
	}
	if (!ClearLanding(Point, Target, true))
		return Fail(TowerItems::Recoverable(Target) ? TEXT("놓거나 회수할 수 없는 곳입니다.") : TEXT("착지할 빈 공간이 필요합니다."));
	if (Out.Cost > AP) return Fail(TEXT("투척에 2 AP가 필요합니다."));
	Out.bValid = true;
	return Out;
}

bool UTowerRun::ThrowAt(FVector Point)
{
	if (!CanWalk() || PropsBusy() || !bThrowing) return false;
	FTowerPropPreview Plan = PreviewThrow(Point);
	const bool bChanged = LastThrow.IsSet() && (!LastThrow->Point.Equals(Point, 15.) ||
		LastThrow->Cost != Plan.Cost || LastThrow->bValid != Plan.bValid);
	if (LastThrow.IsSet()) QuoteThrow(Point, Plan);
	if (!Plan.bValid) { Notice(Plan.Reason); return false; }
	if (bChanged) { Notice(TEXT("투척 위치나 조건이 달라졌습니다. 다시 확인하세요.")); return false; }
	if (!ClearLanding(Point, Target)) { Notice(TEXT("착지할 빈 공간이 필요합니다.")); return false; }
	if (!PointsFor(Plan.Cost)) return false;
	AActor* Model = PC->Pieces->Create(FName(TowerItems::Info(Target).Kind), Plan.Points[0]);
	if (!Model) { Notice(TEXT("물건을 꺼낼 수 없습니다.")); return false; }
	Flight.Item = Target;
	Flight.Arc = MoveTemp(Plan.Points);
	Flight.Model = Model;
	Flight.Duration = .35f + .3f * float((FVector::Dist2D(Flight.Arc[0], Point) - TowerProps::MinThrow)
		/ (TowerProps::MaxThrow - TowerProps::MinThrow));
	Bag.Take(Target);
	Pay(Plan.Cost);
	CancelPropAim();
	return true;
}

void UTowerRun::StepProps(float Delta)
{
	if (Flight.Item != ETowerItem::None) AdvanceFlight(Delta);
	else if (Tip.Spot != INDEX_NONE) AdvanceTip(Delta);
}

void UTowerRun::AdvanceFlight(float Delta)
{
	Flight.Time += Delta;
	const float Alpha = FMath::Clamp(Flight.Time / Flight.Duration, 0.f, 1.f);
	const int32 Last = Flight.Arc.Num()-1;
	const float Cursor = Last * Alpha;
	const int32 Index = FMath::Min(FMath::FloorToInt(Cursor), Last);
	auto LandUpTo = [&](int32 Limit)
	{
		for (int32 J = Limit; J > 0; --J)
		{
			const FVector Ground(Flight.Arc[J].X, Flight.Arc[J].Y, 1.);
			if (FVector::Dist2D(Ground, Flight.Arc[0]) < TowerProps::MinThrow) break;
			if (ClearLanding(Ground, Flight.Item)) { FinishFlight(Ground); return; }
		}
		FinishFlight(FVector(Flight.Arc[0].X, Flight.Arc[0].Y, 1.));
	};
	// Check every segment crossed, even on a single very long frame. An obstruction
	// that appeared after launch can only shorten the flight.
	for (int32 I = Flight.Reached + 1; I <= FMath::Min(Index+1, Last); ++I)
	{
		if (TowerThrow::ClearSegment(*PC, Flight.Arc[I-1], Flight.Arc[I])) continue;
		LandUpTo(I-1);
		return;
	}
	Flight.Reached = Index;
	if (Index >= Last)
	{
		LandUpTo(Last);
		return;
	}
	if (AActor* Model = Flight.Model.Get())
	{
		const FVector At = FMath::Lerp(Flight.Arc[Index], Flight.Arc[Index+1], double(Cursor - Index));
		Model->SetActorLocationAndRotation(At, FRotator(Alpha * 360., Alpha * 185., 0.));
		Model->SetActorHiddenInGame(!PC->IsPointVisible(At));
	}
}

void UTowerRun::FinishFlight(FVector Ground)
{
	const ETowerItem Item = Flight.Item;
	AActor* Model = Flight.Model.Get();
	if (Flight.Time >= Flight.Duration) SyncHeroPose();
	Flight = FTowerFlight();
	if (Model)
	{
		Model->SetActorLocationAndRotation(Ground, FRotator(0,200,0));
		Model->SetActorHiddenInGame(!PC->IsPointVisible(Ground));
	}
	const float Duration = TowerItems::LureSeconds(Item);
	if (Duration > 0.f)
	{
		Noise(Ground, Duration, Item, INDEX_NONE, Model);
		return;
	}
	if (Item == ETowerItem::Chalk)
	{
		if (Model) Model->Destroy();
		PC->Pieces->Create(TEXT("Mark"), Ground);
	}
	else
	{
		// Reuse the actual projectile, not a second randomly rolled pickup.
		FTowerSpot& Spot = Spots.AddDefaulted_GetRef();
		Spot.Type = ETowerSpot::Loose;
		Spot.Ground = Ground;
		Spot.Loot.Add(Item);
		Spot.Height = 27.f;
		Spot.bRecovered = true;
		Spot.Model = Model ? Model : PC->Pieces->Create(FName(TowerItems::Info(Item).Kind), Ground);
	}
	Foes()->InstantNoise(Ground, TowerItems::ThrowNoise(Item));
	Sound(Item == ETowerItem::Key || Item == ETowerItem::Cell ? 7 : 4, .55f);
}
