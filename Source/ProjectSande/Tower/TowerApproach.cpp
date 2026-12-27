#include "TowerRun.h"

#include "TowerEncounter.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"

namespace TowerApproach
{
	bool Occupied(const AActor* Actor, FVector Point)
	{
		return Actor && FVector::DistSquared2D(Actor->GetActorLocation(), Point) < 90. * 90.;
	}

	bool Visible(const ATowerPlayerController& PC, const AActor* Actor)
	{
		return Actor && !Actor->IsHidden() && PC.IsPointVisible(Actor->GetActorLocation());
	}

	bool Changed(const FTowerAttackPlan& A, const FTowerAttackPlan& B)
	{
		if (!A.bValid) return false;
		if (A.Enemy != B.Enemy || A.bFree != B.bFree || A.MoveAP != B.MoveAP || A.Path.Num() != B.Path.Num()) return true;
		// Small drift from a patrolling target should not force repeated clicks.
		const double Tolerance = B.bFree ? 25. : 5.;
		for (int32 I = 1; I < A.Path.Num(); ++I)
			if (!A.Path[I].Equals(B.Path[I], Tolerance)) return true;
		return false;
	}
}

// Only project and price here. Movement and attacks start after the click is revalidated.
bool UTowerRun::SelectApproach(FVector Center, float Radius, FTowerApproach& Out, int32 SpotId) const
{
	const bool bAttack = SpotId == INDEX_NONE;
	const FVector Start = PC->GetNavAgentLocation();
	const FVector Facing = PC->GetPawn()->GetActorForwardVector();
	const FVector Toward = (Start - Center).GetSafeNormal2D();
	const AActor* Walker = Foes()->Walker();
	const AActor* Listener = Foes()->Listener();
	const bool bCheckWalker = TowerApproach::Visible(*PC, Walker);
	const bool bCheckListener = TowerApproach::Visible(*PC, Listener);
	double Best = BIG_NUMBER, BestTurn = BIG_NUMBER;
	auto Evaluate = [&](FVector Desired)
	{
		Desired.Z = Start.Z;
		if (FVector::Dist2D(Start, Desired) > Best + 35. || !PC->IsPointVisible(Desired)) return;
		const auto Route = PC->FindRoute(Desired);
		if (!Route.IsValid() || Route->GetPathPoints().IsEmpty()) return;
		const FVector End = Route->GetEndLocation();
		const double Gap = FVector::Dist2D(End, Center);
		if (Gap > (bAttack ? 180. + UE_DOUBLE_KINDA_SMALL_NUMBER : Radius - 9.) ||
			(bAttack && Gap < 125. - UE_DOUBLE_KINDA_SMALL_NUMBER) ||
			!(bAttack ? Foes()->HasMeleeLine(End, Center) : PC->GetSight().CanTrace(End, Center)) ||
			(bCheckWalker && TowerApproach::Occupied(Walker, End)) ||
			(bCheckListener && TowerApproach::Occupied(Listener, End))) return;
		double Cm = 0.;
		FVector From = Start;
		for (const FNavPathPoint& Node : Route->GetPathPoints())
		{
			const FVector To = Node.Location;
			const double Length = FVector::Dist2D(From, To);
			Cm += Length;
			if (Cm > Best + .01 || !PC->GetSight().CanTrace(From, To)) return;
			const int32 Samples = FMath::Max(1, FMath::CeilToInt32(Length / 20.));
			for (int32 I = 1; I <= Samples; ++I)
				if (!PC->IsPointVisible(FMath::Lerp(From, To, double(I) / Samples))) return;
			From = To;
		}
		const double Turn = 1. - FVector::DotProduct(Facing, (Center - End).GetSafeNormal2D());
		if (FMath::Abs(Cm - Best) <= .01 && Turn >= BestTurn - 1.e-6) return;
		Best = Cm;
		BestTurn = Turn;
		Out.Destination = End;
		Out.Distance = float(Cm);
		Out.MoveAP = PathCost(Out.Distance);
		Out.Path.Reset();
		Out.Path.Add(Start);
		for (const FNavPathPoint& Node : Route->GetPathPoints())
			if (!Node.Location.Equals(Out.Path.Last(), .01)) Out.Path.Add(Node.Location);
	};
	if (!bAttack && Spots[SpotId].Type == ETowerSpot::Fixture)
	{
		Evaluate(FixtureApproach(SpotId));
		if (!Out.Path.IsEmpty()) return true;
	}
	const double Rings[] = {bAttack ? 180. : Radius * .82, bAttack ? 152. : Radius * .53, bAttack ? 125. : Radius * .18};
	for (const double Ring : Rings)
		for (int32 I = 0; I < 16; ++I)
			Evaluate(Center + Toward.RotateAngleAxis(I * 22.5, FVector::UpVector) * Ring);
	return !Out.Path.IsEmpty();
}

