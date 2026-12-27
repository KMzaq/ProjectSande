#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "TowerCombatMotion.h"
#include "TowerPieces.generated.h"

class APawn;
class UMaterialInterface;
class UStaticMesh;
class UAnimSequence;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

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
	friend class UTowerRun;

public:
	UTowerPieces();
	AActor* Create(FName Kind, FVector Ground, float Yaw = 0.f);
	void Animate(AActor* Piece, float Seconds, float Speed, float Pulse,
		const TowerMotion::FPose& Pose = TowerMotion::FPose());
	void PoseHero(APawn* Pawn, TowerMotion::EHeroPose Pose, float Alpha, FVector ToAttacker = FVector::ZeroVector);
	void ResetHeroPose();
	void DressTippingFixture(AActor* Falling, bool bCabinet);

private:
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> Shapes;

	UPROPERTY()
	TMap<FName, TObjectPtr<UMaterialInterface>> Palette;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackClip;
	UPROPERTY()
	TObjectPtr<UAnimSequence> ImpactClip;
	UPROPERTY()
	TObjectPtr<UAnimSequence> DeathClip;

	TWeakObjectPtr<USkeletalMeshComponent> HeroMesh;
	TWeakObjectPtr<UPoseableMeshComponent> ManualPose;
	TowerMotion::EHeroPose ActivePose = TowerMotion::EHeroPose::None;
	uint8 SavedMode = 0;
	bool bMeshVisible = true;
};
