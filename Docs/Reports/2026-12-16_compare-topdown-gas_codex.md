# TopDownTest와 ProjectYakuza GAS 비교

- 작업 ID `compare-topdown-gas` / 작성자 Codex / 날짜 2026-12-16 / 상태 분석 완료
- 목표는 원본과 이식본의 코드·설정·애셋 차이를 설명하는 것이다. 분야는 Gameplay와 Shared / Integration이다. [이식 보고서](2026-12-16_migrate-topdown-gas_codex.md).
- Unreal MCP에서 UE `5.9.0-61469031`, ProjectYakuza 프로세스, 열린 레벨 `/Game/TopDown/Lvl_TopDown`을 읽기 전용으로 확인했다.
- 원본 TopDownTest `main`은 `82c61ee3d2bf2fd3f340268feb3d1ceff43ec3b3`이며 작업 트리가 깨끗했다. 대상은 Git·UVCS 작업공간이 설정되지 않은 ProjectYakuza 로컬 작업본이다.

## 비교 결과

| 항목 | TopDownTest | ProjectYakuza |
| --- | --- | --- |
| ASC 초기화 | 캐릭터 BeginPlay에서 `AddAttributeSetSubobject`와 `InitAbilityActorInfo` 호출 | UE 5.9 ASC의 컴포넌트 초기화와 소유 AttributeSet 검색 사용 |
| 시작 능력 | `Super::BeginPlay()` 뒤 부여하며 `bStartupAbilitiesGranted`로 반복 호출 차단 | `Super::BeginPlay()` 전에 부여하며 `FindAbilitySpecFromClass`로 클래스 중복 차단 |
| 캐시 갱신 | 캐릭터의 별도 컨트롤러 변경 처리 없음 | 초기화된 ASC의 ActorInfo를 `NotifyControllerChanged`에서 갱신 |
| C++ 접근 범위 | ASC·AttributeSet·시작 능력은 `protected`, Health 및 MaxHealth는 `public` | 필드는 `private`, 조회 메서드와 Blueprint 속성 노출 유지 |
| AttributeSet | 프로젝트의 접근자 매크로 및 분기별 Health 제한 | UE `ATTRIBUTE_ACCESSORS_BASIC` 및 공통 Health 제한 호출. 초기값, 제한 범위 및 복제 정책은 원본과 같다. |
| 모듈 | GameplayAbilities·GameplayTags·GameplayTasks 직접 선언 | GameplayAbilities·GameplayTags 직접 선언. GameplayTasks는 GameplayAbilities를 통해 제공된다. |
| 참조 경로 | `/Script/TopDownTest` 네이티브 타입 | `/Script/ProjectYakuza` 네이티브 타입과 기존 경로를 읽는 Core Redirect 3개 |

- ASC·AttributeSet은 양쪽 모두 캐릭터가 소유하고, ASC의 Owner와 Avatar는 캐릭터 자신이다. Native Gameplay Tags 9개의 값과 테스트 피해·회복·쿨다운 수치는 원본과 같다.
- GA 2개, 쿨다운 GE, IA 2개, IMC는 원본과 SHA-256이 일치했다. 캐릭터·컨트롤러 BP와 피해·회복 GE는 이식 중 네이티브 참조를 저장해 원본과 파일 해시가 다르다.
- 이번 분석에서 코드·설정·애셋·잠금·리비전 변경은 해당 없음.

## 검증 및 인계

- C++ 헤더·구현 6개를 `git diff --no-index`로 비교하고 타깃의 상속·모듈·Core Redirect를 직접 확인했다. 상속을 소비하는 탑다운 캐릭터의 .cpp는 프로젝트 이름과 저작권 주석을 제외하고 줄 단위로 일치했다.
- 바이너리 10개를 SHA-256으로 대조했다. 빌드·PIE는 비교 작업에서 반복하지 않았다. 이전 실동작 검증 결과는 이식 보고서에 있다.
- 적용 순서, 복구, 수동 조치 및 별도 후속 작업은 해당 없음.
