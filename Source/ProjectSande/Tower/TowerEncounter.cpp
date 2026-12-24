#include "TowerEncounter.h"
#include "TowerFloor.h"
#include "TowerPieces.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"

#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NavigationData.h"
#include "NavigationSystem.h"

namespace TowerEncounter
{
	constexpr float EnemySpeed = 410.f;
	constexpr float GuardSpeed = 275.f;
	constexpr float HitCost = 4.f;

	void Face(AActor* Actor, FVector Toward)
	{
		if (!Actor) return;
		const FVector Delta = Toward - Actor->GetActorLocation();
		if (!Delta.IsNearlyZero()) Actor->SetActorRotation(FRotator(0, Delta.Rotation().Yaw, 0));
	}
}

void UTowerEncounter::Start(ATowerPlayerController* PC, UTowerPieces* Pieces, int32 Seed)
{
	if (Walker()) Walker()->Destroy();
	if (Listener()) Listener()->Destroy();
	Roamer.Reset();
	Sentry.Reset();
	Player = PC;
	Art = Pieces;
	Placement = &PC->GetSight().GetFloor().Encounter;
	RoamTrail = FTrail();
	ListenTrail = FTrail();
	bCombat = bEnemyTurn = bDazed = false;
	bWalkerJoined = bListenerJoined = bListenerActing = bOpeningReaction = false;
	bEscaped = bHiddenWholePhase = bDetected = false;
	Round = Stunned = ConcealedRounds = 0;
	SearchRemaining = SoundRemaining = Impact = Elapsed = RecoveryTime = 0.f;
	WalkerTarget = EStimulus::Other;
	ActionBudget = Stalled = Delay = 0.f;
	Health = 0;
	if (!Placement->Walker.IsSet()) return;
	const FTowerWalkerPlacement& Route = Placement->Walker.GetValue();
	FRandomStream Random(Seed);
	IdleRemaining = Random.FRandRange(.5f, 2.f);
	bTowardStart = Random.RandRange(0, 1) == 0;
	// One draw for the whole segment preserves the seeded spawn sequence.
	SpawnWalker(Route.SpawnStart + (Route.SpawnEnd - Route.SpawnStart) * Random.FRand());
}

void UTowerEncounter::SpawnWalker(FVector Ground)
{
	const FTowerWalkerPlacement& Route = Placement->Walker.GetValue();
	const FVector Facing = bTowardStart ? Route.PatrolStart - Route.PatrolEnd : Route.PatrolEnd - Route.PatrolStart;
	Roamer = Art->Create(TEXT("Walker"), Ground, float(Facing.Rotation().Yaw));
	Health = Walker() ? 60 : 0;
	if (Walker())
	{
		Walker()->Tags.AddUnique(TEXT("TowerEnemy"));
		Walker()->SetActorHiddenInGame(!Player->IsPointVisible(Ground));
	}
}

void UTowerEncounter::WakeListener()
{
	if (HasListener() || !Art || !Placement || !Placement->Listener.IsSet()) return;
	const FTowerListenerPlacement& Guard = Placement->Listener.GetValue();
	Sentry = Art->Create(TEXT("Listener"), Guard.GuardPoint, Guard.GuardYaw);
	if (Listener())
	{
		Listener()->Tags.AddUnique(TEXT("TowerEnemy"));
		Listener()->SetActorHiddenInGame(!Player->IsPointVisible(Guard.GuardPoint));
		LastHeard = Guard.GuardPoint;
		if (SoundRemaining > 0.f && !Hears(Listener(), SoundOrigin, TowerTactics::AlarmReach)) SoundRemaining = 0.f;
	}
}

void UTowerEncounter::WakeWalker()
{
	if (!Walker() || bCombat) return;
	// Record the phone call's position once. The player can slip away before it arrives.
	LastStimulus = Player->GetNavAgentLocation();
	WalkerTarget = EStimulus::Other;
	SearchRemaining = 19.f;
	RoamTrail.Invalidate();
}

