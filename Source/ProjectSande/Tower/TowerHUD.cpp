#include "TowerHUD.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "TowerRun.h"
#include "WorldScanComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/SlateFontInfo.h"

void DrawTowerPanels(AHUD& Hud, UCanvas* Surface, UTowerRun& Run, float S, FVector2D Mouse);
void DrawTowerField(AHUD& Hud, UCanvas* Surface, ATowerPlayerController& PC, UTowerRun& Run, float S,
	FVector2D Mouse, const FTowerHUDPreview& Quote);

namespace
{
	const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(10, 20, 26, 225));
	const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(109, 255, 220));
	const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(226, 240, 242));
	const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(255, 182, 87));

	void Label(UCanvas* Surface, const FString& Text, float X, float Y, float Size,
		FLinearColor Color, bool bBold = false, bool bCenter = false)
	{
		const FSlateFontInfo Font(UEngine::GetLargeFont(), Size, bBold ? TEXT("Bold") : TEXT("Regular"));
		FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X), FMath::RoundToFloat(Y)), FText::FromString(Text), Font, Color);
		Item.bCentreX = bCenter;
		Item.bCentreY = true;
		Surface->DrawItem(Item);
	}
}

void ATowerHUD::DrawHUD()
{
	Super::DrawHUD();
	ATowerPlayerController* PC = Cast<ATowerPlayerController>(PlayerOwner);
	if (!PC || !PC->GetPawn() || !Canvas) return;
	const float Scale = FMath::Min(Canvas->SizeX / 1440.f, Canvas->SizeY / 810.f);
	if (Scale <= 0.f) return;
	UTowerRun& Run = *PC->GetRun();
	if (!Run.bThrowing) ThrowView.Item = ETowerItem::None;
	FTowerHUDPreview Quote;
	if (Run.Enabled)
	{
		if (UWorldScanComponent* Scanner = PC->GetWorldScan(); Run.Page == ETowerPage::Explore && Scanner && Scanner->IsScanning())
		{
			Scanner->bReducedEffects = Run.bReduced;
			Scanner->DrawScanOnCanvas(Canvas);
		}
		// The action under the pointer belongs to the controls seen last frame.
		if (Run.Page == ETowerPage::Explore && !Run.InTransition()) DrawNavigation(*PC, Scale, Quote);
		Run.Buttons.Reset();
		FVector2D Mouse(-1,-1);
		PC->GetMousePosition(Mouse.X, Mouse.Y);
		if (Run.Page == ETowerPage::Explore)
		{
			DrawTowerField(*this, Canvas, *PC, Run, Scale, Mouse, Quote);
		}
		else DrawTowerPanels(*this, Canvas, Run, Scale, Mouse);
		return;
	}
	DrawNavigation(*PC, Scale, Quote);
	if (PC->ShowHints()) DrawControls(*PC, Scale);
}

