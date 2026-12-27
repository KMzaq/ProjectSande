# ProjectSande 개발 환경

## 빌드 방침

사용자가 명시적으로 빌드를 요청할 때만 해당 범위의 빌드를 진행한다. 수정 후 자동으로 컴파일, Live Coding, 쿠킹, 패키징 또는 배포 ZIP 생성을 하지 않는다. 빌드 요청 전에는 소스와 설정을 정적으로 검토하고 실행 검증이 필요한 부분을 구분해 알린다.

UE 5.9 기반 Win64 C++ 프로젝트다. 자세한 작업 순서는 [프로젝트 스킬](.agents/skills/projectsande-ue/SKILL.md)에 있다. Codex에서 `$projectsande-ue`로 호출할 수 있다.

프로젝트 루트에서 `.\ue.cmd help`로 명령을 확인한다. PowerShell 7에서는 `.\ue.ps1`도 같은 명령을 지원한다. 설치 경로가 다르면 현재 터미널의 `UE_ROOT`를 `Engine` 폴더가 들어 있는 UE 5.9 설치 경로로 지정한다.

| 작업 | 명령 |
|---|---|
| 엔진, 컴파일러, SDK 확인 | `.\ue.cmd doctor` |
| Visual Studio 솔루션 재생성 | `.\ue.cmd generate` |
| 에디터 타깃 규칙과 모듈 의존성 검사 | `.\ue.cmd check` |
| Win64 Development 빌드 | `.\ue.cmd build game` 또는 에디터를 닫은 뒤 `.\ue.cmd build editor` |
| 에디터 실행 | `.\ue.cmd open` |
| Tower v0.11 기본 플레이 | `.\PlayTower.cmd` 또는 `.\ue.cmd play` |
| GPT 전화 대화로 플레이 (외부 전송, 유료) | `.\PlayTowerGPT.cmd` 또는 `.\ue.cmd play-gpt` |
| 오프라인 회차와 사망 경로 검사 | `.\ue.cmd test-run capture`, `.\ue.cmd test-death capture` |
| 선제공격, 전술 행동, 소음 참전과 도주 검사 | `.\ue.cmd test-combat capture` (오프라인) |
| 백룸에서 같은 전투·회차·사망 검사 | `.\ue.cmd test-combat capture -TestMap Backrooms` (`test-run`, `test-death`도 동일) |
| 백룸 104호 투척·가구·재시작 검사 | `.\ue.cmd test-office capture` (오프라인) |
| 로컬 Ollama 응답을 사용하는 회차 검사 | `.\ue.cmd test-local capture` |
| 실제 GPT 응답을 사용하는 회차 검사 (외부 전송, 유료) | `.\ue.cmd test-gpt capture` |
| Win64 Development 패키징 | `.\ue.cmd package` |
| 팀 테스트용 Win64 빌드 | `.\ue.cmd package-team`으로 준비하고 중계 설정 확인 후 `.\Tools\Pack-TowerTeam.ps1`로 압축 |
| 아파트 조작과 시야 테스트 | `.\ue.cmd test` 또는 화면 캡처를 포함하는 `.\ue.cmd test capture` |
| 전 세대와 양쪽 복도 끝까지 이동 검사 | `.\ue.cmd walk-floor capture` |
| v0.01 조작 회귀 테스트 | `.\ue.cmd test-controls` |
| 열린 프로젝트와 MCP 연결 확인 | `.\ue.cmd mcp` |
| 도구 모음과 스킬 검색 | `.\ue.cmd tools Blueprint`, `.\ue.cmd skills unreal` |
| 기본 맵 등록과 게임 모드 클래스 로드 검사 | `.\ue.cmd smoke` |
| 에디터 로그 요약 | `.\ue.cmd log` |

## Tower v0.11

