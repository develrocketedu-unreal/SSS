# 전투 재화 정산 리뷰 후속 조치

- combat-settlement-review-followup · Codex · 2026-12-30 · 구현 및 로컬 검증 완료. Pawn 유실·종료 이후 보상 입력·저장 실패 후 맵 이동을 검증하고 실패 안내를 WBP로 옮겼다.
- Gameplay · Input / Presentation · Shared / Integration. AGENTS.md 5~8·10~12절 및 [선행 정산 작업](2026-12-30_combat-currency-settlement-and-notice_codex.md) 참고. 관련 PR 없음.
- UE 5.9.0-61469031 Win64. 시작 시 작업공간 Unreal MCP 연결 거부. 격리 에디터 MCP에서 프로젝트·PIE·WBP 편집 기능을 확인했다. 최종 작업공간 DLL과 격리 DLL의 해시를 대조했다.
- Git `feature/lobby-profile-and-game-flow` `29ee45f7a79dd69f1f0da6b7986d8e9709ad6f69` 및 기존 로컬 정산 변경, 원격 main `95fbb65bd927de10765c2d389342d1c39378ce11`, UVCS 작업공간 `/main cs50` 서버 최신. 실제 사용자 세이브는 임시 검증 프로필과 분리했고 원본 해시가 검증 전후 일치했다.

## 변경

- `LevelFlowSubsystem.cpp/.h`에서 실제 증강 선택이 보상을 반영한 직후 발생하는 `OnChoicesChanged`를 받아 이번 판 누계를 기록한다. 기존 전투 관리자의 `Running`과 `BossBattle` 중 획득분을 기록하고, `Completed`·`Failed` 판정은 기록값을 한 번 정산한다. 성장 컴포넌트가 없는 경우 로그를 남긴다.
- 정산 대기 금액은 같은 GameInstance 수명 동안 맵 변경 후에도 유지된다. 저장에 성공하면 금액을 비운다. 로비 초기화 때 상점이 잔액을 표시하기 전에 재시도하고, 실패가 계속되면 다음 출격·복귀 요청에서도 재시도한다. 앱을 닫았을 때 저장 장애까지 복구하는 파일은 이번 범위에서 다루지 않았다.
- 전용 `WBP_LevelFlowNotice`가 안내 레이아웃·위치·글꼴을 소유한다. `LevelFlowNoticeWidget.cpp/.h`가 메세지 전달과 표시 수명을 처리하며 표시 시간은 WBP 기본값에서 편집할 수 있다. `DefaultGame.ini`의 게임플로우 설정에서 클래스 경로를 읽고 전용 폴더를 Cook 항목에 지정했다. 공용 전투·성장 코드와 기존 UI 애셋 변경은 해당 없음이다.
- `/Game/Game/UI/LevelFlow/WBP_LevelFlowNotice.WBP_LevelFlowNotice`는 새 전용 패키지이며 기존 서버·로컬 패키지와 중복이 없었다. UE 에디터에서 편집·컴파일·저장하고 로컬 UVCS의 새 폴더와 파일을 추가했다. 기존 애셋 잠금과 변경 리비전은 해당 없음이며 체크인은 미반영이다.
- `SaveCombatReward()`의 기존 프로필 유효성, 양수, 잔액 유효성, int64 합산 범위 검사를 확인했다. 복제본 저장 후 프로필 포인터를 교체하고, 실패하면 메모리와 원본 슬롯을 모두 유지한다.

## 검증

- 변경 전 격리 PIE에서 전리품 회수 100 획득 뒤 Pawn을 제거했다. `Player lost`로 로비로 돌아갔고 300 잔액과 슬롯 파일이 그대로였다. 기본 체력 0 패배는 선행 시험에서 Pawn이 유효한 상태로 저장에 성공한 경로이며, 이번에는 Pawn 제거 경로를 별도로 재현했다.
- 변경 후 같은 Pawn 제거 조건에서 300 → 400이었다. 실제 `Completed` 상태도 격리 스테이지 시간 단축으로 재현했고 400 → 500이었다.
- 슬롯을 읽기 잠금하고 패배시켰다. 테스트로 패배 후 전리품 회수 100을 더 주어 Growth 누계를 200으로 만들어도 정산 대기는 패배 전 100이었다. 잠긴 상태로 로비로 강제 이동하고 출격을 다시 요청해도 원본 슬롯과 잔액 500이 유지됐다. 잠금을 풀고 출격하니 600이 됐고, 복귀 이후에도 중복 합산되지 않았다.
- 별도 판에서 저장 실패 후 잠금을 풀고 로비를 열자 상점 첫 표시부터 700이었으며, 새 PIE에서 700을 저장 슬롯에서 다시 읽었다.
- 보유한 강화 행을 격리 메모리에서 제거해 기본 능력치로 전투를 시작했고 `WBP_LevelFlowNotice_C`의 실패 문구와 표시 후 자동 제거를 확인했다. 저장 실패 안내도 전투·로비에서 각각 확인했다. 격리 테스트에서 메모리로 바꾼 기존 애셋은 디스크에서 다시 읽었다.
- Win64 Development Editor 빌드, WBP 컴파일 및 `MessageText` 바인딩, 자동화 85/85, `git diff --check` 통과. 기존 Fab 의존성 및 테스트 BP의 Growth 이름 충돌 경고를 확인했다. 패키징·독립 팀 리뷰는 미검증이다.
- 기록은 `%TEMP%/ProjectYakuza-review-combat-settlement-build.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `review-combat-settlement-baseline-pie.log`, `review-combat-settlement-final-pie.log`, `review-combat-settlement-evidence.json`, `review-settlement-upgrade-failure-wbp.png`, `review-settlement-save-failure-wbp.png`에 있다.

## 인계

- 소스와 공용 설정을 반영한 빌드에서 새 WBP를 함께 검증한다. 위젯은 새 네이티브 부모 클래스가 있는 빌드에서 편집한다. 후속 인계는 이번 작업 ID의 소스와 UVCS 변경을 상호 참조한다.
- 철회 시 이번 게임플로우·위젯 소스와 설정, 해당 새 위젯을 동일 기준으로 함께 되돌린다. Git 커밋·푸시·PR 변경과 UVCS 체크인은 미반영이다.

## 안내 위젯 객체 유효성 보강

- 시점과 기준은 같은 브랜치 `29ee45f`의 로컬 작업 트리, UVCS `cs50`, UE 5.9.0-61469031이다. 작업공간 Unreal MCP 읽기 요청은 연결이 거부됐다.
- `LevelFlowNoticeWidget.cpp`에서 `ShowMessage()`가 문구 설정과 화면 추가 전에 `MessageText`와 월드의 유효성을 검사한다. 유효하지 않으면 위젯 이름과 두 객체의 상태를 경고로 기록하고 반환한다. 정상 경로는 확인한 월드에 기존 해제 타이머를 등록한다. 애셋 변경은 해당 없음이다.
- Win64 Development Editor 빌드와 `git diff --check`를 통과했다. 결손 객체를 강제로 만드는 PIE는 미검증이다. 빌드 로그는 `%TEMP%/ProjectYakuza-level-flow-notice-validity-build.log`에 있다.