void ATowerHUD::DrawNavigation(const ATowerPlayerController& Controller, float Scale, FTowerHUDPreview& Quote)
{
	const FVector Feet = Controller.GetNavAgentLocation();
	const auto Screen = [this, Feet](FVector Point)
	{
		// Navigation points sit one voxel above the visible tiles in this flat test level.
		Point.Z = Feet.Z + 2;
		return FVector2D(Project(Point));
	};
	const auto Stroke = [this, Scale](FVector2D A, FVector2D B, FLinearColor Color, float Thickness)
	{
		DrawLine(A.X, A.Y, B.X, B.Y, Ink, (Thickness + 2.f) * Scale);
		DrawLine(A.X, A.Y, B.X, B.Y, Color, Thickness * Scale);
	};
	const auto Ring = [this, &Screen, Scale](FVector Center, float Radius, FLinearColor Color, bool bHero)
	{
		const FVector2D Origin = Screen(Center);
		// Layer the outline behind the entire ring, leaving the character's legs unobstructed.
		for (int32 Layer = 0; Layer < 2; ++Layer)
		{
			for (int32 Index = 0; Index < 48; ++Index)
			{
				if (Index % 12 < 2) continue;
				const FVector2D A = Screen(Center + FVector::ForwardVector.RotateAngleAxis(Index * 7.5f, FVector::UpVector) * Radius);
				const FVector2D B = Screen(Center + FVector::ForwardVector.RotateAngleAxis((Index + 1) * 7.5f, FVector::UpVector) * Radius);
				if (bHero && A.Y < Origin.Y && FMath::Abs(A.X - Origin.X) < (Origin.Y - A.Y) * .85) continue;
				DrawLine(A.X, A.Y, B.X, B.Y, Layer ? Color : Ink, (Layer ? 2.f : 3.4f) * Scale);
			}
		}
	};

	TArray<FVector> Points;
	Controller.GetDisplayPath(Points);
	const UTowerRun& Run = *Controller.GetRun();
	if (Run.Enabled) DrawTactics(Controller, Scale, Points, Quote);
	Ring(Feet, 43.f, Mint, true);
	if (Points.Num() > 1)
	{
		const bool bActive = Controller.IsMovingOnPath();
		const bool bPricing = Run.InFight();
		const FLinearColor Color = bActive ? Mint : Ice;
		const double Base = bPricing ? Run.BaseRemaining() / TowerTactics::Rate(Run.bSneaking) : BIG_NUMBER;
		double Length = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector Start = Points[Index - 1];
			const FVector End = Points[Index];
			const double Segment = FVector::Dist2D(Start, End);
			const FVector Direction = (End - Start).GetSafeNormal2D();
			// Clip each leg independently, retaining the exact resource boundary at turns.
			const double Begin = FMath::Max(Length, 43.);
			const double Finish = Length + Segment;
			const double Solid = FMath::Min(Base, Finish);
			if (Solid > Begin)
			{
				Stroke(Screen(Start + Direction * (Begin-Length)), Screen(Start + Direction * (Solid-Length)),
					Mint, bActive ? 3.f : 2.25f);
			}
			for (double From = FMath::Max(Begin, Base); From < Finish; From += 29.)
			{
				const double Tail = FMath::Min(From + 16., Finish);
				const bool bBeyond = !bActive && Run.PathCost(float(Tail)) + Quote.ActionAP > Run.AP;
				Stroke(Screen(Start + Direction * (From-Length)), Screen(Start + Direction * (Tail-Length)),
					bBeyond ? Amber : Color, bActive ? 3.f : 2.25f);
			}
			Length += Segment;
		}
		// Moving already reserves its AP. Only price a proposed route.
		if (Length > 55.0 || Quote.bHasRoute)
		{
			const bool bFail = !Quote.Reason.IsEmpty();
			const FLinearColor Tone = bFail ? Amber : Color;
			const FVector2D End = Screen(Points.Last());
			if (bFail)
			{
				for (float Side : {-1.f,1.f})
				{
					const FVector2D Delta = FVector2D(10, Side*10)*Scale;
					Stroke(End-Delta, End+Delta, Tone, 3.f);
				}
			}
			else Ring(Points.Last(), 23.f, Tone, false);
			const FVector2D Approach = End - Screen(Points[Points.Num()-2]);
			FString Caption = FString::Printf(TEXT("%.1f m"), Length * .01);
			const float HalfWidth = 38.f * Scale;
			const float X = FMath::Clamp(float(End.X), HalfWidth, Canvas->SizeX - HalfWidth);
			const float Top = (Run.InFight() ? 150.f : 14.f) * Scale;
			const float Bottom = Canvas->SizeY - (Run.InFight() ? 175.f : 14.f) * Scale;
			const bool Below = End.Y < Top + 40*Scale || (Approach.Y > 0 && End.Y < Bottom - 40*Scale);
			const float Y = FMath::Clamp(float(End.Y) + (Below ? 40 : -40)*Scale, Top, Bottom);
			DrawRect(Ink, X - HalfWidth, Y - 12 * Scale, 2 * HalfWidth, 24 * Scale);
			Label(Canvas, Caption, X, Y, 11 * Scale, Tone, true, true);
		}
	}

	if (Controller.GetBlockedFeedback() > 0.f)
	{
		const float X = Canvas->SizeX * .5f, Y = Canvas->SizeY * .82f;
		DrawRect(Ink, X - 96 * Scale, Y - 17 * Scale, 192 * Scale, 34 * Scale);
		Label(Canvas, TEXT("이동할 수 없는 위치"), X, Y, 12 * Scale, Amber, true, true);
	}
}

