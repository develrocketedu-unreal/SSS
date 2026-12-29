# ProjectYakuza 일반 적 Mass 전환과 전투 동작

| 항목 | 내용 |
|---|---|
| 작업 ID · 작성자 · 날짜 | mass-enemy-branch-overview · Codex · 2026-12-29 |
| 상태 | 브랜치 구현과 로컬 후속 수정 종합. 이번 작업은 한국어 주석 및 문서 작성, 정적 검증 완료 |
| 목표 | 일반 적 1,000마리까지 처리할 수 있는 구조와 기존 플레이어·보스의 연동 방식을 설명한다. |
| 완료 기준 | 커밋 및 로컬 변경을 모두 추적하고, 설정부터 사망과 정리까지 코드 위치와 검증 근거를 연결한다. 주석 이외의 코드는 보존한다. |
| 분야 · 기준 | Gameplay, Input / Presentation, Art / TA, Shared / Integration. [프로젝트 지침](../../AGENTS.md), SSS_Mass_Entity_Refactoring_Codex_Spec.md, 아래 단계별 보고서. 별도 이슈·PR 번호 미확인 |
| 환경 | UE 5.9.0-61469031, Win64, ProjectYakuza, TestLevel. Unreal MCP 사용 가능. PIE가 종료된 상태에서 프로젝트와 웨이브 데이터 조회 |

## 1. 변경 요약과 적용 범위

일반 적의 위치, 속도, 체력, 충돌 크기와 보상을 Mass 엔티티에 저장한다. 같은 월드의 적들이 추적 계산과 공간 검색을 공유한다. 플레이어와 보스는 기존 Character와 GAS 경로를 사용한다. 두 종류의 적을 함께 조준하고 한 발이 처음 닿은 대상에만 피해를 주도록 전투 코드를 연결했다.

후속 수정으로 플레이어가 일반 적을 뚫고 지나가던 문제와 NavMesh 경계에서 일부 적이 출발하지 못하던 문제를 처리했다. Larvae의 대기·걷기 애니메이션은 실제 이동 속도를 사용한다.

**현재 TestLevel의 일반 적 상한은 1·2·3웨이브 각각 20·50·100마리다.** 1,000마리는 일반 적과 보스를 합친 시스템 상한이다. 1,000마리 실험은 PIE에서 임시 데이터를 사용했다.

### 기준 리비전

| 구분 | 리비전과 범위 |
|---|---|
| 공통 조상 | `0958971ae0e1cd2d1a8aab6ded72493148ba4cb0` |
| 대상 브랜치 | `origin/main` 및 원격 main `055a45ce01b80a4103ca4699a13f247ce5a9f514` |
| 기능 브랜치 | `feature/mass-enemy` HEAD `2cf7ebf5ca2f069955869477a09f81e195e3c106`. 공통 조상 이후 기능 커밋 1개. 일반 적 전환, 전투 연동, 애니메이션 및 초기 검사 포함 |
| 로컬 후속 변경 | 플레이어 이동 충돌, NavMesh 경계 보정과 복구, 관련 테스트·주석·보고서. HEAD만 내려받으면 이 변경은 빠진다. |
| UVCS | `ProjectYakuza/ProjectYakuza@sms1599@unity`의 `/main/feature(mass-entity)` cs38. cs37과 비교해 수정 4개, 추가 2개. 작업공간은 cs38이며 이번 작업의 애셋 편집 및 잠금은 없다. |

공통 조상에서 현재 작업 트리까지의 기능 변경을 기준으로 삼고 Git 미추적 소스도 포함했다. main에만 추가된 증강 UI는 이 브랜치의 변경으로 계산하지 않았다. 이전 문서에 적힌 cs37 미게시 상태는 당시 기록이며 현재는 cs38이 게시되어 있다.

## 2. 웨이브 데이터 읽는 법

MCP로 조회한 `DA_TestStage_Waves`의 스테이지 길이는 90초이며 보스 이벤트는 0개다. 아래는 각 웨이브의 첫 번째 일반 적 항목이다. 세 항목 모두 `bUseMass`가 켜져 있다.