void UTowerEncounter::ProvokeFromPhone()
{
	if (bCombat || !Player || !Player->GetPawn() || !Art || !Placement || !Placement->Walker.IsSet()) return;

	// Check the projected endpoint so navigation cannot move an intrusion out of sight.
	const FVector Hero = Player->GetNavAgentLocation();
	for (const FVector& Spot : Placement->PhoneIntrusions)
	{
		FTrail Approach;
		Plan(Approach, Hero, Spot);
		if (Approach.Points.IsEmpty()) continue;
		const FVector Ground = Approach.Points.Last();
		const double Gap = FVector::Dist2D(Hero, Ground);
		if (Gap <= TowerTactics::HitRange || Gap > TowerTactics::SightRange ||
			!Player->IsPointVisible(Ground) || !Player->GetSight().CanTrace(Ground, Hero) ||
			(Listener() && FVector::Dist2D(Ground, Listener()->GetActorLocation()) < 120.)) continue;

		// A surviving walker keeps its wounds. A dead one leaves room for a new arrival.
		if (!Walker()) SpawnWalker(Ground);
		else if (!Walker()->SetActorLocation(Ground)) continue;
		if (!Walker()) return;
		Walker()->SetActorHiddenInGame(false);
		RoamTrail = FTrail();
		EnterCombat(EOpening::Phone);
		return;
	}
	// A blocked room is safer than spawning the creature on top of the player.
	WakeWalker();
}

void UTowerEncounter::Noise(FVector Point, float Seconds)
{
	SoundOrigin = FVector(Point.X, Point.Y, 0);
	SoundRemaining = FMath::Max(0.f, Seconds);
	ListenTrail.Invalidate();
	if (SoundRemaining <= 0.f) return;
	if (bCombat)
	{
		CombatNoise(SoundOrigin, TowerTactics::AlarmReach, EStimulus::Distraction);
		return;
	}
	if (Listener() && !Hears(Listener(), SoundOrigin, TowerTactics::AlarmReach)) SoundRemaining = 0.f;
	// Use the same maximum sound distance as the tactical preview and combat.
	if (Hears(Walker(), SoundOrigin, TowerTactics::AlarmReach, &RoamTrail))
	{
		LastStimulus = SoundOrigin;
		WalkerTarget = EStimulus::Distraction;
		SearchRemaining = Seconds;
	}
}

void UTowerEncounter::Footstep(FVector Point, float Reach)
{
	if (Reach <= 0.f || !Player || !Player->GetPawn() || bEnemyTurn) return;
	if (bCombat)
	{
		CombatNoise(Point, Reach, EStimulus::Footstep);
		return;
	}

	// A footfall may refresh another footfall, but not a phone call, lure or sighting.
	if (SearchRemaining > 0.f && WalkerTarget != EStimulus::Footstep) return;
	// Reuse any path around a corner when Patrol advances to this fixed point.
	if (!Hears(Walker(), Point, Reach, &RoamTrail)) return;
	LastStimulus = Point;
	WalkerTarget = EStimulus::Footstep;
	SearchRemaining = 2.f;
}

bool UTowerEncounter::ExitBlocked() const
{
	if (!Listener()) return false;
	const FTowerListenerPlacement& Guard = Placement->Listener.GetValue();
	return FVector::Dist2D(Listener()->GetActorLocation(), Guard.GuardPoint) <= Guard.BlockRadius;
}

void UTowerEncounter::TurnDoor(const FBox2D& Portal)
{
	RoamTrail.Invalidate();
	ListenTrail.Invalidate();
	if (bCombat) CombatNoise(FVector(Portal.GetCenter(), 0.), TowerTactics::DoorNoise,
		EStimulus::Other, &Portal);
}

