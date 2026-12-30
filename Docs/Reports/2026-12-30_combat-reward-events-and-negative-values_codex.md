# 전투 보상 변경 이벤트와 비정상 정산값 검토

- combat-reward-events-and-negative-values · Codex · 2026-12-30 · 리뷰, 제한된 보강, 로컬 검증 완료. 보상 누계 쓰기 경로, 종료 기준, 음수 대기값을 확인했다.
- Gameplay · Shared / Integration. AGENTS.md 5~7·10~12절과 [선행 정산 리뷰](2026-12-30_combat-settlement-review-followup_codex.md) 참고. 연결 PR 없음.
- 시작 환경은 UE 5.9.0-61469031 Win64, Git `feature/lobby-profile-and-game-flow` `29ee45f7a79dd69f1f0da6b7986d8e9709ad6f69` 및 기존 로컬 정산 변경, 원격 main `95fbb65bd927de10765c2d389342d1c39378ce11`, UVCS `/main cs50`이다. 작업공간 Unreal MCP 연결이 거부돼 동일 해시 DLL과 기존 검증용 애셋을 격리 에디터의 MCP에서 사용했다. 기존 로컬 위젯과 실제 저장 슬롯의 해시가 검증 전후 일치했다.

## 결과와 변경

- 실게임에서 `UGrowthComponent::ApplyCurrencyReward()`만 누계에 쓰고, 이 함수는 양의 정수 및 int64 범위를 검사한다. 증강 선택이 누계 갱신을 완료한 뒤 `OnChoicesChanged`를 보낸다. 현 C++에는 처치·보스·종료 시 이 누계를 추가로 쓰는 경로가 없고 별도 보상 변경 이벤트도 없다.
- `LevelFlowSubsystem`은 전투 활성 상태에서 받은 기록값을 종료 순간에 확정한다. 현재 지급 경로가 모두 기록되고, 종료 시 무조건 다시 읽으면 종료 뒤 외부 입력까지 집계할 수 있으므로 기존 방식을 유지했다. 신규 보상 지급 경로를 추가하는 경우 이벤트의 계약과 종료 시점을 함께 재검토한다.
- 비정상적으로 음수인 `PendingCombatReward`는 경고를 기록하고 0으로 정리한 뒤 복귀를 계속한다. 양수 보상의 실제 저장 오류는 기존 방침에 따라 보상을 보존하고 맵 이동을 중단한다.
- 해당 변경은 `Source/ProjectYakuza/Private/System/LevelFlowSubsystem.cpp`의 정산 가드와 주석이다. 이번 작업의 공용 성장 코드, 설정, 애셋 변경·잠금·체크인은 해당 없음이다.

## 검증 및 인계

- 기존·수정 Win64 Editor에서 Rider 네이티브 디버거로 `RequestReturnToLobby`의 중단점을 확인하고 임시 PIE 객체의 대기값을 0에서 -100으로 주입했다. 기존 빌드는 `RewardSaveFailed`와 함께 TestLevel에 남았고, 수정 빌드는 경고 뒤 RobbyLevel로 이동했다. 두 경우 잔액 700과 슬롯 해시는 유지됐다. 디버거와 이번에 추가한 중단점을 정리했다.
- 수정 빌드에서 전리품 회수 100을 실제 UI로 얻고 파일을 잠그니 여전히 `RewardSaveFailed`였다. 잠금을 풀고 재시도하자 잔액이 700 → 800이 됐다.
- Win64 Development Editor 빌드, 기존 자동화 85/85, `git diff --check` 통과. 기존 Fab 의존 및 테스트 BP 이름 충돌 경고가 있었다. 패키징·독립 팀 리뷰는 미검증이다.
- 실행 기록은 `%TEMP%/ProjectYakuza-reward-event-review-build.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `reward-guard-baseline.log`, `reward-guard-final.log`, `reward-event-review-evidence.json`에 있다.
- 애셋 인계는 기존 정산 작업 기준을 따른다. 이번 수정의 복구는 게임플로우의 음수 가드와 관련 주석을 되돌리는 것이다. 커밋·푸시·PR·UVCS 체크인은 미반영이다.
