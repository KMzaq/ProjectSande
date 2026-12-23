#include "TowerHUD.h"
#include "TowerEncounter.h"
#include "TowerPlayerController.h"
#include "TowerRun.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/SlateFontInfo.h"

namespace TowerTacticalView
{
	struct FNoisePreview
	{
		FVector Center;
		float Radius;
		const TCHAR* Action;
	};

	// Only use information available to the player. Never probe which hidden
	// monsters would hear this, or run pathfinding from the HUD.
	FNoisePreview Preview(const ATowerPlayerController& PC, const UTowerRun& Run, const TArray<FVector>& Path)
	{
		using namespace TowerTactics;
		const FVector Feet = PC.GetNavAgentLocation();
		const auto Step = [&Run](FVector At)
		{
			return FNoisePreview{At, StepReach(Run.QuietSteps()), Run.QuietSteps() ? TEXT("조용한 발걸음") : TEXT("발걸음")};
		};
		if (PC.IsMovingOnPath()) return Step(Feet);
		if (!Run.CanWalk()) return {Feet, 0.f, TEXT("상대 차례")};

		FVector2D Mouse;
		const FTowerButton* Button = nullptr;
		if (PC.GetMousePosition(Mouse.X, Mouse.Y))
		{
			for (int32 I = Run.Buttons.Num()-1; I >= 0; --I)
			{
				const FTowerButton& B = Run.Buttons[I];
				if (B.Page == Run.Page && B.Bounds.IsInside(Mouse)) { Button = &B; break; }
			}
		}
		if (Run.Target != ETowerItem::None)
		{
			if (Run.Target == ETowerItem::Chalk) return {Feet, 0.f, TEXT("분필")};
			FVector Ground;
			if (Button || !PC.CursorFloor(Ground) || FVector::DistSquared2D(Feet, Ground) > 800.*800.)
				return {Feet, 0.f, TEXT("배치할 바닥 선택")};
			return {Ground, AlarmReach, TowerItems::Info(Run.Target).Title};
		}
		if (Button && !Button->bEnabled) return {Feet, 0.f, TEXT("사용 불가")};
		if (Button && Button->Action == ETowerAction::Shove) return {Feet, ShoveNoise, TEXT("밀치기")};
		if (Button && Button->Action == ETowerAction::Flash) return {Feet, FlashNoise, TEXT("손전등")};
		if (Button && Button->Action == ETowerAction::Guard) return {Feet, 0.f, TEXT("방어")};
		if (Button && Button->Action == ETowerAction::Sneak)
			return {Feet, StepReach(!Run.bSneaking), Run.bSneaking ? TEXT("보통 걸음 전환") : TEXT("조용히 걷기 전환")};
		if (Button ? Button->Action == ETowerAction::Attack : Run.bHoverEnemy)
		{
			if (Run.Foes()->CanApproachStrike()) return {Feet, QuietStepNoise, TEXT("기습 접근")};
			if (Run.Foes()->CanStrike()) return {Feet, StrikeNoise, TEXT("근접 공격")};
			return {Feet, 0.f, TEXT("공격 불가")};
		}
		const bool bInteract = Button && Button->Action == ETowerAction::Interact;
		const int32 Spot = bInteract ? (Button->Index == INDEX_NONE ? Run.Nearest() : Button->Index) : Run.Hover;
		if ((!Button || bInteract) && Run.SpotVisible(Spot) && Run.Spots[Spot].Type == ETowerSpot::Switch)
			return {Run.Spots[Spot].Ground + FVector(100, 0, 0), AlarmReach, TEXT("비상벨")};
		if (Run.InFight() && (!Button || bInteract) && Spot == INDEX_NONE)
		{
			const UTowerSightComponent& Sight = PC.GetSight();
			const int32 Door = bInteract ? Sight.NearestDoor() : PC.CursorDoor();
			if (Door != INDEX_NONE)
			{
				const FBox2D& Portal = Sight.DoorPortal(Door);
				FVector Center(Portal.GetCenter(), 0.);
				Center.X += (Feet.X < Center.X ? -1. : 1.) * (Portal.GetExtent().X + 2.);
				return {Center, DoorNoise, TEXT("문 조작")};
			}
		}
		return Step(!Button && Path.Num() > 1 ? Path.Last() : Feet);
	}
}

