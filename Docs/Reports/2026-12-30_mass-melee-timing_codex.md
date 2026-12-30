# 적별 Mass 데이터 분리와 근접 공격 동기화

- mass-melee-timing / Codex / 2026-12-30 / 로컬 구현·검증 완료, 미게시
- 목표는 적 종류별 설정을 공유하고 공격 준비부터 회복까지 위치와 방향을 고정하며, 지정한 애니메이션 지점에서 한 번만 피해를 판정하는 것이다. 완료 기준은 설정 이관, 모션·체력 변화 일치, 회피·재추적, 기존 배율과 보상 유지다.
- Gameplay · Presentation · Shared. 프로젝트 AGENTS.md, [기본 공격](2026-12-30_mass-enemy-basic-attack_codex.md), [공격 애니메이션](2026-12-30_mass-enemy-attack-animation_codex.md), [이동과 충돌](2026-12-29_mass-movement-tuning_codex.md) 참고. 별도 이슈·PR 없음.
- Git feature/enemy-attack HEAD f49cc66574d277c7fdc0f0e0692b1b97b90f1bbe 위 로컬 변경. 원격 main 및 origin/main b6d955fce22a0b34b65186d56e88a2ed50d35b27 기준. 시작 시 Git 작업 트리는 깨끗했다.
- UE 5.9.0-61469031, Win64 Development Editor. 시작 시 에디터 종료로 MCP 연결 거부. 사용자 실행 후와 승인된 정상 종료·빌드·재실행 후 로컬 MCP로 ProjectYakuza 및 TestLevel 확인. 마지막 재개 때도 열린 프로젝트와 미저장 상태를 확인했다.
- UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs47, ProjectYakuza 작업공간, sms1599 계정. 기존 개인 BS_Wraith_CombatMovement와 폴더 유지. 별도 서버 잠금은 확인되지 않았고 대상 파일의 AD·CO는 확인했다.

## 변경 내용

### 적별 설정

- Source/ProjectYakuza 아래 Public/Combat/Enemy/MassEnemyData.h와 Private/Combat/Enemy/MassEnemyData.cpp로 FMassEnemyDefinition과 검증을 옮기고 UMassEnemyData를 추가했다. 공격 범위, 간격, 타격 비율, 방향 허용 반각, 이동·충돌·표현, 기본 보상을 적 종류 단위로 관리한다.
- Public/Combat/Wave/StageWaveData.h, Private/Combat/Wave/StageWaveData.cpp 및 Private/Combat/Enemy/EnemySpawner.cpp에서 FEnemySpawnEntry의 인라인 정의를 MassEnemyData 참조로 교체했다. 검증과 스폰 시 같은 ResolveMassEnemy 경로로 정의를 복사하며 원본은 바꾸지 않는다. Actor 적의 클래스와 Mass 선택, 가중치, 웨이브별 배율은 유지한다.
- Content/Game/Gameplay/Combat/Data/DA_Enemy_Larvae.uasset 신규 AD. 기존 바이너리로 세 웨이브의 정의를 내보내 XP 외에 모두 일치함을 확인하고 2웨이브 정의로 생성했다. 기본 XP 50을 선택했다. 새 필드를 제외한 내보내기 문자열을 기존 설정과 대조했다.
- Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset 수정 CO. 세 웨이브 모두 같은 Larvae를 참조한다. XPOverride는 1웨이브 10, 2·3웨이브 -1이다. -1은 적 기본값, 0은 오브 없음, 양수는 기존 오브의 지급량 변경이다. 기존 Actor 클래스, 0·30·60초, 생성률 1·5·15, 상한 20·50·100, 체력 배율 1·1.5·2.5 및 공격력 배율 1·1.2·1.5를 보존했다.

### 판정과 표시

- Private/Combat/Enemy/EnemySimulationFragment.h, EnemyAttackProcessor.h 및 cpp, EnemyChaseProcessor.cpp에 Chase → Windup → Recovery 흐름을 연결했다. 공격 진입 시 플레이어 쪽으로 한 번 정렬하고 속도를 0으로 설정한다. 준비·회복 중 경로 계산과 이웃 회피, 위치와 회전을 건너뛰고 종료 시 목표를 다시 계산한다.
- MassEnemySubsystem.cpp에서 생성 시 실제 공격 길이와 타격 시점을 계산한다. 재생 길이는 클립 길이와 공격 간격 중 짧은 값이다. 클립이 없으면 UnanimatedAttackDuration을 사용하고 기본 0은 즉시 공격이다. 타격 위치는 AttackHitTimeRatio 0~1로 조절한다. 기본 반각 60도는 조절 가능한 초기 선택이다.
- JumpBite에 타격 Notify가 없었다. UE AnimPose로 0~20프레임을 조사해 머리가 가장 앞으로 나오고 턱이 닫히는 12프레임을 Larvae의 판정 지점으로 선택했다. 12/20 = 0.6, 약 0.667초 중 0.4초다. 이 값은 Larvae 애셋에 저장했다. 정확한 본 충돌 대신 기존 캡슐 사거리와 전방 각도, WorldStatic 차단을 타격 시점에 재검사한다.
- EnemyAttackPlayback.h와 EnemyAnimationProcessor.cpp는 별도 시계를 제거하고 Mass 상태의 경과 시간을 수동 레이어에 그대로 사용한다. 공격 시작 시 간격을 소비하고 타격 시점을 지나면 빗나가도 재판정하지 않는다. 긴 프레임이 타격과 종료를 함께 지나도 한 번만 검사한다. GAS 피해는 기존처럼 Executor 종료 후 처리한다. 전투가 끝나면 잔여 동작만 마치며 피해를 주지 않는다.
- Private/Tests/Combat/MassEnemyTests.cpp에 개별 정의, 범위 검증, 타격 경계, 회피, 장애물, 대상 유실, 긴 프레임, 회복 및 즉시 타격 검사를 반영했다.

