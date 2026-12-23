#include "Tower/TowerPlayerController.h"

#if !UE_BUILD_SHIPPING

#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "ProjectSande.h"
#include "Tower/TowerEncounter.h"
#include "Tower/TowerPhone.h"
#include "Tower/TowerRun.h"
#include "Tower/TowerSightComponent.h"
#include "UnrealClient.h"

// -game -TowerRunTest [-TowerOffline | -TowerLLMTest] [-TowerCapture] [-TowerDeathTest]
// -TowerOffline -TowerRetryTest exercises GPT recovery without a real HTTP request.
// -TowerOffline -TowerCombatTest replaces the clear route with an isolated corridor fight.
// The floor traversal test covers routes between rooms. Jump between its checkpoints here
// so each gameplay check can use real interactions without depending on random patrol timing.
namespace TowerRunTest
{
	// Pure conversation checks also run in the offline scenario. A draft or
	// repeated preparation must not mutate memory, inventory or hostility.
	const TCHAR* CheckPhoneDialogue()
	{
		using FContact = FTowerConversation;
		using EBeat = FContact::EBeat;
		using EProof = FContact::EProof;
		using EGift = FContact::EGift;
		auto Speak = [](FContact& Contact, const FString& Message, const FString& Intent = FString())
		{
			const auto Turn = Contact.Prepare(Message);
			Contact.Commit(Turn, Message, Intent, Contact.Fallback(Turn));
			return Turn.Beat;
		};

		const EBeat Expected[] = {EBeat::Share, EBeat::Withhold, EBeat::Withhold, EBeat::Laugh};
		for (int32 Id = 0; Id < 4; ++Id)
		{
			FContact Contact;
			Contact.Begin(Id, false, false);
			if (Contact.Prepare(TEXT("저기요. 계단은 어떻게 지나가죠?")).Beat != Expected[Id] ||
				Contact.Prepare(TEXT("여기서 어떻게 나가?")).Beat != Expected[Id])
				return TEXT("voice response");
			if (Contact.Prepare(TEXT("경비 일지를 가져왔어요.")).Beat == EBeat::Share)
				return TEXT("unearned gift");
			Speak(Contact, TEXT("괜찮아"), TEXT("care"));
			if (Contact.Trust) return TEXT("ambiguous reassurance");
			Speak(Contact, TEXT("괜찮으세요?"));
			Speak(Contact, TEXT("괜찮으세요!!"));
			if (Contact.Trust != 1) return TEXT("duplicate kindness");
			Speak(Contact, TEXT("제가 도와줄게요."));
			if (Contact.Trust != 2 || Speak(Contact, TEXT("계단은요?")) != EBeat::Share || Contact.Gift != EGift::Pending)
				return TEXT("rapport");
		}

		FContact Guard;
		Guard.Begin(1, true, false);
		if (Guard.Prepare(TEXT("네, 봤어요.")).Verified != EProof::Memo ||
			Guard.Prepare(TEXT("102호에서 경비 아저씨가 쓴 거 봤어요.")).Verified != EProof::Memo ||
			Guard.Prepare(TEXT("이게 꿈일지도 몰라.")).Input.Proof != EProof::None ||
			Guard.Exchanges || Guard.bClue || Guard.Gift != EGift::None)
			return TEXT("contextual memo offer");
		for (const TCHAR* Text : { TEXT("일지는 못 찾았어."), TEXT("일지 봤어?"), TEXT("일지 봤어. 아니, 못 봤어."),
			TEXT("경비 일지를 가져왔다고 했어요."), TEXT("손거울을 가져왔어."), TEXT("일지를 찾아봤어요."),
			TEXT("일지를 찾았는데 안 보여 줄래."), TEXT("경비 일지를 찾았는데 보여 드릴 수 없어요."),
			TEXT("일지를 찾았는데 잃어버렸어요."), TEXT("경비 일지를 찾았어요. 두고 왔어요."),
			TEXT("일지를 찾았는데 지금은 없어요.") })
			if (Guard.Prepare(Text).Beat == EBeat::Share) return TEXT("unverified or denied proof");
		if (Guard.Prepare(TEXT("일지를 찾았는데 나갈 방법이 없나요?")).Verified != EProof::Memo)
			return TEXT("valid proof with a second question");
		if (Speak(Guard, TEXT("그 경비 일지 말인데요.")) != EBeat::Clarify ||
			Speak(Guard, TEXT("네, 갖고 있어요.")) != EBeat::Share || Guard.Gift != EGift::Pending)
			return TEXT("clarify proof");
		Guard.RecordGift(false);
		Guard.RecordGift(true);
		Guard.Begin(1, false, true);
		if (Guard.Gift != EGift::Floor || Guard.Prepare(TEXT("일지를 가져왔어.")).Verified != EProof::None ||
			Speak(Guard, TEXT("손거울을 가져왔어.")) != EBeat::Share || Guard.Gift != EGift::Floor)
			return TEXT("gift receipt or stale inventory");

		FContact Collector;
		Collector.Begin(3, true, false);
		if (Collector.Prepare(TEXT("네, 봤어요.")).Verified != EProof::None ||
			Collector.Prepare(TEXT("엄마가 죽으면 좋겠어.")).Input.bConfession ||
			Collector.Prepare(TEXT("내 친구는 후회가 없어.")).Input.bConfession)
			return TEXT("unrelated question or confession");
		if (Speak(Collector, TEXT("죽기 전에 엄마 목소리라도 한번 듣고 싶어.")) != EBeat::Share ||
			!Collector.bClue || Collector.Gift != EGift::None) return TEXT("confession clue");
		for (int32 I = 0; I < 5; ++I) Speak(Collector, TEXT("여보세요."));
		Collector.Begin(3, false, false);
		const FString Memory = Collector.Direction(Collector.Prepare(TEXT("내 말 기억해?")), true);
		if (!Memory.Contains(TEXT("returning")) || !Memory.Contains(TEXT("confession"))) return TEXT("pinned memory");

		FContact Promise;
		Promise.Begin(1, true, false);
		if (Speak(Promise, TEXT("일지를 가져올게요.")) == EBeat::Share || Promise.bClue) return TEXT("premature promise");
		Promise.Begin(1, true, false);
		const auto FollowUp = Promise.Prepare(TEXT("네, 가져왔어요."));
		if (FollowUp.Verified != EProof::Memo || !Promise.Direction(FollowUp, true).Contains(TEXT("promised_memo")))
			return TEXT("redial promise");
		Speak(Promise, TEXT("네, 가져왔어요."));
		if (Promise.Direction(Promise.Prepare(TEXT("기억나세요?")), true).Contains(TEXT("promised_memo")))
			return TEXT("fulfilled promise");

		FContact Caller;
		Caller.Begin(2, false, true);
		if (Caller.Prepare(TEXT("응, 갖고 있어.")).Verified != EProof::Mirror ||
			Speak(Caller, TEXT("닥쳐.")) != EBeat::Warn) return TEXT("mirror or warning");
		Caller.Begin(2, false, true);
		for (const TCHAR* Text : { TEXT("저 사람이 날 죽인대."), TEXT("‘꺼져’라고 했어."), TEXT("사과할 생각 없어."),
			TEXT("미안하지 않아."), TEXT("전화가 꺼져."), TEXT("널 죽이지 않을게.") })
			if (Speak(Caller, Text) != EBeat::Withhold || !Caller.bWarned || Caller.bIntrusion)
				return TEXT("false escalation or apology");
		if (Speak(Caller, TEXT("아까는 미안했어요.")) != EBeat::Apology || Caller.bWarned ||
			Speak(Caller, TEXT("꺼져.")) != EBeat::Warn || Speak(Caller, TEXT("널 죽인다.")) != EBeat::Intrusion)
			return TEXT("apology and repeated threat");

		FContact Voice;
		Voice.Begin(2, false, true);
		const auto Locked = Voice.Prepare(TEXT("계단은요?"));
		FString Leak = TEXT("계단에서 먼 복도 비상벨을 울려.");
		FString Grant = TEXT("녹음기를 가방에 넣었어.");
		if (Voice.AcceptReply(Locked, Leak, false) || Voice.AcceptReply(Locked, Grant, true) ||
			Voice.Direction(Locked, false).Contains(TEXT("비상벨"))) return TEXT("locked reply");
		for (const TCHAR* Invalid : {TEXT("복도 비상벨을 울리세요."), TEXT("복도 비상벨을 누르면 돼."),
			TEXT("청취자는 소리만 좇는다."), TEXT("청취자는 소리에 반응해."), TEXT("녹음기를 드릴게요.")})
		{
			FString Draft(Invalid);
			if (Voice.AcceptReply(Locked, Draft, true)) return TEXT("premature clue or gift");
		}
		const auto Deal = Voice.Prepare(TEXT("손거울을 찾았어."));
		FString Refusal = TEXT("말해 줄 수 없어.");
		if (Voice.AcceptReply(Deal, Refusal, true)) return TEXT("contradictory intro");
		FString Lead = TEXT("…이번만이야.");
		if (!Voice.AcceptReply(Deal, Lead, false) || !Lead.EndsWith(Voice.ClueLine()) || Lead.Len() > 72 ||
			!Voice.Direction(Deal, true).Contains(TEXT("offered_mirror"))) return TEXT("guaranteed clue");
		return nullptr;
	}

