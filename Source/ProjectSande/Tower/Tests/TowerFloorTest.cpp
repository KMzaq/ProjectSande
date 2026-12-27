#include "Tower/TowerFloor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tower/TowerConversation.h"
#include "Tower/TowerSightComponent.h"
#include "Tower/TowerProps.h"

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
		int32 Scanners = 0;
		for (const FTowerPlacement& Placement : Floor->Placements)
		{
			if (!Placement.Loot.Contains(ETowerItem::Scanner)) continue;
			++Scanners;
			const int32 Room = Floor->Space.FindRoomAt(FVector2D(Placement.Ground));
			TestTrue(TEXT("Scanner in a supply crate"), Placement.Type == ETowerSpot::Crate &&
				(Room == Floor->Space.FindRoom(TEXT("101")) || Room == Floor->Space.FindRoom(TEXT("106"))));
		}
		TestEqual(TEXT("Scanner supply on both floors"), Scanners, 2);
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
	TestTrue(TEXT("Apartment has no office fixtures"), Apartment.Fixtures.IsEmpty());
	TestEqual(TEXT("Copy room fixture count"), Annex.Fixtures.Num(), 4);
	TSet<FName> Ids;
	int32 Cabinets = 0, Coolers = 0, Copiers = 0;
	for (const auto& Def : Annex.Fixtures)
	{
		TestTrue(TEXT("Unique fixture key"), !Def.Id.IsNone() && !Ids.Contains(Def.Id));
		Ids.Add(Def.Id);
		TestEqual(TEXT("Fixture in copy room"), Annex.Space.FindRoomAt(FVector2D(Def.Origin)), Copy);
		TestEqual(TEXT("Approach in copy room"), Annex.Space.FindRoomAt(FVector2D(Def.Approach)), Copy);
		TestTrue(TEXT("Approach within interaction range"), FVector::Dist2D(Def.Origin, Def.Approach) <= 160.);
		if (Def.Kind == ETowerFixture::Cabinet) ++Cabinets;
		if (Def.Kind == ETowerFixture::Cooler) ++Coolers;
		if (Def.Kind == ETowerFixture::Copier) ++Copiers;
	}
	TestTrue(TEXT("Only one runtime copier and three bound props"), Cabinets == 1 && Coolers == 2 && Copiers == 1);
	if (Annex.Fixtures.Num() == 4)
	{
		FTowerFloor Invalid = Annex;
		Invalid.Fixtures[1].Id = Invalid.Fixtures[0].Id;
		TestFalse(TEXT("Duplicate furniture key"), Invalid.ValidationError().IsEmpty());
	}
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
	TestTrue(TEXT("Empty fixture set is permitted"), Small.Fixtures.IsEmpty());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerPropRulesTest, "Tower.Combat.ThrowAndFurniture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerPropRulesTest::RunTest(const FString&)
{
	using E = ETowerItem;
	TestEqual(TEXT("Single throw cost"), TowerItems::ThrowCost, 2);
	TestEqual(TEXT("Alarm duration"), TowerItems::LureSeconds(E::Alarm), 18.f);
	TestEqual(TEXT("Recorder duration"), TowerItems::LureSeconds(E::Recorder), 15.f);
	int32 Returned = 0;
	for (int32 I = 0; I < int32(E::None); ++I)
	{
		const E Item = E(I);
		TestTrue(TEXT("Every item has landing sound"), TowerItems::ThrowNoise(Item) > 0.f);
		if (TowerItems::Recoverable(Item))
		{
			TestEqual(TEXT("Recoverable items do not lure"), TowerItems::LureSeconds(Item), 0.f);
			++Returned;
		}
	}
	TestEqual(TEXT("Eight recoverable items"), Returned, 8);
	TestFalse(TEXT("Chalk is consumed"), TowerItems::Recoverable(E::Chalk));
	TestEqual(TEXT("Metal impact"), TowerItems::ThrowNoise(E::Cell), 600.f);
	TestEqual(TEXT("Scanner impact without activation"), TowerItems::ThrowNoise(E::Scanner), 500.f);
	for (const double Range : {50., 425., 600.})
	{
		TArray<FVector> Arc;
		const FVector Hand(0.,0.,108.), Floor(Range,0.,6.);
		TowerProps::Arc(Hand,Floor,Arc);
		TestTrue(TEXT("Stable launch and contact"), Arc.Num() >= 2 && Arc[0].Equals(Hand) && Arc.Last().Equals(Floor));
		for (int32 I = 1; I < Arc.Num(); ++I)
		{
			const double T = double(I)/(Arc.Num()-1);
			TestTrue(TEXT("Maximum sweep segment"), FVector::Dist(Arc[I-1],Arc[I]) <= 15.001);
			TestTrue(TEXT("Parabolic lift"), FMath::Abs(Arc[I].Z-FMath::Lerp(Hand.Z,Floor.Z,T)-320.*T*(1.-T)) < .001);
		}
	}
	const FBox2D Cabinet(FVector2D(-55,-27.5),FVector2D(55,27.5));
	TestTrue(TEXT("Across cabinet"), TowerProps::Intersects({-200,0,0},{200,0,0}, Cabinet));
	TestFalse(TEXT("Clear of cabinet"), TowerProps::Intersects({-200,70,0},{200,70,0}, Cabinet));
	TestTrue(TEXT("Account for body"), TowerProps::Intersects({-200,70,0},{200,70,0}, Cabinet.ExpandBy(45.)));
	return true;
}
#endif