void UTowerEncounter::Plan(FTrail& Trail, FVector From, FVector Goal) const
{
	Trail.Invalidate();
	Trail.Retry = .35f;
	Trail.Destination = Goal;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav) return;
	const ANavigationData* Data = Nav->GetNavDataForProps(Player->GetNavAgentPropertiesRef(), From);
	FNavLocation End;
	// A noise can be close to furniture. Look for reachable floor on the same side of the wall.
	if (!Data || !Nav->ProjectPointToNavigation(Goal, End, FVector(110, 110, 55), Data)
		|| !Player->GetSight().CanTrace(Goal, End.Location)) return;

	FPathFindingQuery Query(this, *Data, From, End.Location);
	Query.SetAllowPartialPaths(false).SetRequireNavigableEndLocation(true);
	const FPathFindingResult Path = Nav->FindPathSync(Query);
	if (!Path.IsSuccessful() || !Path.Path.IsValid() || Path.Path->IsPartial()) return;
	for (const FNavPathPoint& Point : Path.Path->GetPathPoints())
	{
		const FVector Next(Point.Location.X, Point.Location.Y, 0);
		if (FVector::Dist2D(From, Next) < .1) continue;
		if (!Player->GetSight().CanTrace(From, Next))
		{
			Trail.Points.Reset();
			return;
		}
		Trail.Points.Add(Next);
		From = Next;
	}
}

float UTowerEncounter::Advance(AActor* Actor, FTrail& Trail, FVector Goal, float Distance, float Stop) const
{
	FVector From = Actor->GetActorLocation();
	if (FVector::Dist2D(From, Goal) <= Stop) return 0.f;
	if (!Trail.Destination.Equals(Goal, 20.) || (!Trail.Points.IsValidIndex(Trail.Next) && Trail.Retry <= 0.f))
	{
		Plan(Trail, From, Goal);
	}

	float Moved = 0.f;
	while (Trail.Points.IsValidIndex(Trail.Next) && Moved < Distance)
	{
		const FVector Target = Trail.Points[Trail.Next];
		const float Remaining = float(FVector::Dist2D(From, Target));
		const float StepLength = FMath::Min(Distance - Moved, Remaining);
		const FVector To = From + (Target - From).GetSafeNormal2D() * StepLength;
		// A sliding leaf can invalidate the route before Recast has rebuilt its tiles.
		if (!Player->GetSight().CanTrace(From, To))
		{
			Trail.Invalidate();
			break;
		}
		TowerEncounter::Face(Actor, Target);
		Actor->SetActorLocation(To);
		From = To;
		Moved += StepLength;
		if (StepLength < Remaining) break;
		++Trail.Next;
	}
	return Moved;
}

void UTowerEncounter::Animate(AActor* Actor, FTrail& Trail, float Delta, float Speed) const
{
	Trail.Pulse = FMath::Max(0.f, Trail.Pulse - Delta * 2.8f);
	Trail.Retry -= Delta;
	const bool bVisible = Player->IsPointVisible(Actor->GetActorLocation());
	if (Actor->IsHidden() == bVisible) Actor->SetActorHiddenInGame(!bVisible);
	// The hit resolves immediately. Ease only the visible model back to its
	// new ground point so subsequent commands always use its final position.
	if (Trail.Recoil > 0.f)
	{
		Trail.Recoil = FMath::Max(0.f, Trail.Recoil - Delta * 45.f);
		const FVector Visual = Actor->GetActorLocation() + Actor->GetActorForwardVector() * FMath::Square(Trail.Recoil);
		if (!bVisible || Speed > 0.f || !Player->IsPointVisible(Visual)) Trail.Recoil = 0.f;
	}
	if (bVisible) Art->Animate(Actor, Elapsed, Speed, Trail.Pulse, FMath::Square(Trail.Recoil));
}

bool UTowerEncounter::InSight(const AActor* Actor, float Range) const
{
	if (!Actor || !Player || !Player->GetPawn()) return false;
	const FVector From = Actor->GetActorLocation();
	const FVector Hero = Player->GetNavAgentLocation();
	return FVector::Dist2D(From, Hero) <= Range && Player->IsPointVisible(From)
		&& Player->GetSight().CanTrace(From, Hero);
}

