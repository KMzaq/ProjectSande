#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerEncounter.h"
#include "TowerPieces.h"
#include "TowerPhone.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "WorldScanComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Pawn.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	using PageId = ETowerPage;
	using ActionId = ETowerAction;
	using ItemId = ETowerItem;
	enum ECue { Pulse, Whisper, Ring, Chime, FindSound, Echo, Foot, HitSound };
}

UTowerRun::UTowerRun()
{
	for (const TCHAR* Name : {TEXT("Pulse"), TEXT("Whisper"), TEXT("Ring"), TEXT("Chime"),
		TEXT("Find"), TEXT("Echo"), TEXT("Foot"), TEXT("Hit")})
	{
		ConstructorHelpers::FObjectFinder<USoundWave> Asset(*FString::Printf(TEXT("/Game/Tower/Audio/SW_%s"), Name));
		Cues.Add(Asset.Object);
	}
}

void UTowerRun::Setup(ATowerPlayerController* Controller, UCameraComponent* Camera)
{
	PC = Controller;
	View = Camera;
	Enabled = GetFloor().bPlayable;
	if (!Enabled) return;
	Seed = FMath::Rand();
	FParse::Value(FCommandLine::Get(), TEXT("TowerSeed="), Seed);
	Dice.Initialize(Seed);
	bReduced = FParse::Param(FCommandLine::Get(), TEXT("TowerReduced")) || GetWorld()->URL.HasOption(TEXT("Reduced"));
	LastFeet = PC->GetNavAgentLocation();
	if (GetWorld()->URL.HasOption(TEXT("Again"))) Act(ActionId::Begin);
}

const FTowerFloor& UTowerRun::GetFloor() const { return PC->GetSight().GetFloor(); }
UTowerEncounter* UTowerRun::Foes() const { return PC->Encounter.Get(); }
UTowerPhone* UTowerRun::Call() const { return PC->Phone.Get(); }
bool UTowerRun::InFight() const { return Enabled && Foes()->InCombat(); }
bool UTowerRun::Busy() const { return Enabled && (Foes()->IsBusy() || PropsBusy()); }
bool UTowerRun::CanAim() const
{
	return Enabled && (Page == PageId::Explore || Page == PageId::Pack) && !Busy() && !InTransition()
		&& !bWalkCost && !PC->IsMovingOnPath() && (!InFight() || !Foes()->EnemyTurn());
}
bool UTowerRun::CanPlay() const { return !Enabled || Page == PageId::Explore; }
bool UTowerRun::CanWalk() const
{
	return CanPlay() && !InTransition() && !Busy() && !bWalkCost && (!InFight() || (!Foes()->EnemyTurn() && !PC->IsMovingOnPath()));
}

float UTowerRun::TransitionAlpha() const
{
	return InTransition() ? 1.f - TransitionLeft / TransitionDuration : 1.f;
}

void UTowerRun::SkipTransition()
{
	if (!CanPlay() || !InTransition()) return;
	TransitionLeft = 0.f;
	Effects(0.f);
}

void UTowerRun::Sound(int32 Index, float Volume)
{
	if (Cues.IsValidIndex(Index)) UGameplayStatics::PlaySound2D(this, Cues[Index], Volume);
}

void UTowerRun::Notice(const FString& Text, bool bRecord)
{
	Message = Text;
	NoticeTime = bRecord ? 4.5f : 2.6f;
	if (bRecord && (Journal.IsEmpty() || Journal.Last() != Text)) Journal.Add(Text);
}

void UTowerRun::Change(ETowerPage Next)
{
	if (Next == PageId::Death || Next == PageId::Clear) PC->GetWorldScan()->CancelScan();
	else PC->GetWorldScan()->SetScanPaused(Next != PageId::Explore);
	PC->CancelMove();
	CancelPropAim();
	Target = ItemId::None;
	Hover = INDEX_NONE;
	bHoverEnemy = false;
	Page = Next;
	Buttons.Reset();
}