FTowerAttackPlan UTowerRun::PlanAttack() const
{
	FTowerAttackPlan Plan;
	AActor* Enemy = Foes()->Walker();
	if (!CanAim() || !TowerApproach::Visible(*PC, Enemy) || Foes()->WalkerHP() <= 0)
	{
		Plan.Reason = TEXT("공격 가능한 대상이 없다.");
		return Plan;
	}
	Plan.Enemy = Enemy;
	Plan.bFree = !InFight();
	Plan.AttackAP = Plan.bFree ? 0 : TowerTactics::AttackCost;
	Plan.Destination = PC->GetNavAgentLocation();
	if (!Foes()->CanStrike())
	{
		if (Plan.bFree && !Foes()->CanApproachStrike())
		{
			Plan.Reason = TEXT("미발각 상태에서 8m 이내로 접근하자.");
			return Plan;
		}
		if (!SelectApproach(Enemy->GetActorLocation(), TowerTactics::MeleeRange, Plan))
		{
			Plan.Reason = TEXT("보이는 범위에 공격할 자리가 없다.");
			return Plan;
		}
	}
	const int32 Missing = Plan.MoveAP + Plan.AttackAP - AP;
	if (!Plan.bFree && Missing > 0)
		Plan.Reason = FString::Printf(TEXT("공격까지 %d AP 부족"), Missing);
	else Plan.bValid = true;
	return Plan;
}

FTowerSpotPlan UTowerRun::PlanSpot(int32 Id) const
{
	FTowerSpotPlan Plan;
	if (!SpotVisible(Id)) return Plan;
	const FTowerSpot& Spot = Spots[Id];
	Plan.SpotId = Id;
	Plan.ActionAP = ActionCost(Id);
	Plan.Destination = PC->GetNavAgentLocation();
	if (InFight() && (Spot.Type == ETowerSpot::Phone || Spot.Type == ETowerSpot::Exit))
	{
		Plan.Reason = TEXT("전투 중에는 사용할 수 없다.");
		return Plan;
	}
	if (Spot.Type == ETowerSpot::Fixture)
	{
		const auto Fixture = PreviewFixture(Id);
		if (!Fixture.bValid) { Plan.Reason = Fixture.Reason; return Plan; }
	}
	if (Spot.Type == ETowerSpot::Switch && SignalRemaining > 0.f)
	{
		Plan.Reason = TEXT("비상벨이 이미 울리고 있다.");
		return Plan;
	}
	if (!Spot.Loot.IsEmpty())
	{
		FTowerPack After = Bag;
		if (Spot.Type == ETowerSpot::Locked)
		{
			if (!After.Has(ETowerItem::Key)) { Plan.Reason = GetFloor().Text.Locked; return Plan; }
			After.Take(ETowerItem::Key);
		}
		if (!Spot.Loot.ContainsByPredicate([&](ETowerItem Item) { return After.Add(Item); }))
		{
			Plan.Reason = TEXT("가방에 빈칸이 없다. Tab 키로 가방을 정리하자.");
			return Plan;
		}
	}
	if (FVector::Dist2D(Plan.Destination, Spot.Ground) > Spot.Range && !SelectApproach(Spot.Ground, Spot.Range, Plan, Id))
	{
		Plan.Reason = TEXT("다가갈 수 있는 길이 없다.");
		return Plan;
	}
	const int32 Missing = Plan.MoveAP + Plan.ActionAP - AP;
	if (InFight() && Missing > 0) Plan.Reason = FString::Printf(TEXT("조작까지 %d AP 부족"), Missing);
	else Plan.bValid = true;
	return Plan;
}

bool UTowerRun::CanAttack() const
{
	return CanAim() && Target == ETowerItem::None && FixtureAim == INDEX_NONE && AttackQuote.bValid &&
		AttackQuote.Enemy.Get() == Foes()->Walker() && TowerApproach::Visible(*PC, Foes()->Walker());
}

