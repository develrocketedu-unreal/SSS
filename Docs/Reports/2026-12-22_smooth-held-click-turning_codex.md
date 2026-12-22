# 우클릭 유지 중 방향 전환 개선

- 작업 `smooth-held-click-turning`, 작성자 Codex, 날짜 2026-12-22. 우클릭을 유지한 채 방향을 바꿀 때 이동 방향과 캐릭터 회전이 연속적으로 이어지고, 짧은 클릭과 버튼을 뗀 뒤 이동을 사용할 수 있으면 완료다.
- Input / Presentation 및 Gameplay 작업이다. `AGENTS.md`와 UE 5.9의 `UPathFollowingComponent`, `UCharacterMovementComponent` 구현을 앞선 작업 기록과 대조했다. [홀드 이동 구현](2026-12-22_hold-click-movement_codex.md) · [끊김 진단](2026-12-22_hold-click-movement-stutter_codex.md)
- UE 5.9.0-61469031에서 작업 시작 시 에디터가 닫혀 Unreal MCP의 읽기 호출이 연결되지 않았다. 승인받아 에디터를 열고 `RobbyLevel`과 캐릭터 클래스 기본값을 조회했다. 일반 빌드 후 에디터를 다시 열어 MCP를 재확인했다.
- Git 브랜치는 `feature/right-click-movement`, 기준 HEAD는 `86d89d64b9bdca1a9dce4cda7e29d6b778da0a95`, 원격 `main`은 `cc2fd89cdfb6dabc9ed08d999514b6afaef2cbce`다. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity`의 `/main` 기준은 changeset 14다.

## 변경 내용

- `Source/ProjectYakuza/Private/System/ProjectYakuzaPlayerController.cpp`와 `Source/ProjectYakuza/Public/System/ProjectYakuzaPlayerController.h`를 수정했다. 컨트롤러가 만드는 경로 추종 컴포넌트의 `PostProcessMove`에서 이동 입력의 수평 방향을 처리한다.
- 같은 우클릭 동안 진행 중인 경로가 새 목적지로 바뀌면 이전 방향부터 새 방향까지 최단 각도로 보간한다. 프레임 시간을 사용하며 시간 상수는 0.14초다. 입력 크기와 수직 성분을 유지한다. 새 클릭을 시작할 때 이전 방향 상태를 초기화한다.
- `BP_WraithCharacter`의 `Orient Rotation to Movement`와 가속도 기반 경로 이동이 캐릭터 회전과 애니메이션에 사용된다. 이 작업에서 변경하는 Blueprint 또는 맵 애셋은 해당 없음이다.

## 검증

- UE 5.9 UBT `ProjectYakuzaEditor Win64 Development` 빌드 및 에디터 재실행을 완료했다. 엔진 플러그인 Fab의 의존성 경고가 출력됐다. `git diff --check`를 통과했다.
- `RobbyLevel`의 단일 플레이어 PIE에서 우클릭을 약 1.25초 유지하며 이동 중 커서를 전방에서 옆으로 옮겼다. 조향 입력 방향은 캐릭터 이동 컴포넌트의 가속도에서 측정했다. 방향 변화 시작 후 약 0.24초의 측정값을 비교했다.

| 항목 | 변경 전 | 변경 후 |
| --- | ---: | ---: |
| 연속 샘플 사이 최대 조향 방향 변화 | 90.36° | 15.40° |
| 방향 전환 중 최소 이동 속도 | 472.8cm/s | 600.0cm/s |

- 변경 후 정상 `JogStart`, `Run`, `JogStop`을 관찰했다. 홀드를 해제한 뒤 커서를 옮겨도 기존 목적지까지 이동해 멈췄고, 약 0.06초 클릭으로 다른 지점에 이동해 멈췄다.
- `TestLevel`의 기본 뷰포트 PIE는 변경 전후 모두 시험 우클릭에서 캐릭터가 출발하지 않아 각도 비교를 하지 못했다. 변경 후 별도 PIE 창에서도 같은 결과였다. 테스트 세션을 종료하고 `RobbyLevel`로 돌아갔다. 내비게이션 메시가 있는 맵의 코너 통과와 Cook/패키징은 미검증이다.

## 인계 및 복구

- 소스 변경과 보고서는 현재 브랜치에 미커밋 상태다. UVCS changeset 14 기반 입력 및 캐릭터 애셋과 함께 확인했다. 새 에셋 체크아웃 및 게시 changeset은 해당 없음이다.
- 복구할 때는 컨트롤러 소스 두 파일에서 이번 경로 입력 보간 변경을 제거하고 Editor를 빌드한다. 독립 검토와 Git 반영은 남아 있다.
