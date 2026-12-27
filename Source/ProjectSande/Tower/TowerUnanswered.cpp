#include "TowerFloor.h"

FTowerFloorPhone FTowerFloorPhone::Unanswered()
{
	return {TEXT("1층"), TEXT("103호"), TEXT("102호"), TEXT("계단"), true, {}};
}

// The two current layouts tell the same story. Their shared content is authored
// here once; a different floor can start from an empty FTowerFloor instead.
namespace TowerFloors
{
	static FTowerFloor Unanswered()
	{
		using S = ETowerSpot;
		using I = ETowerItem;
		using E = ETowerIncident;
		FTowerFloor Floor;
		Floor.bPlayable = true;
		Floor.Phone = FTowerFloorPhone::Unanswered();
		Floor.PhoneRoom = TEXT("103");
		Floor.WakeDoorAfterCall = TEXT("104");
		Floor.Halls = {FBox2D({-190,-1960}, {190,1960})};
		Floor.Encounter.Walker = FTowerWalkerPlacement{
			{560,-1040,0}, {720,-1040,0}, {460,-1040,0}, {815,-1040,0}
		};
		Floor.Encounter.Listener = FTowerListenerPlacement{{45,1530,0}, -90.f, 300.f};
		Floor.Encounter.PhoneIntrusions = {
			{-690,1040,0}, {-835,1040,0}, {-700,1190,0}, {-515,1040,0}
		};

		Floor.Placements = {
			{S::Crate, {-526,-968,1}, TEXT("Crate"), {I::Lamp,I::Cell,I::Scanner}},
			{S::Loose, {-865,-1089,2}, NAME_None, {I::Aid}, 200.f},
			{S::Drawer, {-1065,-1218,1}, TEXT("Cache"), {I::Calm,I::Chalk}},
			{S::Drawer, {-565,73,1}, TEXT("Cache"), {I::Alarm,I::Memo}},
			{S::Loose, {-810,-52,1}, NAME_None, {I::Key}, 200.f},
			{S::Phone, {-819,1511,0}},
			{S::Crate, {-490,1122,1}, TEXT("Crate"), {I::Mirror}},
			{S::Crate, {833,-975,1}, TEXT("Crate"), {I::Aid,I::Cell}, 180.f},
			{S::Locked, {510,70,1}, TEXT("Cache"), {I::Recorder,I::Calm,I::Cell}, 180.f},
			{S::Loose, {800,-62,1}, NAME_None, {I::Mirror}, 200.f},
			{S::Crate, {826,1093,1}, TEXT("Crate"), {I::Recorder,I::Calm,I::Scanner}, 180.f},
			{S::Switch, {-115,280,0}, TEXT("Beacon"), {}, 0.f, {100,0,0}},
			{S::Lift, {-650,-1760,0}},
			{S::Exit, {432,1760,0}}
		};
		Floor.ExtraLoot = {I::Aid,I::Chalk,I::Cell,I::Calm,I::Alarm,I::Cell};
		Floor.DropZones = {
			{{-955,-1105}, {-1050,-972}},
			{{-955,-65}, {-1050,68}},
			{{-955,975}, {-1050,1108}},
			{{955,-1105}, {1050,-972}},
			{{955,-65}, {1050,68}},
			{{955,975}, {1050,1108}}
		};
		Floor.Incidents = {
			{E::Watcher, [](const FTowerEventContext& C) { return C.Feet.Y >= 400.; },
				TEXT("청취자   /   계단 앞에 눈이 없는 형체가 있다."), 6.f},
			{E::Call, [](const FTowerEventContext& C) { return C.Feet.Y > -350. || C.Distance > 2400.f; },
				TEXT("울리는 전화   /   103호 안에서 전화벨이 들린다."), 4.f},
			{E::Reflection, [](const FTowerEventContext& C)
				{ return C.Feet.X > 235. && C.Feet.Y > 540. && C.Feet.Y < 1550.; },
				TEXT("남겨진 잔상   /   106호 안에 내 그림자가 서 있다."), 8.f, .72f, {635,990,1}},
			{E::Intercom, [](const FTowerEventContext& C)
				{ return C.bInHall && C.Distance > 1200.f && C.Feet.Y < 350. && (C.Sanity < 74 || C.Feet.Y > -250.); },
				TEXT("안내 방송   /   두 번째 종이 울릴 때까지 멈추세요."), 2.f, .62f}
		};

		FTowerFloorText& T = Floor.Text;
		T.Title = TEXT("1층    /    무응답");
		T.Badge = TEXT("T O W E R    /    01");
		T.Tagline = TEXT("닫힌 문 너머에서 전화가 울린다.");
		T.Briefing = TEXT("102호를 수색하거나 103호에서 전화를 받으세요.");
		T.Objective = TEXT("복도 동쪽의 비상계단까지 살아서 가세요.");
		T.Start = TEXT("101호에서 깨어났다. 물자를 챙겨 비상계단으로 가자.");
		T.InitialGoal = TEXT("주변 물자를 챙기고 101호를 나가라");
		T.SearchGoal = TEXT("102호를 조사하고 비상계단을 찾아라");
		T.KnownGoal = TEXT("복도 화살표를 따라 비상계단으로 가라");
		T.RingGoal = TEXT("103호에서 울리는 전화를 받거나 계단을 찾아라");
		T.BlockedGoal = TEXT("청취자가 막은 계단을 통과할 방법을 찾아라");
		T.LureGoal = TEXT("계단에서 먼 곳에 소리를 내라");
		T.EscapeGoal = TEXT("복도 끝을 돌아 비상계단을 이용하라");
		T.PhoneTitle = TEXT("103호    /    수화기");
		T.PhoneClue = TEXT("전화 단서   /   계단에서 떨어진 바닥에 소리를 내면 청취자가 움직인다.");
		T.Memo = TEXT("경비 일지  /  청취자는 소리만 좇는다. 비상벨로 계단에서 유인하라.");
		T.Locked = TEXT("황동 열쇠가 필요하다. 102호를 찾아보자.");
		T.KeyHint = TEXT("105호의 잠긴 서랍 곁에서 사용하자.");
		T.KeyDescription = TEXT("105호의 잠긴 서랍 근처에서 사용한다. 서랍을 직접 조사해도 된다.");
		T.LiftHint = TEXT("승강기는 멈췄다. 계단 반대쪽에서 비상벨을 울려라.");
		T.Bell = TEXT("복도에 비상벨이 울린다.");
		T.UnseenListener = TEXT("계단 쪽에서 낯선 소리가 들린다.");
		T.WalkerAwake = TEXT("104호에서 문이 열리는 소리가 들렸다.");
		T.ListenerMoved = TEXT("청취자가 소리를 따라 자리를 비웠다. 지금 계단으로!");
		T.ExitBlocked = TEXT("청취자가 계단을 가로막고 있다.");
		T.ExitAction = TEXT("비상계단으로");
		T.ExitTitle = TEXT("동쪽 비상계단");
		T.ExitConfirm = TEXT("비상계단으로 나가기");
		T.ClearTitle = TEXT("비상계단 도착");
		T.Cleared = TEXT("문이 닫히자 복도의 발소리도 끊겼다.");
		T.Died = TEXT("한참 뒤, 빈 방에서 전화가 다시 울렸다.");
		return Floor;
	}

