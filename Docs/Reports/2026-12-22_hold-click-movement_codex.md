# 우클릭을 누르는 동안 이동 목적지 갱신

- 작업 `hold-click-movement`, 작성자 Codex, 날짜 2026-12-22. 한 번 클릭으로 이동을 시작하고, 같은 우클릭을 누르고 있는 동안 커서에 따라 목적지가 바뀌며, 버튼을 떼면 마지막 목적지를 따라가면 완료다.
- Input / Presentation 및 Gameplay 작업이다. `AGENTS.md`, [우클릭 이동 작업](2026-12-22_right-click-movement_codex.md), [이동 애니메이션 복구](2026-12-22_restore-click-movement-animation_codex.md), UE 5.9의 Enhanced Input 이벤트 순서 및 경로 추종 API를 참고했다.
- UE 5.9.0-61469031에서 Unreal MCP로 `ProjectYakuza`의 현재 레벨과 PIE 상태를 조회했다. 빌드 후 에디터를 다시 열어 MCP 연결과 `RobbyLevel`을 재확인했다.
- Git 작업 브랜치는 `feature/right-click-movement`이며 HEAD와 원격 `main`은 `cc2fd89cdfb6dabc9ed08d999514b6afaef2cbce`다. UVCS 작업공간 `ProjectYakuza`의 `/main` 기준은 changeset 13이다.

## 변경 내용

- `Source/ProjectYakuza/Private/System/ProjectYakuzaPlayerController.cpp`에서 기존 `MoveAction`의 `Started`로 다음 조회 시각을 초기화하고 `Triggered`에서 클릭 및 누르는 동안의 이동을 처리한다. UE 5.9는 두 이벤트가 한 프레임에 발생하면 `Started`를 먼저 실행한다.
- 최초 입력은 즉시 처리하고 계속 누르면 0.10초 간격으로 커서 아래 지점을 갱신한다. 이미 이동 중인 목적지와 10cm 이내면 경로를 유지한다. 현재 위치가 클릭 지점의 도착 범위에 들어오면 진행 중인 경로를 끝낸다. 버튼을 놓으면 목적지 갱신이 끝나고 이동 중인 경로는 계속 실행된다.
- `Source/ProjectYakuza/Public/System/ProjectYakuzaPlayerController.h`에 입력 바인딩 핸들과 다음 조회 시각을 추가했다. 컨트롤러의 기존 입력 정리에서 두 바인딩을 제거한다.
- 소비자는 `BP_YakuzaPlayerController`에서 연결한 `IA_MoveToCursor`와 `IMC_Default`를 쓴다. `BP_WraithCharacter`의 가속도 기반 경로 이동도 기존 설정을 쓴다. 변경 애셋과 신규 체크아웃은 해당 없음이다.

## 검증

- 일반 UE 5.9 UBT `ProjectYakuzaEditor Win64 Development` 빌드에 성공했다. 엔진의 Fab 플러그인 의존성 경고가 출력됐다. 승인받아 정상 종료하고 빌드 후 에디터를 다시 열었다.
- 단일 로컬 PIE에서 `RightMouseButton`을 약 1.1초 동안 주입하며 중간에 커서를 옮겼다. 이동 컴포넌트의 실제 경로 목적지를 조회했다. 버튼을 뗀 뒤 다른 위치로 커서를 옮겨 목적지가 같은지도 확인했다. 좌표 단위는 cm다.

| 레벨 | 홀드 중 첫 목적지 XY | 같은 홀드 중 바뀐 XY | 버튼 해제 직후 및 커서 이동 후 XY |
| --- | --- | --- | --- |
| `RobbyLevel` | `(849.4, 643.5)` | `(648.5, 1062.8)` | 두 시점 모두 `(257.3, 955.9)` |
| `TestLevel` | `(472.7, 0.0)` | `(241.6, 664.3)` | 두 시점 모두 `(290.4, 965.2)` |

- `TestLevel`에서 버튼을 놓은 뒤 마지막 목적지에 도착해 멈췄고, 약 0.06초의 짧은 우클릭으로도 다음 목적지로 이동해 멈췄다. 이동 중 기존 `JogStart`와 `Run`, 정지 시 `JogStop`과 `Idle`을 관찰했다. `RobbyLevel`에서는 홀드와 해제 동작은 확인했고 짧은 클릭 이후의 추가 이동에는 별도 판정을 내리지 않았다.
- 재실행 후 Blueprint의 액션과 컨텍스트, 캐릭터의 `Use Acceleration for Paths=true`를 조회했다. 두 PIE를 종료하고 `RobbyLevel`로 돌아갔다. `git diff --check`를 통과했다. 유효한 NavMesh가 있는 맵에서의 장애물 우회와 Cook/패키징은 미검증이다.

## 인계 및 복구

- 소스와 보고서는 현재 브랜치의 로컬 미커밋 상태다. 기존 우클릭용 입력 애셋과 캐릭터 설정을 사용할 수 있는 리비전 조합에서 Editor를 빌드한다. 이 작업의 새 UVCS 게시 및 잠금 인계는 해당 없음이다.
- 이 작업만 되돌리려면 C++의 `Started` 1회 처리로 복구하고 홀드 갱신 시각과 추가 바인딩을 제거한다. 앞서 작업한 우클릭 입력과 이동 애니메이션 변경은 유지한다. 독립 검토와 Git 반영은 남아 있다.
