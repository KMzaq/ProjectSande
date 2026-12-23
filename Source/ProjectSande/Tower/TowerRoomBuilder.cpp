#include "TowerRoomBuilder.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProjectSande.h"

void TowerSpace::FRoomBuilder::Mesh(FVector Center, FVector Size, const TCHAR* Material, bool bSolid,
	float Yaw, const TCHAR* Shape, FName Tag)
{
	if (!bComplete) return;
	// These assets are already hard-referenced by the apartment and UTowerPieces.
	const TCHAR* Path = TEXT("/Engine/BasicShapes/Cube.Cube");
	if (FCString::Strcmp(Shape, TEXT("bevel")) == 0)
		Path = TEXT("/Game/LevelPrototyping/Meshes/SM_ChamferCube.SM_ChamferCube");
	else if (FCString::Strcmp(Shape, TEXT("sphere")) == 0) Path = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	else if (FCString::Strcmp(Shape, TEXT("cylinder")) == 0) Path = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const FString FinishPath = FString::Printf(TEXT("/Game/Tower/Environment/Apartment/MI_%s.MI_%s"), Material, Material);
	UStaticMesh* ShapeAsset = LoadObject<UStaticMesh>(nullptr, Path);
	UMaterialInterface* Finish = LoadObject<UMaterialInterface>(nullptr, *FinishPath);
	if (!ShapeAsset || !Finish)
	{
		UE_LOG(LogProjectSande, Warning, TEXT("Missing room asset %s or %s"), Path, *FinishPath);
		bComplete = false;
		return;
	}

	// Floors and vision blockers need independent actor tags and bounds.
	// The other parts share one owner, like the existing furniture models.
	AActor* Owner = Tag.IsNone() ? &Root : Root.GetWorld()->SpawnActor<AActor>();
	if (!Owner)
	{
		bComplete = false;
		return;
	}
	auto* Component = NewObject<UStaticMeshComponent>(Owner);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(ShapeAsset);
	Component->SetCanEverAffectNavigation(bSolid);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
	Component->SetCastShadow(bSolid);
	Component->SetMaterial(0, Finish);
	if (!Tag.IsNone())
	{
		Owner->Tags.Add(Tag);
		Owner->SetRootComponent(Component);
	}
	Component->SetupAttachment(Root.GetRootComponent());
	const FBoxSphereBounds Bounds = ShapeAsset->GetBounds();
	const FVector Scale = Size / (2. * Bounds.BoxExtent);
	const FRotator Rotation(0, Yaw, 0);
	Component->SetRelativeTransform(FTransform(Rotation, Center - Rotation.RotateVector(Bounds.Origin * Scale), Scale));
	Component->RegisterComponent();
}

void TowerSpace::FRoomBuilder::Part(FVector Center, FVector Size, const TCHAR* Material, bool bSolid,
	float Yaw, const TCHAR* Shape)
{
	Mesh(Center, Size, Material, bSolid, Yaw, Shape, NAME_None);
}

void TowerSpace::FRoomBuilder::Floor(double Depth, double Width)
{
	Mesh({Depth * .5, 0, -32}, {Depth, Width, 64}, TEXT("Oak"), true, 0, TEXT("cube"), TEXT("TowerFloor"));
}

void TowerSpace::FRoomBuilder::Wall(double X, double Y, double Width, double Depth)
{
	Mesh({X, Y, 68}, {Width, Depth, 136}, TEXT("Plaster"), true, 0, TEXT("cube"), TEXT("TowerWall"));
	const FVector Across = Width > Depth ? FVector::RightVector : FVector::ForwardVector;
	Part({X, Y, 8}, FVector(Width, Depth, 15) + Across * 4., TEXT("Metal"));
	Part({X, Y, 131}, FVector(Width, Depth, 7) + Across, TEXT("Steel"));
	Part({X, Y, 137}, FVector(Width, Depth, 6) + Across * 3., TEXT("Black"));
}

void TowerSpace::FRoomBuilder::Lamp(FVector Center, const TCHAR* Hex, float Intensity, float Radius)
{
	auto* Light = NewObject<UPointLightComponent>(&Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(Root.GetRootComponent());
	Light->SetRelativeLocation(Center);
	Light->SetLightColor(FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
}
