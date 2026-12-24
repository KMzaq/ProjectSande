# TOWER · 01구역 별관

누렇게 변색된 벽지와 얼룩진 카펫, 부분적으로 꺼진 형광등이 반복되는 사무 공간이다. 같은 01 표지판을 서로 다른 교차로에 두어 방향 감각을 흐리게 했다. 가구는 청록색과 낡은 철제 색으로 구분했다.

## 플레이 맵

기본 레벨은 `/Game/Tower/Maps/Lvl_Backrooms`다. 프로젝트 루트의 `PlayTower.cmd` 또는 `.\ue.cmd play`로 연다. 기존 `Lvl_Apartment`는 `PlayApartment.cmd` 또는 `.\ue.cmd play apartment`로 연다. 아파트 회귀 검사와 `walk-floor`는 계속 아파트를 사용한다.

101호 대기실에서 시작한다. 미닫이문을 열고 복도의 초록색 화살표를 따라가면 비상계단에 도착한다. 물자 조사, 103호 통화, 소음 유인, 전투와 계단 탈출은 기존 TOWER 회차 규칙을 따른다.

| 구역 | 배치와 역할 |
| --- | --- |
| 101 대기실 | 정수기와 대기 의자, 출발 물자 |
| 102 기록실 | 캐비닛 사이에서 일지와 열쇠 수색 |
| 103 교환실 | 붉은 전화기와 통화 도중 적이 나타날 수 있는 통로 |
| 104 복사실 | 두 번 반복되는 집기, 배회자 순찰로와 안쪽 물자. 아파트의 창문 연결 없이 방 전체가 맵에 들어 있다. |
| 105 창고 | 상자와 칸막이로 나뉜 통로, 잠긴 서랍 |
| 106 반사실 | 서로 마주 보는 의자와 잔상 사건 |

`floorplan.py`는 cm 단위 배치도다. `playable.py`는 `ATowerControlsGameMode`, 시작 위치, 이동 영역, 조명과 충돌을 지정한다. 상호작용 판정과 적은 게임이 시작될 때 C++에서 생성한다. 전화기·승강기·비상계단은 메시의 위치와 `TowerInteraction.cpp`의 좌표를 함께 수정한다. 복도의 독립형 비상벨은 회차가 시작될 때 생성된다.

`SlidingDoor`는 폭 180, 두께 16, 높이 136이며 피벗은 중앙이다. Z=68에 놓고 `Movable`, `BlockAll`, 액터 태그 `TowerDoor`와 호수 순서로 설정한다. 문이 열리면 +Y로 180 이동한다. `Room101`~`Room106`은 벽과 바닥 겸용 표지이고 `EscapeTrail`은 로컬 +Y가 진행 방향이다.

프로젝트 루트에서 `python -B Tools/Backrooms/check_floor.py`로 문 양쪽, 물자 접근과 적 경로를 정적으로 점검할 수 있다. 맵을 다시 만들 때만 아래 UE Python 예시의 경로 설정 후 `from Backrooms import playable`과 `await playable.create(replace=True)`를 실행한다. 이 호출은 플레이 맵의 수동 편집을 덮어쓴다. 저장된 맵을 열어 `playable.inspect_floor()`로 시작점, 게임 모드, 충돌과 태그를 확인할 수 있다.

## 전시 맵

콘텐츠 브라우저에서 `/Game/Tower/Environment/Backrooms`를 연다. 저장된 에셋으로 바로 작업할 수 있다.

- `Showcase/Lvl_BR_Quarter`는 천장을 걷어 내고 136cm 높이의 벽으로 구성한 쿼터뷰 배치 예시다.
- `Showcase/Lvl_BR_Interior`는 같은 평면에 260cm 높이의 벽과 천장, 형광등, 고정문을 조립한 실내 예시다.
- 월드 아웃라이너의 `Annex/View`에서 `Annex view` 카메라를 선택하고 파일럿 모드로 보면 예시 구도를 확인할 수 있다. 그림자 표현은 에디터의 엔진 퀄리티 설정에 따라 달라진다.

두 전시 맵은 가로 24m, 세로 19.2m다. `GameModeBase`를 사용하므로 회차, 문 조작과 탈출 판정이 실행되지 않는다.

## 모듈 배치

`Meshes`의 이름은 모두 `SM_BR_`로 시작한다. 단위는 cm이며 배치 시 스케일 1을 권장한다.

