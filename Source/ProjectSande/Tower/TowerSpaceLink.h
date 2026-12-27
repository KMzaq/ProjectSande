#pragma once

#include "CoreMinimal.h"

class AActor;

// A room is authored about its own entrance. Before the first open, the room
// lives off the playable floor. Connecting two parallel thresholds translates
// the room, not the pawn. Both sides then share one continuous navigation,
// sight and combat frame, including when an AI crosses ahead of the player.
namespace TowerSpace
{
	struct FLink
	{
		FString RoomId;
		FVector Threshold = FVector::ZeroVector;
		FVector2D Size = FVector2D::ZeroVector;
		TWeakObjectPtr<AActor> Interior;
		TWeakObjectPtr<AActor> ShellWall;
		FBox2D OriginalWall = FBox2D(ForceInit);
		TArray<TWeakObjectPtr<AActor>> Exterior;
		TArray<TWeakObjectPtr<AActor>> Window;
		int32 DoorIndex = INDEX_NONE;
		int32 RoomIndex = INDEX_NONE;
		bool bConnected = false;
		bool bShowMemory = false;

		FVector ToFloor(FVector Local) const { return Threshold + Local; }
		FVector ToLocal(FVector Floor) const { return Floor - Threshold; }
		FBox2D Bounds() const;
		bool Contains(FVector2D Point) const;
		bool Connect();
	};
}
