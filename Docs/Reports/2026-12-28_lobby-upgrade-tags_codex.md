# 로비 영구 강화 태그 연결 및 프로필 슬롯 로드

- 작업 ID `lobby-upgrade-tags` · 작성자 Codex · 2026-12-28 · 구현 및 로컬 검증 완료
- 목표는 로비 DataTable의 공격속도와 최대 체력 행에 기존 SaveGame이 저장할 안정적인 GameplayTag ID를 지정하는 것이다.
- 분야는 Gameplay와 Shared / Integration이다. AGENTS.md §§6–7, §§9–14, [프로필 저장 구조](2026-12-24_profile-save-structure_codex.md), [로비 강화 데이터](2026-12-24_lobby-upgrade-data_codex.md)를 참고했다. 기존 관련 PR은 #6과 #8이다.
- UE `5.9.0-61469031` Win64 Development Editor 환경이다. 작업 시작 시 Editor가 닫혀 있었고 Unreal MCP 읽기 요청은 연결 실패였다. UE 명령줄에서 애셋을 임포트하고 다시 읽었다.
- Git `feature/lobby-profile-load`는 승인받아 최신 `origin/main` `e4fdb76a038630f04286372343ddf3414a08adbd`에서 생성했다. UVCS `/main` 워크스페이스 changeset 29, 서버 head 30이다. head 30에서 작업 대상 로비 파일의 기준 리비전은 29로 같았다.

## 변경 내용

- `ProjectGameplayTags.h/.cpp`에 `Upgrade.Lobby.AttackSpeed`, `Upgrade.Lobby.MaxHealth`를 Native Gameplay Tag로 등록했다.
- `LobbyUpgradeDataAsset.h`의 `FLobbyUpgradeRow`에 `UpgradeTag`를 추가했다. 태그 선택 범위는 `Upgrade.Lobby`다. 기존 `FPermanentUpgradeSaveEntry::UpgradeTag`와 동일한 타입과 값으로 매핑한다.
- `Content/Game/Data/DataTables/DT_LobbyUpgrades.csv`의 두 행에 태그를 넣고 `/Game/Game/Data/DataTables/DT_LobbyUpgrades`를 같은 경로에 재임포트했다. CSV와 DataTable의 UVCS 체크아웃 성공 및 로컬 변경 상태를 확인했다. 서버 잠금 목록은 별도로 확인하지 못했으며 게시 리비전은 미반영이다.
- 기존 SaveGame 스키마와 DataAsset의 행 참조를 재사용했다. 프로필 슬롯 로드는 아래에 이어서 기록한다.

## 검증

- `ProjectYakuzaEditor Win64 Development` UBT 빌드와 `git diff --check`가 통과했다. 엔진 `Fab` 플러그인의 기존 의존성 경고가 출력됐다.
- UE 명령줄 CSV 재임포트에서 오류 0건이었다. 기존 애셋과 비교해 표시명, 모디파이어 유형, 10개 단계의 가격·보너스 및 순서가 일치했다.
- 별도 UE 프로세스에서 DataTable을 다시 읽어 태그 두 개, 수치 10개, DataAsset의 두 행 참조, CSV 재임포트 원본 경로를 확인했다. 로그는 `Saved/Logs/SSS_LobbyUpgradeTags_import.log`, `Saved/Logs/SSS_LobbyUpgradeTags_reload.log`다.
- 에디터 PIE, 패키징, 슬롯 저장·로드 및 독립 리뷰는 미검증이다.

## 인계 및 후속 작업

- Git 커밋·push와 UVCS 체크인은 미반영이다. C++ 구조체·Native Tag를 포함하는 Git 변경을 먼저 통합한 뒤 같은 버전에서 검증한 CSV와 DataTable을 UVCS에 반영한다.
- 후속 로비 UI는 DataTable 행의 `UpgradeTag`로 저장된 단계를 조회할 수 있다.
- 로컬 복구가 필요하면 작업 C++ 변경과 함께 UVCS 기준 changeset 29의 CSV·DataTable 조합을 사용한다. 호환성 때문에 DataAsset의 기존 행 핸들과 SaveGame 스키마를 유지하는 방식을 선택했다.

## 프로필 슬롯 로드

- 같은 브랜치에서 프로필 로드를 구현했다. 기준 Git SHA는 `e4fdb76a038630f04286372343ddf3414a08adbd`, UVCS 워크스페이스는 changeset 29다. 서버 head는 시작 시 30, 종료 시 31이며, changeset 31의 변경은 성장 데이터와 테스트 BP에만 있었다. 작업 시작 시 Unreal MCP는 연결되지 않았다.
- `UProjectYakuzaProfileSubsystem`이 GameInstance 초기화 중 싱글플레이 프로필 슬롯 `PlayerProfile`을 사용자 인덱스 0으로 읽는다. 로드 상태 및 읽기 전용 잔액·강화 단계 조회를 C++과 Blueprint에 제공한다. 강화 태그는 정확히 일치하는 항목을 조회하고 미보유 항목은 0단계로 읽는다.
- 빈 슬롯은 기본 재화 0의 메모리 프로필로 시작한다. 슬롯 조회 또는 역직렬화 실패는 오류로 처리하고 해당 슬롯에는 쓰지 않는다. SaveGame에 로드 성공 여부를 추적하는 비직렬화 상태를 추가해 부분 읽기 오류도 실패로 처리한다. 기존 직렬화 필드와 스키마 버전은 그대로 사용했다.
- `ProjectYakuzaEditor Win64 Development` UHT·컴파일·링크 및 `git diff --check`를 통과했다. 첫 테스트 컴파일에서 비상수 `FMemoryReader::Tell` 호출 문제를 수정했다. 엔진 `Fab` 의존성 경고가 출력됐다.
- 격리된 사용자 디렉터리에서 Unreal Automation Test `ProjectYakuza.Profile.LoadSlot`이 통과했다. 새 슬롯의 재화·단계 0 및 파일 미생성, 기존 슬롯의 재화 150·공격속도 2단계·미보유 최대 체력 0단계 복원, 잘린 데이터 오류와 기존 슬롯 바이트 보존을 검사했다. UE 프로세스 종료 코드도 0이었다.
- 로비 UI 연결, 구매·저장 호출, GAS 적용, PIE·패키징 및 독립 리뷰는 미검증이다. 프로필 로드 단계에서 추가 Content 변경은 없었고 로비 CSV와 DataTable의 기존 UVCS 체크아웃을 유지했다. Git 커밋·push 및 UVCS 체크인은 미반영이다.