bool UTowerEncounter::InWalkerArc() const
{
	const FVector ToHero = Player->GetNavAgentLocation() - Walker()->GetActorLocation();
	// Peripheral contact up close, otherwise only the forward arc. The hero's
	// 360-degree vision is independent of the patrol's facing direction.
	return ToHero.SizeSquared2D() <= FMath::Square(TowerTactics::NearRange) ||
		FVector::DotProduct(Walker()->GetActorForwardVector(), ToHero.GetSafeNormal2D()) >= TowerTactics::SightDot;
}

bool UTowerEncounter::WalkerSees(float Range) const
{
	return InSight(Walker(), Range) && InWalkerArc();
}

bool UTowerEncounter::ListenerDetects() const
{
	return !IsLured() && InSight(Listener(), TowerTactics::ListenerRange);
}

bool UTowerEncounter::Hears(AActor* Actor, FVector Point, float Reach, FTrail* Detour) const
{
	if (!Actor) return false;
	FVector From = Actor->GetActorLocation();
	const double Gap = FVector::Dist2D(From, Point);
	if (Gap > Reach) return false;
	if (Player->GetSight().CanTrace(From, Point)) return true;

	// Only a sound event can request a detour. A closed door may block the
	// path even before the navigation tiles have finished rebuilding.
	FTrail Route;
	Plan(Route, From, Point);
	if (Route.Points.IsEmpty()) return false;
	double Length = 0.;
	for (const FVector& Next : Route.Points)
	{
		Length += FVector::Dist2D(From, Next);
		if (Length > Reach) return false;
		From = Next;
	}
	if (Length + FVector::Dist2D(From, Point) > Reach) return false;
	if (Detour)
	{
		Route.Pulse = Detour->Pulse;
		*Detour = MoveTemp(Route);
	}
	return true;
}

void UTowerEncounter::CombatNoise(FVector Point, float Reach, EStimulus Kind, const FBox2D* Portal)
{
	if (!bCombat) return;
	// Both faces of a sliding door emit sound, even before the leaf starts to
	// move. Investigate the door itself, not the operator behind it.
	auto Source = [&](AActor* Actor)
	{
		return Portal && Actor ? UTowerSightComponent::DoorFace(*Portal, Actor->GetActorLocation()) : Point;
	};
	const FVector WalkerPoint = Source(Walker());
	const FVector ListenerPoint = Source(Listener());
	// Keep a ringing lure ahead of incidental movement, even if only one foe heard it.
	const bool bStep = Kind == EStimulus::Footstep;
	const bool bWalkerLured = WalkerTarget == EStimulus::Distraction && SearchRemaining > 0.f;
	if (!(bStep && bWalkerLured) && Hears(Walker(), WalkerPoint, Reach))
	{
		bWalkerJoined = true;
		LastStimulus = WalkerPoint;
		WalkerTarget = Kind;
		if (Kind == EStimulus::Distraction) SearchRemaining = SoundRemaining;
		RoamTrail.Invalidate();
	}
	if (!(bStep && IsLured()) && Hears(Listener(), ListenerPoint, Reach))
	{
		bListenerJoined = true;
		LastHeard = ListenerPoint;
		ListenTrail.Invalidate();
	}
	else if (Kind == EStimulus::Distraction && Listener()) SoundRemaining = 0.f;
	UpdateContact();
}

void UTowerEncounter::UpdateContact()
{
	if (!bCombat) return;
	const bool bWalkerContact = bWalkerJoined ? InSight(Walker(), TowerTactics::PursuitRange)
		: WalkerSees(TowerTactics::SightRange);
	const bool bListenerContact = ListenerDetects();
	// An alarm may predate combat or the listener's arrival on the floor.
	if (IsLured() && !bListenerJoined)
	{
		bListenerJoined = true;
		LastHeard = SoundOrigin;
	}
	if (bWalkerContact)
	{
		bWalkerJoined = true;
		LastStimulus = Player->GetNavAgentLocation();
		WalkerTarget = EStimulus::Other;
	}
	if (bListenerContact)
	{
		bListenerJoined = true;
		LastHeard = Player->GetNavAgentLocation();
	}
	bDetected = bWalkerContact || bListenerContact;
	if (bDetected)
	{
		bHiddenWholePhase = false;
		ConcealedRounds = 0;
	}
}

