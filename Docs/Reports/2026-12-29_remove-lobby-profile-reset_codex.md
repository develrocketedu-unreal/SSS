# 로비 개발용 프로필 초기화 제거

- 작업 ID `remove-lobby-profile-reset` · 작성자 Codex · 날짜 2026-12-29 · 로컬 구현 및 격리 검증 완료. 개발용 원클릭 초기화만 제거하고 구매·저장·로드 동작을 검증했다.
- Gameplay, Input / Presentation, Shared / Integration 작업이다. `AGENTS.md`, `README.md`, [초기화 구현](2026-12-29_lobby-profile-reset-button_codex.md), [로비 PR 피드백 점검](2026-12-29_lobby-upgrade-pr-feedback-review_codex.md)을 참고했다. 관련 기존 PR은 #16이다.
- UE `5.9.0-61469031` Windows. 작업공간 Unreal MCP는 연결 실패였다. 격리 에디터의 ProjectYakuza 경로와 `RobbyLevel`을 읽고 WBP 및 PIE를 검증했다.
- Git `feature/lobby-profile-load` `95d81e05b5c321575d1492a96c4d2c4160879f9b`, 기준 `origin/main` `b6d955fce22a0b34b65186d56e88a2ed50d35b27`. UVCS `/main` 작업공간 `cs43`, 시작 시 서버 head `cs45`, 상점 WBP 두 개는 `cs39` 게시본이다.

## 변경 내용

- `LobbyProfileTestShop.h/.cpp`에서 초기화 버튼 생성, 클릭 처리, 초기화 결과 문구를 제거했다. 프로필이 없을 때 구매 항목 목록을 비활성화한다.
- `ProjectYakuzaProfileSubsystem.h/.cpp`에서 개발용 `ResetProfileForTesting()`과 상점 위젯에 대한 `friend`를 제거했다. `FLobbyShopService`의 구매 저장 계약과 `FProjectYakuzaProfileLoadTest`의 테스트 슬롯 접근을 유지했다. 구매 저장의 임시 슬롯과 파일 교체 경로는 동일하다.
- 애셋·설정·SaveGame 스키마 변경, 파일 잠금, UVCS 게시 및 Git 커밋·push는 해당 없음이다. 기존 실제 사용자 세이브의 상태와 해시를 확인했다.

## 검증

- 격리 UE Development Editor UHT·컴파일·링크, `ProjectYakuza.Profile.LoadSlot`, 상점과 행 WBP 컴파일 및 `git diff --check`를 통과했다. 기존 Fab 의존성 경고가 출력됐다.
- 격리 `RobbyLevel` PIE에서 초기화 버튼이 사라지고 재화 200과 두 구매 버튼이 표시됐다. 최대 체력 1단계 구매 후 재화 100 및 `저장되었습니다`를 확인했다. PIE 재시작 후 잔액 100과 최대 체력 1단계가 복원됐다. 작업공간 WBP 해시도 검증에 사용한 복사본과 같았다.
- 격리 로그는 `ProjectYakuza-RemoveProfileReset-f58807ca` 임시 폴더의 `build.log`, `automation.log`, `playtest.log`다. Shipping·패키징 및 독립 리뷰는 미실시다.

## 인계 및 후속 작업

- 변경 파일은 위 소스 네 개다. 작업공간에서 정상 Editor 빌드 후 개발용 로비를 열면 적용된다. 새 애셋 리비전과 별도 UVCS 적용 순서는 해당 없음이다. 복구 시 이 작업의 C++ 제거분을 되돌려 동일 애셋 조합에서 빌드한다.
