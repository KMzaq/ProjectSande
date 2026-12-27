#include "TowerRoomBuilder.h"
#include "TowerSpaceLink.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "ProjectSande.h"

void TowerSpace::Furnish104(FRoomBuilder& B)
{
	// The first sight line from the flat ends here. The return around the
	// partition is 3.1 m wide and stays clear of furniture on both sides.
	B.Wall(320, -155, 18, 710);

	// A console opposite the doorway, with a brass-framed mirror above it.
	B.Part({278, 0, 35}, {54, 153, 70}, TEXT("596b83"), true);
	B.Part({278, 0, 72}, {60, 158, 5}, TEXT("Ash"));
	for (double Y : {-37., 37.})
	{
		B.Part({249, Y, 37}, {5, 70, 52}, TEXT("Oak"));
		B.Part({245, Y, 49}, {4, 21, 4}, TEXT("Brass"));
	}
	B.Part({308, 0, 106}, {6, 118, 55}, TEXT("Brass"));
	B.Part({304, 0, 106}, {3, 111, 48}, TEXT("85a2a7"));
	B.Part({272, 46, 77}, {27, 35, 5}, TEXT("2f4667"), false, 4);
	B.Part({272, 46, 81}, {25, 33, 3}, TEXT("Paper"), false, -7);

	// Repeat the dining setting from the front room on either side of the
	// bend. The last table is still set for two, but has only one chair.
	auto DiningSet = [&B](double X, double Y, bool bMissingChair)
	{
		B.Part({X, Y, 37}, {118, 89, 74}, TEXT("Oak"), true);
		B.Part({X, Y, 75}, {134, 98, 7}, TEXT("Birch"), false, 0, TEXT("bevel"));
		for (double Side : {-1., 1.})
		{
			B.Part({X, Y + Side * 27, 80}, {29, 29, 3}, TEXT("e1ebeb"), false, 0, TEXT("cylinder"));
			B.Part({X, Y + Side * 27, 82}, {22, 22, 2}, TEXT("f1e0c0"), false, 0, TEXT("cylinder"));
			if (bMissingChair && Side < 0.) continue;
			const double Seat = Y + Side * 77;
			B.Part({X, Seat, 24}, {54, 48, 48}, TEXT("Oak"), true);
			B.Part({X, Seat, 48}, {54, 48, 8}, TEXT("516e96"), false, 0, TEXT("bevel"));
			B.Part({X, Seat + Side * 20, 67}, {54, 8, 55}, TEXT("Oak"));
		}
		B.Part({X + 34, Y, 91}, {16, 16, 25}, TEXT("596b83"), false, 0, TEXT("cylinder"));
		B.Part({X + 34, Y, 108}, {9, 9, 12}, TEXT("596b83"), false, 0, TEXT("cylinder"));
	};
	DiningSet(154, -331, false);
	DiningSet(812, 331, true);
	B.Lamp({161, -184, 224}, TEXT("ffd19b"), 74, 415);
	B.Lamp({511, 355, 242}, TEXT("c6dfff"), 86, 514);

	// The same rust rug, indigo sofa and orange cushion as in 104.
	B.Part({690, -301, .42}, {347, 313, .7}, TEXT("9c5747"));
	B.Part({690, -301, .83}, {324, 290, .2}, TEXT("f1e0c0"));
	B.Part({690, -301, .99}, {314, 280, .1}, TEXT("9c5747"));
	B.Part({690, -171, 20}, {258, 103, 40}, TEXT("2f4667"), true);
	B.Part({690, -132, 58}, {252, 25, 70}, TEXT("2f4667"), false, 0, TEXT("bevel"));
	for (double Side : {-1., 1.})
	{
		B.Part({690 + Side * 117, -171, 50}, {26, 102, 47}, TEXT("2f4667"), false, 0, TEXT("bevel"));
		B.Part({690 + Side * 81, -171, 73}, {41, 27, 40}, Side > 0 ? TEXT("e17d49") : TEXT("f1e0c0"),
			false, float(-Side * 19), TEXT("bevel"));
	}
	for (double X : {621., 690., 759.})
	{
		B.Part({X, -184, 46}, {68, 77, 19}, TEXT("516e96"), false, 0, TEXT("bevel"));
		B.Part({X, -150, 71}, {68, 24, 51}, TEXT("516e96"), false, 0, TEXT("bevel"));
	}
	B.Part({690, -309, 21}, {126, 69, 42}, TEXT("Ash"), true);
	B.Part({690, -309, 43}, {143, 78, 8}, TEXT("Oak"), false, 0, TEXT("bevel"));
	B.Part({721, -312, 49}, {25, 33, 4}, TEXT("2f4667"), false, 4);
	B.Part({721, -312, 53}, {25, 33, 4}, TEXT("Paper"), false, -7);
	B.Part({657, -298, 54}, {15, 15, 14}, TEXT("e1ebeb"), false, 0, TEXT("cylinder"));
	B.Part({657, -298, 61}, {12, 12, 1}, TEXT("382e27"), false, 0, TEXT("cylinder"));
	B.Part({648, -298, 55}, {8, 6, 6}, TEXT("e1ebeb"), false, 0, TEXT("bevel"));
	B.Part({690, -471, 28}, {248, 59, 56}, TEXT("Oak"), true);
	for (double X : {613., 690., 767.})
	{
		B.Part({X, -441, 31}, {73, 4, 36}, TEXT("Ash"));
		B.Part({X, -437, 38}, {24, 5, 4}, TEXT("Brass"));
	}
	B.Lamp({667, -295, 253}, TEXT("ffbf89"), 92, 485);
}

namespace TowerSpace
{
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

	bool Prepare104(UWorld* World, const FVector& DoorCenter, FLink& Link)
	{
		if (!DoorCenter.Equals(FVector(190, -1040, 68), 1.)) return false;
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
					Link.ShellWall = *It;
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
