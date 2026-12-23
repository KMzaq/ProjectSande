#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerEncounter.h"
#include "TowerPhone.h"
#include "TowerPieces.h"

namespace TowerEvents
{
	enum class EIncident { Call, Watcher, Intercom, Reflection };
	struct FIncident
	{
		EIncident Event;
		float Chance;
		float Distress;
		const TCHAR* Text;
	};
	// In descending priority; at most one new incident announces itself per frame.
	constexpr FIncident Table[] = {
		{EIncident::Watcher, 1.f, 6, TEXT("청취자   /   계단 앞에 눈이 없는 형체가 있다.")},
		{EIncident::Call, 1.f, 4, TEXT("울리는 전화   /   103호 안에서 전화벨이 들린다.")},
		{EIncident::Reflection, .72f, 8, TEXT("남겨진 잔상   /   106호 안에 내 그림자가 서 있다.")},
		{EIncident::Intercom, .62f, 2, TEXT("안내 방송   /   두 번째 종이 울릴 때까지 멈추세요.")}
	};
}

void UTowerRun::StepEvents(float Delta, float Walked)
{
	using namespace TowerEvents;
	const FVector P = LastFeet;
	const bool bHall = FMath::Abs(P.X) < 190.;
	for (const FIncident& Incident : Table)
	{
		bool bTriggered = false;
		switch (Incident.Event)
		{
		case EIncident::Watcher:
			if (!bWatcher && P.Y >= 400.)
			{
				Foes()->WakeListener();
				bWatcher = true;
				bTriggered = true;
			}
			break;
		case EIncident::Call:
			if (!bAnswered && !bRinging && (P.Y > -350. || Distance > 2400.))
			{
				bRinging = true;
				bTriggered = true;
			}
			break;
		case EIncident::Reflection:
			if (!bRiftRolled && P.X > 235 && P.Y > 540 && P.Y < 1550)
			{
				bRiftRolled = true;
				if (Bag.Has(ETowerItem::Mirror) || Sanity < 55 || Dice.FRand() < Incident.Chance)
				{
					Put(ETowerSpot::Rift, {635,990,1}, TEXT("Distortion"));
					bTriggered = true;
				}
			}
			break;
		case EIncident::Intercom:
			if (!bRuleRolled && !InFight() && bHall && Distance > 1200. && P.Y < 350 &&
				(Sanity < 74 || P.Y > -250.))
			{
				bRuleRolled = true;
				if (Dice.FRand() < Incident.Chance)
				{
					PC->CancelMove();
					RuleTime = 4.8f;
					RuleReady = Time + .8f;
					bQuiet = true;
					bTriggered = true;
				}
			}
			break;
		}
		if (bTriggered)
		{
			AdjustSanity(-Incident.Distress);
			GlitchTime = .9f;
			Sound(Incident.Event == EIncident::Intercom ? 3 : 5);
			const bool bUnseen = Incident.Event == EIncident::Watcher && Foes()->Listener()
				&& !PC->IsPointVisible(Foes()->Listener()->GetActorLocation());
			Notice(bUnseen ? TEXT("계단 쪽에서 낯선 소리가 들린다.") : Incident.Text, true);
			break;
		}
	}

	if (bRinging)
	{
		RingTime -= Delta;
		if (RingTime <= 0)
		{
			RingTime = 6.4f;
			Sound(2, P.X < -190 && P.Y > 520 ? 1.f : .34f);
		}
	}
	if (RuleTime > 0 && !InFight())
	{
		RuleTime = FMath::Max(0.f, RuleTime - Delta);
		if (Time > RuleReady && Walked > .05f) bQuiet = false;
		if (RuleTime <= 0)
		{
			Sound(3);
			if (bQuiet) ++Solved;
			AdjustSanity(bQuiet ? 9.f : -18.f);
			Notice(bQuiet ? TEXT("안내 방송 종료   /   정적 속에서 숨을 돌렸다. 정신력 +9")
				: TEXT("방송이 내 이름을 불렀다. 정신력 -18"), true);
		}
	}
	const bool bTimePasses = !InFight() || Foes()->EnemyTurn();
	if (bTimePasses) SignalRemaining = FMath::Max(0.f, SignalRemaining - Delta);
	if (AlarmTime > 0 && bTimePasses)
	{
		AlarmTime = FMath::Max(0.f, AlarmTime - Delta);
		if (Time >= NextChime && AlarmTime > 0)
		{
			Sound(3, .5f);
			NextChime = Time + 2.4f;
		}
		if (AlarmTime <= 0 && RingingProp.IsValid()) RingingProp->Destroy();
	}
	if (!bMetListener && Foes()->IsLured() && !Foes()->ExitBlocked())
	{
		bMetListener = true;
		++Solved;
		Notice(InFight() ? TEXT("울리는 소리를 따라 발소리가 멀어진다.")
			: TEXT("청취자가 소리를 따라 자리를 비웠다. 지금 계단으로!"), true);
	}
	if (bAnswered && !bWalkerAwake && Foes()->Walker() && bHall)
	{
		bWalkerAwake = true;
		PC->Sight->OpenRoom(TEXT("104"));
		Foes()->WakeWalker();
		Notice(TEXT("104호에서 문이 열리는 소리가 들렸다."), true);
	}
	UpdateModels();
}

