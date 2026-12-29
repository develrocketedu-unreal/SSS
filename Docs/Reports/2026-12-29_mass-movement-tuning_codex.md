# Mass 이동 거리 보존 및 충돌·탐색 설정

- 작업 ID mass-movement-tuning / Codex / 2026-12-29 / 로컬 빌드·PIE 검증 완료
- 목표는 적 반경과 프레임 간격 때문에 발생하는 직선 이동 감속을 없애고, 충돌·탐색 비용과 지형 관련 값을 에디터에서 조절할 수 있게 하는 것이다.
- Gameplay·AI·Input·Presentation·Shared. AGENTS.md, SSS_Mass_Entity_Refactoring_Codex_Spec.md, [기존 이동 충돌](2026-12-29_mass-player-collision_codex.md), [경계 보정](2026-12-29_mass-edge-recovery_codex.md) 참고. 이슈·PR 별도 지정 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel에서 Unreal MCP 사용 가능. 사용자 저장·종료 후 빌드했으며 기동 중 일시적으로 연결 제한이 있었고 초기화 후 재연결했다.
- Git feature/mass-enemy HEAD d5685d017f46f7096af7a07a98c6920c962dd5fa, origin/main edf78c11ed45483a196df119810541e9ba406692. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38. 기존 Wraith 및 웨이브와 사용자가 저장한 GameMode 변경을 보존했다. 이번 작업에서 애셋 수정·잠금·게시 없음.

## 변경 내용

### 이동 거리와 충돌

기존 EnemyChaseProcessor는 보폭을 반경의 절반으로 제한했다. 반경 42cm, 속도 180cm/s, 5FPS라면 한 프레임에 필요한 36cm 중 21cm만 이동해 초당 105cm로 제한됐다.

이제 평면 이동 예산은 속도 × 게임 시간 간격이다. 매 구간에서 선호 길이와 남은 거리 ÷ 남은 검사 횟수 중 큰 쪽을 고르고 남은 거리와 경유점까지의 거리로 제한한다. 직선 추적 시 도착 거리도 적용한다. 예산 36cm, 선호 길이 25cm라면 25cm와 11cm로 나눈다. 최대 한 번만 검사하도록 설정하면 36cm 전체를 검사한다.

각 구간은 이웃 제한, NavMesh, 월드 스윕을 거쳐 위치를 확정하고 그리드를 갱신한다. 애니메이션은 프레임 전체의 실제 변위를 사용한다. 장애물, 이웃, 경유점 전환, 도착, 경로 실패와 탐색 예산 대기는 실제 이동을 줄일 수 있다. 큰 프레임에서 검사 횟수를 낮추면 구간이 길어져 좁은 모서리나 급격한 지형 변화에서 정밀도가 낮아질 수 있다.

### 에디터 설정 위치 및 기본값

레벨에 배치한 BP_EnemySpawner의 Details에서 Enemy Spawner → Movement Settings를 편집한다. BP 클래스 기본값을 바꾸면 별도 오버라이드가 없는 배치본에 적용된다. 기존 Nav Projection Extent는 그대로 사용한다. 이동 설정과 추적 목표 투영 범위는 첫 Mass 생성 시 복사한다. 기존 셀과 새 셀의 기준이 달라지지 않도록 조정 후 PIE를 다시 시작하는 것을 권장한다.

| 위치 | 설정 | 기본값과 효과 |
|---|---|---|
| Movement Settings | Preferred Step Length / Max Movement Steps | 25cm / 8회. 긴 이동의 구간 크기와 개체당 최대 구간 수 |
| Movement Settings | Ground Clearance / Corner Clearance Ratio | 바닥 여유 2cm / 회전 모서리 여유 반경 배율 0.5 |
| Movement Settings | Edge Inset / Projection Half Height | 경계 보정 2cm / 국소 NavMesh 수직 탐색 반범위 45cm |
| Movement Settings | Step / Corner / Edge Search Extent | 수평 탐색 반범위 각각 3 / 4 / 1cm |
| Movement Settings | Max Path Queries Per Frame | 모든 적이 공유하는 동기 우회 탐색 8건. 비용을 줄이면 대기 가능성이 커진다. |
| Movement Settings | Direct / Detour Refresh Interval, Failed Path Retry Interval | 직선 0.12초 / 우회 0.6초 / 실패 0.5초 |
| Movement Settings | Cell Size / Occupied Cell Scan Ratio | 한 변 200cm / 조회 영역이 점유 셀 수의 4배를 넘으면 점유 셀 순회 |
| Enemy Spawner → Navigation | Nav Projection Extent | 기존 (100, 100, 200)cm를 스폰과 플레이어 목표 투영에 공유 |
| Enemy Spawner → Navigation | Ground Trace Half Height / Max Ground Height Difference | 지면 트레이스 위아래 100cm / 허용 높이 차 50cm |
| BP_WraithCharacter → CharacterMovement → Mass Collision | Max Mass Collision Iterations | 최초 검사 포함 3회. 1회면 접촉에서 종료, 2회부터 접선 재검사. 물리 규칙으로 고정된 수가 아니다. |
| BP_YakuzaPlayerController → Class Defaults → Movement → Path Following | Move Update Interval Seconds / Move Destination Tolerance Cm | 우클릭 유지 갱신 0.10초 / 같은 목적지 판단 10cm |
| 같은 위치 | Path Turn Smoothing Seconds / Path Turn Tolerance Degrees | 회전 시간 상수 0.14초 / 1도. 시간 0이면 즉시 전환 |
| DA_TestStage_Waves → Waves → Enemy Entries → Mass Enemy → Display | Animation Min Screen Size / Cast Instance Shadows | -1 / 켬. 인스턴스 재생과 그림자 비용 조절 |
| 에디터 콘솔 | Yakuza.Projectile.Reserve / Yakuza.Projectile.DebugSegments | 다음 월드의 투사체 초기 용량 256 / 디버그 구 분할 8. 각각 0이면 사전 할당 또는 디버그 그리기를 끈다. |

