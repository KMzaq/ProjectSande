#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TowerCombatMotion.h"
#include "TowerFloor.h"
#include "TowerProps.h"
#include "TowerTactics.h"
#include "TowerRun.generated.h"

class ATowerPlayerController;
class UTowerEncounter;
class UTowerPhone;
class UTowerPieces;
class USoundWave;
class UCameraComponent;

enum class ETowerPage { Title, Explore, Pack, Log, Dialogue, Pause, Death, Clear, Exit };
enum class ETowerAction
{
	Begin, Back, Bag, Journal, Pause, Resume, Reset, Quit, Effects, Graphics, EndTurn,
	Attack, Use, Drop, Slot, Interact, HangUp, Flash, ConfirmExit, Scavenge, Shove, Guard, Sneak, Throw
};

struct FTowerApproach
{
	TArray<FVector> Path;
	FVector Destination = FVector::ZeroVector;
	float Distance = 0.f;
	int32 MoveAP = 0;
	bool bValid = false;
	FString Reason;
};

struct FTowerAttackPlan : FTowerApproach
{
	TWeakObjectPtr<AActor> Enemy;
	bool bFree = false;
	int32 AttackAP = 0;
};

struct FTowerSpotPlan : FTowerApproach
{
	int32 SpotId = INDEX_NONE;
	int32 ActionAP = 0;
};

struct FTowerSpot
{
	ETowerSpot Type;
	FVector Ground;
	TWeakObjectPtr<AActor> Model;
	TArray<ETowerItem> Loot;
	bool bDone = false;
	bool bOpened = false;
	bool bRecovered = false;
	float Height = 32;
	float Range = 162;
	FVector SoundOffset = FVector::ZeroVector;
	FVector SoundOrigin() const { return Ground + SoundOffset; }
};

struct FTowerButton
{
	FBox2D Bounds;
	ETowerPage Page;
	ETowerAction Action;
	int32 Index;
	bool bEnabled = true;
};

UCLASS()
class UTowerRun : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowerRun();
	void InitializeGraphics();
	int32 GetGraphicsPreset() const { return GraphicsPreset; }
	void Setup(ATowerPlayerController* Controller, UCameraComponent* Camera);
	void Step(float DeltaSeconds);
	void SyncHeroPose();
	void Act(ETowerAction Action, int32 Index = INDEX_NONE);
	bool Click(FVector2D Mouse);
	bool CanPlay() const;
	bool CanWalk() const;
	bool PointsFor(int32 Cost);
	void Pay(int32 Cost);
	void CancelPending();
	static constexpr int32 FirstVisitCost = 5;
	void AdjustSanity(float Change);
	void Notice(const FString& Text, bool bRecord = false);
	void DoorAction(int32 DoorIndex);
	void Arrived();
	void BeginMove(float Centimeters, int32 FollowAP);
	void FinishMove();
	void TrackMove(float Delta);
	void PlayImpact(float Volume = 1.f) { Sound(7, Volume); }
	bool Busy() const;
	bool CanAim() const;
	bool CanAttack() const;
	const FTowerAttackPlan& AttackPreview() const { return AttackQuote; }
	const FTowerSpotPlan& SpotPreview() const { return SpotQuote; }
	float BaseRemaining() const { return BaseRemainingAfter(0.f); }
	float BaseRemainingAfter(float Cm) const;
	float MoveRemaining() const;
	void Interact(int32 Id);
	void TogglePause();
	bool Place(FVector Point);
	bool SpotVisible(int32 Id) const;
	FString SpotText(int32 Id) const;
	FVector Anchor(int32 Id) const;
	FString Goal() const;
	FString MentalState() const;
	float Strain() const;
	int32 PathCost(float Cm) const;
	int32 ActionCost(int32 Id) const;
	int32 Nearest() const;
	bool InFight() const;
	bool QuietSteps() const { return bSneaking || (StrikeLeg > 0 && !bPaidApproach); }
	bool InTransition() const { return TransitionLeft > 0.f; }
	float TransitionAlpha() const;
	void SkipTransition();
	UTowerEncounter* Foes() const;
	UTowerPhone* Call() const;
	bool Enabled = false;
	const FTowerFloor& GetFloor() const;
	ETowerPage Page = ETowerPage::Title;
	FTowerPack Bag;
	TArray<FTowerButton> Buttons;
	TArray<FTowerSpot> Spots;
	TArray<FString> Journal;
	int32 Selected = 0;
	int32 Hover = INDEX_NONE;
	int32 Pending = INDEX_NONE;
	int32 HP = 100;
	int32 AP = TowerTactics::PlayerAP;
	int32 Seed = 0;
	int32 Collected = 0;
	int32 Solved = 0;
	float Sanity = 100;
	float Time = 0;
	float Distance = 0;
	float NoticeTime = 0;
	float AlarmTime = 0;
	float RuleTime = 0;
	float HurtTime = 0;
	float GlitchTime = 0;
	float FlashTime = 0;
	float RingTime = 0;
	bool bReduced = false;
	bool bKnow = false;
	bool bRinging = false;
	bool bAtExit = false;
	bool bHoverEnemy = false;
	bool bHighlight = false;
	bool bGuarding = false;
	bool bSneaking = false;
	FString Message;
	ETowerItem Target = ETowerItem::None;
	FVector AlarmPoint = FVector::ZeroVector;
	TArray<FVector> MoveBoundary;

private:
#if !UE_BUILD_SHIPPING
	friend void TickTowerOfficeTest(ATowerPlayerController&, float);
	friend void TickTowerRunTest(ATowerPlayerController&, float);
