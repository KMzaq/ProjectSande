#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerRun.h"
#include "TowerEncounter.h"
#include "TowerPhone.h"
#include "TowerPieces.h"
#include "TowerTactics.h"
#include "WorldScanComponent.h"

#include "AITypes.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshPath.h"

#if !UE_BUILD_SHIPPING
void TickTowerControlsTest(ATowerPlayerController& PC, float DeltaSeconds);
void TickTowerApartmentTest(ATowerPlayerController& PC, float DeltaSeconds);
void TickTowerRunTest(ATowerPlayerController& PC, float DeltaSeconds);
void TickTowerOfficeTest(ATowerPlayerController& PC, float DeltaSeconds);
#endif

namespace
{
	const FName FloorTag(TEXT("TowerFloor"));
	constexpr float StopRadius = 8.f;

	float MeasurePath(const FNavPathSharedPtr& Route, FVector Start)
	{
		float Cm = 0;
		for (const FNavPathPoint& Point : Route->GetPathPoints())
		{
			Cm += float(FVector::Dist2D(Start, Point.Location));
			Start = Point.Location;
		}
		return Cm;
	}
}

ATowerPlayerController::ATowerPlayerController()
{
	PathFollower = CreateDefaultSubobject<UPathFollowingComponent>(TEXT("RouteFollower"));
	Sight = CreateDefaultSubobject<UTowerSightComponent>(TEXT("Sight"));
	Run = CreateDefaultSubobject<UTowerRun>(TEXT("Run"));
	Pieces = CreateDefaultSubobject<UTowerPieces>(TEXT("Pieces"));
	Encounter = CreateDefaultSubobject<UTowerEncounter>(TEXT("Encounter"));
	Phone = CreateDefaultSubobject<UTowerPhone>(TEXT("Phone"));
	WorldScan = CreateDefaultSubobject<UWorldScanComponent>(TEXT("WorldScan"));
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
}

void ATowerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalPlayerController()) return;

	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		Nav->OnNavigationGenerationFinishedDelegate.AddDynamic(this, &ThisClass::OnTowerNavGenerated);
	}

	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	TArray<AActor*> Floors;
	UGameplayStatics::GetAllActorsWithTag(this, FloorTag, Floors);
	for (const AActor* Floor : Floors)
	{
		FloorBounds += Floor->GetComponentsBoundingBox();
	}

	OrbitCamera = GetWorld()->SpawnActor<ACameraActor>();
	OrbitCamera->GetCameraComponent()->SetFieldOfView(55.f);
	OrbitCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	Focus = TargetFocus = GetNavAgentLocation();
	Sight->InitializeFloor(OrbitCamera->GetCameraComponent(), Focus);
	if (Sight->HasFloor())
	{
		Run->InitializeGraphics();
		Yaw = TargetYaw = 20.f;
		Distance = TargetDistance = 1880.f;
	}
	UpdateOrbit(0.f);
	SetViewTarget(OrbitCamera);
	// The original walk-through checks geometry without gameplay encounters.
	if (Sight->HasFloor() && !FParse::Param(FCommandLine::Get(), TEXT("TowerApartmentTest")))
		Run->Setup(this, OrbitCamera->GetCameraComponent());

	if (ACharacter* Hero = GetCharacter())
	{
		UCharacterMovementComponent* Movement = Hero->GetCharacterMovement();
		UpdateWalkSpeed();
		Movement->RotationRate = FRotator(0.f, 700.f, 0.f);
		Movement->BrakingDecelerationWalking = 2200.f;
		// Derive the stopping distance from the current walking speed instead of
		// easing over the last 2 m of every short approach.
		Movement->ClearFixedBrakingDistance();
	}
}

void ATowerPlayerController::UpdateWalkSpeed()
{
	if (ACharacter* Hero = GetCharacter())
	{
		Hero->GetCharacterMovement()->MaxWalkSpeed = Run->QuietSteps()
			? TowerTactics::QuietSpeed : TowerTactics::WalkSpeed;
	}
}

void ATowerPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ThisClass::ClickMove);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ThisClass::RightClick);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ThisClass::BagKey);
	InputComponent->BindKey(EKeys::I, IE_Pressed, this, &ThisClass::BagKey);
	InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ThisClass::LogKey);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ThisClass::EndKey);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ThisClass::StrikeKey);
	InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ThisClass::ShoveKey);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ThisClass::GuardKey);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &ThisClass::SneakKey);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ThisClass::EscapeKey);
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ThisClass::EnterKey);
#if !UE_BUILD_SHIPPING
	InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ThisClass::TestSanity);
#endif
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ThisClass::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ThisClass::ZoomOut);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ThisClass::SpaceKey);
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &ThisClass::ToggleHints);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::Interact);
}

void ATowerPlayerController::PlayerTick(float DeltaTime)
{
	// Settle the previous displacement before this tick can cancel or replace a command.
	if (OrbitCamera && GetPawn() && Run->CanPlay()) Run->TrackMove(DeltaTime);
	Super::PlayerTick(DeltaTime);
	if (OrbitCamera && GetPawn())
	{
		if (Run->CanPlay()) Sight->UpdateSight(GetNavAgentLocation(), DeltaTime);
		Run->Step(DeltaTime);
		if (PendingDoor != INDEX_NONE && !IsMovingOnPath())
		{
			if (Run->CanWalk() && Run->PointsFor(1) && Sight->ToggleDoor(PendingDoor)) Run->DoorAction(PendingDoor);
			else BlockedFeedback = .65f;
			PendingDoor = INDEX_NONE;
		}
		if (Run->CanPlay()) TickControls(DeltaTime);
	}
#if !UE_BUILD_SHIPPING
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("TowerControlsTest"));
	if (bTest) TickTowerControlsTest(*this, DeltaTime);
	static const bool bApartment = FParse::Param(FCommandLine::Get(), TEXT("TowerApartmentTest"));
	if (bApartment) TickTowerApartmentTest(*this, DeltaTime);
	static const bool bRun = FParse::Param(FCommandLine::Get(), TEXT("TowerRunTest"));
	static const bool bOffice = FParse::Param(FCommandLine::Get(), TEXT("TowerOfficeTest"));
	if (bOffice) TickTowerOfficeTest(*this, DeltaTime);
	else if (bRun) TickTowerRunTest(*this, DeltaTime);
#endif
}

void ATowerPlayerController::TickControls(float DeltaTime)
{
	if (Run->InTransition())
	{
		// Discard the drag origin as well, so resuming with MMB held cannot snap the view.
		bDragging = false;
		Preview.Reset();
		UpdateOrbit(DeltaTime);
		return;
	}
	const FVector2D Axis(
		int32(IsInputKeyDown(EKeys::D)) - int32(IsInputKeyDown(EKeys::A)),
		int32(IsInputKeyDown(EKeys::W)) - int32(IsInputKeyDown(EKeys::S)));
	if (!Axis.IsNearlyZero()) PanCamera(Axis, DeltaTime);

	FVector2D Mouse;
	if (IsInputKeyDown(EKeys::MiddleMouseButton) && ReadPointer(Mouse))
	{
		if (bDragging) RotateCamera((Mouse.X - LastMouseX) * .35f);
		LastMouseX = Mouse.X;
		bDragging = true;
	}
	else
	{
		bDragging = false;
	}

	UpdateOrbit(DeltaTime);
	UpdatePreview(DeltaTime);
}

void ATowerPlayerController::PanCamera(FVector2D Direction, float DeltaSeconds)
{
	bFollow = false;
	const FVector2D Unit = Direction.GetSafeNormal();
	const FVector LocalStep(Unit.Y, Unit.X, 0.0);
	TargetFocus += FRotator(0.f, Yaw, 0.f).RotateVector(LocalStep) * (Distance * .68f * DeltaSeconds);
	if (FloorBounds.IsValid)
	{
		const FBox Bounds = Sight->CameraBounds(FloorBounds);
		TargetFocus.X = FMath::Clamp(TargetFocus.X, Bounds.Min.X, Bounds.Max.X);
		TargetFocus.Y = FMath::Clamp(TargetFocus.Y, Bounds.Min.Y, Bounds.Max.Y);
	}
}

