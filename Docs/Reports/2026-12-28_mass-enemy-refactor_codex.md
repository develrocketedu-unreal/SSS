# 일반 적 Mass Entity 전환

- mass-enemy-refactor / Codex / 2026-12-28 / 로컬 작업. 완료 기준은 기존 웨이브의 일반 적 생성, 추적, 조준, 피격, 사망, XP를 Mass로 처리하면서 보스와 플레이어 GAS 및 1,000마리 상한을 유지하는 것이다.
- Gameplay, Presentation, Shared, TA. AGENTS.md, README, 사용자 제공 SSS_Mass_Entity_Refactoring_Codex_Spec.md 개정본, [웨이브](2026-12-28_wave-system_codex.md), [스포너](2026-12-28_combat-manager-bp_codex.md), [배율](2026-12-28_enemy-stat-scaling_codex.md), [획득](2026-12-28_instant-target-facing_codex.md), [즉시 회전](2026-12-28_direct-combat-facing_codex.md)을 대조했다. 별도 성장·사격 보고서가 없어 현재 BP와 코드를 확인했다. 게시 이슈·PR 없음.
- UE 5.9.0-61469031 Win64 Development Editor. 처음에는 에디터 종료로 MCP 조회 실패, 사용자 실행 후 ProjectYakuza TestLevel 및 미저장 없음 확인. 이후 정상 빌드와 재시작 후 재연결. Rider 연동의 프로젝트 모듈 조회 명령 미지원으로 Git, 로컬 소스 및 UBT를 사용했다. [Mass 개요](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-mass-entity-in-unreal-engine), [내비게이션](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/NavigationSystem/UNavigationSystemV1) 및 설치 헤더 기준이다.
- 최초 feature/lobby-profile-load b8643956에서 조사 중 main으로 전환됨. 깨끗한 main 확인 후 승인된 feature/mass-enemy 생성. HEAD 및 origin/main 0958971ae0e1cd2d1a8aab6ded72493148ba4cb0 + 로컬 변경. ProjectYakuza/ProjectYakuza@sms1599@unity /main cs37 기준.

## 변경 내용

- Source/ProjectYakuza 기준 ProjectYakuza.Build.cs에 MassCore 공개, MassEntity 내부 의존성 추가. .uproject, Config 및 별도 플러그인 변경 없음.
- Combat/Wave/StageWaveData.h·cpp의 FEnemySpawnEntry에 bUseMass와 인라인 MassEnemy 정의 추가. 켜면 Mass만 생성하고 설정 오류 시 실패한다. 끄면 보존된 EnemyClass를 사용한다. CombatManager.cpp의 일반 적 요청만 통합하고 Combat/Enemy/EnemySpawner.h·cpp의 위치·경로 검사와 상한을 공유한다. 보스는 기존 Actor이며 배율 1이다.
- Combat/Enemy/MassEnemySubsystem.h·cpp 및 EnemyChaseProcessor.cpp에서 월드의 MassEntityManager와 Query, Processor를 게임 스레드에서 동기 실행한다. 하나의 전용 Fragment에 위치·속도·경로·스탯과 보상 정보를 둔다. 내비게이션 직선 검사, 우회 경로 탐색 예산, 200cm 격자, 인접 캡슐 제약과 월드 스윕을 쓴다. 표현은 스포너가 소유하는 충돌 없는 SkeletalMeshComponent다. 별도 적 Actor·ASC·AI·CharacterMovement를 만들지 않는다.
- Combat/Enemy/EnemyTarget.h, Combat/Targeting/TargetingComponent.h·cpp, Character/ProjectYakuzaCharacter.cpp, AbilitySystem/Abilities/GA_BasicFire.cpp에서 월드 및 직렬 번호를 포함한 핸들과 위치로 발사·회전을 통합했다. 기존 Actor 조회는 Mass에서 null이다. IsCombatAiming과 조준 오프셋은 양쪽을 사용한다. 실제 발사 후 BI_WeaponFire 메시지와 ABP_Wraith의 몽타주 경로를 유지한다.
- Combat/Enemy/EnemySweep.h 및 Combat/Projectile/ProjectileSubsystem.cpp에서 구의 이동 구간과 수직 캡슐 교차를 월드 충돌 시각과 비교한다. 동률은 월드 우선이다. GE_ProjectileDamage의 Instant Health AddBase, Data.Damage 음수 적용을 확인했다. Mass는 해당 기본 피해만 적용한다. Growth/XPOrb.h는 서브시스템이 생성 전 XPAmount를 설정할 수 있게 했다. 사망 시 먼저 제거하고 BP_XPOrb를 한 번 생성한다. 월드 정리에는 보상이 없다.
- 웨이브 설정은 Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset이다. 현 UVCS 작업공간 체크아웃 성공, 별도 서버 독점 잠금 목록에는 표시되지 않았다. 기존 private BS_Wraith_CombatMovement는 건드리지 않았다. 1웨이브는 BP_TestEnemy의 SkeletalCube와 무보상, 2·3웨이브는 BP_GrowthEnemy의 Larvae 메시·AnimBP 및 XP 50을 옮겼다. 기본 체력 100, 공격력 10, 속도 180cm/s, 캡슐 42/96cm, 도착 여유 30cm다. 기존 시간, 가중치, 배율, 클래스 및 보스 목록을 유지했다.

