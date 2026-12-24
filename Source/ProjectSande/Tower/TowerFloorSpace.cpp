#include "TowerFloorSpace.h"

#include "TowerRoomBuilder.h"

int32 FTowerFloorSpace::FindRoom(const FString& Id) const
{
	return Rooms.IndexOfByPredicate([&Id](const FTowerRoom& Room) { return Room.Id == Id; });
}

int32 FTowerFloorSpace::FindRoomAt(FVector2D Point) const
{
	// Crossing the threshold counts. Merely standing on its centre line does not.
	return Rooms.IndexOfByPredicate([Point](const FTowerRoom& Room) { return Room.Bounds.IsInside(Point); });
}

namespace TowerFloors
{
	// Both existing plans use the same public landings. New layouts can provide
	// arbitrary labelled regions, independent of the number and order of rooms.
	static FTowerFloorSpace SharedLandings()
	{
		FTowerFloorSpace Space;
		Space.DefaultArea = TEXT("1F   /   공용 복도");
		Space.Areas = {
			{TEXT("1F   /   승강기 앞"), {{-700,-1960}, {200,-1560}}},
			{TEXT("1F   /   비상계단"), {{-200,1560}, {700,1960}}}
		};
		return Space;
	}

	FTowerFloorSpace ApartmentSpace()
	{
		FTowerFloorSpace Space = SharedLandings();
		Space.Rooms = {
			{TEXT("101"), TEXT("101호"), TEXT("1F   /   101호"), {{-1190,-1560}, {-190,-520}}},
			{TEXT("102"), TEXT("102호"), TEXT("1F   /   102호"), {{-1190,-520}, {-190,520}}},
			{TEXT("103"), TEXT("103호"), TEXT("1F   /   103호"), {{-1190,520}, {-190,1560}}},
			{TEXT("104"), TEXT("104호"), TEXT("1F   /   104호"), {{190,-1560}, {1190,-520}}, TowerSpace::Prepare104},
			{TEXT("105"), TEXT("105호"), TEXT("1F   /   105호"), {{190,-520}, {1190,520}}},
			{TEXT("106"), TEXT("106호"), TEXT("1F   /   106호"), {{190,520}, {1190,1560}}}
		};
		return Space;
	}

	FTowerFloorSpace BackroomsSpace()
	{
		FTowerFloorSpace Space = SharedLandings();
		Space.Rooms = {
			{TEXT("101"), TEXT("101호"), TEXT("101호   /   대기실"), {{-1660,-1560}, {-200,-520}}},
			{TEXT("102"), TEXT("102호"), TEXT("102호   /   기록실"), {{-1660,-520}, {-200,520}}},
			{TEXT("103"), TEXT("103호"), TEXT("103호   /   교환실"), {{-1660,520}, {-200,1560}}},
			{TEXT("104"), TEXT("104호"), TEXT("104호   /   복사실"), {{200,-1560}, {2140,-520}}},
			{TEXT("105"), TEXT("105호"), TEXT("105호   /   창고"), {{200,-520}, {1660,520}}},
			{TEXT("106"), TEXT("106호"), TEXT("106호   /   반사실"), {{200,520}, {1660,1560}}}
		};
		return Space;
	}
}