void ATowerPlayerController::RotateCamera(float DeltaDegrees)
{
	TargetYaw = FRotator::NormalizeAxis(TargetYaw + DeltaDegrees);
}

void ATowerPlayerController::ZoomCamera(float Steps)
{
	if (!Run->CanPlay() || Run->InTransition()) return;
	TargetDistance = FMath::Clamp(TargetDistance - Steps * 140.f, 650.f, 2650.f);
}

void ATowerPlayerController::SpaceKey()
{
	if (!Run->CanPlay()) return;
	if (Run->InTransition()) Run->SkipTransition();
	else RecenterCamera();
}

void ATowerPlayerController::RecenterCamera()
{
	if (!Run->CanPlay()) return;
	bFollow = true;
	TargetFocus = GetNavAgentLocation();
}

void ATowerPlayerController::UpdateOrbit(float DeltaSeconds)
{
	if (bFollow) TargetFocus = GetNavAgentLocation();
	Focus = FMath::VInterpTo(Focus, TargetFocus, DeltaSeconds, 12.f);
	Yaw = FRotator::NormalizeAxis(Yaw + FMath::FindDeltaAngleDegrees(Yaw, TargetYaw)
		* (1.f - FMath::Exp(-20.f * DeltaSeconds)));
	Distance = FMath::FInterpTo(Distance, TargetDistance, DeltaSeconds, 12.f);
	const FRotator Angle(-54.f, Yaw, 0.f);
	// Apply the shot only to this frame. Skip, pause and manual panning must never
	// save a temporary composition as the player's follow point or zoom.
	FVector Center = Focus;
	float Arm = Distance;
	// Keep the hero in frame. Manual panning and a lost sight line both
	// relinquish the shot without tracking the other side of a wall.
	const bool bFrameTurn = bFollow && Run->InFight() && !Run->InTransition() && !Run->bReduced;
	if (bFrameTurn)
	{
		FVector Desired = FVector::ZeroVector;
		if (!bDragging)
		{
			if (const AActor* Actor = Encounter->FocusEnemy())
			{
				const FVector Gap = Actor->GetActorLocation() - GetNavAgentLocation();
				// Long approaches can otherwise put the visible target directly
				// behind the turn banner. Keep short player moves hero-centred.
				const double Depth = FMath::Abs(FVector::DotProduct(Gap, FRotator(0., Yaw, 0.).Vector()));
				const double Weight = Encounter->EnemyTurn() ? .35 :
					.46 * FMath::SmoothStep(Arm * .16, Arm * .32, Depth);
				Desired = (Gap * Weight).GetClampedToMaxSize2D(Arm * .175f);
				Desired.Z = 0.;
			}
		}
		EnemyOffset = FMath::VInterpTo(EnemyOffset, Desired, DeltaSeconds, 10.f);
		Center += EnemyOffset;
	}
	else EnemyOffset = FVector::ZeroVector;
	if (Run->Enabled && !Run->bReduced) FrameEncounter(Center, Arm);
	const FVector Pivot = Center + FVector(0, 0, 55);
	OrbitCamera->SetActorLocationAndRotation(Pivot - Angle.Vector() * Arm, Angle);
}

void ATowerPlayerController::FrameEncounter(FVector& Center, float& Arm) const
{
	if (Run->InTransition())
	{
		const float T = Run->TransitionAlpha();
		if (Run->InFight())
		{
			// Push in on the visible threat, then frame both participants on the way out.
			// Never steer towards an unseen attacker, even if a door closes mid-shot.
			const float Push = FMath::SmoothStep(0.f, .35f, T);
			const float Close = Push * (1.f - FMath::SmoothStep(.42f, .78f, T));
			const float Frame = Push * (1.f - FMath::SmoothStep(.62f, 1.f, T));
			const FVector Hero = GetNavAgentLocation();
			FVector Aim = Hero;
			if (const AActor* Foe = Encounter->FocusEnemy())
			{
				Aim = FMath::Lerp(Hero, Foe->GetActorLocation(), .45f + .4f * Close);
			}
			Center = FMath::Lerp(Center, Aim, Frame);
			Arm = FMath::Lerp(Arm, FMath::Max(620.f, Arm * .68f), Close);
		}
		else
		{
			// Release the tension, then settle exactly at the current exploration zoom.
			Arm *= 1.f + .046f * FMath::Square(FMath::Sin(UE_PI * T));
		}
	}

	// A small, deterministic impact pulse keeps the cursor stable for follow-up actions.
	const float Hit = Encounter->ImpactAlpha();
	Arm *= 1.f - .018f * (4.f * Hit * (1.f - Hit));
}

