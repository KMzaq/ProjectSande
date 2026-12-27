# TOWER에 새 층 추가하기

층마다 달라지는 정보는 `FTowerFloor` 한 개로 제공한다. 맵을 열면 시야 컴포넌트가 PIE 접두사를 제거한 월드 패키지 경로로 설정을 한 번 선택한다. 해당 월드의 회차, 전투, 전화, 시야, 화면이 그 설정을 함께 사용한다. 가방, 방문 기록, 주사위, 적과 대화 상태는 각 회차가 소유한다.

기본 실행은 백룸이고 `PlayApartment.cmd`는 아파트를 연다. 두 맵은 ‘무응답’의 사건, 기본 물자, 적 배치와 103호 통화를 공유한다. 아파트 104호는 처음 열 때 실내를 연결하며, 백룸 104호는 원래 맵에 있는 복사실 전체를 사용한다. 어느 쪽이든 앞방과 안쪽은 첫 방문 한 번으로 처리한다.

| 작업 | 읽을 파일 |
| --- | --- |
| 새 층의 이름과 패키지 경로 등록 | [TowerFloor.cpp](../../Source/ProjectSande/Tower/TowerFloor.cpp)의 `Registry` |
| 설정 형식, 배치와 화면 문구 기본값 | [TowerFloor.h](../../Source/ProjectSande/Tower/TowerFloor.h) |
| 기존 두 층의 공통 시나리오와 차이 | [TowerUnanswered.cpp](../../Source/ProjectSande/Tower/TowerUnanswered.cpp) |
| 방 경계, 장소 이름, 연결 공간 | [TowerFloorSpace.cpp](../../Source/ProjectSande/Tower/TowerFloorSpace.cpp), [TowerRoom104.cpp](../../Source/ProjectSande/Tower/TowerRoom104.cpp) |
| 적의 출현·순찰·경비 위치와 전화 설정 | [TowerFloorEncounter.h](../../Source/ProjectSande/Tower/TowerFloorEncounter.h), [TowerFloorPhone.h](../../Source/ProjectSande/Tower/TowerFloorPhone.h) |
| 두 층과 최소 구성의 회귀 검사 | [TowerFloorTest.cpp](../../Source/ProjectSande/Tower/Tests/TowerFloorTest.cpp) |

## 출구와 물자만 있는 층

다음 코드는 ‘정비층’이라는 가상의 예시다. 프로젝트에 이 맵이 들어 있지는 않다. 새 C++ 파일에 함수를 정의하고 `TowerFloor.h`의 `TowerFloors` 네임스페이스에 `FTowerFloor Service();`를 선언한다.

```cpp
#include "TowerFloor.h"

namespace TowerFloors
{
    FTowerFloor Service()
    {
        FTowerFloor Floor;
        Floor.bPlayable = true;
        Floor.Text.Title = TEXT("정비층");
        Floor.Space.DefaultArea = TEXT("설비 통로");
        Floor.Space.Rooms = {
            {TEXT("bay"), TEXT("정비실"), TEXT("정비층 / 정비실"), {{-800,-400}, {-200,400}}}
        };
        Floor.Placements = {
            {ETowerSpot::Crate, {-450,0,1}, TEXT("Crate"), {ETowerItem::Aid}},
            {ETowerSpot::Exit, {600,0,0}}
        };
        return Floor;
    }
}
```

`Registry`에 `{TEXT("/Game/Tower/Maps/Lvl_Service"), Service()},` 한 행을 추가한다. 확장자와 오브젝트 이름은 생략한다. 패키징 대상이라면 [DefaultGame.ini](../../Config/DefaultGame.ini)의 `MapsToCook`에도 맵을 등록한다. 이 변경은 C++에 있으므로 다음에 해당 타깃을 빌드해야 게임에 반영된다.

## 레벨 배치

