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

const FTowerPropPreview& FTowerThrowView::Read(const ATowerPlayerController& PC, FVector Point)
{
	const UTowerRun& Run = *PC.GetRun();
	const FVector Feet = PC.GetNavAgentLocation();
	const uint32 State = PC.GetSight().GetBlockerRevision() + Run.FurnitureRevision;
	const double Now = FPlatformTime::Seconds();
	if (Item != Run.Target || Now >= Until || Revision != State ||
		!At.Equals(Point, .01) || !From.Equals(Feet, .01))
	{
		Item = Run.Target;
		From = Feet;
		At = Point;
		Revision = State;
		Until = Now + .065;
		Value = Run.PreviewThrow(Point);
	}
	return Value;
}

namespace TowerTacticalView
{
	using namespace TowerTactics;
	const FLinearColor Good = FLinearColor::FromSRGBColor(FColor(106, 255, 216));
	const FLinearColor Warning = FLinearColor::FromSRGBColor(FColor(255, 111, 88));
	const FLinearColor Predict = FLinearColor::FromSRGBColor(FColor(251, 199, 115));
	const FLinearColor Water = FLinearColor::FromSRGBColor(FColor(110, 214, 255));

	// The HUD is composited over the sight mask. Every world-space hint must
	// independently reject unseen geometry, including explored and scanned cells.
	struct FOverlay
	{
		AHUD& Hud;
		const ATowerPlayerController& PC;
		float Scale;
		double Z;

		bool Segment(FVector A, FVector B, FLinearColor Tint, float Weight) const
		{
			if (!PC.IsPointVisible(A) || !PC.IsPointVisible(B) || !PC.IsPointVisible((A+B)*.5) ||
				!PC.GetSight().CanTrace(A, B)) return false;
			const FVector Left = Hud.Project(A), Right = Hud.Project(B);
			if (Left.Z <= 0. || Right.Z <= 0.) return false;
			Hud.DrawLine(Left.X, Left.Y, Right.X, Right.Y, Tint, Weight*Scale);
			return true;
		}

		void Marker(FVector Point, bool bValid, FLinearColor Color) const
		{
			Point.Z = Z;
			if (!PC.IsPointVisible(Point)) return;
			const FVector Center = Hud.Project(Point);
			if (Center.Z <= 0.) return;
			for (int32 I = 0; I < 2; ++I)
			{
				const FVector2D Offset = FVector2D(10, I ? 10 : -10) * Scale;
				if (!bValid)
					Hud.DrawLine(Center.X-Offset.X, Center.Y-Offset.Y, Center.X+Offset.X, Center.Y+Offset.Y, Warning, 3*Scale);
				else
				{
					Hud.DrawLine(Center.X-Offset.X, Center.Y, Center.X, Center.Y+Offset.Y, Color, 2*Scale);
					Hud.DrawLine(Center.X+Offset.X, Center.Y, Center.X, Center.Y+Offset.Y, Color, 2*Scale);
				}
			}
		}

		void SoundSource(FVector At, FLinearColor Color) const
		{
			At.Z = Z;
			if (!PC.IsPointVisible(At)) return;
			for (double Radius : {29., 38.})
			{
				for (double Sign : {-1., 1.})
				{
					const FVector Apex = At + FVector(Sign*Radius, 0., 0.);
					for (double Side : {-1., 1.})
						Segment(Apex, At + FVector(Sign*Radius*.82, Side*Radius*.57, 0.), Color, 2.f);
				}
			}
		}

		void Charge(const UTowerEncounter& Enemy) const
		{
			FVector Start, End;
			if (!Enemy.ChargeLine(Start, End)) return;
			// Only the direction previously seen is public. Never aim at the
			// current player position or signal hidden collisions along the lane.
			Start.Z = End.Z = Z;
			const FVector Along = (End-Start).GetSafeNormal2D();
			const FVector Side(-Along.Y, Along.X, 0.);
			const double Length = FVector::Dist2D(Start, End);
			for (double D = 0.; D < Length; D += 25.)
			{
				const FVector A = Start + Along*D, B = Start + Along*FMath::Min(D + 25., Length);
				for (float Offset : {-TowerMotion::ChargeHalfWidth, TowerMotion::ChargeHalfWidth}) Segment(A + Side*Offset, B + Side*Offset, Warning, 2.5f);
				if (D + 25. <= Length && FMath::Fmod(D, 75.) < 1.)
				{
					Segment(A - Side*24., B, Warning, 3.f);
					Segment(A + Side*24., B, Warning, 3.f);
				}
			}
		}