#endif
	UPROPERTY()
	TArray<TObjectPtr<USoundWave>> Cues;

	UPROPERTY(Transient)
	TObjectPtr<ATowerPlayerController> PC;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> View;

	TWeakObjectPtr<AActor> RingingProp;
	TowerMotion::FHeroSample HeroFrame;
	TowerMotion::FHeroSample SampleHeroPose() const;
	int32 GraphicsPreset = INDEX_NONE;
	void ApplyGraphics(int32 Index, bool bSave);
	FRandomStream Dice;
	FVector LastFeet = FVector::ZeroVector;
	FVector MoveFeet = FVector::ZeroVector;
	FVector RangeOrigin = FVector::ZeroVector;
	int32 RangeAP = -1;
	uint32 RangeRevision = 0;
	int32 LastTurn = 0;
	int32 Reserved = 0;
	double WeightedDistance = 0.;
	double SpentDistance = 0.;
	double MoveLimit = 0.;
	float PreviousWalkTick = 0.f;
	float WalkTick = 0.f;
	bool bWalkQuiet = false;
	float FootDistance = 0;
	float NextPulse = 0;
	float NextWhisper = 0;
	float NextChime = 0;
	float TransitionLeft = 0.f;
	float TransitionDuration = 0.f;
	float RuleReady = 0;
	float SignalRemaining = 0;
	bool bWalkCost = false;
	int32 StrikeLeg = 0;
	FVector StrikeAim = FVector::ZeroVector;
	TWeakObjectPtr<AActor> StrikeTarget;
	bool bPaidApproach = false;
	FTowerAttackPlan AttackQuote;
	FTowerSpotPlan SpotQuote;
	float QuoteDelay = 0.f;
	uint32 QuoteRevision = 0;
	int32 QuoteAP = -1;
	FVector QuoteOrigin = FVector::ZeroVector;
	FVector QuoteEnemy = FVector::ZeroVector;
	FVector QuoteListener = FVector::ZeroVector;
	void RefreshPlans(float Delta);
	FTowerAttackPlan PlanAttack() const;
	FTowerSpotPlan PlanSpot(int32 Id) const;
	bool SelectApproach(FVector Center, float Radius, FTowerApproach& Out, int32 SpotId = INDEX_NONE) const;
	void AttackCommand(int32 Leg = 1);
	void CheckAttackArrival();
	bool bFight = false;
	bool bRuleRolled = false;
	bool bRiftRolled = false;
	bool bWatcher = false;
	bool bWalkerAwake = false;
	bool bAnswered = false;
	bool bMetListener = false;
	bool bPhoneKnown = false;
	bool bInTransit = false;
	bool bQuiet = false;
	void Change(ETowerPage Next);
	void Populate();
	int32 Put(ETowerSpot Kind, FVector Ground, FName Shape, TArray<ETowerItem> Contents = {}, float Yaw = 200.f);
	void Search(int32 Id);
	void Use();
	void Drop();
	void HangUp();
	void Damage(int32 Amount);
	void Noise(FVector Point, float Seconds, ETowerItem Kind, int32 CopierId = INDEX_NONE, AActor* Existing = nullptr);
	void StepEvents(float Delta, float Walked);
	void StepSignals(float Delta);
	void UpdateModels();
	void Effects(float Delta);
	void UpdateFocus();
	void UpdateRange();
	void TurnSync();
	void Sound(int32 Index, float Volume = 1.f);
	void DismissRift(bool bReflected);
	void ResolvePhone();

public:
	// Throws and fixture actions share one non-reentrant, pause-aware action clock.
	bool bThrowing = false;
	int32 FixtureAim = INDEX_NONE;
	uint32 FurnitureRevision = 0;
	bool PropsBusy() const { return Flight.Item != ETowerItem::None || Tip.Spot != INDEX_NONE; }
	bool WaterEntry(FVector From, FVector To, float& OutDistance) const;
	float FootstepReach(FVector At, bool bQuietStep) const;
	bool FurnitureBlocks(FVector From, FVector To, float Radius) const;
	FVector FixtureApproach(int32 Id) const;
	FTowerPropPreview PreviewFixture(int32 Id) const;
	FTowerPropPreview PreviewThrow(FVector Point) const;
	void QuoteThrow(FVector Point, const FTowerPropPreview& Plan) const;
	void CancelPropAim();

private:
	TArray<FTowerLiveFixture> Fixtures;
	int32 CopierSpot = INDEX_NONE;
	FTowerFlight Flight;
	struct FThrowQuote
	{
		FVector Point;
		int32 Cost;
		bool bValid;
	};
	mutable TOptional<FThrowQuote> LastThrow;
	FTowerTip Tip;
	void SetupFixtures();
	const FTowerLiveFixture* FixtureFor(int32 Id) const;
	FString FixtureText(int32 Id) const;
	int32 FixtureCost(int32 Id) const;
	bool bConfirmingFixture = false;
	bool bExpectedHit = false;
	bool BeginFixtureAim(int32 Id);
	void UseFixture(int32 Id);
	void AimThrow();
	bool ClickPropAim();
	void StepProps(float Delta);
	bool ThrowAt(FVector Point);
	bool ClearLanding(FVector Point, ETowerItem Kind, bool bPreview = false) const;
	void AdvanceFlight(float Delta);
	void FinishFlight(FVector Ground);
	void CommitTip(int32 Id);
	void AdvanceTip(float Delta);
	void CopierEffect(int32 Id, bool bOn);
	void CopierPulse();
	bool CabinetSafe(const FTowerLiveFixture& Live, FVector& Eject, bool& bHit) const;
	AActor* SpawnCopier(FTowerLiveFixture& Live);
	AActor* SpawnSpill(FVector Center);
	bool WetCell(FVector Center, FVector Point) const;
};
