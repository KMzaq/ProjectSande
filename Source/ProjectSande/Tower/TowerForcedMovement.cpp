#include "TowerEncounter.h"

#include "TowerPlayerController.h"
#include "TowerRun.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Sound/SoundWave.h"

namespace TowerMotion
{
	static const TCHAR* ObstacleName(const AActor* Actor)
	{
		if (Actor && Actor->ActorHasTag(TEXT("TowerDoor"))) return TEXT("문");
		if (Actor && Actor->ActorHasTag(TEXT("TowerWall"))) return TEXT("벽");
		return TEXT("단단한 가구");
	}
}

TowerMotion::FStop UTowerEncounter::SweepWalker(FVector From, FVector Direction, float Limit,
	bool bCharge, bool bPreview) const
{
	using namespace TowerMotion;
	FStop Stop(Limit);
	const UTowerSightComponent& Sight = Player->GetSight();
	const UTowerRun* Run = Player->GetRun();
	const FVector To = From + Direction * Limit;
	const FVector Center = From + FVector(0., 0., 87.);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TowerForcedMotion), false, Player->GetPawn());
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Center, Center + Direction * Limit, FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeCapsule(BodyRadius, 85.f), Params))
	{
		const AActor* Solid = Hit.GetActor();
		const bool bFloor = Solid && Solid->ActorHasTag(TEXT("TowerFloor"));
		const bool bHidden = bPreview && !Player->IsPointVisible(From + Direction * Hit.Distance);
		Stop.Offer(bFloor ? EHit::FloorEdge : EHit::Solid, Hit.Distance, Hit.Distance - 2.f,
			bFloor ? TEXT("바닥 경계") : ObstacleName(Solid), bHidden);
	}
	// Keep the floor's physical wall and door rule even for a tagged panel
	// whose collision response is temporarily disabled during a slide.
	if (!Sight.CanTrace(From, From + Direction * Stop.Travel))
	{
		const FVector Face = Sight.ClipFloorRay(From, Direction, Stop.Travel);
		const float Gap = FMath::Max(0.f, float(FVector::Dist2D(From, Face)) + 2.f - BodyRadius);
		Stop.Offer(EHit::Solid, Gap, Gap - 2.f, TEXT("벽·문"), bPreview && !Player->IsPointVisible(Face));
	}

	// The furniture registry changes synchronously, even before collision
	// proxies and Recast tiles finish rebuilding.
	if (Run->FurnitureBlocks(From, To, BodyRadius))
	{
		float Free = 0.f, Blocked = Limit;
		for (int32 I = 0; I < 16; ++I)
		{
			const float Mid = (Free + Blocked) * .5f;
			if (Run->FurnitureBlocks(From, From + Direction * Mid, BodyRadius)) Blocked = Mid;
			else Free = Mid;
		}
		Stop.Offer(EHit::Solid, Blocked, Free - 2.f, TEXT("가구"),
			bPreview && !Player->IsPointVisible(From + Direction * Free));
	}

	if (AActor* Other = Listener())
	{
		const FVector Delta = Other->GetActorLocation() - From;
		const double Along = FVector::DotProduct(Delta, Direction);
		const double SideSquared = Delta.SizeSquared2D() - Along * Along;
		const bool bHidden = Other->IsHidden() || !Player->IsPointVisible(Other->GetActorLocation());
		if (!(bPreview && bHidden) && Along > 0. && SideSquared < 90. * 90.)
		{
			const float Ahead = FirstBody(Along, SideSquared, 90.);
			Stop.Offer(EHit::Other, Ahead, Ahead, TEXT("청취자"), bHidden);
		}
	}

	// The feet, not the player's capsule extent, must be within the warning.
	// A miss right by the endpoint also needs a non-overlapping resting place.
	const FVector Hero = Player->GetNavAgentLocation();
	const FVector Offset = Hero - From;
	const double HeroAlong = FVector::DotProduct(Offset, Direction);
	const double HeroSideSq = Offset.SizeSquared2D() - HeroAlong * HeroAlong;
	if (bCharge)
	{
		if (HeroAlong <= Limit + .0001 && InChargeBand(HeroAlong, HeroSideSq) && Sight.CanTrace(From, Hero)
			&& !Run->FurnitureBlocks(From, Hero, 1.f))
		{
			const float Body = FirstBody(HeroAlong, HeroSideSq, HeroSeparation);
			Stop.Offer(EHit::Hero, Body, Body, TEXT("명중"));
		}
	}
	float WaterDistance = 0.f;
	if (Run->WaterEntry(From, To, WaterDistance))
		Stop.Offer(EHit::Water, WaterDistance, WaterDistance, TEXT("물웅덩이"),
			bPreview && !Player->IsPointVisible(From + Direction * WaterDistance));

	// Recast erodes walkable polygons by the agent radius. The capsule may
	// touch solid geometry just past that inset. Price an actual impact by
	// its original distance but never place the walker outside the mesh.
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Nav ? Nav->GetNavDataForProps(Player->GetNavAgentPropertiesRef(), From) : nullptr;
	FVector End = From;
	FNavigationRaycastAdditionalResults Result;
	if (!Data)
	{
		Stop = FStop(0.f);
		Stop.Offer(EHit::FloorEdge, 0.f, 0.f, TEXT("바닥 경계"));
		return Stop;
	}
	const FVector Destination = From + Direction * Stop.Travel;
	if (Stop.Travel > 0.f && Data->Raycast(From, Destination, End, &Result, Data->GetDefaultQueryFilter(), Player.Get()))
	{
		const float Edge = float(FVector::Dist2D(From, End));
		bool bInset = Stop.Hit == EHit::Solid && Stop.Distance <= Edge + 28.f;
		// A wall near a real drop is not a collision. The short gap between
		// the nav inset and the contact point must still have solid floor.
		const int32 Samples = FMath::Max(1, FMath::CeilToInt((Stop.Distance - Edge) / 5.f));
		for (int32 I = 1; bInset && I <= Samples; ++I)
		{
			const FVector Feet = From + Direction * FMath::Lerp(Edge, Stop.Distance, float(I) / Samples);
			FHitResult Floor;
			bInset = GetWorld()->LineTraceSingleByChannel(Floor, Feet + FVector(0, 0, 12), Feet - FVector(0, 0, 32),
				ECC_Visibility, Params) && Floor.GetActor() && Floor.GetActor()->ActorHasTag(TEXT("TowerFloor"));
		}
		if (bInset)
			Stop.Travel = FMath::Min(Stop.Travel, FMath::Max(0.f, Edge - 2.f));
		else Stop.Offer(EHit::FloorEdge, Edge, Edge - 2.f, TEXT("바닥 경계"));
	}
	else if (Stop.Travel > 0.f && !Result.bIsRayEndInCorridor)
	{
		Stop = FStop(0.f);
		Stop.Offer(EHit::FloorEdge, 0.f, 0.f, TEXT("통로 없음"));
	}
	if (bCharge) KeepHeroClear(Stop, HeroAlong, HeroSideSq);

	// A push ends as soon as the walker leaves the visible area. A committed
	// charge follows its remembered line even when the player cannot see it.
	if (!bCharge)
	{
		float Prev = 0.f;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Stop.Travel / 6.f));
		for (int32 I = 1; I <= Steps; ++I)
		{
			float Bound = Stop.Travel * I / Steps;
			if (Player->IsPointVisible(From + Direction * Bound)) { Prev = Bound; continue; }
			for (int32 J = 0; J < 8; ++J)
			{
				const float Mid = (Prev + Bound) * .5f;
				if (Player->IsPointVisible(From + Direction * Mid)) Prev = Mid;
				else Bound = Mid;
			}
			Stop.Offer(EHit::Hidden, Prev, Prev, TEXT("시야 끝"), true);
			break;
		}
	}
	return Stop;
}

