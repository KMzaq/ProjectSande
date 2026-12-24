#include "TowerSpaceLink.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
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
			UE_LOG(LogProjectSande, Warning, TEXT("Could not align interior %s"), *RoomId);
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
}
