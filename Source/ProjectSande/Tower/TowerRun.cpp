#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerEncounter.h"
#include "TowerPieces.h"
#include "TowerPhone.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "Camera/CameraComponent.h"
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
bool UTowerRun::CanPlay() const { return !Enabled || Page == PageId::Explore; }
bool UTowerRun::CanWalk() const
{
	return CanPlay() && !InTransition() && (!InFight() || (!Foes()->EnemyTurn() && !PC->IsMovingOnPath()));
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
	PC->CancelMove();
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
		if (Target != ItemId::None) Target = ItemId::None;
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
		VisitedRooms.Reset();
		const int32 StartingRoom = PC->GetSight().CurrentRoomIndex();
		if (StartingRoom != INDEX_NONE) VisitedRooms.Add(StartingRoom);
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
	if (Page == PageId::Pause || Page == PageId::Exit || InTransition()) return;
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
		return;
	}
	if (!CanWalk()) return;
	if (Action == ActionId::Sneak || Action == ActionId::Guard || Action == ActionId::Shove)
	{
		// Don't change a path's cost between reservation and arrival or refund.
		if (Target != ItemId::None || PC->IsMovingOnPath() || bWalkCost) return;
		if (Action == ActionId::Sneak)
		{
			bSneaking = !bSneaking;
			PC->UpdateWalkSpeed();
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
			Notice(TEXT("방어   /   다음 내 차례까지 첫 공격의 피해가 절반으로 줄어든다."));
		}
		else if (PointsFor(TowerTactics::ShoveCost))
		{
			if (!Foes()->Shove()) { Notice(TEXT("가까이에 밀칠 대상이 없거나 뒤가 막혀 있다.")); return; }
			Pay(TowerTactics::ShoveCost);
			Sound(HitSound, .65f);
		}
		return;
	}
	if (Action == ActionId::EndTurn && InFight())
	{
		PC->CancelMove();
		Target = ItemId::None;
		Foes()->EndTurn();
	}
	else if (Action == ActionId::Attack && PointsFor(4))
	{
		const bool bOpening = !InFight();
		PC->CancelMove();
		if (Foes()->CanApproachStrike())
		{
			if (!ApproachStrike(1)) Notice(TEXT("접근할 길이 없다. 다른 방향을 찾아보자."));
			return;
		}
		if (!Foes()->Strike()) { Notice(TEXT("보이는 배회자에게 1.85 m 안에서 공격할 수 있다.")); return; }
		TurnSync();
		if (!bOpening) Pay(4);
		Sound(HitSound);
	}
	else if (Action == ActionId::Flash)
	{
		const int32 Lamp = Bag.Find(ItemId::Lamp);
		if (Lamp == INDEX_NONE) { Notice(TEXT("손전등이 필요하다.")); return; }
		Selected = Lamp;
		Use();
	}
	else if (Action == ActionId::Interact)
	{
		Interact(Index == INDEX_NONE ? Nearest() : Index);
	}
}

bool UTowerRun::ApproachStrike(int32 Leg)
{
	// Only request a new route on arrival and only if the visible target
	// moved. Cap the number of corrections so a click cannot start an endless chase.
	if (Leg > 3 || !Foes()->CanApproachStrike()) return false;
	const FVector Enemy = Foes()->Walker()->GetActorLocation();
	if (Leg > 1 && FVector::Dist2D(Enemy, StrikeAim) < 20.) return false;
	const FVector Side = (PC->GetNavAgentLocation() - Enemy).GetSafeNormal2D();
	if (!PC->MoveToFloor(Enemy + Side * 125.)) return false;
	StrikeAim = Enemy;
	StrikeLeg = Leg;
	PC->UpdateWalkSpeed();
	return true;
}