bool UTowerEncounter::PlanPush(TowerMotion::FAction& Out, bool bPreview) const
{
	using namespace TowerMotion;
	if (!bCombat || bEnemyTurn || IsBusy() || !ClearMelee(Walker(), TowerTactics::MeleeRange)) return false;
	Out.Kind = EAction::Shove;
	Out.Opponent = Walker();
	Out.Start = Walker()->GetActorLocation();
	Out.Direction = (Out.Start - Player->GetNavAgentLocation()).GetSafeNormal2D();
	if (Out.Direction.IsNearlyZero()) return false;
	Out.Stop = SweepWalker(Out.Start, Out.Direction, TowerTactics::ShoveDistance, false, bPreview);
	Out.Revision = Player->GetSight().GetBlockerRevision();
	return Out.Stop.CanPush();
}

FTowerPushPreview UTowerEncounter::PreviewShove() const
{
	TowerMotion::FAction Plan;
	FTowerPushPreview Result;
	Result.bValid = PlanPush(Plan, true);
	Result.Start = Plan.Start;
	Result.End = Plan.Start + Plan.Direction * Plan.Stop.Travel;
	if (!Result.bValid)
	{
		Result.Reason = Plan.Opponent.IsValid() ? TEXT("밀어낼 공간이 부족하다.") : TEXT("밀칠 수 있는 대상이 없다.");
		return Result;
	}
	if (Plan.Stop.bPrivate) Result.Obstacle = TEXT("시야 끝");
	else
	{
		Result.Obstacle = Plan.Stop.Hit == TowerMotion::EHit::None ? TEXT("막힘 없음") : Plan.Stop.Obstacle;
		Result.bCollisionNoise = Plan.Stop.Crashes(false);
		Result.Damage = Plan.Stop.WalkerDamage(false, bDown);
		Result.bKnockdown = Plan.Stop.Drops(false, bDown);
	}
	return Result;
}

