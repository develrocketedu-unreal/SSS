# BP_TopDownCharacter 카메라 구성 확인

- 작업 ID `explain-topdown-camera`, 작성자 Codex, 날짜 2026-12-17, 상태 분석 완료
- 목표는 BP_TopDownCharacter의 SpringArm과 Camera의 역할 및 실제 기본값을 설명하는 것이다. 분야는 Input / Presentation이며 `AGENTS.md` §§8, 10, 14를 적용했다. 관련 이슈·PR은 해당 없음.
- UE `5.9.0-61469031`, Unreal MCP 사용 가능. ProjectYakuza에서 `/Game/Game/Levels/TestLevel`이 열려 있었고 PIE는 정지 상태였다.
- 기준 Git `main`의 HEAD는 `6233fad0bdcc8531a6428c46ecda19a321b51ac3`이다. 기존 Config 변경과 이전 작업 보고서가 있었다. UVCS ProjectYakuza `/main` changeset `1`에서 대상 BP는 최신이며 미수정 상태였다.

## 확인 내용

- `/Game/TopDown/Blueprints/BP_TopDownCharacter`의 Blueprint Camera가 Blueprint SpringArm의 자식임을 Unreal MCP에서 조회했다. SpringArm은 길이 1400cm, 회전 Pitch −50° 및 Yaw 45°, 절대 회전 활성, 위치 지연 활성 및 속도 3, 충돌 검사 비활성 상태다. Camera는 원근 투영과 FOV 55°를 사용한다.
- C++ 부모 `AProjectYakuzaCharacter`도 `CameraBoom`과 `TopDownCamera`를 제공한다. 상속된 암은 800cm, Pitch −60°, Yaw 0°이며 상속된 카메라의 FOV는 90°다. 양쪽 카메라의 자동 활성화는 켜져 있다.
- 공용 계약, 코드·설정·애셋 수정, 애셋 잠금 및 체크인은 해당 없음.

## 검증 및 인계

- Blueprint 부모, CDO, 두 카메라와 두 암의 속성, Blueprint Camera의 연결 부모를 MCP로 읽었다. `ProjectYakuzaCharacter.cpp`의 부착 코드와 설치 엔진의 `AActor::CalcCamera`에서 액터를 볼 때 처음 활성 상태인 카메라의 뷰를 선택하는 기본 흐름을 대조했다.
- 후속 확인에서 `TestLevel`의 임시 PIE를 실행했다. 실제 `BP_TopDownCharacter` 플레이어 뷰는 FOV 90°, Pitch −60°, Yaw 0°였다. C++ 부모의 `CameraBoom → TopDownCamera` 설정과 일치하며, Blueprint의 `SpringArm → Camera` 설정(FOV 55°, Pitch −50°, Yaw 45°)과 구별된다.
- 캐릭터와 기본 탑다운 컨트롤러의 Blueprint Event Graph에서 Blueprint Camera로 전환하거나 해당 뷰를 별도로 사용하는 로직은 확인되지 않았다. 이 테스트 경로에서 Blueprint Camera는 렌더링할 플레이어 시점을 제공하지 않는 추가 컴포넌트다.
- 검증용 PIE는 종료 상태로 복원했다. 복구·적용 순서·수동 조치는 해당 없음.