void UTowerRun::UpdateModels()
{
	if (RingingProp.IsValid()) RingingProp->SetActorHiddenInGame(!PC->IsPointVisible(AlarmPoint));
	for (const FTowerSpot& Spot : Spots)
	{
		if (!Spot.Model.IsValid()) continue;
		const bool Visible = PC->IsPointVisible(Spot.Ground);
		if (Spot.Model->IsHidden() == Visible) Spot.Model->SetActorHiddenInGame(!Visible);
		if (Visible && Spot.Type == ETowerSpot::Rift)
			PC->Pieces->Animate(Spot.Model.Get(), Time, 0, 0);
	}
}

void UTowerRun::Noise(FVector Point, float Seconds, ETowerItem Kind)
{
	if (RingingProp.IsValid()) RingingProp->Destroy();
	AlarmPoint = Point;
	AlarmTime = Seconds;
	NextChime = Time + 1.8f;
	if (Kind != ETowerItem::None)
		RingingProp = PC->Pieces->Create(FName(TowerItems::Info(Kind).Kind), Point, 200.f);
	Foes()->Noise(Point, Seconds);
	Sound(Kind == ETowerItem::Recorder ? 6 : 3);
	Notice(Kind == ETowerItem::Recorder ? TEXT("녹음된 발소리가 들린다.") :
		Kind == ETowerItem::Alarm ? TEXT("알람시계가 울리기 시작했다.") : TEXT("복도에 비상벨이 울린다."));
}

void UTowerRun::DismissRift(bool bReflected)
{
	for (FTowerSpot& Spot : Spots)
	{
		if (Spot.Type != ETowerSpot::Rift || Spot.bDone) continue;
		Spot.bDone = true;
		if (Spot.Model.IsValid()) Spot.Model->Destroy();
		if (bReflected) ++Solved;
		GlitchTime = 1.f;
		AdjustSanity(bReflected ? 24.f : -23.f);
		Sound(5);
		Notice(bReflected ? TEXT("거울에 갇힌 잔상이 사라졌다. 정신력 +24")
			: TEXT("손에 닿은 잔상이 내 안으로 들어왔다. 정신력 -23"), true);
	}
}

void UTowerRun::ResolvePhone()
{
	if (bPhoneKnown || !Call()->HasClue()) return;
	bPhoneKnown = true;
	bKnow = true;
	++Solved;
	AdjustSanity(7);
	Notice(TEXT("전화 단서   /   계단에서 떨어진 바닥에 소리를 내면 청취자가 움직인다."), true);
}

void UTowerRun::HangUp()
{
	ResolvePhone();
	Call()->Close();
	Change(ETowerPage::Explore);
	Sound(4);
	if (Call()->HasGift())
	{
		const bool bInBag = Bag.Add(ETowerItem::Recorder);
		if (bInBag)
		{
			++Collected;
			Notice(TEXT("수화기를 내려놓자 가방 안에서 녹음기가 돌아가기 시작했다.   /   녹음기 +1"), true);
		}
		else
		{
			Put(ETowerSpot::Loose, FVector(LastFeet.X, LastFeet.Y, 1), TEXT("Recorder"), {ETowerItem::Recorder});
			Notice(TEXT("가방이 가득 찼다. 발밑에 낯선 녹음기가 놓여 있다."), true);
		}
		Call()->RecordGift(bInBag);
	}
	else if (Call()->IsWarned()) Notice(TEXT("통화 기록   /   다시 그 목소리를 자극하지 말자."), true);
	else if (!Call()->HasClue()) Notice(TEXT("통화가 끊겼다. 수화기 너머로 잡음만 들린다."), true);
	else Notice(TEXT("단서를 기록했다. J 키로 다시 확인할 수 있다."));
	if (Call()->IsIntrusion())
	{
		for (FTowerSpot& Spot : Spots)
			if (Spot.Type == ETowerSpot::Phone) Spot.bDone = true;
		bWalkerAwake = true;
		GlitchTime = 1.f;
		Foes()->ProvokeFromPhone();
		TurnSync();
		Notice(TEXT("끊긴 전화   /   등 뒤에서 수화기 너머의 목소리가 들린다."), true);
	}
}

FString UTowerRun::Goal() const
{
	if (InFight())
	{
		if (Foes()->LostContact()) return TEXT("들키지 않고 적의 차례를 넘겨라");
		if (Foes()->EnemyTurn()) return TEXT("상대가 움직이고 있다");
		if (Foes()->ListenerJoined() && Foes()->Listener() && PC->IsPointVisible(Foes()->Listener()->GetActorLocation()))
			return bKnow ? TEXT("다른 곳에 소리를 내거나 거리를 벌려라") : TEXT("청취자와 거리를 벌려라");
		return TEXT("공격하거나 엄폐해 추적을 따돌려라");
	}
	if (RuleTime > 0) return TEXT("두 번째 종까지 움직이지 마라");
	if (Foes()->IsLured() && !Foes()->ExitBlocked()) return TEXT("복도 끝을 돌아 비상계단을 이용하라");
	if (bWatcher && bKnow) return TEXT("계단에서 먼 곳에 소리를 내라");
	if (bRinging) return TEXT("103호에서 울리는 전화를 받거나 계단을 찾아라");
	if (bWatcher) return TEXT("청취자가 막은 계단을 통과할 방법을 찾아라");
	if (bKnow) return TEXT("복도 화살표를 따라 비상계단으로 가라");
	if (Collected > 0) return TEXT("102호를 조사하고 비상계단을 찾아라");
	return TEXT("주변 물자를 챙기고 101호를 나가라");
}
