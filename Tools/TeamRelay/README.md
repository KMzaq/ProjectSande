# Tower 103 팀 테스트

**팀원**은 `Builds/Tower-0.11-Team`의 팀 ZIP을 전부 풀고 `ProjectSande.exe`를 실행한다. 103호 수화기에 '팀 GPT · 외부 전송'이 보이면 팀용 설정을 읽은 상태다. 일시적인 오류가 발생하면 게임이 0.5초 후 동일한 요청을 한 번 더 보낸다. 응답을 받지 못하면 해당 질문만 내장 대사로 처리하며, 통화를 유지한 채 다음 질문을 보내면 GPT에 다시 요청한다.

팀 중계와 직접 GPT 모드에서 통신 실패, HTTP 408·500·502·503·504, 사용할 수 없는 200 응답이 재시도 대상이다. 인증 실패와 사용 한도 오류에는 같은 질문을 자동으로 다시 보내지 않는다. 요청당 제한 시간은 10초다. 게임 로그의 `TOWER_PHONE` 행에는 실패한 요청의 경로 구분, 시도 번호, HTTP 상태와 처리 방식이 남는다. 통화를 끊으면 재시도 예약과 진행 중인 요청이 취소된다.

## 103호 대화 호환성

- v2 클라이언트도 기존 다섯 필드와 교대 발화 순서를 유지한다. `X-Tower-Context` 헤더는 `v2`로 시작하며 이번 대화에 필요한 상태만 미리 정한 태그로 보낸다. 이름, 자유 입력, 가방 전체 목록, 키는 이 헤더에 넣지 않는다. 서버는 알 수 없거나 서로 모순되는 태그를 거절한다.
- 경고·화해, 약속, 확인된 증거, 고백과 녹음기 지급 위치는 게임이 회차 안에서 관리한다. 프롬프트에 이전 지급 위치가 있어도 지금 소지한 물건을 뜻하지 않는다. 단서를 주는 턴의 v2 모델은 24자 이내의 도입부만 만들고 게임이 목소리별 공략 문장을 붙인다.
- 구버전 클라이언트에는 기존 형식으로 응답한다. 새 클라이언트가 구버전 중계에 연결하면 중계는 새 헤더를 무시한다. 이 경우에도 게임은 판정과 지급을 담당하고, 중계가 보낸 공략의 도구를 바탕으로 올바른 방향을 담은 대사를 완성한다. 팀 GPT의 새 인물 지침과 기억 태그를 사용하려면 중계 소스도 별도로 배포해야 한다.
- 발화 판정은 `TowerPhoneInput.cpp`, 화자별 설정은 `TowerPhoneVoices.h`, 회차 기억과 단서 검증은 `TowerConversation.cpp`에 있다. 태그를 추가할 때는 같은 변경에 `worker/index.mjs`의 허용 목록과 `test/phone.test.mjs`의 호환성 검사도 포함한다.

**운영자**는 본인이 배포한 중계 주소의 루트 경로에서 `online`을 확인할 수 있다. 이 상태는 서버의 응답 여부만 보여 준다. 실제 GPT 연결은 별도 게임 테스트로 판별한다. 운영 주소, 관리용 프로젝트 ID와 접속 코드는 공개 저장소에 남기지 않는다.

## 권한 관리

- 서버의 `OPENAI_API_KEY`와 `TOWER_ACCESS`는 각각 Sites 비밀값이다. 클라이언트에는 후자만 배포한다. 대화 요청은 지정된 모델, 고정된 103호 상황과 최근 네 쌍 이내의 발화로 제한한다. 중계 서버에는 별도 기간, 횟수 제한이나 대화 데이터베이스가 없다.
- ZIP이나 압축 해제 폴더를 얻은 사람은 팀 권한으로 API 비용을 발생시킬 수 있다. 공개 배포하지 않는다. 테스트를 마치면 사이트를 비공개로 전환하거나 `TOWER_ACCESS`를 제거하고 재배포한다. 기존 접속 코드를 교체하면 이전 빌드의 인증도 무효화된다.
- 개인 PC의 키 파일 변경은 중계 서버에 반영되지 않는다. 키를 교체할 때는 Sites의 `OPENAI_API_KEY`를 별도로 변경하고 재배포한다. 키나 접속 코드를 콘솔·소스·메신저에 그대로 남기지 않는다.
- 소스는 `worker/index.mjs`이고 Sites의 Worker ESM 엔트리는 `worker/index.js`다. 원격 프로젝트의 작업본을 열고 변경 사항을 반영한다. 테스트용 로컬 복사본과 빌드 결과는 `Saved` 아래에 있으므로 장기 보관용으로 사용하지 않는다.

## 다시 만들기

기존 배포본과 플레이 기록을 보존하려면 `.\ue.cmd package-team Optimized`처럼 폴더 이름을 지정한다. 결과는 `Builds/Tower-0.11-Team/Optimized/Windows`에 생성된다. 처음에는 이 폴더의 `ProjectSande/TowerTeam.json`에 기존 팀 설정을 복사하고 `.\Tools\Pack-TowerTeam.ps1 -Label Optimized`로 압축한다. 두 명령에 같은 이름을 사용한다. 아래는 폴더 이름을 생략했을 때의 경로다.

1. `node --test Tools/TeamRelay/test/phone.test.mjs`로 모의 검증한다.
2. `.\ue.cmd package-team`으로 전용 빌드를 만든다. 개인용 빌드는 별도로 유지된다.
3. `Builds/Tower-0.11-Team/Windows/ProjectSande/TowerTeam.json`을 확인한다. 처음 생성한 경우 `endpoint`에는 HTTPS 중계 주소 뒤에 `/v1/tower/phone`을 붙이고, `access`에는 서버와 동일한 팀 접속 코드를 설정한다. 기존 파일은 재빌드 시 유지한다. 이 파일은 Git에 추가하지 않는다.
4. `.\Tools\Pack-TowerTeam.ps1`로 새 ZIP을 만든다. 기존 ZIP이 있으면 파일명에 시각을 추가한다.
5. `ProjectSande.exe -TowerRunTest -TowerOffline -TowerRetryTest -TowerSeed=103`은 실제 API 호출 없이 발화 판정, 연속 502 오류와 복구, 잘못된 단서, 인증 및 한도 오류, 대기 중 통화 종료, 가방이 찬 경우의 지급, 재통화 인사와 기억을 검사한다. 로그에서 `TOWER_RUN_TEST PASS`와 `retry_mock=1`을 확인한다.
6. 다른 위치에 ZIP을 풀고 `ProjectSande.exe -TowerRunTest -TowerLLMTest -TowerSeed=103 -TowerCapture`로 실행한다. 실제 API 대화 두 건과 필요시 재시도 비용이 발생한다. 게임 로그에 `TOWER_TEAM_CONFIG OK` 및 `TOWER_RUN_TEST PASS ending=clear model=1`이 모두 남아야 한다.
