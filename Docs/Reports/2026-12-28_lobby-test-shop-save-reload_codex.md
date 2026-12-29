# 임시 로비 상점 구매와 저장 재검증

- 작업 ID `lobby-test-shop-save-reload` · 작성자 Codex · 2026-12-28 · 로컬 구현 및 플레이 검증 완료
- 목표는 로비에서 강화 버튼을 눌러 재화를 차감하고 보유 단계를 올린 뒤, 게임 재실행 시 그 값이 좌측 상단에 표시되는 것을 확인하는 것이다.
- Gameplay, Input / Presentation, Shared / Integration 작업이다. AGENTS.md §§4–6, 8, 10–14와 로비 강화 데이터·프로필 로드 및 디버그 표시 보고서를 참고했다. 선행 소스는 PR #16이다.
- UE 5.9.0-61469031, Windows. 시작 시 작업공간 Unreal MCP는 모달 창 때문에 프로젝트 조회가 제한됐다. 격리 에디터에서 MCP로 현재 레벨과 PIE 월드를 읽고 Slate 상점 버튼을 클릭했다.
- 시작 Git은 `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`, 기준 main은 `0958971ae0e1cd2d1a8aab6ded72493148ba4cb0`이다. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` `/main`의 게시 changeset `37`을 사용했다.

## 변경 내용

- 개발 빌드에서 `RobbyLevel`을 플레이하며 `ProjectYakuza.OpenLobbyTestShop`을 실행하면 재화, 보유 단계, 다음 단계 가격을 표시하는 임시 위젯을 연다. 버튼은 기존 DataAsset의 행 순서로 만든다. 닫을 때 이전 마우스 커서와 캡처 설정을 복원한다.
- 프로필 서브시스템은 해당 태그의 다음 단계 가격과 보유 재화를 검사한다. Windows에서는 변경된 프로필을 임시 슬롯에 먼저 저장한 뒤 `PlayerProfile.sav`를 교체한다. 저장 성공 후에만 메모리의 프로필을 교체한다.
- 파일은 `Private/Lobby/LobbyProfileTestShop.h/.cpp`, `Public/System/ProjectYakuzaProfileSubsystem.h`, `Private/System/ProjectYakuzaProfileSubsystem.cpp` 및 SlateCore 의존성을 추가한 `ProjectYakuza.Build.cs`다. SaveGame 스키마, 공용 BP, 맵 및 Content 변경은 해당 없음이다.

## 검증

- 격리 Windows Development Editor 빌드, 기존 `ProjectYakuza.Profile.LoadSlot` 자동화 테스트와 `git diff --check`가 통과했다. 첫 빌드의 `FReply` 전방 선언과 실제 타입 불일치를 수정했다. 기존 Fab 의존성 경고가 있었다.
- 테스트 슬롯에 재화 150과 공격속도 2단계를 넣고 `RobbyLevel`을 단독 PIE로 열었다. 공격속도 3단계 버튼은 가격 225로 구매가 거부됐다. 파일 내용은 동일했다.
- 테스트 슬롯에 읽기 잠금을 걸고 최대 체력 구매 버튼을 눌러 저장 실패를 재현했다. 화면에 오류가 표시됐고 재화 150과 최대 체력 0단계, 기존 저장 바이트가 유지됐다. 임시 저장 파일도 정리됐다.
- 잠금을 해제하고 최대 체력 구매 버튼을 눌렀다. 재화 100이 차감되어 50이 됐고, 최대 체력이 1단계로 올랐다. 상점을 닫고 PIE를 종료한 뒤 새 스탠드얼론 프로세스로 같은 테스트 슬롯을 읽었다. Output Log와 좌측 상단에 재화 50, 공격속도 2단계, 최대 체력 1단계가 표시됐다.
- 증거 파일은 임시 폴더 `ProjectYakuza-LobbyTestShop-e5597cb5`의 `shop-playtest.log`, `shop-relaunch.log`, `shop-purchased.txt`, `shop-purchased.png`, `PlaytestUser/Saved/Screenshots/WindowsEditor/ShopReload00000.png`다.
- 최대 단계 경계의 실제 클릭, Shipping·패키징 및 독립 리뷰는 미실시다.

## 인계 및 후속 작업

- 콘솔로 여는 개발용 위젯과 구매·저장 흐름을 현재 프로필 브랜치에 로컬 적용했다. 기존 PR의 갱신, 커밋, push, UVCS 체크인은 미반영이다.
- 검토는 UVCS cs37과 새 소스 조합에서 격리 `-UserDir`의 테스트 슬롯으로 진행한다. 정식 상점 UI와 인게임 속성 적용은 후속 작업이다. 테스트 세이브는 격리 경로에만 있어 프로젝트의 사용자 슬롯 복구는 해당 없음이다.

## 후속 변경 — 단축키와 Widget Blueprint

- 목표는 `RobbyLevel`의 개발용 상점을 같은 단축키로 열고 닫으며, 상점과 강화 항목의 레이아웃을 UMG Designer에서 편집할 수 있게 하는 것이다.
- UE 5.9.0-61469031 Windows. 시작 시 작업공간 Unreal MCP에서 현재 레벨을 조회하고 Widget Blueprint 편집 도구를 확인했다. 변경 소스의 빌드와 실제 애셋 작성·검증은 격리 에디터에서 진행했다.
- 기준 소스는 `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`과 기존 상점 작업의 로컬 변경, UVCS 기준은 `/main` `cs37`이다.
- `B`를 상점 토글로 선택했다. 열린 상점에서 구매 버튼에 포커스가 있어도 `B`로 닫힌다. 로비 입력은 개발 빌드에서 게임 뷰포트의 키 이벤트에 구독하고 프로필 서브시스템 종료 시 해제한다.
- `Content/Game/UI/Lobby/WBP_LobbyTestShop.uasset`와 `WBP_LobbyTestShopRow.uasset`를 새로 만들었다. 전자는 상점 레이아웃과 강화 행 클래스 기본값을 보유하고 후자는 구매 버튼 레이아웃을 보유한다. `DefaultGame.ini`의 `LobbyProfileDebug.ShopWidget`이 상점 WBP를 지정한다. 신규 두 파일은 UVCS의 로컬 항목이며 게시 changeset은 미반영이다.
- Windows Development Editor 빌드와 두 WBP 컴파일을 통과했다. 필수 BindWidget 6개가 올바른 위젯에 연결된 것을 확인했다. 상점 WBP의 강화 행 클래스 기본값을 변경한 뒤 다시 컴파일해 실행 인스턴스에도 반영했다.
- 격리 단독 PIE에서 `B`로 열기·닫기·재열기 후 WBP 구매 버튼으로 최대 체력 1단계를 샀다. 구매 버튼에 포커스가 있는 상태에서 `B`로 상점이 닫혔다. 에디터를 종료한 뒤 별도 프로세스로 같은 슬롯을 읽고 `B`로 상점을 열어 재화 50, 공격속도 2단계, 최대 체력 1단계를 확인했다. 기존 `ProjectYakuza.Profile.LoadSlot`도 통과했다.
- 증거는 격리 폴더 `ProjectYakuza-LobbyTestShop-e5597cb5`의 `wbp-build.log`, `wbp-playtest.log`, `wbp-reload.log`, `wbp-purchased-ui.txt`, `wbp-reloaded-ui.txt`, `wbp-shop-reloaded.png`에 있다.
- 검토 조합은 소스 빌드, UVCS cs37, 새 WBP 두 개다. 팀 반영 후 이 조합에서 다시 상점을 연다. 문제 시 상점 코드·설정을 되돌리고 새 위젯의 UVCS 게시 상태를 함께 조율한다. PR 갱신, UVCS 체크인, Cook·패키징 및 독립 리뷰는 미실시다.

## 후속 변경 — 프로필·구매·화면 책임 분리

- 프로필 저장·로드, 구매 판단과 계산, 로비 입력과 화면 표시를 분리했다. 기준 소스는 `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`와 기존 로컬 상점 변경, UVCS는 `/main` `cs37`와 미게시 상점 WBP 두 개다.
- UE 5.9.0-61469031 Windows. 시작 시 작업공간 Unreal MCP는 연결되지 않았고, 격리 에디터 MCP에서 프로젝트와 레벨을 확인한 뒤 WBP 그래프를 수정했다.
- `UProjectYakuzaProfileSubsystem`은 프로필 슬롯 로드, 재화·강화 상태 조회와 저장을 담당한다. `FLobbyShopService`가 DataTable 기준으로 가격과 단계, 재화 차감을 계산해 검증된 상태를 프로필에 전달한다. `ULobbyShopInputSubsystem`은 로비 월드 수명의 단축키 구독과 해제를 담당한다.
- `WBP_LobbyTestShop` Event Graph의 `Display Balance`, `Display Purchase Result` 등이 잔액 형식과 구매 메시지를 지정한다. `WBP_LobbyTestShopRow`의 `Display Offer`, `Display Max Level`, `Display Unavailable Offer`가 강화 이름·단계·가격의 표시 문구를 지정한다. 이전의 좌측 상단 자동 디버그 메시지는 상점 화면 표시로 대체했다.
- 기존 두 WBP의 원본 파일을 임시 폴더에 백업했다. UVCS의 두 바이너리 변경은 로컬이며 게시 changeset은 미반영이다. DataAsset과 DataTable은 게시 cs37에서 읽었다.
- Windows Development Editor 빌드, 두 WBP 컴파일과 저장, `git diff --check`, 기존 `ProjectYakuza.Profile.LoadSlot`이 통과했다. 첫 빌드에서 Blueprint 구현 이벤트의 접근 지정을 private에서 protected로 수정했다.
- 격리 PIE에서 `B`로 상점을 열고, 재화 150에서 가격 225인 공격속도 구매가 거부되며 저장 파일이 보존되는 것을 확인했다. 최대 체력 1단계 구매 후 WBP에 재화 50, 공격속도 2단계, 최대 체력 1단계가 표시됐다. 새 에디터 프로세스의 PIE에서 같은 슬롯을 열어 결과를 재확인했다.
- 증거는 임시 폴더 `ProjectYakuza-LobbyTestShop-e5597cb5`의 `role-split-build.log`, `role-split-playtest.log`, `role-split-reload.log`, `role-split-purchased-ui.txt`, `role-split-reloaded-ui.txt`, `role-split-reloaded.png`에 있다. 패키징과 독립 리뷰는 미실시다.

## 후속 변경 — 로비 진입 시 좌측 상단에 상점 표시

- 목표는 로비에 진입했을 때 재화와 보유 강화 단계를 상점과 함께 좌측 상단에 계속 표시하는 것이다. 기준은 `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`와 기존 로컬 상점 변경, UVCS는 `/main` `cs37` 및 미게시 상점 WBP 두 개다.
- UE 5.9.0-61469031 Windows. 시작 시 작업공간 Unreal MCP는 연결되지 않았고, 격리 에디터 MCP에서 레벨 조회와 WBP 편집·PIE를 수행했다.
- `LobbyShopInputSubsystem.h/.cpp` 및 단축키·닫기 처리를 제거했다. 개발 빌드의 게임 모듈에서 월드 초기화 이벤트에 등록하고, `RobbyLevel`의 BeginPlay에 상점을 추가한다. 표시 중인 위젯을 확인해 중복 생성을 피한다.
- `Content/Game/UI/Lobby/WBP_LobbyTestShop.uasset`의 패널을 좌측 상단에 배치하고 `CloseButton`을 제거했다. 기존 제목과 재화·단계·구매 결과 출력 그래프를 사용한다. 수정 전 상점 WBP는 임시 폴더에 백업했다. UVCS 게시 changeset은 미반영이다.
- Windows Development Editor 빌드, 상점 WBP 컴파일과 `git diff --check`가 통과했다. 격리 PIE에서 키 입력 없이 진입 직후 재화 150, 공격속도 2단계, 최대 체력 0단계가 좌측 상단에 표시됐고, 게임 시간 32.95초에도 유지됐다.
- `B` 입력 후에도 상점이 유지됐고 최대 체력 구매로 재화가 50, 최대 체력이 1단계로 바뀌었다. `TestLevel`에서는 숨겨졌고 `RobbyLevel`에 다시 들어오자 상점이 한 개 표시됐다. 별도 스탠드얼론 실행에서 재화 50, 공격속도 2단계, 최대 체력 1단계를 같은 위치에서 다시 확인했다.
- 증거는 격리 폴더 `ProjectYakuza-LobbyTestShop-e5597cb5`의 `persistent-lobby-build.log`, `persistent-lobby-playtest.log`, `persistent-lobby-purchased.png` 및 `PersistentLobbyUser/Saved/Screenshots/WindowsEditor/PersistentLobby00000.png`에 있다. 패키징과 독립 리뷰는 미실시다.

## 후속 변경 — 상점 시작 등록의 소유 범위 수정

- 공용 `ProjectYakuza.cpp`에 추가했던 등록 코드를 `LobbyProfileTestShop.cpp`로 옮겼다. 게임 모듈 파일과 이전 Slate UI에 필요했던 `ProjectYakuza.Build.cs` 변경을 기준 브랜치 상태로 복원했다.
- UE 5.9.0-61469031 Windows. 작업공간 Unreal MCP 읽기 호출은 연결 실패였다. Git 기준은 `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`, UVCS 기준은 `/main` `cs37`과 미게시 WBP 두 개다. 이번 수정에 따른 애셋 변경은 해당 없음이다.
- 개발 빌드에서 상점 코드가 `FDelayedAutoRegisterHelper`로 월드 초기화 이벤트에 연결하고 엔진 종료 전 해당 연결을 해제한다. 로비 BeginPlay에만 좌측 상단 상점을 표시한다.
- 공용 파일 두 개가 Git 기준과 일치하는 것을 확인했고 `git diff --check`와 Windows Development Editor 빌드를 통과했다. 격리된 새 스탠드얼론 실행에서 조작 없이 좌측 상단에 상점이 열렸고 재화 50, 공격속도 2단계, 최대 체력 1단계가 표시됐다. 실행 전후 테스트 슬롯의 해시가 일치했다.
- 증거는 격리 폴더 `ProjectYakuza-LobbyTestShop-e5597cb5`의 `lobby-local-startup-build.log`, `lobby-local-startup-final.log`, `LocalStartupFinalUser/Saved/Screenshots/WindowsEditor/LobbyLocalStartup00000.png`에 있다. 최종 등록 방식의 별도 PIE, 패키징 및 독립 리뷰는 미실시다.
