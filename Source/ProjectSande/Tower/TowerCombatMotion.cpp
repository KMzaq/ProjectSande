#include "TowerCombatMotion.h"

#include "TowerEncounter.h"
#include "TowerPieces.h"
#include "TowerPlayerController.h"
#include "TowerRun.h"
#include "TowerTactics.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"

namespace TowerMotion
{
	// The hold only changes visual sampling. It cannot move or repeat contact.
	static float PoseTime(float Age, bool bReduced)
	{
		if (bReduced || Age <= Contact) return Age;
		return Contact + FMath::Max(0.f, Age - Contact - .045f) *
			((Recovery - Contact) / (Recovery - Contact - .045f));
	}
}

bool UTowerEncounter::IsBusy() const
{
	return Motion.Kind != TowerMotion::EAction::None ||
		(Fallen.IsValid() && FallenAge < TowerMotion::Collapse) ||
		(HeroHitAge >= 0.f && HeroHitAge < (bHeroDying ? TowerMotion::Collapse : .5f));
}

TowerMotion::FHeroSample UTowerEncounter::HeroMotion(bool bReduced) const
{
	using namespace TowerMotion;
	if (bHeroDying)
		return {EHeroPose::Death, FMath::Clamp(HeroHitAge / Collapse, 0.f, 1.f), HeroHitSource};
	if (HeroHitAge >= 0.f)
		return {EHeroPose::Hit, (PoseTime(Contact + HeroHitAge, bReduced) - Contact) / .5f, HeroHitSource};
	if (Motion.Kind == EAction::Punch)
		return {EHeroPose::Attack, PoseTime(Motion.Age, bReduced) / Recovery};
	if (Motion.Kind == EAction::Shove)
		return {EHeroPose::Shove, FMath::Clamp(Motion.Age / ShoveDuration, 0.f, 1.f), Motion.Direction};
	return {};
}

void UTowerEncounter::BeginHit(TowerMotion::EAction Kind, AActor* Opponent, bool bFree)
{
	Motion = TowerMotion::FAction();
	Motion.Kind = Kind;
	Motion.bFree = bFree;
	Motion.Opponent = Opponent;
	const bool bHero = Kind == TowerMotion::EAction::Punch;
	AActor* Attacker = bHero ? static_cast<AActor*>(Player->GetPawn()) : Opponent;
	Motion.Facing = Attacker->GetActorRotation();
	if (bHero)
	{
		Player->CancelMove();
		Player->GetRun()->SyncHeroPose();
	}
}

void UTowerEncounter::ContactHit()
{
	using namespace TowerMotion;
	AActor* Opponent = Motion.Opponent.Get();
	UTowerRun* Run = Player->GetRun();
	const float Overrun = Motion.Age - Contact;
	if (Motion.Kind == EAction::Punch)
	{
		if (!Opponent || Opponent != Walker() || bEnemyTurn || !ClearMelee(Opponent, TowerTactics::MeleeRange)
			|| Run->HP <= 0 || (Motion.bFree ? bCombat : (!bCombat || Run->AP < TowerTactics::AttackCost)))
		{
			if (OnNotice) OnNotice(TEXT("타격할 수 없다."));
			return;
		}
		if (Motion.bFree) EnterCombat(EOpening::FirstStrike);
		else Run->Pay(TowerTactics::AttackCost);
		Motion.bLanded = true;
		Run->PlayImpact();
		// A listener may join on the last hit. Resolve sound before removing the victim.
		CombatNoise(Player->GetNavAgentLocation(), TowerTactics::StrikeNoise);
		HitWalker(20, false, Overrun);
		return;
	}
	const bool bListener = Motion.Kind == EAction::Listener;
	if (!Opponent || Opponent != (bListener ? Listener() : Walker()) || !bEnemyTurn ||
		!bCombat || bListener != bListenerActing || EnemyAP() < 4 || Run->HP <= 0 ||
		(bListener && IsLured()) ||
		!ClearMelee(Opponent, bListener ? TowerTactics::ListenerRange : TowerTactics::HitRange))
	{
		// Don't retry indefinitely if a moving door cuts the swing short.
		ActionBudget = 0.f;
		return;
	}
	Motion.bLanded = true;
	ActionBudget = bOpeningReaction ? 0.f : FMath::Max(0.f, ActionBudget - 4.f);
	CombatNoise(Player->GetNavAgentLocation(), TowerTactics::StrikeNoise);
	HitHero(bListener ? 26 : 16, Overrun);
}

void UTowerEncounter::HitHero(int32 Damage, float Overrun)
{
	if (bHeroDying || Player->GetRun()->HP <= 0) return;
	Impact = 1.f;
	HeroHitAge = 0.f; // lock input even from inside the damage handler
	const AActor* Attacker = Motion.Opponent.Get();
	HeroHitSource = Attacker ? (Attacker->GetActorLocation() - Player->GetNavAgentLocation()).GetSafeNormal2D()
		: FVector::ZeroVector;
	if (OnDamage) OnDamage(Damage);
	bHeroDying = Player->GetRun()->HP <= 0;
	if (bHeroDying)
	{
		CancelCharge();
		if (ACharacter* Character = Player->GetCharacter()) Character->GetCharacterMovement()->DisableMovement();
		Player->GetPawn()->SetActorEnableCollision(false);
	}
	HeroHitAge = Overrun;
	AdvanceFalls(0.f);
}