void UTowerRun::TogglePause()
{
	if (!Enabled) return;
	if (Page == PageId::Dialogue) HangUp();
	else if (Page == PageId::Explore)
	{
		if (StrikeLeg > 0) PC->CancelMove();
		else if (Target != ItemId::None || FixtureAim != INDEX_NONE)
		{
			CancelPropAim();
			Target = ItemId::None;
		}
		else Change(PageId::Pause);
	}
	else if (Page != PageId::Title && Page != PageId::Clear && Page != PageId::Death)
		Change(PageId::Explore);
}

void UTowerRun::Act(ETowerAction Action, int32 Index)
{
	if (!Enabled) return;
	if (Page == PageId::Dialogue)
	{
		if (Action == ActionId::HangUp || Action == ActionId::Back) HangUp();
		return;
	}
	if (Action == ActionId::Graphics)
	{
		if (Page == PageId::Title || Page == PageId::Pause) ApplyGraphics(Index, true);
		return;
	}
	if (Action == ActionId::Effects)
	{
		bReduced = !bReduced;
		Effects(0.f);
		return;
	}
	if (Action == ActionId::Reset && (Page == PageId::Death || Page == PageId::Pause || Page == PageId::Clear))
	{
		if (bInTransit) return;
		bInTransit = true;
		HeroFrame = {};
		PC->Pieces->ResetHeroPose();
		PC->GetWorldScan()->CancelScan();
		const FString Level = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
		UGameplayStatics::OpenLevel(this, FName(*Level), true,
			bReduced ? TEXT("Again?Reduced") : TEXT("Again"));
		return;
	}
	if (Action == ActionId::Quit)
	{
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Page == PageId::Title)
	{
		if (Action != ActionId::Begin) return;
		Change(PageId::Explore);
		Populate();
		Foes()->OnDamage = [this](int32 Amount) { Damage(Amount); };
		Foes()->OnNotice = [this](const FString& Status) { Notice(Status); };
		Foes()->Start(PC, PC->Pieces, Seed);
		PC->Sight->EnemyInPortal = [this](const FBox2D& Box)
		{
			for (AActor* Enemy : {Foes()->Walker(), Foes()->Listener()})
				if (Enemy && Box.IsInside(FVector2D(Enemy->GetActorLocation()))) return true;
			return false;
		};
		Sound(Chime);
		Notice(GetFloor().Text.Start, true);
		return;
	}
	if (Page == PageId::Clear || Page == PageId::Death) return;
	if (Action == ActionId::Back || Action == ActionId::Resume || Action == ActionId::Pause)
	{
		TogglePause();
		return;
	}
	if (Page == PageId::Exit && Action == ActionId::ConfirmExit && !Foes()->ExitBlocked() && !InFight())
	{
		Change(PageId::Clear);
		Sound(Chime);
		return;
	}
	if (Page == PageId::Pause || Page == PageId::Exit || InTransition() || Busy()) return;
	if (Action == ActionId::Journal)
	{
		Change(Page == PageId::Log ? PageId::Explore : PageId::Log);
		return;
	}
	if (Action == ActionId::Bag)
	{
		if (InFight() && Foes()->EnemyTurn()) return;
		Change(Page == PageId::Pack ? PageId::Explore : PageId::Pack);
		NoticeTime = 0;
		return;
	}
	if (Page == PageId::Pack)
	{
		if (Action == ActionId::Slot && Index >= 0 && Index < FTowerPack::Capacity) Selected = Index;
		if (Action == ActionId::Use) Use();
		if (Action == ActionId::Drop) Drop();
		if (Action == ActionId::Throw) AimThrow();
		return;
	}
	if (!CanWalk() || StrikeLeg > 0 || FixtureAim != INDEX_NONE) return;
	if (Action == ActionId::Sneak || Action == ActionId::Guard || Action == ActionId::Shove)
	{
		// Don't change a path's cost between reservation and arrival or refund.
		if (Target != ItemId::None || PC->IsMovingOnPath() || bWalkCost) return;
		if (Action == ActionId::Sneak)
		{
			bSneaking = !bSneaking;
			PC->UpdateWalkSpeed();
			QuoteAP = -1;
			RangeAP = -1;
			MoveBoundary.Reset();
			Notice(bSneaking ? TEXT("조용히 걷기   /   발소리가 작아진다.") : TEXT("보통 걸음으로 돌아왔다."));
			return;
		}
		if (!InFight()) return;
		if (Action == ActionId::Guard)
		{
			if (bGuarding || !PointsFor(TowerTactics::GuardCost)) return;
			bGuarding = true;
			Pay(TowerTactics::GuardCost);
			SyncHeroPose();
			Notice(TEXT("방어   /   다음 내 차례까지 첫 공격의 피해가 절반으로 줄어든다."));
		}
		else if (PointsFor(TowerTactics::ShoveCost))
		{
			if (!Foes()->Shove()) return;
			Pay(TowerTactics::ShoveCost);
		}
		return;
	}
	if (Action == ActionId::EndTurn && InFight())
	{
		PC->CancelMove();
		CancelPropAim();
		Target = ItemId::None;
		Foes()->EndTurn();
	}
	else if (Action == ActionId::Attack && Target == ItemId::None)
	{
		AttackCommand();
	}
	else if (Action == ActionId::Flash && Target == ItemId::None)
	{
		const int32 Lamp = Bag.Find(ItemId::Lamp);
		if (Lamp == INDEX_NONE) { Notice(TEXT("손전등이 필요하다.")); return; }
		Selected = Lamp;
		Use();
	}
	else if (Action == ActionId::Interact && Target == ItemId::None)
	{
		Interact(Index == INDEX_NONE ? Nearest() : Index);
	}
}

