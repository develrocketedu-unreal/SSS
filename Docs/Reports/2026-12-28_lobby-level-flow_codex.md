# 로비와 인게임 레벨 전환

- 작업 ID `lobby-level-flow` · 작성자 Codex · 2026-12-28 · 로컬 구현 및 스탠드얼론 검증 완료
- 목표는 싱글플레이에서 로비로부터 출격한 뒤 전투 종료 결과에 따라 로비로 돌아가는 흐름을 제공하는 것이다.
- 분야는 Gameplay, Input / Presentation, Shared / Integration이다. AGENTS.md §§4–6, 8, 10–14 및 [웨이브 구현](2026-12-28_wave-system_codex.md), [TestLevel 연결](2026-12-28_wave-testlevel_codex.md), [CombatManager 이름 변경](2026-12-28_combat-manager-rename_codex.md)을 참고했다. 웨이브 코드는 PR #9와 #10으로 먼저 통합됐다.
- UE `5.9.0-61469031`. 시작 시 작업공간 에디터가 닫혀 있었고 Unreal MCP 읽기 호출은 연결 실패였다.
- 승인받은 `feature/lobby-game-flow`를 최신 `main` `beab41692d8e16caea562740ac59df015777e41e`에서 만들었다. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` `/main` 로컬 changeset 29, 시작 서버 head 32, 종료 head 33이다. 테스트에는 changeset 32의 전투 맵·관련 BP·웨이브 데이터를 사용했다. head 33은 캐릭터와 연출 애셋 변경이다.

## 변경 내용

- `System/LevelFlowSubsystem.h/.cpp`에 `ULevelFlowSubsystem`을 추가했다. GameInstance가 유지되는 동안 로비·전환 중·인게임 상태를 관리한다.
- `RequestStartRun`, `RequestReturnToLobby`, `GetFlowState`를 C++과 Blueprint에서 사용할 수 있다. 요청은 게임 스레드에서 동작하며, 반환값 `Queued`는 맵 전환을 예약했다는 뜻이다. 목적지 월드의 BeginPlay를 확인한 뒤 도착 상태로 바꾼다. 중복 요청, 다른 맵에서의 요청, 유효하지 않은 목적지에 구분된 결과를 반환한다.
- `DefaultGame.ini`에서 로비는 `/Game/Game/Levels/RobbyLevel`, 전투는 `/Game/Game/Levels/TestLevel`로 지정했다. 개발 콘솔 명령은 `ProjectYakuza.StartRun`과 `ProjectYakuza.ReturnToLobby`다. 기존 기본 시작 맵에서 로비로 먼저 이동할 때 복귀 명령을 사용할 수 있다.
- 로비에서 출격한 경우에만 인게임 맵의 `CombatManager` 한 개를 찾아 `OnCombatStateChanged`를 구독한다. 현재 상태도 조회해 이미 발생한 `Completed` 또는 `Failed`를 처리한다. 해당 결과를 받으면 로비 전환을 예약하고 월드 종료 시 구독을 해제한다.
- 기존 CombatManager, 플레이어 컨트롤러, UMG 및 Content 파일 변경은 해당 없음. 로비 강화 CSV·DataTable의 기존 체크아웃은 유지했다.

## 검증

- UE 5.9 `ProjectYakuzaEditor Win64 Development` UHT·컴파일·링크와 `git diff --check`를 통과했다. 첫 컴파일의 ActorIterator 증가 연산 오류를 수정했다. 기존 엔진 Fab 의존성 경고가 출력됐다.
- 격리된 스탠드얼론 실행에서 `RobbyLevel → TestLevel → RobbyLevel` 왕복을 확인했다. 출격 명령을 연속으로 호출했을 때 두 번째 요청은 `AlreadyTravelling`이었다. 기존 웨이브가 게임 시간 90초에 완료된 뒤 로비로 복귀했다. `ULevelFlowSubsystem`으로 이름을 맞춘 후 같은 왕복을 재검증했다.
- 이름 정리 전 동작 검증에서 `TestLevel` 직접 실행 중 출격 요청은 거부되고 수동 복귀 명령은 성공했다. 임시 복사본의 스테이지 시간을 0으로 설정해 구독 전에 발생한 전투 `Failed`도 로비 복귀로 이어지는 것을 확인했다. 테스트 후 임시 웨이브 데이터 복사본은 changeset 32 내용으로 복원했다.
- 로그는 임시 폴더 `ProjectYakuza-GameFlowRun-012276bdfb`의 `LevelFlowRoundTrip.log`, `ManualReturn.log`, `FailureReturn.log`에 있다. PIE, Cook·패키징, 엔진 여행 실패 이벤트의 강제 재현과 독립 리뷰는 미실시다.

## 인계 및 후속 작업

- 로컬 구현 및 스탠드얼론 검증을 완료했다. Git 커밋·push·PR 생성과 UVCS 체크인은 미반영이다.
- 자동 복귀를 로컬에서 확인할 때는 CombatManager가 배치된 changeset 32의 전투 맵과 관련 애셋 조합이 필요하다. 작업공간 changeset 29의 TestLevel은 CombatManager 배치 전 버전이다. 정식 UI·포탈을 만들면 출격·복귀 API에 연결하고 개발용 콘솔 호출을 정리한다.
- 별도 지시 없이 기존 두 테스트 맵을 목적지로 쓰고, 로비에서 출격한 전투의 완료·실패에 즉시 로비로 복귀하는 초기 흐름을 선택했다. 정식 결과·보상 흐름은 후속 구현 항목이다.
- 복구 시 이번 서브시스템 파일과 `DefaultGame.ini`의 LevelFlow 설정을 되돌린다. 소스·애셋 교차 게시 및 애셋 예약은 해당 없음.