- 시작 맵은 `/Game/Tower/Maps/Lvl_Apartment`, 게임 모드는 `ATowerControlsGameMode`다. `Source/ProjectSande/Tower`의 컨트롤러와 HUD가 기존 `BP_TopDownCharacter`의 메시와 애니메이션을 사용한다.
- [플레이 가이드](Tower-Guide.md)를 참고한다. 101호에서 시작해 동쪽 비상계단에서 탈출을 확정하면 층을 통과한다. 체력이 0이면 사망한다. 일시 정지와 결과 화면에서 재시작하면 맵을 다시 불러온다.
- 닫힌 현관문이나 물건을 좌클릭하면 다가가 상호작용한다. E는 근처 대상 조사 또는 문 조작, Alt는 누르는 동안 대상 강조, Tab 또는 I는 가방, J는 기록, Esc는 취소나 일시 정지다. 문턱을 비워야 문을 닫을 수 있다.
- 바닥에 마우스를 올려 이동 경로와 거리를 확인한다. 좌클릭은 이동 및 목적지 변경, 우클릭은 정지다. WASD로 카메라를 이동하고 휠 버튼 드래그로 회전한다. 휠은 줌, Space는 캐릭터 추적 복귀, H는 안내 표시 전환이다.
- `UTowerRun`이 회차와 UI 상태를 관리한다. `TowerInteraction.cpp`에서 물건과 가방을, `TowerEvents.cpp`에서 103호 전화, 청취자, 안내 방송, 106호 잔상을 처리한다. `TowerItems.h`에 물건 10종과 8칸 가방 규칙이 있다.
- `UTowerEncounter`가 배회자와 청취자의 감지, 소음 참전과 행동 순서를 제어한다. 현재 위치에서 플레이어가 먼저 행동한다. 103호 경고 뒤 재도발 시에는 배회자가 먼저 한 차례 움직일 수 있다. 전환 연출은 Space로 건너뛴다.
- 매 플레이어 턴에 기본 이동 4m와 6 AP를 받는다. C로 조용한 걸음을 켜면 해당 구간의 거리를 두 배로 환산한다. 턴 누적 거리에서 4m를 뺀 초과분만 1m당 1 AP로 올림한다. AP가 0이어도 남은 기본 이동과 이미 지불한 거리는 쓸 수 있다.
- 배회자 클릭 또는 F는 접근 후 근접 공격 4 AP다. 미발각 선제공격 1회는 무료다. 피해는 약 0.4초의 접촉 시점에 처리한다. Q 밀치기, G 방어, 가방 투척은 각각 2 AP다. 문 조작과 바닥 물건 줍기는 각각 1 AP, 손전등은 3 AP다. V는 전술 시야, R은 턴 종료다. 청취자는 소리로 유인한다. 모든 적의 감지를 연속 두 번의 적 차례 동안 피하면 도주한다.
- 두 맵 모두 `test-combat`의 성공 표식은 `TOWER_COMBAT_TEST PASS`와 `TOWER_RUN_TEST PASS ending=combat`다. 실제 맵 경로도 함께 확인한다. 백룸 `test-office`는 `TOWER_OFFICE_TEST PASS`와 백룸 맵 경로, 가구 수, 재시작 여부를 확인한다.
- `UTowerPhone`은 Enter로 전송하고 Esc로 통화를 종료한다. 상대는 협조하거나 질문을 거절하고 조롱할 수 있다. 재통화 시에도 반응이 이어지며, 대처에 따라 단서나 물건을 받거나 반복 도발로 전투에 돌입할 수 있다.
- 기본 전화 대화는 Ollama의 `qwen3.5:4b`를 사용한다. `-TowerOffline`은 내장 대사만 사용한다. GPT 실행기는 `%LOCALAPPDATA%\ProjectSande\Private\OpenAI_API_Key.txt`에서 키 한 줄을 읽어 게임 프로세스의 `OPENAI_API_KEY`로 전달한다. 키는 로컬 사용자 폴더에만 두고 소스, 명령줄 인자, 로그, 배포물에 넣지 않는다.
- `UTowerSightComponent`가 캐릭터 기준 360도 시야와 탐색한 지형을 관리한다. 새 상호작용이나 HUD 표시는 `IsPointVisible`로 검사한다. `WasPointSeen`의 탐색 기록은 해당 플레이 세션에만 유지된다.
- 바닥에는 `TowerFloor`, 축에 정렬된 불투명한 직육면체에는 `TowerWall`을 붙인다. 현관문은 Y 방향으로 미끄러지는 Movable 패널이며 `TowerDoor`와 호수를 차례로 태그한다. 맵은 원점 기준 X·Y 각각 ±2304cm 내에서 시야 마스크를 사용한다.
- `Tools/build_apartment_map.py`는 `apartment_interiors.py`를 불러와 전용 맵과 재질을 재생성한다. `Tools/build_visibility_material.py`와 `Tools/build_apartment_sound.py`는 각각 시야 재질과 소리를 재생성한다. 생성한 에셋은 프로젝트에 포함되어 있어 일반 플레이나 빌드에 재생성이 필요하지 않다.
- `Saved/AgentTools/Apartment`의 게임 테스트 결과에서 `TOWER_APARTMENT_TEST PASS`를 확인한다. 전체 이동 검사는 `TOWER_WALK_FLOOR PASS`도 남긴다.
- `test-run`, `test-death`, `test-local`, `test-gpt`는 주요 구간 사이를 이동시켜 검사한다. `Saved/AgentTools/Run`의 로그에서 `TOWER_RUN_TEST PASS`와 결말을 확인한다. `capture`를 생략하면 렌더링 없이 실행한다. 실제 보행과 경로는 `walk-floor`로 별도 검사한다.
- `ue.cmd package`의 실행 파일 경로는 `Builds/Tower-0.11/Windows/ProjectSande.exe`다. 실행 파일과 같은 폴더의 게임 콘텐츠 및 엔진 파일을 함께 유지한다.
- 팀원용은 [팀 테스트 중계 안내](Tools/TeamRelay/README.md)를 참고한다. 팀 ZIP은 접속 코드를 포함하므로 팀 내부에서만 전달한다. 실제 OpenAI 키를 팀 설정이나 ZIP에 복사하지 않는다. 새 중계 호출을 개발할 때는 `node --test Tools/TeamRelay/test/phone.test.mjs`로 외부 호출 없이 검사한다.

