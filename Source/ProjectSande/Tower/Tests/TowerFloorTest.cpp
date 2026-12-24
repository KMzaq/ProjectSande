#include "Tower/TowerFloor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tower/TowerConversation.h"
#include "Tower/TowerSightComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerFloorTest, "Tower.Floors.Profiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerFloorTest::RunTest(const FString& Parameters)
{
	const FTowerFloor& Apartment = TowerFloors::ForPackage(TEXT("/Game/Tower/Maps/Lvl_Apartment"));
	const FTowerFloor& Annex = TowerFloors::ForPackage(TEXT("/Game/Tower/Maps/Lvl_Backrooms"));
	for (const FTowerFloor* Floor : {&Apartment, &Annex})
	{
		TestTrue(TEXT("Gameplay registered"), Floor->bPlayable);
		TestTrue(TEXT("Valid authored layout"), Floor->ValidationError().IsEmpty());
		TestEqual(TEXT("Entry room"), Floor->Space.FindRoomAt({-640,-1040}), Floor->Space.FindRoom(TEXT("101")));
		TestEqual(TEXT("Corridor does not cost sanity"), Floor->Space.FindRoomAt({0,0}), INDEX_NONE);
		TestEqual(TEXT("Fixed interactables"), Floor->Placements.Num(), 14);
		TestEqual(TEXT("One extra per room"), Floor->DropZones.Num(), 6);
		TestEqual(TEXT("Unanswered incidents"), Floor->Incidents.Num(), 4);
		TestTrue(TEXT("Existing 103 team scenario"), Floor->Phone.SupportsRelay());
		const FTowerPlacement* Bell = Floor->Placements.FindByPredicate([](const FTowerPlacement& P)
			{ return P.Type == ETowerSpot::Switch; });
		TestTrue(TEXT("Bell sound is on the accessible side"), Bell &&
			(Bell->Ground + Bell->SoundOffset).Equals(FVector(-15,280,0)));
	}
	const int32 Home = Apartment.Space.FindRoom(TEXT("104"));
	const int32 Copy = Annex.Space.FindRoom(TEXT("104"));
	if (Home == INDEX_NONE || Copy == INDEX_NONE) return false;
	TestTrue(TEXT("Only apartment owns the window link"), Apartment.Space.Rooms[Home].PrepareLink &&
		!Annex.Space.Rooms[Copy].PrepareLink);
	TestEqual(TEXT("Apartment ends at window before link"), Apartment.Space.FindRoomAt({1970,-1245}), INDEX_NONE);
	TestEqual(TEXT("Annex has a continuous copy room"), Annex.Space.FindRoomAt({1970,-1245}), Copy);
	TestEqual(TEXT("Door threshold is map-specific"), Apartment.Space.FindRoomAt({195,-1040}), Home);
	TestEqual(TEXT("Wider annex corridor"), Annex.Space.FindRoomAt({195,-1040}), INDEX_NONE);
	TestFalse(TEXT("Control level has no scenario"), TowerFloors::ForPackage(TEXT("/Game/Tower/Maps/Lvl_Controls")).bPlayable);
	TestFalse(TEXT("A short-name collision must not spawn loot"), TowerFloors::ForPackage(TEXT("/Game/Other/Lvl_Backrooms")).bPlayable);

	// No doors, numbered apartments, phone, guard, walker, or random loot are required.
	FTowerFloor Small;
	Small.bPlayable = true;
	Small.Space.Rooms = {{TEXT("bay"), TEXT("정비실"), TEXT("정비실"), {{-400,-200}, {-100,200}}}};
	Small.Placements = {{ETowerSpot::Exit, {600,0,0}}};
	TestTrue(TEXT("Minimal floor"), Small.ValidationError().IsEmpty());
	TestEqual(TEXT("Room without door"), Small.Space.FindRoomAt({-200,0}), 0);
	TestEqual(TEXT("Threshold excluded"), Small.Space.FindRoomAt({-100,0}), INDEX_NONE);
	TestFalse(TEXT("No inherited enemies"), Small.Encounter.Walker.IsSet() || Small.Encounter.Listener.IsSet());
	TestFalse(TEXT("No inherited relay"), Small.Phone.SupportsRelay());
	Small.Phone.Receiver = TEXT("무전실");
	Small.Phone.MemoRoom = TEXT("자료실");
	Small.Phone.Exit = TEXT("통로");
	FTowerConversation Voice;
	TestTrue(TEXT("Custom local dialogue"), Voice.Begin(1,false,false,Small.Phone).Contains(TEXT("자료실")));
	TestTrue(TEXT("Custom clue destination"), Voice.ClueLine().Contains(TEXT("통로")));
	Small.Space.Rooms.Add(FTowerRoom{TEXT("bay"), TEXT("창고"), TEXT("창고"), {{100,-200}, {400,200}}});
	TestFalse(TEXT("Reject duplicate room ids"), Small.ValidationError().IsEmpty());

	const FBox2D Horizontal({-90,-8}, {90,8});
	const FBox2D Vertical({-8,-90}, {8,90});
	TestTrue(TEXT("Horizontal door face"), UTowerSightComponent::DoorFace(Horizontal, {0,-60,0}).Equals({0,-10,0}));
	TestTrue(TEXT("Vertical door face"), UTowerSightComponent::DoorFace(Vertical, {60,0,0}).Equals({10,0,0}));
	return true;
}
#endif