void UTowerEncounter::EnterCombat(EOpening Reason)
{
	if (bCombat) return;
	bCombat = true;
	bEscaped = false;
	Opening = Reason;
	bWalkerJoined = Reason != EOpening::Listener;
	bListenerJoined = Reason == EOpening::Listener;
	bOpeningReaction = Reason == EOpening::Phone;
	ConcealedRounds = 0;
	Round = 1;
	Player->CancelMove();
	RoamTrail.Invalidate();
	ListenTrail.Invalidate();
	UpdateContact();
	if (bWalkerJoined) TowerEncounter::Face(Walker(), LastStimulus);
	if (bOpeningReaction) BeginEnemyAction(false);
}

const TCHAR* UTowerEncounter::OpeningTitle() const
{
	switch (Opening)
	{
	case EOpening::FirstStrike: return TEXT("선제공격  ·  20 피해");
	case EOpening::Phone: return TEXT("끊긴 전화  ·  역습");
	case EOpening::Listener: return TEXT("들켜 버린 숨소리");
	case EOpening::Flash: return TEXT("섬광 기습");
	default: return TEXT("시선이 마주쳤다");
	}
}

AActor* UTowerEncounter::FocusEnemy() const
{
	if (!bCombat) return nullptr;
	AActor* Actor = ListenerActing() || !bWalkerJoined ? Listener() : Walker();
	if (Actor && !Actor->IsHidden() && Player->IsPointVisible(Actor->GetActorLocation())) return Actor;
	if (!bEnemyTurn && bListenerJoined && Listener() && !Listener()->IsHidden()
		&& Player->IsPointVisible(Listener()->GetActorLocation())) return Listener();
	return nullptr;
}

void UTowerEncounter::Disengage(bool bEscape)
{
	bEscaped = bEscape;
	bCombat = bEnemyTurn = bOpeningReaction = false;
	bWalkerJoined = bListenerJoined = bListenerActing = false;
	bDetected = bHiddenWholePhase = false;
	ActionBudget = 0.f;
	SearchRemaining = 0.f;
	RoamTrail.Invalidate();
	ListenTrail.Invalidate();
}

bool UTowerEncounter::CanOpenStrike() const
{
	return !bCombat && InSight(Walker(), TowerTactics::MeleeRange)
		&& !InWalkerArc() && !ListenerDetects();
}

bool UTowerEncounter::CanApproachStrike() const
{
	return !bCombat && InSight(Walker(), 800.f)
		&& FVector::Dist2D(Walker()->GetActorLocation(), Player->GetNavAgentLocation()) > TowerTactics::MeleeRange
		&& !InWalkerArc() && !ListenerDetects();
}

bool UTowerEncounter::CanStrike() const
{
	return !bEnemyTurn && (bCombat ? InSight(Walker(), TowerTactics::MeleeRange) : CanOpenStrike());
}

bool UTowerEncounter::CanShove() const
{
	return bCombat && !bEnemyTurn && InSight(Walker(), TowerTactics::MeleeRange) && !Walker()->IsHidden();
}

bool UTowerEncounter::CanFlash() const
{
	return !bEnemyTurn && Stunned == 0 && InSight(Walker(), TowerTactics::SightRange);
}

