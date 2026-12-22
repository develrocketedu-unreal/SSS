# 마우스 우클릭 이동

- 작업 `right-click-movement`, 작성자 Codex, 날짜 2026-12-22. 구현과 로컬 검증을 완료했다.
- 대화에서 요청한 WASD 이동을 우클릭 이동으로 교체했다. `RobbyLevel`과 `TestLevel`에서 우클릭이 캐릭터를 움직이고 WASD와 좌클릭에 이동 반응이 없으면 완료로 판단했다.
- Input / Presentation 및 Gameplay 작업이다. `AGENTS.md`와 기존 Enhanced Input 설정, 컨트롤러 코드, UE 5.9 설치 엔진의 NavigationSystem 및 PathFollowing 소스를 참고했다. 별도 이슈와 PR은 없다.
- UE 5.9.0-61469031에서 Unreal MCP의 읽기 호출로 `ProjectYakuza` 에디터 및 열린 `RobbyLevel`을 확인했다. 에디터 재실행 후에도 MCP 상태 조회에 성공했다.
- Git `feature/right-click-movement`의 기준 `origin/main`과 작업 HEAD는 `cc2fd89cdfb6dabc9ed08d999514b6afaef2cbce`다. 소스와 보고서는 로컬 미커밋 상태다.
- UVCS 저장소 `ProjectYakuza/ProjectYakuza@sms1599@unity`, 작업공간 `ProjectYakuza`, 브랜치 `/main`, 기준 changeset `12`. 새 changeset은 미게시 상태다.

## 변경 내용

- `Source/ProjectYakuza/Private/System/ProjectYakuzaPlayerController.cpp`가 Boolean 액션의 시작 이벤트에 한 번 반응한다. 커서 아래 Visibility 충돌 지점을 목적지로 처리한다. 유효한 NavMesh가 있으면 목적지를 투영하고 전체 경로를 요청한다. NavMesh가 없거나 Recast에 유효한 타일이 없으면 캐릭터 충돌이 적용되는 직선 경로를 사용한다.
- `Source/ProjectYakuza/Public/System/ProjectYakuzaPlayerController.h`의 `MoveAction` 설명을 갱신했다. `DefaultMappingContext` 및 `MoveAction`의 Blueprint 편집 가능 속성을 유지했다.
- `Content/Game/Input/IA_MoveToCursor.uasset`을 Boolean 액션으로 추가했다. UVCS 상태는 `Added`다.
- `Content/Game/Input/IMC_Default.uasset`에서 WASD 이동 매핑을 제거하고 `RightMouseButton`을 `IA_MoveToCursor`에 연결했다.
- `Content/Game/System/BP_YakuzaPlayerController.uasset`의 `MoveAction`을 `IA_MoveToCursor`로 지정했다. `DefaultMappingContext`는 기존 프로젝트용 `IMC_Default`를 가리킨다. 두 기존 패키지는 현재 작업공간에서 체크아웃했고 타인 체크아웃이 없음을 확인했다. 두 맵과 템플릿 입력 패키지는 그대로 사용한다.

## 검증

- 최종 UE 5.9 UBT `ProjectYakuzaEditor Win64 Development` 빌드와 에디터 재실행에 성공했다. 첫 Live Coding 시도에서 `FindPathSync`의 `const` 호출로 발생한 C2663 오류를 수정했다. 일반 빌드에서 엔진 플러그인 Fab의 ToolsetRegistry 의존성 경고가 출력됐다.
- 컨트롤러 Blueprint를 경고를 오류로 처리하는 조건으로 컴파일했다. 입력 액션, 컨텍스트, Blueprint 세 패키지를 저장했다. 재실행 후 Blueprint 클래스 기본값에서 `DefaultMappingContext`, `MoveAction`, `bShowMouseCursor=true`를 확인했다.
- 두 레벨에서 단일 로컬 PIE를 시작해 `BP_YakuzaPlayerController` 및 `BP_WraithCharacter` 사용을 확인했다. WASD 네 키와 좌클릭을 순서대로 주입한 뒤 좌표를 비교했다. 다음으로 캐릭터 근처의 지면을 커서 위치로 투영하고 Visibility 히트 확인 후 우클릭을 주입했다.

| 레벨 | WASD 이동 | 좌클릭 이동 | 우클릭 이동 |
| --- | ---: | ---: | ---: |
| `RobbyLevel` | 0 cm | 0 cm | 220.36 cm |
| `TestLevel` | 0 cm | 0 cm | 218.91 cm |

- `RobbyLevel`에는 NavMesh 볼륨이 없었다. `TestLevel`의 Recast에는 활성 타일이 0개였고 지면 투영과 경로 조회에 실패했다. 빈 Recast를 처리한 뒤 두 맵의 위 결과를 얻었다. 유효한 NavMesh가 있는 맵에서의 장애물 우회와 Cook/패키징은 미검증이다.
- `git diff --check`를 통과했다. UVCS pending에는 해당 에셋 세 개와 작업 전부터 있던 `BP_TestEnemy.uasset.private.0`만 남았다. PIE를 종료하고 시작 시 열려 있던 `RobbyLevel`로 돌아갔다.

## 인계 및 후속 작업

- 이번 변경에서 우클릭을 누르는 순간의 지점을 목적지로 잡고, 유효한 NavMesh가 없는 두 레벨은 직선 이동을 사용하도록 결정했다. 이 동작에서는 장애물 우회 경로가 제공되지 않는다.
- 통합 검증 시 이 소스의 Editor 빌드와 입력 패키지 세 개를 같은 작업공간에서 사용한다. 기존 `main`의 Axis2D 컨트롤러와 이 Boolean 입력 패키지를 섞으면 이동 액션이 바인딩되지 않는다. 변경 조합의 독립 검토와 게시가 남아 있다.
- 복구가 필요하면 해당 컨트롤러의 두 소스 파일과 기존 두 패키지를 각 기준 리비전으로 함께 복원하고 신규 액션 추가를 취소한다. 기존 패키지의 작업 전 복사본은 `%TEMP%/ProjectYakuza-right-click-2fbd927b555b4135b40384660c490fad/`에 보관했다. 체크아웃은 게시 및 인계 시 현재 소유자가 처리한다.