bool ATowerPlayerController::TacticalView() const
{
#if !UE_BUILD_SHIPPING
	if (bTestTacticalView) return true;
#endif
	return IsInputKeyDown(EKeys::V);
}

bool ATowerPlayerController::ReadPointer(FVector2D& Position) const
{
#if !UE_BUILD_SHIPPING
	if (SimulatedPointer.IsSet())
	{
		Position = SimulatedPointer.GetValue();
		return true;
	}
#endif
	return GetMousePosition(Position.X, Position.Y);
}

bool ATowerPlayerController::CursorFloor(FVector& Point) const
{
	FVector2D Mouse;
	FHitResult Hit;
	if (!ReadPointer(Mouse) || !GetHitResultAtScreenPosition(Mouse, ECC_Visibility, false, Hit)
		|| !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(FloorTag) || Hit.ImpactNormal.Z < .9)
	{
		return false;
	}
	Point = Hit.ImpactPoint;
	return IsPointVisible(Point);
}

void ATowerPlayerController::OnTowerNavGenerated(ANavigationData* NavData)
{
	++NavRevision;
}

uint32 ATowerPlayerController::RouteRevision() const
{
	// Door visibility changes immediately, but the navmesh may finish several frames later.
	return NavRevision + Sight->GetBlockerRevision() + Run->FurnitureRevision;
}

FNavPathSharedPtr ATowerPlayerController::FindRoute(const FVector& Goal) const
{
	if (!IsPointVisible(Goal)) return nullptr;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || !GetPawn()) return nullptr;

	const FVector Start = GetNavAgentLocation();
	const ANavigationData* Data = Nav->GetNavDataForProps(GetNavAgentPropertiesRef(), Start);
	FNavLocation Projected;
	// Permit a small adjustment close to walls, never snap through a wall or onto another floor.
	if (!Data || !Nav->ProjectPointToNavigation(Goal, Projected, FVector(35, 35, 55), Data)
		|| FVector::Dist2D(Goal, Projected.Location) > 35.0 || !IsPointVisible(Projected.Location))
	{
		return nullptr;
	}

	FPathFindingQuery Query(this, *Data, Start, Projected.Location);
	Query.SetAllowPartialPaths(false).SetRequireNavigableEndLocation(true);
	const FPathFindingResult Result = Nav->FindPathSync(Query);
	if (!Result.IsSuccessful() || !Result.Path.IsValid() || Result.Path->IsPartial()) return nullptr;

	if (FNavMeshPath* MeshPath = Result.Path->CastPath<FNavMeshPath>())
	{
		MeshPath->OffsetFromCorners(16.f);
	}
	if (Run->FurnitureRevision != 0)
	{
		FVector From = Start;
		for (const FNavPathPoint& Node : Result.Path->GetPathPoints())
		{
			if (Run->FurnitureBlocks(From, Node.Location, 40.f)) return nullptr;
			From = Node.Location;
		}
	}
	return Result.Path;
}

void ATowerPlayerController::ClickMove()
{
	if (IsInputKeyDown(EKeys::MiddleMouseButton)) return;
	FVector2D Mouse;
	if (ReadPointer(Mouse) && Run->Click(Mouse)) return;
	if (!Run->CanWalk()) return;

	FVector FloorPoint;
	if (!ClickDoor() && (!CursorFloor(FloorPoint) || !MoveToFloor(FloorPoint)))
	{
		BlockedFeedback = .65f;
	}
	if (ReadPointer(Mouse)) LastCommandPointer = Mouse;
}