## Tower v0.01 조작 테스트 맵

- 기존 `/Game/Tower/Maps/Lvl_Controls`는 별도로 유지한다.
- `Tools/build_controls_map.py`는 전용 맵과 재질을 다시 쓴다. 일반 빌드에는 필요하지 않다. 이동 가능한 바닥에는 `TowerFloor` 태그와 충돌이 필요하다.
- `Saved/AgentTools/Controls`의 게임 테스트 결과에서 `TOWER_CONTROLS_TEST PASS`를 확인한다. 테스트는 중앙 설비와 시작 지점의 위치를 기준으로 한다.

## 에디터 연결

- UE 내장 Unreal MCP를 사용한다. 에디터가 열린 상태에서 `codex mcp get unreal-mcp`로 [프로젝트 설정](.codex/config.toml)을 확인할 수 있다. 이미 시작한 대화에서 도구가 보이지 않으면 프로젝트에서 새 대화를 연다.
- 기본 주소는 `http://127.0.0.1:8000/mcp`다. 여러 에디터를 사용할 때는 각 에디터에 서로 다른 포트를 지정하고 이 프로젝트의 설정과 맞춘다. 에셋 수정 전 `.\ue.cmd mcp`가 현재 프로젝트 경로를 반환하는지 확인한다. Codex의 직접 연결은 URL만 사용한다.
- `.uasset`과 `.umap`은 에디터를 통해 변경한다. 소스는 `Source/ProjectSande`에 있고 실행 설정은 `Config/Default*.ini`에 있다. `Binaries`, `Intermediate`, `DerivedDataCache`, `Saved`는 생성 결과다. 헤드리스 검사별 로그와 결과는 `Saved/AgentTools/Smoke-*`에 남는다.
