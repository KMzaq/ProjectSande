#include "TowerRun.h"
#include "ProjectSande.h"
#include "TowerPlayerController.h"
#include "TowerEncounter.h"
#include "TowerSightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NavigationSystem.h"

namespace TowerClearance
{
	// One conservative local flood on confirmation, never on hover. Compare
	// accessible cells before/after instead of requiring hidden rooms to be open.
	static bool KeepsRoutes(UWorld* World, const FBox2D& Room, const FVector Hero,
		const AActor* Upright, const FBox2D& Fallen)
	{
		constexpr double Step = 12.;
		constexpr double Radius = 45.;
		const int32 Width = FMath::CeilToInt32(Room.GetSize().X / Step);
		const int32 Height = FMath::CeilToInt32(Room.GetSize().Y / Step);
		if (Width < 1 || Height < 1 || Width > 1024 || Height > 1024) return false;
		// Bits: 1 floor, 2 existing obstacle, 4 upright cabinet, 8 tipped cabinet.
		TArray<uint8> Grid;
		Grid.SetNumZeroed(Width * Height);
		auto Point = [&](int32 I)
		{
			return Room.Min + FVector2D((I % Width + .5)*Step, (I / Width + .5)*Step);
		};
		auto Paint = [&](const FBox2D& Box, uint8 Bit)
		{
			if (!Room.Intersect(Box)) return;
			const FVector2D Start = (Box.Min - Room.Min)/Step;
			const FVector2D End = (Box.Max - Room.Min)/Step;
			const int32 X0 = FMath::Max(0, FMath::FloorToInt32(Start.X));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt32(Start.Y));
			const int32 X1 = FMath::Min(Width, FMath::CeilToInt32(End.X));
			const int32 Y1 = FMath::Min(Height, FMath::CeilToInt32(End.Y));
			for (int32 Y = Y0; Y < Y1; ++Y)
				for (int32 X = X0; X < X1; ++X)
					if (Box.IsInsideOrOn(Point(Y*Width+X))) Grid[Y*Width+X] |= Bit;
		};
		// Scene bounds alone can cover an entire room for components without
		// pawn collision geometry. Only rasterize bodies actually hit by the
		// same physics channel as the player, including the floor below Z=0.
		TArray<FOverlapResult> Bodies;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerCabinetRoutes), false);
		Query.bIgnoreTouches = true;
		World->OverlapMultiByChannel(Bodies, FVector(Room.GetCenter(), 80.), FQuat::Identity,
			ECC_Pawn, FCollisionShape::MakeBox(FVector(Room.GetExtent() + FVector2D(Radius), 92.)), Query);
		for (const FOverlapResult& Hit : Bodies)
		{
			const AActor* Actor = Hit.GetActor();
			const UPrimitiveComponent* Body = Hit.GetComponent();
			if (!Actor || !Body || !Hit.bBlockingHit || Actor->IsA<APawn>() || Actor->ActorHasTag(TEXT("TowerEnemy"))) continue;
			const FBox Bounds = Body->Bounds.GetBox();
			const FBox2D XY(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
			if (Actor->ActorHasTag(TEXT("TowerFloor"))) Paint(XY, 1);
			else if (Bounds.Max.Z > 2. && Bounds.Min.Z < 170.)
				Paint(XY.ExpandBy(Radius), Actor == Upright ? 4 : 2);
		}
		Paint(Fallen.ExpandBy(Radius), 8);
		int32 Start = INDEX_NONE;
		double Best = 55.*55.;
		for (int32 I = 0; I < Grid.Num(); ++I)
		{
			if (Grid[I] != 1) continue;
			const double D = (Point(I) - FVector2D(Hero)).SizeSquared();
			if (D < Best) { Best = D; Start = I; }
		}
		if (Start == INDEX_NONE)
		{
			UE_LOG(LogProjectSande, Display, TEXT("Cabinet blocked: no accessible standing cell near %s, bodies=%d"), *Hero.ToString(), Bodies.Num());
			for (const FOverlapResult& Hit : Bodies)
			{
				if (!Hit.GetComponent()) continue;
				const FBox Box = Hit.GetComponent()->Bounds.GetBox();
				if (FBox2D(FVector2D(Box.Min), FVector2D(Box.Max)).ExpandBy(Radius).IsInsideOrOn(FVector2D(Hero)))
					UE_LOG(LogProjectSande, Display, TEXT("Cabinet nearby: %s %s"), *GetNameSafe(Hit.GetActor()), *Box.ToString());
			}
			return false;
		}
		auto Flood = [&](uint8 Obstacle, uint8 Reached)
		{
			TArray<int32> Queue;
			Queue.Add(Start);
			Grid[Start] |= Reached;
			auto Visit = [&](int32 I)
			{
				if ((Grid[I] & (1|2|Obstacle|Reached)) != 1) return;
				Grid[I] |= Reached;
				Queue.Add(I);
			};
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const int32 I = Queue[Head];
				if (I % Width) Visit(I-1);
				if (I % Width != Width-1) Visit(I+1);
				if (I >= Width) Visit(I-Width);
				if (I + Width < Grid.Num()) Visit(I+Width);
			}
		};
		Flood(4,16);
		Flood(8,32);
		for (int32 I = 0; I < Grid.Num(); ++I)
			if ((Grid[I] & 16) && !(Grid[I] & (8|32)))
			{
				UE_LOG(LogProjectSande, Display, TEXT("Cabinet blocked: unreachable floor %s"), *Point(I).ToString());
				return false;
			}
		return true;
	}
}