| 구간 | 초당 스폰 요청 | 일반 적 상한 | 표시 | 시작 체력 배율 | 시작 공격력 배율 | 처치 보상 |
|---|---:|---:|---|---:|---:|---:|
| 0~30초 | 1 | 20 | 큐브 | 1.0 | 1.0 | 없음 |
| 30~60초 | 5 | 50 | Larvae | 1.5 | 1.2 | XP 50 오브 |
| 60~90초 | 15 | 100 | Larvae | 2.5 | 1.5 | XP 50 오브 |

- 기본 체력 100, 공격력 10, 이동 속도 180cm/s, 캡슐 반경 42cm, 반높이 96cm, 도착 여유 30cm를 사용한다. `MeshOffset`은 표시 위치만 변경한다.
- `GetSpawnScaling`은 현재와 다음 웨이브의 배율을 시간으로 선형 보간한다. 45초에 생성된 Larvae는 체력 200, 공격력 13.5로 시작한다. 마지막 구간은 250과 15를 유지한다. 기존 개체의 스탯은 소급 변경하지 않는다.
- 공격력은 생성 시 저장하는 수치다. 이 브랜치에서 접촉 피해나 새로운 적 공격 행동을 추가하지 않았다.
- `bUseMass`를 끄면 보존한 `EnemyClass`로 Actor를 생성한다. 켜면 `MassEnemy` 정의가 필요하며 설정 실패 시 자동으로 Actor를 생성하지 않는다. 양의 가중치를 가진 항목만 선택 대상이다.
- `MovementProvider`가 있으면 지정 메시, 레이어 수, 시퀀스와 Blend Space를 검사한다. 보상 오브와 XP의 조합, 캡슐 규격, 속도 및 스탯도 검증한다.

## 3. 런타임 동작 순서

아래는 데이터와 호출의 의존 관계다. 조준 타이머와 투사체 갱신은 각자 실행되므로 모든 상자가 매 프레임 이 순서로 호출되지는 않는다.

```mermaid
flowchart TD
    A[StageWaveData] --> B[CombatManager]
    B --> C[EnemySpawner]
    C -->|보스 또는 Actor 항목| D[EnemyCharacter와 ASC]
    C -->|Mass 항목| E[MassEnemySubsystem]
    E --> F[EnemyChaseProcessor]
    F --> G[위치와 공간 그리드 갱신]
    G --> H[개별 메시 또는 인스턴스 애니메이션]
    G --> I[플레이어 이동 충돌]
    G --> J[TargetingComponent]
    D --> J
    J --> K[GA_BasicFire]
    K --> L[ProjectileSubsystem]
    L -->|Actor 우선 충돌| M[GameplayEffect]
    L -->|Mass 우선 충돌| N[체력 차감]
    L -->|벽 우선 충돌| O[투사체 제거]
    N -->|체력 소진| P[엔티티와 표시 제거]
    P -->|보상 설정 시| Q[XPOrb와 플레이어 성장]
```

### 3.1 월드 초기화와 생성 예산

1. `UMassEnemySubsystem::Initialize`가 Game 또는 PIE 월드의 엔티티 매니저를 얻는다. 기본 시뮬레이션 구성과 애니메이션 프래그먼트가 추가된 구성 두 종류를 준비한다.
2. `ACombatManager`는 스테이지 데이터와 스포너 제어권을 확인한다. 동기 생성이 Mass 처리 구간과 겹치지 않도록 `TG_PostUpdateWork`에서 갱신한다.
3. 보스 이벤트를 먼저 처리한다. 보스는 기본 배율의 Actor로 생성하고 사망 이벤트를 연결한다. 실패하면 제한 시간 안에서 재시도한다. 일반 적 상한을 구할 때 전체 보스 이벤트 수에 해당하는 자리를 예약한다.
4. 일반 적은 경과 시간에 따라 스폰 예산을 누적한다. `SelectEntry`가 가중치로 후보를 고르고 `TrySpawnEnemy`가 성공하면 예산을 차감한다. 상한에 도달하면 예산을 비우므로 빈자리가 생겨도 밀린 요청이 한꺼번에 실행되지 않는다.

