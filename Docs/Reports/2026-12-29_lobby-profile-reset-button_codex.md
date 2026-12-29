# 로비 테스트 상점에 세이브 초기화 버튼 추가

- 작업 ID `lobby-profile-reset-button` · 작성자 Codex · 날짜 2026-12-29 · 로컬 구현 및 격리 검증 완료. Windows 개발 빌드의 로비에서 버튼 한 번으로 프로필을 초기 상태로 돌리고 기존 슬롯의 원본 데이터를 복구용으로 남긴다.
- 분야는 Gameplay, Input / Presentation, Shared / Integration이다. `AGENTS.md`, `README.md`, [로비 상점 구매와 저장](2026-12-28_lobby-test-shop-save-reload_codex.md), [상점 문구 수정](2026-12-29_lobby-shop-korean-text_codex.md)을 참고했다. 관련 PR은 해당 없음이다.
- UE `5.9.0-61469031` Windows. 시작 시 작업공간 Unreal MCP에서 ProjectYakuza와 `RobbyLevel`을 확인했다. 별도 에디터의 MCP에서 격리 프로젝트 경로와 `RobbyLevel`을 확인하고 PIE를 실행했다.
- Git `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`, 로컬 `origin/main` `0958971ae0e1cd2d1a8aab6ded72493148ba4cb0`. UVCS `/main` `cs37`과 기존 로컬 상점 WBP를 사용했다. 이번 애셋 변경·체크아웃·게시 리비전은 해당 없음이다.

## 변경 내용

- `LobbyProfileTestShop.h/.cpp`에서 기존 상점 목록 끝에 `세이브 초기화` 버튼을 추가했다. 정상 실행 후 잔액과 강화 단계를 갱신하고 성공 또는 실패 문구를 표시한다. 프로필을 불러오지 못했을 때 구매 항목은 비활성화하고 초기화 버튼은 사용할 수 있게 했다.
- `ProjectYakuzaProfileSubsystem.h/.cpp`의 개발용 초기화는 Windows에서 기존 `PlayerProfile.sav`를 같은 폴더의 고유한 `PlayerProfile_Backup_<ID>.sav`로 이동하고, 성공한 뒤 새 메모리 프로필을 구성한다. 슬롯이 비어 있으면 백업 없이 새 프로필을 구성한다. 슬롯 확인이나 백업에 실패하면 활성 프로필을 유지한다. 구매 저장의 기존 Windows 경로 계산을 공유했다.
- `ProjectYakuzaProfileLoadTests.cpp`에서 새 프로필 잔액을 SaveGame 클래스 기본값과 비교한다. 현재 작업공간의 시작 재화는 200이며 SaveGame 스키마와 공개 Blueprint API 변경은 해당 없음이다.

## 검증

- 격리 UE 5.9 `ProjectYakuzaEditor Win64 Development` UHT·컴파일·링크와 기존 `ProjectYakuza.Profile.LoadSlot` 테스트가 통과했다. 기존 Fab 의존성 경고가 있었다.
- 격리 `RobbyLevel` PIE에서 재화 100, 최대 체력 1단계로 시작했다. Windows 파일 공유 잠금이 걸린 상태에서 초기화 버튼을 누르면 실패를 표시하고 기존 잔액·강화 및 파일 해시를 유지했다. 이때 백업은 생성되지 않았다.
- 잠금 해제 후 버튼 한 번으로 재화 200, 최대 체력 0단계가 표시됐다. 활성 슬롯은 없어졌고 백업 하나는 기존 파일과 해시가 일치했다. 다시 초기화해도 백업이 늘지 않았으며 PIE를 다시 열자 재화 200과 최대 체력 0단계를 확인했다. 작업공간의 실제 사용자 슬롯 해시는 변경 전과 동일했다.
- `git diff --check` 통과. 실행 중인 작업공간 Editor에 새 바이너리 적용, 패키징 및 독립 리뷰는 미실시다. 격리 로그는 임시 폴더 `ProjectYakuza-ProfileReset-b74f4c85`의 `reset-build.log`, `reset-automation.log`, `reset-pie.log`다.

## 인계 및 후속 작업

- 작업공간에서 Editor 타깃을 정상 빌드하고 에디터를 다시 열면 개발용 `RobbyLevel` 상점에서 사용할 수 있다. 실행 중인 프로젝트 에디터는 계속 열린 상태로 두었다. Git 및 UVCS 반영은 미실시다.
- 초기화 복구 시 게임을 종료하고 현재 슬롯이 있다면 별도로 보존한 뒤, 원하는 백업을 복사해 `PlayerProfile.sav`라는 이름으로 복원한다. 버튼 위치와 고유 백업 이름은 이번 작업에서 선택했다.