층 높이가 다른 맵에서는 먼저 NavMesh가 실제 이동 면에 생성됐는지 확인한다. 두 층이 한 탐색 범위에 들어오면 수직 범위와 허용 높이 차를 줄인다. 재투영 수치 오차, 충돌 없음 표시값, 컴파일 시 결정되는 인라인 배열 용량은 알고리즘·저장 방식에 해당한다. 인라인 용량은 이웃 수를 제한하지 않는다. 게임 규칙인 동시 생존 1,000 상한은 유지했다.

### 주요 파일과 소비자

- Source/ProjectYakuza 아래 Public/Combat/Enemy/EnemyMovementSettings.h 신규. EnemySpawner.h·cpp에서 스폰 설정 및 유효성 검사, MassEnemySubsystem.h·cpp에서 설정 보관과 셀 조회를 담당한다.
- Private/Combat/Enemy의 EnemyChaseProcessor.cpp, EnemyNavigation.h에서 경로 갱신과 구간 이동을 분리했다. EnemySweep.h와 ProjectileSubsystem.cpp는 충돌 시각의 무효값을 공유한다.
- YakuzaPlayerMovementComponent.h·cpp와 ProjectYakuzaPlayerController.h·cpp에서 플레이어 충돌 반복과 경로 추종 설정을 제공한다. StageWaveData.h·cpp와 EnemyAnimationProcessor.cpp는 웨이브의 표시 설정을 사용한다. 기존 BP와 웨이브에 기본값이 적용되며 재저장은 필요하지 않다.
- Private/Tests/Combat/MassEnemyTests.cpp에 이동 예산 검사를 추가했다. 기존 MassEnemySubsystem.cpp 및 XPOrb.h의 오브 생성 변경은 이번 작업과 별개다.

## 검증

- Win64 Development Editor 일반 빌드 성공. BP_WraithCharacter, BP_EnemySpawner, BP_YakuzaPlayerController, BP_CombatManager 컴파일 오류 없음. MCP로 이동·표시 설정 기본값 확인. git diff --check 통과.
- ProjectYakuza.Wave의 DataAndBudget, MassEnemy, MovementBudget, PlayerMassContact 4건 통과. 새 검사는 1·5·30·120FPS, 최대 1·3·8구간, 180·1350cm/s의 24개 조합에서 1초 이동 거리 합계 및 잘못된 설정 거부를 확인했다.
- PIE의 임시 웨이브 사본에서 단일 적의 표시를 개별 메시로 바꾸고 셀 크기 117cm, 자동 공격 중지, 시간 배율로 긴 게임 시간 간격을 만들었다. 플레이어까지의 거리 감소량을 게임 시간으로 나눴다. 고정 렌더링 FPS 시험은 아니다.

| 반경 | 최대 구간 | 시간 배율 | 설정 속도 | 실측 속도 |
|---:|---:|---:|---:|---:|
| 42cm | 8 | 15 | 180 | 180cm/s |
| 12cm | 1 | 12 | 900 | 900cm/s |
| 60cm | 3 | 4 | 1350 | 1350cm/s |

- 플레이어와 적 반경 42cm에서 적 접근 114cm, 플레이어 정면 차단 84cm를 확인했다. 같은 대각선 요청에서 반복 1회는 84cm 유지, 3회는 접선으로 이동해 97.755cm였다.
- 외곽 반경 2400~2750cm에서 200마리 모두 이동했다. 약 9초 시점까지 첫 관측 대비 최소 변위 311.79cm였다.
- 자동 공격을 끈 Larvae 1,000마리와 플레이어 이동 입력 조건에서 Saved/Profiling/CSV/Profile(20261229_162130).csv 60프레임 평균은 프레임 13.59ms, 게임 스레드 13.53ms, GPU 8.83ms, 추적 1.58ms, 표시 1.03ms, 에디터 물리 메모리 4857MB였다. 이전 유사 표본 12.38ms, 추적 1.44ms보다 길었다. 무작위 위치와 단일 표본으로 인과 관계는 확정할 수 없다.
- PIE 종료 후 미저장 애셋 없음. 다층·협로·극단적 고속 장애물, 실제 우클릭 장시간 회귀, Cook·Shipping 및 장시간 부하는 미검증이다.

## 인계 및 후속 작업

기존 기능 브랜치에 신규 헤더를 포함해 빌드하고 cs38과 현재 작업공간 애셋 조합에서 확인한다. 롤백 시 이번 설정·이동·테스트 변경만 복구하고 기존 오브 변경 및 애셋을 유지한다. 새 설정으로 애셋을 저장했다면 이전 코드에서 해당 값이 보존되는지도 확인한다. 선호 구간 25cm 및 최대 8구간은 조절 가능한 초기값으로 선택했다. 독립 검토, 커밋·게시·병합은 미실시다.