void UTowerEncounter::HitWalker(int32 Damage, bool bKnockdown, float Overrun)
{
	AActor* Actor = Walker();
	if (!Actor) return;
	Health = FMath::Max(0, Health - Damage);
	const bool bVisible = Player->IsPointVisible(Actor->GetActorLocation());
	if (bVisible) Impact = RoamTrail.Pulse = 1.f;
	if (Health == 0)
	{
		CancelCharge();
		Actor->SetActorEnableCollision(false);
		if (Fallen.IsValid()) Fallen->Destroy();
		Fallen = Actor;
		FallenAge = Overrun;
		FallenStart = FMath::SmoothStep(0.f, 1.f, FallWeight);
		Roamer.Reset();
		bWalkerJoined = bDown = bDazed = false;
		Stunned = ChargeCooldown = 0;
		DownTime = RecoveryTime = 0.f;
		RoamTrail.Invalidate();
		if (bVisible && OnNotice) OnNotice(TEXT("배회자가 쓰러졌다."));
		AdvanceFalls(0.f);
		return;
	}
	if (bKnockdown)
	{
		CancelCharge();
		if (!bDown) DownTime = 2.f;
		bDown = true;
		RoamTrail.Invalidate();
	}
	if (Damage > 0 && bVisible && OnNotice)
		OnNotice(FString::Printf(TEXT("배회자에게 %d 피해를 입혔다."), Damage));
}

void UTowerEncounter::CabinetHit(FVector SafePosition)
{
	if (!Walker() || !Walker()->SetActorLocation(SafePosition)) return;
	CancelCharge();
	HitWalker(15, true);
}

void UTowerEncounter::AdvanceFalls(float Delta)
{
	using namespace TowerMotion;
	if (HeroHitAge >= 0.f)
	{
		HeroHitAge += Delta;
		if (!bHeroDying && HeroHitAge >= .5f) HeroHitAge = -1.f;
	}
	if (Fallen.IsValid())
	{
		FallenAge += Delta;
		if (FallenAge >= Collapse + 2.f)
		{
			Fallen->Destroy();
			Fallen.Reset();
		}
	}
	if (bDown && !bCombat)
	{
		DownTime = FMath::Max(0.f, DownTime - Delta);
		if (DownTime <= 0.f) bDown = false;
	}
	FallWeight = FMath::FInterpConstantTo(FallWeight, bDown ? 1.f : 0.f, Delta, 3.f);
}

void UTowerEncounter::AdvanceMotion(float Delta)
{
	using namespace TowerMotion;
	if (Motion.Kind == EAction::None) return;
	if (Motion.IsForce())
	{
		AdvanceForce(Delta);
		return;
	}
	Motion.Age += Delta;
	const bool bHero = Motion.Kind == EAction::Punch;
	if (AActor* Other = Motion.Opponent.Get())
	{
		AActor* Hero = Player->GetPawn();
		AActor* Attacker = bHero ? Hero : Other;
		const FVector Aim = (bHero ? Other : Hero)->GetActorLocation() - Attacker->GetActorLocation();
		const FRotator To(0., Aim.Rotation().Yaw, 0.);
		Attacker->SetActorRotation(FMath::Lerp(Motion.Facing, To, FMath::SmoothStep(0.f, .15f, Motion.Age)));
	}
	if (Motion.TakeContact()) ContactHit();
	if (Motion.Age >= Recovery) Motion = FAction();
}

TowerMotion::FPose UTowerEncounter::Pose(const AActor* Actor) const
{
	using namespace TowerMotion;
	FPose Result;
	if (Actor == Walker())
	{
		Result.Fall = FMath::SmoothStep(0.f, 1.f, FallWeight);
		Result.Brace = bChargeReady ? 1.f : Motion.Kind == EAction::Charge ? .72f : 0.f;
	}
	if (Motion.Opponent.Get() != Actor) return Result;
	const float Time = PoseTime(Motion.Age, Player->GetRun()->bReduced);
	if (Motion.Kind == EAction::Claw || Motion.Kind == EAction::Listener)
	{
		Result.Wind = FMath::SmoothStep(0.f, .15f, Time) * (1.f - FMath::SmoothStep(.15f, Contact, Time));
		Result.Swing = FMath::SmoothStep(.15f, Contact, Time) * (1.f - FMath::SmoothStep(.47f, Recovery, Time));
	}
	else if (Motion.Kind == EAction::Punch && Motion.bLanded)
	{
		Result.Flinch = FMath::SmoothStep(Contact, .48f, Time) * (1.f - FMath::SmoothStep(.5f, Recovery, Time));
		Result.LocalSource = Actor->GetActorTransform().InverseTransformVectorNoScale(
			(Player->GetNavAgentLocation() - Actor->GetActorLocation()).GetSafeNormal2D());
	}
	else if (Motion.Kind == EAction::Shove) Result.Flinch = FMath::Sin(Time / ShoveDuration * UE_PI);
	return Result;
}
