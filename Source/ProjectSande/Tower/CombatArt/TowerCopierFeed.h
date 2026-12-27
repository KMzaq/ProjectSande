#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TowerCopierFeed.generated.h"

class ATowerPlayerController;
class UStaticMeshComponent;

// The copier's existing transform root also presents its two moving indicators.
// It owns neither the lure nor a timer. All progress comes from the run.
UCLASS(Transient)
class UTowerCopierFeed final : public USceneComponent
{
	GENERATED_BODY()

public:
	UTowerCopierFeed();
	void BindDisplay(ATowerPlayerController* Controller, UStaticMeshComponent* Sheet, UStaticMeshComponent* Lamp);
	void SetFeeding(bool bOn, float SecondsRemaining);

private:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void PresentFeed();

	TWeakObjectPtr<ATowerPlayerController> Viewer;
	TWeakObjectPtr<UStaticMeshComponent> Paper;
	TWeakObjectPtr<UStaticMeshComponent> Light;
	float AtPulse = 0.f;
};
