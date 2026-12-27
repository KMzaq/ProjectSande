#pragma once

#include "CoreMinimal.h"
#include "AI/Navigation/NavigationTypes.h"
#include "GameFramework/PlayerController.h"
#include "TowerPlayerController.generated.h"

class ACameraActor;
class ANavigationData;
class UPathFollowingComponent;
class UTowerSightComponent;
class UTowerRun;
class UTowerEncounter;
class UTowerPieces;
class UTowerPhone;
class UWorldScanComponent;

UCLASS()
class ATowerPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATowerPlayerController();

	bool MoveToFloor(const FVector& WorldGoal, int32 FollowAP = 0, bool bAttackApproach = false);
	FString MoveFailure() const;
	void CancelMove();
	bool IsMovingOnPath() const;
	void GetDisplayPath(TArray<FVector>& Points) const;
	float GetBlockedFeedback() const { return BlockedFeedback; }
	bool IsPointVisible(FVector Point) const;
	bool WasPointSeen(FVector Point) const;
	bool ToggleNearestDoor();
	const UTowerSightComponent& GetSight() const { return *Sight; }
	UTowerRun* GetRun() const { return Run.Get(); }
	UWorldScanComponent* GetWorldScan() const { return WorldScan.Get(); }
	float RouteLength(const FVector& Goal) const;
	bool CursorFloor(FVector& Point) const;
	int32 CursorDoor() const;

	void PanCamera(FVector2D Direction, float DeltaSeconds);
	void RotateCamera(float DeltaDegrees);
	void ZoomCamera(float Steps);
	void RecenterCamera();
	bool IsCameraFollowing() const { return bFollow; }
	bool ShowHints() const { return bShowHints; }
	bool TacticalView() const;

protected:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	friend class UTowerRun;
	bool OccupiedGoal(FVector Point) const;
	void StopWalkMomentum();
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTowerRun> Run;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTowerEncounter> Encounter;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTowerPieces> Pieces;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTowerPhone> Phone;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWorldScanComponent> WorldScan;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPathFollowingComponent> PathFollower;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTowerSightComponent> Sight;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> OrbitCamera;

	FNavPathSharedPtr FindRoute(const FVector& Goal) const;
	UFUNCTION()
	void OnTowerNavGenerated(ANavigationData* NavData);
	uint32 RouteRevision() const;
	bool ReadPointer(FVector2D& Position) const;
	void UpdateWalkSpeed();
	void ClickMove();
	bool ClickDoor();
	void Interact();
	void RightClick();
	void BagKey();
	void LogKey();
	void StrikeKey();
	void ShoveKey();
	void GuardKey();
	void SneakKey();
	void EndKey();
	void SpaceKey();
	void EscapeKey();
	void EnterKey();
	void TestSanity();
	void UpdatePreview(float DeltaSeconds);
	void UpdateOrbit(float DeltaSeconds);
	void FrameEncounter(FVector& Center, float& Arm) const;
	void TickControls(float DeltaTime);
	void ZoomIn() { ZoomCamera(1.f); }
	void ZoomOut() { ZoomCamera(-1.f); }
	void ToggleHints() { bShowHints = !bShowHints; }

	FNavPathSharedPtr Preview;
	FVector PreviewStart = FVector::ZeroVector;
	FVector PreviewGoal = FVector::ZeroVector;
	uint32 PreviewRevision = 0;
	uint32 NavRevision = 0;
#if !UE_BUILD_SHIPPING
	friend void TickTowerControlsTest(ATowerPlayerController&, float);
	friend void TickTowerApartmentTest(ATowerPlayerController&, float);
	friend void TickTowerRunTest(ATowerPlayerController&, float);
	friend void TickTowerOfficeTest(ATowerPlayerController&, float);
	TOptional<FVector2D> SimulatedPointer;
	bool bTestTacticalView = false;
#endif
	TOptional<FVector2D> LastCommandPointer;
	int32 PendingDoor = INDEX_NONE;
	float PreviewDelay = 0.f;
	float BlockedFeedback = 0.f;
	bool bShowHints = true;
	bool bFollow = true;
	bool bDragging = false;
	double LastMouseX = 0;

	FVector Focus = FVector::ZeroVector;
	FVector TargetFocus = FVector::ZeroVector;
	FVector EnemyOffset = FVector::ZeroVector;
	FBox FloorBounds = FBox(ForceInit);
	float Yaw = 40.f;
	float TargetYaw = 40.f;
	float Distance = 1720.f;
	float TargetDistance = 1720.f;
};
