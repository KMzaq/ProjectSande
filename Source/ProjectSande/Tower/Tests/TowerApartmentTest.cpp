#include "Tower/TowerPlayerController.h"

#if !UE_BUILD_SHIPPING

#include "Tower/TowerSightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "ProjectSande.h"
#include "UnrealClient.h"

// Run with -game -TowerApartmentTest. Add -TowerWalkFloor for the full route and -TowerCapture with a real RHI.
namespace TowerApartmentTest
{
	enum class EStep
	{
		Warmup, Approach, Open, Opening, Enter, Threshold, Crossing, Hall, Close, Closing,
		Pan, Rotate, Rotated, Recenter, OppositeDoor, OppositeOpening, PreviewClosed, PreviewAgain, OppositeRoom, Settle,
		Walk, Arrive, Interact, Release, WaitForDoor, Finish, Done, Closed104, Reopened104
	};

	enum class EAction { Walk, Open, Click102 };
	struct FStop
	{
		FVector Point;
		EAction Action = EAction::Walk;
		const TCHAR* Photo = nullptr;
	};

	struct FRun
	{
		TWeakObjectPtr<ATowerPlayerController> Owner;
		EStep Step = EStep::Warmup;
		float Age = 0.f;
		float Elapsed = 0.f;
		FVector CameraLocation = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		int32 Room104 = INDEX_NONE;
		TWeakObjectPtr<AActor> Interior104;
		int32 Stop = 0;

		void Next(EStep InStep)
		{
			Step = InStep;
			Age = 0.f;
		}

		void Capture(const TCHAR* Name) const
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"))) return;
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("AgentTools/Apartment");
			IFileManager::Get().MakeDirectory(*Dir, true);
			FScreenshotRequest::RequestScreenshot(Dir / Name, true, false, false, FIntRect(), true);
		}
	};
}