	FTowerFloor Apartment()
	{
		FTowerFloor Floor = Unanswered();
		Floor.Space = ApartmentSpace();
		// Keep the ordinary roll if the window link could not be prepared.
		Floor.DropZones[3].LinkId = TEXT("104");
		Floor.DropZones[3].LinkedPoint = FVector(840,65,1);
		return Floor;
	}

	FTowerFloor Backrooms()
	{
		FTowerFloor Floor = Unanswered();
		Floor.Space = BackroomsSpace();
		Floor.Text.Title = TEXT("백룸 1층    /    무응답");
		Floor.DropZones[3] = FTowerDropZone{{1970,-1245}, {1970,-1245}};
		Floor.Fixtures = {
			{TEXT("Copy.CoolerA"), ETowerFixture::Cooler, {480,-1499,0}, {0,1,0}, {380,-1424,0}, TEXT("SM_BR_WaterCooler")},
			{TEXT("Copy.CoolerB"), ETowerFixture::Cooler, {1308,-1499,0}, {0,1,0}, {1308,-1378,0}, TEXT("SM_BR_WaterCooler")},
			{TEXT("Copy.Cabinet"), ETowerFixture::Cabinet, {2060,-592,0}, {-1,0,0}, {2060,-713,0}, TEXT("SM_BR_FileCabinet")},
			{TEXT("Copy.Copier"), ETowerFixture::Copier, {1685,-570,0}, {0,-1,0}, {1685,-684,0}}
		};
		return Floor;
	}
}
