#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TowerSpaceLink.h"
#include "TowerSightComponent.generated.h"

class UCameraComponent;
class UAudioComponent;
class UMaterialInterface;
class USoundWave;
class UTexture2D;
class UWorldScanComponent;
class UTowerEncounter;
struct FTowerFloor;

// One sight field per local player. All visibility queries are from the pawn,
// including when the player has moved the camera to another room.
UCLASS()
class UTowerSightComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowerSightComponent();
	void InitializeFloor(UCameraComponent* Camera, FVector Location);
	void UpdateSight(FVector Location, float DeltaSeconds);
	bool HasFloor() const;
	const FTowerFloor& GetFloor() const;
	uint32 GetBlockerRevision() const { return BlockerRevision; }
	bool CanSee(FVector Point) const;
	// Physical line only. Enemy routes and sounds can pass through open doors.
	bool CanTrace(FVector From, FVector To) const;
	FVector ClipFloorRay(FVector From, FVector UnitDirection, float Distance) const;
	bool OpenRoom(const FString& Id);
	TFunction<bool(const FBox2D&)> EnemyInPortal;
	bool WasSeen(FVector Point) const;
	bool StartWorldScan(UWorldScanComponent& Scanner, FVector Origin, const UTowerEncounter& Encounter);
	// Stable for this floor. Seeing through a doorway doesn't count as entering.
	int32 CurrentRoomIndex() const;
	// The run consumes this once for the sanity cost, even if a transition delayed its tick.
	bool ConsumeFirstVisit();
	FString CurrentRoomId() const;
	bool InLinkedSpace() const;
	const TowerSpace::FLink* FindLink(const FString& Id) const;
	FBox CameraBounds(const FBox& Base) const;
	FString AreaName() const;

	// Door indices refer to the original, fixed portals, not the sliding leaves.
	int32 NearestDoor() const;
	bool DoorMoving(int32 Index) const;
	int32 DoorForActor(const AActor* Actor) const;
	FVector Approach(int32 Index) const;
	const FBox2D& DoorPortal(int32 Index) const { return Doors[Index].Portal; }
	int32 DoorCount() const { return Doors.Num(); }
	static FVector DoorFace(const FBox2D& Portal, FVector From, double Clearance = 2.);
	bool ToggleDoor(int32 Index);
	bool GetDoorHint(FVector& Anchor, FString& Text) const;

private:
	struct FDoor
	{
		TWeakObjectPtr<AActor> Panel;
		FVector Center;
		FBox2D Portal;
		FString Id;
		int32 RoomIndex = INDEX_NONE;
		float Amount = 0;
		bool bOpening = false;
	};

	struct FMaskRow
	{
		TArray<int32, TInlineAllocator<6>> Previous;
		TArray<int32, TInlineAllocator<6>> Current;
	};

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Overlay;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Mask;

	UPROPERTY()
	TObjectPtr<USoundWave> OpenSound;

	UPROPERTY()
	TObjectPtr<USoundWave> CloseSound;

	UPROPERTY()
	TObjectPtr<USoundWave> RoomTone;

	TWeakObjectPtr<UAudioComponent> SlideSound;
	TWeakObjectPtr<UWorldScanComponent> InteriorScan;

	const FTowerFloor* Floor = nullptr;
	double MaskSpan = 0.;
	TArray<FBox2D> Walls;
	// Physical blockers first, then the doorway limits for unvisited rooms.
	TArray<FBox2D> Blockers;
	int32 PhysicalCount = 0;
	int32 ViewRoom = INDEX_NONE;
	TSet<int32> VisitedRooms;
	bool bFirstVisitPending = false;
	uint32 BlockerRevision = 0;
	TArray<FDoor> Doors;
	TArray<TowerSpace::FLink> Links;
	TArray<FColor> Pixels;
	TArray<FMaskRow> Rows;
	TArray<double> Angles;
	FVector2D Eye = FVector2D::ZeroVector;
	FVector2D LastDrawn = FVector2D::ZeroVector;

	bool Reachable(const FDoor& Door) const;
	bool InThreshold(const FDoor& Door) const;
	bool ConnectInteriors();
	FVector2D Texel(FVector2D Point) const;
	bool MaskHides(FVector Point) const;
	FIntRect InteriorPixels(const TowerSpace::FLink& Link) const;
	void PaintWalls();
	enum class ERay { Physical, Sight, Surface };
	void RebuildBlockers(int32 RoomIndex);
	bool ClearSegment(FVector2D From, FVector2D To, ERay Mode) const;
	double RayLength(FVector2D Origin, FVector2D Direction, ERay Mode, double StopBefore = 0.) const;
	FIntRect DrawField();
	void Upload(const FIntRect& Dirty);
};
