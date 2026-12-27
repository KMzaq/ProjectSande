#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TowerProps.h"
#include "TowerHUD.generated.h"

class ATowerPlayerController;

// One frame of display data. World hints and the cost card use the same quote.
struct FTowerHUDPreview
{
	FString Title;
	FString Effect;
	FString Reason;
	FString Verb;
	FString NoiseLabel;
	FVector NoiseOrigin = FVector::ZeroVector;
	float NoiseRadius = 0.f;
	float Walk = 0.f;
	int32 MoveAP = 0;
	int32 ActionAP = 0;
	bool bQuiet = false;
	bool bHasRoute = false;
	bool bCheckDirection = false;
	bool bConfirm = false;
	bool bShoveImpact = false;
};

// Display only. Execution always rechecks the whole arc and recovery route.
struct FTowerThrowView
{
	FTowerPropPreview Value;
	FVector From = FVector::ZeroVector;
	FVector At = FVector::ZeroVector;
	ETowerItem Item = ETowerItem::None;
	uint32 Revision = 0;
	double Until = 0.;
	const FTowerPropPreview& Read(const ATowerPlayerController& PC, FVector Point);
};

UCLASS()
class ATowerHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	FTowerThrowView ThrowView;
	void DrawNavigation(const ATowerPlayerController& Controller, float Scale, FTowerHUDPreview& Quote);
	void DrawTactics(const ATowerPlayerController& PC, float Scale, TArray<FVector>& Path, FTowerHUDPreview& Quote);
	void DrawControls(const ATowerPlayerController& Controller, float Scale);
};
