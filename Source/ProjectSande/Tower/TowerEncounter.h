#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TowerCombatMotion.h"
#include "TowerEncounter.generated.h"

class ATowerPlayerController;
class UTowerPieces;
class USoundWave;
struct FTowerFloorEncounter;

// Advanced by the game after sight updates. No independent ticks or world timers
// run while the phone, pause screen or player's combat turn holds the simulation.
UCLASS()
class UTowerEncounter : public UActorComponent
{
	GENERATED_BODY()

public:
	UTowerEncounter();
	void Start(ATowerPlayerController* PC, UTowerPieces* Pieces, int32 Seed);
	void Step(float DeltaSeconds);
	void AdvanceSound(float DeltaSeconds);
	void Present(float DeltaSeconds, float WalkerSpeed = 0.f, float ListenerSpeed = 0.f);
	void WakeListener();
	void WakeWalker();
	void ProvokeFromPhone();
	void Noise(FVector Point, float Seconds);
	void InstantNoise(FVector Point, float Reach);
	void Footstep(FVector Point, float Reach);
	void TurnDoor(const FBox2D& Portal);

	bool InCombat() const { return bCombat; }
	bool EnemyTurn() const { return bEnemyTurn; }
	bool WalkerJoined() const { return bWalkerJoined; }
	bool ListenerJoined() const { return bListenerJoined; }
	bool ListenerActing() const { return bEnemyTurn && bListenerActing; }
	bool OpeningReaction() const { return bOpeningReaction; }
	static constexpr int32 EscapeRounds = 2;
	int32 HiddenRounds() const { return ConcealedRounds; }
	bool LostContact() const { return bCombat && !bDetected; }
	bool WasEscape() const { return bEscaped; }
	const TCHAR* OpeningTitle() const;
	AActor* FocusEnemy() const;
	float ImpactAlpha() const { return Impact; }
	bool HasMeleeLine(FVector From, FVector To) const;
	bool CanStrike() const;
	bool CanShove() const;
	FTowerPushPreview PreviewShove() const;
	void RememberShovePreview(const FTowerPushPreview& Preview) const;
	bool IsBusy() const;
	TowerMotion::FHeroSample HeroMotion(bool bReduced) const;
	bool IsDown() const { return bDown; }
	bool ChargeReady() const { return bChargeReady; }
	bool ChargeLine(FVector& StartPoint, FVector& EndPoint) const;
	void CabinetHit(FVector SafePosition);
	bool CanFlash() const;
	bool CanOpenStrike() const;
	bool CanApproachStrike() const;
	void EndTurn();
	bool Strike();
	bool Shove();
	bool Flash();
	int32 TurnNumber() const { return Round; }
	int32 EnemyAP() const;
	int32 WalkerHP() const { return Health; }
	int32 StunTurns() const { return Stunned; }
	bool IsDazed() const { return bDazed; }

	AActor* Walker() const { return Roamer.Get(); }
	AActor* Listener() const { return Sentry.Get(); }
	bool HasListener() const { return Sentry.IsValid(); }
	bool IsLured() const { return HasListener() && bListenerHeardLure && SoundRemaining > 0.f; }
	float LureTime() const { return IsLured() ? SoundRemaining : 0.f; }
	bool ExitBlocked() const;

	TFunction<void(int32)> OnDamage;
	TFunction<void(const FString&)> OnNotice;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FTowerSequenceTest;
	friend class FTowerHeroMotionTest;
#endif
#if !UE_BUILD_SHIPPING
	friend void TickTowerRunTest(ATowerPlayerController&, float);
	friend void TickTowerOfficeTest(ATowerPlayerController&, float);
#endif
	enum class EOpening { Spotted, FirstStrike, Phone, Listener, Flash };
	enum class EStimulus { Other, Distraction, Footstep };

	struct FTrail
	{
		TArray<FVector> Points;
		int32 Next = 0;
		FVector Destination = FVector::ZeroVector;
		float Retry = 0.f;
		float Pulse = 0.f;
		void Invalidate() { Points.Reset(); Next = 0; Retry = 0.f; }
	};