void UTowerRun::RefreshPlans(float Delta)
{
	if (!CanAim() || StrikeLeg > 0 || Target != ETowerItem::None)
	{
		AttackQuote = {};
		SpotQuote = {};
		QuoteAP = -1;
		return;
	}
	QuoteDelay -= Delta;
	int32 SpotId = Hover;
	FVector2D Mouse;
	if (FixtureAim == INDEX_NONE && PC->ReadPointer(Mouse))
	{
		for (int32 I = Buttons.Num() - 1; I >= 0; --I)
		{
			const FTowerButton& Button = Buttons[I];
			if (Button.Page != Page || !Button.Bounds.IsInside(Mouse)) continue;
			SpotId = Button.Action == ETowerAction::Interact
				? (Button.Index == INDEX_NONE ? Nearest() : Button.Index) : INDEX_NONE;
			break;
		}
	}
	if (!SpotVisible(SpotId)) SpotId = INDEX_NONE;
	const AActor* Enemy = Foes()->Walker();
	const bool bVisible = TowerApproach::Visible(*PC, Enemy);
	const FVector At = bVisible ? Enemy->GetActorLocation() : FVector::ZeroVector;
	const AActor* Listener = Foes()->Listener();
	const FVector Other = TowerApproach::Visible(*PC, Listener) ? Listener->GetActorLocation() : FVector::ZeroVector;
	const uint32 Revision = PC->RouteRevision();
	const bool bChanged = QuoteAP != AP || QuoteRevision != Revision || !QuoteOrigin.Equals(LastFeet, 1.) ||
		SpotQuote.SpotId != SpotId || AttackQuote.Enemy.Get() != (bVisible ? Enemy : nullptr);
	if (!bChanged && (QuoteDelay > 0.f || (QuoteEnemy.Equals(At, 1.) && QuoteListener.Equals(Other, 1.) &&
		SpotId == INDEX_NONE && (!bVisible || InFight())))) return;
	QuoteDelay = .12f;
	QuoteOrigin = LastFeet;
	QuoteRevision = Revision;
	QuoteAP = AP;
	QuoteEnemy = At;
	QuoteListener = Other;
	AttackQuote = bVisible ? PlanAttack() : FTowerAttackPlan{};
	SpotQuote = SpotId != INDEX_NONE ? PlanSpot(SpotId) : FTowerSpotPlan{};
}

void UTowerRun::AttackCommand(int32 Leg)
{
	if (!CanAim() || Leg > 3) return;
	const FTowerAttackPlan Plan = PlanAttack();
	const bool bChanged = Leg == 1 && TowerApproach::Changed(AttackQuote, Plan);
	AttackQuote = Plan;
	if (!Plan.bValid || bChanged)
	{
		Notice(!Plan.bValid ? Plan.Reason : TEXT("공격 경로가 바뀌었다. 다시 확인하자."));
		return;
	}
	if (Plan.Distance <= 0.f)
	{
		PC->CancelMove();
		if (!Foes()->Strike()) Notice(TEXT("공격할 수 없다."));
		return;
	}
	if (TowerApproach::Occupied(Foes()->Listener(), Plan.Destination) ||
		!PC->MoveToFloor(Plan.Destination, Plan.AttackAP, true))
	{
		Notice(TEXT("접근할 수 없다. 다른 자리를 선택하자."));
		return;
	}
	StrikeTarget = Plan.Enemy;
	StrikeAim = StrikeTarget->GetActorLocation();
	bPaidApproach = !Plan.bFree;
	StrikeLeg = Leg;
	PC->UpdateWalkSpeed();
}

void UTowerRun::CheckAttackArrival()
{
	const bool bPaid = bPaidApproach;
	AActor* Enemy = StrikeTarget.Get();
	const bool bSame = Enemy && Enemy == Foes()->Walker() && Foes()->WalkerHP() > 0 &&
		bPaid == InFight() && !Foes()->EnemyTurn() && TowerApproach::Visible(*PC, Enemy);
	const bool bMoving = PC->IsMovingOnPath();
	if (bSame && bMoving && (bPaid || Foes()->CanApproachStrike())) return;
	const bool bHit = bSame && Foes()->CanStrike() && (!bPaid || (!bMoving && PC->PathFollower->DidMoveReachGoal()));
	const int32 NextLeg = StrikeLeg + 1;
	const bool bRetry = !bPaid && !bMoving && bSame && NextLeg <= 3 && Foes()->CanApproachStrike() &&
		FVector::Dist2D(Enemy->GetActorLocation(), StrikeAim) >= 20.;
	PC->CancelMove();
	if (bHit && (!bPaid || PointsFor(TowerTactics::AttackCost)) && Foes()->Strike()) return;
	if (bRetry) { AttackCommand(NextLeg); return; }
	Notice(TEXT("접근 공격이 취소됐다."));
}