void UTowerEncounter::RememberShovePreview(const FTowerPushPreview& Preview) const
{
	HoveredShove = Preview;
	HoveredAt = Elapsed;
}

bool UTowerEncounter::Shove()
{
	// Only compare information the player could see. Hidden occupants are
	// checked separately and can never be reported by the prediction.
	const bool bChanged = HoveredShove.IsSet() && Elapsed - HoveredAt < .25f &&
		!HoveredShove.GetValue().Matches(PreviewShove());
	HoveredShove.Reset();
	if (bChanged)
	{
		if (OnNotice) OnNotice(TEXT("밀려날 위치가 바뀌었다. 경로를 확인하고 다시 시도하자."));
		return false;
	}
	TowerMotion::FAction Plan;
	if (!PlanPush(Plan, false))
	{
		if (OnNotice) OnNotice(TEXT("가까이에 밀칠 대상이 없거나 뒤가 막혀 있다."));
		return false;
	}
	CancelCharge();
	Motion = MoveTemp(Plan);
	RoamTrail.Invalidate();
	Player->GetPawn()->SetActorRotation(Motion.Direction.Rotation());
	Walker()->SetActorRotation((-Motion.Direction).Rotation());
	Player->GetRun()->SyncHeroPose();
	Player->GetRun()->PlayImpact(.65f);
	CombatNoise(Player->GetNavAgentLocation(), TowerTactics::ShoveNoise);
	return true;
}

bool UTowerEncounter::PrepareCharge()
{
	using namespace TowerMotion;
	if (!Walker() || !bWalkerJoined || Stunned > 0 || bDazed || bDown || !WalkerSees(TowerTactics::SightRange)) return false;
	const FVector From = Walker()->GetActorLocation();
	const FVector Delta = Player->GetNavAgentLocation() - From;
	const double Gap = Delta.Size2D();
	if (!CanPrepare(ActionBudget, Gap, bOpeningReaction, bDown, ChargeCooldown)) return false;
	const FVector Aim = Delta.GetSafeNormal2D();
	const FStop Stop = SweepWalker(From, Aim, float(Gap), true, false);
	if (Stop.Hit != EHit::Hero) return false;

	ChargeOrigin = From;
	ChargeDirection = Aim;
	bChargeReady = true;
	Walker()->SetActorRotation(Aim.Rotation());
	if (Friction) UGameplayStatics::PlaySound2D(this, Friction, .52f, .58f);
	if (OnNotice) OnNotice(TEXT("배회자가 몸을 낮췄다. 다음 차례에 돌진한다."));
	return true;
}