void UTowerRun::TurnSync()
{
	if (InFight() != bFight)
	{
		bFight = InFight();
		bGuarding = false;
		FootDistance = 0.f;
		PC->CancelMove();
		CancelPropAim();
		Target = ItemId::None;
		Buttons.Reset();
		Hover = INDEX_NONE;
		bHoverEnemy = false;
		MoveBoundary.Reset();
		TransitionDuration = bReduced ? .25f : (bFight ? 1.6f : .55f);
		TransitionLeft = TransitionDuration;
		LastTurn = INDEX_NONE;
		WeightedDistance = 0.;
		AP = bFight ? 0 : TowerTactics::PlayerAP;
		QuoteAP = -1;
		RangeAP = -1;
		if (bFight)
		{
			Sound(Echo);
			const TCHAR* Order = Foes()->EnemyTurn() ? TEXT("상대가 먼저 움직인다.") : TEXT("내가 먼저 행동한다.");
			Notice(FString::Printf(TEXT("%s   /   %s"), Foes()->OpeningTitle(), Order), true);
		}
		else
		{
			Sound(Chime, .45f);
			Notice(Foes()->WasEscape() ? TEXT("추적을 따돌렸다.") : TEXT("배회자가 쓰러졌다."), true);
		}
	}
	if (bFight && LastTurn != Foes()->TurnNumber() && !Foes()->EnemyTurn())
	{
		LastTurn = Foes()->TurnNumber();
		bGuarding = false;
		WeightedDistance = 0.;
		AP = TowerTactics::PlayerAP;
		RangeAP = QuoteAP = -1;
	}
}

void UTowerRun::Damage(int32 Amount)
{
	if (HP <= 0 || !CanPlay()) return;
	const bool bBlocked = bGuarding && InFight() && Amount > 0;
	const int32 Taken = bBlocked ? (Amount+1)/2 : Amount;
	if (bBlocked) bGuarding = false;
	HP = FMath::Max(0, HP - Taken);
	HurtTime = .6f;
	Sound(HitSound);
	AdjustSanity(-5);
	if (HP > 0) Notice(FString::Printf(TEXT("%s    체력 -%d"), bBlocked ? TEXT("방어 성공") :
		(Amount == 26 ? TEXT("청취자가 덮쳤다.") : Amount == 24 ? TEXT("배회자의 돌진") : TEXT("배회자에게 공격받았다.")), Taken));
}