	enum class EStep
	{
		Title, Begin, Explore, Supply, Pack, Items, Journal, Pause, CheckPause, Resume, Fight, Flash, Stun, EndTurn, Recovery,
		Strike, Victory, Room102, Room103, Dial, Reply, Offer, HangUp, Warning, AttackCall, Hall, Approach, Alarm, Lure, Stairs,
		Exit, Confirm, Clear, Defeat, Death, Opening, FollowStrike, Transition, Skip, Join, Cover, Hide, Pursuit, Reacquire,
		Withdraw, Escape, AlarmEntry, LastOpponent, BreakAway, Finish, Done,
		Tactics, ViewShove, SneakOut, WalkBack, Footsteps, BackToStart, CrossHall, Revisit104, Deep104
	};

	struct FScenario
	{
		TWeakObjectPtr<ATowerPlayerController> Owner;
		EStep Step = EStep::Title;
		float Age = 0.f;
		float Elapsed = 0.f;
		double SentAt = 0.;
		int32 PreviousHP = 0;
		float PreviousSanity = 0.f;
		int32 Cells = 0;
		TArray<FString> Attempts;
		TArray<FString> Contexts;
		bool bModel = false;
		bool bListenerActed = false;
		FVector LastHeard = FVector::ZeroVector;

		void Next(EStep NextStep)
		{
			Step = NextStep;
			Age = 0.f;
		}

		void Capture(const TCHAR* Name) const
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"))) return;
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("AgentTools/Run");
			IFileManager::Get().MakeDirectory(*Dir, true);
			FScreenshotRequest::RequestScreenshot(Dir / Name, true, false, false, FIntRect(), true);
		}
	};
}