int32 ATowerPlayerController::CursorDoor() const
{
	FVector2D Mouse;
	FHitResult Hit;
	if (!Sight->HasFloor() || !ReadPointer(Mouse)
		|| !GetHitResultAtScreenPosition(Mouse, ECC_Visibility, false, Hit) || !Hit.GetActor()) return INDEX_NONE;
	return Sight->DoorForActor(Hit.GetActor());
}

bool ATowerPlayerController::ClickDoor()
{
	const int32 Index = CursorDoor();
	if (Index == INDEX_NONE) return false;
	if (Sight->DoorMoving(Index)) return true;
	if (!Run->PointsFor(1)) return true;
	if (Sight->ToggleDoor(Index))
	{
		CancelMove();
		Run->DoorAction(Index);
		return true;
	}
	if (Sight->NearestDoor() == Index)
	{
		if (Run->Enabled) Run->Notice(TEXT("문턱을 비워야 문을 닫을 수 있다."));
		return true;
	}
	if (Run->InFight())
	{
		const float Length = RouteLength(Sight->Approach(Index));
		if (Length < 0 || !Run->PointsFor(Run->PathCost(Length) + 1)) return true;
	}
	if (!MoveToFloor(Sight->Approach(Index), 1)) return true;
	PendingDoor = Index;
	return true;
}

bool ATowerPlayerController::IsPointVisible(FVector Point) const
{
	return Sight->CanSee(Point);
}

bool ATowerPlayerController::WasPointSeen(FVector Point) const
{
	return Sight->WasSeen(Point);
}

bool ATowerPlayerController::ToggleNearestDoor()
{
	if (!Run->CanWalk() || !Run->PointsFor(1)) return false;
	const int32 Index = Sight->NearestDoor();
	if (!Sight->ToggleDoor(Index)) return false;
	CancelMove();
	Run->DoorAction(Index);
	return true;
}

void ATowerPlayerController::Interact()
{
	if (!Run->CanWalk() || Run->Target != ETowerItem::None || Run->FixtureAim != INDEX_NONE) return;
	if (Run->Enabled)
	{
		const int32 Near = Run->Nearest();
		if (Near != INDEX_NONE)
		{
			Run->Interact(Near);
			return;
		}
	}
	ToggleNearestDoor();
}

void ATowerPlayerController::RightClick()
{
	if (!Run->CanPlay()) { Run->TogglePause(); return; }
	if (Run->InTransition() || Run->Busy()) return;
	Run->CancelPropAim();
	Run->Target = ETowerItem::None;
	CancelMove();
}
void ATowerPlayerController::BagKey() { Run->Act(ETowerAction::Bag); }
void ATowerPlayerController::LogKey() { Run->Act(ETowerAction::Journal); }
void ATowerPlayerController::StrikeKey() { Run->Act(ETowerAction::Attack); }
void ATowerPlayerController::ShoveKey() { Run->Act(ETowerAction::Shove); }
void ATowerPlayerController::GuardKey() { Run->Act(ETowerAction::Guard); }
void ATowerPlayerController::SneakKey() { Run->Act(ETowerAction::Sneak); }
void ATowerPlayerController::EndKey() { Run->Act(ETowerAction::EndTurn); }
void ATowerPlayerController::EscapeKey() { Run->TogglePause(); }
void ATowerPlayerController::EnterKey()
{
	if (Run->Page == ETowerPage::Title) Run->Act(ETowerAction::Begin);
	else if (Run->Page == ETowerPage::Exit) Run->Act(ETowerAction::ConfirmExit);
}
void ATowerPlayerController::TestSanity()
{
	if (Run->Enabled && Run->CanPlay() && !Run->InTransition()) Run->AdjustSanity(Run->Sanity <= 0 ? 100 : -25);
}

float ATowerPlayerController::RouteLength(const FVector& Goal) const
{
	const auto Route = FindRoute(Goal);
	return Route.IsValid() ? MeasurePath(Route, GetNavAgentLocation()) : -1.f;
}

bool ATowerPlayerController::OccupiedGoal(FVector Point) const
{
	if (!Run->Enabled) return false;
	for (const AActor* Actor : {Encounter->Walker(), Encounter->Listener()})
	{
		if (Actor && !Actor->IsHidden() && IsPointVisible(Actor->GetActorLocation()) &&
			FVector::DistSquared2D(Actor->GetActorLocation(), Point) < 90. * 90.) return true;
	}
	return false;
}

