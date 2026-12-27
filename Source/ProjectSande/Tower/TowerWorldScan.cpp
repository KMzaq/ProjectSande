#include "TowerSightComponent.h"

#include "TowerEncounter.h"
#include "TowerFloor.h"
#include "TowerPieces.h"
#include "WorldScanComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"

namespace TowerScan
{
	const FName Exclude(TEXT("NoScan"));
	const FName Include(TEXT("ScanTarget"));
	const FName Wall(TEXT("TowerWall"));
	const FName Door(TEXT("TowerDoor"));
	const FName FloorTag(TEXT("TowerFloor"));
	const FName Enemy(TEXT("TowerEnemy"));

	// Some authored fixtures (notably the phone) are solid scenery as well as
	// interactions. Runtime items and anomalies are excluded by their actor class.
	bool IsFixture(const FTowerFloor& Floor, FVector Pivot)
	{
		return Floor.Placements.ContainsByPredicate([Pivot](const FTowerPlacement& P)
		{
			return (P.Type == ETowerSpot::Phone || P.Type == ETowerSpot::Exit || P.Type == ETowerSpot::Lift)
				&& FVector::DistSquared2D(P.Ground, Pivot) < 4.;
		});
	}
}

bool UTowerSightComponent::StartWorldScan(UWorldScanComponent& Scanner, FVector Origin, const UTowerEncounter& Encounter)
{
	if (!HasFloor() || Pixels.IsEmpty() || Scanner.GetWorld() != GetWorld()) return false;
	Scanner.TargetTag = NAME_None; // Only submit targets vetted against this floor and sight mask.
	if (!Scanner.StartScan(Origin)) return false;
	InteriorScan.Reset();
	// A dead walker keeps its display actor and enemy tag until cleanup.
	// Use the encounter's live roster and the same sight query as combat.
	for (const AActor* Monster : {Encounter.Walker(), Encounter.Listener()})
	{
		if (!IsValid(Monster) || Monster->ActorHasTag(TowerScan::Exclude)) continue;
		const FVector At = Monster->GetActorLocation();
		if (CanSee(At)) continue;
		const TowerSpace::FLink* Interior = Links.FindByPredicate([At](const TowerSpace::FLink& Link)
		{
			return Link.Contains(FVector2D(At));
		});
		if (Interior && !Interior->bShowMemory) continue;
		if (Scanner.AddMonsterSnapshot(*Monster) && Interior) InteriorScan = &Scanner;
	}

	const double Radius = Scanner.RadiusCm;
	const auto InRange = [&](const FBox& Bounds)
	{
		return FVector::DistSquared2D(Origin, Bounds.GetClosestPointTo(Origin)) <= Radius * Radius;
	};

	// A single wall can span several rooms. Group adjacent hidden samples so
	// the portion already visible to the player is not outlined a second time.
	const auto Record = [&](FTransform Pose, const FBox& Box, bool bWall)
	{
		if (!InRange(Box.TransformBy(Pose)) || TowerScan::IsFixture(*Floor, Pose.GetLocation())) return;
		const FVector Center = Box.GetCenter();
		const FVector Extent = Box.GetExtent();
		const FVector WorldSize = Box.GetSize() * Pose.GetScale3D().GetAbs();
		const int32 Axis = WorldSize.X > WorldSize.Y ? 0 : 1;
		const int32 Steps = bWall ? FMath::Clamp(FMath::CeilToInt(WorldSize[Axis] / 24.), 1, 512) : 1;
		const double Step = Box.GetSize()[Axis] / Steps;
		int32 First = INDEX_NONE;
		for (int32 I = 0; I <= Steps; ++I)
		{
			FVector Sample = Center;
			Sample[Axis] = Box.Min[Axis] + (I + .5) * Step;
			if (I < Steps && MaskHides(Pose.TransformPosition(Sample)))
			{
				if (First == INDEX_NONE) First = I;
				continue;
			}
			if (First == INDEX_NONE) continue;
			FVector Half = Extent;
			Half[Axis] = (I - First) * Step * .5;
			Sample[Axis] = Box.Min[Axis] + First * Step + Half[Axis];
			FTransform Segment = Pose;
			Segment.SetLocation(Pose.TransformPosition(Sample));
			Scanner.AddScanBox(Segment, Half);
			First = INDEX_NONE;
		}
	};

	// Take one snapshot on use. No discovery flags, collision, navigation or
	// actor visibility are changed, and moving the camera cannot add targets.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor->ActorHasTag(TowerScan::Exclude) || Actor->ActorHasTag(TowerScan::FloorTag) || Actor->ActorHasTag(TowerScan::Enemy)
			|| Actor->IsA<APawn>() || Actor->IsA<ATowerDisplayPiece>()) continue;

		bool bShell = false, bInterior = false, bPrivate = false;
		for (const TowerSpace::FLink& Link : Links)
		{
			const AActor* Root = Link.Interior.Get();
			if (!Root) continue;
			if (Link.ShellWall.Get() == Actor) bShell = Link.bConnected && !Link.bShowMemory;
			if (Root == Actor || Actor->GetAttachParentActor() == Root)
			{
				bPrivate = !Link.bShowMemory;
				bInterior = true;
				break;
			}
		}
		if (bPrivate || (Actor->IsHidden() && !bShell)) continue;
		const bool bWall = bShell || Actor->ActorHasTag(TowerScan::Wall) || Actor->ActorHasTag(TowerScan::Door);
		const bool bExplicit = Actor->ActorHasTag(TowerScan::Include);
		const bool bFurniture = bInterior || Actor->IsA<AStaticMeshActor>();
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (!Mesh->GetStaticMesh() || !Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame
				|| Mesh->ComponentHasTag(TowerScan::Exclude) || Mesh->ComponentHasTag(TowerScan::FloorTag) ||
				!InRange(Mesh->Bounds.GetBox())) continue;
			if (!bWall && !bExplicit && !Mesh->ComponentHasTag(TowerScan::Include) &&
				!(bFurniture && Mesh->IsCollisionEnabled() && Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)) continue;

			const FBox Local = Mesh->GetStaticMesh()->GetBoundingBox();
			if (const auto* Instances = Cast<UInstancedStaticMeshComponent>(Mesh))
			{
				const FBox Bounds = Mesh->Bounds.GetBox();
				const FBox Query(
					FVector(Origin.X - Radius, Origin.Y - Radius, Bounds.Min.Z),
					FVector(Origin.X + Radius, Origin.Y + Radius, Bounds.Max.Z));
				for (int32 Index : Instances->GetInstancesOverlappingBox(Query, true))
				{
					FTransform Transform;
					if (Instances->GetInstanceTransform(Index, Transform, true)) Record(Transform, Local, bWall);
				}
			}
			else Record(Mesh->GetComponentTransform(), Local, bWall);
			if (bInterior) InteriorScan = &Scanner;
		}
	}
	if (Scanner.SegmentCount() > 0 || Scanner.MonsterCount() > 0) return true;
	Scanner.CancelScan();
	return false;
}
