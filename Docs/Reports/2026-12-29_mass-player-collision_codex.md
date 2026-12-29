# 플레이어와 Mass 일반 적 이동 충돌

- mass-player-collision / Codex / 2026-12-29 / 로컬 구현 및 PIE 검증 완료
- 목표는 적별 물리 컴포넌트 없이 플레이어의 관통을 막고 비스듬한 접촉에서는 미끄러지며 사망 후 통과하는 것이다.
- Gameplay·Input·Shared. AGENTS.md, SSS_Mass_Entity_Refactoring_Codex_Spec.md, [원인 분석](2026-12-29_mass-player-collision-analysis_codex.md), [Mass 전환](2026-12-28_mass-enemy-refactor_codex.md), 설치 엔진 MovementComponent와 CharacterMovementComponent 참고. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel. Unreal MCP 시작 및 재실행 후 사용 가능, BP 조회·컴파일과 PIE 수행.
- feature/mass-enemy 2cf7ebf5ca2f069955869477a09f81e195e3c106 기준. origin/main 055a45ce01b80a4103ca4699a13f247ce5a9f514는 별도 진행 상태이며 병합하지 않았다. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38. 기존 개인 BS와 분석 문서 보존.

## 변경 내용

- Source/ProjectYakuza 아래 Public/Character 및 Private/Character의 BaseCharacter와 ProjectYakuzaCharacter 생성자에 FObjectInitializer를 전달해 플레이어만 기본 이동 컴포넌트를 교체했다. 기존 BP의 컴포넌트 이름과 부모 타입을 유지한다.
- Private/Character/YakuzaPlayerMovementComponent.h 및 .cpp에서 Pawn 차단이 켜진 플레이어의 수평 성분이 있는 일반 스윕을 처리한다. UMassEnemySubsystem::Visit으로 경로 주변 후보만 조회하고 기존 월드 스윕을 각 구간에 적용한다. 남은 이동을 접선에 투영하며 밀집 구간에서 최대 3회 검사한다. 순간이동, 비스윕 이동과 수직 전용 이동은 기존 엔진 처리를 따른다.
- Private/Combat/Enemy/EnemySweep.h에서 수직 캡슐의 반경과 반높이를 합쳐 기존 FirstHit을 재사용한다. 겹쳐 시작하면 멀어지는 방향을 허용한다. 강제 분리, 접촉 피해, 밀치기, 엔진 Hit/Overlap 이벤트는 추가하지 않았다. Private/Tests/Combat/MassEnemyTests.cpp에 PlayerMassContact 검사 추가.
- 애셋·Config 변경, 잠금 및 변경 changeset 없음. 플레이어 BP, 우클릭 경로 추종과 일반 이동 입력이 소비한다.

## 검증

- Win64 Development Editor 일반 빌드 성공. BP_WraithCharacter 컴파일 후 기본값과 PIE에서 YakuzaPlayerMovementComponent 확인. git diff --check 통과. ProjectYakuza 자동 검사 5건 성공. 신규 검사는 빠른 이동, 최근접, 다른 높이, 초기 겹침, 접선과 두 번째 적을 포함한다.
- TestLevel PIE 한 마리 조건에서 자동 공격을 끄고 이동 컴포넌트로 적 너머를 요청했다. 평면 중심 거리 1455.233cm에서 84cm로 정지, 재시도 84cm, 대각선 이동 후 97.755cm, 후퇴 후 239.282cm. 일반 이동 입력 30회에서도 113.282cm에서 84cm로 정지했다. 스폰 중지 및 자동 공격으로 사망 확인 후 300cm 이동해 기존 적 위치를 216cm 지나갔다.
- PIE에서만 웨이브 사본으로 Larvae 1,000마리 생성. 자동 공격 중지 후 약 1.98초간 +X 입력 80회, 위치가 (0,0)에서 (30.25,-1.37)cm로 바뀌었다. Saved/Profiling/CSV/Profile(20261229_100639).csv 60프레임 평균 프레임 12.38ms, 게임 스레드 12.32ms, GPU 8.61ms. 단일 표본으로 충돌 비용만의 측정이나 장시간 성능 보장은 어렵다. PIE 종료 후 미저장 패키지 없음.
- Python 경로 이동 보조 API가 노출되지 않아 직접 이동 입력으로 확인했다. 실제 우클릭 조작, 벽·보스와 동시 접촉, 경사·협로, 장시간 부하, Cook·Shipping 미검증.

## 인계 및 후속 작업

- 기존 Mass 전환 소스와 함께 빌드해 cs38로 실행한다. 별도 애셋 작업이나 차단 사항 없음. 실패 시 이번 생성자와 이동 컴포넌트, 접촉 계산 및 테스트 변경만 함께 복구하고 재빌드한다.
- 이동 제한만 구현하고 포위 시 남은 거리를 버리도록 선택했다. 통합 전 최신 main과 결합한 뒤 우클릭 및 벽 모서리 회귀 검증과 독립 리뷰가 필요하다. 커밋·게시·병합 미실시.