		void Prop(const FTowerPropPreview& Preview, bool bValid) const
		{
			const auto Tone = bValid ? Good : Warning;
			for (int32 I = 1; I < Preview.Points.Num(); ++I)
				if (!Segment(Preview.Points[I-1], Preview.Points[I], Tone, 2.5f)) break;
			FVector At = Preview.End;
			At.Z = Z;
			if (!PC.IsPointVisible(At)) return;
			if (Preview.Radius > 0.f)
			{
				const UTowerSightComponent& Sight = PC.GetSight();
				FVector Previous = At;
				bool bPreviousWet = false;
				for (int32 I = 0; I <= 48; ++I)
				{
					const FVector Ray = FRotator(0., 7.5*I, 0.).Vector();
					const FVector P = Sight.ClipFloorRay(At, Ray, Preview.Radius);
					// An open doorway still contains the spill in its original room.
					bool bWet = true;
					for (int32 Door = 0; Door < Sight.DoorCount() && bWet; ++Door)
						bWet = !TowerProps::Intersects(At, P, Sight.DoorPortal(Door));
					if (bPreviousWet && bWet && FVector::DistSquared2D(Previous, P) < 40.*40.)
						Segment(Previous, P, bValid ? Water : Warning, 2.f);
					Previous = P;
					bPreviousWet = bWet;
				}
			}
			else if (!Preview.Extent.IsNearlyZero())
			{
				const FVector X(Preview.Extent.X, 0., 0.), Y(0., Preview.Extent.Y, 0.);
				for (double Mult : {-1., 1.})
				{
					Segment(At + Mult*X - Y, At + Mult*X + Y, Tone, 2.5f);
					Segment(At + Mult*Y - X, At + Mult*Y + X, Tone, 2.5f);
				}
				for (int32 I = 1; I <= 5; ++I)
				{
					const FVector Cross = At + X*((I-3)/3.);
					Segment(Cross - Y, Cross + Y, Tone, 1.f);
				}
			}
			Marker(At, bValid, Tone);
		}
	};

	const FTowerButton* Hovered(const ATowerPlayerController& PC, const UTowerRun& Run)
	{
		FVector2D Mouse;
		if (!PC.GetMousePosition(Mouse.X, Mouse.Y)) return nullptr;
		for (int32 I = Run.Buttons.Num()-1; I >= 0; --I)
		{
			const FTowerButton& B = Run.Buttons[I];
			if (B.Page == Run.Page && B.Bounds.IsInside(Mouse)) return &B;
		}
		return nullptr;
	}

