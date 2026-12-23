#pragma once

#include "CoreMinimal.h"

// Centimetres, shared by action resolution, path pricing and the tactical view.
namespace TowerTactics
{
	inline constexpr int32 ShoveCost = 2;
	inline constexpr int32 GuardCost = 3;
	inline constexpr float ShoveDistance = 200.f;
	inline constexpr float MeleeRange = 185.f;
	inline constexpr float HitRange = 155.f;
	inline constexpr float ListenerRange = 210.f;
	inline constexpr float PatrolRange = 1100.f;
	inline constexpr float SightRange = 650.f;
	inline constexpr float PursuitRange = 950.f;
	inline constexpr float NearRange = 110.f;
	inline constexpr float SightDot = .35f;

	inline constexpr float StrikeNoise = 1200.f;
	inline constexpr float AlarmReach = 3000.f;
	inline constexpr float DoorNoise = 500.f;
	inline constexpr float FlashNoise = 700.f;
	inline constexpr float ShoveNoise = 600.f;
	inline constexpr float StepNoise = 350.f;
	inline constexpr float QuietStepNoise = 80.f;
	inline constexpr float WalkSpeed = 415.f;
	inline constexpr float QuietSpeed = 215.f;

	inline constexpr float CmPerAP(bool bSneaking) { return bSneaking ? 50.f : 100.f; }
	inline constexpr float StepReach(bool bQuiet) { return bQuiet ? QuietStepNoise : StepNoise; }
}
