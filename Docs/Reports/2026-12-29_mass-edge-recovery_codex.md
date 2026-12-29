# Mass 적의 NavMesh 경계 스폰 및 이동 복구

- mass-edge-recovery / Codex / 2026-12-29 / 로컬 구현 및 외곽 PIE 검증 완료
- 목표는 경계에 투영된 적의 정지를 예방하고 기존 개체의 재출발을 지원하면서 벽·이웃 충돌과 경로 검사를 유지하는 것이다.
- Gameplay·AI. AGENTS.md, SSS_Mass_Entity_Refactoring_Codex_Spec.md, [경계 재현](2026-12-29_mass-edge-stall_codex.md), UE 5.9 NavigationData 및 RecastNavMesh 헤더 참고. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel. Unreal MCP 시작 및 정상 재실행 후 사용 가능. Python, BP 컴파일, NavMesh 조회 및 PIE 수행.
- Git feature/mass-enemy 2cf7ebf5ca2f069955869477a09f81e195e3c106, origin/main 055a45ce01b80a4103ca4699a13f247ce5a9f514. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38. 기존 플레이어 충돌 미커밋 작업과 개인 애셋 보존.

## 변경 내용

Source/ProjectYakuza/Private/Combat/Enemy 내 다음 세 파일만 구현에 사용했다. 공용 API, BP, Config, 애셋 변경 및 예약 없음.

- EnemyNavigation.h에서 출발점 자체의 차단 여부를 검사한다. 차단 시 같은 Recast 폴리곤의 중심 방향으로 최대 2cm 보정하고 재투영 및 역방향 단거리 검사로 확인한다. 2cm는 경계 오차를 벗어나되 스폰 위치 변화를 제한하기 위해 선택했다.
- EnemySpawner.cpp에서 Mass 후보에 적용한다. 보정 실패 시 다음 후보를 사용하며 성공 시 거리, 지면, 화면, 경로 및 점유를 다시 검증한다. Actor 스폰은 유지한다.
- EnemyChaseProcessor.cpp에서 경로 재평가 시 시작점에서 막힌 기존 개체에 한해 안쪽 임시 경유점을 지정한다. 이웃 제한과 월드 캡슐 검사를 유지하고 다음 이동에서 경로를 재평가한다. 일반 장애물 우회 경로는 유지한다.

## 검증

- 수정 전 TestLevel 경계 X=-2451, Y=200에서 제자리 및 안쪽 방향 NavMesh 검사는 차단됐고 역방향은 통과했다. 기존 200마리 실험에서 17마리가 움직이지 않았다.
- Win64 Development Editor 일반 빌드 성공. BP_EnemySpawner, BP_CombatManager 컴파일 오류 없음. 기존 ProjectYakuza 자동 검사 5건 성공. git diff --check 통과.
- TestLevel 단독 PIE에서 자동 공격을 끄고 임시 웨이브 사본에 큐브 200마리, 초당 30마리, 반경 2400~2750cm를 지정했다. 첫 관측부터 약 9초 시점까지 변위 1cm 미만인 개체는 두 번 모두 0마리였다. 무작위 표본이며 각 회차 전체 최소 변위는 312.41cm와 278.11cm였다. 두 번째 실험에서는 최초 좌표가 -2450.084cm인 개체도 이동했다. 종료 후 미저장 패키지 없음.
- 스폰 보정이 선행되어 이미 경계에 멈춘 개체를 직접 주입한 복구 분기와 협로·다층 지형은 미검증이다. Cook·Shipping과 장기 부하 미실시.

## 인계 및 후속 작업

기존 Mass 소스와 함께 위 세 파일을 빌드하고 cs38 TestLevel로 확인한다. 별도 애셋 적용 불필요. 실패 시 이번 두 cpp 변경과 신규 헤더만 함께 복구한 뒤 재빌드한다. 통합 전 경계 개체 직접 주입 및 장애물 우회 회귀 확인 권장. 차단 사항 없음. 독립 리뷰·커밋·게시·병합 미실시.