- 추가 승인 후 Content/Game/Characters/BP_WraithCharacter.uasset도 체크아웃했다. 기존 TestLevel 플레이어에 GrowthComponent가 없어 XP를 받을 수 없었다. 기존 컴포넌트 하나에 DT_Level, DT_Augment, CT_AugmentRate를 지정해 저장했다. 성장 로직과 UI는 변경하지 않았다. 두 저장 파일 모두 체크인하지 않았다.

## 검증

- Win64 Development Editor 일반 빌드 통과. 공간 조회 정리 시 Overlaps 누락으로 LNK2019가 발생해 복원 후 재빌드했다. Private/Tests/Combat/MassEnemyTests.cpp에 고속 횡단·상단·내부·접선·빗나감·설정 유효성 검사를 추가했다. ProjectYakuza.Wave.DataAndBudget, Wave.MassEnemy, Growth.Augment.InsufficientPool, Growth.Augment.UniqueCandidates 모두 성공했다.
- BP_EnemySpawner, BP_CombatManager, BP_WraithCharacter, ABP_Wraith, BP_TestEnemy, BP_GrowthEnemy, GA_BasicFire_Player, BP_XPOrb, ABP_MegaspikanLarvae 컴파일을 요청했고 해당 경로에 오류가 없었다. 성장 조사 중 별도로 로드한 BP_GrowthCharacter는 기존 TrySelectAugment, TryGetOffers 누락으로 컴파일 실패했다. BP 변경 전에도 같은 오류가 있었다. 해당 테스트 BP 및 BP_GrowthTest는 승인 후 미저장본을 다시 불러왔고 저장하지 않았다. 테스트 BP를 로드하지 않은 새 세션에서 실제 플레이어를 검증했다.
- Actor 측정 준비 중 2웨이브 진행 시 임시 배열을 한 항목으로 바꿔 인덱스 오류로 에디터가 종료됐다. 저장된 데이터 변경은 없었다. 이후 1웨이브에서만 3개 항목을 유지한 임시 데이터로 검사했다. 테스트용 설정은 모두 PIE 월드에 한정했다.
- 단독 PIE에서 처음 10초 간격 3웨이브, 일반 적 기본 체력 10, 보스 9초와 30초로 단축했다. 일반 적과 Actor 보스를 동시에 관측했다. BP_TestEnemy 보스는 기존 GAS 20씩 감소하고 둘 다 사망해 34.36초에 Completed에 진입했다. StopCombat에서 79.74초로 고정된 뒤에도 기존 적이 남아 1,000→997마리로 처치됐다. 일시정지 0.8초간 82.719초와 생존 1,000 유지. Mass 조준 시 Actor 반환 null, 실제 Fire_A_Slow_Montage와 Yaw 오차 약 0°를 확인했다.
- 성장 컴포넌트 추가 후 Wraith로 재검사했다. XP 50 오브 두 개를 위치 이동으로 획득해 1레벨 50/100 → 2레벨 0/150, 선택권 1을 확인했다. GrowthCharacter 시험용 클래스나 UI에 의존하지 않는다.
- 첫 밀집 시험에서 근접한 이웃의 방향을 순차 보정할 때 앞선 제약을 깨는 현상이 있었다. 모든 이웃에 대해 최종 보폭을 제한해 다시 측정한 Mass 1,000마리의 최소 중심 간격은 84cm였다. 수평 거리 기준이며 그 순간에 한정한다.
- TestLevel로부터 만든 미저장 임시 사본에 X=500, Y=0, 크기 100×500×300cm 벽을 배치했다. NavMesh 직선 검사는 X=399에서 차단됐다. 첫 검사에서 일부가 모서리 (439,291)에 멈춰 경로 꼭짓점 바깥 여유와 충돌 후 측면 이동 재검사를 추가했다. 재빌드 후 동일 조건에서 한 적이 (-1382,153) → (445,312) → (536,320) → (821,137)로 우회했다. 사본은 저장하지 않고 원본 맵으로 복귀했다. 원본 재로드 직후 NavMesh 빌드 도중 시작한 PIE는 0마리, 18.10초 보스 타임아웃으로 실패했다. 빌드 로그 77.40초 확인 후 재진입했다.

### PIE 성능

TestLevel, 동일 PC, UE 5.9 Development Editor, 1웨이브 SkeletalCube, 임시 1200초, 초당 30, 반경 1500~3000cm, 단계별 상한을 적용했다. Saved/Profiling/CSV의 시각별 32프레임 평균이다. 시간 단위는 ms, PhysicalUsed는 프로세스 MB다. 이동 열은 Actor의 CharacterMovement 또는 Mass의 Chase다. 표현 열은 Mass의 메시 Transform 동기화만 측정하고 애니메이션·렌더링 전체를 포함하지 않는다.