void ATowerHUD::DrawTactics(const ATowerPlayerController& PC, float Scale, const TArray<FVector>& Path)
{
	using namespace TowerTactics;
	const UTowerRun& Run = *PC.GetRun();
	const UTowerEncounter& Foes = *Run.Foes();
	const UTowerSightComponent& Sight = PC.GetSight();
	const FLinearColor Hit = FLinearColor::FromSRGBColor(FColor(255, 103, 99));
	const FLinearColor Detect = FLinearColor::FromSRGBColor(FColor(248, 224, 113));
	const FLinearColor Noise = FLinearColor::FromSRGBColor(FColor(255, 153, 67));
	const double GroundZ = PC.GetNavAgentLocation().Z + 3.;
	auto Segment = [&](FVector A, FVector B, FLinearColor Tint, float Weight)
	{
		// No joining across a dark corner, even if the endpoints are visible.
		if (!PC.IsPointVisible((A+B)*.5) || !Sight.CanTrace(A, B)) return;
		const FVector Start = Project(A), End = Project(B);
		if (Start.Z > 0. && End.Z > 0.) DrawLine(Start.X, Start.Y, End.X, End.Y, Tint, Weight*Scale);
	};
	auto Arc = [&](FVector Origin, float Radius, FLinearColor Tint, double Yaw, double Sweep, bool bDotted)
	{
		Origin.Z = GroundZ;
		if (!PC.IsPointVisible(Origin)) return;
		// Keep the chord shorter than the corner-gap rejection threshold,
		// including for a 30 m alarm. Use an even count for dashed rings.
		const int32 Pairs = FMath::CeilToInt(FMath::DegreesToRadians(Sweep) * Radius / 200.);
		const int32 Count = FMath::Max(Sweep < 359. ? 40 : 64, 2*Pairs);
		FVector Previous = Origin;
		bool bPreviousVisible = false;
		for (int32 I = 0; I <= Count; ++I)
		{
			const FVector Ray = FRotator(0., Yaw + Sweep * I / Count, 0.).Vector();
			const FVector Edge = Sight.ClipFloorRay(Origin, Ray, Radius);
			const bool bVisible = PC.IsPointVisible(Edge);
			if (bVisible && bPreviousVisible && (!bDotted || I % 2) && FVector::DistSquared2D(Edge, Previous) < 110.*110.)
				Segment(Previous, Edge, Tint, bDotted ? 2.5f : 1.7f);
			Previous = Edge;
			bPreviousVisible = bVisible;

			// Radial sides of the patrol cone, excluding its close-contact circle.
			if (Sweep < 180. && !bDotted && (I == 0 || I == Count))
			{
				const double Limit = FVector::Dist2D(Origin, Edge);
				for (double D = NearRange; D < Limit; D += 32.)
				{
					const FVector A = Origin + Ray * D, B = Origin + Ray * FMath::Min(D+24., Limit);
					if (PC.IsPointVisible(A) && PC.IsPointVisible(B)) Segment(A, B, Tint, 1.5f);
				}
			}
		}
	};
	auto Visible = [&PC](const AActor* Actor)
	{
		return Actor && !Actor->IsHidden() && PC.IsPointVisible(Actor->GetActorLocation());
	};
	if (const AActor* Walker = Foes.Walker(); Visible(Walker))
	{
		const FVector At = Walker->GetActorLocation();
		if (Foes.WalkerJoined()) Arc(At, PursuitRange, Detect, 0., 360., false);
		else
		{
			const double Facing = Walker->GetActorRotation().Yaw;
			const double Half = FMath::RadiansToDegrees(FMath::Acos(double(SightDot)));
			if (!Run.InFight())
			{
				FLinearColor Alert = Detect;
				Alert.A = .6f;
				Arc(At, PatrolRange, Alert, Facing-Half, 2.*Half, true);
			}
			Arc(At, SightRange, Detect, Facing-Half, 2.*Half, false);
			Arc(At, NearRange, Detect, Facing+Half, 360.-2.*Half, false);
		}
		if (!Foes.StunTurns()) Arc(At, HitRange, Hit, 0., 360., false);
	}
	if (const AActor* Listener = Foes.Listener(); Visible(Listener) && !Foes.IsLured())
	{
		// Detection and melee use the same radius for this creature.
		Arc(Listener->GetActorLocation(), ListenerRange, Hit, 0., 360., false);
		Arc(Listener->GetActorLocation(), ListenerRange, Detect, 0., 360., true);
	}

	const auto Preview = TowerTacticalView::Preview(PC, Run, Path);
	if (Preview.Radius > 0.f) Arc(Preview.Center, Preview.Radius, Noise, 0., 360., true);
	const FString Caption = Preview.Radius > 0.f
		? FString::Printf(TEXT("%s   /   최대 소음 거리 %.1f m"), Preview.Action, Preview.Radius * .01)
		: FString(Preview.Action);
	const FVector2D Top(Canvas->SizeX - 294*Scale, Canvas->SizeY - 155*Scale);
	DrawRect(FLinearColor(.012f, .023f, .033f, .94f), Top.X, Top.Y, 268*Scale, 33*Scale);
	DrawRect(Noise, Top.X, Top.Y, 3*Scale, 33*Scale);
	FCanvasTextItem Label(Top + FVector2D(134, 16.5)*Scale, FText::FromString(Caption),
		FSlateFontInfo(UEngine::GetLargeFont(), 11.f*Scale, TEXT("Bold")), Noise);
	Label.bCentreX = Label.bCentreY = true;
	Canvas->DrawItem(Label);
}
