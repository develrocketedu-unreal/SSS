# 1,000마리 웨이브 전투
- wave-system / Codex / 2026-12-28 / 로컬 구현 및 통합 검사. 목표는 단일 전투에서 보스 포함 동시 생존 최대 1,000마리, 데이터 기반 진행과 사망 판정이다.
- Gameplay·Shared / AGENTS.md, README, SSS_Wave_System_Codex_Implementation.md. 연결된 이슈·PR 없음.
- UE 5.9.0-61469031 Win64. 로컬 Unreal MCP로 ProjectYakuza와 TestLevel 확인, 승인 후 정상 종료 및 재실행, MCP 재연결. 레벨·Python·BP·PIE 도구 사용.
- Git feature/wave-system HEAD 및 origin/main 기준 caaf618390b0f33d91036bd14aae765b53c52882 + 미커밋 변경. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs28 + 신규 로컬 파일. 게시 changeset 없음.

## 변경 내용
- Source/ProjectYakuza의 Public·Private/Combat/Enemy/EnemySpawner.h·cpp에서 독립 타이머와 Director 요청이 같은 위치 검사와 생성 경로를 사용한다. 기본 독립 상한 10 유지. Director가 제어권을 가지면 타이머를 끄고 종료 후 자동 재개하지 않는다. 재진입을 차단하며 약한 참조를 배치별로 정리한다.
- Combat/Wave/StageWaveData.h·cpp의 StageDuration과 Waves는 초 단위다. 0초부터 오름차순으로 WaveName, StartTime, SpawnRate(마리/초), MaxAliveEnemies, EnemyEntries(EnemyClass, SpawnWeight)를 입력한다. BossEvents에는 SpawnTime, BossClass, bIsFinalBoss를 지정한다. 최종 보스 시각은 종료 시각과 같다.
- Combat/Wave/CombatDirector.h·cpp와 Private/Combat/Wave/WaveSpawnBudget.h는 게임 시간과 상태를 관리한다. 맵당 Director와 Spawner 각 1개, 직접 배치 적 없음, 실행 1회. 외부에서 별도로 생성한 적은 집계 대상 밖이다. 스테이지 전체 보스 수만큼 슬롯을 고정 예약한다. 0.1초 간격에 최대 3회 요청, 예산 6, 실패 시 미차감, 상한과 웨이브 전환 시 초기화. 준비와 보스 재시도 제한은 각각 10초다.
- BP에서 StartCombat/StopCombat, GetElapsedCombatTime/GetCurrentWaveNumber(시작 전 0)/GetCurrentWaveName/GetCombatState/GetAliveEnemyCount/GetFailureReason, OnWaveChanged/OnCombatStateChanged 사용. Waiting→Running→선택적 BossBattle→Completed. 준비 실패, 플레이어 사망·유실, 보스 유실·시간 초과 시 Failed, 외부 중단 시 Stopped. 다음 판정에서 플레이어 패배가 최종 보스 처치보다 우선한다.
- Character/EnemyCharacter.h·cpp의 권한 측 OnEnemyDeath() native 이벤트가 기존 BP OnDeath보다 먼저 사망을 알린다. GAS·태그·Config 변경 없음. 보스는 기존 적 클래스를 사용한 이벤트 검사다.
- Content/Game/Developers/Yasasayi/L_WaveTest.umap은 TestLevel에서 별도 저장했다. BP_EnemySpawner 자동 시작 끔, 반경 1000~1800cm, 시도 20, 화면 외 제한 해제. Director 자동 시작, EnemySpawner 지정, StageData에 Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset 지정. BP_TestEnemy, 90초, 보스 없음, 0/30/60초에 초당 1/5/15마리와 상한 20/50/100. 기존 공유 맵은 독립 모드 유지.
- 두 신규 경로에 기존 잠금 충돌 없음. 신규 파일의 독점 잠금 소유자는 미확인. 기존 BS_Wraith_CombatMovement.uasset 및 BP_TestEnemy.uasset.private.0은 작업 범위에서 제외.

