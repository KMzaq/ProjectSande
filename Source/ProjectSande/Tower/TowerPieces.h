#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "TowerPieces.generated.h"

class UMaterialInterface;
class UStaticMesh;

// One independently hideable hierarchy. The gameplay actor owns no mesh state.
UCLASS(Transient, NotPlaceable)
class ATowerDisplayPiece : public AActor
{
	GENERATED_BODY()

public:
	ATowerDisplayPiece();
	FName Kind;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Joints;
};

UCLASS()
class UTowerPieces : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowerPieces();
	AActor* Create(FName Kind, FVector Ground, float Yaw = 0.f);
	void Animate(AActor* Piece, float Seconds, float Speed, float Pulse, float RecoilCm = 0.f);

private:
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> Shapes;

	UPROPERTY()
	TMap<FName, TObjectPtr<UMaterialInterface>> Palette;
};