## 검증

- 일반 Editor 빌드 및 링크 성공. NullRHI ProjectYakuza.Wave와 ProjectYakuza.Growth 자동 검사 33건 모두 성공, 종료 코드 0. git diff --check 통과. 일부 헤더의 Git 줄바꿈 변환 경고가 있다.
- 로그에서 DT_WeaponMod의 Missing RowStruct 오류가 보였다. 변경 전 ProjectYakuza-backup-2026.12.30-01.37.50.log에도 동일하게 존재했으며 수정하지 않았다.
- 변경한 두 애셋은 EditorValidator Valid. 참조 조회로 웨이브가 Larvae를 사용함을 확인했다. 첫 개별 메시 시험에서 Python 구조체 참조로 원본이 메모리에서 변경되어 시험 값 외 차이가 없음을 확인하고 보존한 원본 설정으로 복원·저장했다. 이후 독립 구조체 사본으로 시험했고 최종 정의와 미저장 상태를 재확인했다.
- 단독 PIE에서 Larvae 한 마리의 ISKM 수동 트랙 위치 0.4011·0.4019·0.4021초에 체력 100→90→80→70을 관측했다. 임시 적 사본에서 비율 0.25, 간격 0.5초로 바꾸자 클립 위치 0.175~0.178초에 피해가 보였다. 기대값은 원본 0.667초의 25%인 0.167초이며 샘플 간격 차이가 있다.
- 실제 공격 클립 0.0748초에 일시정지 후 0.5초 동안 시간·체력이 유지됐다. 범위 이탈 시 0.5105초까지 속도 0과 체력 100을 유지했고 종료 후 속도 180으로 복귀했다. 준비 중 StopCombat 시 체력 100과 종료 가중치 0을 확인했다.
- 위치와 회전을 수치로 읽기 위해 PIE 사본에서 개별 메시와 같은 길이의 무클립 공격을 사용했다. 공격 도중 약 123cm 거리의 후방으로 이동한 플레이어에게 피해가 없었으며 회복 중까지 적의 이동량 0cm, 회전 변화 0도였다. 종료 후 58cm 이동 및 방향 전환을 확인했다. 별도 시험에서 공격 시작 후 임시 WorldStatic 차단체를 넣자 해당 공격은 무효가 되고 차단 해제 후 다음 공격에서만 체력이 90이 됐다. 맵은 저장하지 않았다.
- 원본 웨이브의 1웨이브 오브 10, 2웨이브를 단독으로 실행한 사본의 오브 50과 각 XP 획득을 확인했다. 3웨이브는 참조 및 기본 보상 설정만 확인했다.
- PIE 사본에서 공격력 0.1, 생성 거리 1500~3000cm, 초당 170 요청, 4배속 생성 후 1배속으로 복귀했다. Saved/Profiling/CSV/Profile(20261230_105231).csv 120프레임 동안 생존 1,000, 공격 판정 평균 0.100ms, 피해 0.0025ms, 표시 1.043ms, GT 13.436ms, 평균 74.25 FPS. 단기 측정으로 장시간 성능을 보장하지 않는다.
- 실제 서로 다른 적 모델을 섞은 웨이브, 3웨이브 전체 플레이, Cook·Shipping 및 장시간 부하는 미검증이다. 서로 다른 타격 비율은 자동 검사와 임시 사본에서 검증했다.

## 인계 및 후속 작업

- 새 Git 소스와 두 UVCS 패키지를 함께 반영해야 한다. 기존 인라인 정의를 읽는 코드와 신규 웨이브는 호환되지 않는다. 전환 전 다른 작업공간의 사용자 정의 웨이브도 기존 코드로 먼저 내보내고 적별 애셋을 생성한 뒤 참조를 연결한다. 이번 작업공간에서는 DA_TestStage_Waves를 이관했다.
- 복구 시 에디터를 닫고 타인 변경을 보존한 뒤 기존 Git 기준과 cs47의 DA_TestStage_Waves를 함께 복원한다. 신규 애셋은 참조 해제 확인 후 처리한다. 에디터 빌드 후 웨이브와 보상을 재검증한다.
- 독립 검토 및 병합 미실시. Git 커밋·푸시·PR·UVCS 체크인·잠금 해제는 수행하지 않았다. 통합 전 2인 검토와 호환 changeset 인계가 필요하다.