bool ATowerPlayerController::MoveToFloor(const FVector& WorldGoal, int32 FollowAP, bool bAttackApproach)
{
	if (!Run->CanWalk()) return false;
	const FNavPathSharedPtr Route = FindRoute(WorldGoal);
	if (!Route.IsValid() || Route->GetPathPoints().IsEmpty()) return false;
	if (OccupiedGoal(Route->GetEndLocation())) { Run->Notice(TEXT("이미 자리가 차 있다.")); return false; }
	const float Length = MeasurePath(Route, GetNavAgentLocation());
	if (!Run->PointsFor(Run->PathCost(Length) + FollowAP)) return false;
	if (!bAttackApproach && FollowAP <= 1 && Preview.IsValid() && PreviewGoal.Equals(WorldGoal, 3.) && Run->InFight())
	{
		const float Shown = MeasurePath(Preview, GetNavAgentLocation());
		if (Run->PathCost(Length) != Run->PathCost(Shown) || !Route->GetEndLocation().Equals(Preview->GetEndLocation(), 5.)
			|| Route->GetPathPoints().Num() != Preview->GetPathPoints().Num() || FMath::Abs(Length - Shown) > 5.f)
		{
			Preview = Route;
			Run->Notice(TEXT("경로가 바뀌었다. 새 비용을 확인하고 다시 선택하자."));
			return false;
		}
	}

	FAIMoveRequest Move(Route->GetEndLocation());
	Move.SetAllowPartialPath(false);
	// The outer ring is only 5 cm inside melee range, including the free opener.
	Move.SetAcceptanceRadius(bAttackApproach ? 3.f : StopRadius);
	Move.SetReachTestIncludesAgentRadius(false);
	Move.SetReachTestIncludesGoalRadius(false);
	PendingDoor = INDEX_NONE;
	Preview.Reset();
	BlockedFeedback = 0.f;
	if (PathFollower->HasReached(Move))
	{
		CancelMove();
		return true;
	}
	// RequestMove caches the braking distance before BeginMove sets StrikeLeg.
	if (bAttackApproach && !Run->InFight() && GetCharacter())
		GetCharacter()->GetCharacterMovement()->MaxWalkSpeed = TowerTactics::QuietSpeed;
	if (!PathFollower->RequestMove(Move, Route).IsValid())
	{
		UpdateWalkSpeed();
		return false;
	}
	Run->BeginMove(Length, FollowAP);
	return true;
}

void ATowerPlayerController::StopWalkMomentum()
{
	// Acceleration-based following can coast even after the request becomes idle.
	if (ACharacter* Hero = GetCharacter())
	{
		Hero->ConsumeMovementInputVector();
		Hero->GetCharacterMovement()->StopMovementImmediately();
	}
}

void ATowerPlayerController::CancelMove()
{
	PendingDoor = INDEX_NONE;
	Run->CancelPending();
	if (IsMovingOnPath())
		PathFollower->AbortMove(*this, FPathFollowingResultFlags::ForcedScript);
	StopWalkMomentum();
	Preview.Reset();
	PreviewDelay = .25f;
	BlockedFeedback = 0.f;
	FVector2D Mouse;
	if (ReadPointer(Mouse)) LastCommandPointer = Mouse;
}

bool ATowerPlayerController::IsMovingOnPath() const
{
	return PathFollower->GetStatus() != EPathFollowingStatus::Idle;
}

