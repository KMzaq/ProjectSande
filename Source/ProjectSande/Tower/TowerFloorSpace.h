#pragma once

#include "CoreMinimal.h"

class UWorld;
namespace TowerSpace { struct FLink; }

// Rooms define exploration costs independently of whether they have a door.
// A sliding panel's tag following TowerDoor identifies its room, when present.
struct FTowerRoom
{
	FString Id;
	FString Label;
	FString AreaName;
	FBox2D Bounds;
	bool (*PrepareLink)(UWorld*, const FVector&, TowerSpace::FLink&) = nullptr;
};

struct FTowerArea
{
	FString Label;
	FBox2D Bounds;
};

struct FTowerFloorSpace
{
	TArray<FTowerRoom> Rooms;
	TArray<FTowerArea> Areas;
	FString DefaultArea;
	// The material samples XY in a square centred at world origin (centimetres).
	double MaskHalfExtent = 2304.;

	int32 FindRoom(const FString& Id) const;
	int32 FindRoomAt(FVector2D Point) const;
};

namespace TowerFloors
{
	FTowerFloorSpace ApartmentSpace();
	FTowerFloorSpace BackroomsSpace();
}