bool UTowerEncounter::Strike()
{
	if (!CanStrike()) return false;
	if (!bCombat) EnterCombat(EOpening::FirstStrike);
	TowerEncounter::Face(Player->GetPawn(), Walker()->GetActorLocation());
	// Even a killing blow can draw another nearby creature into this fight.
	CombatNoise(Player->GetNavAgentLocation(), TowerTactics::StrikeNoise);
	Impact = RoamTrail.Pulse = 1.f;
	Health -= 20;
	if (Health <= 0)
	{
		Walker()->Destroy();
		Roamer.Reset();
		bWalkerJoined = false;
		Stunned = 0;
		bDazed = false;
		if (!bListenerJoined) Disengage(false);
		else UpdateContact();
		if (OnNotice) OnNotice(TEXT("배회자가 쓰러졌다."));
	}
	else if (OnNotice) OnNotice(TEXT("배회자에게 20 피해를 입혔다."));
	return true;
}

bool UTowerEncounter::Shove()
{
	if (!CanShove()) return false;
	const FVector Hero = Player->GetNavAgentLocation();
	const FVector From = Walker()->GetActorLocation();
	const FVector Direction = (From - Hero).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) return false;

	// Display pieces have no collision. Clip the whole segment against the
	// listener's footprint, including when the far endpoint would be clear.
	constexpr double Minimum = 20.;
	double Distance = TowerTactics::ShoveDistance;
	if (Listener())
	{
		const FVector Offset = Listener()->GetActorLocation() - From;
		const double Ahead = FVector::DotProduct(Direction, Offset);
		const double SideSquared = Offset.SizeSquared2D() - Ahead * Ahead;
		constexpr double ClearanceSquared = 90. * 90.;
		if (Ahead > 0. && SideSquared < ClearanceSquared)
			Distance = FMath::Min(Distance, Ahead - FMath::Sqrt(ClearanceSquared - SideSquared));
	}
	if (Distance < Minimum) return false;

	// Sliding doors move before Recast finishes updating. Sweep a body just
	// above the floor against the live geometry, including low furniture.
	const FVector Center = From + FVector(0, 0, 87);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TowerShove), false, Player->GetPawn());
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Center, Center + Direction * Distance, FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 85.f), Params))
	{
		Distance = Hit.Distance - 2.;
		if (Distance < Minimum) return false;
	}

	// A path to the far side of an obstruction would allow a detour. Only
	// accept a straight, continuous stretch of walkable floor.
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Nav ? Nav->GetNavDataForProps(Player->GetNavAgentPropertiesRef(), From) : nullptr;
	if (!Data) return false;
	FVector To = From + Direction * Distance;
	FVector Edge = From;
	FNavigationRaycastAdditionalResults Result;
	if (Data->Raycast(From, To, Edge, &Result, Data->GetDefaultQueryFilter(), Player.Get()))
	{
		Distance = FMath::Min(Distance, FVector::Dist2D(From, Edge) - 2.);
		if (Distance < Minimum) return false;
		To = From + Direction * Distance;
		if (Data->Raycast(From, To, Edge, &Result, Data->GetDefaultQueryFilter(), Player.Get())) return false;
	}
	if (!Result.bIsRayEndInCorridor || !Player->GetSight().CanTrace(From, To) ||
		!Player->IsPointVisible(To) || !Walker()->SetActorLocation(To)) return false;

	RoamTrail.Invalidate();
	RoamTrail.Recoil = FMath::Sqrt(float(Distance));
	Impact = RoamTrail.Pulse = 1.f;
	TowerEncounter::Face(Player->GetPawn(), To);
	TowerEncounter::Face(Walker(), Hero);
	CombatNoise(Hero, TowerTactics::ShoveNoise);
	if (OnNotice) OnNotice(FString::Printf(TEXT("배회자를 %.1f m 밀어냈다."), Distance / 100.));
	return true;
}

bool UTowerEncounter::Flash()
{
	if (!CanFlash()) return false;
	if (!bCombat) EnterCombat(EOpening::Flash);
	TowerEncounter::Face(Player->GetPawn(), Walker()->GetActorLocation());
	bWalkerJoined = true;
	CombatNoise(Player->GetNavAgentLocation(), TowerTactics::FlashNoise);
	Impact = RoamTrail.Pulse = 1.f;
	Stunned = 1;
	bDazed = false;
	RecoveryTime = 3.f;
	return true;
}