### 3.2 스폰 위치와 NavMesh 경계

`AEnemySpawner::TrySpawnEnemy`는 제어권, 재진입, 총 생존 상한을 확인한다. Actor는 클래스 기본값에서, Mass는 데이터 정의에서 캡슐과 바닥 경사 조건을 읽는다.

1. 플레이어 주변 원환 영역에서 면적에 맞게 무작위 위치를 뽑고 플레이어와 후보를 같은 NavMesh에 투영한다.
2. Mass 후보는 `IsBlockedStart`로 출발점 자체가 막히는지 검사한다. 경계에 정확히 놓이면 투영과 경로 탐색이 성공해도 첫 이동이 막힐 수 있다.
3. 막힌 지점은 `FindInset`에서 Recast 폴리곤 중심 쪽으로 최대 2cm 옮긴다. 같은 폴리곤에 다시 투영되는지, 안쪽에서 경계까지 역방향 검사가 통과하는지 확인한다. 실패하면 다음 후보를 시도한다. 맵의 특정 좌표를 사용하지 않는다.
4. 최종 위치로 스폰 거리, 실제 지면과 경사, 화면 밖 옵션, 플레이어까지의 경로, Mass 점유를 검사한다. Mass는 월드 캡슐 겹침을 추가 검사하고 Actor는 기존 생성 충돌 정책을 사용한다.
5. `UMassEnemySubsystem::Spawn`은 표시 자원을 확보한 뒤 엔티티에 배율이 반영된 스탯과 이동·보상 설정을 넣는다. `Active`와 `Grid`에 등록하고 월드와 엔티티 핸들을 반환한다.

### 3.3 추적, 이웃 회피와 공간 검색

- `UEnemyChaseProcessor`가 각 적의 속도를 먼저 0으로 초기화한다. 일반적인 동일 지면에서는 두 반경과 도착 여유를 합한 약 114cm 거리에서 접근을 멈춘다.
- 같은 내비게이션 데이터를 쓰는 적끼리 플레이어 목표 투영을 공유한다. 직선 경로가 열리면 목표를 사용하고, 막히면 실행당 최대 8건의 동기 경로 탐색으로 다음 모서리를 구한다. 다음 갱신까지 경유점을 재사용한다.
- 이미 경계에서 멈춘 개체는 출발점 차단을 재확인한 뒤 안쪽을 임시 경유점으로 삼는다. 보정 중에는 같은 폴리곤과 역방향 이동 검사를 요구한다. 이웃 제한과 월드 충돌을 그대로 적용하며 다음 갱신에 추적 경로를 다시 구한다.
- 한 번에 움직이는 거리는 속도와 시간의 곱, 경유점까지 거리, 반경의 절반 중 최솟값이다. 이웃을 파고드는 성분을 줄인 후 모든 이웃의 제한에 맞춰 이동량을 다시 줄인다. 벽과 충돌하면 벽을 따라 이동할 수 있는지 재검사한다.
- 확정된 변위에서 속도와 방향을 계산하고 `MoveCell`로 셀을 갱신한다. 200cm 크기의 XY 셀에 중심점을 저장하고 조회 범위에는 최대 적 반경을 더한다. 긴 이동이 빈 셀을 과도하게 포함하면 사용 중인 셀을 순회한다. `Visit`은 후보만 추리고 충돌 여부는 각 소비자가 계산한다.

### 3.4 플레이어가 적과 만날 때

`ABaseCharacter`가 `FObjectInitializer`를 전달하고 `AProjectYakuzaCharacter`가 기존 기본 이동 컴포넌트 이름에 `UYakuzaPlayerMovementComponent`를 지정한다. 다른 캐릭터는 원래 이동 컴포넌트를 유지한다.