	void Plan(FTrail& Trail, FVector From, FVector Goal) const;
	float Advance(AActor* Actor, FTrail& Trail, FVector Goal, float Distance, float Stop = 6.f) const;
	void Animate(AActor* Actor, FTrail& Trail, float Delta, float Speed) const;
	void SpawnWalker(FVector Ground);
	bool ClearMelee(AActor* Actor, float Range) const;
	void BeginHit(TowerMotion::EAction Kind, AActor* Opponent, bool bFree = false);
	void ContactHit();
	void AdvanceMotion(float Delta);
	void HitHero(int32 Damage, float Overrun);
	void HitWalker(int32 Damage, bool bKnockdown, float Overrun = 0.f);
	void AdvanceFalls(float Delta);
	TowerMotion::FPose Pose(const AActor* Actor) const;
	TowerMotion::FStop SweepWalker(FVector From, FVector Direction, float Limit, bool bCharge, bool bPreview) const;
	bool PlanPush(TowerMotion::FAction& Out, bool bPreview) const;
	void AdvanceForce(float Delta);
	bool PrepareCharge();
	void BeginCharge();
	void CancelCharge();
	bool InSight(const AActor* Actor, float Range) const;
	bool InWalkerArc() const;
	bool WalkerSees(float Range) const;
	bool ListenerDetects() const;
	bool Hears(AActor* Actor, FVector Point, float Reach, FTrail* Detour = nullptr) const;
	void CombatNoise(FVector Point, float Reach, EStimulus Kind = EStimulus::Other, const FBox2D* Portal = nullptr);
	void UpdateContact();
	void EnterCombat(EOpening Reason);
	void Disengage(bool bEscape);
	void BeginEnemyAction(bool bListener);
	float Patrol(float Delta);
	float TakeEnemyTurn(float Delta);
	void FinishTurn();
	float UpdateListener(float Delta);

	UPROPERTY(Transient)
	TObjectPtr<ATowerPlayerController> Player;

	UPROPERTY(Transient)
	TObjectPtr<UTowerPieces> Art;

	UPROPERTY()
	TObjectPtr<USoundWave> Friction;

	TowerMotion::FAction Motion;
	mutable TOptional<FTowerPushPreview> HoveredShove;
	mutable float HoveredAt = 0.f;
	TWeakObjectPtr<AActor> Fallen;
	float FallenAge = 0.f;
	float FallenStart = 0.f;
	float HeroHitAge = -1.f;
	FVector HeroHitSource = FVector::ZeroVector;
	bool bHeroDying = false;
	bool bDown = false;
	float DownTime = 0.f;
	float FallWeight = 0.f;
	bool bChargeReady = false;
	bool bNewCooldown = false;
	int32 ChargeCooldown = 0;
	FVector ChargeOrigin = FVector::ZeroVector;
	FVector ChargeDirection = FVector::ZeroVector;
	float InvestigationLeft = 0.f;
	bool bListenerHeardLure = false;

	const FTowerFloorEncounter* Placement = nullptr;
	TWeakObjectPtr<AActor> Roamer;
	TWeakObjectPtr<AActor> Sentry;
	FTrail RoamTrail;
	FTrail ListenTrail;
	FVector LastStimulus = FVector::ZeroVector;
	EStimulus WalkerTarget = EStimulus::Other;
	FVector LastHeard = FVector::ZeroVector;
	FVector SoundOrigin = FVector::ZeroVector;
	float SearchRemaining = 0.f;
	float SoundRemaining = 0.f;
	float IdleRemaining = 0.f;
	float Elapsed = 0.f;
	bool bTowardStart = false;

	bool bCombat = false;
	bool bEnemyTurn = false;
	bool bWalkerJoined = false;
	bool bListenerJoined = false;
	bool bListenerActing = false;
	bool bOpeningReaction = false;
	bool bDetected = false;
	bool bHiddenWholePhase = false;
	bool bEscaped = false;
	EOpening Opening = EOpening::Spotted;
	int32 ConcealedRounds = 0;
	float Impact = 0.f;
	int32 Round = 0;
	int32 Health = 0;
	int32 Stunned = 0;
	bool bDazed = false;
	float RecoveryTime = 0.f;
	float Delay = 0.f;
	float Stalled = 0.f;
	float ActionBudget = 0.f;
};
