#include "Tower/TowerTactics.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerBudgetTest, "Tower.Combat.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerBudgetTest::RunTest(const FString&)
{
	using namespace TowerTactics;
	TestEqual(TEXT("Start AP"), PlayerAP, 6);
	TestEqual(TEXT("4m"), MovePaid(400.), 0);
	TestEqual(TEXT("Tolerance at 4m"), MovePaid(400.009), 0);
	TestEqual(TEXT("Above tolerance"), MovePaid(400.011), 1);
	TestEqual(TEXT("4.01m"), MovePaid(401.), 1);
	TestEqual(TEXT("5m"), MovePaid(500.), 1);
	TestEqual(TEXT("5.01m"), MovePaid(501.), 2);
	TestEqual(TEXT("9.4m"), MovePaid(940.), 6);
	TestEqual(TEXT("5m quietly"), ExtraAP(0., 500., true), 6);
	TestEqual(TEXT("Quiet limit"), WalkLimit(0., PlayerAP, true), 500.);
	int32 Charged = 0;
	for (int32 Cm = 0; Cm < 500; ++Cm) Charged += ExtraAP(Cm, 1., false);
	TestEqual(TEXT("Five hundred 1cm moves"), Charged, 1);
	TestEqual(TEXT("Paid remainder"), ExtraAP(401., 99., false), 0);
	TestEqual(TEXT("Cross next metre"), ExtraAP(500., 1., false), 1);
	TestEqual(TEXT("2m normally, then 1m quietly"), ExtraAP(200., 100., true), 0);
	TestEqual(TEXT("Then 50cm quietly"), PlayerAP - ExtraAP(400., 50., true), 5);
	TestEqual(TEXT("Strike and guard leave free movement"), WalkLimit(0., PlayerAP - AttackCost - GuardCost, false), 400.);
	TestEqual(TEXT("Approach 5.2m and strike"), ExtraAP(0., 520., false) + AttackCost, 6);
	TestEqual(TEXT("Approach 6m and strike"), ExtraAP(0., 600., false) + AttackCost, 6);
	TestEqual(TEXT("Approach 6.01m and strike"), ExtraAP(0., 601., false) + AttackCost, 7);
	TestEqual(TEXT("Reserve the strike before movement"), WalkLimit(0., PlayerAP - AttackCost, false), 600.);
	TestEqual(TEXT("Cancel after 4.5m"), PlayerAP - MovePaid(450.), 5);
	TestEqual(TEXT("Remaining prepaid distance even at zero AP"), WalkLimit(450., 0, false), 50.);
	return true;
}
#endif