- 플레이어의 수평 성분이 있는 스윕 이동 중 Pawn 차단이 켜져 있으면 공간 인덱스에서 이동 구간 주변의 살아 있는 적을 찾는다.
- `FPlayerContact::Consider`가 양쪽 캡슐 반경과 중심축 길이를 합쳐 최초 접촉 시각을 계산한다. 현재 설정에서 같은 높이의 정면 접촉 거리는 84cm다. 적의 접근 정지 거리 114cm와 용도가 다르다.
- 각 구간은 최초 접촉까지 기존 엔진 이동을 먼저 실행한다. 벽이나 보스가 더 가까우면 해당 충돌 시각을 전체 이동 기준으로 환산해 엔진에 돌려준다. Mass 접촉 후에는 남은 이동을 접선으로 투영해 다시 검사한다. 한 요청에서 최대 세 구간을 처리한다.
- 이미 겹친 경우에는 더 깊이 들어가는 이동을 제한하고 이탈을 허용한다. 순간이동·비스윕·수직 전용 이동에는 기존 엔진 경로를 사용한다. 적별 물리 컴포넌트나 Hit·Overlap 이벤트를 생성하지 않는다.

### 3.5 화면 표시와 애니메이션

`FEnemySimulationFragment`가 위치와 속도의 원본이다. 표시 방식이 바뀌어도 조준과 충돌은 같은 값을 사용한다.

| 경로 | 처리 |
|---|---|
| MovementProvider 미지정 | 스포너 소유의 충돌 없는 SkeletalMeshComponent를 생성한다. AnimClass가 있으면 적용하고, 움직인 개체의 변환을 갱신한다. |
| MovementProvider 지정 | 월드별 MassVisualizer가 인스턴스를 관리한다. 추적 직후 BeginVisualChanges와 EndVisualChanges 사이에 이전·현재 변환과 애니메이션 입력을 일괄 제출한다. |

기존 Larvae AnimBP는 Pawn 소유자의 속도를 조회했지만 스포너가 소유하는 메시에는 해당 Pawn이 없었다. 현재 레이어 0이 기본 시퀀스를 재생하고 레이어 1의 Blend Space가 실제 평면 속도를 받는다. 0cm/s에서 Idle, 180cm/s에서 Walk를 사용한다. 밀집으로 멈추면 속도도 0이 된다. 이동은 기존 추적 계산이 담당한다.

### 3.6 조준과 발사

1. `FEnemyTarget`은 Actor 약한 참조 또는 월드와 Mass 핸들을 보관한다. `IsSet`은 값이 설정됐는지를 뜻한다. 사용 시 월드, 핸들 유효성, 활성 상태와 체력을 확인한다.
2. `UTargetingComponent::RefreshTarget`은 Pawn 오버랩과 Mass 그리드 후보를 함께 비교한다. 기존 대상이 유효하면 전환 거리 비율을 적용해 불필요한 전환을 줄인다. 사선 확인 옵션이 켜져 있으면 투사체 반경으로 WorldStatic을 검사한다.
3. 대상 변경 이벤트를 받은 캐릭터가 월드 위치를 향해 즉시 회전한다. 기존 BP의 `GetCombatTarget`은 Mass를 조준해도 null일 수 있다. 조준 여부와 방향은 `IsCombatAiming` 및 위치 기반 계산을 사용한다.
4. `GA_BasicFire`는 발사 직전 `GetTargetForShot`으로 위치와 사선을 재확인한다. 유효하지 않으면 한 번 다시 탐색한다. 발사 성공 시에만 기존 `OnProjectileFired`가 호출된다. 플레이어 GAS와 사격 모션 연결은 유지한다.

### 3.7 피격, 사망과 정리

