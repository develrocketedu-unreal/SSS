# Mass 적 포위 이동과 정체 시 회전 안정화

- enemy-movement / Codex / 2026-12-30 / 구현 초안 및 로컬 검증 완료
- 목표는 근접 적의 접근 방향 분산과 막힌 적의 회전 튐 완화다. 완료 기준은 Editor 빌드, TestLevel PIE에서 포위·정체·전투 종료 관찰, Wave 자동 검사다.
- Gameplay AI 및 표시 연동. AGENTS.md, [이동 설정](2026-12-29_mass-movement-tuning_codex.md), [플레이어 충돌](2026-12-29_mass-player-collision_codex.md) 참고. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 Win64, Unreal MCP로 ProjectYakuza TestLevel 확인. 처음에 PIE와 미저장 패키지 없음.
- Git main 및 origin/main 95fbb65bd927de10765c2d389342d1c39378ce11에서 feature/enemy-movement 생성. UVCS ProjectYakuza /main cs49. 기존 개인 애니메이션 파일은 유지했다.

## 변경 내용

- EnemyChaseProcessor.cpp와 신규 EnemySteering.h에서 플레이어 주변에 캡슐 크기와 정지 거리로 계산한 후보를 만든다. 근처 적만 공간 그리드로 점유를 조회하며 내비게이션과 시야를 확인한다. 빈자리가 없으면 후열은 추월을 멈추고 플레이어 쪽을 본다. 정체가 이어지면 경로와 예약을 다시 계산한다.
- EnemySimulationFragment.h에 개체별 예약·회피 방향·회전 상태를 둔다. 이동 속도는 실제 변위로 유지한다. 저속에서는 이동 방향 추종을 중지하고 회전량은 시간에 비례해 제한한다. 공격 중에는 방향을 잠그며 전투 대상 유실 시 추적을 중단한다. 기존 공격 시작 시 정렬과 타격 규칙은 유지했다.
- MassEnemySubsystem.cpp는 정지 상태에서 달라진 메시 방향도 반영한다. EnemyMovementSettings.h와 EnemySpawner.cpp에 편집값과 검증을 추가했다. TestLevel 스포너의 Movement Settings에서 회전 시작·정지 12·5 cm/s, 회전 360도/s, 포위 반경 450 cm, 갱신 0.35초, 선행 회피 65 cm 등을 조절할 수 있다. 초기값은 이번 초안에서 선택했다.
- MassEnemyTests.cpp에 CrowdSteering 추가. 콘텐츠·Config·GAS·맵 수정, 잠금, 체크인 없음.

## 검증

- UE 5.9 ProjectYakuzaEditor Win64 Development 빌드 성공. 기존 Fab 플러그인 의존성 경고 발생. git diff --check 통과.
- TestLevel PIE의 임시 웨이브에 Larvae 24마리를 550~850 cm에 소환했다. 자동 사격과 적 공격을 끄고 인스턴스 위치와 회전을 약 3 FPS로 수집했다. 초안에서 후열의 좌우 회피가 반복돼 대기 중 선행 회피를 제외했다.
- 최종 실행 10~15초 구간 360건의 연속 변환 비교에서 최대 회전 차이는 16.68도였다. 0.01 cm 미만 이동 시 최대 0.001도 미만이었다. 마지막 시점 최단 중심 간격은 약 84 cm였고 114 cm 부근에 6마리가 여러 방향으로 분포했다. 무작위 스폰이며 동일 시드 비교는 아니다.
- 공격 활성화 시 플레이어 패배 확인. 10~18초 구간 576건에서 위치와 방향 변화가 없었다. 별도 공격 비활성 시험에서 약 4.34초에 1,000마리에 도달하고 16초까지 유지했다. FPS 성능 비교로 해석할 수 없다.
- 에디터 자동 검사는 백그라운드 FPS 대기로 별도 NullRHI에서 실행했다. ProjectYakuza.Wave 9/9 성공. 별도 프로세스의 MCP 포트는 작업용 에디터가 점유해 열리지 않았으며 검사 종료 코드는 0이다. 작업용 에디터를 정상 재시작해 대기열을 정리했다.

## 인계 및 후속 작업

- 소스만 동일 cs49에 적용하고 Editor를 빌드한다. 복구 시 이번 변경 파일과 신규 EnemySteering.h만 기준 상태로 되돌리고 재빌드한다. UVCS 복구는 필요 없다.
- 포위 후보는 전역 최적 배치를 보장하지 않는다. 혼합 크기, 좁은 통로, 이동하는 플레이어의 체감 및 성능 프로파일링은 후속 검토 대상이다. 패키지 검증과 독립 리뷰, 커밋·푸시·병합은 미실시다.
