#include "TowerEncounter.h"
#include "TowerFloor.h"
#include "TowerPieces.h"
#include "TowerPlayerController.h"
#include "TowerRun.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"

#include "CollisionShape.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshPath.h"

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

UTowerEncounter::UTowerEncounter()
{
	static ConstructorHelpers::FObjectFinder<USoundWave> Slide(TEXT("/Game/Tower/Audio/SW_DoorClose"));
	Friction = Slide.Object;
}

void UTowerEncounter::Start(ATowerPlayerController* PC, UTowerPieces* Pieces, int32 Seed)
{
	if (bHeroDying && Player == PC && PC->GetPawn())
	{
		PC->GetPawn()->SetActorEnableCollision(true);
		if (ACharacter* Character = PC->GetCharacter()) Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (Fallen.IsValid()) Fallen->Destroy();
	Fallen.Reset();
	HoveredShove.Reset();
	Motion = TowerMotion::FAction();
	bChargeReady = bNewCooldown = bHeroDying = bDown = bListenerHeardLure = false;
	ChargeCooldown = 0;
	InvestigationLeft = DownTime = FallWeight = FallenAge = 0.f;
	HeroHitAge = -1.f;
	Pieces->ResetHeroPose();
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
	FallWeight = 0.f;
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
		bListenerHeardLure = SoundRemaining > 0.f && Hears(Listener(), SoundOrigin, TowerTactics::AlarmReach);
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
	if (IsLured() && Placement && Placement->Listener.IsSet())
		LastHeard = Placement->Listener.GetValue().GuardPoint;
	bListenerHeardLure = false;
	InvestigationLeft = 0.f;
	if (WalkerTarget == EStimulus::Distraction)
	{
		if (Walker()) LastStimulus = Walker()->GetActorLocation();
		SearchRemaining = 0.f;
		WalkerTarget = EStimulus::Other;
		RoamTrail.Invalidate();
	}
	SoundOrigin = FVector(Point.X, Point.Y, 0);
	SoundRemaining = FMath::Max(0.f, Seconds);
	ListenTrail.Invalidate();
	if (SoundRemaining <= 0.f) return;
	if (bCombat)
	{
		CombatNoise(SoundOrigin, TowerTactics::AlarmReach, EStimulus::Distraction);
		return;
	}
	bListenerHeardLure = Hears(Listener(), SoundOrigin, TowerTactics::AlarmReach);
	// Use the same maximum sound distance as the tactical preview and combat.
	if (Hears(Walker(), SoundOrigin, TowerTactics::AlarmReach, &RoamTrail))
	{
		LastStimulus = SoundOrigin;
		WalkerTarget = EStimulus::Distraction;
		SearchRemaining = Seconds;
	}
}

void UTowerEncounter::InstantNoise(FVector Point, float Reach)
{
	if (!Player || Reach <= 0.f) return;
	if (bCombat)
	{
		CombatNoise(Point, Reach);
		return;
	}
	// An impact is investigable but never replaces a persistent sound source.
	if (!(WalkerTarget == EStimulus::Distraction && SearchRemaining > 0.f)
		&& Hears(Walker(), Point, Reach, &RoamTrail))
	{
		LastStimulus = Point;
		WalkerTarget = EStimulus::Other;
		SearchRemaining = 2.f;
	}
	if (!IsLured() && Hears(Listener(), Point, Reach, &ListenTrail))
	{
		LastHeard = Point;
		InvestigationLeft = 2.f;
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
	if (Player->GetRun()->FurnitureRevision != 0)
	{
		if (FNavMeshPath* Mesh = Path.Path->CastPath<FNavMeshPath>()) Mesh->OffsetFromCorners(16.f);
	}
	for (const FNavPathPoint& Point : Path.Path->GetPathPoints())
	{
		const FVector Next(Point.Location.X, Point.Location.Y, 0);
		if (FVector::Dist2D(From, Next) < .1) continue;
		if (!Player->GetSight().CanTrace(From, Next) ||
			Player->GetRun()->FurnitureBlocks(From, Next, TowerMotion::BodyRadius))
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
		if (!Player->GetSight().CanTrace(From, To) ||
			Player->GetRun()->FurnitureBlocks(From, To, TowerMotion::BodyRadius))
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
	if (bVisible) Art->Animate(Actor, Elapsed, Speed, Trail.Pulse, Pose(Actor));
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
	if (Player->GetSight().CanTrace(From, Point) && !Player->GetRun()->FurnitureBlocks(From, Point, 0.f)) return true;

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
	const bool bTransient = Kind != EStimulus::Distraction;
	const bool bWalkerLured = WalkerTarget == EStimulus::Distraction && SearchRemaining > 0.f;
	if (!(bTransient && bWalkerLured) && Hears(Walker(), WalkerPoint, Reach))
	{
		bWalkerJoined = true;
		LastStimulus = WalkerPoint;
		WalkerTarget = Kind;
		if (Kind == EStimulus::Distraction) SearchRemaining = SoundRemaining;
		RoamTrail.Invalidate();
	}
	if (!(bTransient && IsLured()) && Hears(Listener(), ListenerPoint, Reach))
	{
		bListenerJoined = true;
		if (Kind == EStimulus::Distraction) bListenerHeardLure = true;
		LastHeard = ListenerPoint;
		ListenTrail.Invalidate();
	}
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
	CancelCharge();
	bEscaped = bEscape;
	bCombat = bEnemyTurn = bOpeningReaction = false;
	bWalkerJoined = bListenerJoined = bListenerActing = false;
	bDetected = bHiddenWholePhase = false;
	ActionBudget = 0.f;
	SearchRemaining = 0.f;
	RoamTrail.Invalidate();
	ListenTrail.Invalidate();
}

bool UTowerEncounter::HasMeleeLine(FVector From, FVector To) const
{
	if (!Player || !Player->GetSight().CanTrace(From, To) || Player->GetRun()->FurnitureBlocks(From, To, 2.f))
		return false;
	// Tall authored furniture may have physical collision without the wall tag.
	const FVector Chest(0., 0., 108.);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerMelee), false, Player->GetPawn());
	return !GetWorld()->SweepTestByChannel(From + Chest, To + Chest, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(6.f), Query);
}

bool UTowerEncounter::ClearMelee(AActor* Actor, float Range) const
{
	if (!Actor || Actor->IsHidden() || !Player || !Player->GetPawn()) return false;
	const FVector Hero = Player->GetNavAgentLocation();
	const FVector Target = Actor->GetActorLocation();
	return FVector::DistSquared2D(Hero, Target) <= FMath::Square(Range) &&
		Player->IsPointVisible(Target) && HasMeleeLine(Hero, Target);
}

bool UTowerEncounter::CanOpenStrike() const
{
	return !IsBusy() && !bCombat && ClearMelee(Walker(), TowerTactics::MeleeRange)
		&& !InWalkerArc() && !ListenerDetects();
}

bool UTowerEncounter::CanApproachStrike() const
{
	return !IsBusy() && !bCombat && InSight(Walker(), 800.f)
		&& !ClearMelee(Walker(), TowerTactics::MeleeRange)
		&& !InWalkerArc() && !ListenerDetects();
}

bool UTowerEncounter::CanStrike() const
{
	return !IsBusy() && !bEnemyTurn && (bCombat ? ClearMelee(Walker(), TowerTactics::MeleeRange) : CanOpenStrike());
}

bool UTowerEncounter::CanShove() const
{
	return PreviewShove().bValid;
}

bool UTowerEncounter::CanFlash() const
{
	return !IsBusy() && !bEnemyTurn && Stunned == 0 && InSight(Walker(), TowerTactics::SightRange);
}

bool UTowerEncounter::Strike()
{
	if (!CanStrike() || (bCombat && Player->GetRun()->AP < TowerTactics::AttackCost)) return false;
	BeginHit(TowerMotion::EAction::Punch, Walker(), !bCombat);
	return true;
}

bool UTowerEncounter::Flash()
{
	if (!CanFlash()) return false;
	CancelCharge();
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
	if (!bCombat || bEnemyTurn || IsBusy()) return;
	HoveredShove.Reset();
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
	if (bListener)
	{
		ListenTrail.Invalidate();
		return;
	}
	bNewCooldown = false;
	RoamTrail.Invalidate();
	const int32 RiseCost = TowerMotion::StandCost(EnemyAP(), bDown);
	if (RiseCost > 0)
	{
		ActionBudget -= RiseCost;
		bDown = false;
		Delay = .5f;
	}
	else if (bChargeReady)
	{
		BeginCharge();
	}
	else if (PrepareCharge())
	{
		ActionBudget = 0.f;
		Delay = .48f;
	}
}

void UTowerEncounter::FinishTurn()
{
	if (!bListenerActing)
	{
		ChargeCooldown = TowerMotion::RemainingCooldown(ChargeCooldown, bNewCooldown);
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
	const bool bCanHit = (!bListener || !IsLured()) &&
		ClearMelee(Actor, bListener ? TowerTactics::ListenerRange : TowerTactics::HitRange);
	if (bCanHit && EnemyAP() >= int32(HitCost))
	{
		BeginHit(bListener ? TowerMotion::EAction::Listener : TowerMotion::EAction::Claw, Actor);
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
	// Sight can pass over a fallen cabinet. Brake for a swing only when
	// the walker can also reach across the remaining distance.
	if (!bListener && Gap <= TowerTactics::HitRange + Limit &&
		InSight(Actor, TowerTactics::PursuitRange) && HasMeleeLine(Actor->GetActorLocation(), Goal))
		Limit = FMath::Min(Limit, Gap - TowerTactics::HitRange + 1.f);
	const float Travel = Advance(Actor, Trail, Goal, Limit);
	ActionBudget -= Travel / 100.f;
	Stalled = Travel > 0.f ? 0.f : Stalled + Delta;
	if (Travel > 0.f) UpdateContact();
	return Travel > 0.f ? 1.f : 0.f;
}

float UTowerEncounter::Patrol(float Delta)
{
	if (bDown) return 0.f;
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
		if (WalkerTarget != EStimulus::Distraction) SearchRemaining -= Delta;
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
	const FVector Goal = IsLured() ? SoundOrigin :
		(InvestigationLeft > 0.f ? LastHeard : Placement->Listener.GetValue().GuardPoint);
	InvestigationLeft = FMath::Max(0.f, InvestigationLeft - Delta);
	const float Pace = IsLured() ? 1.f : .65f;
	return Advance(Listener(), ListenTrail, Goal, TowerEncounter::GuardSpeed * Pace * Delta) > 0.f ? Pace : 0.f;
}

TowerMotion::FPose TowerMotion::FallenPose(float FallenStart, float FallenAge)
{
	FPose Body;
	Body.DeathAlpha = FMath::Clamp(FallenAge / Collapse, 0.f, 1.f);
	const float Progress = FMath::SmoothStep(0.f, Collapse, FallenAge);
	Body.Fall = FMath::Lerp(FallenStart, 1.f, Progress);
	// Start recoil at zero even mid-fall. A grounded walker has no drop left.
	Body.Flinch = (1.f - FallenStart) * FMath::Max(0.f, FMath::Sin(Progress * UE_PI));
	return Body;
}

void UTowerEncounter::Present(float DeltaSeconds, float WalkerSpeed, float ListenerSpeed)
{
	Elapsed += DeltaSeconds;
	Impact = FMath::Max(0.f, Impact - DeltaSeconds * 3.5f);
	if (Walker()) Animate(Walker(), RoamTrail, DeltaSeconds, WalkerSpeed);
	if (Listener()) Animate(Listener(), ListenTrail, DeltaSeconds, ListenerSpeed);
	if (AActor* Corpse = Fallen.Get())
	{
		// Continue to obey the current door mask during a transition shot.
		const bool bVisible = Player->IsPointVisible(Corpse->GetActorLocation());
		if (Corpse->IsHidden() == bVisible) Corpse->SetActorHiddenInGame(!bVisible);
		if (bVisible)
		{
			const TowerMotion::FPose Body = TowerMotion::FallenPose(FallenStart, FallenAge);
			Art->Animate(Corpse, Elapsed, 0.f, 0.f, Body);
		}
	}
}

void UTowerEncounter::AdvanceSound(float DeltaSeconds)
{
	if (bCombat && !bEnemyTurn) return;
	SoundRemaining = FMath::Max(0.f, SoundRemaining - DeltaSeconds);
	if (WalkerTarget == EStimulus::Distraction)
		SearchRemaining = FMath::Min(SearchRemaining, SoundRemaining);
}

void UTowerEncounter::Step(float DeltaSeconds)
{
	if (!Player || !Player->GetPawn()) return;
	if (!bCombat && !IsBusy())
	{
		if (WalkerSees(TowerTactics::SightRange)) EnterCombat(EOpening::Spotted);
		else if (ListenerDetects()) EnterCombat(EOpening::Listener);
	}

	if (bChargeReady && (!Walker() || !Walker()->GetActorLocation().Equals(ChargeOrigin, .1)))
		CancelCharge();
	const bool bLocked = IsBusy();
	AdvanceFalls(DeltaSeconds);
	if (bLocked)
	{
		AdvanceMotion(DeltaSeconds);
		if (bCombat && !bHeroDying)
		{
			UpdateContact();
			if (!IsBusy() && !bWalkerJoined && !bListenerJoined) Disengage(false);
		}
		Present(DeltaSeconds, Motion.Kind == TowerMotion::EAction::Charge ? 1.f : 0.f);
		return;
	}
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