- `UProjectileSubsystem`은 이번 프레임 이동 구간에서 WorldStatic·Pawn 스윕과 Mass의 구 대 캡슐 교차를 비교한다. `EnemySweep::FirstHit`의 0~1은 구간 내 접촉 비율이고 2는 빗나감이다. Mass가 엄격히 앞설 때만 선택하므로 벽과 동률이면 월드가 우선한다.
- 투사체를 목록에서 제거한 뒤 피해를 처리한다. Actor는 대상 ASC로 GameplayEffect를 적용하고 `Data.Damage`에 음수 피해량을 전달한다. Mass는 발사자 ASC와 피해 효과 클래스가 유효할 때 기본탄 수치만 체력에서 차감한다. GameplayEffect의 다른 효과나 상태 이상이 자동으로 적용되지는 않는다.
- 체력이 0이 되면 보상 정보를 보관하고 `Remove`에서 생존 목록과 그리드를 먼저 정리한다. 표시 메시 또는 인스턴스 트랙을 해제하고 Mass 처리 중이면 엔티티 파괴를 지연한다. 마지막 개체도 표시 삭제가 반영되도록 대기 상태를 처리한다.
- 보상이 설정된 경우 오브의 BeginPlay 전에 XP를 지정한다. 플레이어가 즉시 획득하더라도 이미 제거된 적에 대해 보상을 중복 처리하지 않는다. 오브 생성 실패 시 경고를 기록한다.
- 전투 중지만으로 생존 적을 일괄 삭제하지 않는다. 스포너 EndPlay 또는 월드 서브시스템 종료 시 `Clear`로 남은 적을 보상 없이 정리한다. 현재 정리 범위는 월드 전체이므로 여러 독립 스포너를 한 월드에 둘 때는 소유권 분리가 필요하다.

## 4. 변경 파일과 애셋

### Git 소스 및 설정

프로젝트 루트의 `ProjectYakuza.uproject`에서 내장 MassGameplay를 활성화했다. 아래 25개 파일은 `Source/ProjectYakuza/` 기준이다. 목록은 커밋과 미커밋 변경을 합친 현재 작업본이다.

| 파일 | 책임과 변경 |
|---|---|
| `ProjectYakuza.Build.cs` | 공개 핸들에 MassCore, 내부 실행 및 표현에 MassEntity와 MassRepresentation 의존성 추가 |
| `Public/Combat/Wave/StageWaveData.h`, `Private/Combat/Wave/StageWaveData.cpp` | Mass 정의, 생성 방식 선택, 애니메이션과 보상 설정 검증 |
| `Private/Combat/Wave/CombatManager.cpp` | 일반 적 통합 생성 요청과 틱 그룹 조정 |
| `Public/Combat/Enemy/EnemySpawner.h`, `Private/Combat/Enemy/EnemySpawner.cpp` | 통합 생성 결과, 스폰 위치 검사와 생존 집계 |
| `Public/Combat/Enemy/EnemyTarget.h` | Actor와 Mass 공통 대상 식별 |
| `Private/Combat/Enemy/MassEnemySubsystem.h`, `Private/Combat/Enemy/MassEnemySubsystem.cpp` | 프래그먼트, 생성과 제거, 그리드, 피격, 보상, 프로세서 실행 및 계측 |
| `Private/Combat/Enemy/EnemyChaseProcessor.cpp`, `Private/Combat/Enemy/EnemyNavigation.h` | 추적, 회피, 벽 검사, 스폰 및 이동 경계 복구 |
| `Private/Combat/Enemy/EnemyAnimationProcessor.cpp` | 인스턴스 변환 및 속도 기반 재생 |
| `Private/Combat/Enemy/EnemySweep.h` | 투사체와 플레이어가 공유하는 연속 교차 계산 |
| `Public/Character/BaseCharacter.h`, `Private/Character/BaseCharacter.cpp` | 기본 컴포넌트 교체를 위한 초기화 인자 전달 |
| `Public/Character/ProjectYakuzaCharacter.h`, `Private/Character/ProjectYakuzaCharacter.cpp` | 플레이어 이동 컴포넌트 및 위치 기반 전투 조준 |
| `Private/Character/YakuzaPlayerMovementComponent.h`, `Private/Character/YakuzaPlayerMovementComponent.cpp` | Mass 적 접촉 차단과 미끄러짐 |
| `Public/Combat/Targeting/TargetingComponent.h`, `Private/Combat/Targeting/TargetingComponent.cpp` | 두 대상 유형의 공통 탐색, 사선과 재검증 |
| `Private/AbilitySystem/Abilities/GA_BasicFire.cpp` | 발사 시 목표 위치 조회 |
| `Private/Combat/Projectile/ProjectileSubsystem.cpp` | 월드와 Mass 첫 충돌 비교와 피해 분기 |
| `Public/Growth/XPOrb.h` | 서브시스템이 생성 전에 보상량을 지정할 수 있게 접근 허용 |
| `Private/Tests/Combat/MassEnemyTests.cpp` | 교차 계산, 설정 오류, 플레이어 이동 접촉 회귀 검사 |