| 부품 | 치수와 배치 |
| --- | --- |
| `Floor120x120`, `Floor240x120`, `Floor240x240` | 중앙 상면이 피벗이다. Z=0에 두면 바닥이 아래로 20 내려간다. 예시 맵은 240×240을 사용한다. |
| `WallLow*`, `WallFull*` | 길이 60·120·240·480, 두께 20. 벽 아래 중앙이 피벗이다. 로컬 X축을 따라 길어지며 90도 단위로 돌려 조립한다. |
| `ColumnLow*`, `ColumnFull*` | 20×20 모서리 연결재와 60×60 독립 기둥이다. 벽과 같은 높이의 것을 고른다. |
| `Ceiling240` | 240×240 흡음판과 60 간격 격자다. 격자 아래가 Z=260이 되게 놓는다. |
| `FluorescentOn`, `FluorescentHalf`, `FluorescentOff` | 120×60 한 칸에 맞는 정상·한 줄 점등·소등 상태다. Z=260에 놓고 긴 변을 격자 두 칸에 맞춘다. |
| `ReturnVent` | 60×60 한 칸에 맞는 환풍구다. 천장 아래쪽에서 보이도록 Z=260에 놓는다. |

예를 들어 바닥 중심이 (0, 0, 0)이면 X 방향 벽 중심을 (0, 130, 0)에 놓아 240cm 바닥의 바깥쪽 모서리에 맞춘다. 벽지의 한 폭은 60cm다. 벽 두 개를 직각으로 연결할 때는 모서리의 20×20 공간을 기둥으로 채운다.

형광등 메시에는 발광 재질이 있다. 주변 표면을 밝히는 실제 조명은 `Annex/Lights`의 Rect Light와 약한 보조광이다. 같은 밝기를 원하면 조명도 함께 복제한다. 예시에서는 조명 중심을 Z=244로 두고 하향 배치했다. 정상 점등은 2,600lm, 한 줄 점등은 1,060lm다. 쿼터뷰에서는 조명만 유지한다.

## 가구와 벽 부착물

- `FileCabinet`, `WaterCooler`, `WaitingChair`, `OfficeDesk`, `CrtTerminal`, `ArchiveBox`, `UtilityCart`, `WasteBin`, `LoosePapers` 9종은 바닥 중앙이 기준이고 앞면은 로컬 -Y다. 책상과 카트 상판 높이는 75, 캐비닛은 108, 상자는 32다.
- `ServiceDoor`, `ExitSign`, `Sector01`, `AlarmBell`, `LightSwitch`, `WallSocket`은 뒷면 하단 중앙을 벽 표면에 맞춘다. 앞면은 로컬 -Y다. 고정문은 폭 120, 높이 224인 장식물로 문 뒤의 벽이 충돌을 담당한다.
- 바닥·벽·기둥과 종이를 제외한 가구에는 박스 단순 충돌이 있다. 천장 부품, 종이, 벽 부착물의 예시 액터는 `NoCollision`이다.
- TOWER용 레벨에 새로 배치할 때는 액터 태그에 바닥은 `TowerFloor`, 시야를 차단하는 축 정렬 벽과 기둥은 `TowerWall`을 넣는다. 예시 액터를 복제하면 이 태그가 유지된다. 고정문에는 `TowerDoor`를 붙이지 않는다.

## 원본과 재생성

`Materials`에는 표면과 페인트용 마스터 2종, 인스턴스 23종이 있다. `Textures`에는 벽지·카펫·흡음판마다 1024×1024 색상(`_C`, sRGB), 탄젠트 노멀(`_N`), 거칠기(`_R`, 선형) 맵을 저장했다.

`geometry.py`는 메시와 UV, `architecture.py`는 구조물, `props.py`와 `fixtures.py`는 소품, `thresholds.py`는 플레이용 문과 표지·전화기 등을 정의한다. `assets.py`는 UE Geometry Script로 정적 메시와 재질을 저장하고 `showcase.py`가 전시 맵을 배치한다.

다음 과정은 원본을 변경할 때만 사용한다. 같은 이름의 별관 에셋과 전시 맵에 직접 한 수정은 재생성 시 덮어쓴다. 편집용 레벨은 다른 이름으로 복제해 둔다.

1. 텍스처를 바꿀 때는 프로젝트 루트에서 NumPy와 Pillow가 있는 Python으로 `python Tools/Backrooms/surfaces.py Saved/Backrooms/Textures`를 실행한다.
2. 에디터에서 미저장 작업을 정리하고 `.\ue.cmd mcp`로 프로젝트 경로를 확인한다.
3. UE 5.9 MCP의 Python 도구에서 아래 코드를 실행한다. 최상위 `await`를 지원하는 세션용이다. 기존 텍스처를 유지하면 `import_surfaces`를 생략할 수 있다.

```python
from pathlib import Path
import sys
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(root / 'Tools'))
from Backrooms import assets, showcase

await assets.import_surfaces()
await assets.materials()
await assets.meshes()
await showcase.assemble(low=False, save=True)
await showcase.assemble(low=True, save=True)
```