void TickTowerApartmentTest(ATowerPlayerController& PC, float DeltaSeconds)
{
	using namespace TowerApartmentTest;
	static FRun Run;
	if (Run.Owner.Get() != &PC)
	{
		Run = FRun();
		Run.Owner = &PC;
		PC.SimulatedPointer = FVector2D(-10000, -10000); // Keep the real cursor out of previews.
	}
	if (Run.Step == EStep::Done) return;

	const FVector Start(-640, -1040, 0);
	const FVector Approach(-325, -1040, 0);
	const FVector Threshold(-190, -1040, 0);
	const FVector Outside(-60, -1040, 0);
	const FVector Hall(0, -1040, 0);
	const FVector Side(0, -640, 0);
	const FVector OppositeDoor(60, -1040, 0);
	const FVector OppositeRoom(276, -1040, 0);
	const FVector BesideEntry(276, -1150, 0);
	const FVector Inside104(640, -1040, 0);
	const FVector BeforeLink(1040, -1040, 0);
	const FVector BeyondLink(1340, -1040, 0);
	const FVector Deep104(2030, -1040, 0);
	const FVector Room105(640, 0, 0);
	static const bool bWalkFloor = FParse::Param(FCommandLine::Get(), TEXT("TowerWalkFloor"));
	static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"));
	// Step onto the visible strip just inside each open door before targeting the room.
	// The hall corners are separate stops because the landings are initially out of sight.
	static const FStop Route[] = {
		// Cross the link in a single walk each way and round the opaque divider.
		{BeforeLink}, {BeyondLink}, {{1340, -730, 0}}, {{1750, -730, 0}}, {{1750, -1040, 0}},
		{Deep104, EAction::Walk, TEXT("Room104Inside.png")},
		{{1750, -1040, 0}}, {{1750, -730, 0}}, {{1340, -730, 0}}, {BeyondLink}, {BeforeLink}, {OppositeRoom},
		{OppositeDoor}, {Hall}, {{0, -1760, 0}}, {{-520, -1760, 0}, EAction::Walk, TEXT("Lift.png")}, {{0, -1760, 0}},
		{{0, -230, 0}, EAction::Click102},
		{{-276, 0, 0}}, {{-640, 0, 0}}, // 102
		{{60, 0, 0}, EAction::Open}, {{276, 0, 0}}, {Room105},
		{{0, 0, 0}},
		{{-60, 1040, 0}, EAction::Open}, {{-276, 1040, 0}}, {{-640, 1040, 0}, EAction::Walk, TEXT("Room103.png")},
		{{60, 1040, 0}, EAction::Open}, {{276, 1040, 0}}, {{640, 1040, 0}}, // 106
		{{0, 1040, 0}}, {{0, 1760, 0}}, {{330, 1760, 0}, EAction::Walk, TEXT("Stairs.png")}
	};
	// Without a game viewport, walk closer to the same door and use the E key.
	FStop Stop;
	if (Run.Stop < int32(UE_ARRAY_COUNT(Route)))
	{
		Stop = Route[Run.Stop];
		if (!bCapture && Stop.Action == EAction::Click102)
		{
			Stop.Point = FVector(-60, 0, 0);
			Stop.Action = EAction::Open;
		}
	}
	auto AdvanceRoute = []()
	{
		++Run.Stop;
		Run.Next(Run.Stop < int32(UE_ARRAY_COUNT(Route)) ? EStep::Walk : EStep::Finish);
	};
	const FVector Position = PC.GetPawn() ? PC.GetPawn()->GetActorLocation() : FVector::ZeroVector;
	auto Fail = [&](const TCHAR* Reason)
	{
		UE_LOG(LogProjectSande, Error, TEXT("TOWER_APARTMENT_TEST FAIL step=%d stop=%d at=%s reason=%s"),
			static_cast<int32>(Run.Step), Run.Stop, *Position.ToString(), Reason);
		Run.Next(EStep::Done);
		FPlatformMisc::RequestExitWithStatus(false, 1);
	};

	Run.Age += DeltaSeconds;
	Run.Elapsed += DeltaSeconds;
	if (Run.Elapsed > (bWalkFloor ? 130.f : 45.f)) return Fail(TEXT("timeout"));
	const APlayerCameraManager* Camera = PC.PlayerCameraManager;
	if (!Camera || !PC.GetPawn() || FScreenshotRequest::IsScreenshotRequested()) return;
	auto DoorSettled = [&PC]()
	{
		// Give the sliding panel time to finish and Recast time to process dirty tiles.
		return Run.Age >= 1.f && !UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC);
	};
	auto HallView = [&]()
	{
		return PC.IsPointVisible(Side) && !PC.IsPointVisible(Start) && PC.WasPointSeen(Start)
			&& !PC.IsPointVisible(OppositeRoom) && !PC.WasPointSeen(OppositeRoom);
	};

	switch (Run.Step)
	{
	case EStep::Warmup:
		if (Run.Age < 2.5f || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC)) break;
		if (FVector::Dist2D(Position, Start) > 25) return Fail(TEXT("unexpected spawn"));
		if (!PC.IsPointVisible(Approach) || PC.IsPointVisible(Hall) || PC.WasPointSeen(Hall))
			return Fail(TEXT("closed door sight"));
		if (PC.MoveToFloor(Hall) || PC.IsMovingOnPath()) return Fail(TEXT("hidden goal accepted"));
		if (PC.ToggleNearestDoor()) return Fail(TEXT("door activated from spawn"));
		Run.Capture(TEXT("Closed.png"));
		Run.Next(EStep::Approach);
		break;
	case EStep::Approach:
		if (!PC.MoveToFloor(Approach)) return Fail(TEXT("approach rejected"));
		Run.Next(EStep::Open);
		break;
	case EStep::Open:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, Approach) > 30 || PC.IsPointVisible(Hall))
			return Fail(TEXT("arrival at closed door"));
		PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Pressed, 1.f));
		Run.Next(EStep::Opening);
		break;
	case EStep::Opening:
		if (!DoorSettled()) break;
		PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Released, 0.f));
		if (!PC.IsPointVisible(Hall) || PC.IsPointVisible(Side) || PC.IsPointVisible(OppositeRoom))
			return Fail(TEXT("open doorway sight"));
		// The side of the hall is reachable on the rebuilt mesh but outside the doorway's sight line.
		if (PC.MoveToFloor(Side) || PC.IsMovingOnPath()) return Fail(TEXT("unseen side route accepted"));
		Run.Capture(TEXT("Open.png"));
		Run.Next(EStep::Enter);
		break;
	case EStep::Enter:
		if (!PC.MoveToFloor(Threshold)) return Fail(TEXT("threshold route rejected"));
		Run.Next(EStep::Threshold);
		break;
	case EStep::Threshold:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, Threshold) > 30) return Fail(TEXT("threshold arrival"));
		if (PC.ToggleNearestDoor()) return Fail(TEXT("closed on occupant"));
		if (!PC.MoveToFloor(Outside)) return Fail(TEXT("hall route rejected"));
		Run.Next(EStep::Crossing);
		break;
	case EStep::Crossing:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, Outside) > 30) return Fail(TEXT("hall arrival"));
		Run.Next(EStep::Hall);
		break;
	case EStep::Hall:
		if (Run.Age < .6f) break;
		// The spawn counts as a visit even though 101 was never entered from the hall.
		if (!PC.IsPointVisible(Side) || !PC.IsPointVisible(Start) || !PC.WasPointSeen(Start) ||
			PC.Sight->ConsumeFirstVisit())
			return Fail(TEXT("open 101 should retain normal sight from hall"));
		Run.Capture(TEXT("Hall.png"));
		Run.Next(EStep::Close);
		break;
	case EStep::Close:
		if (!PC.ToggleNearestDoor()) return Fail(TEXT("close from hall rejected"));
		Run.Next(EStep::Closing);
		break;
	case EStep::Closing:
		if (!DoorSettled()) break;
		if (!HallView() || PC.MoveToFloor(Start)) return Fail(TEXT("closed room memory"));
		Run.Capture(TEXT("Memory.png"));
		Run.Next(EStep::Pan);
		break;
	case EStep::Pan:
		Run.CameraLocation = Camera->GetCameraLocation();
		Run.Rotation = Camera->GetCameraRotation();
		PC.PanCamera(FVector2D(0, 1), .25f);
		Run.Next(EStep::Rotate);
		break;
	case EStep::Rotate:
		if (Run.Age < .6f) break;
		if (PC.IsCameraFollowing() || FVector::Dist2D(Camera->GetCameraLocation(), Run.CameraLocation) < 100
			|| !HallView()) return Fail(TEXT("free camera pan or sight"));
		PC.RotateCamera(85.f);
		Run.Next(EStep::Rotated);
		break;
	case EStep::Rotated:
		if (Run.Age < 1.f) break;
		if (FMath::Abs((Camera->GetCameraRotation() - Run.Rotation).GetNormalized().Yaw) < 60)
			return Fail(TEXT("free camera rotation"));
		if (FVector::Dist2D(Position, Outside) > 30 || !HallView()) return Fail(TEXT("camera changed sight"));
		Run.Capture(TEXT("Rotated.png"));
		Run.Next(EStep::Recenter);
		break;
	case EStep::Recenter:
		PC.RecenterCamera();
		if (!PC.MoveToFloor(OppositeDoor)) return Fail(TEXT("opposite approach rejected"));
		Run.Next(EStep::OppositeDoor);
		break;
	case EStep::OppositeDoor:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, OppositeDoor) > 30 || !PC.ToggleNearestDoor())
			return Fail(TEXT("opposite door activation"));
		Run.Next(EStep::OppositeOpening);
		break;
	case EStep::PreviewClosed:
		if (!DoorSettled()) break;
		if (PC.IsPointVisible(OppositeRoom) || !PC.ToggleNearestDoor())
			return Fail(TEXT("close and reopen unvisited 104"));
		Run.Next(EStep::PreviewAgain);
		break;
	case EStep::OppositeOpening:
	case EStep::PreviewAgain:
		if (PC.IsPointVisible(Inside104) || PC.WasPointSeen(Inside104) ||
			PC.IsPointVisible(BesideEntry) || PC.WasPointSeen(BesideEntry))
			return Fail(TEXT("104 exposed while the door was sliding"));
		if (!DoorSettled()) break;
		if (!PC.IsPointVisible(OppositeRoom) || !PC.WasPointSeen(OppositeRoom) || PC.Sight->ConsumeFirstVisit() ||
			!PC.GetSight().CanTrace(Position, Inside104) || PC.MoveToFloor(Inside104))
			return Fail(TEXT("104 door preview exposed the room or hid the entry"));
		if (Run.Step == EStep::OppositeOpening)
		{
			// Seeing the entry and connecting 104 are both distinct from entering it.
			if (!PC.ToggleNearestDoor()) return Fail(TEXT("close unvisited 104"));
			Run.Next(EStep::PreviewClosed);
			break;
		}
		Run.Capture(TEXT("Room104Doorway.png"));
		if (!PC.MoveToFloor(OppositeRoom)) return Fail(TEXT("opposite room inaccessible"));
		Run.Next(EStep::OppositeRoom);
		break;
	case EStep::OppositeRoom:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, OppositeRoom) > 30) return Fail(TEXT("opposite room arrival"));
		Run.Next(EStep::Settle);
		break;
	case EStep::Settle:
		if (Run.Age < .6f) break;
		// This walk-through runs without UTowerRun, so it consumes the event itself.
		if (!PC.Sight->ConsumeFirstVisit() || PC.Sight->ConsumeFirstVisit())
			return Fail(TEXT("104 should give exactly one first visit"));
		if (PC.GetSight().CurrentRoomId() != TEXT("104") || !PC.IsPointVisible(Inside104) ||
			!PC.WasPointSeen(Inside104) || !PC.IsPointVisible(BesideEntry) || !PC.WasPointSeen(BesideEntry))
			return Fail(TEXT("104 sight not restored after crossing"));
		if (bWalkFloor)
		{
			const auto* Link = PC.GetSight().FindLink(TEXT("104"));
			if (!Link || !Link->bConnected || !Link->Interior.IsValid() || !Link->bShowMemory ||
				!Link->Interior->GetActorLocation().Equals(Link->Threshold, .1))
				return Fail(TEXT("104 assembly"));
			Run.Interior104 = Link->Interior;
			Run.Room104 = PC.GetSight().CurrentRoomIndex();
			if (Run.Room104 == INDEX_NONE || !PC.GetSight().AreaName().EndsWith(TEXT("104호")) ||
				PC.GetSight().InLinkedSpace() || PC.IsPointVisible(Deep104) || PC.WasPointSeen(Deep104))
				return Fail(TEXT("104 entrance or rear partition"));
			Run.CameraLocation = Camera->GetCameraLocation() - Position;
			Run.Rotation = Camera->GetCameraRotation();
		}
		Run.Capture(TEXT("Opposite.png"));
		Run.Next(bWalkFloor ? EStep::Walk : EStep::Finish);
		break;
	case EStep::Walk:
		UE_LOG(LogProjectSande, Display, TEXT("Tower walk stop %d from %s to %s interaction=%d visible=%d"),
			Run.Stop, *Position.ToString(), *Stop.Point.ToString(),
			int32(Stop.Action), int32(PC.IsPointVisible(Stop.Point)));
		if (Run.Room104 != INDEX_NONE &&
			((Stop.Point == BeyondLink && !PC.GetSight().InLinkedSpace()) ||
			 (Stop.Point == BeforeLink && PC.GetSight().InLinkedSpace())))
		{
			// The unobstructed threshold is a three-metre walk in both directions.
			if (!PC.IsPointVisible(Stop.Point) ||
				FMath::Abs(PC.RouteLength(Stop.Point) - FVector::Dist2D(Position, Stop.Point)) > 12.)
				return Fail(TEXT("104 link sight or path distance"));
		}
		if (!PC.MoveToFloor(Stop.Point)) return Fail(TEXT("floor route rejected"));
		Run.Next(EStep::Arrive);
		break;
	case EStep::Arrive:
		if (Run.Room104 != INDEX_NONE && Stop.Point != OppositeDoor)
		{
			if (PC.GetSight().CurrentRoomIndex() != Run.Room104 || !PC.IsCameraFollowing() ||
				!Camera->GetCameraRotation().Equals(Run.Rotation, 1.) ||
				FVector::Dist2D(Camera->GetCameraLocation() - Position, Run.CameraLocation) > 175.)
				return Fail(TEXT("104 room identity or camera continuity"));
		}
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, Stop.Point) > 30) return Fail(TEXT("missed floor stop"));
		if (Run.Room104 != INDEX_NONE)
		{
			if (PC.GetSight().InLinkedSpace() != (Stop.Point.X > 1190.))
				return Fail(TEXT("104 link side"));
			if (Stop.Point == OppositeDoor)
			{
				if (PC.GetSight().CurrentRoomIndex() != INDEX_NONE || !PC.IsPointVisible(Inside104) ||
					!PC.IsPointVisible(BeyondLink) || !PC.WasPointSeen(Deep104) ||
					PC.IsPointVisible(Deep104) || PC.MoveToFloor(Deep104))
					return Fail(TEXT("visited 104 should be visible up to the divider"));
				Run.Room104 = INDEX_NONE;
				if (!PC.ToggleNearestDoor()) return Fail(TEXT("close 104 on return"));
				Run.Next(EStep::Closed104);
				break;
			}
			else if (PC.GetSight().InLinkedSpace() && (PC.IsPointVisible(Room105) || PC.MoveToFloor(Room105)))
				return Fail(TEXT("104 shortcut into 105"));
		}
		else if (Stop.Point == Room105 && (PC.IsPointVisible(Deep104) || PC.MoveToFloor(Deep104)))
			return Fail(TEXT("105 shortcut into 104"));
		Run.Next(EStep::Interact);
		break;
	case EStep::Closed104:
		if (!DoorSettled()) break;
		if (PC.IsPointVisible(OppositeRoom) || PC.IsPointVisible(Inside104) || !PC.WasPointSeen(Inside104) ||
			PC.MoveToFloor(BeyondLink) || !PC.Sight->OpenRoom(TEXT("104")))
			return Fail(TEXT("104 closure or scripted reopen"));
		Run.Next(EStep::Reopened104);
		break;
	case EStep::Reopened104:
	{
		if (!DoorSettled()) break;
		const auto* Link = PC.GetSight().FindLink(TEXT("104"));
		if (!Link || !Link->bConnected || Link->Interior != Run.Interior104 || Link->bShowMemory ||
			!PC.WasPointSeen(Deep104) || PC.IsPointVisible(Deep104) || !PC.IsPointVisible(BeyondLink) ||
			!PC.IsPointVisible(OppositeRoom) || !PC.IsPointVisible(Inside104) || !PC.WasPointSeen(Inside104))
			return Fail(TEXT("reopening visited 104 should restore sight up to the divider"));
		Run.Capture(TEXT("Room104Reopened.png"));
		AdvanceRoute();
		break;
	}
	case EStep::Interact:
	{
		if ((Stop.Photo || Stop.Action == EAction::Click102) && Run.Age < .6f) break;
		if (Stop.Photo) Run.Capture(Stop.Photo);
		if (Stop.Action == EAction::Walk)
		{
			AdvanceRoute();
			break;
		}
		if (PC.IsPointVisible(Route[Run.Stop + 1].Point)) return Fail(TEXT("sight through closed door"));
		const bool bClick = Stop.Action == EAction::Click102;
		if (bClick)
		{
			FVector2D Cursor;
			if (!PC.ProjectWorldLocationToScreen(FVector(-190, 0, 75), Cursor)) return Fail(TEXT("project door 102"));
			PC.SimulatedPointer = Cursor;
		}
		PC.InputKey(FInputKeyEventArgs::CreateSimulated(bClick ? EKeys::LeftMouseButton : EKeys::E, IE_Pressed, 1.f));
		Run.Next(EStep::Release);
		break;
	}
	case EStep::Release:
	{
		if (Run.Age < .1f) break;
		const bool bClick = Stop.Action == EAction::Click102;
		PC.InputKey(FInputKeyEventArgs::CreateSimulated(bClick ? EKeys::LeftMouseButton : EKeys::E, IE_Released, 0.f));
		if (bClick) PC.SimulatedPointer = FVector2D(-10000, -10000);
		Run.Next(EStep::WaitForDoor);
		break;
	}
	case EStep::WaitForDoor:
		// Clicking 102 from beyond interaction range first walks the pawn up to the door.
		if (PC.IsMovingOnPath())
		{
			Run.Age = 0.f;
			break;
		}
		if (!DoorSettled()) break;
		if (Stop.Action == EAction::Click102 && FVector::Dist2D(Position, Stop.Point) < 100)
			return Fail(TEXT("door click skipped approach"));
		if (!PC.IsPointVisible(Route[Run.Stop + 1].Point) || PC.IsPointVisible(Route[Run.Stop + 2].Point) ||
			PC.WasPointSeen(Route[Run.Stop + 2].Point))
			return Fail(TEXT("open door should reveal only the entry"));
		AdvanceRoute();
		break;
	case EStep::Finish:
		if (Run.Age < .5f) break;
		Run.Next(EStep::Done);
		if (bWalkFloor) UE_LOG(LogProjectSande, Display, TEXT("TOWER_WALK_FLOOR PASS stops=%d"), Run.Stop);
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_APARTMENT_TEST PASS elapsed=%.2fs"), Run.Elapsed);
		FPlatformMisc::RequestExitWithStatus(false, 0);
		break;
	case EStep::Done:
		break;
	}
}

#endif
