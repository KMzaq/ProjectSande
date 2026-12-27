#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WorldScanComponent.generated.h"

class AHUD;
class UCanvas;
class UTexture2D;

// Local, draw-only snapshot. No actor references, overlaps, traces or game-state changes.
UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class WORLDSCAN_API UWorldScanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scan", meta=(ClampMin="1"))
	float RadiusCm = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scan", meta=(ClampMin="0.05"))
	float SweepSeconds = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scan", meta=(ClampMin="0"))
	float HoldSeconds = 3.f;

	// Set to None to provide a filtered snapshot with AddScanBox instead.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scan")
	FName TargetTag = TEXT("ScanTarget");

	bool bReducedEffects = false;

	// Consume a charge only after this succeeds. Center is a world-space position.
	UFUNCTION(BlueprintCallable, Category="Scan")
	bool StartScan(FVector Center);

	// BoxTransform is centered on the box. HalfSize is in local, unscaled units.
	UFUNCTION(BlueprintCallable, Category="Scan")
	void AddScanBox(FTransform BoxTransform, FVector HalfSize);

	// Freeze the visual parts now, even if the actor is hidden. Never follow it.
	bool AddMonsterSnapshot(const AActor& Monster);
	int32 MonsterCount() const { return IsScanning() ? Monsters.Num() : 0; }
	bool HasMonsterAt(FVector Position) const;

	UFUNCTION(BlueprintPure, Category="Scan")
	bool IsScanning() const;

	UFUNCTION(BlueprintCallable, Category="Scan")
	void CancelScan();

	// Discard a moved object's stale outline without exposing its new location.
	void RemoveScannedBox(const FBox& PreviousBounds);

	// Call one of these from the local HUD before drawing interface elements.
	UFUNCTION(BlueprintCallable, Category="Scan")
	void DrawScan(AHUD* HUD);

	void DrawScanOnCanvas(UCanvas* Canvas);
	void SetScanPaused(bool bPaused);
	int32 SegmentCount() const { return Edges.Num(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FSegment { FVector A, B; };
	struct FPart { FVector Corners[8]; };
	struct FMonster
	{
		FVector Ground;
		TArray<FPart> Parts;
	};

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Pixel;

	TArray<FSegment> Edges;
	TArray<FMonster> Monsters;
	FVector Origin = FVector::ZeroVector;
	double Start = -1.;
	double PausedAt = -1.;
	float Range = 0.f;
	float Sweep = 0.f;
	float Hold = 0.f;

	double Elapsed() const;
	void DrawInternal(UCanvas* Canvas, AHUD* HUD) const;
};
