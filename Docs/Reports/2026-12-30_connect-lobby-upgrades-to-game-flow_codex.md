# 게임플로우 전투 진입 시 로비 영구 강화 적용

- `connect-lobby-upgrades-to-game-flow` · Codex · 2026-12-30 · 구현 및 로컬 검증 완료. 로비에서 구매한 강화를 게임플로우가 확인한 전투 맵의 시작 능력치에 반영한다.
- Gameplay · Shared / Integration. AGENTS.md 5~7, 10~12절, [통합 브랜치 병합](2026-12-30_merge-lobby-profile-and-game-flow_codex.md), [영구 강화 적용 함수](2026-12-29_lobby-permanent-upgrade-subsystem_codex.md) 참고. 연결된 PR 없음.
- Windows, UE `5.9.0-61469031`. 최초 작업공간 Unreal MCP 읽기 요청은 시간 초과됐다. 작업공간에서 빌드한 DLL을 격리 에디터에서 동일 해시로 실행하고 그 Unreal MCP에서 프로젝트와 PIE 상태를 확인했다.
- Git `feature/lobby-profile-and-game-flow` `d990cd229bde80353c839a36d5915d9324e2afd3`, 기준 `origin/main` `b6d955fce22a0b34b65186d56e88a2ed50d35b27`, UVCS 로컬 `cs45`와 서버 head `cs47` 기준이다.

## 변경 내용

- `LevelFlowSubsystem.cpp`의 월드 시작 처리에서 설정된 전투 맵임을 확인하고 `LobbyPermanentUpgrades::ApplyToPlayer()`를 호출한다. 기존 월드 시작 구독을 처리 직후 해제해 월드마다 한 번만 호출한다. 로비 출격과 전투 맵 직접 시작이 같은 적용 경로를 사용한다.
- `LobbyPermanentUpgrades.cpp`에서 테스트 맵 이름 검사와 전용 전역 자동 등록을 제거했다. 저장된 두 보너스를 검증한 뒤 적용하는 계약은 기존 적용 함수에서 처리한다. 공용 캐릭터·전투 관리자·Config·애셋 변경과 잠금은 해당 없음이다.

## 검증

- 작업공간 `ProjectYakuzaEditor Win64 Development` 빌드, 기존 자동화 31개, `git diff --check` 통과. 기존 Fab 의존성 경고와 테스트 BP의 `Growth` 이름 충돌 경고가 있었다.
- 격리 PIE에서 로비 상점 버튼으로 두 강화 1단계씩 구매했고 게임플로우 API로 출격했다. 첫 요청은 `Queued`, 연속 요청은 `AlreadyTravelling`이었다. 전투 진입 시 공격속도 2.1, 현재/최대 체력 105/105였다. 인게임 증강을 추가하면 공격속도 2.52와 최대 체력 125가 됐다.
- 전투 완료 후 로비로 자동 복귀했고 기본 스탯은 2.0과 100/100, 구매 단계는 1과 1이었다. 다시 출격하거나 새 PIE에서 `TestLevel`을 직접 시작해도 전투 스탯은 2.1과 105/105였다. 격리 메모리에서 최대 체력 행을 빼고 시작하면 두 스탯 모두 기본값을 유지했다.
- 작업공간 세이브와 검증 대상 애셋의 해시를 확인했다. 로그는 `%TEMP%/ProjectYakuza-level-flow-upgrade-apply-build-2026-12-30.log`, `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/level-flow-apply-pie.log`, 같은 폴더의 `level-flow-apply-verification.jsonl`에 있다. 독립 팀 리뷰와 패키징은 미검증이다.

## 인계

- 현재 싱글플레이에서 설정된 전투 맵의 첫 플레이어와 ASC가 준비된 월드 시작을 적용 시점으로 사용한다. 적용을 해제하려면 이번 게임플로우 호출과 시작 이벤트 한 번 처리 변경을 함께 되돌린다. 애셋 인계, Git 커밋·푸시 및 UVCS 체크인은 미반영이다.
