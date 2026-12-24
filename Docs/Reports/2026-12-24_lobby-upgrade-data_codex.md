# 로비 영구 강화 데이터

- 작업 ID `lobby-upgrade-data` · 작성자 Codex · 2026-12-24 · 로컬 구현과 검증 완료
- 공용 데이터 작업. 엑셀의 공격속도와 최대 체력 1~5단계 가격·보너스를 DataTable에 가져오고 DataAsset에서 두 행을 읽을 수 있게 한다.
- 참고 자료는 프로젝트 AGENTS.md, 팀 GitHub·UVCS 규칙, 엑셀 `SSS_로비_영구강화_스탯별.xlsx`의 `단계 데이터` 시트, [UE 5.9 DataTable 문서](https://dev.epicgames.com/documentation/unreal-engine/data-driven-gameplay-elements-in-unreal-engine)다. PR #6은 저장 스키마 작업이며 이번 데이터 제작과 별도다.
- UE 5.9 Win64 Development Editor. Rider Unreal MCP 상태 조회는 연결 실패였다. 설치된 Python Editor Script 플러그인을 명령줄 실행에서만 활성화해 임포트와 재로딩을 검증했다.
- Git `feature/lobby-upgrade-data`, 기준 `origin/main` `2873544a50ebc3cc5ea608d55660fa80e1a20c00`. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` `/main` changeset 26.

## 변경 내용

- `Source/ProjectYakuza/Public/Lobby/LobbyUpgradeDataAsset.h`에 `FLobbyUpgradeRow`, `FLobbyUpgradeLevel`, `ULobbyUpgradeDataAsset` 추가.
- `Content/Game/Data/DataTables/DT_LobbyUpgrades.csv`를 원본으로 사용하는 DataTable의 현재 경로는 `/Game/Game/Data/DataTables/DT_LobbyUpgrades`다.
- `/Game/Game/Data/DataAssets/DA_LobbyUpgradeDataAsset`의 `UpgradeRows`에 `AttackSpeed`, `MaxHealth`를 순서대로 연결했다. 데이터 에셋은 행 참조로 로비 목록을 구성한다.
- 배열의 첫 항목은 구매 1단계다. `Price`는 해당 단계로 올릴 때의 재화 가격이고 `Bonus`는 해당 단계의 총 보너스다. 공격속도는 기본값 비율, 최대 체력은 고정값이다. 기존 기본값과 상한은 속성 정의를 따른다.
- 기존 파일 잠금 없음. CSV와 신규 애셋 두 개는 UVCS 로컬 Pending Changes에 추가돼 있다. 게시 리비전 미반영.

## 검증

- Rider 프로젝트 파일 갱신 및 `ProjectYakuzaEditor Win64 Development` 빌드 성공. `Fab` 의존성 경고와 별도 `UnrealCanvasApp` 타깃의 include 정보 생성 예외가 있었으며 대상 프로젝트 파일과 빌드는 생성되었다.
- 솔루션 생성도 UE 5.9 UBT의 Visual Studio 2022 형식으로 실행했다. `ProjectYakuza.sln`과 `ProjectYakuza.slnx`가 가리키는 `ProjectYakuza.vcxproj`에 새 헤더가 포함됐고, 열린 Rider에서 `ULobbyUpgradeDataAsset`을 검색해 확인했다.
- UE 명령줄에서 CSV 임포트 오류 0건. DataTable 두 행의 10개 단계, 표시명, 가격, 보너스, CSV 원본 경로와 DataAsset의 순서·행 참조를 확인했다. 별도 UE 프로세스에서 두 애셋을 다시 읽어 같은 값을 검증했다.
- 사용자 지시에 따라 DataAsset의 애셋 이름, 헤더, C++ 클래스 이름을 맞췄다. UE에서 참조자를 확인한 뒤 애셋 이름을 변경하고, 임시 Core Redirect 설정으로 기존 애셋을 새 클래스로 저장했다. 정상 설정으로 실행한 별도 UE 프로세스에서도 새 클래스와 두 행의 참조 및 데이터 10개가 로드됐다. 마지막 검증 로그는 `Saved/Logs/SSS_LobbyUpgrades_VerifyNewClass.log`다. 작업 종료 시 UVCS 로컬 기준은 changeset 27이며 로비 데이터 3개는 Pending Changes 상태다.
- 사용자가 에셋을 `Content/Game/Data`로 옮긴 뒤 UE에서 새 DataTable 참조, 10개 단계 값, CSV 재임포트 위치를 재검증했다. 로그는 `Saved/Logs/SSS_LobbyUpgrades_MoveReadOnly.log`다. 이동 후 새 경로에서 비공개 상태였던 CSV를 changeset 27 기준 UVCS 로컬 목록에 추가했다.
- 공격속도 1단계는 +5%와 100재화, 5단계는 +25%와 450재화다. 최대 체력 1단계는 +5와 100재화, 5단계는 +25와 450재화다. 테스트 수치는 엑셀 원본을 따른다.
- 로그는 `Saved/Logs/SSS_LobbyUpgrades_Import.log`, `Saved/Logs/SSS_LobbyUpgrades_Verify.log`에 있다. Git diff 공백 검사 통과. Content 파일은 Git 제외 확인.
- 구매·재화 차감, 실제 출격 시 GAS 적용, 로비 PIE·패키징 및 독립 리뷰는 미검증이다.

## 인계 및 후속 작업

- 로비 소비자는 `DA_LobbyUpgradeDataAsset`에서 허용된 행을 조회할 수 있다. 재화 상태와 구매 연결은 후속 작업이다.
- 엑셀 원본을 바꾸면 CSV의 `Name,DisplayName,ModifierType,Levels` 형식을 유지해 다시 내보낸 뒤 DataTable을 리임포트한다.
- 코드 PR 병합 후 호환되는 CSV와 두 에셋을 UVCS `/main`에 함께 게시한다. 아직 Git과 UVCS에 공유된 변경은 없다. 로컬 원복 시 이번 헤더와 신규 데이터 파일만 작업 범위에 해당한다.
