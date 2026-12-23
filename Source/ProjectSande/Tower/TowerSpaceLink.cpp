#include "TowerSpaceLink.h"

#include "TowerRoomBuilder.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "ProjectSande.h"

namespace TowerSpace
{
	FBox2D FLink::Bounds() const
	{
		const FVector2D Origin(Threshold);
		return {Origin - FVector2D(0., Size.Y * .5), Origin + FVector2D(Size.X, Size.Y * .5)};
	}

	bool FLink::Contains(FVector2D Point) const
	{
		return bConnected && Bounds().IsInsideOrOn(Point);
	}

	bool FLink::Connect()
	{
		if (bConnected || !Interior.IsValid()) return false;
		// Keep the original shell until the complete replacement is in place.
		// Leave it connected even after the door shuts: AI, sound, chalk and
		// dropped objects must keep their coordinates on both sides.
		if (!Interior->SetActorLocation(Threshold, false, nullptr, ETeleportType::TeleportPhysics))
		{
			UE_LOG(LogProjectSande, Warning, TEXT("Could not align interior %s"), *RoomNumber);
			return false;
		}
		Interior->GetRootComponent()->SetVisibility(true, true);
		for (auto& Weak : Exterior)
		{
			if (AActor* Panel = Weak.Get())
			{
				Panel->Tags.Remove(TEXT("TowerWall"));
				Panel->GetRootComponent()->SetCanEverAffectNavigation(false);
				Panel->SetActorEnableCollision(false);
				Panel->SetActorHiddenInGame(true);
			}
		}
		for (auto& Weak : Window)
		{
			if (AActor* Part = Weak.Get())
			{
				Part->GetRootComponent()->SetMobility(EComponentMobility::Movable);
				Part->AddActorWorldOffset(FVector(Size.X, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
		bConnected = true;
		return true;
	}

	// The cooked apartment has one static bounds brush. Extend its aggregate
	// bounds once, leaving the original brush transform and level asset alone.
	static bool IncludeInNavigation(UWorld* World, const FBox2D& Floor)
	{
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (!Nav) return false;
		const FBox Extra(FVector(Floor.Min, -200.), FVector(Floor.Max, 300.));
		for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
		{
			const FBox Original = It->GetComponentsBoundingBox(true);
			if (!Original.IsInside(FVector::ZeroVector)) continue;
			if (!Original.IsInside(Extra))
			{
				auto* Bounds = NewObject<UBoxComponent>(*It);
				Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Bounds->SetCanEverAffectNavigation(false);
				Bounds->SetHiddenInGame(true);
				Bounds->InitBoxExtent(Extra.GetExtent());
				Bounds->SetWorldLocation(Extra.GetCenter());
				Bounds->RegisterComponent();
				Nav->OnNavigationBoundsUpdated(*It);
			}
			return true;
		}
		return false;
	}

	bool Prepare104(UWorld* World, FLink& Link)
	{
		Link.RoomNumber = TEXT("104");
		Link.Threshold = FVector(1190, -1040, 0);
		Link.Size = FVector2D(1000, 1040);
		// Identify the original shared wall and window by the authored geometry,
		// not editor-only actor names. Never select furniture or neighbouring glass.
		int32 WallsFound = 0;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			const FVector P = It->GetActorLocation();
			if (FMath::IsNearlyEqual(P.X, Link.Threshold.X, .1) && FMath::Abs(P.Y) < .1 &&
				FMath::IsNearlyEqual(It->GetComponentsBoundingBox(true).GetSize().Y, 3120., .5))
			{
				if (It->ActorHasTag(TEXT("TowerWall")))
				{
					const FBox Box = It->GetComponentsBoundingBox();
					Link.OriginalWall = FBox2D(FVector2D(Box.Min), FVector2D(Box.Max));
					++WallsFound;
				}
				Link.Exterior.Add(*It);
			}
			const FVector Local = Link.ToLocal(P);
			if (Local.X >= -27. && Local.X <= -11. && FMath::Abs(Local.Y + 45.) <= 146. &&
				Local.Z >= 44. && Local.Z <= 133. && !It->GetStaticMeshComponent()->IsCollisionEnabled())
				Link.Window.Add(*It);
		}
		for (TActorIterator<APointLight> It(World); It; ++It)
		{
			if (Link.ToLocal(It->GetActorLocation()).Equals(FVector(-100, -45, 127), .5))
				Link.Window.Add(*It);
		}
		if (WallsFound != 1 || Link.Exterior.Num() != 4 || Link.Window.Num() != 14 ||
			!IncludeInNavigation(World, Link.Bounds().ExpandBy(70.)))
		{
			UE_LOG(LogProjectSande, Warning, TEXT("104 link unavailable, retaining original flat (shell=%d, window=%d)"),
				Link.Exterior.Num(), Link.Window.Num());
			return false;
		}

		AActor* Interior = World->SpawnActor<AActor>();
		if (!Interior) return false;
		auto* Anchor = NewObject<USceneComponent>(Interior);
		Anchor->SetMobility(EComponentMobility::Movable);
		Interior->SetRootComponent(Anchor);
		Anchor->SetWorldLocation(FVector(8000, -1040, 0));
		Anchor->RegisterComponent();

		FRoomBuilder B(*Interior);
		B.Floor(Link.Size.X, Link.Size.Y);
		// Replace the single 31.2 m slab with two spans around a 1.8 m opening.
		// In floor coordinates these cover [-1560,-1130] and [-950,1560].
		B.Wall(0, -305, 20, 430);
		B.Wall(0, 1345, 20, 2510);
		for (double Side : {-1., 1.})
		{
			B.Wall(500, Side * 520, 980, 20);
			B.Part({0, Side * 94, 68}, {24, 8, 136}, TEXT("Metal"));
			B.Part({0, Side * 91, 133}, {25, 2, 4}, TEXT("Brass"));
		}
		B.Part({0, 0, .4}, {23, 180, .8}, TEXT("Brass"));
		B.Wall(1000, 0, 20, 1040);
		Furnish104(B);
		TArray<AActor*> Children;
		Interior->GetAttachedActors(Children);
		int32 Floors = 0, Walls = 0;
		for (const AActor* Child : Children)
		{
			if (Child->ActorHasTag(TEXT("TowerWall"))) ++Walls;
			if (Child->ActorHasTag(TEXT("TowerFloor"))) ++Floors;
		}
		if (!B.IsComplete() || Floors != 1 || Walls != 6)
		{
			UE_LOG(LogProjectSande, Warning, TEXT("Incomplete 104 interior, retaining original flat"));
			for (AActor* Child : Children) Child->Destroy();
			Interior->Destroy();
			return false;
		}
		Anchor->SetVisibility(false, true);
		Link.Interior = Interior;
		return true;
	}
}
