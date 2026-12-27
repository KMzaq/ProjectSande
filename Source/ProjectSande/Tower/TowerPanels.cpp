#include "TowerRun.h"
#include "TowerPhone.h"
#include "TowerTactics.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "GameFramework/HUD.h"

extern ENGINE_API float GAverageFPS;

namespace TowerPanels
{
	using Action = ETowerAction;
	using Page = ETowerPage;
	const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(8, 18, 24, 248));
	const FLinearColor Tile = FLinearColor::FromSRGBColor(FColor(20, 37, 46));
	const FLinearColor Active = FLinearColor::FromSRGBColor(FColor(30, 66, 73));
	const FLinearColor Edge = FLinearColor::FromSRGBColor(FColor(51, 78, 87));
	const FLinearColor Grey = FLinearColor::FromSRGBColor(FColor(155, 180, 185));
	const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(230, 241, 241));
	const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(109, 255, 220));
	const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(255, 182, 87));

	// Layout is authored on a centered 1440 x 810 canvas. Convert hit boxes
	// and drawings through the same origin, including the phone's Slate offset.
	struct FPainter
	{
		AHUD& Hud;
		UCanvas& Canvas;
		UTowerRun& Run;
		float S;
		FVector2D Mouse;
		float X0;
		float Y0;

		void Box(float X, float Y, float W, float H, FLinearColor Color) const
		{
			Hud.DrawRect(Color, X0 + X*S, Y0 + Y*S, FMath::Max(1.f, W*S), FMath::Max(1.f, H*S));
		}

		void Line(float X, float Y, float X2, float Y2, FLinearColor Color, float Width = 2) const
		{
			Hud.DrawLine(X0 + X*S, Y0 + Y*S, X0 + X2*S, Y0 + Y2*S, Color, FMath::Max(1.f, Width*S));
		}

		void Text(const FString& Value, float X, float Y, float Size, FLinearColor Color,
			bool Bold = false, bool Center = false, float MaxWidth = 0) const
		{
			if (Value.IsEmpty()) return;
			const FSlateFontInfo Font(UEngine::GetLargeFont(), Size*S, Bold ? TEXT("Bold") : TEXT("Regular"));
			FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X0 + X*S), FMath::RoundToFloat(Y0 + Y*S)),
				FText::FromString(Value), Font, Color);
			Item.bCentreY = true;
			Item.bCentreX = Center;
			if (MaxWidth > 0)
			{
				const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
				const float Width = Measure->Measure(FStringView(Value), Font).X;
				if (Width > MaxWidth*S) Item.Scale *= MaxWidth*S / Width;
			}
			Canvas.DrawItem(Item);
		}

		// Wrap the actual font, including Korean text without spaces. Fit the
		// last row if a pasted, unbroken line is longer than the allotted area.
		void Paragraph(FString Value, float X, float Y, float W, float Size, float Pitch, int32 Rows) const
		{
			const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FSlateFontInfo Font(UEngine::GetLargeFont(), Size*S, TEXT("Regular"));
			for (int32 Row = 0; Row < Rows && !Value.IsEmpty(); ++Row)
			{
				int32 Cut = Value.Len();
				if (Row + 1 < Rows && Measure->Measure(FStringView(Value), Font).X > W*S)
				{
					Cut = FMath::Clamp(Measure->FindLastWholeCharacterIndexBeforeOffset(
						FStringView(Value), Font, FMath::FloorToInt(W*S)) + 1, 1, Value.Len());
					const int32 Space = Value.Left(Cut).Find(TEXT(" "), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
					if (Space > Cut * .75f) Cut = Space;
				}
				Text(Value.Left(Cut), X, Y + Row*Pitch, Size, Ice, false, false, W);
				Value.RightChopInline(Cut);
				Value.TrimStartInline();
			}
		}

		bool Hit(float X, float Y, float W, float H, Action Act, int32 Index = INDEX_NONE, bool Enabled = true) const
		{
			const FBox2D Bounds(FVector2D(X0 + X*S, Y0 + Y*S), FVector2D(X0 + (X+W)*S, Y0 + (Y+H)*S));
			Run.Buttons.Add(FTowerButton{Bounds, Run.Page, Act, Index, Enabled});
			return Enabled && Bounds.IsInside(Mouse);
		}

		void Button(float X, float Y, float W, float H, const FString& Caption, Action Act, bool Primary = false,
			bool Enabled = true) const
		{
			const bool Hot = Hit(X, Y, W, H, Act, INDEX_NONE, Enabled);
			if (!Enabled)
			{
				Box(X, Y, W, H, Tile);
				Text(Caption, X+W/2, Y+H/2, 13, Grey, true, true, W-16);
				return;
			}
			Box(X, Y, W, H, Primary ? (Hot ? Ice : Mint) : (Hot ? Active : Tile));
			if (!Primary) Box(X, Y, 3, H, Hot ? Mint : Edge);
			Text(Caption, X + W/2, Y + H/2, 14, Primary ? Ink : (Hot ? Mint : Ice), true, true, W - 24);
		}

		void Effects(float X, float Y, float W) const
		{
			const bool Hot = Hit(X, Y, W, 46, Action::Effects);
			Box(X, Y, W, 46, Hot ? Active : Tile);
			Text(TEXT("화면 효과 줄이기"), X+17, Y+23, 13, Hot ? Mint : Ice);
			Box(X+W-57, Y+14, 40, 18, Run.bReduced ? Mint : Edge);
			Box(X+W-(Run.bReduced ? 34 : 54), Y+17, 14, 12, Run.bReduced ? Ink : Ice);
		}

		void Graphics(float X, float Y, float W) const
		{
			if (Run.GetGraphicsPreset() == INDEX_NONE) return;
			Text(TEXT("그래픽"), X, Y, 12, Grey, true);
			Text(FString::Printf(TEXT("%.0f FPS"), GAverageFPS), X+W-40, Y, 12, Grey, true, true, 80);
			static constexpr const TCHAR* Labels[] = {TEXT("성능"), TEXT("균형"), TEXT("화질")};
			const float Width = (W - 12.f) / 3.f;
			for (int32 I = 0; I < UE_ARRAY_COUNT(Labels); ++I)
			{
				const float Left = X + I * (Width + 6.f);
				const bool Hot = Hit(Left, Y+18, Width, 36, Action::Graphics, I);
				const bool Selected = Run.GetGraphicsPreset() == I;
				Box(Left, Y+18, Width, 36, Selected || Hot ? Active : Tile);
				if (Selected) Box(Left, Y+52, Width, 2, Mint);
				Text(Labels[I], Left+Width*.5f, Y+36, 13, Selected || Hot ? Mint : Ice, true, true);
			}
		}

		void Mark(float X, float Y, float K = 1) const
		{
			for (int32 I = 0; I < 3; ++I)
				Box(X + I*7*K, Y - (10 + I*5)*K, 4*K, (10 + I*5)*K, Mint);
		}

		void Frame(float X, float Y, float W, float H, const FString& Heading) const
		{
			Box(X+9, Y+11, W, H, FLinearColor(0, 0, 0, .4f));
			Box(X, Y, W, H, Ink);
			Box(X, Y, W, 1, Edge);
			Box(X, Y, 67, 3, Mint);
			Mark(X+36, Y+54);
			Text(Heading, X+73, Y+44, 20, Ice, true);
			Text(Run.GetFloor().Text.Badge, X+W-103, Y+44, 11, Grey, true, true);
			Box(X+36, Y+82, W-72, 1, Edge);
		}

		void Title() const;
		void Pack() const;
		void Icon(ETowerItem Item, float X, float Y, FLinearColor Color) const;
		void Log() const;
		void Dialogue();
		void Pause() const;
		void Result(bool Cleared) const;
		void Exit() const;
	};

	void FPainter::Title() const
	{
		// Fade into the live floor, leaving its lights visible.
		const float Step = Canvas.SizeX / 96.f;
		for (int32 I = 0; I < 96; ++I)
		{
			const float Shade = .96f - .83f*FMath::SmoothStep(22.f, 73.f, float(I));
			Hud.DrawRect(Ink.CopyWithNewOpacity(Shade), I*Step, 0, Step+.3f, Canvas.SizeY);
		}
		Mark(109, 105, 1.4f);
		const FTowerFloorText& Copy = Run.GetFloor().Text;
		Text(Copy.Title, 154, 93, 15, Mint, true);
		Box(108, 135, 418, 1, Edge);
		for (int32 I = 0; I < 5; ++I)
			Text(FString::Chr(TEXT("TOWER")[I]), 140 + I*87, 215, 64, Ice, true, true);
		Box(108, 293, 25, 2, Amber);
		Text(Copy.Tagline, 148, 293, 16, Amber, false, false, 378);
		Text(Copy.Briefing, 108, 353, 14, Ice, false, false, 418);
		Text(Copy.Objective, 108, 386, 14, Ice, false, false, 418);
		Button(108, 461, 418, 60, TEXT("탐색 시작"), Action::Begin, true);
		Effects(108, 535, 278);
		Button(398, 535, 128, 46, TEXT("종료"), Action::Quit);
		Graphics(108, 608, 418);
		Text(TEXT("마우스 왼쪽으로 이동    /    Esc  조작 안내"), 108, 692, 12, Grey);
		Text(TEXT("T O W E R     v0.11"), 108, 743, 11, Grey, true);

		// A backlit landing indicator in the corner of the shaft.
		Box(1226, 669, 108, 83, Ink);
		Box(1226, 669, 108, 2, Amber);
		Line(1244, 717, 1254, 705, Amber, 3);
		Line(1254, 705, 1264, 717, Amber, 3);
		Text(TEXT("01"), 1298, 710, 26, Amber, true, true);
	}

	void FPainter::Icon(ETowerItem Item, float X, float Y, FLinearColor Color) const
	{
		const auto Stroke = [&](float A, float B, float C, float D)
		{
			Line(X+A, Y+B, X+C, Y+D, Color);
		};
		const auto Circle = [&](float A, float B, float R)
		{
			for (int32 I = 0; I < 18; ++I)
			{
				const float T = I * UE_TWO_PI / 18, U = (I+1) * UE_TWO_PI / 18;
				Stroke(A+R*FMath::Cos(T), B+R*FMath::Sin(T), A+R*FMath::Cos(U), B+R*FMath::Sin(U));
			}
		};
		const auto Outline = [&](float W, float H)
		{
			Stroke(-W,-H,W,-H); Stroke(-W,H,W,H); Stroke(-W,-H,-W,H); Stroke(W,-H,W,H);
		};
		switch (Item)
		{
		case ETowerItem::Lamp:
			Stroke(-13,8,1,-6); Stroke(-8,13,6,-1); Stroke(-13,8,-8,13);
			Stroke(1,-6,1,-12); Stroke(6,-1,12,-1); Stroke(1,-12,12,-1); Stroke(8,-8,13,-13); break;
		case ETowerItem::Cell:
			Outline(7,11); Stroke(-3,-14,3,-14); Stroke(0,-8,0,-2); Stroke(-3,-5,3,-5); Stroke(-3,6,3,6); break;
		case ETowerItem::Alarm:
			Circle(0,1,10); Stroke(0,-5,0,1); Stroke(0,1,4,3);
			Stroke(-12,-7,-6,-13); Stroke(12,-7,6,-13); Stroke(-6,9,-9,13); Stroke(6,9,9,13); break;
		case ETowerItem::Recorder:
			Outline(12,9); Circle(-5,-1,3); Circle(5,-1,3); Stroke(-7,5,7,5); break;
		case ETowerItem::Memo:
			Outline(10,12); Stroke(-6,-6,6,-6); Stroke(-6,0,6,0); Stroke(-6,6,1,6); break;
		case ETowerItem::Mirror:
			Circle(0,-4,9); Stroke(0,5,0,14); Stroke(-4,-3,1,-8); break;
		case ETowerItem::Aid:
			Outline(13,10); Stroke(-6,0,6,0); Stroke(0,-6,0,6); break;
		case ETowerItem::Calm:
			Outline(8,10); Stroke(-7,-13,7,-13); Stroke(-7,-2,7,-2); Stroke(-7,5,7,5); break;
		case ETowerItem::Key:
			Circle(-6,-6,6); Stroke(-2,-2,12,12); Stroke(7,7,11,3); Stroke(11,11,14,8); break;
		case ETowerItem::Chalk:
			Stroke(-11,6,6,-11); Stroke(-6,11,11,-6); Stroke(-11,6,-6,11); Stroke(6,-11,11,-6); break;
		case ETowerItem::Scanner:
			Circle(0,0,12);
			Stroke(-12,0,-9,0); Stroke(9,0,12,0); Stroke(0,-12,0,-9); Stroke(0,9,0,12);
			Stroke(0,0,8,-8);
			Box(X-6.5f,Y-6.5f,3,3,Mint); Box(X+1.5f,Y+4.5f,3,3,Mint);
			break;
		default: Stroke(-6,0,6,0); Stroke(0,-6,0,6); break;
		}
	}

	void FPainter::Pack() const
	{
		Frame(222, 111, 996, 588, TEXT("소지품"));
		int32 Count = 0;
		for (int32 I = 0; I < FTowerPack::Capacity; ++I)
		{
			const FTowerStack& Stack = Run.Bag.Slots[I];
			const bool Full = Stack.Item != ETowerItem::None;
			if (Full) ++Count;
			const float X = 258 + 245*(I%2), Y = 259 + 82*(I/2);
			const bool Hot = Hit(X, Y, 234, 71, Action::Slot, I);
			const bool Selected = Run.Selected == I;
			Box(X, Y, 234, 71, Hot || Selected ? Active : Tile);
			if (Selected || Hot) Box(X, Y, 3, 71, Selected ? Mint : Grey);
			Icon(Stack.Item, X+32, Y+35, !Full ? Edge : (Selected ? Mint : Grey));
			Text(TowerItems::Info(Stack.Item).Title, X+61, Y+35, 14, Full ? Ice : Grey, Full);
			if (Full) Text(FString::Printf(TEXT("×%d"), Stack.Count), X+205, Y+35, 13, Mint, true, true, 48);
		}
		Text(FString::Printf(TEXT("가방    %d / %d"), Count, FTowerPack::Capacity), 258, 225, 13, Grey, true);
		FString Stats = FString::Printf(TEXT("체력  %d      정신력  %d"), Run.HP, FMath::RoundToInt(Run.Sanity));
		if (Run.InFight()) Stats += FString::Printf(TEXT("      %d / %d AP"), Run.AP, TowerTactics::PlayerAP);
		Text(Stats, 789, 225, 13, Mint, true, false, 385);
		Box(763, 259, 1, 317, Edge);
		const FTowerStack& Chosen = Run.Bag.Slots[FMath::Clamp(Run.Selected, 0, FTowerPack::Capacity - 1)];
		const FTowerItem& Info = TowerItems::Info(Chosen.Item);
		Text(Info.Title, 789, 287, 20, Ice, true);
		if (Chosen.Item != ETowerItem::None)
		{
			Text(FString::Printf(TEXT("수량  %d     /     전투 중 사용  %d AP     /     투척  %d AP"),
				Chosen.Count, Info.Cost, TowerItems::ThrowCost), 789, 334, 12, Grey, false, false, 386);
			const FString& KeyDescription = Run.GetFloor().Text.KeyDescription;
			Paragraph(Chosen.Item == ETowerItem::Key && !KeyDescription.IsEmpty() ? *KeyDescription : Info.Description,
				789, 374, 387, 14, 26, 4);
			const float Duration = TowerItems::LureSeconds(Chosen.Item);
			const FString Result = Duration > 0 ? FString::Printf(TEXT("%.0f초 작동 후 소모"), Duration) :
				FString(TowerItems::Recoverable(Chosen.Item) ? TEXT("착지 후 회수 가능") : TEXT("표시를 남기고 소모"));
			Text(FString::Printf(TEXT("투척    최대 소음 %.0f m    /    %s"), TowerItems::ThrowNoise(Chosen.Item)*.01, *Result),
				789, 488, 12, Amber, false, false, 389);
			if (Chosen.Item != ETowerItem::Cell)
			{
				const TCHAR* Verb = TowerItems::Targeted(Chosen.Item) ? TEXT("놓을 곳 선택") :
					(Chosen.Item == ETowerItem::Memo ? TEXT("읽기") : TEXT("사용"));
				Button(789, 521, 153, 55, Verb, Action::Use, true);
			}
			else Text(TEXT("자동 사용"), 863, 548, 14, Grey, false, true);
			const bool CanThrow = Run.CanAim() && (!Run.InFight() || Run.AP >= TowerItems::ThrowCost);
			Button(951, 521, 119, 55, CanThrow ? TEXT("던지기") : TEXT("던지기 불가"), Action::Throw, false, CanThrow);
			Button(1079, 521, 103, 55, TEXT("버리기"), Action::Drop);
		}
		else Text(TEXT("왼쪽에서 물건을 선택하세요."), 789, 341, 14, Grey);
		Box(258, 602, 924, 1, Edge);
		if (Run.NoticeTime > 0)
			Text(Run.Message, 258, 648, 13, Amber, false, false, 707);
		else Text(TEXT("던지기는 0.5~6 m까지 가능합니다. 발밑에 버릴 때는 AP가 들지 않습니다."), 258, 648, 12, Grey);
		Button(991, 624, 191, 48, TEXT("닫기    Tab"), Action::Back);
	}

	void FPainter::Log() const
	{
		Frame(263, 80, 914, 650, TEXT("탐색 기록"));
		const int32 Total = Run.Journal.Num();
		Text(Run.Goal(), 299, 201, 14, Amber, true, false, 840);
		const int32 First = FMath::Max(0, Total - 10);
		for (int32 I = First; I < Total; ++I)
		{
			const float Y = 257 + (I-First)*39;
			if (I != First) Box(305, Y-35, 1, 31, Edge);
			Box(302, Y-3, 7, 7, I == Total-1 ? Mint : Edge);
			Text(FString::Printf(TEXT("%02d"), I+1), 329, Y, 12, Grey, true);
			Text(Run.Journal[I], 384, Y, 13, I == Total-1 ? Mint : Ice, false, false, 755);
		}
		if (!Total) Text(TEXT("아직 기록이 없습니다."), 299, 270, 14, Grey);
		Box(299, 641, 842, 1, Edge);
		Text(FString::Printf(TEXT("최근 %d건    /    전체 %d건"), Total-First, Total), 299, 683, 12, Grey);
		Button(963, 659, 178, 48, TEXT("닫기    J"), Action::Back);
	}

	void FPainter::Dialogue()
	{
		Y0 += .275f * (Canvas.SizeY - 810*S);
		Frame(352, 78, 736, 671, Run.GetFloor().Text.PhoneTitle);
		const UTowerPhone* Phone = Run.Call();
		if (Phone)
		{
			Text(Phone->ProviderLabel(), 388, 191, 12, Grey, true, false, 370);
			const TCHAR* Status = Phone->IsIntrusion() ? TEXT("… 발소리가 가까워진다") :
				Phone->IsRetrying() ? TEXT("… GPT 응답 재시도 중") :
				Phone->IsWaiting() ? TEXT("… 응답을 기다리는 중") :
				Phone->IsWarned() ? TEXT("수화기 너머로 거친 숨소리가 들린다") :
				Phone->HasGift() ? TEXT("수화기 너머로 딸깍 소리가 난다") :
				Phone->HasClue() ? TEXT("단서를 기록했다") : TEXT("통화 중");
			Text(Status, 911, 191, 12, (Phone->IsWaiting() || Phone->IsWarned()) ? Amber : Mint, true, true, 275);
			const TArray<FString>& Lines = Phone->Lines();
			const int32 Reconnect = Phone->ReconnectIndex();
			const int32 Count = Lines.Num() + (Reconnect != INDEX_NONE ? 1 : 0);
			const int32 First = FMath::Max(0, Count-5);
			for (int32 I = First; I < Count; ++I)
			{
				const int32 Index = Reconnect != INDEX_NONE && I > Reconnect ? I-1 : I;
				const bool Resident = I == Reconnect || Index%2 == 0;
				const float Y = 244 + (I-First)*73;
				Box(389, Y-15, 662, 1, Edge);
				Text(I == Reconnect ? TEXT("재통화") : Resident ? TEXT("상대") : TEXT("나"), 389, Y, 12, Resident ? Amber : Mint, true);
				Paragraph(I == Reconnect ? Phone->ReconnectLine() : Lines[Index], 454, Y, 595, 12, 20, 3);
			}
		}
		// The focusable, IME-aware Slate input occupies y=605..651.
		Button(609, 674, 222, 46, TEXT("전화 끊기    Esc"), Action::HangUp);
	}

	void FPainter::Pause() const
	{
		Frame(234, 105, 972, 600, TEXT("일시 정지"));
		Button(270, 231, 274, 57, TEXT("계속하기"), Action::Resume, true);
		Effects(270, 302, 274);
		Button(270, 362, 274, 46, TEXT("처음부터 다시 시작"), Action::Reset);
		Button(270, 422, 274, 46, TEXT("게임 종료"), Action::Quit);
		Graphics(270, 493, 274);
		const auto Meter = [this](float Y, const TCHAR* Label, int32 Value)
		{
			const FLinearColor Color = Value <= 40 ? Amber : Mint;
			Text(Label, 270, Y, 12, Grey);
			Box(337, Y-2, 152, 4, Edge);
			if (Value > 0) Box(337, Y-2, 152*FMath::Min(Value, 100)/100.f, 4, Color);
			Text(FString::FromInt(Value), 524, Y, 13, Color, true, true);
		};
		Meter(568, TEXT("체력"), Run.HP);
		Meter(596, TEXT("정신력"), FMath::RoundToInt(Run.Sanity));
		Box(578, 213, 1, 390, Edge);
		Text(TEXT("조작 안내"), 613, 222, 16, Ice, true);
		struct FBinding { const TCHAR* Key; const TCHAR* Meaning; };
		static constexpr FBinding Keys[] = {
			{TEXT("좌클릭"), TEXT("이동 / 조사")}, {TEXT("우클릭"), TEXT("정지 / 취소")},
			{TEXT("E"), TEXT("상호작용")}, {TEXT("Alt"), TEXT("대상 강조")},
			{TEXT("Tab"), TEXT("소지품")}, {TEXT("J"), TEXT("탐색 기록")},
			{TEXT("C"), TEXT("조용히 걷기 전환")}, {TEXT("V"), TEXT("전술 시야 (누르고 있기)")},
			{TEXT("F"), TEXT("접근 공격 / 선제공격")}, {TEXT("R"), TEXT("턴 종료")},
			{TEXT("Q"), TEXT("근접 밀치기")}, {TEXT("G"), TEXT("방어")},
			{TEXT("WASD"), TEXT("시점 이동")}, {TEXT("휠 드래그"), TEXT("시점 회전")},
			{TEXT("휠"), TEXT("확대 / 축소")}, {TEXT("Space"), TEXT("추적 복귀 / 연출 생략")},
			{TEXT("H"), TEXT("안내 표시 전환")}, {TEXT("Esc"), TEXT("취소 / 일시 정지")}
		};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Keys); ++I)
		{
			const float X = 613 + 282*(I%2), Y = 258 + (I/2)*36;
			Box(X, Y-14, 74, 28, Tile);
			Text(Keys[I].Key, X+37, Y, 12, Mint, true, true, 69);
			Text(Keys[I].Meaning, X+86, Y, 13, Ice, false, false, 187);
		}
		Text(FString::Printf(TEXT("매 턴 기본 이동 %.0f m와 %d AP를 받습니다. 조용히 걸으면 이동 거리를 두 배로 씁니다."),
			TowerTactics::FreeMove*.01, TowerTactics::PlayerAP), 613, 570, 11.5f, Grey, false, false, 555);
		Text(TEXT("가방에서 던지기로 착지점을 선택하세요. 방어는 첫 피해를 절반으로 줄입니다."),
			613, 596, 11.5f, Grey, false, false, 555);
		Box(270, 620, 898, 1, Edge);
		Text(Run.Goal(), 270, 660, 13, Amber, false, false, 895);
	}

	void FPainter::Result(bool Cleared) const
	{
		const FTowerFloorText& Copy = Run.GetFloor().Text;
		Frame(323, 149, 794, 512, Copy.Title);
		Text(Cleared ? *Copy.ClearTitle : TEXT("생존 실패"), 720, 303, 32, Cleared ? Mint : Amber, true, true);
		Text(Cleared ? Copy.Cleared : Copy.Died,
			720, 371, 15, Ice, false, true);
		Box(359, 424, 722, 1, Edge);
		const int32 Seconds = FMath::FloorToInt(Run.Time);
		const FString Stats[] = {
			FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60),
			FString::Printf(TEXT("%.1f m"), Run.Distance * .01f),
			FString::FromInt(Run.Solved), FString::FromInt(Run.Collected)
		};
		static constexpr const TCHAR* Names[] = {TEXT("생존 시간"), TEXT("이동 거리"), TEXT("해결한 사건"), TEXT("획득한 물건")};
		for (int32 I = 0; I < 4; ++I)
		{
			const float X = 450 + I*180;
			Text(Names[I], X, 466, 12, Grey, false, true);
			Text(Stats[I], X, 508, 19, Ice, true, true, 160);
		}
		Button(359, 565, 438, 57, TEXT("다시 시작"), Action::Reset, true);
		Button(811, 565, 270, 57, TEXT("게임 종료"), Action::Quit);
	}

	void FPainter::Exit() const
	{
		Frame(397, 248, 646, 314, Run.GetFloor().Text.ExitTitle);
		Text(TEXT("이 층을 떠나시겠습니까?"), 720, 391, 19, Ice, true, true);
		Button(433, 465, 305, 55, Run.GetFloor().Text.ExitConfirm, Action::ConfirmExit, true);
		Button(750, 465, 257, 55, TEXT("돌아가기"), Action::Back);
	}
}

void DrawTowerPanels(AHUD& Hud, UCanvas* Surface, UTowerRun& Run, float S, FVector2D Mouse)
{
	if (!Surface || S <= 0 || Run.Page == ETowerPage::Explore || !FSlateApplication::IsInitialized()) return;
	TowerPanels::FPainter Painter{Hud, *Surface, Run, S, Mouse, (Surface->SizeX-1440*S)*.5f, (Surface->SizeY-810*S)*.5f};
	if (Run.Page != ETowerPage::Title)
		Hud.DrawRect(FLinearColor(.002f, .006f, .011f, .64f), 0, 0, Surface->SizeX, Surface->SizeY);
	switch (Run.Page)
	{
	case ETowerPage::Title:    Painter.Title(); break;
	case ETowerPage::Pack:     Painter.Pack(); break;
	case ETowerPage::Log:      Painter.Log(); break;
	case ETowerPage::Dialogue: Painter.Dialogue(); break;
	case ETowerPage::Pause:    Painter.Pause(); break;
	case ETowerPage::Death:    Painter.Result(false); break;
	case ETowerPage::Clear:    Painter.Result(true); break;
	case ETowerPage::Exit:     Painter.Exit(); break;
	default: break;
	}
}