- `ATowerControlsGameMode`를 사용하고 시작 위치는 레벨의 `PlayerStart`로 정한다. 이동 가능한 바닥에는 충돌과 `TowerFloor` 태그가 필요하다. 이동 구간 전체가 내비게이션 범위에 들어가야 한다.
- 좌표는 cm다. 한 레벨은 XY 평면 하나를 사용하며 바닥 표면은 Z=0이다. 원점 기준 시야 반경의 기본값은 각 축 ±2304cm다. 필요하면 `Space.MaskHalfExtent`를 늘린다. 텍스처는 768×768이므로 범위가 커지면 시야 경계의 정밀도가 떨어진다.
- 가리는 벽과 기둥에는 `TowerWall`을 붙인다. 판정은 축에 정렬된 경계를 쓴다. 미닫이문은 이동 가능한 패널에 `TowerDoor`와 방 ID를 연속된 태그로 넣는다. 위 예시의 ID는 `bay`다. 긴 변을 따라 X 또는 Y의 양의 방향으로 열리므로 옆 공간을 비운다.
- 닫힌 문의 중심선을 해당 방 경계에 맞춘다. 첫 방문 전에는 문 폭 안에서 방 안쪽 면으로부터 120cm까지만 보이므로 이 구간에 클릭 가능한 바닥을 확보한다. 캐릭터가 방에 들어가면 해당 방 ID에 연결된 모든 문에서 이 제한이 풀린다. 벽과 닫힌 문은 계속 시야를 가린다. 방 ID와 연결되지 않은 문은 기존 시야를 따른다.
- `Space.Rooms`는 첫 방문을 판정하는 직사각형 목록이다. ID는 고유하며 숫자일 필요가 없다. 문과 방의 배열 순서는 무관하다. 문이 없는 방도 가능하다. 경계선은 제외하고 여러 방이 겹치면 첫 번째가 선택된다. 시작 방은 방문한 상태로 등록한다.
- `Space.Areas`는 방 밖 위치에 이름을 붙인다. `Halls`는 발소리와 사건에서 복도로 판정할 구역이다. 이름만 붙인 곳에는 첫 방문 비용이 들지 않는다. 실내를 추가 연결할 때만 `PrepareLink`를 지정한다.
- `Placements`의 위치는 조사 판정의 중심이다. 전화기와 출구 등 `Shape`가 비어 있는 고정 시설은 레벨에 외형을 배치한다. 낱개 물건은 아이템에 맞는 모델을 자동으로 만든다. `SoundOffset`은 비상벨을 울리는 지점과 전술 시야 예고에 같이 적용된다.

## 필요한 기능만 선택하기

| 항목 | 층에서 지정하는 값 |
| --- | --- |
| 추가 물자 | `ExtraLoot`에서 `DropZones` 순서대로 하나씩 뽑아 제거한다. 고정 위치는 두 끝점을 같게 둔다. 연결 공간은 `LinkId`와 `LinkedPoint`를 주고, 기본 범위는 연결 실패 시 대체 위치로 남긴다. |
| 배회자 | `Encounter.Walker`의 출현 선분과 순찰 양 끝을 정한다. 지정하지 않으면 전화 위협으로도 배회자를 만들지 않는다. |
| 청취자 | `Encounter.Listener`의 경비 지점, 각도, 출구 차단 반경과 `Watcher` 사건을 함께 설정한다. 유인 경로와 소리가 닿을 거리를 확보한다. |
| 이상현상 | `Incidents`에 넣은 순서로 조건을 보고 한 프레임에 하나만 알린다. 하나의 회차에서 사건 종류별 한 번만 발생한다. `Chance`는 잔상·안내 방송의 최초 추첨에 쓰인다. 잔상은 거울 소지나 낮은 정신력으로도 발생한다. |
| 전화 | `Phone` 배치가 있으면 직접 통화할 수 있다. 벨은 `Call` 사건과 `PhoneRoom`을 사용한다. 통화 후 복도에서 열릴 문은 `WakeDoorAfterCall`, 재위협 시 등장 후보는 `Encounter.PhoneIntrusions`다. |
| 대사와 목표 | `Phone`의 장소명과 `ClueOverride`, `Text`의 시작·목표·일지·단서·결과 문구를 함께 맞춘다. 103호 전용 팀 중계는 원래 시나리오만 지원한다. 다른 층에서 팀 모드를 쓰면 내장 대사로 진행한다. |

현재 전투는 배회자와 청취자 각 한 개체, 전화는 한 관계를 관리한다. 새 종류의 사건이나 여러 독립적인 통화 상대, 층 사이의 소지품 승계는 별도 기능이다. 공용 소품은 기존 `Environment/Apartment` 폴더의 재질 에셋을 참조하므로 해당 에셋은 유지한다.

## 전투용 가구

`FTowerFloor::Fixtures`는 비워 둬도 된다. [백룸의 Backrooms()](../../Source/ProjectSande/Tower/TowerUnanswered.cpp)에서만 104호 캐비닛 한 대, 정수기 두 대, 복사기 한 대를 등록한다. 아파트 104호의 연결 공간은 이 목록을 사용하지 않는다.

