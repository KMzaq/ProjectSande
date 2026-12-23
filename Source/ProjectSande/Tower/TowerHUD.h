#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TowerHUD.generated.h"

class ATowerPlayerController;

UCLASS()
class ATowerHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawNavigation(const ATowerPlayerController& Controller, float Scale);
	void DrawTactics(const ATowerPlayerController& PC, float Scale, const TArray<FVector>& Path);
	void DrawControls(const ATowerPlayerController& Controller, float Scale);
};