## 검증
- MSVC 14.44, UE 5.9 ProjectYakuzaEditor Win64 Development 일반 빌드 성공. 테스트 코드 QuietNaN 컴파일 실패는 표준 numeric_limits 적용으로 해결. 기존 Fab 플러그인 의존성 경고. Private/Tests/Combat/WaveSystemTests.cpp의 ProjectYakuza.Wave.DataAndBudget 성공(무효 데이터, 가중치 경계, 상한, 보스 예약, 예산). BP_EnemySpawner·BP_TestEnemy 컴파일 진단 없음.
- PIE 22.164초에서 1초간 Pause 전후 14마리와 시간 동일. 30.74초 2웨이브 21마리, 45.74초 50마리, 61.07초 3웨이브 59마리. 이후 시간 배율 3으로 89.15초 100마리, 90.02초 Completed. 별도 보스 전용 PIE에서 45/90초 이벤트와 자동 공격, 최종 체력 0·사망 후 94.53초 Completed 확인(시간 가속).
- 보스 전용 5초 시나리오에서 1마리 BossBattle 중 Destroy는 Boss lost without confirmed death로 Failed. 스폰 반경을 NavMesh 밖으로 설정하면 15.07초에 BossEvents[0] spawn timeout으로 Failed. 독립 TestLevel은 재로드 직후 첫 PIE에서 0마리였다. 당시 Recast 빌드에 16.06초 소요된 로그가 있으며 완료 후 재진입 시 Director 없이 2→6→10마리 확인. PIE 종료, TestLevel 복귀, 테스트 데이터 90초·3개 웨이브·보스 0개 재확인. git diff --check 통과.
- 스트레스 PIE는 임시 1200초 단일 웨이브, 초당 30, 최대 1000, 자동 공격 중단, 반경 1500~3000cm. 96/228/504/759/894마리 관측 후 103.59초 및 106.59초에 1000마리. EnemyCharacter와 AIController 각각 1000개. 공격 재개 후 사망 로그와 119.18초 생존 1000 확인. 5초 미들보스 1개를 추가한 별도 실행도 46.70초 총 1000마리. 동일 BP여서 보스 개체를 따로 식별하지 않았다.
- Saved/Profiling/CSV의 18프레임 표본 평균(ms). 백그라운드 구간은 FrameTime 약 333ms로 제한돼 일반 FPS 비교에서 제외했다. 1000마리에서 MCP 비동기 관측 중 활성 프레임 기준 약 18~20FPS이며 60FPS 목표 미달. RenderThreadTime 0은 측정 불가로 간주한다.

| CSV 시각 | 조건 | Frame | Game | GPU | CharacterMovement | Animation | PhysicalUsed MB |
|---|---|---:|---:|---:|---:|---:|---:|
|09:54:37|228부터 증가|333.33|26.10|42.29|9.06|0.80|4884|
|09:55:07|504부터 증가|333.33|36.02|44.70|15.44|1.43|4904|
|09:55:31|759부터 증가|333.33|46.62|30.42|22.62|2.01|4940|
|09:55:57|1000|55.39|55.59|13.59|32.63|2.67|4963|
|09:56:09|1000 공격 재개|49.66|49.81|13.72|27.92|2.57|4966|

## 인계 및 후속 작업
- 소스 적용 → 일반 빌드 → 두 신규 UVCS 파일 함께 수신 → NavMesh 준비 후 L_WaveTest PIE. 정식 스테이지 밸런스는 미정이다. UVCS 종료 시 원격 head는 cs29(성장 및 로비 데이터), 작업본은 cs28 유지. cs29와의 통합은 미검증. Git 커밋·PR·병합 및 UVCS check-in 미반영. 공용 전투·사망 계약 고위험 변경으로 독립 검토 2인 필요.
- 롤백 시 신규 맵·데이터를 제외하고 호환되는 위 Git 기준 및 cs28 조합으로 복구 후 재빌드한다. 타인 pending은 보존한다.
- 후속 검증은 동일 포커스 조건에서 단계별 고정 상한과 실패율, NavMesh·AI·이동 비용을 Insights로 분리하는 것부터 시작한다. 이번에는 단일 증가 시나리오로 측정했다. 서로 다른 BP 가중치, 플레이어 사망·유실, 중복 구성, StopCombat, 우클릭·AttackSpeed·XP·성장 전체 회귀는 이번 PIE에서 분리 검증하지 않았다. Cook/Shipping·패키지 성능과 독립 리뷰는 미실시다.
