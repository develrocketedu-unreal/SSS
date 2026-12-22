# 우클릭 이동 애니메이션 복구

- 작업 `restore-click-movement-animation`, 작성자 Codex, 날짜 2026-12-22. 목표는 `BP_WraithCharacter`가 우클릭으로 움직일 때 기존 지상 이동 애니메이션을 재생하는 것이다.
- Input / Presentation 및 Gameplay 작업이다. `AGENTS.md`, [우클릭 이동 작업 기록](2026-12-22_right-click-movement_codex.md), `Wraith_AnimBlueprint` 지상 상태 머신, UE 5.9의 경로 추종과 캐릭터 이동 구현을 확인했다.
- UE 5.9.0-61469031의 Unreal MCP로 `ProjectYakuza`와 `RobbyLevel`을 확인했다. 작업 중 정상 종료된 에디터를 승인받아 다시 열었고, MCP 연결과 프로젝트를 재확인했다.
- Git 작업 브랜치는 `feature/right-click-movement`이며 HEAD와 로컬 `origin/main`은 `cc2fd89cdfb6dabc9ed08d999514b6afaef2cbce`다. 기존 우클릭 작업의 미커밋 소스는 이 작업에서 수정하지 않았다.
- UVCS 저장소는 `ProjectYakuza/ProjectYakuza@sms1599@unity`이고 브랜치는 `/main`이다. 진단을 시작할 때 기준은 changeset 12였다. 에디터가 종료된 사이 작업공간이 changeset 13으로 갱신됐다. 작업공간 패키지의 SHA-256을 changeset 13에서 내려받은 원본과 비교한 뒤 이 기준본에 수정했다.

## 변경 내용

- `Content/Game/Characters/BP_WraithCharacter.uasset`의 `CharacterMovement`에서 `NavMovementProperties.bUseAccelerationForPaths`를 켰다. 같은 구조체의 다른 설정값은 저장 전후 비교에서 일치했다.
- 기존 AnimBlueprint의 `Idle → JogStart` 조건은 지면에서 속도와 가속도가 모두 있어야 성립한다. 기존 우클릭 이동은 속도가 바뀌어도 이동 가속도가 0이었다. 변경 후 경로 추종이 가속도를 사용하는 캐릭터 이동 입력을 전달한다.
- 변경 전 현재 작업공간에 체크아웃했고, Unreal Source Control에서 `bIsCurrent=true`, `bIsCheckedOut=true`, `bIsCheckedOutOther=false`를 확인했다. 수정된 Blueprint는 로컬 체크아웃 상태이며 게시 changeset은 없다.

## 검증

- 변경 전 `RobbyLevel` PIE에서 속도가 약 553cm/s일 때도 가속도는 0이고 AnimBlueprint의 `IsAccelerating`은 `false`였다. `RobbyLevel`의 PIE 인스턴스에서 옵션을 시험한 뒤 저장 범위를 캐릭터 Blueprint 하나로 결정했다.
- `BP_WraithCharacter`의 Blueprint 컴파일은 경고를 오류로 다루는 조건에서도 통과했다. 패키지를 저장한 뒤 디스크에서 다시 불러왔다.
- 재로드한 애셋으로 단일 로컬 PIE를 실행했다. 커서 아래 지면에 우클릭한 뒤 캐릭터 위치, 가속도와 AnimBlueprint의 지상 상태 머신을 조회했다.

| 레벨 | 이동 거리 | 최대 이동 가속도 | 관찰한 애니메이션 상태 |
| --- | ---: | ---: | --- |
| `RobbyLevel` | 229.3 cm | 2048 cm/s² | `Idle → JogStart → JogStop → Idle` |
| `TestLevel` | 673.5 cm | 2048 cm/s² | `Idle → JogStart → JogStop → Idle` |

- `TestLevel`의 일부 반복 PIE에서는 우클릭과 액션 직접 주입 뒤에도 이동이 시작되지 않았다. 같은 증상은 변경 전 설정으로 시험했을 때도 재현됐다. 반복 입력에서 장거리 `Run` 상태까지 이어지는 검증은 완료하지 못했다. 변경 후 실제로 이동한 세션에서는 지상 애니메이션의 시작과 정지를 확인했다.
- C++ 빌드는 해당 없음. 기존 우클릭 이동용 UE 5.9 Editor 빌드를 사용했다. Cook과 패키징은 미검증이다. `git diff --check`는 통과했다.

## 인계 및 복구

- 현재 우클릭 이동 소스와 입력 에셋을 함께 사용하는 작업공간에 적용했다. UVCS pending의 기존 입력 액션·컨텍스트·컨트롤러 작업을 유지했다. 검증한 PIE를 종료하고 `RobbyLevel`로 돌아갔다.
- 롤백이 필요하면 캐릭터 Blueprint의 해당 옵션을 원래 값으로 돌린다. 원본 패키지는 UVCS changeset 13과 `%TEMP%/ProjectYakuza-wraith-locomotion-68807ea394b045ab95221ff4a706262b/BP_WraithCharacter.cs13.uasset`에 있다. 이 작업에서 레벨 및 AnimBlueprint 패키지 변경은 해당 없음이다.
- 독립 검토와 UVCS 게시가 남아 있다. 검토·게시·인계 후 체크아웃은 현재 소유자가 처리한다.