void UTowerRun::AdjustSanity(float ChangeBy)
{
	const float Was = Sanity;
	Sanity = FMath::Clamp(Sanity + ChangeBy, 0.f, 100.f);
	for (float Threshold : {70.f, 40.f, 18.f})
	{
		if (Was > Threshold && Sanity <= Threshold)
		{
			GlitchTime = 1.f;
			Notice(FString(TEXT("정신력 변화   /   ")) + MentalState(), true);
			break;
		}
	}
}

FString UTowerRun::MentalState() const
{
	if (Sanity <= 18) return TEXT("극한");
	if (Sanity <= 40) return TEXT("위험");
	if (Sanity <= 70) return TEXT("불안");
	return TEXT("안정");
}

float UTowerRun::Strain() const
{
	return (Sanity <= 18 ? 1.f : Sanity <= 40 ? .68f : Sanity <= 70 ? .36f : 0.f) * (bReduced ? .2f : 1.f);
}

void UTowerRun::Effects(float Delta)
{
	const float Stress = Strain();
	if (Time > NextPulse && Sanity <= 40)
	{
		NextPulse = Time + 1.07f - Stress * .39f;
		Sound(Pulse, Stress);
	}
	if (Time > NextWhisper && Sanity <= 70)
	{
		NextWhisper = Time + Dice.FRandRange(5.f, 11.f);
		Sound(Whisper, Stress);
		if (Sanity <= 18) GlitchTime = 1.15f;
	}
	GlitchTime = FMath::Max(0.f, GlitchTime - Delta);
	HurtTime = FMath::Max(0.f, HurtTime - Delta);
	FlashTime = FMath::Max(0.f, FlashTime - Delta);
	const float Distress = Stress * (.88f + .12f * FMath::Sin(Time * 3.7f));
	const float Tension = !bReduced && InTransition() && InFight() ? FMath::Sin(UE_PI * TransitionAlpha()) : 0.f;
	FPostProcessSettings& PP = View->PostProcessSettings;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = FMath::Min(1.f, .36f + Distress * .54f + Tension * .38f);
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = bReduced ? 0.f : Distress * 3.4f + GlitchTime + Tension * 1.2f;
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(1.f, 1.f, 1.f, 1.f - .53f * Distress - .32f * Tension);
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = -.43f * Distress + FlashTime * 2.4f;
}

TowerMotion::FHeroSample UTowerRun::SampleHeroPose() const
{
	using namespace TowerMotion;
	// Reactions take precedence, even on the frame guard absorbs a hit.
	const FHeroSample Action = Foes()->HeroMotion(bReduced);
	if (Action.Kind != EHeroPose::None) return Action;
	if (HP <= 0) return {};

	if (Flight.Item != ItemId::None)
	{
		const FVector Direction = (Flight.Arc.Last() - Flight.Arc[0]).GetSafeNormal2D();
		const float Progress = FMath::Clamp(Flight.Time / Flight.Duration, 0.f, 1.f);
		return {EHeroPose::Throw, .5f + .5f * Progress, Direction};
	}
	if (bThrowing)
	{
		FVector Aim;
		const FVector Direction = FApp::CanEverRender() && PC->CursorFloor(Aim)
			? (Aim - PC->GetNavAgentLocation()).GetSafeNormal2D() : PC->GetPawn()->GetActorForwardVector();
		return {EHeroPose::Throw, 0.f, Direction};
	}
	if (bGuarding && InFight())
	{
		const AActor* Visible = Foes()->FocusEnemy();
		const FVector Direction = Visible ? (Visible->GetActorLocation() - PC->GetNavAgentLocation()).GetSafeNormal2D()
			: PC->GetPawn()->GetActorForwardVector();
		return {EHeroPose::Guard, 1.f, Direction};
	}
	return {};
}

