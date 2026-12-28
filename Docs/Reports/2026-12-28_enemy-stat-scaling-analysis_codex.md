# 신규 스폰 적 능력치 증가 방식 분석
- enemy-stat-scaling-analysis / Codex / 2026-12-28 / 분석 완료. 웨이브와 시간 기준을 비교하고 초기화 제약을 확인했다. 구현은 요청 범위 밖이다.
- Gameplay·Shared / AGENTS.md, SSS_Wave_System_Codex_Implementation.md, [BP 연동](2026-12-28_combat-manager-bp_codex.md). 별도 이슈·PR 없음.
- UE 5.9 ProjectYakuza MCP에서 TestLevel, BP_CombatManager, 웨이브와 적 BP 기본값을 읽었다. PIE 중지 상태.
- Git feature/wave-system 81aa6383a1507547633d9a375d57e6410716023c 및 로컬 스포너 수정, origin/main e4fdb76a038630f04286372343ddf3414a08adbd. UVCS ProjectYakuza/ProjectYakuza /main cs31 + 기존 로컬 애셋 변경.

## 변경 내용
- 이 분석 문서만 추가했다. 소스·설정·애셋·잠금·공용 계약 변경 없음.
- 제안은 FWaveDefinition의 시작 배율을 CombatManager의 Elapsed로 다음 시작 배율까지 보간하고 신규 일반 적에게만 한 번 적용하는 방식이다. 마지막 구간은 기본 유지, 필요 시 종료 목표 추가. 보스는 별도 조정한다. 웨이브 구성과 무관한 전역 성장 규칙이 필요해지면 스테이지 곡선을 고려한다.

## 검증
- StageWaveData, CombatManager, EnemySpawner, EnemyCharacter, BaseCharacter, BaseAttributeSet 및 적 AI 참조를 확인했다. 90초 맵은 0/30/60초에 초당 1/5/15마리, 상한 20/50/100이다. 두 적 BP 기본 이동속도 180, 시작 능력 목록은 비어 있다.
- Health는 MaxHealth로 제한된다. 일반 SpawnActor 반환 전 BeginPlay의 초기 사망 판정이 있으므로 향후 초기화 시점 검토가 필요하다. AttackPower는 현재 공용 속성에 없다.
- 분석 전용으로 빌드·PIE·밸런스 측정 미실시. 제안 배율은 확정값이 아니다.

## 인계 및 후속 작업
- 구현 결정 후 기존 배율 1 호환, 경계 시각·일시정지·스폰 실패 재시도·사망 및 XP 중복·기존 적 보존·처치 시간과 상한 도달률을 검증한다. 적용·복구 및 별도 수동 작업은 해당 없음.
