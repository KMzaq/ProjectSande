#include "TowerFloor.h"

#include "Engine/World.h"
#include "ProjectSande.h"
#include "UObject/Package.h"

FString FTowerFloor::ValidationError() const
{
	if (!bPlayable) return {};
	if (Space.MaskHalfExtent <= 0.) return TEXT("Invalid sight mask extent");
	auto InMask = [this](FVector2D Point)
	{
		return FMath::Abs(Point.X) < Space.MaskHalfExtent && FMath::Abs(Point.Y) < Space.MaskHalfExtent;
	};
	TSet<FString> Ids;
	for (const FTowerRoom& Room : Space.Rooms)
	{
		if (Room.Id.IsEmpty() || Ids.Contains(Room.Id)) return TEXT("Missing or repeated room id: ") + Room.Id;
		Ids.Add(Room.Id);
		const FVector2D Size = Room.Bounds.GetSize();
		if (Size.X <= 0. || Size.Y <= 0. || !InMask(Room.Bounds.Min) || !InMask(Room.Bounds.Max))
			return TEXT("Invalid room bounds: ") + Room.Id;
	}
	if (!PhoneRoom.IsEmpty() && !Ids.Contains(PhoneRoom)) return TEXT("Unknown phone room: ") + PhoneRoom;
	bool bPhone = false;
	bool bExit = false;
	for (const FTowerPlacement& P : Placements)
	{
		if (!InMask(FVector2D(P.Ground))) return TEXT("Placement outside the sight mask");
		if (P.Type == ETowerSpot::Loose && P.Loot.IsEmpty()) return TEXT("Empty loose item");
		bPhone |= P.Type == ETowerSpot::Phone;
		bExit |= P.Type == ETowerSpot::Exit;
	}
	if (!bExit) return TEXT("Missing floor exit");
	TSet<FName> FixtureIds;
	for (const FTowerFixture& F : Fixtures)
	{
		if (F.Id.IsNone() || FixtureIds.Contains(F.Id)) return TEXT("Invalid or repeated fixture id: ") + F.Id.ToString();
		FixtureIds.Add(F.Id);
		if (!InMask(FVector2D(F.Origin)) || !InMask(FVector2D(F.Approach)) ||
			FVector::Dist2D(F.Origin, F.Approach) > 160. || Space.FindRoomAt(FVector2D(F.Origin)) == INDEX_NONE ||
			Space.FindRoomAt(FVector2D(F.Origin)) != Space.FindRoomAt(FVector2D(F.Approach)) ||
			!F.Direction.IsNormalized() || !FMath::IsNearlyZero(F.Direction.Z) ||
			!FMath::IsNearlyZero(F.Direction.X * F.Direction.Y) || F.Mesh.IsNone() != (F.Kind == ETowerFixture::Copier))
			return TEXT("Invalid fixture geometry or source: ") + F.Id.ToString();
	}
	if (DropZones.Num() > ExtraLoot.Num()) return TEXT("Too few bonus items for the drop zones");
	for (const FTowerDropZone& Zone : DropZones)
	{
		if (!InMask(FVector2D(Zone.From)) || !InMask(FVector2D(Zone.To))) return TEXT("Drop outside the sight mask");
		if (Zone.LinkId.IsEmpty()) continue;
		const int32 Room = Space.FindRoom(Zone.LinkId);
		if (Room == INDEX_NONE || !Space.Rooms[Room].PrepareLink) return TEXT("Unknown link: ") + Zone.LinkId;
	}
	TSet<ETowerIncident> Seen;
	for (const FTowerIncident& Incident : Incidents)
	{
		if (!Incident.Eligible || Seen.Contains(Incident.Kind)) return TEXT("Missing trigger or duplicate incident");
		Seen.Add(Incident.Kind);
		if (Incident.Kind == ETowerIncident::Call && !bPhone) return TEXT("Ringing event without a phone");
		if (Incident.Kind == ETowerIncident::Watcher && !Encounter.Listener.IsSet()) return TEXT("Watcher without a guard");
		if (Incident.Kind == ETowerIncident::Reflection && !InMask(FVector2D(Incident.Spawn)))
			return TEXT("Reflection outside the sight mask");
	}
	return {};
}

namespace TowerFloors
{
	const FTowerFloor& ForPackage(const FString& PackageName)
	{
		// Package paths are unique even when a showcase or a test map has the same short name.
		struct FEntry { const TCHAR* Package; FTowerFloor Profile; };
		static const FEntry Registry[] = {
			{TEXT("/Game/Tower/Maps/Lvl_Apartment"), Apartment()},
			{TEXT("/Game/Tower/Maps/Lvl_Backrooms"), Backrooms()}
		};
		for (const FEntry& Entry : Registry)
			if (PackageName == Entry.Package) return Entry.Profile;
		static const FTowerFloor Unregistered;
		return Unregistered;
	}

	const FTowerFloor& Resolve(const UWorld* World)
	{
		const FString Package = World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
		const FTowerFloor& Floor = ForPackage(Package);
		const FString Error = Floor.ValidationError();
		if (!Error.IsEmpty())
		{
			UE_LOG(LogProjectSande, Error, TEXT("Invalid TOWER floor %s: %s"), *Package, *Error);
			return ForPackage(FString());
		}
		return Floor;
	}
}