bool UTowerRun::CabinetSafe(const FTowerLiveFixture& Live, FVector& Eject, bool& bHit) const
{
	const FTowerPropPreview Plan = PreviewFixture(Live.Spot);
	if (!Plan.bValid) return false;
	const FBox2D Area(FVector2D(Plan.End)-Plan.Extent, FVector2D(Plan.End)+Plan.Extent);
	const auto& Space = GetFloor().Space;
	const int32 Room = Space.FindRoomAt(FVector2D(Live.Def->Origin));
	if (Room == INDEX_NONE || !Space.Rooms[Room].Bounds.IsInside(Area)) return false;
	const auto& Sight = PC->GetSight();
	for (int32 I = 0; I < Sight.DoorCount(); ++I)
		if (Sight.DoorPortal(I).ExpandBy(55.).Intersect(Area)) return false;
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		if (I == Live.Spot || Spots[I].bDone) continue;
		if (Area.ExpandBy(55.).IsInsideOrOn(FVector2D(Spots[I].Ground))) return false;
	}
	const FVector Hero = PC->GetNavAgentLocation();
	const AActor* Listener = Foes()->Listener();
	const AActor* Walker = Foes()->Walker();
	if (Area.ExpandBy(45.).IsInsideOrOn(FVector2D(Hero)) ||
		(Listener && Area.ExpandBy(45.).IsInsideOrOn(FVector2D(Listener->GetActorLocation())))) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerCabinetTip), false, Live.Original.Get());
	if (Walker) Query.AddIgnoredActor(Walker);
	if (GetWorld()->OverlapBlockingTestByChannel(Plan.End+FVector(0,0,50), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeBox(FVector(Plan.Extent, 48.)), Query))
	{
		UE_LOG(LogProjectSande, Display, TEXT("Cabinet blocked: occupied footprint %s"), *Plan.End.ToString());
		return false;
	}
	if (!TowerClearance::KeepsRoutes(GetWorld(), Space.Rooms[Room].Bounds, Hero, Live.Original.Get(), Area)) return false;
	if (!Walker) return true;
	const FVector From = Walker->GetActorLocation();
	if (!Area.IsInsideOrOn(FVector2D(From)))
		return !Area.ExpandBy(TowerMotion::BodyRadius).IsInsideOrOn(FVector2D(From));
	// Move the target just past the leading edge. Never teleport through another body.
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav) return false;
	const FVector Direction = Live.Def->Direction;
	const FVector Side(-Direction.Y, Direction.X, 0.);
	const double Along = FVector::DotProduct(Plan.End - From, Direction) + 55.;
	// Recast may inset the front edge along a nearby wall. Check a narrow
	// fan in the fall direction and keep the nearest unobstructed landing.
	double Best = BIG_NUMBER;
	int32 Projected = 0;
	for (double Extra : {48., 60., 72., 84.})
	for (double Offset : {0., 12., -12., 24., -24., 36., -36., 48., -48.})
	{
		FNavLocation Candidate;
		const FVector Requested = From + Direction * (Along + Extra) + Side * Offset;
		if (FVector::Dist2D(From, Requested) > Best + 10.) continue;
		if (!Nav->ProjectPointToNavigation(Requested, Candidate, FVector(10,10,55)) ||
			FVector::Dist2D(Requested, Candidate.Location) > 10.) continue;
		++Projected;
		const FVector Point(Candidate.Location.X, Candidate.Location.Y, From.Z);
		const double Travel = FVector::Dist2D(From, Point);
		if (Travel >= Best || FVector::DotProduct(Point-From, Direction) <= Along + 45. ||
			Area.ExpandBy(45.).IsInsideOrOn(FVector2D(Point)) || !Sight.CanTrace(From, Point) ||
			FVector::Dist2D(Hero, Point) < 85. || (Listener && FVector::Dist2D(Listener->GetActorLocation(), Point) < 85.)) continue;
		const FVector Lift(0,0,90);
		if (GetWorld()->SweepTestByChannel(From+Lift, Point+Lift, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(TowerMotion::BodyRadius, 85.f), Query)) continue;
		Eject = Point;
		bHit = true;
		Best = Travel;
	}
	if (!bHit)
		UE_LOG(LogProjectSande, Display, TEXT("Cabinet blocked: no clear ejection from %s, projected candidates=%d"), *From.ToString(), Projected);
	return bHit;
}
