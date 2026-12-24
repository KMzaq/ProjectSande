#pragma once

#include "CoreMinimal.h"

// Local to a single floor. Spawn on a random point along the first segment,
// then patrol between the other two points. Equal endpoints are allowed.
struct FTowerWalkerPlacement
{
	FVector SpawnStart = FVector::ZeroVector;
	FVector SpawnEnd = FVector::ZeroVector;
	FVector PatrolStart = FVector::ZeroVector;
	FVector PatrolEnd = FVector::ZeroVector;
};

struct FTowerListenerPlacement
{
	FVector GuardPoint = FVector::ZeroVector;
	float GuardYaw = 0.f;
	float BlockRadius = 300.f;
};

struct FTowerFloorEncounter
{
	// Unset placements disable the respective enemy, including scripted spawns.
	TOptional<FTowerWalkerPlacement> Walker;
	TOptional<FTowerListenerPlacement> Listener;
	// Ordered candidates near a phone. If none are safe, alert the existing walker.
	TArray<FVector> PhoneIntrusions;
};
