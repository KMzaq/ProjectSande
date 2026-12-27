#include "Tower/TowerCombatMotion.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Tower/TowerEncounter.h"
#include "Tower/TowerTactics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerMotionTest, "Tower.Combat.ContactAndCollisions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerMotionTest::RunTest(const FString&)
{
	using namespace TowerMotion;
	for (EAction Kind : {EAction::Punch, EAction::Claw, EAction::Listener})
	{
		FAction Command;
		Command.Kind = Kind;
		Command.Age = .399f;
		TestFalse(TEXT("No early contact"), Command.TakeContact());
		Command.Age += 1.f;
		TestTrue(TEXT("A hitch skips past recovery but delivers impact"), Command.TakeContact());
		TestFalse(TEXT("No double contact"), Command.TakeContact());
		FAction Exact;
		Exact.Kind = Kind;
		Exact.Age = .4f;
		TestTrue(TEXT("Exactly at contact"), Exact.TakeContact());
	}

	for (float Distance : {19.f, 20.f, 49.f, 50.f})
	{
		FStop Wall(TowerTactics::ShoveDistance);
		Wall.Offer(EHit::Solid, Distance, Distance - 2.f, TEXT("wall"));
		TestEqual(TEXT("20cm minimum is measured before the inset"), Wall.CanPush(), Distance >= 20.f);
		TestEqual(TEXT("Crash damage"), Wall.WalkerDamage(false, false), Distance >= 50.f ? 10 : 0);
		TestEqual(TEXT("Crash knockdown"), Wall.Drops(false, false), Distance >= 50.f);
		TestEqual(TEXT("No repeat damage on the ground"), Wall.WalkerDamage(false, true), 0);
		TestFalse(TEXT("No refresh on the ground"), Wall.Drops(false, true));
	}
	FStop Free(TowerTactics::ShoveDistance);
	TestEqual(TEXT("Clear shove"), Free.Travel, 200.f);
	TestFalse(TEXT("Clear shove is safe"), Free.Drops(false, false));
	for (EHit Kind : {EHit::FloorEdge, EHit::Hidden, EHit::Other})
	{
		FStop Border(Free);
		Border.Offer(Kind, 72.f, 70.f, TEXT("stop"));
		TestTrue(TEXT("Stop on the safe side"), Border.CanPush() && Border.Travel == 70.f);
		TestFalse(TEXT("No solid bonus"), Border.Drops(false, false));
	}
	FStop Tie(Free);
	Tie.Offer(EHit::Solid, 70.f, 68.f, TEXT("wall"));
	Tie.Offer(EHit::Other, 70.f, 70.f, TEXT("listener"));
	Tie.Offer(EHit::Water, 70.f, 70.f, TEXT("water"));
	TestEqual(TEXT("Solids win a three-way tie"), Tie.WalkerDamage(false, false), 10);
	Tie.Offer(EHit::Other, 65.f, 65.f, TEXT("listener"));
	Tie.Offer(EHit::Water, 65.f, 65.f, TEXT("water"));
	TestTrue(TEXT("Earlier body stops movement without a fall"), Tie.Hit == EHit::Other && !Tie.Drops(true, false));
	Tie.Offer(EHit::Water, 30.f, 30.f, TEXT("water"));
	TestTrue(TEXT("Earlier water drops, never damages"), Tie.Drops(false, false) && Tie.WalkerDamage(false, false) == 0);
	Tie.Offer(EHit::Water, 0.f, 0.f, TEXT("water"));
	TestTrue(TEXT("Starting in water is an entry"), Tie.CanPush() && Tie.Travel == 0.f && Tie.Drops(true, false));

	TestTrue(TEXT("Charge at 3m"), CanPrepare(8.f, 300., false, false, 0));
	TestTrue(TEXT("Charge at 6m"), CanPrepare(8.f, 600., false, false, 0));
	TestFalse(TEXT("Too close"), CanPrepare(8.f, 299., false, false, 0));
	TestFalse(TEXT("Too far"), CanPrepare(8.f, 601., false, false, 0));
	TestFalse(TEXT("No phone charge"), CanPrepare(8.f, 400., true, false, 0));
	TestFalse(TEXT("No dazed charge"), CanPrepare(4.f, 400., false, false, 0));
	TestFalse(TEXT("No charge on rising"), CanPrepare(6.f, 400., false, true, 0));
	TestFalse(TEXT("Cooldown"), CanPrepare(8.f, 400., false, false, 1));
	TestTrue(TEXT("Feet at band edge"), InChargeBand(400., 45. * 45.));
	TestFalse(TEXT("Sidestep"), InChargeBand(400., 46. * 46.));
	TestFalse(TEXT("Past endpoint"), InChargeBand(601., 0.));
	TestFalse(TEXT("Behind origin"), InChargeBand(-1., 0.));
	FStop Dash(ChargeRange);
	TestTrue(TEXT("Miss ends at six metres"), Dash.Travel == 600.f && Dash.ChargeDamage() == 0);
	const float Body = FirstBody(400., 0., HeroSeparation);
	Dash.Offer(EHit::Hero, Body, Body, TEXT("hero"));
	KeepHeroClear(Dash, 400., 0.);
	TestEqual(TEXT("Feet do not overlap on hit"), Dash.Travel, 318.f);
	TestEqual(TEXT("Charge damage"), Dash.ChargeDamage(), 24);
	Dash.Offer(EHit::Solid, 17.f, 15.f, TEXT("door"));
	TestEqual(TEXT("Closing the door protects the player"), Dash.ChargeDamage(), 0);
	TestTrue(TEXT("Even a short charge crashes"), Dash.WalkerDamage(true, false) == 10 && Dash.Drops(true, false));
	constexpr double SideSq = 50. * 50.;
	const float Safe = FirstBody(400., SideSq, HeroSeparation);
	for (EHit Kind : {EHit::Solid, EHit::Water})
	{
		FStop Miss(ChargeRange);
		Miss.Offer(Kind, 400.f, Kind == EHit::Solid ? 398.f : 400.f, TEXT("obstacle"));
		KeepHeroClear(Miss, 400., SideSq);
		TestTrue(TEXT("A sidestep at the obstacle shortens travel"), Miss.Travel == Safe && Miss.Distance == Safe);
		TestTrue(TEXT("No remote collision at the old endpoint"), Miss.Hit == EHit::None && !Miss.Drops(true, false)
			&& Miss.WalkerDamage(true, false) == 0 && Miss.ChargeDamage() == 0);
	}
	FStop PastHero(ChargeRange);
	PastHero.Offer(EHit::Solid, 550.f, 548.f, TEXT("wall"));
	KeepHeroClear(PastHero, 400., SideSq);
	TestTrue(TEXT("A clear sidestep still allows a later crash"), PastHero.Crashes(true) && PastHero.Travel == 548.f);
	FStop ContactTie(ChargeRange);
	ContactTie.Offer(EHit::Solid, Body, Body - 2.f, TEXT("wall"));
	ContactTie.Offer(EHit::Hero, Body, Body, TEXT("hero"));
	ContactTie.Offer(EHit::Water, Body, Body, TEXT("water"));
	KeepHeroClear(ContactTie, 400., 0.);
	TestTrue(TEXT("Separation preserves solid priority at contact"), ContactTie.Crashes(true) && ContactTie.ChargeDamage() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerFallenPoseTest, "Tower.Combat.FallenPose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerFallenPoseTest::RunTest(const FString&)
{
	using namespace TowerMotion;
	FPose Living;
	Living.Fall = 1.f;
	TestEqual(TEXT("Knockdown alone does not advance death"), Living.DeathAlpha, 0.f);
	for (float Start : {0.f, .5f, 1.f})
	{
		const FPose First = FallenPose(Start, 0.f);
		TestTrue(TEXT("Death inherits the last fall weight without a recoil jump"),
			First.Fall == Start && First.DeathAlpha == 0.f && First.Flinch == 0.f);
		const FPose Quarter = FallenPose(Start, Collapse * .25f);
		TestTrue(TEXT("Linear death clock is independent of eased fall"),
			FMath::IsNearlyEqual(Quarter.DeathAlpha, .25f) &&
			FMath::IsNearlyEqual(Quarter.Fall, FMath::Lerp(Start, 1.f, .15625f)));
		const FPose Middle = FallenPose(Start, Collapse * .5f);
		TestTrue(TEXT("Only remaining drop contributes to recoil"),
			FMath::IsNearlyEqual(Middle.Flinch, 1.f - Start));
		for (float Age : {Collapse, Collapse + 1.f})
		{
			const FPose Rest = FallenPose(Start, Age);
			TestTrue(TEXT("Death holds the final pose while the body remains"),
				Rest.DeathAlpha == 1.f && Rest.Fall == 1.f && FMath::IsNearlyZero(Rest.Flinch));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerHeroMotionTest, "Tower.Combat.HeroMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerHeroMotionTest::RunTest(const FString&)
{
	using namespace TowerMotion;
	UTowerEncounter* Encounter = NewObject<UTowerEncounter>();
	FAction& Motion = Encounter->Motion;
	TestTrue(TEXT("No action uses locomotion"), Encounter->HeroMotion(false).Kind == EHeroPose::None);
	Motion.Kind = EAction::Shove;
	Motion.Direction = -FVector::RightVector;
	for (float Fraction : {0.f, .5f, 1.f})
	{
		Motion.Age = ShoveDuration * Fraction;
		const FHeroSample Sample = Encounter->HeroMotion(false);
		TestTrue(TEXT("Shove follows the linear clock and world direction"),
			Sample.Kind == EHeroPose::Shove && Sample.Alpha == Fraction && Sample.Direction.Equals(Motion.Direction));
	}
	Motion.Kind = EAction::Punch;
	Motion.Age = Contact;
	const FHeroSample ContactPose = Encounter->HeroMotion(false);
	TestTrue(TEXT("Contact sampling never resolves the attack"), ContactPose.Kind == EHeroPose::Attack &&
		FMath::IsNearlyEqual(ContactPose.Alpha, Contact / Recovery) && !Motion.bContact && Motion.Age == Contact);
	Encounter->HeroHitAge = .25f;
	Encounter->HeroHitSource = FVector::ForwardVector;
	const FHeroSample Reaction = Encounter->HeroMotion(true);
	TestTrue(TEXT("Hit takes precedence over a swing"), Reaction.Kind == EHeroPose::Hit &&
		FMath::IsNearlyEqual(Reaction.Alpha, .5f) && Reaction.Direction.Equals(Encounter->HeroHitSource));
	Encounter->bHeroDying = true;
	Encounter->HeroHitAge = Collapse + .1f;
	const FHeroSample End = Encounter->HeroMotion(false);
	TestTrue(TEXT("Death holds its final frame"), End.Kind == EHeroPose::Death && End.Alpha == 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerSequenceTest, "Tower.Combat.ChargeAndTurnOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTowerSequenceTest::RunTest(const FString&)
{
	// Exercise the actual participant queue without starting a map or sampling animations.
	UTowerEncounter* Fight = NewObject<UTowerEncounter>();
	Fight->bCombat = Fight->bWalkerJoined = Fight->bListenerJoined = true;
	Fight->bEnemyTurn = Fight->bChargeReady = true;
	Fight->Round = 1;
	Fight->ChargeOrigin = FVector(13., 50., 0.);
	Fight->ChargeDirection = FVector::RightVector;
	FVector Start, End;
	TestTrue(TEXT("Warning is anchored at the recorded origin"), Fight->ChargeLine(Start, End)
		&& Start.Equals(Fight->ChargeOrigin) && End.Equals(FVector(13., 650., 0.)));
	Fight->FinishTurn();
	TestTrue(TEXT("Listener acts after preparation"), Fight->ListenerActing() && Fight->ChargeReady());
	Fight->FinishTurn();
	TestTrue(TEXT("A whole player turn before execution"), !Fight->EnemyTurn() && Fight->ChargeReady()
		&& Fight->TurnNumber() == 2);
	Fight->CancelCharge();
	TestFalse(TEXT("Interruption removes warning"), Fight->ChargeLine(Start, End));
	Fight->bDown = true;
	Fight->Stunned = 1;
	Fight->BeginEnemyAction(false);
	TestTrue(TEXT("Stun prevents rising"), Fight->EnemyAP() == 0 && Fight->IsDown());
	Fight->FinishTurn();
	TestTrue(TEXT("No lost listener turn"), Fight->ListenerActing() && Fight->IsDazed());
	Fight->FinishTurn();
	TestEqual(TEXT("One walker turn of cooldown"), Fight->ChargeCooldown, 1);
	Fight->BeginEnemyAction(false);
	TestTrue(TEXT("Dazed rise leaves 2 AP"), Fight->EnemyAP() == 2 && !Fight->IsDown());
	Fight->FinishTurn();
	Fight->FinishTurn();
	TestEqual(TEXT("Cooldown expires after two walker turns"), Fight->ChargeCooldown, 0);
	Fight->bDown = true;
	Fight->BeginEnemyAction(false);
	TestEqual(TEXT("Normal rise leaves 6 AP"), Fight->EnemyAP(), 6);
	Fight->bChargeReady = true;
	Fight->CancelCharge();
	Fight->FinishTurn();
	Fight->FinishTurn();
	TestEqual(TEXT("Execution turn excluded from cooldown"), Fight->ChargeCooldown, 2);
	for (int32 Phase = 1; Phase <= 2; ++Phase)
	{
		Fight->bHiddenWholePhase = true;
		Fight->BeginEnemyAction(false);
		Fight->FinishTurn();
		TestTrue(TEXT("Escape waits for the listener"), Fight->InCombat() && Fight->ListenerActing());
		Fight->FinishTurn();
		TestEqual(TEXT("Exactly one hidden round per phase"), Fight->HiddenRounds(), Phase);
	}
	TestTrue(TEXT("Two undetected phases end combat"), Fight->WasEscape() && !Fight->InCombat());
	return true;
}
#endif
