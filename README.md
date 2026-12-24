# ProjectSande · TOWER

언리얼 엔진 5.9 기반의 싱글 플레이 쿼터뷰 탐색 게임입니다. 백룸 1층에서 물자를 찾고, 이상현상에 대처하며, 탐색하던 장소에서 턴제 전투를 진행합니다.

[게임 기획서와 에이전트 인계 안내](Docs/Tower/Tower-Design.md) · [공유용 PDF](Docs/Tower/Tower_Design_KO.pdf)에서 설계 의도, 현재 구현과 미정 사항, 시스템별 소스 위치를 확인할 수 있습니다. 이상현상의 숨은 조건과 해결 방법이 포함되어 있습니다.

## Windows에서 개발 시작하기

Unreal Engine 5.9, Visual Studio의 C++ 게임 개발 도구, Windows SDK, Git과 Git LFS가 필요합니다. Visual Studio 구성은 [.vsconfig](.vsconfig)를 참고하세요.

```powershell
git lfs install
git clone https://github.com/KMzaq/ProjectSande.git
Set-Location ProjectSande
git lfs pull
git lfs fsck
.\ue.cmd doctor
```

엔진 설치 경로를 자동으로 찾지 못하면 현재 PowerShell에서 `$env:UE_ROOT = 'D:\Epic Games\UE_5.9'`처럼 실제 설치 경로를 지정하세요. 그 아래에 `Engine` 폴더가 있어야 합니다.

최초 실행 전에 에디터를 닫고 아래 명령으로 로컬 에디터 모듈을 준비합니다.

```powershell
.\ue.cmd generate
.\ue.cmd build editor
.\ue.cmd open
```

시작 맵은 `/Game/Tower/Maps/Lvl_Backrooms`입니다. `PlayTower.cmd`로 백룸 1층을, `PlayApartment.cmd`로 기존 테스트 아파트를 열 수 있습니다. 두 맵 모두 에셋이 포함되어 있습니다. 조작은 [플레이 가이드](Tower-Guide.md), 맵 구성은 [백룸 제작 안내](Tools/Backrooms/README.md)를 참고하세요.

[새 층 추가 안내](Docs/Tower/Adding-Floors.md)에 층 설정 등록 예시와 방, 물자, 적, 이상현상을 선택하는 방법을 정리했습니다.

## 함께 작업하기

1. 쓰기 권한이 있으면 최신 `main`에서 기능별 브랜치를 만드세요. 외부 기여자는 포크에서 작업한 뒤 Pull Request를 열 수 있습니다.
2. 맵과 블루프린트는 자동 병합하기 어렵습니다. 같은 파일을 수정하기 전에 작업자를 정하고 필요하면 `git lfs lock Content/Tower/Maps/Lvl_Backrooms.umap`으로 잠그세요. 병합 후에는 `git lfs unlock`에 같은 경로를 지정하세요.
3. 에셋의 이동과 이름 변경은 에디터에서 진행하세요. 변경된 참조, 외부 액터와 오브젝트 파일도 함께 커밋하세요.
4. 커밋 전 `git status`, `git diff --cached`, `git lfs status`를 확인하세요. 브랜치를 푸시한 뒤 PR에 변경한 맵, 테스트 결과와 확인할 부분을 적으세요.

## 전화 대화와 비밀값

기본 플레이에는 API 키가 필요하지 않습니다. 로컬 Ollama를 사용할 수 있고, 실행 인자 `-TowerOffline`은 내장 대사만 사용합니다. GPT 모드는 별도로 설정해야 하며 외부 전송과 요금이 발생합니다. [팀 중계 안내](Tools/TeamRelay/README.md)를 참고하세요.

API 키, 팀 설정 파일, 팀용 ZIP, 로그는 공개 저장소나 이슈에 올리지 마세요. 팀용 ZIP에는 비용을 발생시킬 수 있는 접속 코드가 들어 있습니다. 외부 PR을 검토할 때는 비밀값이 없는 환경에서 실행하세요.

Git LFS 설치 후 아래 명령으로 커밋 전 검사기를 설치할 수 있습니다. 기존 훅이 있으면 내용을 검토하여 직접 통합하세요.

```powershell
if (!(Test-Path -LiteralPath .git/hooks/pre-commit)) {
    Copy-Item -LiteralPath .githooks/pre-commit -Destination .git/hooks/pre-commit
}
```

검사기는 스테이징된 Git 파일과 로컬 LFS 원본에서 알려진 키 형식과 민감한 파일 경로를 검사합니다. 모든 종류의 비밀을 탐지할 수는 없습니다. 전체 인덱스 검사는 Python 3으로 `python Tools/check_public_git.py --all`을 실행하세요.

## 프로젝트 구성

- [게임 코드](Source/ProjectSande/Tower)와 [회귀 테스트](Source/ProjectSande/Tower/Tests)
- [맵과 에셋](Content/Tower) 및 [공간 연결 메모](Tools/TowerSpaceLinks.md)
- [엔진 설정](Config)과 [개발 명령 안내](AGENTS.md)