void ATowerPlayerController::UpdatePreview(float DeltaSeconds)
{
	BlockedFeedback = FMath::Max(0.f, BlockedFeedback - DeltaSeconds);
	FVector2D Cursor;
	const bool bOnControl = Run->Enabled && ReadPointer(Cursor) && Run->Buttons.ContainsByPredicate(
		[&](const FTowerButton& B) { return B.Page == Run->Page && B.Bounds.IsInside(Cursor); });
	if (bDragging || IsMovingOnPath() || BlockedFeedback > 0.f || !Run->CanWalk()
		|| bOnControl || Run->Target != ETowerItem::None || Run->FixtureAim != INDEX_NONE ||
		Run->Hover != INDEX_NONE || Run->bHoverEnemy)
	{
		Preview.Reset();
		return;
	}

	// Throttle synchronous queries. A click always re-queries with the latest cursor and pawn position.
	PreviewDelay -= DeltaSeconds;
	if (PreviewDelay > 0.f) return;
	PreviewDelay = .065f;

	// Camera follow changes the world point under a stationary cursor. Avoid a phantom
	// second route as soon as the character reaches a clicked destination.
	if (LastCommandPointer.IsSet())
	{
		FVector2D Mouse;
		if (!ReadPointer(Mouse) || Mouse.Equals(LastCommandPointer.GetValue(), 3.f)) return;
		LastCommandPointer.Reset();
	}
	FVector Point;
	const int32 Door = Run->InFight() ? CursorDoor() : INDEX_NONE;
	if (Door != INDEX_NONE && !Sight->DoorMoving(Door) && Sight->NearestDoor() != Door)
		Point = Sight->Approach(Door);
	else if (!CursorFloor(Point))
	{
		Preview.Reset();
		return;
	}
	const FVector Start = GetNavAgentLocation();
	const uint32 Revision = RouteRevision();
	if (Preview && Preview->IsValid() && PreviewRevision == Revision &&
		PreviewStart.Equals(Start, .5) && PreviewGoal.Equals(Point, 1.)) return;
	PreviewStart = Start;
	PreviewGoal = Point;
	PreviewRevision = Revision;
	Preview = FindRoute(Point);
}

FString ATowerPlayerController::MoveFailure() const
{
	if (!Run->CanWalk() || IsMovingOnPath() || Run->Target != ETowerItem::None ||
		Run->FixtureAim != INDEX_NONE || Run->Hover != INDEX_NONE || Run->bHoverEnemy) return {};
	FVector Point;
	if (!CursorFloor(Point) || !PreviewGoal.Equals(Point, 3.) || FVector::Dist2D(Point, GetNavAgentLocation()) < 10.) return {};
	if (!Preview.IsValid() || !Preview->IsValid()) return TEXT("도달할 수 없는 위치");
	if (OccupiedGoal(Preview->GetEndLocation())) return TEXT("이미 자리가 차 있다.");
	const int32 Short = Run->PathCost(MeasurePath(Preview, GetNavAgentLocation())) - Run->AP;
	return Short > 0 ? FString::Printf(TEXT("이동에 %d AP 부족"), Short) : FString();
}

void ATowerPlayerController::GetDisplayPath(TArray<FVector>& Points) const
{
	Points.Reset();
	const bool bMoving = IsMovingOnPath();
	const FNavPathSharedPtr Route = bMoving ? PathFollower->GetPath() : Preview;
	if (!Route.IsValid() || !Route->IsValid()) return;

	const TArray<FNavPathPoint>& Path = Route->GetPathPoints();
	const int32 Next = bMoving ? int32(PathFollower->GetNextPathIndex()) : 0;
	if (Path.IsValidIndex(Next))
	{
		Points.Add(GetNavAgentLocation());
		for (int32 Idx = Next; Idx < Path.Num(); ++Idx)
		{
			// The HUD is drawn after the fog. Never outline a detour through a hidden room.
			const FVector End = Path[Idx].Location;
			const FVector Start = Points.Last();
			if (Start.X == End.X && Start.Y == End.Y) continue;
			// The first segment starts at the eye. Its endpoint's line-of-sight
			// check covers the whole segment. Keep sampling all detours.
			const int32 Samples = !Sight->HasFloor() ? 0 : Points.Num() == 1 ? 1 :
				FMath::CeilToInt(FVector::Dist2D(Start, End) / 20.);
			for (int32 I = 1; I <= Samples; ++I)
			{
				if (!IsPointVisible(FMath::Lerp(Start, End, double(I) / Samples)))
				{
					Points.Reset();
					return;
				}
			}
			Points.Add(Path[Idx].Location);
		}
	}
}