int32 UTowerEncounter::EnemyAP() const
{
	return FMath::Max(0, FMath::FloorToInt(ActionBudget + .0001f));
}

void UTowerEncounter::EndTurn()
{
	if (!bCombat || bEnemyTurn) return;
	Player->CancelMove();
	UpdateContact();
	bHiddenWholePhase = !bDetected;
	BeginEnemyAction(!bWalkerJoined);
}

void UTowerEncounter::BeginEnemyAction(bool bListener)
{
	bEnemyTurn = true;
	bListenerActing = bListener;
	const bool bSkip = !bListener && Stunned > 0;
	ActionBudget = bListener ? 6.f : (bSkip ? 0.f : (bDazed ? 4.f : 8.f));
	Stalled = 0.f;
	Delay = bSkip ? .7f : .3f;
	if (bListener) ListenTrail.Invalidate();
	else RoamTrail.Invalidate();
}

void UTowerEncounter::FinishTurn()
{
	if (!bListenerActing)
	{
		bDazed = Stunned > 0;
		Stunned = 0;
		RecoveryTime = bDazed ? 2.f : 0.f;
		if (bListenerJoined && !bOpeningReaction)
		{
			BeginEnemyAction(true);
			return;
		}
	}

	bEnemyTurn = bListenerActing = false;
	ActionBudget = 0.f;
	if (bOpeningReaction)
	{
		// A warned phone intrusion can interrupt once before the first full turn.
		bOpeningReaction = false;
		return;
	}
	// Count one uninterrupted enemy phase, never one point per opponent.
	if (bHiddenWholePhase && ++ConcealedRounds >= EscapeRounds)
	{
		Disengage(true);
		return;
	}
	++Round;
}

float UTowerEncounter::TakeEnemyTurn(float Delta)
{
	using namespace TowerEncounter;
	Delay -= Delta;
	if (Delay > 0.f) return 0.f;
	const bool bListener = bListenerActing;
	AActor* Actor = bListener ? Listener() : Walker();
	FTrail& Trail = bListener ? ListenTrail : RoamTrail;
	const bool bCanHit = bListener ? ListenerDetects() : InSight(Actor, TowerTactics::HitRange);
	if (bCanHit && EnemyAP() >= int32(HitCost))
	{
		Face(Actor, Player->GetNavAgentLocation());
		ActionBudget = bOpeningReaction ? 0.f : ActionBudget - HitCost;
		Impact = Trail.Pulse = 1.f;
		Delay = .55f;
		CombatNoise(Player->GetNavAgentLocation(), TowerTactics::StrikeNoise);
		if (OnDamage) OnDamage(bListener ? 26 : 16);
		return 0.f;
	}

	// On losing contact, investigate only the last known point. A decoy is
	// never a source of knowledge about the hero's new position.
	const FVector Goal = bListener ? (IsLured() ? SoundOrigin : LastHeard) : LastStimulus;
	const float Gap = Actor ? float(FVector::Dist2D(Actor->GetActorLocation(), Goal)) : 0.f;
	if (bCanHit || Gap <= 6.f || ActionBudget < .001f || Stalled > .85f)
	{
		FinishTurn();
		return 0.f;
	}

	const float Pace = bListener ? GuardSpeed : EnemySpeed;
	float Limit = FMath::Min(Pace * Delta, ActionBudget * 100.f);
	if (!bListener && InSight(Actor, TowerTactics::PursuitRange))
		Limit = FMath::Min(Limit, Gap - TowerTactics::HitRange + 1.f);
	const float Travel = Advance(Actor, Trail, Goal, Limit);
	ActionBudget -= Travel / 100.f;
	Stalled = Travel > 0.f ? 0.f : Stalled + Delta;
	if (Travel > 0.f) UpdateContact();
	return Travel > 0.f ? 1.f : 0.f;
}

