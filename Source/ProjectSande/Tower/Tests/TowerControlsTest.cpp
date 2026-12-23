#include "Tower/TowerPlayerController.h"

#if !UE_BUILD_SHIPPING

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

// Run Lvl_Controls with -game -TowerControlsTest. Add -TowerCapture when using a real RHI.
namespace TowerControlsTest
{
	enum class EStep { Warmup, Pan, Settle, Center, Hover, Detour, Arrival, Cancel, Stopping, Stopped, Redirect, Return, Drag, Orbit, Finish, Done };

	struct FRun
	{
		TWeakObjectPtr<ATowerPlayerController> Owner;
		EStep Step = EStep::Warmup;
		float Age = 0;
		float Elapsed = 0;
		FVector CameraOffset = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FVector StoppedAt = FVector::ZeroVector;
		double MaxDeviation = 0;
		bool bDetourCaptured = false;

		void Next(EStep InStep)
		{
			Step = InStep;
			Age = 0;
		}

		void Capture(const TCHAR* Name) const
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"))) return;
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("AgentTools/Controls");
			IFileManager::Get().MakeDirectory(*Dir, true);
			FScreenshotRequest::RequestScreenshot(Dir / Name, true, false, false, FIntRect(), true);
		}
	};
}

void TickTowerControlsTest(ATowerPlayerController& PC, float DeltaSeconds)
{
	using namespace TowerControlsTest;
	static FRun Run;
	if (Run.Owner.Get() != &PC)
	{
		Run = FRun();
		Run.Owner = &PC;
	}
	if (Run.Step == EStep::Done) return;

	const FVector Start(-400, -280, 0);
	const FVector Goal(450, -280, 0);
	const FVector Position = PC.GetPawn() ? PC.GetPawn()->GetActorLocation() : FVector::ZeroVector;
	auto Fail = [&](const TCHAR* Reason)
	{
		UE_LOG(LogProjectSande, Error, TEXT("TOWER_CONTROLS_TEST FAIL step=%d at=%s reason=%s"),
			static_cast<int32>(Run.Step), *Position.ToString(), Reason);
		Run.Next(EStep::Done);
		FPlatformMisc::RequestExitWithStatus(false, 1);
	};

	Run.Age += DeltaSeconds;
	Run.Elapsed += DeltaSeconds;
	if (Run.Elapsed > 45.f) return Fail(TEXT("timeout"));
	const APlayerCameraManager* Camera = PC.PlayerCameraManager;
	if (!Camera || !PC.GetPawn()) return;
	const FVector Offset = Camera->GetCameraLocation() - Position;
	const bool bRendered = FParse::Param(FCommandLine::Get(), TEXT("TowerCapture"));
	auto Key = [&PC](const FKey& Button, EInputEvent Event)
	{
		PC.InputKey(FInputKeyEventArgs::CreateSimulated(Button, Event, Event == IE_Pressed ? 1.f : 0.f));
	};

	switch (Run.Step)
	{
	case EStep::Warmup:
		if (Run.Age < 2.5f || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(&PC)) break;
		if (FVector::Dist2D(Position, Start) > 25) return Fail(TEXT("unexpected spawn"));
		Run.CameraOffset = Offset;
		Run.Rotation = Camera->GetCameraRotation();
		Run.Capture(TEXT("Startup.png"));
		Key(EKeys::D, IE_Pressed);
		Run.Next(EStep::Pan);
		break;
	case EStep::Pan:
		if (Run.Age < 0.4f) break;
		Key(EKeys::D, IE_Released);
		Run.Next(EStep::Settle);
		break;
	case EStep::Settle:
		if (Run.Age < 0.6f) break;
		if (PC.IsCameraFollowing() || FVector::Dist2D(Offset, Run.CameraOffset) < 50 ||
			FVector::Dist2D(Position, Start) > 25) return Fail(TEXT("free camera pan"));
		Key(EKeys::SpaceBar, IE_Pressed);
		Run.Next(EStep::Center);
		break;
	case EStep::Center:
		if (Run.Age < 1.f) break;
		Key(EKeys::SpaceBar, IE_Released);
		if (!PC.IsCameraFollowing() || FVector::Dist(Offset, Run.CameraOffset) > 20) return Fail(TEXT("camera recenter"));
		if (PC.MoveToFloor(FVector(50000, 0, 0)) || PC.MoveToFloor(FVector(0, -250, 0)) ||
			PC.IsMovingOnPath()) return Fail(TEXT("unreachable target accepted"));
		if (bRendered)
		{
			FVector2D Cursor;
			if (!PC.ProjectWorldLocationToScreen(Goal, Cursor)) return Fail(TEXT("project floor"));
			PC.SimulatedPointer = Cursor;
			Run.Next(EStep::Hover);
			break;
		}
		if (!PC.MoveToFloor(Goal)) return Fail(TEXT("detour request rejected"));
		Run.Next(EStep::Detour);
		break;
	case EStep::Hover:
		if (Run.Age < .25f) break;
		{
			TArray<FVector> Points;
			PC.GetDisplayPath(Points);
			if (PC.IsMovingOnPath() || Points.Num() < 3 || FVector::Dist2D(Points.Last(), Goal) > 10)
				return Fail(TEXT("mouse preview"));
		}
		Run.Capture(TEXT("Preview.png"));
		Key(EKeys::LeftMouseButton, IE_Pressed);
		Run.Next(EStep::Detour);
		break;
	case EStep::Detour:
		Run.MaxDeviation = FMath::Max(Run.MaxDeviation, FMath::Abs(Position.Y - Start.Y));
		if (!Run.bDetourCaptured && Run.Age >= 0.2f)
		{
			if (bRendered) Key(EKeys::LeftMouseButton, IE_Released);
			TArray<FVector> Points;
			PC.GetDisplayPath(Points);
			if (Points.Num() < 3 || FVector::Dist2D(Points.Last(), Goal) > 30) return Fail(TEXT("displayed path"));
			Run.Capture(TEXT("Detour.png"));
			Run.bDetourCaptured = true;
		}
		if (!PC.IsMovingOnPath()) Run.Next(EStep::Arrival);
		break;
	case EStep::Arrival:
		if (Run.Age < 0.8f) break;
		if (Run.MaxDeviation < 240 || FVector::Dist2D(Position, Goal) > 30) return Fail(TEXT("obstacle detour"));
		if (FVector::Dist(Offset, Run.CameraOffset) > 20) return Fail(TEXT("camera follow"));
		if (!PC.MoveToFloor(Start)) return Fail(TEXT("return request rejected"));
		Run.Next(EStep::Cancel);
		break;
	case EStep::Cancel:
		if (FVector::Dist2D(Position, Goal) < 130) break;
		Key(EKeys::RightMouseButton, IE_Pressed);
		Run.Next(EStep::Stopping);
		break;
	case EStep::Stopping:
		Key(EKeys::RightMouseButton, IE_Released);
		Run.StoppedAt = Position;
		Run.Next(EStep::Stopped);
		break;
	case EStep::Stopped:
		if (Run.Age < 0.5f) break;
		if (PC.IsMovingOnPath() || FVector::Dist2D(Position, Run.StoppedAt) > 10) return Fail(TEXT("cancel"));
		if (!PC.MoveToFloor(Goal)) return Fail(TEXT("restart after cancel"));
		Run.Next(EStep::Redirect);
		break;
	case EStep::Redirect:
		if (FVector::Dist2D(Position, Run.StoppedAt) < 30) break;
		if (!PC.IsMovingOnPath() || !PC.MoveToFloor(Start)) return Fail(TEXT("redirect"));
		Run.Next(EStep::Return);
		break;
	case EStep::Return:
		if (PC.IsMovingOnPath()) break;
		if (FVector::Dist2D(Position, Start) > 30) return Fail(TEXT("redirect arrival"));
		PC.SimulatedPointer = FVector2D(400, 300);
		Key(EKeys::MiddleMouseButton, IE_Pressed);
		Run.Next(EStep::Drag);
		break;
	case EStep::Drag:
		if (Run.Age < .1f) break;
		PC.SimulatedPointer = FVector2D(630, 300);
		Key(EKeys::MouseScrollDown, IE_Pressed);
		Run.Next(EStep::Orbit);
		break;
	case EStep::Orbit:
		if (PC.SimulatedPointer.IsSet() && Run.Age > .15f)
		{
			Key(EKeys::MiddleMouseButton, IE_Released);
			PC.SimulatedPointer.Reset();
		}
		if (Run.Age < 1.5f) break;
		Key(EKeys::MouseScrollDown, IE_Released);
		if (FMath::Abs((Camera->GetCameraRotation() - Run.Rotation).GetNormalized().Yaw) < 50 ||
			FMath::Abs(Offset.Size() - Run.CameraOffset.Size()) < 40) return Fail(TEXT("orbit or zoom"));
		Run.Capture(TEXT("Rotated.png"));
		Run.Next(EStep::Finish);
		break;
	case EStep::Finish:
		if (Run.Age < 0.5f || FScreenshotRequest::IsScreenshotRequested()) break;
		UE_LOG(LogProjectSande, Display, TEXT("TOWER_CONTROLS_TEST PASS detour=%.1fcm elapsed=%.2fs"), Run.MaxDeviation, Run.Elapsed);
		Run.Next(EStep::Done);
		FPlatformMisc::RequestExitWithStatus(false, 0);
		break;
	case EStep::Done:
		break;
	}
}

#endif
