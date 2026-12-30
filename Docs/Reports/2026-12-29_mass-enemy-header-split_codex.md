# Mass 적 프로세서 헤더 분리

- mass-enemy-header-split / Codex / 2026-12-29 / 완료
- 목표와 완료 기준은 프로세서별 헤더 분리, 기존 호출부의 직접 참조 및 Editor 타깃 빌드 성공이다.
- Gameplay · Shared / 관련 이슈·PR 없음 / [Mass 적 구현 개요](2026-12-29_mass-enemy-branch-overview_codex.md), 루트 AGENTS.md
- UE 5.9 에디터 종료 상태로 시작했다. Unreal MCP 읽기 호출은 연결 실패했다.
- Git `feature/enemy-attack` 및 기준 `origin/main` 모두 `b6d955fce22a0b34b65186d56e88a2ed50d35b27` 기준이다. UVCS ProjectYakuza `/main` cs45에서 에셋 변경·예약·체크인은 없다.

## 변경 내용

- `Source/ProjectYakuza/Private/Combat/Enemy/`에서 추적·공격·애니메이션 선언을 각각 `EnemyChaseProcessor.h`, `EnemyAttackProcessor.h`, `EnemyAnimationProcessor.h`로 옮겼다. 공용 상태는 `EnemySimulationFragment.h`로 분리했다.
- `MassEnemySubsystem.h`는 전방 선언을 사용하며 내부 표현 타입을 유지한다. 서브시스템과 각 프로세서의 cpp, `Character/YakuzaPlayerMovementComponent.cpp`, `Combat/Targeting/TargetingComponent.cpp`에 필요한 헤더를 직접 포함했다. 기존 타입 이름과 필드, 추적·표시 실행 경로는 유지했다.
- 작업 전부터 미추적이던 `EnemyAttackProcessor.cpp`의 생성자와 쿼리 설정을 보존했다. 구현이 없는 공격 Execute 재정의 선언은 링크 오류를 피하기 위해 제외했다. 자동 등록은 꺼진 상태이며 공격 기능을 구현할 때 선언과 정의를 함께 추가해야 한다.

## 검증

- `git diff --check` 통과. UE 5.9 `ProjectYakuzaEditor Win64 Development` 일반 빌드에서 세 프로세서의 개별 컴파일과 모듈 링크에 성공했다.
- 에디터가 닫혀 PIE와 BP 검증은 수행하지 않았다. 패키징은 미검증이다.

## 인계 및 후속 작업

- 새 헤더 4개와 기존 미추적 공격 cpp를 포함해 소스를 함께 적용하고 Editor 타깃을 빌드한다. 별도 에셋 적용 순서는 없다.
- 복구 시 분리한 선언을 기존 헤더로 합치고 include 변경만 되돌린다. 작업 전 공격 클래스 선언과 미추적 구현 파일을 보존한다.
- 커밋·독립 검토·main 반영은 진행하지 않았다.