	void Preview(const FOverlay& Overlay, const UTowerRun& Run, TArray<FVector>& Path,
		FTowerHUDPreview& Q, FTowerThrowView& ThrowView)
	{
		const ATowerPlayerController& PC = Overlay.PC;
		const FVector Feet = PC.GetNavAgentLocation();
		const UTowerEncounter& Enemy = *Run.Foes();
		const FTowerButton* Button = Hovered(PC, Run);
		Q.bQuiet = Run.QuietSteps();
		const auto Sound = [&](FVector Center, float Radius, const TCHAR* Name)
		{
			Q.NoiseOrigin = Center;
			Q.NoiseRadius = Radius;
			Q.NoiseLabel = Name;
		};
		const auto Step = [&](FVector At, bool Quiet)
		{
			const float Reach = Run.FootstepReach(At, Quiet);
			Sound(At, Reach, Reach > StepReach(Quiet) ? TEXT("물 위 발소리") : Quiet ? TEXT("조용한 발걸음") : TEXT("발걸음"));
		};
		if (PC.IsMovingOnPath()) { Step(Feet, Q.bQuiet); return; }
		if (!Run.CanWalk() || Run.Busy())
		{
			Path.Reset();
			Q.NoiseLabel = Enemy.EnemyTurn() ? TEXT("상대 차례") : TEXT("행동 중");
			return;
		}
		const auto CheckCost = [&]()
		{
			const int32 Missing = Q.MoveAP + Q.ActionAP - Run.AP;
			if (Run.InFight() && Missing > 0 && Q.Reason.IsEmpty())
				Q.Reason = FString::Printf(TEXT("%d AP 부족"), Missing);
		};
		const auto Approach = [&](const FTowerApproach& Plan, int32 Extra)
		{
			Q.Walk = Plan.Distance;
			Q.MoveAP = Plan.MoveAP;
			Q.ActionAP = Extra;
			Q.Reason = Plan.Reason;
			Path = Plan.Path;
			Q.bHasRoute = Path.Num() > 1;
			CheckCost();
			if (!Plan.bValid && Q.Reason.IsEmpty()) Q.Reason = TEXT("접근할 수 없습니다");
		};
		const auto Prop = [&](const FTowerPropPreview& P, const TCHAR* Name)
		{
			Q.ActionAP = P.Cost;
			Q.Effect = P.Effect;
			if (!P.bValid && Q.Reason.IsEmpty())
				Q.Reason = P.Reason.IsEmpty() ? FString(TEXT("지금은 사용할 수 없습니다")) : P.Reason;
			CheckCost();
			Q.bCheckDirection = P.bConfirm && !Q.bConfirm;
			if (P.Noise > 0.f && PC.IsPointVisible(P.End)) Overlay.Prop(P, Q.Reason.IsEmpty());
			if (Q.Reason.IsEmpty()) Sound(P.End, P.Noise, Name);
		};
		if (Button || Run.Target != ETowerItem::None || Run.FixtureAim != INDEX_NONE) Path.Reset();
		if (Run.Target != ETowerItem::None)
		{
			Q.NoiseLabel = TEXT("착지점 선택");
			FVector Point;
			if (Button) return;
			const FTowerItem& Item = TowerItems::Info(Run.Target);
			if (Run.bThrowing)
			{
				Q.Title = FString(Item.Title) + TEXT(" 던지기");
				Q.Verb = TEXT("투척");
				if (!PC.CursorFloor(Point))
				{
					Q.ActionAP = Run.InFight() ? TowerItems::ThrowCost : 0;
					Q.Reason = TEXT("보이는 빈 바닥을 선택하세요");
					return;
				}
				const FTowerPropPreview& Throw = ThrowView.Read(PC, Point);
				Run.QuoteThrow(Point, Throw);
				Prop(Throw, Item.Title);
				return;
			}
			if (Run.Target != ETowerItem::Chalk && PC.CursorFloor(Point) && FVector::DistSquared2D(Feet, Point) <= 800.*800.)
				Sound(Point, AlarmReach, Item.Title);
			return;
		}
		const bool bWalker = Enemy.Walker() && !Enemy.Walker()->IsHidden() && PC.IsPointVisible(Enemy.Walker()->GetActorLocation());
		if (Button && Button->Action == ETowerAction::Shove && Run.FixtureAim == INDEX_NONE)
		{
			Q.Title = Q.Verb = TEXT("밀치기");
			Q.ActionAP = ShoveCost;
			if (!bWalker) { Q.Reason = TEXT("보이는 대상이 없습니다"); return; }
			const FTowerPushPreview Push = Enemy.PreviewShove();
			Enemy.RememberShovePreview(Push);
			Q.Reason = Push.Reason;
			CheckCost();
			if (!Push.bValid && Q.Reason.IsEmpty()) Q.Reason = TEXT("밀어낼 수 없습니다");
			const bool bClear = Q.Reason.IsEmpty();
			if (Push.bValid)
			{
				FVector A = Push.Start, B = Push.End;
				A.Z = B.Z = Overlay.Z;
				const FVector Dir = (B-A).GetSafeNormal2D();
				const double Distance = FVector::Dist2D(A, B);
				for (double D = 0; D < Distance; D += 20.)
					if (!Overlay.Segment(A + Dir*D, A + Dir*FMath::Min(D+15., Distance), bClear ? Predict : Warning, 3.f)) break;
				if (PC.IsPointVisible(B))
				{
					Overlay.Marker(B, bClear, Predict);
					Q.Effect = FString::Printf(TEXT("%.1f m   %s   피해 %d%s"), Distance*.01, *Push.Obstacle,
						Push.Damage, Push.bKnockdown ? TEXT("   넘어짐") : TEXT(""));
					Q.bShoveImpact = bClear && Push.bCollisionNoise;
					if (Q.bShoveImpact) Sound(B, 1000.f, TEXT("밀치기 6 m · 충돌"));
					else if (bClear) Sound(Feet, ShoveNoise, TEXT("밀치기"));
				}
			}
			else Overlay.Marker(Enemy.Walker()->GetActorLocation(), false, Warning);
			return;
		}
		if (Run.FixtureAim == INDEX_NONE && (Button ? Button->Action == ETowerAction::Attack : Run.bHoverEnemy))
		{
			Path.Reset();
			Q.Title = Q.Verb = TEXT("근접 공격");
			Q.ActionAP = Run.InFight() ? AttackCost : 0;
			const FTowerAttackPlan& Attack = Run.AttackPreview();
			if (!bWalker || Enemy.Walker() != Attack.Enemy.Get()) { Q.Reason = TEXT("공격할 대상이 없습니다"); return; }
			Approach(Attack, Attack.AttackAP);
			Q.Title = FString::Printf(TEXT("%s    배회자  %d / 60"), Attack.bFree ? TEXT("선제공격") : TEXT("근접 공격"), Enemy.WalkerHP());
			Q.Verb = TEXT("공격");
			Q.bQuiet = Q.bQuiet || Attack.bFree;
			if (Q.Reason.IsEmpty())
			{
				Q.Effect = TEXT("예상 피해 20");
				Sound(Q.bHasRoute ? Attack.Destination : Feet, StrikeNoise, TEXT("타격음"));
			}
			else if (!Q.bHasRoute) Overlay.Marker(Enemy.Walker()->GetActorLocation(), false, Warning);
			return;
		}
		const bool bUse = Button && Button->Action == ETowerAction::Interact;
		const FTowerSpotPlan& Plan = Run.SpotPreview();
		const int32 Id = Run.FixtureAim != INDEX_NONE ? Run.FixtureAim : Button && !bUse ? INDEX_NONE : Plan.SpotId;
		if (Run.SpotVisible(Id))
		{
			Path.Reset();
			const FTowerSpot& Spot = Run.Spots[Id];
			if (Plan.SpotId == Id) Approach(Plan, Plan.ActionAP);
			else Q.ActionAP = Run.ActionCost(Id);
			Q.Title = Run.SpotText(Id);
			Q.Verb = TEXT("조작");
			if (Spot.Type == ETowerSpot::Fixture)
			{
				Q.bConfirm = Run.FixtureAim != INDEX_NONE;
				Prop(Run.PreviewFixture(Id), TEXT("가구"));
			}
			else if (Spot.Type == ETowerSpot::Switch) Sound(Spot.SoundOrigin(), AlarmReach, TEXT("비상벨"));
			CheckCost();
			return;
		}
		if (Run.InFight() && (!Button || bUse))
		{
			const UTowerSightComponent& Sight = PC.GetSight();
			const int32 Door = bUse ? Sight.NearestDoor() : PC.CursorDoor();
			if (Door != INDEX_NONE)
			{
				const FVector Face = Sight.DoorFace(Sight.DoorPortal(Door), Feet);
				if (!PC.IsPointVisible(Face)) { Path.Reset(); return; }
				Q.Title = Q.Verb = TEXT("문 조작");
				Q.ActionAP = 1;
				if (Sight.DoorMoving(Door))
				{
					Path.Reset();
					Q.Reason = TEXT("문이 움직이고 있습니다");
				}
				else if (Sight.NearestDoor() == Door)
				{
					Path.Reset();
					FString Hint;
					FVector Anchor;
					if (!Sight.GetDoorHint(Anchor, Hint)) Q.Reason = TEXT("문턱을 비워 주세요");
					else Q.Title = Hint;
				}
				else if (Path.Num() > 1 && FVector::Dist2D(Path.Last(), Sight.Approach(Door)) <= 35.)
				{
					Q.bHasRoute = true;
					for (int32 I = 1; I < Path.Num(); ++I) Q.Walk += float(FVector::Dist2D(Path[I-1], Path[I]));
					Q.MoveAP = Run.PathCost(Q.Walk);
				}
				else
				{
					Path.Reset();
					Q.Reason = TEXT("문 앞으로 접근할 수 없습니다");
				}
				CheckCost();
				if (Q.Reason.IsEmpty()) Sound(Face, DoorNoise, TEXT("문 조작"));
				return;
			}
		}
		if (Button)
		{
			if (Button->Action == ETowerAction::Flash) Sound(Feet, FlashNoise, TEXT("손전등"));
			else if (Button->Action == ETowerAction::Sneak) Step(Feet, !Run.bSneaking);
			else Q.NoiseLabel = Button->bEnabled ? TEXT("소음 없음") : TEXT("사용 불가");
			return;
		}
		Q.bHasRoute = Path.Num() > 1;
		if (Q.bHasRoute && Run.InFight())
		{
			Q.Title = Q.bQuiet ? TEXT("조용히 걷기") : TEXT("보통 걸음");
			Q.Reason = PC.MoveFailure();
			for (int32 I = 1; I < Path.Num(); ++I) Q.Walk += float(FVector::Dist2D(Path[I-1], Path[I]));
			Q.MoveAP = Run.PathCost(Q.Walk);
			CheckCost();
		}
		else if (!Q.bHasRoute)
		{
			Q.Reason = PC.MoveFailure();
			FVector Point;
			if (!Q.Reason.IsEmpty() && PC.CursorFloor(Point))
			{
				Q.Title = TEXT("이동");
				Overlay.Marker(Point, false, Warning);
			}
		}
		if (Q.Reason.IsEmpty()) Step(Q.bHasRoute ? Path.Last() : Feet, Q.bQuiet);
	}
}

