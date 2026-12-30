# 전투 증강 복합 장갑의 체력 변화 확인

- verify-existing-max-health-augment · Codex · 2026-12-30 · 검증 완료. 기존 증강 선택 전후의 현재 체력과 최대 체력을 비교했다.
- Gameplay. AGENTS.md 7·10·12절과 [로비 강화 검토](2026-12-30_recheck-lobby-upgrades-after-main_codex.md) 참고. 연결 PR은 해당 없음이다.
- Git `feature/lobby-profile-and-game-flow` `29ee45f7a79dd69f1f0da6b7986d8e9709ad6f69`, 기준 `origin/main` `95fbb65bd927de10765c2d389342d1c39378ce11`, UVCS `/main cs50`에서 확인했다. UE `5.9.0-61469031`에서 기본 Unreal MCP 요청은 시간 초과됐고, 검증 에디터의 MCP로 동일 작업공간 프로젝트와 `TestLevel`을 확인했다.
- 소스·설정·애셋 수정과 잠금은 해당 없음이다. 검증에는 사용자 세이브와 분리한 임시 프로필을 썼고 작업공간 세이브 해시가 유지됐다.

## 검증

- `ProjectYakuzaEditor Win64 Development` 빌드와 `git diff --check` 통과. 기존 Fab 의존성 경고가 있었다.
- 실제 `TestLevel` PIE에서 개발 명령 `Yakuza.Growth.Offer MaxHealth`로 복합 장갑을 후보에 올리고 기존 UI의 카드 선택 및 확정 콜백을 호출했다. 부상 상태는 기존 `GE_TestDamage`를 두 번 적용해 만들었다.
- 부상 상태에서 1단계는 50/100 → 50/120, 2단계는 50/120 → 50/140이었다. 새 PIE에서 체력이 꽉 찬 상태로 고른 1단계는 100/100 → 100/120이었다.
- `GE_MaxHealth_Boost`는 최대 체력에만 적용되는 지속형 가산 효과다. 단계가 오르면 기존 효과의 크기가 +20에서 +40으로 갱신된다. 로비 강화는 별도 경로로 현재 체력도 최대 체력 증가분만큼 보정한다.
- 로그는 `%TEMP%/ProjectYakuza-verify-existing-health-augment-build.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/verify-existing-health-augment.log` 및 같은 폴더의 `verify-existing-health-augment-evidence.json`에 있다.

## 인계

- 기존 증강의 정책 비교를 완료했다. 패키징·독립 리뷰는 미검증이다. 코드 반영, 애셋 인계 및 복구 작업은 해당 없음이다.