void TickTowerRunTest(ATowerPlayerController& PC, float DeltaSeconds)
{
	using namespace TowerRunTest;
	using Page = ETowerPage;
	using Item = ETowerItem;
	using Action = ETowerAction;
	static const bool bDeath = FParse::Param(FCommandLine::Get(), TEXT("TowerDeathTest"));
	static const bool bLLM = FParse::Param(FCommandLine::Get(), TEXT("TowerLLMTest"));
	static const bool bOffline = FParse::Param(FCommandLine::Get(), TEXT("TowerOffline"));
	static const bool bRetryTest = FParse::Param(FCommandLine::Get(), TEXT("TowerRetryTest"));
	static const bool bCombatTest = FParse::Param(FCommandLine::Get(), TEXT("TowerCombatTest"));
	static FScenario Test;
	if (Test.Owner.Get() != &PC)
	{
		Test = FScenario();
		Test.Owner = &PC;
		PC.SimulatedPointer = FVector2D(-10000, -10000);
	}
	if (Test.Step == EStep::Done) return;

	UTowerRun& Run = *PC.Run;
	UTowerEncounter& Enemy = *PC.Encounter;
	UTowerPhone& Phone = *PC.Phone;
	auto Fail = [&](const TCHAR* Reason)
	{
		UE_LOG(LogProjectSande, Error,
			TEXT("TOWER_RUN_TEST FAIL step=%d reason=%s page=%d hp=%d ap=%d turn=%d walker=%d enemy=%d listener=%d hidden=%d pos=%s"),
			int32(Test.Step), Reason, int32(Run.Page), Run.HP, Run.AP, Enemy.TurnNumber(), Enemy.WalkerHP(),
			int32(Enemy.EnemyTurn()), int32(Enemy.ListenerJoined()), Enemy.HiddenRounds(), *PC.GetNavAgentLocation().ToString());
		Test.Next(EStep::Done);
		FPlatformMisc::RequestExitWithStatus(false, 1);
	};
	// HTTP uses wall time. A headless game can advance much faster than the inference service.
	if (Test.Step != EStep::Reply && Test.Step != EStep::Offer) Test.Elapsed += DeltaSeconds;
	Test.Age += DeltaSeconds;
	if (Test.Elapsed > 55.f) return Fail(TEXT("timeout"));
	if (!PC.GetPawn() || FScreenshotRequest::IsScreenshotRequested()) return;

	auto Checkpoint = [&](double X, double Y, EStep Next)
	{
		PC.CancelMove();
		PC.GetPawn()->SetActorLocation(FVector(X, Y, 98), false, nullptr, ETeleportType::TeleportPhysics);
		PC.RecenterCamera();
		Test.Next(Next);
	};
	auto Spot = [&](ETowerSpot Type)
	{
		return Run.Spots.IndexOfByPredicate([Type](const FTowerSpot& S) { return S.Type == Type; });
	};
	auto Count = [&](Item Id)
	{
		const int32 Slot = Run.Bag.Find(Id);
		return Slot == INDEX_NONE ? 0 : Run.Bag.Slots[Slot].Count;
	};
	auto Select = [&](Item Id)
	{
		if (Run.Page == Page::Explore) Run.Act(Action::Bag);
		Run.Act(Action::Slot, Run.Bag.Find(Id));
	};
	auto CloseMenu = [&]()
	{
		if (Run.Page == Page::Pack || Run.Page == Page::Log) Run.Act(Action::Back);
	};
	auto TacticsBlocked = [&]()
	{
		const int32 Points = Run.AP;
		const Item Target = Run.Target;
		const bool bGuarding = Run.bGuarding, bSneaking = Run.bSneaking;
		Run.Act(Action::Shove);
		Run.Act(Action::Guard);
		Run.Act(Action::Sneak);
		return Run.AP == Points && Run.Target == Target && Run.bGuarding == bGuarding && Run.bSneaking == bSneaking;
	};
	auto GuardAbsorbsFirstHit = [&](int32 Damage)
	{
		// Hit through the real callback, then restore the escape scenario's health.
		if (!Enemy.OnDamage || !Run.bGuarding) return false;
		const int32 Health = Run.HP;
		const float Sanity = Run.Sanity;
		Enemy.OnDamage(Damage);
		if (Run.bGuarding || Run.HP != Health - Damage / 2) return false;
		Enemy.OnDamage(Damage);
		if (Run.HP != Health - Damage / 2 - Damage) return false;
		Run.HP = Health;
		Run.Sanity = Sanity;
		return true;
	};
	// Check the buttons drawn by the previous frame without writing the tester's preferences.
	auto GraphicsReady = [&]()
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"))) return true;
		if (Run.GetGraphicsPreset() < 0 || Run.GetGraphicsPreset() > 2) return false;
		if (FParse::Param(FCommandLine::Get(), TEXT("TowerPerformance")) && Run.GetGraphicsPreset() != 0) return false;
		int32 Mask = 0;
		for (const FTowerButton& Button : Run.Buttons)
		{
			if (Button.Page == Run.Page && Button.Action == Action::Graphics && Button.Index >= 0 && Button.Index < 3)
				Mask |= 1 << Button.Index;
		}
		if (Mask != 7) return false;
		if (!FParse::Param(FCommandLine::Get(), TEXT("TowerGraphicsTest"))) return true;
		// Explicit opt-in only with an isolated settings directory.
		FString UserDir;
		if (!FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir) || UserDir.IsEmpty()) return false;
		const int32 Initial = Run.GetGraphicsPreset();
		IConsoleVariable* Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		IConsoleVariable* Shadows = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ShadowQuality"));
		if (!Scale || !Shadows) return false;
		constexpr float Percent[] = {62.5f, 80.f, 100.f};
		constexpr int32 Quality[] = {0, 3, 5};
		for (int32 Index : {0, 1, 2, Initial})
		{
			const FTowerButton* Target = Run.Buttons.FindByPredicate([Index](const FTowerButton& Button)
			{
				return Button.Action == Action::Graphics && Button.Index == Index;
			});
			if (!Target || !Run.Click(Target->Bounds.GetCenter())) return false;
			Run.InitializeGraphics();
			if (Run.GetGraphicsPreset() != Index || !FMath::IsNearlyEqual(Scale->GetFloat(), Percent[Index])
				|| Shadows->GetInt() != Quality[Index]) return false;
		}
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_GRAPHICS_TEST PASS page=%d"), int32(Run.Page));
		return true;
	};

	switch (Test.Step)
	{
	case EStep::Title:
		if (bCombatTest && (!bOffline || bLLM || bDeath || bRetryTest))
			return Fail(TEXT("combat test needs a separate offline run"));
		if (bRetryTest && (!bOffline || bLLM || bDeath)) return Fail(TEXT("retry test needs the offline clear scenario"));
		if (Test.Age < 2.f || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC)) break;
		if (!Run.Enabled || Run.Page != Page::Title || Run.CanWalk()) return Fail(TEXT("title"));
		if (!GraphicsReady()) return Fail(TEXT("title graphics"));
		Test.Capture(TEXT("Title.png"));
		Test.Next(EStep::Begin);
		break;
	case EStep::Begin:
		if (const TCHAR* Failure = CheckPhoneDialogue()) return Fail(Failure);
		Run.Act(Action::Begin);
		Test.Next(EStep::Explore);
		break;
	case EStep::Explore:
		if (Test.Age < .65f) break;
		if (Run.Page != Page::Explore || !Run.CanWalk() || !Enemy.Walker() || !Enemy.Walker()->IsHidden())
			return Fail(TEXT("initial exploration or hidden walker"));
		if (!FMath::IsNearlyEqual(Run.Sanity, 100.f)) return Fail(TEXT("sanity at spawn"));
		if (const auto* Link = PC.GetSight().FindLink(TEXT("104")); !Link || Link->bConnected ||
			PC.WasPointSeen(Link->ToFloor({840, 65, 1}))) return Fail(TEXT("104 should start disconnected"));
		Test.Capture(TEXT("Explore.png"));
		Test.Next(EStep::Supply);
		break;
	case EStep::Supply:
		if (bDeath)
		{
			Checkpoint(-690, 1040, EStep::Room103);
			break;
		}
		if (Run.Spots.IsEmpty() || !Run.SpotVisible(0)) return Fail(TEXT("101 supplies not visible"));
		Run.Interact(0);
		Test.Next(EStep::Pack);
		break;
	case EStep::Pack:
		if (PC.IsMovingOnPath() || Test.Age < .4f) break;
		Test.Cells = Count(Item::Cell);
		if (!Run.Bag.Has(Item::Lamp) || Test.Cells < 1) return Fail(TEXT("101 supplies"));
		if (Run.Page == Page::Explore) Run.Act(Action::Bag);
		if (Run.Page != Page::Pack || Run.CanWalk()) return Fail(TEXT("bag"));
		Test.Capture(TEXT("Pack.png"));
		Test.Next(EStep::Items);
		break;
	case EStep::Items:
	{
		// Inject consumables so shuffled drops cannot skip either inventory path.
		Run.AdjustSanity(-45.f);
		const float Before = Run.Sanity;
		const int32 Calm = Count(Item::Calm);
		if (!Run.Bag.Add(Item::Calm)) return Fail(TEXT("calm fixture"));
		Select(Item::Calm);
		Run.Act(Action::Use);
		if (Run.Sanity <= Before || Count(Item::Calm) != Calm) return Fail(TEXT("sanity recovery"));
		const int32 Chalk = Count(Item::Chalk);
		const int32 WorldItems = Run.Spots.Num();
		if (!Run.Bag.Add(Item::Chalk)) return Fail(TEXT("chalk fixture"));
		Select(Item::Chalk);
		Run.Act(Action::Drop);
		if (Count(Item::Chalk) != Chalk || Run.Spots.Num() <= WorldItems) return Fail(TEXT("drop"));
		CloseMenu();
		Run.Act(Action::Journal);
		Test.Next(EStep::Journal);
		break;
	}
	case EStep::Journal:
		if (Test.Age < .25f) break;
		if (Run.Page != Page::Log || Run.Journal.IsEmpty()) return Fail(TEXT("journal"));
		Test.Capture(TEXT("Journal.png"));
		Test.Next(EStep::Pause);
		break;
	case EStep::Pause:
		CloseMenu();
		Run.Act(Action::Pause);
		if (Run.Page != Page::Pause || Run.CanWalk()) return Fail(TEXT("pause"));
		Test.Next(EStep::CheckPause);
		break;
	case EStep::CheckPause:
		if (Test.Age < .25f) break;
		if (!GraphicsReady()) return Fail(TEXT("pause graphics"));
		Test.Capture(TEXT("Pause.png"));
		Test.Next(EStep::Resume);
		break;
	case EStep::Resume:
		Run.Act(Action::Resume);
		if (!Run.CanWalk() || !Enemy.Walker()) return Fail(TEXT("resume"));
		if (bCombatTest)
		{
			Checkpoint(0, -1005, EStep::Opening);
			break;
		}
		// Patrol direction varies by seed. Face the hero to exercise ordinary detection.
		Enemy.Walker()->SetActorRotation(FRotator(0, 180, 0));
		Test.PreviousHP = Run.HP;
		Test.PreviousSanity = Run.Sanity;
		Checkpoint(400, -1040, EStep::Fight);
		break;
	case EStep::Fight:
		if (Run.InTransition() || (bDeath && Enemy.EnemyTurn()) || Test.Age < .6f) break;
		if (!Run.InFight() || Enemy.EnemyTurn() || !Enemy.WalkerJoined() || !Enemy.Walker() || Enemy.Walker()->IsHidden()
			|| Enemy.TurnNumber() != 1 || Run.AP != 10 || !Run.CanWalk())
			return Fail(TEXT("first player turn"));
		if (bDeath && Run.HP != Test.PreviousHP - 16) return Fail(TEXT("phone counterattack must hit once"));
		if (!bDeath && Run.HP != Test.PreviousHP) return Fail(TEXT("damage before ordinary player turn"));
		if (!bDeath && !FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity - UTowerRun::FirstVisitCost))
			return Fail(TEXT("first visit to 104"));
		if (!bDeath)
		{
			if (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC)) break;
			const auto* Link = PC.GetSight().FindLink(TEXT("104"));
			if (!Link || !Link->bConnected || PC.GetSight().InLinkedSpace()) return Fail(TEXT("104 connection"));
			const FVector Across = Link->ToFloor({150, 0, 0});
			const float Cm = PC.RouteLength(Across);
			if (FMath::Abs(Cm - 940.f) > 12.f || Run.PathCost(Cm) != 10 || Run.AP != 10)
				return Fail(TEXT("104 combat movement quote"));
			UTowerEncounter::FTrail Trail;
			Enemy.Plan(Trail, Enemy.Walker()->GetActorLocation(), Across);
			if (Trail.Points.IsEmpty() || FVector::Dist2D(Trail.Points.Last(), Across) > 15. ||
				!Enemy.Hears(Enemy.Walker(), Across, 1000.f) || Enemy.Hears(Enemy.Walker(), Across, 350.f))
				return Fail(TEXT("104 pursuit or sound across link"));
		}
		Test.Capture(TEXT("Encounter.png"));
		Test.Next(bDeath ? EStep::Defeat : EStep::Flash);
		break;
	case EStep::Flash:
		Test.PreviousHP = Run.HP;
		Run.Act(Action::Flash);
		Test.Next(EStep::Stun);
		break;
	case EStep::Stun:
		if (Test.Age < .4f) break;
		if (Run.AP != 7 || Count(Item::Cell) != Test.Cells - 1 || Enemy.StunTurns() != 1)
			return Fail(TEXT("flashlight cost or stun"));
		Test.Capture(TEXT("Stun.png"));
		Test.Next(EStep::EndTurn);
		break;
	case EStep::EndTurn:
		Run.Act(Action::EndTurn);
		Test.Next(EStep::Recovery);
		break;
	case EStep::Recovery:
		if (Enemy.EnemyTurn() || Test.Age < .2f) break;
		if (Enemy.TurnNumber() != 2 || !Enemy.IsDazed() || Run.HP != Test.PreviousHP || Run.AP != 10)
			return Fail(TEXT("stun recovery"));
		if (!Enemy.Walker()) return Fail(TEXT("walker lost"));
		if (FVector::Dist2D(PC.GetNavAgentLocation(), Enemy.Walker()->GetActorLocation()) > 170.
			&& !PC.MoveToFloor(Enemy.Walker()->GetActorLocation() - FVector(120, 0, 0)))
			return Fail(TEXT("combat movement"));
		Test.Next(EStep::Strike);
		break;
	case EStep::Strike:
		if (Enemy.EnemyTurn() || PC.IsMovingOnPath() || Test.Age < .3f) break;
		if (Run.AP < 4)
		{
			Run.Act(Action::EndTurn);
			break;
		}
		{
			const int32 Health = Enemy.WalkerHP();
			const int32 Points = Run.AP;
			Run.Act(Action::Attack);
			if (Enemy.WalkerHP() != Health - 20 || (Enemy.Walker() && Run.AP != Points - 4))
				return Fail(TEXT("strike cost or damage"));
			Test.Next(Enemy.Walker() ? EStep::Strike : EStep::Victory);
		}
		break;
	case EStep::Victory:
		if (Run.InTransition() || Test.Age < .4f) break;
		if (Run.InFight() || Enemy.WasEscape() || Enemy.WalkerHP() != 0 || !Run.CanWalk()) return Fail(TEXT("victory"));
		Test.PreviousSanity = Run.Sanity;
		Checkpoint(2030, -1040, EStep::Deep104);
		break;
	case EStep::Deep104:
	{
		const int32 Find = Run.Spots.IndexOfByPredicate([](const FTowerSpot& S)
		{
			return S.Type == ETowerSpot::Loose && S.Ground.Equals(FVector(2030, -975, 1), 1.);
		});
		if (!PC.GetSight().InLinkedSpace() || !PC.GetSight().AreaName().EndsWith(TEXT("104호")) ||
			!FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity) || !Run.SpotVisible(Find) ||
			!Run.Spots[Find].Model.IsValid() || Run.Spots[Find].Model->IsHidden() || Run.Nearest() != Find)
			return Fail(TEXT("104 rear room sanity or pickup"));
		Checkpoint(-640, -1040, EStep::BackToStart);
		break;
	}
	case EStep::BackToStart:
		if (!FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity)) return Fail(TEXT("revisit to 101"));
		Checkpoint(0, -1040, EStep::CrossHall);
		break;
	case EStep::CrossHall:
		if (!FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity)) return Fail(TEXT("hallway entry"));
		Checkpoint(400, -1040, EStep::Revisit104);
		break;
	case EStep::Revisit104:
		if (!FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity)) return Fail(TEXT("revisit to 104"));
		Checkpoint(-690, 0, EStep::Room102);
		break;
	case EStep::Room102:
	{
		if (Test.Age < .5f) break;
		const int32 Drawer = Run.Spots.IndexOfByPredicate([](const FTowerSpot& S)
		{
			return S.Type == ETowerSpot::Drawer && S.Loot.Contains(Item::Alarm);
		});
		if (Drawer == INDEX_NONE || !Run.SpotVisible(Drawer)) return Fail(TEXT("102 drawer visibility"));
		Run.Interact(Drawer);
		if (!Run.Bag.Has(Item::Alarm) || !Run.Bag.Has(Item::Memo)) return Fail(TEXT("102 supplies"));
		Checkpoint(-690, 1040, EStep::Room103);
		break;
	}
	case EStep::Room103:
		if (Test.Age >= .5f) Checkpoint(-690, 1320, EStep::Dial);
		break;
	case EStep::Dial:
	{
		if (Test.Age < .55f) break;
		const int32 Id = Spot(ETowerSpot::Phone);
		if (!Run.bRinging || Id == INDEX_NONE || !Run.SpotVisible(Id)) return Fail(TEXT("103 phone event"));
		Run.Interact(Id);
		if (Run.Page != Page::Dialogue || !Phone.IsActive() || Phone.Submit(TEXT("  ")))
			return Fail(TEXT("phone submission"));
		if (bDeath)
		{
			if (!Phone.Submit(TEXT("닥쳐.")) || !Phone.IsWarned() || Phone.IsIntrusion())
				return Fail(TEXT("first warning"));
			Test.Capture(TEXT("Warning.png"));
			Test.Next(EStep::Warning);
			break;
		}
		if (bRetryTest)
		{
			Phone.Provider = UTowerPhone::EProvider::Team;
			Phone.TeamAccess = TEXT("mock");
			Phone.SimulatedAttempt = [&Phone]()
			{
				Test.Attempts.Add(Phone.PendingPayload);
				Test.Contexts.Add(Phone.PendingContext);
				// Recover from two 502s, then a backwards clue. The final
				// malformed reply exercises hang-up during a scheduled retry.
				switch (Test.Attempts.Num())
				{
				case 3: Phone.FinishAttempt(200, TEXT(R"({"intent":"rude","line":"복도 비상벨 누르면 소리 때문에 계단으로 유인 가능해."})")); break;
				case 4: Phone.FinishAttempt(200, TEXT(R"({"intent":"care","line":"계단에서 먼 쪽의 복도 비상벨을 울려."})")); break;
				case 5: Phone.FinishAttempt(429, {}); break;
				case 6: Phone.FinishAttempt(401, {}); break;
				case 7: Phone.FinishAttempt(200, TEXT("{}")); break;
				default: Phone.FinishAttempt(502, {}); break;
				}
			};
		}
		if (!Phone.Submit(TEXT("저기요, 계단으로 가려면 어떻게 해야 하죠?")))
			return Fail(TEXT("first question"));
		if (bRetryTest && (!Phone.IsRetrying() || !Phone.IsWaiting() || Phone.Contact.Exchanges != 0
			|| Phone.Submit(TEXT("중복 입력")))) return Fail(TEXT("retry wait"));
		Test.SentAt = FPlatformTime::Seconds();
		Test.Next(EStep::Reply);
		break;
	}
	case EStep::Warning:
	{
		if (Test.Age < .5f) break;
		Run.Act(Action::HangUp);
		Run.Interact(Spot(ETowerSpot::Phone));
		if (!Phone.IsActive() || !Phone.IsWarned() || Phone.Lines().Num() != 3
			|| Phone.ReconnectIndex() != 3 || Phone.ReconnectLine().IsEmpty()
			|| !Phone.Submit(TEXT("아까는 미안했어요.")) || Phone.IsWarned())
			return Fail(TEXT("redial and apology"));
		if (!Phone.Submit(TEXT("꺼져.")) || !Phone.IsWarned() || Phone.IsIntrusion()
			|| !Phone.Submit(TEXT("닥쳐.")) || !Phone.IsIntrusion()) return Fail(TEXT("escalation"));
		Test.PreviousHP = Run.HP;
		Test.Capture(TEXT("Intrusion.png"));
		Test.Next(EStep::AttackCall);
		break;
	}
	case EStep::AttackCall:
		if (Run.Page == Page::Dialogue && Test.Age < .6f) break;
		if (Run.Page == Page::Dialogue) Run.Act(Action::HangUp);
		if (Phone.IsActive() || !Run.InFight() || !Enemy.EnemyTurn() || Enemy.ListenerActing() || Run.CanWalk())
			return Fail(TEXT("intrusion encounter"));
		Test.Next(EStep::Fight);
		break;
	case EStep::Reply:
		if (FPlatformTime::Seconds() - Test.SentAt > 22.) return Fail(TEXT("phone timeout"));
		if (Phone.IsWaiting()) break;
		if (Phone.HasClue() || Phone.HasGift() || Run.bKnow || Phone.Lines().Num() != 3 || Phone.UsedModel() != bLLM)
			return Fail(TEXT("refusal, provider or unearned clue"));
		if (bRetryTest && (Test.Attempts.Num() != 2 || Test.Attempts[0] != Test.Attempts[1]
			|| Test.Contexts[0] != TEXT("v2") || Test.Contexts[0] != Test.Contexts[1]
			|| Phone.Contact.Exchanges != 1 || Phone.Provider != UTowerPhone::EProvider::Team
			|| Phone.TeamAccess != TEXT("mock") || Phone.ProviderNotice.IsEmpty()))
			return Fail(TEXT("single fallback and preserved provider"));
		Test.Capture(TEXT("Refusal.png"));
		if (!Phone.Submit(TEXT("102호에서 경비 일지를 찾았어요. 이걸 보여 드리면 계단을 지나는 법을 알려 줄래요?")))
			return Fail(TEXT("offer"));
		Test.SentAt = FPlatformTime::Seconds();
		Test.Next(EStep::Offer);
		break;
	case EStep::Offer:
		if (FPlatformTime::Seconds() - Test.SentAt > 22.) return Fail(TEXT("second phone timeout"));
		if (Phone.IsWaiting()) break;
		Test.bModel = Phone.UsedModel();
		if (!Phone.HasClue() || !Phone.HasGift() || Phone.Lines().Num() != 5 || Phone.Lines().Last().IsEmpty())
			return Fail(TEXT("phone clue"));
		if (bRetryTest && (Test.Attempts.Num() != 4 || Test.Attempts[2] != Test.Attempts[3]
			|| Test.Contexts[2] != Test.Contexts[3] || !Test.Contexts[2].Contains(TEXT("offered_memo"))
			|| Phone.Contact.Exchanges != 2 || !Phone.UsedModel() || !Phone.ProviderNotice.IsEmpty()
			|| !Phone.Lines().Last().Contains(TEXT("계단에서 먼"))))
			return Fail(TEXT("next question recovery"));
		if (!bRetryTest && ((bLLM && !Test.bModel) || (bOffline && Test.bModel))) return Fail(TEXT("phone provider"));
		Test.Capture(TEXT("Phone.png"));
		Test.Next(EStep::HangUp);
		break;
	case EStep::HangUp:
	{
		if (bRetryTest)
		{
			if (!Phone.Submit(TEXT("들리세요?")) || Phone.IsWaiting() || Phone.UsedModel()
				|| !Phone.Submit(TEXT("아직 거기 있어요?")) || Phone.IsWaiting() || Phone.UsedModel()
				|| Test.Attempts.Num() != 6 || Phone.Lines().Num() != 9)
				return Fail(TEXT("auth and quota must not repeat"));
		}
		const TArray<FString> Completed = Phone.Lines();
		if (bRetryTest && (!Phone.Submit(TEXT("여보세요?")) || !Phone.IsRetrying()
			|| Test.Attempts.Num() != 7 || Test.Attempts.Last().Contains(Completed[1])))
			return Fail(TEXT("bounded history before hang up"));
		// The retry variant also exercises a full inventory at delivery.
		const FTowerPack SavedPack = Run.Bag;
		const int32 SpotCount = Run.Spots.Num();
		if (bRetryTest)
		{
			for (Item Id : {Item::Lamp, Item::Cell, Item::Aid, Item::Calm, Item::Chalk, Item::Key, Item::Mirror})
				if (!Run.Bag.Has(Id)) Run.Bag.Add(Id);
			if (Run.Bag.Find(Item::None) != INDEX_NONE) return Fail(TEXT("full pack setup"));
		}
		Run.Act(Action::HangUp);
		if (bRetryTest && (Phone.IsWaiting() || Phone.IsRetrying() || Phone.RetryTimer.IsValid()
			|| !Phone.PendingContext.IsEmpty() || Phone.Lines() != Completed)) return Fail(TEXT("cancel queued retry"));
		if (Phone.IsActive() || Run.Page != Page::Explore || !Run.bKnow) return Fail(TEXT("hang up"));
		if (bRetryTest)
		{
			if (Count(Item::Recorder) || Phone.Contact.Gift != FTowerConversation::EGift::Floor ||
				Run.Spots.Num() != SpotCount+1 || Run.Spots.Last().Type != ETowerSpot::Loose ||
				!Run.Spots.Last().Loot.Contains(Item::Recorder)) return Fail(TEXT("floor receipt"));
			Run.Bag = SavedPack;
			Run.Interact(SpotCount);
		}
		else if (Phone.Contact.Gift != FTowerConversation::EGift::Bag) return Fail(TEXT("bag receipt"));
		if (Count(Item::Recorder) != 1) return Fail(TEXT("phone gift"));
		Run.Interact(Spot(ETowerSpot::Phone));
		if (Phone.Lines() != Completed || !Phone.IsActive() || Phone.HasGift() || Phone.ReconnectLine().IsEmpty() ||
			Phone.ReconnectIndex() != Completed.Num()) return Fail(TEXT("caller memory"));
		if (bRetryTest)
		{
			Phone.Provider = UTowerPhone::EProvider::Team;
			Phone.SimulatedAttempt = [&Phone]()
			{
				Test.Attempts.Add(Phone.PendingPayload);
				Test.Contexts.Add(Phone.PendingContext);
				Phone.FinishAttempt(200, TEXT(R"({"intent":"neutral","line":"…다시 말해 줄게."})"));
			};
			if (!Phone.Submit(TEXT("계단은요?")) || !Phone.UsedModel() || Phone.HasGift() ||
				!Test.Contexts.Last().Contains(TEXT("returning")) || !Test.Contexts.Last().Contains(TEXT("floor")) ||
				!Test.Attempts.Last().Contains(Phone.ReconnectLine()) || !Phone.Lines().Last().EndsWith(Phone.Contact.ClueLine()))
				return Fail(TEXT("redial context"));
			for (int32 I = 0; I < 3; ++I)
				if (!Phone.Submit(TEXT("계단은요?"))) return Fail(TEXT("reconnect rollover"));
			if (Phone.ReconnectIndex() != INDEX_NONE || !Test.Attempts.Last().Contains(Phone.Lines()[0]))
				return Fail(TEXT("preserve greeting after rollover"));
		}
		Run.Act(Action::HangUp);
		if (Count(Item::Recorder) != 1 || Run.Spots.Num() != SpotCount + (bRetryTest ? 1 : 0)) return Fail(TEXT("duplicate gift"));
		Checkpoint(0, 890, EStep::Hall);
		break;
	}
	case EStep::Hall:
		if (Test.Age < .65f) break;
		if (!Enemy.ExitBlocked() || !Enemy.Listener() || Enemy.Listener()->IsHidden())
			return Fail(TEXT("listener guard"));
		Test.Capture(TEXT("Listener.png"));
		Test.Next(EStep::Approach);
		break;
	case EStep::Approach:
		Checkpoint(0, 450, EStep::Alarm);
		break;
	case EStep::Alarm:
		if (Test.Age < .45f) break;
		Select(Item::Alarm);
		Run.Act(Action::Use);
		if (Run.Target != Item::Alarm || !Run.Place(FVector::ZeroVector) || Run.Bag.Has(Item::Alarm)
			|| !Enemy.IsLured())
			return Fail(TEXT("place alarm"));
		Test.Next(EStep::Lure);
		break;
	case EStep::Lure:
		if (Test.Age < 2.6f) break;
		if (Enemy.ExitBlocked() || !Enemy.IsLured() || Enemy.LureTime() >= 18.f || Run.Solved < 2)
			return Fail(TEXT("listener did not follow sound"));
		Test.Capture(TEXT("Lure.png"));
		Test.Next(EStep::Stairs);
		break;
	case EStep::Stairs:
		Checkpoint(330, 1760, EStep::Exit);
		break;
	case EStep::Exit:
	{
		if (Test.Age < .6f) break;
		const int32 Id = Spot(ETowerSpot::Exit);
		if (Id == INDEX_NONE || !Run.SpotVisible(Id)) return Fail(TEXT("stair visibility"));
		Run.Interact(Id);
		if (Run.Page != Page::Exit) return Fail(TEXT("exit prompt"));
		Test.Capture(TEXT("Exit.png"));
		Test.Next(EStep::Confirm);
		break;
	}
	case EStep::Confirm:
		Run.Act(Action::ConfirmExit);
		Test.Next(EStep::Clear);
		break;
	case EStep::Clear:
		if (Test.Age < .5f) break;
		if (Run.Page != Page::Clear || Run.CanWalk()) return Fail(TEXT("floor clear"));
		Test.Capture(TEXT("Clear.png"));
		Test.Next(EStep::Finish);
		break;
	case EStep::Defeat:
		if (Run.Page == Page::Death) Test.Next(EStep::Death);
		else if (!Enemy.EnemyTurn() && Test.Age > .25f)
		{
			if (!Run.InFight() || Enemy.TurnNumber() > 8) return Fail(TEXT("enemy attacks"));
			Run.Act(Action::EndTurn);
			Test.Age = 0.f;
		}
		break;
	case EStep::Death:
		if (Test.Age < .5f) break;
		if (Run.HP > 0 || Run.CanWalk()) return Fail(TEXT("death state"));
		Test.Capture(TEXT("Death.png"));
		Test.Next(EStep::Finish);
		break;
	case EStep::Opening:
	{
		// Use real path following against a scripted patrol step. The first
		// approach alone will end 2.35 m away and cannot land a strike.
		Enemy.WakeListener();
		Enemy.IdleRemaining = 8.f;
		AActor* Walker = Enemy.Walker();
		if (!Enemy.Listener() || !Walker || Run.InFight() ||
			!Walker->SetActorLocationAndRotation(FVector(0, -640, 0), FRotator(0, 90, 0)))
			return Fail(TEXT("corridor setup"));
		Walker->SetActorHiddenInGame(!PC.IsPointVisible(Walker->GetActorLocation()));
		if (!Enemy.CanApproachStrike() || Enemy.CanOpenStrike()) return Fail(TEXT("approach range"));
		Run.Act(Action::Guard);
		Run.Act(Action::Shove);
		Run.Act(Action::Sneak);
		if (Run.bGuarding || !Run.bSneaking || Run.PathCost(125.f) != 0 || Run.InFight())
			return Fail(TEXT("exploration tactics"));
		Run.Act(Action::Sneak);
		if (Run.bSneaking) return Fail(TEXT("resume normal walking"));
		Run.Act(Action::Attack);
		if (!PC.IsMovingOnPath() || Run.InFight() || Enemy.WalkerHP() != 60) return Fail(TEXT("queued strike"));
		if (!TacticsBlocked() || !PC.IsMovingOnPath()) return Fail(TEXT("tactics interrupted approach"));
		PC.CancelMove();
		Test.PreviousHP = Run.HP;
		Run.Act(Action::Attack);
		if (!PC.IsMovingOnPath() || !Walker->SetActorLocation(FVector(0, -530, 0))) return Fail(TEXT("strike setup"));
		Test.Next(EStep::FollowStrike);
		break;
	}
	case EStep::FollowStrike:
	{
		if (!Run.InFight() && PC.IsMovingOnPath() && Test.Age < 5.f) break;
		if (!Run.InFight() || !Run.InTransition() || Run.CanWalk() || Enemy.EnemyTurn() ||
			!Enemy.WalkerJoined() || Enemy.ListenerJoined() || Enemy.WalkerHP() != 40 || Run.AP != 10)
			return Fail(TEXT("free opening strike or distant listener"));
		Run.Act(Action::Attack);
		Run.Act(Action::EndTurn);
		Run.Act(Action::Bag);
		if (!TacticsBlocked() || Run.Page != Page::Explore || Enemy.WalkerHP() != 40 || Enemy.EnemyTurn() || Run.AP != 10)
			return Fail(TEXT("input during entry"));
		Run.Act(Action::Pause);
		Run.SkipTransition();
		if (Run.Page != Page::Pause || !Run.InTransition()) return Fail(TEXT("pause during entry"));
		Run.Act(Action::Resume);
		if (Run.Page != Page::Explore || Run.CanWalk()) return Fail(TEXT("resume during entry"));
		Test.Next(EStep::Transition);
		break;
	}
	case EStep::Transition:
		if (Run.InTransition() && Run.TransitionAlpha() < .4f) break;
		Test.Capture(TEXT("Opening.png"));
		Test.Next(EStep::Skip);
		break;
	case EStep::Skip:
		Run.SkipTransition();
		if (Run.InTransition() || !Run.CanWalk() || Enemy.TurnNumber() != 1 || Run.AP != 10)
			return Fail(TEXT("skip entry"));
		if (!Enemy.Listener() || !Enemy.Listener()->SetActorLocation(FVector(0, PC.GetNavAgentLocation().Y + 900., 0)))
			return Fail(TEXT("listener setup"));
		Test.Next(EStep::Join);
		break;
	case EStep::Join:
		// A blind listener at 9 m is too far to make contact but can hear the second blow.
		if (Enemy.ListenerJoined() || Enemy.CanOpenStrike()) return Fail(TEXT("premature join or repeated opener"));
		for (ETowerSpot Kind : {ETowerSpot::Phone, ETowerSpot::Exit})
		{
			FTowerSpot& Object = Run.Spots[Spot(Kind)];
			const FVector Original = Object.Ground;
			Object.Ground = PC.GetNavAgentLocation() + FVector(0, 400, 0);
			Run.Interact(Spot(Kind));
			Object.Ground = Original;
			if (PC.IsMovingOnPath() || Run.AP != 10 || Run.Page != Page::Explore)
				return Fail(TEXT("blocked interaction spent AP"));
		}
		Run.Act(Action::Attack);
		if (Enemy.WalkerHP() != 20 || Run.AP != 6 || !Enemy.ListenerJoined() || !Enemy.WalkerJoined())
			return Fail(TEXT("strike cost or noise join"));
		Test.Capture(TEXT("Joined.png"));
		Test.Next(EStep::Tactics);
		break;
	case EStep::Tactics:
	{
		if (!Enemy.Walker() || !Enemy.CanShove()) return Fail(TEXT("shove range"));
		if (FParse::Param(FCommandLine::Get(), TEXT("TowerCapture")))
		{
			for (Action Command : {Action::Shove, Action::Guard, Action::Sneak})
			{
				if (!Run.Buttons.ContainsByPredicate([Command](const FTowerButton& Button)
					{ return Button.Action == Command && Button.bEnabled; }))
					return Fail(TEXT("tactics HUD controls"));
			}
		}
		if (!Run.Bag.Add(Item::Chalk)) return Fail(TEXT("chalk targeting setup"));
		Select(Item::Chalk);
		Run.Act(Action::Use);
		if (Run.Target != Item::Chalk || !TacticsBlocked()) return Fail(TEXT("tactics during targeting"));
		PC.RightClick();
		Run.Bag.Take(Item::Chalk);

		// Pin the walker against the wall, then push down the clear lane towards 101.
		AActor* Walker = Enemy.Walker();
		const FVector Hero = PC.GetNavAgentLocation();
		const FVector Wall(138, Hero.Y, 0);
		if (!Walker->SetActorLocation(Wall) || !Enemy.CanStrike()) return Fail(TEXT("wall shove setup"));
		Run.Act(Action::Shove);
		if (Run.AP != 6 || !Walker->GetActorLocation().Equals(Wall, .1)) return Fail(TEXT("blocked shove"));
		Run.Act(Action::Guard);
		Run.Act(Action::Guard);
		if (!Run.bGuarding || Run.AP != 3) return Fail(TEXT("guard cost or stacking"));
		const FVector Start(Hero.X, Hero.Y - 150., 0);
		if (!Walker->SetActorLocation(Start) || !Enemy.CanShove()) return Fail(TEXT("clear shove setup"));
		Run.Act(Action::Shove);
		if (Run.AP != 1 || Enemy.WalkerHP() != 20 || Enemy.CanShove() ||
			FVector::Dist2D(Walker->GetActorLocation(), Start - FVector(0, 200, 0)) > 2.)
			return Fail(TEXT("shove distance, damage or cost"));
		PC.bTestTacticalView = true;
		Test.Next(EStep::ViewShove);
		break;
	}
	case EStep::ViewShove:
		if (Test.Age < .4f) break;
		if (!PC.TacticalView() || Run.AP != 1 || !Run.bGuarding) return Fail(TEXT("tactical view changed turn"));
		Run.Act(Action::Guard);
		Run.Act(Action::Shove);
		if (Run.AP != 1 || !Run.bGuarding) return Fail(TEXT("out of budget actions"));
		Test.Capture(TEXT("GuardAndShove.png"));
		Test.Next(EStep::Cover);
		break;
	case EStep::Cover:
		PC.bTestTacticalView = false;
		Checkpoint(-690, 0, EStep::Hide);
		break;
	case EStep::Hide:
		// Both actors are close, but the walls of 102 break line of sight.
		if (!Run.InFight() || !Enemy.LostContact() || Enemy.FocusEnemy() || Enemy.HiddenRounds() != 0
			|| !Enemy.Walker() || !Enemy.Listener() || !Enemy.Walker()->IsHidden() || !Enemy.Listener()->IsHidden())
			return Fail(TEXT("cover and camera visibility"));
		Test.bListenerActed = false;
		Run.Act(Action::EndTurn);
		if (!Enemy.EnemyTurn() || Enemy.ListenerActing() || Run.CanWalk()) return Fail(TEXT("walker turn order"));
		if (!TacticsBlocked()) return Fail(TEXT("tactics on enemy turn"));
		if (Enemy.TurnNumber() == 1 && !GuardAbsorbsFirstHit(16)) return Fail(TEXT("walker guard mitigation"));
		Test.Next(EStep::Pursuit);
		break;
	case EStep::Pursuit:
		if (Enemy.EnemyTurn())
		{
			if (Enemy.TurnNumber() == 2 && !Run.bGuarding) return Fail(TEXT("guard expired during enemy phase"));
			if (Enemy.ListenerActing()) Test.bListenerActed = true;
			break;
		}
		if (!Test.bListenerActed || !Run.InFight() || Enemy.HiddenRounds() != 1 || !Enemy.LostContact()
			|| Run.AP != 10 || Run.HP != Test.PreviousHP)
			return Fail(TEXT("one hidden round per enemy team"));
		if (Run.bGuarding) return Fail(TEXT("unused guard carried into player turn"));
		if (Enemy.TurnNumber() == 2)
		{
			Checkpoint(0, -700, EStep::Reacquire);
			break;
		}
		if (Enemy.TurnNumber() != 3) return Fail(TEXT("turn after renewed contact"));
		Test.Capture(TEXT("Hiding.png"));
		Test.Next(EStep::Withdraw);
		break;
	case EStep::Withdraw:
		Run.Act(Action::EndTurn);
		if (!Enemy.EnemyTurn()) return Fail(TEXT("last enemy phase missing"));
		Test.Next(EStep::Escape);
		break;
	case EStep::Reacquire:
		if (!Run.InFight() || Enemy.LostContact() || Enemy.HiddenRounds() != 0 || !Enemy.FocusEnemy())
			return Fail(TEXT("contact resets escape progress"));
		// Both passes stay 2.75–2.85 m from the listener, outside contact range.
		if (!Enemy.Listener() || !Enemy.Listener()->SetActorLocation(FVector(0, -1375, 0)))
			return Fail(TEXT("footstep setup"));
		Test.LastHeard = Enemy.LastHeard;
		Checkpoint(-70, -1100, EStep::SneakOut);
		break;
	case EStep::SneakOut:
		Test.PreviousSanity = Run.Sanity;
		if (Run.PathCost(125.f) != 2 || Run.PathCost(100.f) != 1) return Fail(TEXT("normal path rounding"));
		Run.Act(Action::Sneak);
		if (!Run.bSneaking || Run.PathCost(125.f) != 3 || Run.PathCost(100.f) != 2 ||
			!PC.MoveToFloor(FVector(70, -1100, 0)) || Run.AP != 7)
			return Fail(TEXT("sneak path cost"));
		if (!TacticsBlocked() || !PC.IsMovingOnPath()) return Fail(TEXT("tactics during combat movement"));
		Test.Next(EStep::WalkBack);
		break;
	case EStep::WalkBack:
		if (PC.IsMovingOnPath()) break;
		if (PC.GetNavAgentLocation().X < 50. || Run.AP != 7 || !Enemy.LastHeard.Equals(Test.LastHeard))
			return Fail(TEXT("quiet footsteps alerted listener"));
		Run.Act(Action::Sneak);
		if (Run.bSneaking || !PC.MoveToFloor(FVector(-70, -1100, 0)) || Run.AP != 5)
			return Fail(TEXT("normal walk cost"));
		Test.Next(EStep::Footsteps);
		break;
	case EStep::Footsteps:
		if (PC.IsMovingOnPath()) break;
		if (!FMath::IsNearlyEqual(Run.Sanity, Test.PreviousSanity)) return Fail(TEXT("sanity during hallway movement"));
		if (PC.GetNavAgentLocation().X > -50. || Run.AP != 5 || Enemy.LastHeard.Equals(Test.LastHeard) ||
			FVector::Dist2D(Enemy.LastHeard, PC.GetNavAgentLocation()) > 100.)
			return Fail(TEXT("normal footsteps did not reach listener"));
		Run.Act(Action::Guard);
		if (!Run.bGuarding || Run.AP != 2) return Fail(TEXT("unused guard setup"));
		Checkpoint(-690, 0, EStep::Hide);
		break;
	case EStep::Escape:
		if (Enemy.EnemyTurn() || Run.InTransition()) break;
		if (Run.InFight() || !Enemy.WasEscape() || !Run.CanWalk() || Enemy.WalkerJoined() || Enemy.ListenerJoined()
			|| Enemy.WalkerHP() != 20 || Run.HP != Test.PreviousHP)
			return Fail(TEXT("escape after two consecutive rounds"));
		// A lure that was already ringing before detection must keep working.
		// The guard is outside the 12 m radius of the next killing blow.
		if (!Enemy.Walker() || !Enemy.Listener() ||
			!Enemy.Walker()->SetActorLocationAndRotation(FVector(0, -550, 0), FRotator(0, -90, 0)) ||
			!Enemy.Listener()->SetActorLocation(FVector(0, 550, 0))) return Fail(TEXT("alarm setup"));
		Enemy.Noise(FVector(0, 1000, 0), 18.f);
		Checkpoint(0, -700, EStep::AlarmEntry);
		break;
	case EStep::AlarmEntry:
		if (!Run.InTransition() || !Enemy.WalkerJoined() || !Enemy.ListenerJoined() || !Enemy.IsLured()
			|| Enemy.EnemyTurn() || Enemy.TurnNumber() != 1) return Fail(TEXT("preexisting lure join"));
		Run.SkipTransition();
		Run.Act(Action::Attack);
		if (Enemy.WalkerJoined() || Enemy.Walker() || !Run.InFight() || Run.AP != 6 || !Enemy.LostContact())
			return Fail(TEXT("killing blow with remaining participant"));
		Run.Act(Action::Guard);
		Run.Act(Action::EndTurn);
		if (!Enemy.ListenerActing()) return Fail(TEXT("listener-only turn"));
		if (!GuardAbsorbsFirstHit(26)) return Fail(TEXT("listener guard mitigation"));
		Test.Next(EStep::LastOpponent);
		break;
	case EStep::LastOpponent:
		if (Enemy.EnemyTurn()) break;
		if (!Run.InFight() || !Enemy.Listener() || Enemy.Listener()->GetActorLocation().Y < 800.
			|| !Enemy.IsLured() || Enemy.HiddenRounds() != 1 || Run.HP != Test.PreviousHP)
			return Fail(TEXT("listener follows a preexisting lure"));
		Run.Act(Action::EndTurn);
		Test.Next(EStep::BreakAway);
		break;
	case EStep::BreakAway:
		if (Enemy.EnemyTurn() || Run.InTransition()) break;
		if (Run.InFight() || !Enemy.WasEscape() || !Run.CanWalk() || Run.HP != Test.PreviousHP)
			return Fail(TEXT("escape from listener"));
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_COMBAT_TEST PASS"));
		Test.Next(EStep::Finish);
		break;
	case EStep::Finish:
		if (Test.Age < .35f) break;
		Test.Next(EStep::Done);
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_RUN_TEST PASS ending=%s model=%d seed=%d elapsed=%.2fs retry_mock=%d"),
			bCombatTest ? TEXT("combat") : bDeath ? TEXT("death") : TEXT("clear"),
			int32(Test.bModel && !bRetryTest), Run.Seed, Test.Elapsed, int32(bRetryTest));
		FPlatformMisc::RequestExitWithStatus(false, 0);
		break;
	case EStep::Done:
		break;
	}
}

#endif