- 같은 층에서 겹치지 않는 ID, 종류, 원본 중심점, 바닥에 평행한 축 방향 단위 벡터, 같은 방 안의 160cm 이내 조작 지점을 지정한다.
- 기존 캐비닛과 정수기는 정적 메시 이름과 기준점 5cm 이내의 위치로 찾는다. 일치하는 액터가 하나여야 한다. 로그에 `Fixture … skipped`가 남으면 원본 배치와 메시 이름을 확인한다.
- 복사기는 메시 이름을 비우고 기존 재질과 큐브로 조립한다. 후보 위치 (1685, −570)과 조작 지점 (1685, −684)은 실제 레벨에서 벽과 의자, 앞쪽 1m 접근 공간을 확인해야 한다. 누운 캐비닛의 충돌과 회피 경로, 물웅덩이가 벽에서 끊기는지도 함께 확인한다.

## 월드스캔 배치

상자나 서랍의 물자 배열에 `ETowerItem::Scanner`를 넣으면 가방에서 사용할 수 있다. 두 ‘무응답’ 맵의 101호와 106호 상자가 예시다. 탐지 반경은 기본 1200cm다.

- [TowerWorldScan.cpp](../../Source/ProjectSande/Tower/TowerWorldScan.cpp)가 발동 순간의 시야 마스크를 읽고 [WorldScan](../../Plugins/WorldScan/Source/WorldScan/Public/WorldScanComponent.h)에 표시할 경계 상자를 전달한다. 가구는 중심점, 긴 벽은 구간별로 가림 여부를 판정한다.
- `TowerWall`, `TowerDoor`, 캐릭터 이동을 막는 정적 메시 가구는 자동 인식한다. 그 밖의 정적 메시는 액터 또는 메시 컴포넌트에 `ScanTarget`을 지정한다. 제외하려면 `NoScan`을 지정한다. 바닥, 플레이어, 시신과 회차 중 생성한 물자·사건은 제외한다.
- 배회자와 청취자는 `UTowerEncounter`에서 살아 있는 개체만 받아 시야 밖에 있을 때 사용 순간의 위치와 메시 형태를 기록한다. `TowerEnemy` 태그만으로는 시신을 구별할 수 없다. 새 적을 추가할 때는 `StartWorldScan`의 대상 목록에도 등록한다. 스캔 표시는 실제 시야나 공격 판정에 영향을 주지 않는다.
- 별도 연결된 실내는 그 방에 있을 때만 스캔한다. 바깥에서 기존 외벽을 유지하려면 연결 준비 시 `FLink::ShellWall`에 원래 벽 액터를 저장한다.

## 검증

등록하지 않은 맵에서는 회차를 시작하지 않는다. 설정 오류가 있으면 로그에서 `Invalid TOWER floor`를 찾는다. 중복 방 ID, 잘못된 경계, 빠진 출구, 연결 정보와 사건 설정을 먼저 확인한다.

공통 오프라인 검사는 `ue.cmd test-combat capture -TestMap Backrooms`, `ue.cmd test-run capture -TestMap Backrooms`, `ue.cmd test-death capture -TestMap Backrooms`로 실행한다. `-TestMap`을 생략하면 아파트를 검사한다. 결과는 각각 `Saved/AgentTools/RunBackrooms`와 `Saved/AgentTools/Run`에 저장한다. 두 맵은 같은 전투 규칙을 검사하며, 104호 공간 연결 유무와 실제 경로 길이, 물자 위치는 각 맵의 구조에 맞게 확인한다.

[104호 전용 검사](../../Source/ProjectSande/Tower/Tests/TowerOfficeTest.cpp)는 `ue.cmd test-office`로 실행한다. `capture`를 붙이면 `Saved/AgentTools/Office`에 화면을 저장한다. 맵은 `/Game/Tower/Maps/Lvl_Backrooms`, 실행 옵션은 `-game -TowerOffline -TowerOfficeTest`다. 맵 이름이 다르면 실패한다.

투척·회수, 복사기 중복 사용, 가구 전도, 물 위 밀치기, 같은 맵 재시작을 독립적인 전투 상황으로 확인한다. 출력에서 `TOWER_OFFICE_TEST`와 실제 맵 경로를 함께 기록한다. 이 검사는 지점 간에 캐릭터를 옮기므로 직접 걷는 동선과 해상도별 표시도 따로 검토한다. 아파트의 `test-combat` 및 `walk-floor` 결과는 백룸 검증에 포함하지 않는다.

빌드 후에는 `Tower.Floors.Profiles` 자동화 검사로 등록과 기본 구성을 확인할 수 있다. `Tools/Backrooms/check_floor.py`는 에디터 없이 백룸의 설계 좌표와 가구 충돌을 정적으로 비교한다. 저장된 레벨과 실제 내비게이션은 플레이로 확인해야 한다. 두 맵에서 시작 위치, 문 양쪽 접근, 첫 방문·재방문, 통화, 전투와 도주, 출구 확정, 같은 맵 재시작을 차례로 확인한다.
