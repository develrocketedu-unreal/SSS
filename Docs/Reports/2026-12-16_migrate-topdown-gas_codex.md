# TopDownTest GAS 기반 이식

- 작업 ID `migrate-topdown-gas` / 작성자 Codex / 날짜 2026-12-16 / 상태 구현 및 로컬 검증 완료
- 목표는 TopDownTest의 GAS 기반과 피해·회복·쿨다운 예제를 ProjectYakuza의 기본 탑다운 플레이 경로에 연결하는 것이다. 완료 조건은 Editor 타깃 빌드, 관련 Blueprint 컴파일, 기본 맵 PIE에서 입력과 체력 검증이다.
- 분야는 Gameplay, Input / Presentation, Shared / Integration이다. `AGENTS.md` §§4–12와 TopDownTest의 README·GAS 구현·Blueprint 구성을 참고했다. 관련 이슈·PR은 해당 없음. [이전 MCP 점검](2026-12-16_verify-unreal-mcp_codex.md).
- UE `5.9.0-61469031`. 작업 시작 및 빌드 후 재실행 때 모두 Unreal MCP의 리스너와 ProjectYakuza 프로세스를 대조하고 `/Game/TopDown/Lvl_TopDown`을 읽었다. Blueprint와 PIE GAS 조회도 가능했다.
- 참조 프로젝트는 TopDownTest `main`의 `82c61ee3d2bf2fd3f340268feb3d1ceff43ec3b3`이며 GAS 원본 커밋은 `7730bb3fad646618fa3d0ac89cf8c3a1361e95fb`다. 참조 프로젝트 작업 트리는 깨끗했다. ProjectYakuza에는 Git 저장소와 UVCS 작업공간이 없어 대상 브랜치·SHA·애셋 리비전·잠금은 해당 없음. 사용자가 버전관리 설정 전의 로컬 애셋 수정에 동의했다.

## 변경 내용

- `ProjectYakuza.uproject`와 `Source/ProjectYakuza/ProjectYakuza.Build.cs`에 GameplayAbilities 플러그인 및 직접 사용하는 GameplayAbilities·GameplayTags 모듈을 연결했다. `Config/DefaultEngine.ini`에 기존 TopDownTest 클래스 세 개의 범위 지정 Core Redirect를 등록했다.
- `Source/ProjectYakuza/{Public,Private}/Character/BaseCharacter.*`에 Pawn 소유 ASC와 기본 능력 부여를 추가했다. ASC는 Owner와 Avatar로 캐릭터 자신을 쓰며 컨트롤러 변경 시 캐시를 갱신한다. 기본 능력은 Authority에서 캐릭터 시작 시 한 클래스당 한 번 부여되며, 캐릭터 수명과 함께 정리된다. `ProjectYakuzaCharacter.h`가 이 클래스를 상속한다.
- `Source/ProjectYakuza/{Public,Private}/AbilitySystem/Attribute/BaseAttributeSet.*`에서 Health와 MaxHealth의 원본을 관리한다. 초기값은 100이며 즉시 효과 처리 시 체력을 0부터 최대 체력까지 제한한다. `AbilitySystem/ProjectGameplayTags.*`에 원본의 Native Gameplay Tags 9개를 등록했다. `State.Dead`와 `State.Stunned`는 예제 능력의 차단 조건이다. 체력 0에서 회복 가능한 원본 예제 동작을 유지했다.
- `/Game/Game/AbilitySystem/Abilities`에 `GA_TestSelfDamage`, `GA_TestHeal`을, `/Game/Game/AbilitySystem/Effects`에 `GE_TestDamage`, `GE_TestHeal`, `GE_TestCoolDown`을 이식했다. `/Game/Game/Input`에 `IA_TestDamage`와 `IA_TestHeal`을 추가했다.
- `/Game/TopDown/Blueprints/BP_TopDownCharacter`에 시작 능력 두 개를, `BP_TopDownController`에 능력 태그로 활성화하는 입력 그래프를 적용했다. `/Game/TopDown/Input/IMC_Default`에서 숫자 `1`은 피해, `2`는 회복이고 기존 클릭·터치 매핑도 들어 있다. 기존 세 패키지는 원본 GAS 커밋 직전 버전과 해시가 일치해 백업 후 교체했다.
- 원본과 동일한 패키지 경로로 복사해 GA·GE·Enhanced Input 간 참조를 유지했다. Unreal Editor에서 네 종의 패키지에 직렬화된 네이티브 참조를 ProjectYakuza 경로로 재저장했다. 애셋 체크인과 소스 커밋은 미반영이다.

## 검증

- UE 5.9 UBT에서 `ProjectYakuzaEditor Win64 Development`의 UHT·컴파일·링크가 성공했다. 엔진 Fab 플러그인의 ToolsetRegistry 의존성 경고가 출력됐다.
- 첫 로드에서 이식된 GE의 원본 스크립트 패키지 임포트 경고가 출력됐다. 영향받는 네 패키지를 재저장하고 디스크에서 `/Script/TopDownTest`가 제거되었으며 `/Script/ProjectYakuza`를 참조하는 것을 확인했다.
- Unreal MCP에서 플레이어 BP의 부모가 `/Script/ProjectYakuza.ProjectYakuzaCharacter`인 것을 확인했다. GA 2개, GE 3개, 캐릭터와 컨트롤러 BP를 경고를 오류로 처리하는 옵션으로 컴파일했고, 7개 모두 저장 상태임을 확인했다.
- `Lvl_TopDown` 싱글플레이 PIE에서 Health/MaxHealth 100과 레벨 1 시작 능력 2개를 확인했다. 숫자 `1`은 체력을 25 낮추고 3초 쿨다운 태그를 부여했다. 쿨다운 중 재입력은 피해를 적용하지 않았고 만료 후 다시 적용했다. 숫자 `2`는 25를 회복했다. 체력은 반복 피해에 0 아래로 내려가지 않았고, 0에서 회복했으며, 최대 체력에서 회복해도 100을 넘지 않았다.
- PIE 종료 후 새 세션에서 체력 100, 능력 2개, 활성 효과 0개를 확인했다. 재저장 후에도 피해가 적용됐다. 테스트 PIE는 종료했고 에디터는 실행 중이다.
- 패키징·Shipping·멀티플레이 검증, 클릭 이동의 실제 플레이 및 터치 기기 검증은 미실행이다. 기본 입력 매핑은 디스크의 패키지 참조를 확인했다.

## 인계 및 후속 작업

- 대상 프로젝트에서 빌드·Blueprint 컴파일·기본 맵 GAS 플레이 검증을 완료했다. Git/UVCS 반영과 독립 리뷰는 해당 환경이 마련된 뒤 진행할 수 있다.
- 소스와 Core Redirect를 먼저 적용하고 UE 5.9 Editor를 빌드한 다음 애셋을 반영한다. 복구할 때는 같은 조합에서 소스·설정과 이식한 새 애셋을 되돌리고, 기존 BP·컨트롤러·입력 매핑 세 파일은 `%TEMP%/ProjectYakuza-gas-transfer-7453f6ec3c404da2a2ac8a33ae74fad6/Content/TopDown/` 아래의 검증된 원본으로 복원한다.
- 이식 시 별도 기획 값 없이 원본 예제 수치와 입력을 사용했다. 원본과 달리 ASC의 UE 5.9 기본 서브오브젝트 검색을 사용해 AttributeSet 중복 등록을 피했고, Blueprint BeginPlay에서 사용할 수 있도록 시작 능력을 먼저 부여했다.