|경로 및 생존 수|시각|Frame|Game|GPU|이동|표현|PhysicalUsed|
|---|---|---:|---:|---:|---:|---:|---:|
|Actor 100|203451|12.88|12.78|4.46|1.67|해당 없음|4649|
|Actor 500|203511|29.78|29.57|8.48|11.67|해당 없음|4710|
|Actor 1000|203535|50.19|50.24|10.20|26.71|해당 없음|4765|
|Actor 1000 공격|203540|53.68|53.73|15.63|29.22|해당 없음|4770|
|Mass 100|204658|10.84|10.72|4.33|0.28|0.10|4863|
|Mass 500|204714|14.58|14.50|5.25|0.91|0.25|4879|
|Mass 1000|204735|20.94|20.92|6.44|2.13|0.48|4903|
|Mass 1000 공격|204741|20.11|20.10|6.46|2.72|0.95|4902|
|최종 혼합 101|210049|11.48|11.48|4.49|0.22|0.09|4737|
|최종 혼합 501|210108|16.00|15.99|5.38|0.89|0.23|4784|
|최종 혼합 1000|210132|19.69|19.67|6.28|1.48|0.22|4828|
|보스 사망 후 999 공격|210220|19.93|19.95|6.34|1.68|0.15|4859|

- Actor 단독은 1,000마리에서 AIController 1,000개, Mass 단독은 적 Actor와 AIController 모두 0개였다. Mass 단독은 밀집 보정 후 모서리 보정과 플레이어 BP 변경 전 표본이며 플레이어 이동이 관측돼 카메라 차이가 있다. 최종 빌드 혼합 시험은 일반 적 상한 100·500·1000에 보스 1개를 예약했다. 11.07초 총 101 → 30.09초 501 → 53.21초 1,000마리였다. 이때 Mass 메시 999개, 최소 간격 84cm, Actor 적과 AIController 각 1개였다. 공격 재개 후 101.39초에 보스는 사망했고 고정 예약 슬롯을 제외한 일반 적 999마리가 남았다.
- 16.67ms 목표에는 미달했다. Game 시간이 Frame과 비슷하고 GPU보다 길었다. 최종 1,000마리에서 CSV Animation 2.73ms도 관측했다. 전용 타이머는 이동과 메시 갱신만 포함한다. 테스트용 큐브와 에디터 조건이므로 전체 렌더링 성능, 애니메이션이 있는 Larvae 1,000마리 또는 패키지 성능을 보장하지 않는다. 표본은 단계별 도달 직후이며 증가 구간만의 평균과 시도별 실패율은 미측정이다.
- 최종 TestLevel에서 NavMesh 밖 80000~90000cm로 생성 반경을 옮긴 뒤 기존 탄환 포함 생존 6→5, 반경 1000~1800 복귀 후 8로 재개했다. 6배속에서 15.73초 12, 33.75초 37, 51.89초 50, 70.04초 100, 90.02초 Completed 99마리였다. 종료 후 자동 공격을 끄고 PIE 스포너를 강제 제거했을 때 생존 96→0, 오브 7→7, 조준 해제를 확인했다.
- 별도 실행에서 GE_TestDamage 네 번으로 Player defeated 및 조준 해제, GE_TestAttackSpeed로 사격 몽타주 1.8→4.5배 전환을 확인했다. 재실행 후 세 웨이브 Mass 선택과 플레이어 성장 테이블 3개를 재조회했다. 최종 자동화 4개 재통과, git diff --check 통과, Git 추적 Content 0개다.
- 미검증 항목은 별도 협로 군집, 이동 중 벽·보스·일반 적의 동일 선상 충돌 순서 강제 재현, 핸들 재사용 직접 주입, 스탯 배율의 런타임 Fragment 원시값, 다종 가중치 장시간 분포, 기절 및 우클릭 입력 정밀 회귀, Cook·Shipping·패키지다. 이번 테스트는 Editor와 단독 PIE 위주다. 기존 성장 테스트 BP의 누락 함수는 현재 main과 cs37의 별도 통합 문제로 남는다.

## 인계 및 후속 작업

- 로컬 구현 및 위 조건의 검증 완료. 공용 전투·BP 고위험 변경이므로 독립 리뷰 2인과 호환 리비전 확정이 필요하다. 커밋·push·PR·병합·UVCS 체크인 및 예약 해제는 미실시다.
- 소스 적용 → Editor 일반 빌드 → cs37 기반의 두 변경 에셋 함께 적용 → TestLevel의 NavMesh 빌드 완료 확인 → 자동화 및 PIE 순서다. 스포너와 매니저는 월드당 하나로 유지한다. 새 적 종류는 웨이브 항목에 설정하며 BP 기본값 변경 시 인라인 정의도 동기화한다. 애니메이션 최적화와 상태효과는 범위 밖이다.
- Actor 복구는 각 일반 적 항목의 Use Mass를 끄고 보존된 EnemyClass로 재검증한다. 전체 복구는 미반영 원본 보존 후 두 변경 에셋의 cs37 호환본과 Git 기준을 함께 되돌려 재빌드한다. 타인의 private 파일과 기존 테스트 BP를 덮어쓰지 않는다.