### UVCS cs38

| 실제 경로 | 변경 |
|---|---|
| `Content/Game/Characters/BP_WraithCharacter.uasset` | 기존 성장 컴포넌트와 성장 데이터 연결 |
| `Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset` | 일반 적 Mass 설정, 2·3웨이브 이동 제공자 연결 |
| `Content/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.uasset` | LOD0 Optimize for Instancing 활성화 |
| `Content/Game/Enemies/Megaspikan/MegaspikanLarvae/Materials/M_MegaspikanLarvae.uasset` | Used with Instanced Skinned Mesh 활성화 |
| `Content/Game/Enemies/Gameplay/Enemies/Animation/ASTP_MegaspikanLarvae.uasset` | 신규 시퀀스 변환 제공자 |
| `Content/Game/Enemies/Gameplay/Enemies/Animation/BS_MegaspikanLarvae_Movement.uasset` | 신규 속도 기반 1D Blend Space |

UE 패키지 경로는 위 경로의 `Content/`를 `/Game/`으로 바꾸고 확장자를 제외한다. TestLevel 맵과 개인 작업본 BS_Wraith_CombatMovement는 cs38의 변경 대상에 포함되지 않았다.

## 5. 검증 결과와 재현 절차

### 이번 주석·문서 작업

- 수정 전후 소스 25개를 파일별로 비교했다. 한국어 주석 53곳을 23개 파일에 추가하거나 다듬었다. 주석 외 코드와 기존 작업을 유지했다. `git diff --check` 및 문서의 소스·애셋·링크 경로를 검사했다.
- MCP로 현재 웨이브의 시간, 생존 상한, 스탯, 배율, 제공자와 보상을 확인했다. Git 공통 조상과 원격 main, UVCS cs37~38 실제 변경 목록을 대조했다.
- 실행 코드 변경이 없어 이번에는 재빌드와 PIE를 반복하지 않았다. 아래 수치는 각 구현 단계에서 기록한 결과다.

### 구현 단계별 검증

| 검사 | 재현 조건과 관측 결과 |
|---|---|
| 빌드·자동 검사 | 경계 수정 후 Win64 Development Editor 빌드와 BP_EnemySpawner·BP_CombatManager 컴파일 성공. Wave.DataAndBudget, Wave.MassEnemy, Wave.PlayerMassContact, Growth.Augment.InsufficientPool, Growth.Augment.UniqueCandidates 5건 통과 |
| 혼합 생성 | 임시 보스 이벤트 1개와 상한 1,000 조건에서 Mass 999개, Actor 적과 AIController 각 1개. 보스 사망 뒤 일반 적 999개 유지 |
| 전투·성장 | Wraith로 50 XP 오브 두 개 획득. 레벨 1의 50/100에서 레벨 2의 0/150, 선택권 1로 변경 |
| 표시 | TestLevel에서 자동 공격을 중지한 시험은 90.05초에 완료됐다. 큐브 20개와 Larvae 인스턴스 80개가 함께 표시됐다. 재질과 트랙 속도 및 재생 위치 변경 확인 |
| 플레이어 이동 | 반경 42cm씩인 두 캡슐로 정면 접근 시 84cm에서 정지했다. 비스듬한 이동과 후퇴가 가능했고 적 사망 후 같은 위치를 통과했다. |
| 경계 | 임시 반경 2,400~2,750cm, 큐브 200마리, 자동 공격 중지. 첫 관측부터 약 9초 시점까지 1cm 미만 이동한 적이 수정 전 17마리, 수정 후 두 차례 모두 0마리였다. 무작위 위치를 사용했다. |

### 성능 수치 해석

Ryzen 5 5600X와 RTX 3060 Ti를 사용한 에디터 PIE 표본이다. 수치는 평균 프레임 시간이며 측정 단계와 화면 조건이 다르다.

