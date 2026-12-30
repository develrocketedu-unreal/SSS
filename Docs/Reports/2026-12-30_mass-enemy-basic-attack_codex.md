# Mass 일반 적 기본 근접 공격

- 작업 ID mass-enemy-basic-attack / Codex / 2026-12-30 / 로컬 구현·빌드·PIE·단기 계측 완료. 미게시
- 목표와 완료 조건은 일반 적이 추적 후 캡슐 거리·장애물·개별 간격을 검사하고 플레이어 GAS 체력을 줄여 기존 패배 판정에 도달하며 전투 종료 후 피해를 중단하는 것이다.
- Gameplay · Shared / Integration. 별도 이슈·PR 없음. [프로젝트 지침](../../AGENTS.md)과 사용자 제공 SSS_Mass_Enemy_Attack_Codex_Spec.md 기준
- 참고한 기존 보고서는 [Mass 전환 개요](2026-12-29_mass-enemy-branch-overview_codex.md), [이동 설정](2026-12-29_mass-movement-tuning_codex.md), [플레이어 충돌](2026-12-29_mass-player-collision_codex.md), [Larvae 표현](2026-12-29_mass-larvae-animation_codex.md), [능력치 배율](2026-12-28_enemy-stat-scaling_codex.md), [헤더 분리](2026-12-29_mass-enemy-header-split_codex.md)다.
- Git `feature/enemy-attack`, HEAD·origin/main·원격 main 모두 `b6d955fce22a0b34b65186d56e88a2ed50d35b27`. 검증은 이 SHA에 아래 로컬 변경 및 선행 헤더 분리 작업을 포함한 조합이다.
- UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` 작업공간 ProjectYakuza, `/main` cs45 기준. 작업 전 개인 BS_Wraith_CombatMovement 및 폴더 보존.
- UE 5.9.0-61469031 Win64. 시작 시 에디터 종료, Unreal MCP 도구 미노출 및 로컬 연결 거부. 이후 자동 검사와 사용자가 연 에디터의 8000번 포트가 충돌했다. 검사 종료 및 승인된 정상 재실행 후 로컬 MCP tools/list와 Python으로 프로젝트·TestLevel·미저장 상태를 확인했다. 에디터 설정 파일 변경 없음.

## 변경 내용

아래 소스 경로는 `Source/ProjectYakuza/` 기준이다.

| 파일 | 역할 |
|---|---|
| Public/Combat/Wave/StageWaveData.h, Private/Combat/Wave/StageWaveData.cpp | 이미 작업 중이던 bCanAttack·AttackRange·AttackInterval을 보존하고 거리 단위 설명과 유효성 검사 추가. 기본 비활성, 유한한 거리 0 이상·간격 0.01초 이상, 활성 시 도착 여유 이상 요구 |
| Private/Combat/Enemy/EnemySimulationFragment.h, MassEnemySubsystem.h 및 .cpp | 생성 시 배율 적용 공격력을 유지하고 공격 설정과 쿨다운을 저장. 공격 실행, 제어권, 요청·정리와 CSV 담당 |
| Private/Combat/Enemy/EnemyAttackProcessor.h 및 .cpp | 작업 중이던 생성자와 쿼리에 Execute 및 검사 함수 추가. 자동 등록 없이 게임 스레드에서 수동 실행 |
| Public/Combat/Wave/CombatManager.h, Private/Combat/Wave/CombatManager.cpp | Running·BossBattle과 스포너 제어권, 최초 플레이어 일치 확인. 상태 알림 전에 공격 소유자 갱신 |
| Public/Character/ProjectYakuzaCharacter.h, Private/Character/ProjectYakuzaCharacter.cpp | 권한·생명주기·ASC·Avatar·Health·State.Dead·GE 계약 검사와 피해 적용. 잘못된 GE는 플레이어당 한 번 경고 |
| Private/Tests/Combat/MassEnemyTests.cpp | 실제 설정 검증과 공격 판정 함수를 사용하는 MassEnemyAttack 추가 |

선행 변경에 맞춰 별도 헤더를 유지했다. 기존 Chase·Animation 헤더 및 사용처 include 변경은 선행 작업이다. 이동·충돌·조준·투사체·XP·Actor 적·보스·애니메이션·플러그인·Config는 이번에 수정하지 않았다. 적별 ASC·Actor·Timer를 추가하지 않았다.

1. Chase 후 플레이어의 실제 캡슐을 읽어 양쪽 축 사이의 거리 제곱을 비교한다. 범위 밖에서도 남은 시간이 감소한다. 준비된 근접 후보에게만 WorldStatic 트레이스를 실행한다.
2. 살아 있는 Active 적의 핸들·플레이어 약한 참조·양수 피해를 등록한 경우에만 쿨다운을 시작한다. 최대 1,000건이며 각 적은 한 프레임에 한 번만 시도한다. GE 차단 시에도 해당 간격은 소모한다.
3. Mass 실행 종료 후 요청 배열을 분리해 순회한다. 전투·월드·공격자·플레이어 유효성을 재확인하고 ASC 자기 적용으로 Data.Damage에 음수 피해를 전달한다. 공격자 ASC나 Source 캡처는 사용하지 않는다. 콜백 중 정리와 재진입을 방어하고 이후 기존 표시를 갱신한다.
4. Health 클램프와 패배는 기존 BaseAttributeSet 및 CombatManager가 담당한다. 중지·완료로 적을 삭제하지 않는다. 스포너 종료 시 Clear가 요청과 프로세서를 정리하고 월드 종료 시 Manager도 해제한다.

### 애셋

UVCS 현재 계정 sms1599로 아래 두 파일 checkout 성공 및 CO 확인. 별도 서버 독점 잠금 목록에는 프로젝트 항목이 표시되지 않았다. 체크인과 잠금 해제를 하지 않았으며 변경 changeset은 없다.

- `Content/Game/Characters/BP_WraithCharacter.uasset`의 Combat → Damage → Enemy Damage Effect Class에 `/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C` 지정. 기존 GE는 Instant, 단일 BaseAttributeSet.Health AddBase, SetByCaller Data.Damage, Execution 0개, Modifier 태그 조건 없음. 원본은 변경하지 않았다.
- `Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset`의 Mass 일반 적 세 항목 모두 Can Attack 활성화. 기존 기본 거리 50cm, 간격 1초, 공격력 10, 도착 여유 30cm 유지. 내보낸 구조체 문자열에서 활성 플래그 외 차이 없음. 세 구간 모두 Larvae 인스턴스 표현이며 공격력 배율 1·1.2·1.5, XP 10·50·50, 시작 시각 0·30·60초, 초당 1·5·15, 상한 20·50·100을 보존했다.
- 테스트용 스테이지 복사본과 환경 변경은 PIE에서만 사용했다. Python 중첩 배열 순회 중 변경이 복사본에만 남아 최초 활성화가 반영되지 않았다. 명시적으로 항목과 배열을 재할당하고 저장 뒤 3개 모두 다시 읽었다. 맵과 GE는 저장하지 않았다.

## 검증

- UE 5.9 ProjectYakuzaEditor Win64 Development 일반 빌드 및 링크 성공. UHT 단계 확인. NullRHI 자동 검사 ProjectYakuza.Wave 5건과 ProjectYakuza.Growth 26건 모두 성공, 종료 코드 0. 로그 `Saved/Logs/ProjectYakuza-backup-2026.12.30-00.16.15.log` 기준.
- 새 자동 검사는 기본 비활성, 잘못된 범위·간격·NaN·무한대, 도착 여유, 114·134cm와 경계 밖, 수직 이격, 실패한 요청, 비활성·사망·공격력 0, 재진입과 긴 프레임을 검사한다. 제거된 핸들 자체는 자동 검사에서 재현하지 않았다.
- BP_WraithCharacter 컴파일 및 저장 성공. EditorValidator에서 BP·GE·DA 모두 Valid. 디스크 패키지에서 GE 클래스 참조와 bCanAttack 이름 확인. PIE 반복 종료 후 미저장 패키지 없음. Git diff --check 통과.

### TestLevel 단독 PIE

| 조건 | 관측 |
|---|---|
| 자동 사격 중지, 한 마리, 체력 100, 피해 10 | 9.99초 90, 11.00초 80. 일시정지 중 80 유지, 복귀 후 70. 가속 후 0에서 Failed 및 Player defeated, 후속 피해 없음 |
| 개별 메시로 거리 관찰 | 정지 중심 거리 114cm. 이동 입력 후 104.6cm에서 겹침 없음. 자동 공격 재개 후 오브 생성 |
| 2초 간격, 플레이어와 적 사이에 PIE PlayerStart 캡슐을 WorldStatic 차단체로 임시 배치 | 90에서 2.4초 유지. 차단 해제 후 0.35초 안에 80. StopCombat 이후 2.2초간 한 마리가 남아도 80 |
| 1초·2초 간격 두 적, 웨이브 전환 1초, 종료 5초 | 첫 적의 피해 약 10.323, 둘째 12. 0.75·1.77·2.76·3.79·4.77초와 2.08·4.07초에 각각 감소. Completed 후 두 마리가 남아도 24.386 유지 |
| 3마리 근접 동시 생성, 500cm 범위 | 첫 0.57초 내 100→70. Manager 제거 후 1.35초 동안 70 유지. Spawner 제거 뒤 인스턴스 0 |
| 공격력 0, 3마리 | 1.46초까지 체력 100. 활성 스포너 제거 시 기존 Combat dependency lost로 Failed |
| 증강 선택 | 70에서 XP를 지급해 WBP_AugmentSelection 표시와 실제 Pause 확인. 선택 대기 중 70 유지. AttackSpeed 선택 후 Pause 해제, 선택권 0, 체력 40 |
| 저장된 원본 웨이브로 반복 | 조준 활성화, 자동 사격과 적 처치, ISKM 수 변화 및 오브 생성. 오브 위치로 이동시 XP 0→10, 오브 소멸 |

### 성능

Windows 11, Ryzen 5 5600X, RTX 3060 Ti, 같은 에디터 TestLevel·기본 카메라·Larvae 표현, 플레이어 자동 공격 중지. PIE 사본에만 스폰 거리 1,500~3,000cm, 초당 요청 170, 갱신당 최대 30, 공격력 0.1을 적용했다. 체력 변경 없이 생존시키기 위한 선택이다. 4배속 생성 후 전투 시간 20초 이후 1배속 복귀, 0.7초 대기 후 120프레임씩 측정했다. 비활성은 동일 프로세서가 비활성 항목을 건너뛰는 비용을 포함한다.

`Saved/Profiling/CSV/Profile(20261230_HHMMSS).csv`의 평균 ms. FPS는 1000 / 평균 FrameTime이다. 요청 합계와 단일 프레임 최댓값은 거리·쿨다운·장애물을 통과한 건수로, 근처에 서 있는 전체 적 수와는 다르다.

| 시각 | 생존 | 공격 | 프레임 | GT | GPU | Chase | Attack | AttackDamage | 표시 | FPS | 요청 합계 / 최대 |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 092418 | 100 | 끔 | 10.117 | 10.114 | 5.080 | 0.161 | 0.0149 | 0.00009 | 0.131 | 98.85 | 0 / 0 |
| 092433 | 100 | 켬 | 10.207 | 10.204 | 5.067 | 0.158 | 0.0244 | 0.00292 | 0.131 | 97.97 | 9 / 2 |
| 092447 | 500 | 끔 | 11.075 | 11.070 | 6.989 | 0.651 | 0.0158 | 0.00008 | 0.510 | 90.30 | 0 / 0 |
| 092501 | 500 | 켬 | 11.334 | 11.331 | 7.010 | 0.703 | 0.0501 | 0.00219 | 0.500 | 88.23 | 8 / 2 |
| 092514 | 1000 | 끔 | 12.938 | 12.928 | 8.973 | 1.399 | 0.0174 | 0.00009 | 1.048 | 77.29 | 0 / 0 |
| 092528 | 1000 | 켬 | 12.822 | 12.815 | 9.049 | 1.446 | 0.1076 | 0.00212 | 1.021 | 77.99 | 6 / 1 |

개체 수별 한 번씩의 짧은 측정이며 무작위 위치와 가시 개체 수는 달라질 수 있다. 1,000마리의 공격 단계 차이는 약 0.090ms다. 전체 FPS 차이로 성능 개선이나 장시간 목표치 달성을 판단할 수 없다. 최초 예비 측정 092355는 PIE 종료와 겹쳐 제외했다.

## 인계 및 후속 작업

- GE 누락 시험은 EditDefaultsOnly가 PIE 인스턴스 수정을 거부했다. 공유 BP를 잠시 바꾸지 않고 중단했다. 경고 1회와 비호환 GE 차단은 코드 검토만 했다. 별도 테스트 BP에서 GE를 비우거나 잘못 지정하고 로그와 체력 유지를 확인한다.
- 실제 층간 지형, BossBattle, 콜백 도중 공격자 제거·월드 정리, 같은 프레임의 치명타 뒤 남은 GE 호출 수, 장시간 밀집 부하, 우클릭 경로 전체, 본 변형·HUD 시각 비교 및 Cook·Shipping은 미검증이다. 자동·PIE 검증 범위를 위에 구분했다.
- 선행 헤더 분리의 미추적 파일 및 공격 cpp와 이번 소스를 함께 빌드하고 cs45 위 두 패키지를 조합해 TestLevel을 실행한다. 활성화 전에 BP의 피해 GE를 먼저 연결한다. 이전 소스로 새 필드가 포함된 에셋을 재저장하지 않는다.
- 임시 비활성화는 Can Attack 해제 후 PIE 재시작으로 가능하다. 전체 복구는 다른 변경을 보존하고 두 애셋의 이번 속성만 복원한 뒤 이번 공격 관련 코드와 테스트만 되돌려 빌드한다. 기존 분리 작업과 작성 중이던 공격 선언·설정을 보존한다.
- 커밋·푸시·PR·병합·UVCS 체크인 없음. 독립 검토 미실시. 공용 GAS·BP 변경으로 통합 전 2인 검토와 호환 changeset 인계가 필요하다.
