# 전투 재화 정산과 강화 적용 실패 안내

- combat-currency-settlement-and-notice · Codex · 2026-12-30 · 구현 및 로컬 검증 완료. 클리어와 패배 모두 이번 판의 획득 재화를 복귀 전에 한 번 저장하고, 강화 적용 실패 시 화면에 알린다.
- Gameplay · Input / Presentation · Shared / Integration. AGENTS.md 5~8, 10~12절과 [로비 흐름](2026-12-28_lobby-level-flow_codex.md), [기존 강화 통합 검토](2026-12-30_recheck-lobby-upgrades-after-main_codex.md)를 참고했다. 연결 PR은 해당 없음이다.
- UE `5.9.0-61469031` Win64. 시작 시 작업공간 Unreal MCP 포트 8000 연결 거부. 격리 에디터의 MCP에서 올바른 프로젝트와 PIE를 확인했고 최종 작업공간 빌드 DLL을 동일 해시로 사용했다.
- 기준 Git `feature/lobby-profile-and-game-flow` `29ee45f7a79dd69f1f0da6b7986d8e9709ad6f69`, 원격 main `95fbb65bd927de10765c2d389342d1c39378ce11`, UVCS `/main cs50` 서버 최신. 격리 사본의 검증에 사용한 전투·로비·카탈로그 및 변경 패키지 해시가 작업공간과 일치했다.

## 변경

- `LevelFlowSubsystem.cpp/.h`에서 로비 출격으로 시작한 전투의 Growth 컴포넌트를 기억한다. `Completed`와 `Failed` 결과를 한 번 소비해 해당 판의 획득 재화를 읽고, 저장 완료 후에만 로비로 이동한다. 중간 수동 복귀는 기존 복귀 계약을 사용한다.
- `ProjectYakuzaProfileSubsystem.cpp/.h`에서 양의 보상을 복제 프로필에 합산한 뒤 기존 저장 경로로 확정한다. 저장 실패나 합산 범위 초과 시 프로필 교체를 보류한다. 구매도 같은 최종 저장 경로를 사용한다.
- 저장에 실패하면 보상을 메모리에 보관하고 전투 맵에 실패 안내를 띄운다. 기존 `ProjectYakuza.ReturnToLobby` 재요청으로 복구한다. 데이터 오류 등의 최종 강화 적용 실패는 플레이 화면 상단에 표시하고 현재 스탯으로 전투가 진행된다.
- 공용 전투·성장 구현, 저장 스키마, 설정, 애셋 수정·잠금·체크인은 해당 없음이다.

## 검증

- `ProjectYakuzaEditor Win64 Development` 최종 빌드, `ProjectYakuza.` 자동화 85/85, `git diff --check` 통과. 기존 Fab 의존성 및 테스트 BP의 Growth 변수 충돌 경고를 확인했다.
- 격리 PIE에서 기본 제공 데이터 세 행만 메모리에 남겨 `전리품 회수`가 나오게 했다. 실제 증강 UI의 카드 선택·확정으로 판마다 100을 획득했다. 전투 중 잔액은 유지됐다. 클리어 조건은 격리 스테이지의 종료 시간을 줄여 재현했고, 패배는 기존 테스트 피해 효과로 만들었다. 콘솔 출격 후 클리어와 패배 모두 자동으로 복귀했으며 잔액은 0 → 100 → 200이었다.
- 저장 슬롯에 삭제 공유를 허용하지 않는 읽기 잠금을 걸었다. 돈을 얻고 패배해도 잔액 200과 원본 해시가 유지됐고 임시 슬롯은 정리됐다. 패배 신호 중복 및 잠금 상태 복귀 요청에도 잔액이 유지됐다. 잠금을 풀고 복귀 명령을 두 번 실행하니 한 번만 저장되어 300이 됐다.
- 에디터 프로세스를 재실행해 300과 기존 로비 강화 단계가 살아 있고, 보상 0인 클리어에서는 파일이 다시 쓰이지 않는 것을 확인했다.
- 보유 강화 행을 격리 메모리에서 빼고 출격하니 기본 스탯 2.0 및 100/100으로 `Running`에 진입했고, 최종 빌드 스크린샷에서 한국어 강화 실패 안내가 보였다. 저장 실패 안내도 캡처했다. 테스트용 메모리 변경을 디스크에서 복원했고 원본 사용자 저장 파일 해시는 일치했다.
- 로그는 `%TEMP%/ProjectYakuza-combat-currency-settlement-final-build.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `combat-settlement-pie.log`, `combat-settlement-relaunch.log`, `combat-settlement-evidence.json`에 있다. 안내 캡처는 같은 폴더의 `settlement-save-failure-notice.png`, `settlement-upgrade-failure-notice-final.png`다.

## 인계

- 현재 PR 작업 범위는 정산, 실패 안내와 개발용 콘솔 출격이다. 출격 버튼, 패키징, 독립 팀 리뷰는 미검증이다.
- 저장 실패 시 같은 세션에서 보관된 금액을 다시 저장한다. 세이브가 계속 실패하는 상태에서 앱을 종료하거나 외부 맵 이동으로 판을 나가면 재시도할 수 없다. 검증용으로 선택한 재현 조건은 위에 기록했다.
- 별도 애셋 적용은 필요하지 않다. 철회 시 게임플로우와 프로필의 헤더·CPP 변경을 함께 되돌린다. Git 커밋·푸시·PR 및 UVCS 체크인은 미반영이다.