| 조건 | 프레임 시간 | 측정 범위 |
|---|---:|---|
| 초기 Actor 1,000 | 50.19ms | 일반 적 전환 비교용 큐브 |
| 초기 Mass 1,000 | 20.94ms | 큐브, 카메라 조건 차이 있음 |
| Mass 999와 Actor 보스 1 | 19.69ms | 초기 혼합 시험 |
| Larvae 인스턴스 1,000 | 14.22ms | 자동 공격 끔, 36프레임 |
| Larvae 인스턴스 1,000 | 13.76ms | 자동 공격 켬, 36프레임 |
| Larvae 1,000에 둘러싸인 플레이어 | 12.38ms | 충돌 추가 후 이동 입력, 60프레임 |

전체 프레임 시간을 특정 기능의 비용으로 해석할 수 없다. 전환율이나 지속 60FPS를 보장할 수 없으며, 실제 비교에는 같은 카메라와 가시 개체 수, 빌드와 측정 길이가 필요하다. CSV의 EnemyMass/Chase와 EnemyMass/Presentation은 각각 추적과 표시 구간만 측정한다.

### 남은 확인 사항

- 외곽 스폰 예방은 검증했다. 이미 경계에 고정된 엔티티를 직접 주입한 복구, 협로·다층 지형 및 벽과 보스의 동시 접촉은 별도 확인이 필요하다.
- 플레이어 충돌은 이동 컴포넌트와 일반 이동 입력으로 확인했다. 실제 우클릭 장시간 경로 추종과 포위 중 경로 재요청은 미검증이다.
- 이전 시험 중 NavMesh 구축이 끝나기 전에 PIE를 시작하면 스폰과 보스 이벤트가 실패했다. 재현 시 NavMesh 구축 완료를 먼저 확인한다.
- 이 조합의 Cook·Shipping, 장시간 부하, 실제 패키지의 인스턴스 재질과 일반 Actor 공유 메시 회귀는 미검증이다.

## 6. 통합과 복구

1. **병합 검토** — 최신 main은 `ProjectYakuza.Build.cs`의 같은 Private 의존성 줄에 `SlateCore`를 추가했다. 통합 시 `SlateCore`, `MassEntity`, `MassRepresentation`을 모두 보존한다. 이번 작업에서는 main 병합을 실행하지 않았다.
2. **적용** — 플레이어 이동 컴포넌트 두 파일과 EnemyNavigation.h를 포함한 로컬 후속 수정을 누락하지 않는다. 기능 소스와 플러그인 설정으로 Editor를 빌드한 뒤 cs38 콘텐츠와 함께 TestLevel을 연다. 이전 main 단독으로 새 웨이브 필드를 저장하지 않는다.
3. **확인** — BP 기본값과 웨이브 참조, 조준·피격·오브, 충돌·경계 시험을 통합본에서 다시 확인한다. 공용 모듈과 BP 변경에 대해 독립 검토 2명이 필요하다. 이번 작업은 검토 승인, 커밋, 푸시, 체크인, 병합을 수행하지 않았다.
4. **복구** — 일반 적만 Actor로 되돌릴 때는 예약 후 해당 항목의 Use Mass를 끄고 보존된 EnemyClass와 상한을 확인한다. 전체 전환 취소 시 기존 작업을 보존하고 전환 이전 Git 소스와 cs37 호환 애셋을 함께 복구해 재빌드한다. 이번 주석만 취소할 때는 로컬 충돌·경계 변경을 유지하고 주석 차이만 되돌린다.

### 단계별 근거

- [Mass 전환과 초기 성능](2026-12-28_mass-enemy-refactor_codex.md)
- [Larvae 애니메이션 원인](2026-12-29_mass-larvae-animation-analysis_codex.md) · [인스턴스 애니메이션 적용](2026-12-29_mass-larvae-animation_codex.md)
- [플레이어 충돌 원인](2026-12-29_mass-player-collision-analysis_codex.md) · [플레이어 이동 충돌 구현](2026-12-29_mass-player-collision_codex.md)
- [외곽 정지 재현](2026-12-29_mass-edge-stall_codex.md) · [NavMesh 경계 보정](2026-12-29_mass-edge-recovery_codex.md)