void ATowerHUD::DrawControls(const ATowerPlayerController& Controller, float S)
{
	// Keep the centre clear. The key strip is drawn on the HUD so it never consumes a click.
	const float X = 28 * S, Y = 26 * S;
	DrawRect(Ink, X, Y, 207*S, 57*S);
	DrawRect(Mint, X, Y, 3*S, 57*S);
	for (int32 I = 0; I < 3; ++I)
	{
		DrawRect(Mint, X + (17 + I*7)*S, Y + (23 - I*5)*S, 4*S, (16 + I*5)*S);
	}
	Label(Canvas, TEXT("T O W E R"), X+49*S, Y+18*S, 13*S, Ice, true);
	const UTowerSightComponent& Sight = Controller.GetSight();
	Label(Canvas, Sight.AreaName(), X+49*S, Y+39*S, 10*S, Mint);
	Label(Canvas, Sight.HasFloor() ? TEXT("v0.02") : TEXT("v0.01"), X+156*S, Y+18*S, 10*S, Ice);

	FString Hint;
	FVector Anchor;
	FVector2D Position;
	if (Sight.GetDoorHint(Anchor, Hint) && Controller.ProjectWorldLocationToScreen(Anchor, Position))
	{
		const float W = 70*S;
		const FVector Feet = Project(Controller.GetNavAgentLocation());
		const FVector Head = Project(Controller.GetNavAgentLocation() + FVector(0, 0, 190));
		float Top = Position.Y - 32*S;
		if (FMath::Abs(Position.X - Feet.X) < W + 45*S && Top + 38*S > Head.Y && Top < Feet.Y + 54*S)
		{
			// From the other side, place the prompt below the door, clear of the player.
			Anchor.Z = 0.;
			const FVector Base = Project(Anchor);
			Position.X = Base.X;
			Top = FMath::Max(float(Base.Y) + 12*S, float(Feet.Y) + 54*S);
		}
		const float Left = Position.X - W;
		DrawRect(Ink, Left, Top, W*2, 31*S);
		DrawRect(Amber, Left, Top, 3*S, 31*S);
		Label(Canvas, Hint, Position.X, Top + 15*S, 11*S, Amber, true, true);
	}

	if (!Controller.IsCameraFollowing())
	{
		DrawRect(Ink, Canvas->SizeX - 208*S, Y, 180*S, 36*S);
		Label(Canvas, TEXT("자유 시점    SPACE  복귀"), Canvas->SizeX-118*S, Y+18*S, 11*S, Amber, true, true);
	}

	struct FControl { const TCHAR* Input; const TCHAR* Action; int32 KeyWidth; int32 Width; };
	static constexpr FControl Controls[] = {
		{TEXT("LMB"), TEXT("이동"), 42, 108}, {TEXT("RMB"), TEXT("정지"), 42, 108},
		{TEXT("WASD"), TEXT("시점 이동"), 56, 152}, {TEXT("MMB"), TEXT("드래그 회전"), 46, 157},
		{TEXT("휠"), TEXT("확대 / 축소"), 26, 133}, {TEXT("SPACE"), TEXT("복귀"), 58, 122},
		{TEXT("H"), TEXT("숨기기"), 23, 94}, {TEXT("E"), TEXT("문 열기 / 닫기"), 23, 143}
	};
	float Width = 0;
	const auto Keys = MakeArrayView(Controls).Left(UE_ARRAY_COUNT(Controls) - (Sight.HasFloor() ? 0 : 1));
	for (const FControl& Item : Keys) Width += Item.Width * S;
	float Left = (Canvas->SizeX - Width) * .5f;
	const float Base = Canvas->SizeY - 48*S;
	DrawRect(Ink, Left - 6*S, Base - 24*S, Width + 12*S, 48*S);
	for (const FControl& Item : Keys)
	{
		DrawRect(FLinearColor(.055f, .091f, .1f, 1), Left + 8*S, Base - 11*S, Item.KeyWidth*S, 22*S);
		Label(Canvas, Item.Input, Left+(8+Item.KeyWidth*.5f)*S, Base, 10*S, Mint, true, true);
		Label(Canvas, Item.Action, Left+(17+Item.KeyWidth)*S, Base, 11*S, Ice);
		Left += Item.Width*S;
	}
}
