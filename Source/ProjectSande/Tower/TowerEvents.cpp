#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "TowerEncounter.h"
#include "TowerPhone.h"
#include "TowerPieces.h"

void UTowerRun::StepEvents(float Delta, float Walked)
{
	const FTowerFloor& Floor = GetFloor();
	const FTowerEventContext Context{LastFeet, Distance, Sanity, Floor.IsHall(LastFeet)};
	for (const FTowerIncident& Incident : Floor.Incidents)
	{
		if (!Incident.Eligible || !Incident.Eligible(Context)) continue;
		switch (Incident.Kind)
		{
		case ETowerIncident::Watcher:
			if (bWatcher || !Floor.Encounter.Listener.IsSet()) continue;
			Foes()->WakeListener();
			bWatcher = true;
			break;
		case ETowerIncident::Call:
			if (bAnswered || bRinging) continue;
			bRinging = true;
			break;
		case ETowerIncident::Reflection:
			if (bRiftRolled) continue;
			bRiftRolled = true;
			if (!Bag.Has(ETowerItem::Mirror) && Sanity >= 55 && Dice.FRand() >= Incident.Chance) continue;
			Put(ETowerSpot::Rift, Incident.Spawn, TEXT("Distortion"), {}, 180.f);
			break;
		case ETowerIncident::Intercom:
			if (bRuleRolled || InFight()) continue;
			bRuleRolled = true;
			if (Dice.FRand() >= Incident.Chance) continue;
			PC->CancelMove();
			RuleTime = 4.8f;
			RuleReady = Time + .8f;
			bQuiet = true;
			break;
		}
		AdjustSanity(-Incident.Distress);
		GlitchTime = .9f;
		Sound(Incident.Kind == ETowerIncident::Intercom ? 3 : 5);
		const bool bUnseen = Incident.Kind == ETowerIncident::Watcher && Foes()->Listener()
			&& !PC->IsPointVisible(Foes()->Listener()->GetActorLocation());
		Notice(bUnseen ? Floor.Text.UnseenListener : Incident.Notice, true);
		break;
	}

	if (bRinging)
	{
		RingTime -= Delta;
		if (RingTime <= 0)
		{
			RingTime = 6.4f;
			const bool bNearby = !Floor.PhoneRoom.IsEmpty() && PC->GetSight().CurrentRoomId() == Floor.PhoneRoom;
			Sound(2, bNearby ? 1.f : .34f);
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
	StepSignals(Delta);
	if (!bMetListener && Foes()->IsLured() && !Foes()->ExitBlocked())
	{
		bMetListener = true;
		++Solved;
		Notice(InFight() ? FString(TEXT("울리는 소리를 따라 발소리가 멀어진다.")) : Floor.Text.ListenerMoved, true);
	}
	if (bAnswered && !bWalkerAwake && Foes()->Walker() && Context.bInHall && !Floor.WakeDoorAfterCall.IsEmpty())
	{
		bWalkerAwake = true;
		PC->Sight->OpenRoom(Floor.WakeDoorAfterCall);
		Foes()->WakeWalker();
		Notice(Floor.Text.WalkerAwake, true);
	}
	UpdateModels();
}

void UTowerRun::StepSignals(float Delta)
{
	Foes()->AdvanceSound(Delta);
	const bool bTimePasses = !InFight() || Foes()->EnemyTurn();
	if (bTimePasses) SignalRemaining = FMath::Max(0.f, SignalRemaining - Delta);
	if (AlarmTime > 0 && bTimePasses)
	{
		AlarmTime = FMath::Max(0.f, AlarmTime - Delta);
		if (Time >= NextChime && AlarmTime > 0)
		{
			if (CopierSpot != INDEX_NONE) CopierPulse();
			else
			{
				Sound(3, .5f);
				NextChime = Time + 2.4f;
			}
		}
		if (AlarmTime <= 0)
		{
			if (RingingProp.IsValid()) RingingProp->Destroy();
			CopierEffect(CopierSpot, false);
			CopierSpot = INDEX_NONE;
		}
	}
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

void UTowerRun::Noise(FVector Point, float Seconds, ETowerItem Kind, int32 CopierId, AActor* Existing)
{
	if (RingingProp.IsValid()) RingingProp->Destroy();
	CopierEffect(CopierSpot, false);
	CopierSpot = CopierId;
	CopierEffect(CopierSpot, true);
	SignalRemaining = (Kind == ETowerItem::None && CopierId == INDEX_NONE) ? Seconds : 0.f;
	AlarmPoint = Point;
	AlarmTime = Seconds;
	NextChime = Time + 1.8f;
	if (Existing) RingingProp = Existing;
	else if (Kind != ETowerItem::None)
		RingingProp = PC->Pieces->Create(FName(TowerItems::Info(Kind).Kind), Point, 200.f);
	Foes()->Noise(Point, Seconds);
	if (CopierId != INDEX_NONE) CopierPulse();
	else Sound(Kind == ETowerItem::Recorder ? 6 : 3);
	Notice(CopierId != INDEX_NONE ? TEXT("복사기가 종이를 내보내기 시작했다.") :
		Kind == ETowerItem::Recorder ? TEXT("녹음된 발소리가 들린다.") :
		Kind == ETowerItem::Alarm ? TEXT("알람시계가 울리기 시작했다.") : *GetFloor().Text.Bell);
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
	Notice(GetFloor().Text.PhoneClue, true);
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
		if (!GetFloor().Encounter.Walker.IsSet())
		{
			Notice(TEXT("끊긴 전화   /   수화기 너머가 조용해졌다."), true);
			return;
		}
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
	const FTowerFloorText& Text = GetFloor().Text;
	if (Foes()->IsLured() && !Foes()->ExitBlocked()) return Text.EscapeGoal;
	if (bWatcher && bKnow) return Text.LureGoal;
	if (bRinging) return Text.RingGoal;
	if (bWatcher) return Text.BlockedGoal;
	if (bKnow) return Text.KnownGoal;
	return Collected > 0 ? Text.SearchGoal : Text.InitialGoal;
}
