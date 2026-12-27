#include "TowerRun.h"
#include "TowerHUD.h"
#include "TowerEncounter.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerTactics.h"
#include "GameFramework/HUD.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/SlateFontInfo.h"

namespace TowerField
{
	const FLinearColor Panel = FLinearColor::FromSRGBColor(FColor(8, 18, 25, 232));
	const FLinearColor Key = FLinearColor::FromSRGBColor(FColor(38, 58, 66));
	const FLinearColor White = FLinearColor::FromSRGBColor(FColor(241, 242, 229));
	const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(167, 192, 196));
	const FLinearColor Sea = FLinearColor::FromSRGBColor(FColor(112, 251, 212));
	const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255, 196, 105));
	const FLinearColor Coral = FLinearColor::FromSRGBColor(FColor(255, 114, 99));
	const FLinearColor Lilac = FLinearColor::FromSRGBColor(FColor(207, 163, 255));
	constexpr float CombatHalfWidth = 416;
	constexpr float SneakWidth = 176;
	constexpr float CommandHalfWidth = (SneakWidth + 4 + 564) / 2;

	// Use the same Slate glyph metrics for Korean labels as the canvas draw.
	struct FCaption : FCanvasTextItem
	{
		using FCanvasTextItem::FCanvasTextItem;
		using FCanvasTextItem::GetTextSize;
	};

	struct FView
	{
		AHUD& Hud;
		UCanvas* Surface;
		ATowerPlayerController& PC;
		UTowerRun& Run;
		UTowerEncounter& Foes;
		float S, W, H;
		FVector2D Mouse;
		TArray<FBox2D, TInlineAllocator<24>> Occupied;
		bool bShowWalker = false;
		bool bShowListener = false;
		bool bCanAttack = false;
		bool bTacticalView = false;

		void Rect(float X, float Y, float Width, float Height, FLinearColor Color)
		{
			Hud.DrawRect(Color, X*S, Y*S, Width*S, Height*S);
		}

		void Line(FVector2D A, FVector2D B, FLinearColor Color, float Weight)
		{
			Hud.DrawLine(A.X*S, A.Y*S, B.X*S, B.Y*S, Color, Weight*S);
		}

		void Label(const FString& Text, float X, float Y, float Size, FLinearColor Color,
			bool Center = false, bool Bold = false, float Limit = 0)
		{
			const FSlateFontInfo Font(UEngine::GetLargeFont(), Size*S, Bold ? TEXT("Bold") : TEXT("Regular"));
			FCaption Item(FVector2D(FMath::RoundToFloat(X*S), FMath::RoundToFloat(Y*S)), FText::FromString(Text), Font, Color);
			Item.bCentreX = Center;
			Item.bCentreY = true;
			if (Limit > 0)
			{
				const float Width = Item.GetTextSize(1.f).X;
				if (Width > Limit*S) Item.Scale = FVector2D(Limit*S / Width);
			}
			Surface->DrawItem(Item);
		}

		float Measure(const FString& Text, float Size)
		{
			const FSlateFontInfo Font(UEngine::GetLargeFont(), Size*S, TEXT("Bold"));
			FCaption Item(FVector2D::ZeroVector, FText::FromString(Text), Font, White);
			return Item.GetTextSize(1.f).X / S;
		}

		void Card(float X, float Y, float Width, float Height, FLinearColor Accent)
		{
			Rect(X, Y, Width, Height, Panel);
			Rect(X, Y, 3, Height, Accent);
		}

		void Button(float X, float Y, float Width, const FString& Cap, const FString& Text,
			ETowerAction Action, FLinearColor Accent = Sea, bool Enabled = true, bool Active = false)
		{
			const FBox2D Bounds(FVector2D(X*S, Y*S), FVector2D((X+Width)*S, (Y+40)*S));
			// Keep the hit region so a rejected action never becomes a floor click.
			Run.Buttons.Add(FTowerButton{Bounds, Run.Page, Action, INDEX_NONE, Enabled});
			const bool Hot = Enabled && Bounds.IsInside(Mouse);
			// Keep ongoing effects legible while a move or enemy turn locks inputs.
			if (!Enabled && !Active) Accent = Muted;
			Rect(X, Y, Width, 40, Hot ? Key : Panel);
			const float Chip = Cap.Len() > 1 ? 40 : 25;
			if (!Cap.IsEmpty())
			{
				Rect(X+9, Y+9, Chip, 22, Hot || Active ? Accent : Key);
				Label(Cap, X+9+Chip/2, Y+20, 10, Hot || Active ? Panel : Accent, true, true);
				Label(Text, X+17+Chip, Y+20, 11.5f, Active ? Accent : Enabled ? White : Muted, false, true, Width-25-Chip);
			}
			else Label(Text, X+Width/2, Y+20, 11.5f, Accent, true, true, Width-16);
			if (Hot || Active) Rect(X, Y+38, Width, 2, Accent);
		}

		bool Seen(const AActor* Enemy) const
		{
			return Enemy && !Enemy->IsHidden() && PC.IsPointVisible(Enemy->GetActorLocation());
		}

		void Transition();
		void TurnOrder();
		void Header();
		void Status();
		void Preview(const FTowerHUDPreview& Q);
		void Actions();
		void World();
		void Callout(FVector2D At, const FString& Name, FLinearColor Accent, int32 Health = INDEX_NONE,
			int32 Spot = INDEX_NONE, bool Attack = false);
		void Edges();
	};

	void FView::Transition()
	{
		const bool Entering = Run.InFight();
		const bool Ambush = Entering && Foes.OpeningReaction();
		const FLinearColor Accent = Entering ? (Ambush ? Lilac : Coral) : Sea;
		const float Progress = Run.TransitionAlpha();
		const float Middle = W * .5f;
		const float Y = H * .74f;
		if (!Run.bReduced)
		{
			const float Amount = FMath::SmoothStep(0.f, .18f, FMath::Min(Progress, 1.f - Progress));
			const float Height = Amount * 52.f;
			Rect(0, 0, W, Height, Panel);
			Rect(0, H-Height, W, Height, Panel);
			Rect(Middle-216-120*Amount, Y-1, 120*Amount, 2, Accent);
			Rect(Middle+216, Y-1, 120*Amount, 2, Accent);
		}

		const TCHAR* Title = Entering ? Foes.OpeningTitle() : (Foes.WasEscape() ? TEXT("추격을 따돌렸다") : TEXT("전투 종료"));
		FString Detail = TEXT("탐색 재개");
		if (Ambush) Detail = TEXT("상대의 기습 후 내 차례");
		else if (Entering) Detail = FString::Printf(TEXT("내 차례   /   기본 이동 %.1f m   /   %d AP"),
			Run.BaseRemaining()*.01 / TowerTactics::Rate(Run.bSneaking), Run.AP);
		Rect(Middle-206, Y-42, 412, 84, Panel);
		Rect(Middle-206, Y-42, 412, 2, Accent);
		Label(Title, Middle, Y-12, 21, White, true, true, 376);
		Label(Detail, Middle, Y+20, 12, Accent, true, true, 376);
		Card(W-210, H-44, 184, 36, Accent);
		Label(TEXT("SPACE    건너뛰기"), W-118, H-26, 11, White, true, true);
	}

	void FView::TurnOrder()
	{
		const float L = W/2-225;
		const bool Enemy = Foes.EnemyTurn();
		const bool Listener = Enemy && Foes.ListenerActing();
		const bool Ambush = Foes.OpeningReaction();
		const bool KnownWalker = bShowWalker && Foes.WalkerJoined();
		const bool KnownListener = bShowListener && Foes.ListenerJoined();
		// Never add an icon merely because a noise recruited someone out of sight.
		const int32 Count = 1 + int32(Ambush) + int32(KnownWalker) + int32(KnownListener);
		const float SlotWidth = 354.f / Count;
		Card(L, 24, 450, 62, Enemy ? Coral : Sea);
		Label(FString::Printf(TEXT("%02d 라운드"), Foes.TurnNumber()), L+48, 41, 11, White, true, true, 78);
		int32 Index = 0;
		auto Slot = [&](const TCHAR* Name, bool Active, FLinearColor Accent)
		{
			const float X = L+90+Index*SlotWidth;
			if (Active)
			{
				Rect(X, 28, SlotWidth-4, 26, Key);
				Rect(X, 52, SlotWidth-4, 2, Accent);
			}
			const int32 Order = Index+1-int32(Ambush);
			const FString Text = Order == 0 ? FString(Name) : FString::Printf(TEXT("%d   %s"), Order, Name);
			Label(Text, X+(SlotWidth-4)/2, 41,
				11, Active ? Accent : Muted, true, true, SlotWidth-12);
			++Index;
		};
		if (Ambush) Slot(TEXT("기습"), true, Lilac);
		Slot(TEXT("나"), !Enemy, Sea);
		if (KnownWalker) Slot(TEXT("배회자"), Enemy && !Listener && !Ambush, Coral);
		if (KnownListener) Slot(TEXT("청취자"), Listener, Lilac);

		const bool Clear = Foes.LostContact();
		const FLinearColor StatusColor = Clear ? Sea : Gold;
		Label(FString::Printf(TEXT("도주  %d / %d"), Foes.HiddenRounds(), UTowerEncounter::EscapeRounds),
			L+48, 70, 10.5f, StatusColor, true, true);
		const FString Tip = Clear ? FString::Printf(TEXT("미감지   /   적 차례를 연속 %d회 넘기면 도주"), UTowerEncounter::EscapeRounds)
			: TEXT("발각됨   /   모든 적의 감지 범위에서 벗어나세요");
		Label(Tip, L+265, 70, 10.5f, Clear ? Sea : Muted, true, false, 344);
	}

	void FView::Header()
	{
		if (Run.InFight()) TurnOrder();
		Card(26, 24, 201, 62, Sea);
		for (int32 I = 0; I < 3; ++I) Rect(43+7*I, 52-6*I, 4, 15+6*I, Sea);
		Label(TEXT("T O W E R"), 77, 44, 14, White, false, true);
		Label(TEXT("v0.11"), 177, 44, 10, Muted);
		Label(PC.GetSight().AreaName(), 77, 67, 11, Sea);
		if (!PC.IsCameraFollowing())
		{
			Card(26, 92, 201, 32, Gold);
			Label(TEXT("자유 시점     SPACE  복귀"), 126, 108, 11, Gold, true, true);
		}

		const FString Goal = Run.Goal();
		const float Width = FMath::Clamp(Measure(Goal, 12) + 44, 242.f, 452.f);
		const float X = W - Width - 26;
		Card(X, 24, Width, 62, Gold);
		Label(TEXT("현재 목표"), X+18, 42, 10, Gold, false, true);
		Label(Goal, X+18, 66, 12, White, false, true, Width-30);

		float Right = W - 26;
		if (Run.RuleTime > 0)
		{
			Right -= 181;
			Card(Right, 92, 181, 35, Lilac);
			Label(FString::Printf(TEXT("움직이지 마세요   %.1f초"), Run.RuleTime), Right+91, 109, 11, Lilac, true, true);
			Right -= 6;
		}
		if (Run.AlarmTime > 0)
		{
			Card(Right-141, 92, 141, 35, Gold);
			Label(FString::Printf(TEXT("소음 발생   %.1f초"), Run.AlarmTime), Right-70, 109, 11, Gold, true, true);
		}

		if (Run.NoticeTime > 0 && !Run.Message.IsEmpty())
		{
			const float WidthNeeded = FMath::Clamp(Measure(Run.Message, 12) + 40, 172.f, 650.f);
			const FLinearColor Accent = Run.HurtTime > 0 ? Coral : Sea;
			Card((W-WidthNeeded)/2, 92, WidthNeeded, 35, Accent);
			Label(Run.Message, W/2, 109, 12, White, true, true, WidthNeeded-24);
		}
		FVector Start, End;
		if (Foes.ChargeLine(Start, End))
		{
			const float Top = Run.NoticeTime > 0 ? 133 : 92;
			Card(W/2-149, Top, 298, 31, Coral);
			Label(bShowWalker ? TEXT("다음 차례 돌진    /    폭 0.9 m") : TEXT("다음 차례 돌진    /    마지막 확인 방향"),
				W/2, Top+15, 11.5f, Coral, true, true, 274);
			Occupied.Emplace(FVector2D(W/2-155, Top-3), FVector2D(W/2+155, Top+34));
		}
	}

	void FView::Status()
	{
		const float Top = H-116;
		Rect(26, Top, 268, 92, Panel);
		auto Meter = [this](const FString& Name, int32 Value, float Y, FLinearColor Color)
		{
			Label(Name, 43, Y, 11.5f, White, false, true);
			Label(FString::Printf(TEXT("%3d  /  100"), Value), 233, Y, 11, Color, true, true);
			Rect(43, Y+14, 234, 5, Key);
			Rect(43, Y+14, Value*2.34f, 5, Color);
			for (int32 I = 1; I < 5; ++I) Rect(43+46.8f*I, Y+14, 2, 5, Panel);
		};
		Meter(TEXT("체력"), Run.HP, Top+20, Coral);
		const FLinearColor Mood = Run.Sanity <= 40 ? Lilac : Run.Sanity <= 70 ? Gold : Sea;
		Meter(TEXT("정신력"), FMath::RoundToInt(Run.Sanity), Top+61, Mood);
		Label(Run.MentalState(), 103, Top+61, 10.5f, Mood, false, true);

		if (bTacticalView)
		{
			Card(W-294, Top, 268, 92, Sea);
			Label(TEXT("V    전술 시야"), W-277, Top+16, 11, Sea, false, true);
			auto KeyLine = [this](float Y, FColor Color, const TCHAR* Name)
			{
				Rect(W-277, Y-2, 22, 4, FLinearColor::FromSRGBColor(Color));
				Label(Name, W-244, Y, 11, White);
			};
			KeyLine(Top+37, FColor(255, 103, 99), TEXT("근접 공격 범위"));
			KeyLine(Top+56, FColor(248, 224, 113), TEXT("감지 범위   /   바깥 점선은 경계"));
			KeyLine(Top+75, FColor(255, 153, 67), TEXT("소음 범위"));
		}
		else if (PC.ShowHints())
		{
			Rect(W-294, Top, 268, 92, Panel);
			Label(TEXT("V  누르고 있기    전술 시야"), W-277, Top+16, 11, Sea, false, true);
			Label(TEXT("좌클릭  이동     우클릭  정지"), W-277, Top+36, 11, White);
			Label(TEXT("WASD  시점     휠 드래그  회전"), W-277, Top+56, 11, Muted);
			Label(TEXT("휠  확대 / 축소     H  안내 숨기기"), W-277, Top+76, 11, Muted);
		}
	}

	void FView::Preview(const FTowerHUDPreview& Q)
	{
		if (Q.Title.IsEmpty()) return;
		const float Width = Q.bHasRoute ? 300.f : 268.f;
		const float X = W - 26 - Width;
		const float Bottom = H - (bTacticalView ? 162 : PC.ShowHints() ? 123 : 24);
		const bool Combat = Run.InFight();
		const bool Failed = !Q.Reason.IsEmpty();
		const FLinearColor Accent = Failed ? Coral : Q.bConfirm ? Gold : Sea;
		const int32 Cost = Q.MoveAP + Q.ActionAP;
		FString Price;
		if (Combat && Q.bHasRoute && !Q.Verb.IsEmpty())
			Price = FString::Printf(TEXT("이동 %d AP   +   %s %d AP"), Q.MoveAP, *Q.Verb, Q.ActionAP);
		else if (Combat && !Q.Verb.IsEmpty())
			Price = FString::Printf(TEXT("%s  %d AP"), *Q.Verb, Q.ActionAP);
		else if (Combat) Price = FString::Printf(TEXT("이동  %d AP"), Q.MoveAP);
		else if (!Q.Verb.IsEmpty()) Price = Q.Verb + TEXT("  0 AP");

		FString Details = Q.Effect;
		if (Q.NoiseRadius > 0.f)
		{
			if (!Details.IsEmpty()) Details += TEXT("    /    ");
			Details += FString::Printf(TEXT("최대 소음 %.1f m"), Q.NoiseRadius*.01);
		}
		const bool ShowBudget = Combat && !Failed;
		const bool ShowDetails = !Failed && !Details.IsEmpty();
		const float Height = 57 + (!Price.IsEmpty() ? 22 : 0) + (ShowBudget ? 22 : 0) + (ShowDetails ? 22 : 0);
		const float Y = Bottom - Height;
		Occupied.Emplace(FVector2D(X-6,Y-5), FVector2D(X+Width+6,Bottom+6));
		Card(X, Y, Width, Height, Accent);
		Label(Q.Title, X+15, Y+17, 12.5f, Accent, false, true, Q.bHasRoute ? 176 : 236);
		if (Q.bHasRoute)
			Label(FString::Printf(TEXT("%s %.2f m"), Q.bQuiet ? TEXT("조용히") : TEXT("보통"), Q.Walk*.01),
				X+Width-54, Y+17, 11, White, true, true, 80);
		float LineY = Y+40;
		if (!Price.IsEmpty())
		{
			Label(Price, X+15, LineY, 11, White, false, true, 238);
			LineY += 22;
		}
		if (ShowBudget)
		{
			const double Base = Run.BaseRemainingAfter(Q.Walk) / TowerTactics::Rate(Q.bQuiet);
			Label(FString::Printf(TEXT("남는 기본 이동 %.2f m     %d / %d AP"), Base*.01, Run.AP-Cost, TowerTactics::PlayerAP),
				X+15, LineY, 11, White, false, false, 238);
			LineY += 22;
		}
		if (ShowDetails) Label(Details, X+15, LineY, 11, Gold, false, false, 238);
		const FString Prompt = Failed ? FString(TEXT("×    ")) + Q.Reason :
			Q.bCheckDirection ? TEXT("좌클릭  전도 방향 확인") :
			Q.bConfirm ? TEXT("좌클릭  확정      우클릭  취소") : TEXT("좌클릭  실행      우클릭  취소");
		Label(Prompt, X+15, Bottom-14, 11, Failed ? Coral : Muted, false, Failed, 238);
	}

	void FView::Actions()
	{
		const float Y = H-64;
		const bool Combat = Run.InFight();
		const bool Enemy = Combat && Foes.EnemyTurn();
		const bool Selecting = Run.Target != ETowerItem::None || Run.FixtureAim != INDEX_NONE;
		const bool CanAct = Run.CanWalk() && !Selecting;
		const bool Ready = CanAct && !PC.IsMovingOnPath();
		const bool ShowCommands = PC.ShowHints() || Combat;
		const float SneakX = W/2 - (ShowCommands ? CommandHalfWidth : SneakWidth/2);
		const TCHAR* Footing = Run.bSneaking ? TEXT("조용히 걷기  켬") :
			(Run.QuietSteps() ? TEXT("조용히 접근 중") : TEXT("조용히 걷기  끔"));
		Button(SneakX, Y, SneakWidth, TEXT("C"), Footing, ETowerAction::Sneak, Sea, Ready, Run.QuietSteps());
		if (ShowCommands)
		{
			const float Left = SneakX+SneakWidth+4;
			Button(Left, Y, 128, TEXT("E"), TEXT("상호작용"), ETowerAction::Interact, Sea, CanAct);
			Button(Left+132, Y, 106, TEXT("TAB"), TEXT("가방"), ETowerAction::Bag, Sea, !Enemy && !Run.Busy());
			Button(Left+242, Y, 94, TEXT("J"), TEXT("기록"), ETowerAction::Journal, Sea, !Run.Busy());
			Rect(Left+340, Y, 110, 40, Panel);
			Rect(Left+349, Y+9, 40, 22, Run.bHighlight ? Sea : Key);
			Label(TEXT("ALT"), Left+369, Y+20, 10, Run.bHighlight ? Panel : Sea, true, true);
			Label(TEXT("강조"), Left+396, Y+20, 11.5f, White, false, true);
			Button(Left+454, Y, 110, TEXT("ESC"), Selecting ? TEXT("취소") : TEXT("메뉴"), ETowerAction::Pause);
		}
		if (Combat)
		{
			const float L = W/2-CombatHalfWidth;
			const float T = Y-48;
			const bool Listener = Enemy && Foes.ListenerActing();
			const bool Hidden = Enemy && !(Listener ? bShowListener : bShowWalker);
			const FLinearColor Turn = !Enemy ? Sea : (Listener && !Hidden ? Lilac : Coral);
			const TCHAR* ActorName = !Enemy ? TEXT("내 차례") : Hidden ? TEXT("상대 차례") : Listener ? TEXT("청취자") : TEXT("배회자");
			Card(L, T, 216, 40, Turn);
			Label(ActorName, L+14, T+(Hidden ? 20 : 14), 12, Turn, false, true);
			if (Hidden)
			{
				// Even the number of action pips would identify an unseen participant.
				Label(TEXT("시야 밖에서 행동 중"), L+135, T+20, 11, Muted, true, true, 140);
			}
			else
			{
				const int32 Points = Enemy ? Foes.EnemyAP() : Run.AP;
				const int32 MaxPoints = !Enemy ? TowerTactics::PlayerAP : Listener ? 6 : 8;
				Label(FString::Printf(TEXT("%d / %d AP"), Points, MaxPoints), L+161, T+14, 11, White, true, true, 82);
				const float Step = 190.f / MaxPoints;
				for (int32 I = 0; I < MaxPoints; ++I) Rect(L+14+I*Step, T+26, Step-2, 6, I < Points ? Turn : Key);
			}
			const bool Shove = Ready && bShowWalker && Run.AP >= TowerTactics::ShoveCost && Foes.CanShove();
			const bool Guard = Ready && !Run.bGuarding && Run.AP >= TowerTactics::GuardCost;
			// Let the player try the light without revealing which creatures react to it.
			const int32 FlashCost = TowerItems::Info(ETowerItem::Lamp).Cost;
			const bool Flash = CanAct && Run.AP >= FlashCost
				&& Run.Bag.Has(ETowerItem::Lamp) && Run.Bag.Has(ETowerItem::Cell);
			Button(L+220, T, 116, TEXT("F"), FString::Printf(TEXT("공격  %d AP"), TowerTactics::AttackCost),
				ETowerAction::Attack, Coral, Ready && bCanAttack);
			Button(L+340, T, 132, TEXT("Q"), FString::Printf(TEXT("밀치기  %d AP"), TowerTactics::ShoveCost),
				ETowerAction::Shove, Coral, Shove);
			Button(L+476, T, 116, TEXT("G"), Run.bGuarding ? TEXT("방어 중") : FString::Printf(TEXT("방어  %d AP"), TowerTactics::GuardCost),
				ETowerAction::Guard, Sea, Guard, Run.bGuarding);
			Button(L+596, T, 116, TEXT(""), FString::Printf(TEXT("손전등  %d AP"), FlashCost), ETowerAction::Flash, Gold, Flash);
			Button(L+716, T, 116, TEXT("R"), TEXT("턴 종료"), ETowerAction::EndTurn, Gold, CanAct);
			if (!Enemy)
			{
				// Both amounts are physical distances at the selected pace. Already
				// purchased partial metres remain available even with zero AP.
				const double Free = Run.BaseRemaining() / TowerTactics::Rate(Run.bSneaking);
				Card(26, H-180, 268, 58, Sea);
				Label(FString::Printf(TEXT("기본 %.2f m    /    최대 %.2f m"), Free*.01, Run.MoveRemaining()*.01),
					160, H-163, 12, White, true, true, 239);
				Rect(44, H-141, 18, 2, Sea);
				Label(TEXT("기본 이동"), 70, H-140, 10.5f, Muted);
				for (int32 I = 0; I < 3; ++I) Rect(148+I*7, H-141, 4, 2, White);
				Label(FString::Printf(TEXT("추가  %.1f m / AP"), TowerTactics::CmPerAP(Run.bSneaking)*.01),
					177, H-140, 10.5f, Muted, false, false, 101);
			}
		}
		if (Selecting)
		{
			const FString Tip = Run.FixtureAim != INDEX_NONE ? FString(TEXT("전도 방향 확인    /    좌클릭  확정      ESC  취소")) :
				FString::Printf(TEXT("%s    /    %s      ESC  취소"), TowerItems::Info(Run.Target).Title,
					Run.bThrowing ? TEXT("0.5~6 m 안의 바닥에 던지기") : TEXT("8 m 안의 보이는 바닥에 배치"));
			const float Top = Combat ? H-164 : H-115;
			Card(W/2-213, Top, 426, 36, Gold);
			Label(Tip, W/2, Top+18, 11, Gold, true, true, 400);
		}
	}

	void FView::Callout(FVector2D At, const FString& Name, FLinearColor Accent, int32 Health, int32 Spot, bool Attack)
	{
		if (At.X < 0 || At.Y < 0 || At.X > W || At.Y > H) return;
		const double Width = FMath::Clamp(Measure(Name, 11)+26.f, 80.f, 266.f);
		const double Height = Health == INDEX_NONE ? 28 : 34;
		// Fixed candidate order keeps captions still while the pointer moves over a prop.
		// If the turn order or a notification occupies the space above an
		// enemy, put its label to the side before covering the target itself.
		const double Shift = Width/2 + (Spot == INDEX_NONE ? 42 : 18);
		for (FVector2D Offset : {FVector2D(0,-32), FVector2D(Shift,-16), FVector2D(-Shift,-16),
			FVector2D(0,-68), FVector2D(Shift,25), FVector2D(-Shift,25), FVector2D(0,-106), FVector2D(0,40)})
		{
			const FVector2D Corner(FMath::Clamp(At.X+Offset.X-Width/2, 10., W-10.-Width), At.Y+Offset.Y-Height/2);
			const FBox2D Box(Corner, Corner+FVector2D(Width, Height));
			if (Box.Min.Y < 10 || Box.Max.Y > H-10) continue;
			if (Occupied.ContainsByPredicate([&](const FBox2D& Area) { return Area.Intersect(Box); })) continue;
			Occupied.Add(Box.ExpandBy(5));
			Line(At, Box.GetCenter(), Panel, 3);
			Line(At, Box.GetCenter(), Accent, 1);
			Card(Corner.X, Corner.Y, Width, Height, Accent);
			Label(Name, Corner.X+Width/2+1, Corner.Y+14, 11, Accent, true, true, Width-18);
			if (Health != INDEX_NONE)
			{
				Rect(Corner.X+9, Corner.Y+26, Width-18, 3, Key);
				Rect(Corner.X+9, Corner.Y+26, (Width-18)*Health/60, 3, Coral);
			}
			if (Spot != INDEX_NONE || Attack)
			{
				Run.Buttons.Add(FTowerButton{FBox2D(Box.Min*S, Box.Max*S), Run.Page,
					Attack ? ETowerAction::Attack : ETowerAction::Interact, Spot, Attack ? bCanAttack : Run.CanWalk()});
			}
			return;
		}
	}

	void FView::World()
	{
		auto Project = [this](FVector Location) { return FVector2D(Hud.Project(Location)) / S; };
		const FVector Base = PC.GetNavAgentLocation();
		const FVector2D Feet = Project(Base);
		const FVector2D Head = Project(Base + FVector(0, 0, 190));
		Occupied.Emplace(FVector2D(Feet.X-40, Head.Y-12), FVector2D(Feet.X+40, Feet.Y+45));
		Occupied.Emplace(FVector2D(0, 0), FVector2D(235, PC.IsCameraFollowing() ? 91 : 130));
		Occupied.Emplace(FVector2D(W-485, 0), FVector2D(W, 134));
		Occupied.Emplace(FVector2D(0, H-(Run.InFight() ? 186 : 121)), FVector2D(300, H));
		// The tactical noise readout sits just above the legend.
		if (bTacticalView || PC.ShowHints())
			Occupied.Emplace(FVector2D(W-300, H-(bTacticalView ? 163 : 121)), FVector2D(W, H));
		const float Half = (Run.InFight() ? CombatHalfWidth : PC.ShowHints() ? CommandHalfWidth : SneakWidth/2) + 6;
		Occupied.Emplace(FVector2D(W/2-Half, H-(Run.InFight() ? 120 : 70)), FVector2D(W/2+Half, H));
		if (Run.InFight()) Occupied.Emplace(FVector2D(W/2-230, 18), FVector2D(W/2+230, 92));
		if (Run.NoticeTime > 0) Occupied.Emplace(FVector2D(W/2-332, 85), FVector2D(W/2+332, 134));
		const bool Selecting = Run.Target != ETowerItem::None || Run.FixtureAim != INDEX_NONE;
		if (Selecting)
			Occupied.Emplace(FVector2D(W/2-222, H-(Run.InFight() ? 172 : 123)), FVector2D(W/2+222, H));
		for (FVector Point : Run.MoveBoundary)
		{
			if (!PC.IsPointVisible(Point) || FVector::DistSquared2D(Base, Point) < 2304.) continue;
			const FVector2D P = Project(Point + FVector(0, 0, 2));
			if (Occupied.ContainsByPredicate([&](const FBox2D& Area) { return Area.IsInside(P); })) continue;
			Rect(P.X-2.5, P.Y-2.5, 5, 5, Panel);
			Rect(P.X-1.5, P.Y-1.5, 3, 3, Sea);
		}

		if (bShowWalker)
		{
			const bool Attack = bCanAttack && !Selecting;
			FString Text = FString::Printf(TEXT("배회자    %d / 60"), Foes.WalkerHP());
			if (Foes.IsDown()) Text += TEXT("    넘어짐");
			if (Foes.StunTurns()) Text += TEXT("    기절");
			else if (Foes.IsDazed()) Text += TEXT("    둔화");
			if (Attack && !Run.InFight())
				Text += Run.AttackPreview().Distance > 0.f ? TEXT("    F  접근 후 선제공격") : TEXT("    F  선제공격");
			else if (Run.bHoverEnemy && Attack)
				Text += Run.AttackPreview().Distance > 0.f ? TEXT("    F  접근 후 공격") : TEXT("    F  공격");
			Callout(Project(Foes.Walker()->GetActorLocation() + FVector(0, 0, 176)),
				Text, Coral, Foes.WalkerHP(), INDEX_NONE, !Selecting && Run.CanAim());
		}
		if (bShowListener)
		{
			Callout(Project(Foes.Listener()->GetActorLocation() + FVector(0, 0, 243)),
				Foes.IsLured() ? TEXT("청취자    유인 중") : TEXT("청취자"), Lilac);
		}
		if (Selecting || Run.Busy()) return;
		const int32 Near = Run.Nearest();
		const int32 Focus = Run.bHoverEnemy ? INDEX_NONE : Run.Hover;
		const bool Hints = PC.ShowHints();
		if (Near == INDEX_NONE && Hints)
		{
			FString Hint;
			FVector Anchor;
			// GetDoorHint checks the visible face of the panel, not its opaque centre.
			if (PC.GetSight().GetDoorHint(Anchor, Hint))
			{
				if (Run.InFight()) Hint += TEXT("    1 AP");
				Callout(Project(Anchor), Hint, Gold);
			}
		}
		for (int32 Id = 0; Id < Run.Spots.Num(); ++Id)
		{
			if ((!Hints && !Run.bHighlight && Id != Focus) || !Run.SpotVisible(Id)) continue;
			const FVector2D P = Project(Run.Anchor(Id));
			const bool Active = Id == Focus || Run.bHighlight || Id == Near;
			const FLinearColor Tone = Run.Spots[Id].Type == ETowerSpot::Rift ? Lilac : (Active ? Sea : Gold);
			const double Radius = Active ? 7 : 5;
			for (double Side : {-1., 1.})
			{
				for (double Vertical : {-1., 1.})
				{
					const FVector2D A = P + FVector2D(Radius*Side, 0);
					const FVector2D B = P + FVector2D(0, Radius*Vertical);
					Line(A, B, Panel, 4);
					Line(A, B, Tone, 2);
				}
			}
			if (Active) Rect(P.X-1.5, P.Y-1.5, 3, 3, Tone);
		}
		auto Describe = [&](int32 Id)
		{
			if (!Run.SpotVisible(Id)) return;
			FString Name = Run.SpotText(Id);
			if (Id == Near) Name = FString(TEXT("E    ")) + Name;
			const int32 Cost = Run.ActionCost(Id);
			if (Cost > 0) Name += FString::Printf(TEXT("    %d AP"), Cost);
			const FLinearColor Tone = Run.Spots[Id].Type == ETowerSpot::Rift ? Lilac : (Id == Focus ? White : Sea);
			Callout(Project(Run.Anchor(Id)), Name, Tone, INDEX_NONE, Id);
		};
		Describe(Focus);
		if ((Hints || Run.bHighlight) && Near != Focus) Describe(Near);
		if (Run.bHighlight)
		{
			for (int32 Id = 0; Id < Run.Spots.Num(); ++Id)
				if (Id != Near && Id != Focus) Describe(Id);
		}
	}

	void FView::Edges()
	{
		if (Run.bReduced || (Run.HurtTime <= 0 && Run.GlitchTime <= 0)) return;
		FLinearColor Hue = Run.HurtTime > 0 ? Coral : Lilac;
		for (int32 I = 0; I < 24; ++I)
		{
			Hue.A = (Run.HurtTime*.42f + Run.GlitchTime*.07f) * FMath::Square(1.f-I/24.f);
			Rect(I*4, 0, 4, H, Hue);
			Rect(W-4-I*4, 0, 4, H, Hue);
			Rect(0, I*3, W, 3, Hue);
			Rect(0, H-3-I*3, W, 3, Hue);
		}
	}
}

void DrawTowerField(AHUD& Hud, UCanvas* Surface, ATowerPlayerController& PC, UTowerRun& Run, float S,
	FVector2D Mouse, const FTowerHUDPreview& Quote)
{
	if (S <= 0 || !Run.Foes()) return;
	TowerField::FView View{Hud, Surface, PC, Run, *Run.Foes(), S, Surface->SizeX/S, Surface->SizeY/S, Mouse, {}};
	if (Run.InTransition())
	{
		View.Transition();
		return;
	}
	// One visibility decision per actor for the order strip, controls and world labels.
	View.bShowWalker = View.Seen(View.Foes.Walker());
	View.bShowListener = View.Seen(View.Foes.Listener());
	View.bCanAttack = View.bShowWalker && Run.CanAttack();
	View.bTacticalView = PC.TacticalView();
	View.Edges();
	View.Header();
	View.Preview(Quote);
	View.World();
	View.Status();
	View.Actions();
}
