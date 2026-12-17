# 플레이어 컨트롤러 입력 애셋을 Blueprint에서 설정

- 작업 ID `controller-bp-input-defaults`, 작성자 Codex, 날짜 2026-12-17, 상태 구현·반영·PIE 검증 완료
- 목표는 C++ 입력 애셋 경로를 제거하고 TestLevel의 플레이어 컨트롤러 Blueprint Class Defaults에서 입력 애셋을 편집할 수 있게 하는 것이다. 빌드, Blueprint 저장과 WASD 실이동을 완료 조건으로 삼았다.
- 분야는 Input / Presentation, Gameplay, Shared / Integration이다. `AGENTS.md` §§6, 8, 10–12, 14를 적용했다. [이전 WASD 작업](2026-12-17_controller-wasd_codex.md).
- UE `5.9.0-61469031`. 시작 및 재실행 후 Unreal MCP에서 ProjectYakuza의 `/Game/Game/Levels/TestLevel`을 확인했다. TestLevel의 GameMode와 플레이어 컨트롤러는 각각 `BP_YakuzaGameMode`, `BP_YakuzaPlayerController`다.
- 기준 Git은 `main`과 로컬 `origin/main`의 `6233fad0bdcc8531a6428c46ecda19a321b51ac3`이다. UVCS ProjectYakuza `/main`은 changeset `1`이었다. 수정한 `BP_YakuzaPlayerController`는 현재 작업공간에서 새로 추가된 에셋이며 타인 잠금과 충돌이 없었다.

## 변경 내용

- `Source/ProjectYakuza/Public/System/ProjectYakuzaPlayerController.h`와 `Source/ProjectYakuza/Private/System/ProjectYakuzaPlayerController.cpp`에서 애셋 경로를 로드하던 생성자를 제거했다. `DefaultMappingContext`와 `MoveAction`의 `EditDefaultsOnly` 지정은 유지했으며, 설정 누락 오류에 Class Defaults에서 지정할 항목을 명시했다.
- `/Game/Game/System/BP_YakuzaPlayerController`의 **Class Defaults → Input**에서 `Default Mapping Context`에 `/Game/Game/Input/IMC_Default`, `Move Action`에 `/Game/Game/Input/IA_Move`를 지정하고 저장했다. Axis2D 계약을 사용한다. TestLevel, GameMode, 입력 애셋의 파일 내용은 이 변경에서 수정하지 않았다. 소스 커밋과 UVCS 체크인은 미반영이다.

## 검증

- 사용자가 에디터를 정상 종료한 뒤 `ProjectYakuzaEditor Win64 Development` 빌드의 UHT·컴파일·링크가 통과했다. 엔진 Fab 의존성 경고가 출력됐다.
- 새 에디터에서 네이티브 컨트롤러 CDO의 두 애셋 필드가 비어 있고 Blueprint CDO가 지정한 두 애셋을 참조하는지 읽었다. Blueprint 컴파일 및 저장 후 dirty가 false였고, 디스크의 Blueprint 패키지에서 두 속성명과 애셋 경로를 확인했다.
- 실제 TestLevel PIE에서 `BP_YakuzaPlayerController_C`가 `BP_TestCharacter_C`를 제어했다. 0.25초씩 눌러 화면 기준 W 앞 74.1cm, A 왼쪽 74.1cm, S 뒤 73.6cm, D 오른쪽 73.6cm 이동을 확인했다. 검증용 PIE는 정상 종료했다.
- `git diff --check` 및 스테이지 검사 통과. Shipping 및 Cook은 미실행이다.

## 인계 및 후속 작업

- 설정은 Blueprint Class Defaults에서 편집한다. 통합할 때 C++과 Blueprint를 함께 적용한다.
- 변경 전 Blueprint, GameMode와 TestLevel의 디스크 복사본은 `%TEMP%/ProjectYakuza-controller-bp-639a5947fd58480e94db83566ff07280/`에 있다. 다른 외부 변경을 덮어쓰지 않는 조합에서 복구한다.
- 별도 지시 없이 기존 `IA_Move`와 프로젝트용 `IMC_Default`를 유지하고 이전 이동 기준을 사용했다. 별도 수동 조치는 해당 없음.
