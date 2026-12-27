#pragma once

#include "CoreMinimal.h"

class AActor;

struct FTowerPushPreview
{
	bool bValid = false;
	bool bKnockdown = false;
	bool bCollisionNoise = false;
	int32 Damage = 0;
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FString Reason;
	FString Obstacle;

	bool Matches(const FTowerPushPreview& Other) const
	{
		return bValid == Other.bValid && bKnockdown == Other.bKnockdown && bCollisionNoise == Other.bCollisionNoise &&
			Damage == Other.Damage && Obstacle == Other.Obstacle &&
			Start.Equals(Other.Start, 1.) && End.Equals(Other.End, 1.);
	}
};

// Combat clocks and impact rules have no dependency on animation notifies,
// viewports or frame rate. Distances use the centre of the feet in cm.
namespace TowerMotion
{
	inline constexpr float Contact = .4f;
	inline constexpr float Recovery = .9f;
	inline constexpr float Collapse = .8f;
	inline constexpr float ShoveDuration = .25f;
	inline constexpr float ChargeDuration = .6f;
	inline constexpr float ChargeRange = 600.f;
	inline constexpr float ChargeHalfWidth = 45.f;
	inline constexpr float BodyRadius = 36.f;
	inline constexpr double HeroSeparation = 82.; // Minimum centre spacing at the end of a charge.

	enum class EHit { None, Solid, Other, Hero, Water, FloorEdge, Hidden };
	enum class EAction { None, Punch, Claw, Listener, Shove, Charge };

	struct FStop
	{
		EHit Hit = EHit::None;
		float Distance = 0.f;  // Event distance before the safety margin.
		float Travel = 0.f;
		FString Obstacle;
		bool bPrivate = false;

		FStop() = default;
		explicit FStop(float Limit) : Distance(Limit), Travel(Limit) {}

		// Offers are made in priority order (solid, body, water). An event at
		// the exact endpoint beats empty space but never an earlier tie.
		void Offer(EHit Kind, float Along, float Safe, const TCHAR* Label, bool bHidden = false)
		{
			if (Along < 0.f || Along > Distance || (Along == Distance && Hit != EHit::None)) return;
			Hit = Kind;
			Distance = Along;
			Travel = FMath::Clamp(Safe, 0.f, Along);
			Obstacle = Label;
			bPrivate = bHidden;
		}
		bool CanPush() const { return (Distance >= 20.f && Travel > 0.f) || (Hit == EHit::Water && Distance == 0.f); }
		bool Crashes(bool bCharge) const { return Hit == EHit::Solid && (bCharge || Distance >= 50.f); }
		bool Drops(bool bCharge, bool bDown) const { return !bDown && (Crashes(bCharge) || Hit == EHit::Water); }
		int32 WalkerDamage(bool bCharge, bool bDown) const { return !bDown && Crashes(bCharge) ? 10 : 0; }
		int32 ChargeDamage() const { return Hit == EHit::Hero ? 24 : 0; }
	};

	struct FAction
	{
		EAction Kind = EAction::None;
		float Age = 0.f;
		bool bFree = false;
		bool bContact = false;
		bool bLanded = false;
		TWeakObjectPtr<AActor> Opponent;
		FRotator Facing = FRotator::ZeroRotator;
		FVector Start = FVector::ZeroVector;
		FVector Direction = FVector::ZeroVector;
		FStop Stop;
		uint32 Revision = 0;
		bool IsForce() const { return Kind == EAction::Shove || Kind == EAction::Charge; }
		bool TakeContact()
		{
			if (bContact || Age < Contact) return false;
			bContact = true;
			return true;
		}
	};

	inline int32 StandCost(int32 Available, bool bFallen)
	{
		return bFallen && Available >= 2 ? 2 : 0;
	}

	inline bool InChargeBand(double Along, double SideSquared)
	{
		return Along >= 0. && Along <= ChargeRange && SideSquared <= FMath::Square(ChargeHalfWidth);
	}

	// The display actors have no physics body. Intersect an exclusion disc
	// with the entire segment so a large step cannot skip a target.
	inline float FirstBody(double Along, double SideSquared, double Radius)
	{
		return float(FMath::Max(0., Along - FMath::Sqrt(FMath::Max(0., Radius * Radius - SideSquared))));
	}

	// A sidestep can leave the hero outside the hit band but overlapping
	// the resting point. Only discard an impact if we actually stop before it.
	inline void KeepHeroClear(FStop& Stop, double Along, double SideSquared)
	{
		if (Stop.Hit == EHit::Hero || Along < 0. ||
			FMath::Square(Stop.Travel - Along) + SideSquared >= FMath::Square(HeroSeparation)) return;
		const float Safe = FirstBody(Along, SideSquared, HeroSeparation);
		if (Safe < Stop.Travel) Stop = FStop(Safe);
	}

	inline bool CanPrepare(float AP, double Gap, bool bPhone, bool bStandingUp, int32 Cooldown)
	{
		return !bPhone && !bStandingUp && Cooldown == 0 && AP == 8.f && Gap >= 300. && Gap <= ChargeRange;
	}

	inline int32 RemainingCooldown(int32 Turns, bool bStartedThisTurn)
	{
		return bStartedThisTurn ? Turns : FMath::Max(0, Turns - 1);
	}

	// Animation weights are applied to the procedural actor's joints on
	// top of its breathing and foot cycle. None affects the collision origin.
	struct FPose
	{
		float Wind = 0.f;
		float Swing = 0.f;
		float Flinch = 0.f;
		FVector LocalSource = FVector::ForwardVector;
		float Fall = 0.f;
		float Brace = 0.f;
		float DeathAlpha = 0.f; // Linear death progress, independent of knockdown depth.
	};

	FPose FallenPose(float FallenStart, float FallenAge);

	enum class EHeroPose { None, Attack, Hit, Death, Shove, Guard, Throw };

	// A presentation sample, never an action clock or a source of gameplay state.
	struct FHeroSample
	{
		EHeroPose Kind = EHeroPose::None;
		float Alpha = 0.f;
		FVector Direction = FVector::ZeroVector;
	};
}
