# ProjectYakuzaPlayerController의 기존 WASD 매핑 연결

- 작업 ID `controller-wasd`, 작성자 Codex, 날짜 2026-12-17, 상태 구현·애셋 저장·빌드 검증 완료
- 목표는 사용자가 만든 `IA_Move`와 `IMC_Default`로 C++ 컨트롤러의 WASD 이동을 구성하는 것이다. 완료 조건은 C++의 동적 키 매핑 제거, 저장된 방향 설정, Editor 빌드와 클래스 기본값 확인이다.
- 분야는 Input / Presentation, Gameplay, Shared / Integration이다. `AGENTS.md` §§4.3, 6, 8, 10–12, 14를 적용했다. 관련 이슈·PR은 해당 없음.
- UE `5.9.0-61469031`과 Unreal MCP 연결을 확인했다. ProjectYakuza의 `/Game/Game/Levels/TestLevel`이 열려 있었고 PIE는 종료 상태였다. `BP_TopDownController`의 부모는 `/Script/Engine.PlayerController`였다.
- 시작 Git은 `main`과 로컬 `origin/main`의 `6233fad0bdcc8531a6428c46ecda19a321b51ac3`이다. UVCS ProjectYakuza `/main`은 changeset `1`이며 대상 입력 애셋 두 개는 이 작업공간에서 신규 추가된 파일이었다. 타인 잠금과 충돌이 없었다. 기존 스테이징된 소스 이동, Config 변경 및 다른 소스 변경을 유지했다.

## 변경 내용

- `Source/ProjectYakuza/Public/System/ProjectYakuzaPlayerController.h`와 `Source/ProjectYakuza/Private/System/ProjectYakuzaPlayerController.cpp`에서 이전에 추가한 런타임 Input Action·Mapping Context 생성과 `EKeys`·`MapKey` 호출을 제거했다. 편집 가능한 기본값으로 기존 `/Game/Game/Input/IA_Move.IA_Move`와 `/Game/Game/Input/IMC_Default.IMC_Default`를 지정했다.
- 클래스는 기존 컨텍스트를 등록하고 `IA_Move`의 Axis2D 값을 받아 카메라 Yaw 기준 수평 이동으로 변환한다. 이 클래스가 등록한 매핑만 해제한다. 현재 플레이의 컨트롤러 연결은 동일하다.
- `Content/Game/Input/IA_Move.uasset`은 Boolean에서 Axis2D로 바꿨고, 반대 키가 상쇄되도록 Cumulative를 설정했다. `Content/Game/Input/IMC_Default.uasset`의 기존 네 행을 유지했다. X는 오른쪽, Y는 앞이며 W는 Swizzle YXZ, A는 X Negate, S는 X Negate 후 Swizzle YXZ, D는 기본 X축이다.
- 템플릿 `/Game/TopDown/Input/IMC_Default`도 동일한 Action을 참조한다. 현재 `BP_TopDownController` 이벤트 그래프에는 그 Action의 연결된 처리 코드가 없었다. 템플릿 컨텍스트 파일과 GAS 키 매핑은 이번 수정 전과 SHA-256이 일치했다. 체크인과 소스 커밋은 미반영이다.

## 검증

- Unreal MCP에서 저장 전 Value Type, 축 누적, 키별 Modifier 종류·순서 및 반전 축을 조회했다. 작업 중 Python 배열의 구조체 수정이 원본 행에 반영되지 않는 점을 발견해 배열을 명시적으로 재설정했다. 최종 Editor 값과 저장 상태를 확인했다.
- UE 5.9 임시 복사본의 `ProjectYakuzaEditor Win64 Development` UHT·컴파일·링크가 통과했다. 기존 Fab 플러그인 의존성 경고가 출력됐다. 같은 바이너리와 디스크에서 복사한 두 애셋을 UE Commandlet에서 로드해 컨트롤러 CDO가 양쪽 원본 경로를 읽고, 저장된 WASD Modifier가 맞는지 확인했다.
- `git diff --check`와 스테이지 검사를 통과했다. 현재 맵은 이 클래스를 사용하지 않으므로 실제 Pawn 이동 PIE는 미검증이다. 열린 작업 에디터는 재시작하지 않았다.

## 인계 및 후속 작업

- 프로젝트에 코드와 입력 애셋을 저장했다. 통합 적용은 소스와 IA/IMC를 함께 사용한다. Config·GameMode·현재 플레이어 Blueprint 적용 절차는 해당 없음.
- 변경 전 애셋은 `%TEMP%/ProjectYakuza-input-originals-37b3f694804444049276ea625fffd886/`에 해시가 일치하는 복사본으로 보관했다. 별도 지시 없이 기존 카메라 기준 이동과 대각선 제한을 유지했다.