float UTowerEncounter::Patrol(float Delta)
{
	if (Stunned > 0 || bDazed)
	{
		RecoveryTime -= Delta;
		if (RecoveryTime <= 0.f)
		{
			bDazed = Stunned > 0;
			Stunned = 0;
			RecoveryTime = 2.f;
		}
		if (Stunned > 0) return 0.f;
	}
	if (WalkerSees(TowerTactics::PatrolRange))
	{
		LastStimulus = Player->GetNavAgentLocation();
		WalkerTarget = EStimulus::Other;
		SearchRemaining = 4.f;
	}
	if (SearchRemaining > 0.f)
	{
		SearchRemaining -= Delta;
		const float Speed = bDazed ? .3f : .7f;
		return Advance(Walker(), RoamTrail, LastStimulus, TowerEncounter::EnemySpeed * Speed * Delta, 60.f)
			> 0.f ? Speed : 0.f;
	}
	IdleRemaining -= Delta;
	if (IdleRemaining > 0.f) return 0.f;
	const FTowerWalkerPlacement& Route = Placement->Walker.GetValue();
	const FVector Endpoint = bTowardStart ? Route.PatrolStart : Route.PatrolEnd;
	if (FVector::Dist2D(Endpoint, Walker()->GetActorLocation()) <= 12.)
	{
		bTowardStart = !bTowardStart;
		IdleRemaining = 1.8f;
		return 0.f;
	}
	return Advance(Walker(), RoamTrail, Endpoint, 82.f * Delta) > 0.f ? .2f : 0.f;
}

float UTowerEncounter::UpdateListener(float Delta)
{
	const FVector Goal = IsLured() ? SoundOrigin : Placement->Listener.GetValue().GuardPoint;
	const float Pace = IsLured() ? 1.f : .65f;
	return Advance(Listener(), ListenTrail, Goal, TowerEncounter::GuardSpeed * Pace * Delta) > 0.f ? Pace : 0.f;
}

void UTowerEncounter::Present(float DeltaSeconds, float WalkerSpeed, float ListenerSpeed)
{
	Elapsed += DeltaSeconds;
	Impact = FMath::Max(0.f, Impact - DeltaSeconds * 3.5f);
	if (Walker()) Animate(Walker(), RoamTrail, DeltaSeconds, WalkerSpeed);
	if (Listener()) Animate(Listener(), ListenTrail, DeltaSeconds, ListenerSpeed);
}

void UTowerEncounter::Step(float DeltaSeconds)
{
	if (!Player || !Player->GetPawn()) return;
	if (!bCombat)
	{
		if (WalkerSees(TowerTactics::SightRange)) EnterCombat(EOpening::Spotted);
		else if (ListenerDetects()) EnterCombat(EOpening::Listener);
	}

	// Thinking time, pauses and cinematic transitions cannot drain a lure.
	if (!bCombat || bEnemyTurn) SoundRemaining = FMath::Max(0.f, SoundRemaining - DeltaSeconds);
	if (bEnemyTurn && WalkerTarget == EStimulus::Distraction)
		SearchRemaining = FMath::Max(0.f, SearchRemaining - DeltaSeconds);
	float WalkerSpeed = 0.f, ListenerSpeed = 0.f;
	if (bCombat)
	{
		UpdateContact();
		if (bEnemyTurn)
		{
			// TakeEnemyTurn may advance the queue. Animate the actor that actually moved.
			if (bListenerActing) ListenerSpeed = TakeEnemyTurn(DeltaSeconds);
			else WalkerSpeed = TakeEnemyTurn(DeltaSeconds);
		}
	}
	else
	{
		if (Walker()) WalkerSpeed = Patrol(DeltaSeconds);
		if (Listener()) ListenerSpeed = UpdateListener(DeltaSeconds);
	}
	Present(DeltaSeconds, WalkerSpeed, ListenerSpeed);
}
