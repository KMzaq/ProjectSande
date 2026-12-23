---
name: projectsande-ue
description: Work on ProjectSande in Unreal Engine 5.9 on Windows. Use for C++ gameplay, Blueprint and map editing, Unreal MCP, builds, log diagnosis, and headless verification in this project.
---

# ProjectSande UE 5.9

`ProjectSande.uproject`가 있는 폴더에서 PowerShell로 실행한다. `.\ue.ps1 doctor`로 엔진과 도구를 확인한다. 별도 설치 경로를 쓸 때는 `$env:UE_ROOT`를 Engine 폴더의 상위 경로로 지정한다. 이 설치본에는 `RunUBT.bat`가 없으므로 `Build.bat`를 사용한다.

## 게임 코드

`Config/DefaultEngine.ini`와 작업할 맵의 게임 모드 오버라이드를 확인한다. Tower v0.02의 초기 맵은 `/Game/Tower/Maps/Lvl_Apartment`, 기본 게임 모드는 `ATowerControlsGameMode`다. `Source/ProjectSande/Tower`에 컨트롤러, HUD, 시야 컴포넌트, 조작 및 아파트 테스트가 있다. 캐릭터는 `ACharacter`를 상속한 `BP_TopDownCharacter`다. 원본 TopDown, Strategy, TwinStick 맵은 별도 템플릿이다.

## 에디터 작업

1. 에셋을 바꾸기 전과 에디터 재접속 시 `.\ue.ps1 mcp`로 프로젝트 절대 경로와 엔진 버전을 대조한다. 다른 프로젝트가 응답하면 포트를 먼저 바로잡는다. 시간 초과가 발생하면 에디터 실행 여부와 샌드박스의 로컬 연결 권한을 확인한다.
2. `unreal-mcp`의 `list_toolsets` 또는 `.\ue.ps1 tools Blueprint`로 도구 모음을 찾는다. `describe_toolsets`와 `describe_tools`로 매개변수를 확인하고 `call_tool`에 `toolset_name`, `tool_name`, `arguments`를 전달한다. 순서대로 호출하고 작업 대상 패키지만 저장한 후 결과를 다시 조회한다.
3. `.\ue.ps1 skills` 또는 `ToolsetRegistry.AgentSkillToolset.ListSkills`로 에디터 스킬을 찾는다. `GetSkills`에 `skillPaths` 배열을 전달해 필요한 지침을 읽는다. 에디터가 닫혀 있으면 `Engine/Extras/AgentTools/Skills/<name>/SKILL.md`에서 `unreal-build-diagnosis`, `unreal-headless-run`, `unreal-log-triage`, `unreal-trim` 중 필요한 지침을 확인할 수 있다.

현재 대화에 MCP 도구가 아직 표시되지 않으면 CLI로 직접 호출할 수 있다. 레벨 도구의 입력 형식을 확인하는 예시다.

```powershell
.\ue.ps1 mcp describe_toolsets '{"toolset_names":["EditorToolset.LevelToolset"],"include_schemas":true}'
```

## 검증

- `.\ue.ps1 check`로 타깃 규칙과 모듈 의존성을 검사한다. 이 단계에서는 C++ 컴파일과 링크를 생략한다.
- `.\ue.ps1 build game`은 Win64 Development 게임을 빌드한다. `.\ue.ps1 build editor`는 프로젝트가 닫힌 상태에서 에디터 모듈을 링크한다. 열린 에디터에서는 구현부만 수정했을 때 Live Coding을 고려하고 사용자의 미저장 작업을 보존한다.
- `.\ue.ps1 smoke`는 디스크에 저장된 기본 맵 등록 여부와 게임 모드 클래스 로드를 검사한다. 실패 시 `Saved/AgentTools/Smoke-*/result.json`과 `editor.log`를 확인한다. 플레이 동작은 필요에 따라 PIE에서 별도로 검증한다.
- `.\ue.cmd play`로 플레이한다. `.\ue.cmd test capture`는 아파트 시야와 문, 카메라를 검사한다. `.\ue.cmd walk-floor capture`는 6세대와 양 끝 복도를 순회한다. 로그와 PNG는 `Saved/AgentTools/Apartment`에 남는다. v0.01 조작 맵은 `.\ue.cmd test-controls capture`로 검사한다.
- `.\ue.ps1 log` 또는 `.\ue.ps1 log <경로>`로 오류를 요약한다. 에픽 로그인 인수가 포함될 수 있는 로그의 실행 명령줄은 공유하지 않는다.
