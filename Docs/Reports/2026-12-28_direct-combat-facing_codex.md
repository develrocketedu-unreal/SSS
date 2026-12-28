# 전투 조준 회전 보간 제거
- direct-combat-facing / Codex / 2026-12-28 / 목표는 대상을 획득하거나 바꿀 때와 같은 적이 이동할 때 모두 즉시 수평 방향을 맞추는 것이다.
- Gameplay·Input/Presentation. AGENTS.md, [이전 대상 전환 검증](2026-12-28_instant-target-facing_codex.md), [비전투 이동 회전](2026-12-22_smooth-held-click-turning_codex.md). 이전 보고서의 동일 대상 보간 정책은 이번 요청으로 변경됐다. 게시 PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel. Git feature/wraith-fire-animation HEAD 및 origin/main beab41692d8e16caea562740ac59df015777e41e + 이전 미커밋 변경. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs32 + 애니메이션 pending.

## 변경 내용
- Source/ProjectYakuza의 Public/Character/ProjectYakuzaCharacter.h, Private/Character/ProjectYakuzaCharacter.cpp에서 CombatRotationSpeed, 보간 및 즉시 회전 분기를 제거했다. 대상 획득 이벤트와 Tick이 동일한 UpdateCombatRotation을 호출한다. 타깃 확정 직후 첫 발사를 위해 동기 통지 경로를 유지한다.
- 비전투 이동 회전과 발사 규칙, AnimBP 및 Config는 이번 변경에서 건드리지 않았다.
- 기존 ProjectYakuza 작업공간에서 체크아웃한 Content/Game/Characters/BP_WraithCharacter.uasset을 승인 후 재저장했다. 별도 독점 잠금 소유자는 미확인이다. 이전 BP 속도 약 178.495°/초와 설정 직렬화를 제거했고 ABP_Wraith 및 GA_BasicFire_Player 연결은 유지했다.

## 검증
- 로컬 구현 및 PIE 확인 완료. Unreal MCP로 재시작 전후 프로젝트와 TestLevel 확인. 사용자 승인 후 정상 종료, UE 5.9 Win64 Development Editor 일반 빌드 성공. 기존 Fab 플러그인 의존성 경고가 있다. BP_WraithCharacter 컴파일 성공, 패키지에 CombatRotationSpeed 문자열 없음. git diff --check 통과.
- TestLevel PIE에서 적 이동과 추가 스폰을 멈추고 플레이어 기준 -X 850cm의 적을 첫 조준한 뒤 +X 적을 1300cm에서 400cm로 옮겨 타깃 교체를 유도했다. 첫 조준과 교체 시 각각 Yaw 180°, 0°로 조준 오차 0°. 두 시점 모두 사격 몽타주 활성 확인.
- 같은 두 번째 적을 +Y, -X, -Y 각 400cm로 옮겨 프레임 카운터가 1씩 증가한 시점마다 Yaw 90°, 180°, -90°와 오차 0°를 확인했다. 이전에는 90° 이동 후 0.15초 동안 약 27°만 회전했다. 범위 이탈과 공격 종료 후 이동 방향 회전 복귀 확인. 테스트 배치는 저장하지 않고 PIE를 종료했다.
- 실제 우클릭 조작 전체 회귀, 고속 이동 시 시각적 떨림 및 Cook·패키지 검증은 미실시다.

## 인계 및 후속 작업
- 사격 애니메이션 작업과 함께 소스 → 일반 빌드 → 호환 BP 적용 후 통합 확인. 이번 변경만 복구하려면 직전 대상 전환 방식과 BP의 기존 속도 설정을 함께 복원하고 나머지 미커밋 변경은 보존한다. 독립 검토 및 Git 커밋·UVCS 체크인·병합 미실시.
