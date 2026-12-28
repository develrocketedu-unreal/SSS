# 웨이브별 적 체력과 공격력
- enemy-stat-scaling / Codex / 2026-12-28 / 로컬 구현 및 검증 완료. 새 일반 적의 두 속성을 전투 시간으로 보간하고 생존 적의 속성은 유지한다.
- Gameplay·Shared / AGENTS.md, SSS_Wave_System_Codex_Implementation.md, [분석](2026-12-28_enemy-stat-scaling-analysis_codex.md), [스포너 변경](2026-12-28_combat-manager-bp_codex.md). 별도 PR 없음.
- UE 5.9 ProjectYakuza MCP에서 TestLevel 확인. 승인 후 정상 종료, 일반 빌드, 재실행 및 재연결.
- Git feature/wave-system HEAD 81aa6383a1507547633d9a375d57e6410716023c, origin/main e4fdb76a038630f04286372343ddf3414a08adbd. 기존 미커밋 스포너 변경 위에 구현. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs31 및 기존 BP·맵·데이터 로컬 변경 기준.

## 변경 내용
- Source/ProjectYakuza의 Combat/Wave/EnemyStatScaling.h와 StageWaveData에 FWaveDefinition.StatScaling 추가. HealthMultiplier는 양수, AttackPowerMultiplier는 0 이상인 유한값이며 기본은 1이다. CombatManager가 일반 적 배치마다 현재와 다음 웨이브 시작 배율을 선형 보간한다. 마지막은 고정, 보스는 1배다.
- EnemySpawner의 CustomPreSpawnInitialization에서 생성할 적에 배율 전달. EnemyCharacter가 권한 측 BeginPlay에서 시작 능력과 BP 초기화 전 ASC 최대 체력, 체력, 공격력을 설정한다. 체력 1배는 원본 유지. BaseAttackPower는 적 BP 클래스 기본값에서 편집하며 초기값은 10으로 선택했다. 공용 BaseAttributeSet의 AttackPower는 기본 0, 음수 제한 및 복제 처리. 기존 플레이어 발사 피해는 유지했다.
- Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset은 기존 작업공간 체크아웃을 유지했다. 별도 독점 잠금 소유자 미확인. 기존 적 구성과 스폰 설정을 보존하고 0/30/60초에 체력 1/1.5/2.5배와 공격력 1/1.2/1.5배를 저장했다. 다른 바이너리는 이번 작업에서 저장하지 않았다.

## 검증
- UE Win64 Development Editor 빌드, git diff --check 및 ProjectYakuza.Wave.DataAndBudget 성공. WaveSystemTests.cpp에서 기본값·경계·중간값·마지막 유지·잘못된 배율을 검증했다. BP_EnemySpawner, BP_CombatManager, BP_TestEnemy, BP_GrowthEnemy 컴파일 진단 없음.
- PIE에서 자동 공격을 끄고 시간 배율 5로 진행했다. 약 15.93초 관측한 적의 체력/공격력 125.18/11.01, 34.87초 166.05/12.48, 67.92초 250/15. 90.04초 Completed 시 초반 개체가 105.04/10.20을 유지했다. 자동 공격 재개 후 20 단위 피해 및 사망 확인. PIE 종료 후 미저장 패키지 없음.
- 적 공격 실행 경로가 없어 플레이어에게 가하는 피해는 미검증이다. 보스·1000마리 성능 및 Cook·패키지 재검증은 이번 일반 적 스탯 확인 범위에서 제외했다.

## 인계 및 후속 작업
- 추후 적 공격 구현에서 ASC의 AttackPower를 읽는다. 기존 스포너 변경과 새 소스 적용 → 에디터 빌드 → 호환 BP·맵·데이터 수신 → PIE 순서. 배율만 비활성화하려면 전부 1로 복원한다. 전체 복구 시 이번 코드와 스탯 필드만 되돌리고 기존 적 구성과 미커밋 스포너 변경은 보존한다.
- 공용 GAS 변경으로 독립 검토 2인 필요. Git 커밋·UVCS 체크인·병합 미반영.
