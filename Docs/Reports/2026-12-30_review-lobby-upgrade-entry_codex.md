# 전투 진입 영구 강화 적용 검토

- `review-lobby-upgrade-entry` · Codex · 2026-12-30 · 구현 및 로컬 검증 완료. 강화 적용 순서를 실측하고 준비 지연과 데이터 오류를 처리한다.
- Gameplay · Shared / Integration. AGENTS.md 5~7, 10~12절 및 [전투 진입 연결 작업](2026-12-30_connect-lobby-upgrades-to-game-flow_codex.md) 참고. 연결된 PR 없음.
- Windows, UE `5.9.0-61469031`. 작업공간 Unreal MCP 읽기 요청은 시간 초과됐다. 격리 에디터의 Unreal MCP에서 프로젝트·월드·PIE 상태를 확인했고 작업공간에서 빌드한 DLL과 격리 DLL의 해시가 일치했다.
- Git `feature/lobby-profile-and-game-flow` `d990cd229bde80353c839a36d5915d9324e2afd3`, 기준 `origin/main` `b6d955fce22a0b34b65186d56e88a2ed50d35b27`, UVCS `/main` 로컬 `cs45`, 서버 `cs48`. 애셋 변경·잠금·체크인 해당 없음.

## 변경

- `LevelFlowSubsystem.cpp/.h`에서 적용 결과를 처리한다. 정상 적용과 미보유는 전투를 진행한다. Pawn 또는 ASC 준비가 늦으면 기존 `Running` 이벤트에서 한 번 재시도한다. 준비 상태가 계속 불충분하거나 관리자 연결에 실패하면 경고를 기록하고 기존 능력치로 진행한다. 데이터 오류는 즉시 경고를 기록하고 기존 능력치를 사용한다. 준비 지연을 처리한 뒤에는 같은 전투 시작 신호를 다시 받아도 적용을 반복하지 않는다.
- `LobbyPermanentUpgrades.cpp/.h`의 진입점에서 플레이어 권한을 검사하고 `NoAuthority`를 반환한다. 체력은 기존 정책대로 최대 체력 증가분을 현재 체력에 더한다. 기존 전투 관리자와 캐릭터, Config, 에셋 변경은 해당 없음이다.

## 검증

- 변경 전 격리 PIE의 Rider 브레이크포인트에서 `HandleWorldBeginPlay`가 Wraith의 준비된 ASC에 강화를 쓴 뒤 `CombatManager`가 `Waiting`에서 `Running`으로 전환하는 것을 확인했다. 전환 전후 전투 경과 시간은 0이었다.
- 변경 후 격리 PIE에서 기본 Pawn 생성을 메모리에서 지연시켰다가 복구했다. 기존 전투 시작 이벤트에서 공격 속도 2.0 → 2.1, 현재/최대 체력 50/100 → 55/105였다. 같은 이벤트를 다시 보내도 수치는 그대로였다. 기존 `UBaseAttributeSet` 소스와 실행값에서 최대 체력 증가분이 한 번 적용되는 것을 확인했다.
- 로비에서 출격하면 전투에서 2.1과 105/105가 적용되고 완료 시 로비로 자동 복귀했다. TestLevel 직접 시작은 준비 지연으로 전투 관리자를 구독한 경우에도 완료 후 전투 맵에 남았다. 직접 진입 후 수동 복귀도 확인했다.
- 격리 메모리에서 저장된 최대 체력 강화 행을 빼면 실패 사유와 기존 능력치 사용 경고가 기록되고 공격 속도 2.0, 체력 100/100으로 전투가 시작됐다. 검증용 애셋은 디스크에서 다시 읽었고 작업공간 프로필 파일의 해시는 검증 전후 일치했다.
- `ProjectYakuzaEditor Win64 Development` 빌드, 기존 자동화 31/31, `git diff --check` 통과. 빌드에서 기존 Fab 의존성 경고가 있었다. 권한 없는 Pawn 처리는 소스로 확인했으며 멀티플레이, 전투 중 리스폰, 패키징, 독립 팀 리뷰는 미검증이다.
- 증거는 `%TEMP%/ProjectYakuza-review-flow-apply-build-2026-12-30.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `review-flow-baseline-breakpoints.json`, `review-flow-final-pie.log`, `review-flow-verification.jsonl`에 있다.

## 인계

- 기존 싱글플레이 진입 순서와 체력 보정 및 복귀 정책을 유지했다. 전투 중 다른 Pawn에 강화를 재적용하는 동작은 작업 범위 밖이다. 테스트 맵 직접 진입과 로비 출격의 차이는 기존 구현 기준으로 검증했으며 별도 기획 합의는 확인하지 않았다.
- 소스와 함께 반영할 애셋 리비전은 없다. 이 변경을 철회하려면 게임플로우의 결과 처리와 재시도 상태 변경, 강화 함수의 결과 타입 및 권한 검사를 함께 되돌린다. Git 커밋·푸시·PR 및 UVCS 체크인은 미반영이다.