void UTowerRun::TurnSync()
{
	if (InFight() != bFight)
	{
		bFight = InFight();
		bGuarding = false;
		FootDistance = 0.f;
		PC->CancelMove();
		Target = ItemId::None;
		Buttons.Reset();
		Hover = INDEX_NONE;
		bHoverEnemy = false;
		MoveBoundary.Reset();
		TransitionDuration = bReduced ? .25f : (bFight ? 1.6f : .55f);
		TransitionLeft = TransitionDuration;
		AP = 10;
		LastTurn = 0;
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
		AP = 10;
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
	if (HP == 0) Change(PageId::Death);
	else Notice(FString::Printf(TEXT("%s    체력 -%d"), bBlocked ? TEXT("방어 성공") :
		(Amount >= 24 ? TEXT("청취자가 덮쳤다.") : TEXT("배회자에게 공격받았다.")), Taken));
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
	const FVector Feet = PC->GetNavAgentLocation();
	// Ignore teleports and initial spawn settling.
	const double Travel = FVector::Dist2D(Feet, LastFeet);
	const float Walked = Travel < FMath::Max(55.f, Delta * 600.f) ? float(Travel) : 0.f;
	LastFeet = Feet;
	Time += Delta;
	Distance += Walked;
	if (bWalkCost)
	{
		SpentDistance += float(FVector::Dist2D(Feet, MoveFeet));
		MoveFeet = Feet;
	}
	// Exploration costs sanity once per room, independent of path length or pace.
	if (Travel > 0.)
	{
		const int32 Room = PC->GetSight().CurrentRoomIndex();
		if (Room != INDEX_NONE && !VisitedRooms.Contains(Room))
		{
			VisitedRooms.Add(Room);
			FString Entry = PC->GetSight().AreaName() + TEXT(" 첫 방문");
			const int32 Loss = FMath::Min(FirstVisitCost, FMath::RoundToInt(Sanity));
			if (Loss > 0) Entry += FString::Printf(TEXT("   /   정신력 -%d"), Loss);
			Notice(Entry, true);
			AdjustSanity(-FirstVisitCost);
		}
	}
	// A path may finish a frame after the last displacement. Short moves
	// still make a final footfall, but menus and cinematics never do.
	FootDistance += Walked;
	if (FootDistance >= 100.f || (FootDistance >= 4.f && !PC->IsMovingOnPath()))
	{
		FootDistance = 0.f;
		const bool bSoft = QuietSteps();
		Foes()->Footstep(LastFeet, TowerTactics::StepReach(bSoft));
		Sound(Foot, (GetFloor().IsHall(LastFeet) ? 1.05f : .6f) * (bSoft ? .22f : 1.f));
	}
	Effects(Delta);
	StepEvents(Delta, Walked);
	Foes()->Step(Delta);
	if (!CanPlay()) return;
	TurnSync();
	if (InTransition()) return;
	if (StrikeLeg > 0)
	{
		if (Foes()->CanOpenStrike())
		{
			Act(ActionId::Attack);
			return;
		}
		if (!Foes()->CanApproachStrike() || (!PC->IsMovingOnPath() && !ApproachStrike(StrikeLeg + 1)))
		{
			PC->CancelMove();
			Notice(TEXT("선제공격할 기회를 놓쳤다."));
		}
	}
	if (!PC->IsMovingOnPath())
	{
		FinishMove();
		Arrived();
	}
	UpdateFocus();
	UpdateRange();
}

int32 UTowerRun::PathCost(float Cm) const
{
	return InFight() ? FMath::CeilToInt(FMath::Max(0.f, Cm - .01f) / TowerTactics::CmPerAP(bSneaking)) : 0;
}

bool UTowerRun::PointsFor(int32 Cost)
{
	if (InTransition()) return false;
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

void UTowerRun::BeginMove(float Centimeters)
{
	StrikeLeg = 0;
	PC->UpdateWalkSpeed();
	Pending = INDEX_NONE;
	if (!InFight()) return;
	Reserved = PathCost(Centimeters);
	Pay(Reserved);
	bWalkCost = true;
	MoveFeet = PC->GetNavAgentLocation();
	SpentDistance = 0;
}

void UTowerRun::FinishMove()
{
	if (!bWalkCost) return;
	// Keep the quoted path cost on arrival, even if the navigation tolerance
	// stopped the pawn a few centimetres short of a whole-metre boundary.
	if (InFight() && !PC->PathFollower->DidMoveReachGoal())
	{
		SpentDistance += float(FVector::Dist2D(PC->GetNavAgentLocation(), MoveFeet));
		AP = FMath::Min(10, AP + FMath::Max(0, Reserved - PathCost(SpentDistance)));
	}
	bWalkCost = false;
}

void UTowerRun::CancelPending()
{
	StrikeLeg = 0;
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
	if (!InFight() || Foes()->EnemyTurn() || PC->IsMovingOnPath() || AP == 0)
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
		float Low = 0, High = AP * TowerTactics::CmPerAP(bSneaking);
		for (int32 N = 0; N < 5; ++N)
		{
			const float Mid = (Low + High) * .5f;
			const FVector Probe = RangeOrigin + Ray * Mid;
			if (!PC->IsPointVisible(Probe))
			{
				High = Mid;
				continue;
			}
			// A clear segment on this flat floor needs no allocated path. Obstructed
			// segments still use the real route length, including furniture detours.
			FVector Hit;
			FNavigationRaycastAdditionalResults Result;
			const bool bDirect = !Data->Raycast(LastFeet, Probe, Hit, &Result, Data->GetDefaultQueryFilter(), PC.Get())
				&& Result.bIsRayEndInCorridor;
			const float Len = bDirect ? float(FVector::Dist2D(LastFeet, Probe)) : PC->RouteLength(Probe);
			if (Len >= 0 && PathCost(Len) <= AP) Low = Mid;
			else High = Mid;
		}
		MoveBoundary.Add(RangeOrigin + Ray * Low);
		if (FPlatformTime::Seconds() >= Deadline) break;
	}
}
