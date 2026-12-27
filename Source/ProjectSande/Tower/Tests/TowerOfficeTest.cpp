#include "Tower/TowerPlayerController.h"

#if !UE_BUILD_SHIPPING
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "ProjectSande.h"
#include "Tower/TowerEncounter.h"
#include "Tower/TowerRun.h"
#include "Tower/TowerSightComponent.h"
#include "UObject/Package.h"
#include "UnrealClient.h"

// /Game/Tower/Maps/Lvl_Backrooms -game -TowerOffline -TowerOfficeTest
// Isolated action checkpoints. This is not a replacement for walking the floor.
void TickTowerOfficeTest(ATowerPlayerController& PC, float Delta)
{
	using Action = ETowerAction;
	using Item = ETowerItem;
	using Pose = TowerMotion::EHeroPose;
	enum class EStage { Start, Aim, Launch, Alarm, Recover, Copier, ToCabinet, Tip, Check, Rise, Detour, Water, Shove,
		Reset, Restart, Done, PausedThrow, GuardRecovery };
	static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"));
	static float Settle = 0.f;
	static EStage Stage = EStage::Start;
	static TWeakObjectPtr<ATowerPlayerController> Owner;
	static int32 Index = 0;
	static int32 BeforeCount = 0;
	static float Age = 0.f;
	static FVector Center;
	static TWeakObjectPtr<AActor> Upright;
	static TWeakObjectPtr<AActor> Falling;
	static TWeakObjectPtr<AActor> Spill;
	static TWeakObjectPtr<AActor> Projectile;
	static float ResumeAt = 0.f;
	if (Stage == EStage::Done) return;
	UTowerRun& Run = *PC.GetRun();
	const FString Map = UWorld::RemovePIEPrefix(PC.GetWorld()->GetOutermost()->GetName());
	auto Fail = [&](const TCHAR* Why)
	{
		UE_LOG(LogProjectSande, Error, TEXT("TOWER_OFFICE_TEST FAIL map=%s stage=%d id=%d reason=%s ap=%d msg=%s"),
			*Map, int32(Stage), Index, Why, Run.AP, *Run.Message);
		Stage = EStage::Done;
		FPlatformMisc::RequestExitWithStatus(false, 1);
	};
	Age += Delta;
	if (Age > 40.f) return Fail(TEXT("timeout"));
	if (!PC.GetPawn() || Age < .75f || FScreenshotRequest::IsScreenshotRequested()) return;
	if (Map != TEXT("/Game/Tower/Maps/Lvl_Backrooms") || !FParse::Param(FCommandLine::Get(), TEXT("TowerOffline")) ||
		!Run.Enabled) return Fail(TEXT("requires playable Backrooms and -TowerOffline"));
	UTowerEncounter& Enemy = *Run.Foes();
	auto Capture = [&](const TCHAR* File)
	{
		if (!bCapture) return;
		const FString Folder = FPaths::ProjectSavedDir() / TEXT("AgentTools/Office");
		IFileManager::Get().MakeDirectory(*Folder, true);
		FScreenshotRequest::RequestScreenshot(Folder / File, true, false, false, FIntRect(), true);
	};
	const FName Names[] = {TEXT("Copy.Cabinet"), TEXT("Copy.CoolerA"), TEXT("Copy.CoolerB"), TEXT("Copy.Copier")};
	auto Find = [&](int32 N)
	{
		const auto* Live = Run.Fixtures.FindByPredicate([&](const FTowerLiveFixture& F) { return F.Def->Id == Names[N]; });
		return Live && Live->Original.IsValid() ? Live->Spot : INDEX_NONE;
	};
	auto Fresh = [&]()
	{
		if (Run.Fixtures.Num() != 4 || Run.PropsBusy() || Run.AlarmTime > 0.f || Run.HeroFrame.Kind != Pose::None) return false;
		for (int32 I = 0; I < 4; ++I)
		{
			const int32 Id = Find(I);
			const FTowerLiveFixture* Live = Run.FixtureFor(Id);
			if (!Run.Spots.IsValidIndex(Id) || Run.Spots[Id].bDone || !Live || Live->Water.IsSet()) return false;
		}
		return true;
	};
	auto CheckTip = [&](bool bSolid)
	{
		AActor* Actor = Falling.Get();
		if (!Actor || Actor == Upright.Get() || !Actor->ActorHasTag(TEXT("ScanTarget")) ||
			Actor->ActorHasTag(TEXT("NoScan"))) return false;
		UStaticMeshComponent* Body = Cast<UStaticMeshComponent>(Actor->GetRootComponent());
		if (!Body || Body->IsCollisionEnabled() != bSolid || Body->CanEverAffectNavigation() != bSolid ||
			Body->ComponentHasTag(TEXT("NoScan"))) return false;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		for (const UStaticMeshComponent* Part : Parts)
		{
			if (Part == Body) continue;
			if (!Part->IsAttachedTo(Body) || !Part->bUseAttachParentBound ||
				!Part->ComponentHasTag(TEXT("NoScan")) || Part->IsCollisionEnabled() ||
				Part->GetGenerateOverlapEvents() || Part->CanEverAffectNavigation()) return false;
		}
		return !bCapture || Parts.Num() > 1;
	};
	auto Place = [&](FVector Point, EStage Next)
	{
		PC.CancelMove();
		PC.GetPawn()->SetActorLocation(FVector(Point.X, Point.Y, 98), false, nullptr, ETeleportType::TeleportPhysics);
		PC.RecenterCamera();
		Settle = bCapture ? .45f : 0.f;
		Stage = Next;
	};
	auto Aim = [&](Item Id)
	{
		Run.Act(Action::Bag);
		Run.Act(Action::Slot, Run.Bag.Find(Id));
		Run.Act(Action::Throw);
		return Run.bThrowing && Run.Target == Id && Run.HeroFrame.Kind == Pose::Throw && Run.HeroFrame.Alpha == 0.f;
	};
	// Reserve enemy-order checks for TowerCombatTest. Use a new player budget
	// at each independent checkpoint without changing the fixture state.
	auto NewTurn = [&]()
	{
		++Enemy.Round;
		Run.TurnSync();
	};
	if (Run.InTransition()) { Run.SkipTransition(); return; }
	if (Stage == EStage::PausedThrow)
	{
		if (Run.Page != ETowerPage::Pause || Run.Flight.Time != 0.f || Run.HeroFrame.Kind != Pose::Throw ||
			Run.HeroFrame.Alpha != .5f || Run.Flight.Model != Projectile) return Fail(TEXT("paused release advanced"));
		if (Age < ResumeAt) return;
		Run.Act(Action::Resume);
		Stage = EStage::GuardRecovery;
		return;
	}
	if (Run.Flight.Item != Item::None)
	{
		if (Run.HeroFrame.Kind != Pose::Throw || !FMath::IsNearlyEqual(Run.HeroFrame.Alpha,
			.5f + .5f * Run.Flight.Time / Run.Flight.Duration)) return Fail(TEXT("flight pose clock"));
	}
	if (Run.Busy()) return;
	if (Settle > 0.f) { Settle -= Delta; return; }
	if (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC)) return;
	if (Stage == EStage::Restart)
	{
		if (Owner.Get() == &PC) return;
		if (!Fresh()) return Fail(TEXT("restart did not restore originals"));
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_OFFICE_TEST PASS map=%s fixtures=4 restart=1"), *Map);
		Stage = EStage::Done;
		FPlatformMisc::RequestExitWithStatus(false, 0);
		return;
	}
	if (Stage == EStage::Start)
	{
		Owner = &PC;
		PC.SimulatedPointer = FVector2D(-10000,-10000);
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_OFFICE_TEST START map=%s"), *Map);
		Run.Act(Action::Begin);
		if (!Fresh() || !Enemy.Walker()) return Fail(TEXT("fixture binding or walker"));
		Enemy.EnterCombat(UTowerEncounter::EOpening::Spotted);
		Run.TurnSync();
		Run.Bag.Add(Item::Alarm);
		Run.Bag.Add(Item::Cell);
		BeforeCount = Run.Collected;
		return Place(FVector(1560,-1010,0), EStage::Aim);
	}
	if (!Run.CanWalk() || !Run.InFight()) return Fail(TEXT("lost player turn"));
	if (Stage == EStage::Aim)
	{
		if (!Aim(Item::Alarm)) return Fail(TEXT("aim"));
		Run.TogglePause();
		if (Run.HeroFrame.Kind != Pose::None) return Fail(TEXT("cancel left throw pose"));
		if (Run.bThrowing || !Aim(Item::Alarm) || Run.ThrowAt({950,-1010,1}) || Run.ThrowAt({980,-1020,1}) ||
			Run.AP != 6 || !Run.Bag.Has(Item::Alarm)) return Fail(TEXT("cancel, distance or partition"));
		const FVector Goal(1560,-1180,1);
		if (bCapture)
		{
			FVector2D Cursor;
			if (!PC.ProjectWorldLocationToScreen(Goal, Cursor)) return Fail(TEXT("throw projection"));
			PC.SimulatedPointer = Cursor;
			Run.SyncHeroPose();
			Capture(TEXT("Throw.png"));
		}
		else Run.QuoteThrow(Goal, Run.PreviewThrow(Goal));
		Stage = EStage::Launch;
		return;
	}
	if (Stage == EStage::Launch)
	{
		if (bCapture)
		{
			if (!Run.LastThrow.IsSet() || !Run.LastThrow->bValid ||
				FVector::Dist2D(Run.LastThrow->Point, FVector(1560,-1180,1)) > 10.)
				return Fail(TEXT("throw preview"));
			PC.ClickMove();
			PC.SimulatedPointer = FVector2D(-10000,-10000);
		}
		else if (!Run.ThrowAt({1560,-1180,1})) return Fail(TEXT("throw"));
		if (Run.AP != 4 || !Run.PropsBusy()) return Fail(TEXT("launch"));
		if (Run.HeroFrame.Kind != Pose::Throw || Run.HeroFrame.Alpha != .5f || Run.HeroFrame.Direction.Y > -.99)
			return Fail(TEXT("throw release or direction"));
		Run.Act(Action::EndTurn);
		if (Enemy.EnemyTurn()) return Fail(TEXT("flight lock"));
		Stage = EStage::Alarm;
		return;
	}
	if (Stage == EStage::Alarm)
	{
		if (Run.HeroFrame.Kind != Pose::None) return Fail(TEXT("stale throw pose"));
		if (Run.Bag.Has(Item::Alarm) || Run.AlarmTime != 18.f || !Aim(Item::Cell) ||
			!Run.ThrowAt({1560,-895,1}) || Run.AP != 2) return Fail(TEXT("alarm landing or cell launch"));
		Stage = EStage::Recover;
		return;
	}
	if (Stage == EStage::Recover)
	{
		const int32 Pickup = Run.Spots.IndexOfByPredicate([](const FTowerSpot& S) { return S.bRecovered && !S.bDone; });
		if (Run.Bag.Has(Item::Cell) || Pickup == INDEX_NONE || Run.Spots[Pickup].Loot.Num() != 1 ||
			Run.Spots[Pickup].Loot[0] != Item::Cell) return Fail(TEXT("recoverable landing"));
		Run.Interact(Pickup);
		Run.Interact(Pickup);
		if (Run.AP != 1 || Run.Collected != BeforeCount || !Run.Bag.Has(Item::Cell) ||
			Run.Bag.Slots[Run.Bag.Find(Item::Cell)].Count != 1 || Run.AlarmTime != 18.f ||
			Enemy.SoundRemaining != 18.f) return Fail(TEXT("pickup or lure replacement"));
		// Repeat with an active guard. Cancel once, then pause a live flight.
		NewTurn();
		Run.Act(Action::Guard);
		if (!Run.bGuarding || !Aim(Item::Cell)) return Fail(TEXT("guarded aim"));
		PC.RightClick();
		if (Run.HeroFrame.Kind != Pose::Guard || Run.HeroFrame.Alpha != 1.f || Run.AP != 4)
			return Fail(TEXT("guard not restored on cancel"));
		if (!Aim(Item::Cell) || !Run.ThrowAt({1560,-895,1}) || Run.AP != 2 ||
			Run.HeroFrame.Direction.Y < .99 || !Run.Flight.Model.IsValid()) return Fail(TEXT("guarded launch"));
		Projectile = Run.Flight.Model;
		Run.Act(Action::Pause);
		ResumeAt = Age + .2f;
		Stage = EStage::PausedThrow;
		return;
	}
	if (Stage == EStage::GuardRecovery)
	{
		const int32 Pickup = Run.Spots.IndexOfByPredicate([](const FTowerSpot& S)
			{ return S.bRecovered && !S.bDone && S.Model == Projectile; });
		if (Pickup == INDEX_NONE || !Projectile.IsValid() || !Run.bGuarding || Run.HeroFrame.Kind != Pose::Guard ||
			Run.HeroFrame.Alpha != 1.f) return Fail(TEXT("guard or projectile after landing"));
		Run.Interact(Pickup);
		if (Run.AP != 1 || Run.Collected != BeforeCount || !Run.Bag.Has(Item::Cell))
			return Fail(TEXT("guarded retrieval"));
		NewTurn();
		return Place(Run.FixtureApproach(Find(3)), EStage::Copier);
	}
	if (Stage == EStage::Copier)
	{
		if (Run.bGuarding || Run.HeroFrame.Kind != Pose::None) return Fail(TEXT("guard pose survived turn change"));
		const int32 Copier = Find(3);
		const FTowerLiveFixture* Live = Run.FixtureFor(Copier);
		if (!Live || !Live->Original.IsValid() || !Live->Light.IsValid() || !Live->Paper.IsValid())
			return Fail(TEXT("copier body, light or feed missing"));
		int32 Solids = 0;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Live->Original.Get());
		for (const UStaticMeshComponent* Part : Parts)
		{
			if (Part->IsCollisionEnabled())
			{
				++Solids;
				if (!Part->ComponentHasTag(TEXT("ScanTarget")) || !Part->CanEverAffectNavigation())
					return Fail(TEXT("copier body lost scan or navigation"));
			}
			else if (!Part->ComponentHasTag(TEXT("NoScan")) || Part->GetGenerateOverlapEvents() ||
				Part->CanEverAffectNavigation()) return Fail(TEXT("copier trim affects gameplay"));
		}
		if (Solids != 1) return Fail(TEXT("copier should have one physical body"));
		Run.Interact(Copier);
		Run.Interact(Copier);
		if (Run.AP != 4 || Run.AlarmTime != 12.f || Enemy.SoundRemaining != 12.f ||
			Run.CopierSpot != Copier || !Run.AlarmPoint.Equals(Run.FixtureApproach(Copier)))
			return Fail(TEXT("copier replacement or reuse"));
		Capture(TEXT("Copier.png"));
		Stage = EStage::ToCabinet;
		return;
	}
	if (Stage == EStage::ToCabinet)
	{
		NewTurn();
		return Place(Run.FixtureApproach(Find(Index)), EStage::Tip);
	}
	if (Stage == EStage::Tip)
	{
		const int32 Id = Find(Index);
		const FTowerPropPreview Plan = Run.PreviewFixture(Id);
		if (!Plan.bValid || !Plan.bConfirm) return Fail(TEXT("tip preview"));
		Center = Plan.End;
		if (Index == 0)
		{
			if (!Enemy.Walker()->SetActorLocation(Center)) return Fail(TEXT("cabinet victim setup"));
			Enemy.Present(0.f);
			if (!Run.PreviewFixture(Id).bVisibleHit) return Fail(TEXT("visible cabinet victim"));
		}
		Upright = Run.FixtureFor(Id)->Original;
		Run.Interact(Id);
		if (Run.FixtureAim != Id || Run.AP != 6) return Fail(TEXT("tip aim cost"));
		Run.TogglePause();
		Run.Interact(Id);
		if (!Run.ClickPropAim() || !Run.PropsBusy() || Run.AP != 3) return Fail(TEXT("confirm"));
		Falling = Run.Tip.Falling;
		Spill = Run.Tip.Spill;
		if (Index != 0 && (!Spill.IsValid() || !Spill->IsHidden() || !Spill->ActorHasTag(TEXT("NoScan")) ||
			Spill->GetActorEnableCollision())) return Fail(TEXT("pending spill must be hidden and inert"));
		if (!CheckTip(false)) return Fail(TEXT("tipping fixture visual isolation"));
		Run.Interact(Id);
		if (Run.AP != 3) return Fail(TEXT("duplicate tip"));
		Stage = EStage::Check;
		return;
	}
	if (Stage == EStage::Check)
	{
		float Entry = -1.f;
		if (!Upright.IsValid() || !Upright->IsHidden() || Upright->GetActorEnableCollision() ||
			Find(Index) == INDEX_NONE || !Run.Spots[Find(Index)].bDone || Run.AlarmTime != 12.f)
			return Fail(TEXT("original or copier state"));
		const FTowerLiveFixture* Landed = Run.FixtureFor(Find(Index));
		if (!Landed || Landed->Original != Falling || !CheckTip(Index == 0))
			return Fail(TEXT("tip replaced actor or changed physical footprint"));
		if (Index == 0)
		{
			Capture(TEXT("Cabinet.png"));
			const FVector A = Center - FVector(80,0,0), B = Center + FVector(80,0,0);
			if (!Run.FurnitureBlocks(A, B, 0.f) || !PC.GetSight().CanTrace(A, B))
				return Fail(TEXT("cabinet obstruction or sight"));
			if (Enemy.WalkerHP() != 45 || !Enemy.IsDown() ||
				Run.FurnitureBlocks(Enemy.Walker()->GetActorLocation(), Enemy.Walker()->GetActorLocation(), TowerMotion::BodyRadius))
				return Fail(TEXT("cabinet hit, fall or ejection"));
			Stage = EStage::Rise;
			return;
		}
		if (!Spill.IsValid() || Spill->IsHidden() || !Spill->ActorHasTag(TEXT("NoScan")) ||
			Spill->GetActorEnableCollision()) return Fail(TEXT("landed spill visibility or scan isolation"));
		if (!Run.WaterEntry(Center, Center, Entry) || Entry != 0.f ||
			Run.FootstepReach(Center, false) != 700.f || Run.FootstepReach(Center, true) != 160.f)
			return Fail(TEXT("puddle or footstep range"));
		NewTurn();
		if (++Index < 3) return Place(Run.FixtureApproach(Find(Index)), EStage::Tip);
		Enemy.Walker()->SetActorLocation(FVector(480,-1150,0));
		return Place(FVector(480,-1000,0), EStage::Water);
	}
	if (Stage == EStage::Rise)
	{
		Enemy.BeginEnemyAction(false);
		if (Enemy.IsDown() || Enemy.EnemyAP() != 6) return Fail(TEXT("cabinet stand-up cost"));
		Enemy.FinishTurn();
		Run.TurnSync();
		// Stand on opposite ends of the fallen cabinet. Both paths must go
		// around it even though the actors can now see one another.
		Enemy.Walker()->SetActorLocation(Center - FVector(130,10,0));
		return Place(Center + FVector(105,-10,0), EStage::Detour);
	}
	if (Stage == EStage::Detour)
	{
		const FVector Hero = PC.GetNavAgentLocation();
		const FVector Walker = Enemy.Walker()->GetActorLocation();
		UTowerEncounter::FTrail Trail;
		Enemy.Plan(Trail, Walker, Hero);
		const float Length = PC.RouteLength(Walker);
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_CABINET_DETOUR hero=%s walker=%s path=%.1f enemyNodes=%d"),
			*Hero.ToString(), *Walker.ToString(), Length, Trail.Points.Num());
		if (!PC.IsPointVisible(Walker) || Enemy.HasMeleeLine(Hero, Walker) ||
			Length <= FVector::Dist2D(Hero, Walker) + 15. || Trail.Points.Num() < 2 ||
			FVector::Dist2D(Trail.Points.Last(), Hero) > 20.)
		{
			if (const UNavigationPath* Raw = UNavigationSystemV1::FindPathToLocationSynchronously(&PC, Hero, Walker))
			{
				FVector From = Hero;
				for (const FVector& Point : Raw->PathPoints)
				{
					UE_LOG(LogProjectSande, Display, TEXT("TOWER_DETOUR_NODE %s partial=%d cabinet=%d trace=%d"),
						*Point.ToString(), int32(Raw->IsPartial()), int32(Run.FurnitureBlocks(From, Point, 40.f)),
						int32(PC.GetSight().CanTrace(From, Point)));
					From = Point;
				}
			}
			return Fail(TEXT("cabinet detours"));
		}
		++Index;
		return Place(Run.FixtureApproach(Find(Index)), EStage::Tip);
	}
	if (Stage == EStage::Water)
	{
		const auto Push = Enemy.PreviewShove();
		if (!Push.bValid || Push.Damage != 0 || !Push.bKnockdown) return Fail(TEXT("water prediction"));
		Run.Act(Action::Shove);
		if (!Run.Busy() || Run.AP != 4) return Fail(TEXT("water shove"));
		Stage = EStage::Shove;
		return;
	}
	if (Stage == EStage::Shove)
	{
		if (!Enemy.IsDown() || Enemy.WalkerHP() != 45 || Run.AlarmTime != 12.f) return Fail(TEXT("water result"));
		Capture(TEXT("Water.png"));
		Stage = EStage::Reset;
		return;
	}
	if (Stage == EStage::Reset)
	{
		Stage = EStage::Restart;
		Run.TogglePause();
		Run.Act(Action::Reset);
	}
}
#endif