void UTowerRun::SyncHeroPose()
{
	if (!Enabled || bInTransit || !PC || !PC->GetPawn()) return;
	const TowerMotion::EHeroPose Previous = HeroFrame.Kind;
	HeroFrame = SampleHeroPose();
	if (HeroFrame.Kind != TowerMotion::EHeroPose::None)
		PC->Pieces->PoseHero(PC->GetPawn(), HeroFrame.Kind, HeroFrame.Alpha, HeroFrame.Direction);
	else if (Previous != TowerMotion::EHeroPose::None)
		PC->Pieces->ResetHeroPose();
}

void UTowerRun::Step(float Delta)
{
	if (!Enabled || !PC->GetPawn()) return;
	if (!InTransition()) NoticeTime = FMath::Max(0.f, NoticeTime - Delta);
	if (Page == PageId::Dialogue)
	{
		ResolvePhone();
		if (Call()->WantsClose()) HangUp();
		return;
	}
	if (!CanPlay()) return;
	// Sample after the simulation, including early returns on impact, landing
	// and turn changes. Paused pages never advance or resample a pose.
	ON_SCOPE_EXIT { SyncHeroPose(); };
	if (InTransition())
	{
		const float Before = TransitionAlpha();
		TransitionLeft = FMath::Max(0.f, TransitionLeft - Delta);
		if (InFight() && !bReduced && Before < .35f && TransitionAlpha() >= .35f) Sound(Pulse, .85f);
		// Freeze decisions and consumable timers, but keep visual occlusion
		// current while sliding doors settle during the shot.
		Effects(Delta);
		Foes()->Present(Delta * .35f);
		UpdateModels();
		return;
	}
	const bool bPropAction = PropsBusy();
	if (bPropAction || Foes()->IsBusy())
	{
		Time += Delta;
		// Age the old sound before a landing can start a fresh one.
		StepSignals(Delta);
		if (bPropAction) StepProps(Delta);
		else Foes()->Step(Delta);
		Effects(Delta);
		UpdateModels();
		Hover = INDEX_NONE;
		bHoverEnemy = false;
		RangeAP = QuoteAP = -1;
		MoveBoundary.Reset();
		if (!Busy())
		{
			if (HP <= 0) Change(PageId::Death);
			else TurnSync();
		}
		return;
	}
	if (HP <= 0) { Change(PageId::Death); return; }
	const FVector Feet = PC->GetNavAgentLocation();
	// Ignore teleports and initial spawn settling.
	const double Travel = FVector::Dist2D(Feet, LastFeet);
	const float Walked = Travel <= FMath::Max(55.f, FMath::Max(PreviousWalkTick, Delta) * 600.f) ? float(Travel) : 0.f;
	LastFeet = Feet;
	Time += Delta;
	Distance += Walked;
	// Exploration costs sanity once per room, independent of path length or pace.
	if (PC->Sight->ConsumeFirstVisit())
	{
		FString Entry = PC->GetSight().AreaName() + TEXT(" 첫 방문");
		const int32 Loss = FMath::Min(FirstVisitCost, FMath::RoundToInt(Sanity));
		if (Loss > 0) Entry += FString::Printf(TEXT("   /   정신력 -%d"), Loss);
		Notice(Entry, true);
		AdjustSanity(-FirstVisitCost);
	}
	// A path may finish a frame after the last displacement. Short moves
	// still make a final footfall, but menus and cinematics never do.
	FootDistance += Walked;
	if (FootDistance >= 100.f || (FootDistance >= 4.f && !PC->IsMovingOnPath()))
	{
		FootDistance = 0.f;
		const bool bSoft = QuietSteps();
		Foes()->Footstep(LastFeet, FootstepReach(LastFeet, bSoft));
		Sound(Foot, (GetFloor().IsHall(LastFeet) ? 1.05f : .6f) * (bSoft ? .22f : 1.f));
	}
	Effects(Delta);
	StepEvents(Delta, Walked);
	Foes()->Step(Delta);
	if (!CanPlay() || Busy()) return;
	if (HP <= 0) { Change(PageId::Death); return; }
	TurnSync();
	if (InTransition()) return;
	if (StrikeLeg > 0) CheckAttackArrival();
	if (Busy()) return;
	if (!PC->IsMovingOnPath())
	{
		if (bWalkCost || Pending != INDEX_NONE) PC->StopWalkMomentum();
		FinishMove();
		Arrived();
	}
	UpdateFocus();
	RefreshPlans(Delta);
	UpdateRange();
}

