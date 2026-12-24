#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TowerFloor.h"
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
	Attack, Use, Drop, Slot, Interact, HangUp, Flash, ConfirmExit, Scavenge, Shove, Guard, Sneak
};

struct FTowerSpot
{
	ETowerSpot Type;
	FVector Ground;
	TWeakObjectPtr<AActor> Model;
	TArray<ETowerItem> Loot;
	bool bDone = false;
	bool bOpened = false;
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
	void BeginMove(float Centimeters);
	void FinishMove();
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
	bool QuietSteps() const { return bSneaking || StrikeLeg > 0; }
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
	int32 AP = 10;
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
	UPROPERTY()
	TArray<TObjectPtr<USoundWave>> Cues;

	UPROPERTY(Transient)
	TObjectPtr<ATowerPlayerController> PC;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> View;

	TWeakObjectPtr<AActor> RingingProp;
	int32 GraphicsPreset = INDEX_NONE;
	void ApplyGraphics(int32 Index, bool bSave);
	FRandomStream Dice;
	TSet<int32> VisitedRooms;
	FVector LastFeet = FVector::ZeroVector;
	FVector MoveFeet = FVector::ZeroVector;
	FVector RangeOrigin = FVector::ZeroVector;
	int32 RangeAP = -1;
	uint32 RangeRevision = 0;
	int32 LastTurn = 0;
	int32 Reserved = 0;
	float SpentDistance = 0;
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
	bool ApproachStrike(int32 Leg);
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
	void Noise(FVector Point, float Seconds, ETowerItem Kind);
	void StepEvents(float Delta, float Walked);
	void UpdateModels();
	void Effects(float Delta);
	void UpdateFocus();
	void UpdateRange();
	void TurnSync();
	void Sound(int32 Index, float Volume = 1.f);
	void DismissRift(bool bReflected);
	void ResolvePhone();
};