bool UTowerEncounter::ChargeLine(FVector& StartPoint, FVector& EndPoint) const
{
	if (!bChargeReady) return false;
	// Origin and direction were visible at preparation. Do not track either
	// actor or disclose subsequent obstacles when the line of sight changes.
	StartPoint = ChargeOrigin;
	EndPoint = ChargeOrigin + ChargeDirection * TowerMotion::ChargeRange;
	return true;
}

void UTowerEncounter::CancelCharge()
{
	if (!bChargeReady) return;
	bChargeReady = false;
	ChargeCooldown = 2;
	bNewCooldown = bEnemyTurn && !bListenerActing;
}

void UTowerEncounter::BeginCharge()
{
	using namespace TowerMotion;
	CancelCharge();
	if (!Walker() || !Walker()->GetActorLocation().Equals(ChargeOrigin, .1) || Stunned || bDown) return;
	ActionBudget = Delay = 0.f;
	Motion = FAction();
	Motion.Kind = EAction::Charge;
	Motion.Opponent = Walker();
	Motion.Start = ChargeOrigin;
	Motion.Direction = ChargeDirection;
	Motion.Stop = SweepWalker(Motion.Start, Motion.Direction, ChargeRange, true, false);
	Motion.Revision = Player->GetSight().GetBlockerRevision();
}

void UTowerEncounter::AdvanceForce(float Delta)
{
	using namespace TowerMotion;
	if (!Walker() || Walker() != Motion.Opponent.Get())
	{
		Motion = FAction();
		return;
	}
	const bool bCharge = Motion.Kind == EAction::Charge;
	const uint32 Revision = Player->GetSight().GetBlockerRevision();
	if (Revision != Motion.Revision)
	{
		// Doors can finish sliding during a motion. Re-sweep the remaining
		// straight segment only; never turn towards the player's new position.
		const FVector At = Walker()->GetActorLocation();
		const float Advanced = float(FVector::Dist2D(Motion.Start, At));
		const float Rest = FMath::Max(0.f, (bCharge ? ChargeRange : TowerTactics::ShoveDistance) - Advanced);
		Motion.Stop = SweepWalker(At, Motion.Direction, Rest, bCharge, false);
		Motion.Stop.Distance += Advanced;
		Motion.Stop.Travel += Advanced;
		Motion.Revision = Revision;
	}
	Motion.Age += Delta;
	const FStop& Stop = Motion.Stop;
	const float Span = bCharge ? ChargeDuration * Stop.Travel / ChargeRange : ShoveDuration;
	const float Alpha = Span > 0.f ? FMath::Min(Motion.Age / Span, 1.f) : 1.f;
	const float Blend = bCharge ? Alpha : 1.f - FMath::Square(1.f - Alpha);
	const float Traveled = float(FVector::Dist2D(Motion.Start, Walker()->GetActorLocation()));
	const FVector At = Motion.Start + Motion.Direction * FMath::Max(Traveled, Stop.Travel * Blend);
	Walker()->SetActorLocation(At);
	if (Alpha < 1.f) return;
	if (!bCharge) Player->GetRun()->SyncHeroPose(); // Last shove sample before clearing Motion.

	const bool bVisible = Player->IsPointVisible(At);
	if (bVisible) Impact = RoamTrail.Pulse = 1.f;
	if (bCharge) InstantNoise(At, 1200.f);
	else if (Stop.Crashes(false)) InstantNoise(At, 1000.f);
	if (bVisible && Stop.Hit != EHit::Hero && (bCharge || Stop.Crashes(false)))
		Player->GetRun()->PlayImpact(Stop.Crashes(bCharge) ? .72f : .38f);
	if (Stop.Hit == EHit::Hero)
		HitHero(Stop.ChargeDamage(), Motion.Age - Span);
	else if (Stop.Drops(bCharge, bDown))
	{
		HitWalker(Stop.WalkerDamage(bCharge, bDown), true, Motion.Age - Span);
	}
	else if (!bCharge && !Stop.bPrivate && OnNotice)
		OnNotice(FString::Printf(TEXT("배회자를 %.1f m 밀어냈다."), Stop.Travel * .01f));
	Motion = FAction();
}