void ATowerHUD::DrawTactics(const ATowerPlayerController& PC, float Scale, TArray<FVector>& Path, FTowerHUDPreview& Quote)
{
	using namespace TowerTactics;
	const UTowerRun& Run = *PC.GetRun();
	const UTowerEncounter& Foes = *Run.Foes();
	const UTowerSightComponent& Sight = PC.GetSight();
	const double GroundZ = PC.GetNavAgentLocation().Z + 3.;
	const TowerTacticalView::FOverlay Overlay{*this, PC, Scale, GroundZ};
	Overlay.Charge(Foes);
	TowerTacticalView::Preview(Overlay, Run, Path, Quote, ThrowView);
	const FLinearColor Noise = FLinearColor::FromSRGBColor(FColor(255, 153, 67));
	if (Quote.NoiseRadius > 0.f && Quote.Reason.IsEmpty() &&
		(!Quote.Title.IsEmpty() || Run.Target != ETowerItem::None || PC.TacticalView()))
	{
		Overlay.SoundSource(Quote.NoiseOrigin, Noise);
		if (Quote.bShoveImpact) Overlay.SoundSource(PC.GetNavAgentLocation(), Noise);
	}
	if (!PC.TacticalView()) return;
	const FLinearColor Hit = FLinearColor::FromSRGBColor(FColor(255, 103, 99));
	const FLinearColor Detect = FLinearColor::FromSRGBColor(FColor(248, 224, 113));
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

	if (Quote.bShoveImpact) Arc(PC.GetNavAgentLocation(), ShoveNoise, Noise, 0., 360., true);
	if (Quote.NoiseRadius > 0.f) Arc(Quote.NoiseOrigin, Quote.NoiseRadius, Noise, 0., 360., true);
	const FString Caption = Quote.NoiseRadius > 0.f
		? FString::Printf(TEXT("%s   /   최대 소음 %.1f m"), *Quote.NoiseLabel, Quote.NoiseRadius * .01)
		: (Quote.NoiseLabel.IsEmpty() ? FString(TEXT("소음 예측 없음")) : Quote.NoiseLabel);
	const FVector2D Top(Canvas->SizeX - 294*Scale, Canvas->SizeY - 155*Scale);
	DrawRect(FLinearColor(.012f, .023f, .033f, .94f), Top.X, Top.Y, 268*Scale, 33*Scale);
	DrawRect(Noise, Top.X, Top.Y, 3*Scale, 33*Scale);
	FCanvasTextItem Label(Top + FVector2D(134, 16.5)*Scale, FText::FromString(Caption),
		FSlateFontInfo(UEngine::GetLargeFont(), 11.f*Scale, TEXT("Bold")), Noise);
	Label.bCentreX = Label.bCentreY = true;
	Canvas->DrawItem(Label);
}