float UTowerRun::FootstepReach(FVector At, bool bQuietStep) const
{
	float Entry = 0.f;
	return TowerTactics::StepReach(bQuietStep) * (WaterEntry(At, At, Entry) ? 2.f : 1.f);
}

int32 UTowerRun::PathCost(float Cm) const
{
	return InFight() ? TowerTactics::ExtraAP(WeightedDistance, Cm, bSneaking) : 0;
}

float UTowerRun::BaseRemainingAfter(float Cm) const
{
	const double Used = WeightedDistance + SpentDistance * TowerTactics::Rate(bWalkQuiet);
	return float(FMath::Max(0., TowerTactics::FreeMove - Used - Cm * TowerTactics::Rate(bSneaking)));
}

float UTowerRun::MoveRemaining() const
{
	if (bWalkCost) return float(FMath::Max(0., MoveLimit - SpentDistance));
	return float(TowerTactics::WalkLimit(WeightedDistance, AP, bSneaking));
}

bool UTowerRun::PointsFor(int32 Cost)
{
	if (InTransition() || Busy()) return false;
	if (!InFight()) return true;
	if (Foes()->EnemyTurn()) return false;
	if (Cost <= AP) return true;
	Notice(TEXT("행동력이 부족하다. R 키로 턴을 종료하자."));
	return false;
}

void UTowerRun::Pay(int32 Cost)
{
	if (InFight()) AP = FMath::Max(0, AP - Cost);
}

void UTowerRun::BeginMove(float Centimeters, int32 FollowAP)
{
	if (!Enabled) return; // Geometry and control maps don't install a gameplay controller.
	StrikeLeg = 0;
	StrikeTarget.Reset();
	bPaidApproach = false;
	QuoteAP = -1;
	PC->UpdateWalkSpeed();
	Pending = INDEX_NONE;
	if (!InFight()) return;
	bWalkQuiet = bSneaking;
	MoveLimit = TowerTactics::WalkLimit(WeightedDistance, AP - FollowAP, bWalkQuiet);
	Reserved = PathCost(Centimeters);
	Pay(Reserved);
	bWalkCost = true;
	MoveFeet = PC->GetNavAgentLocation();
	SpentDistance = 0;
}

void UTowerRun::TrackMove(float Delta)
{
	// The displacement sampled before input may belong to the previous frame.
	// A frame following a hitch must not mistake a long walking step for a teleport.
	PreviousWalkTick = WalkTick;
	WalkTick = Delta;
	if (!bWalkCost) return;
	const FVector Now = PC->GetNavAgentLocation();
	const double Length = FVector::Dist2D(Now, MoveFeet);
	if (Length > FMath::Max(55.f, FMath::Max(PreviousWalkTick, Delta) * 600.f))
	{
		// A teleport cannot complete an approach or spend movement.
		PC->CancelMove();
		return;
	}
	const double Left = FMath::Max(0., MoveLimit - SpentDistance);
	const bool bBlocked = FurnitureBlocks(MoveFeet, Now, 40.f);
	if (Length > Left + .01 / TowerTactics::Rate(bWalkQuiet) || bBlocked)
	{
		const double Safe = bBlocked ? 0. : Left;
		const FVector Stop = MoveFeet + (Now - MoveFeet).GetSafeNormal2D() * Safe;
		PC->GetPawn()->AddActorWorldOffset(FVector(Stop.X - Now.X, Stop.Y - Now.Y, 0.));
		SpentDistance += Safe;
		PC->CancelMove();
		Notice(TEXT("경로가 바뀌어 이동을 멈췄다."));
		return;
	}
	SpentDistance += Length;
	MoveFeet = Now;
}

void UTowerRun::FinishMove()
{
	if (!bWalkCost) return;
	const int32 Actual = TowerTactics::ExtraAP(WeightedDistance, SpentDistance, bWalkQuiet);
	WeightedDistance += SpentDistance * TowerTactics::Rate(bWalkQuiet);
	AP = FMath::Clamp(AP + Reserved - Actual, 0, TowerTactics::PlayerAP);
	SpentDistance = 0.;
	Reserved = 0;
	RangeAP = QuoteAP = -1;
	bWalkCost = false;
}

void UTowerRun::CancelPending()
{
	if (!Enabled) return;
	StrikeLeg = 0;
	StrikeTarget.Reset();
	bPaidApproach = false;
	PC->UpdateWalkSpeed();
	Pending = INDEX_NONE;
	FinishMove();
}

void UTowerRun::DoorAction(int32 DoorIndex)
{
	if (!Enabled) return;
	Pay(1);
	Foes()->TurnDoor(PC->Sight->DoorPortal(DoorIndex));
	RangeAP = -1;
}

void UTowerRun::UpdateRange()
{
	if (!InFight() || Foes()->EnemyTurn() || PC->IsMovingOnPath() || MoveRemaining() <= 0.f)
	{
		MoveBoundary.Reset();
		RangeAP = -1;
		return;
	}
	constexpr int32 RayCount = 48;
	constexpr int32 RaysPerFrame = 8;
	const uint32 Revision = PC->RouteRevision();
	if (AP != RangeAP || RangeRevision != Revision || FVector::DistSquared2D(LastFeet, RangeOrigin) >= 64.)
	{
		RangeOrigin = LastFeet;
		RangeAP = AP;
		RangeRevision = Revision;
		MoveBoundary.Reset(RayCount);
	}
	if (MoveBoundary.Num() == RayCount) return;

	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Nav ? Nav->GetNavDataForProps(PC->GetNavAgentPropertiesRef(), LastFeet) : nullptr;
	if (!Data) return;
	// Interleave the 48 directions so the first frame already shows all quadrants.
	// Cap work per frame instead of issuing up to 240 synchronous paths in one tick.
	constexpr int32 Offsets[] = {0, 3, 1, 4, 2, 5};
	const int32 End = FMath::Min(RayCount, MoveBoundary.Num() + RaysPerFrame);
	const double Deadline = FPlatformTime::Seconds() + .0005;
	for (int32 I = MoveBoundary.Num(); I < End; ++I)
	{
		const int32 Index = (I % RaysPerFrame) * (RayCount / RaysPerFrame) + Offsets[I / RaysPerFrame];
		const FVector Ray = FRotator(0, Index * (360. / RayCount), 0).Vector();
		float Low = 0, High = MoveRemaining();
		for (int32 N = 0; N < 5; ++N)
		{
			const float Mid = (Low + High) * .5f;
			const FVector Probe = RangeOrigin + Ray * Mid;
			if (!PC->IsPointVisible(Probe) || PC->OccupiedGoal(Probe))
			{
				High = Mid;
				continue;
			}
			// A clear segment on this flat floor needs no allocated path. Obstructed
			// segments still use the real route length, including furniture detours.
			FVector Hit;
			FNavigationRaycastAdditionalResults Result;
			const bool bDirect = !Data->Raycast(LastFeet, Probe, Hit, &Result, Data->GetDefaultQueryFilter(), PC.Get())
				&& Result.bIsRayEndInCorridor && !FurnitureBlocks(LastFeet, Probe, 40.f);
			const float Len = bDirect ? float(FVector::Dist2D(LastFeet, Probe)) : PC->RouteLength(Probe);
			if (Len >= 0 && PathCost(Len) <= AP) Low = Mid;
			else High = Mid;
		}
		MoveBoundary.Add(RangeOrigin + Ray * Low);
		if (FPlatformTime::Seconds() >= Deadline) break;
	}
}
