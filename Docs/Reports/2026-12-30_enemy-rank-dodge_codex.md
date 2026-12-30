# 적 등급과 회피 시 일반 적 통과

- 작업 ID `enemy-rank-dodge` · Codex · 2026-12-30 · 로컬 구현 및 검증 완료, 미게시
- 회피 중 Normal만 통과하고 Elite, MiniBoss, Boss와 평소의 이동 충돌을 유지한다. Gameplay · Shared / Integration 작업이다. 별도 이슈·PR 없음.
- [프로젝트 지침](../../AGENTS.md), [회피](2026-12-30_player-dodge_codex.md), [무적과 잔상](2026-12-30_dodge-afterimages_codex.md), [Mass 충돌](2026-12-29_mass-player-collision_codex.md), UE 5.9의 PrimitiveComponent, BodyInstance와 Chaos 필터 구현을 대조했다.
- Unreal MCP에서 UE 5.9.0-61469031 ProjectYakuza TestLevel을 확인했다. 미저장 작업 없이 정상 종료하고 일반 빌드 후 재실행해 재연결했다.
- Git `feature/player-dodge` HEAD `9d52b00906d84110d0706c04f2adbee5cc45a5c3`, origin/main `978ba9f552e4cf7eeb89227bb536bf8f5e465410`. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` /main changeset 48과 이전 회피 애셋 대기본을 사용했다.

## 변경 내용

- EnemyRank.h에 공용 등급과 Normal 전용 통과 규칙을 정의했다. MassEnemyData의 EnemyRank를 생성 시 MassEnemySubsystem이 EnemySimulationFragment로 복사한다. Actor는 EnemyCharacter 클래스 기본값을 사용한다. 기존 데이터는 Normal이다.
- StageWaveData의 보스 이벤트가 최종 여부에 따라 등급을 결정한다. CombatManager와 EnemySpawner가 BeginPlay 전에 해당 값을 지정한다. 등급만 변경해도 웨이브 승리 조건이나 보스 이벤트 등록은 달라지지 않는다.
- EnemyCharacter의 Normal 캡슐에 이동 쿼리용 마스크 bit 0을 지정했다. GA_Dodge가 발동 확정 후 플레이어 이동에서 해당 비트를 제외하고 종료 시 자신이 추가한 비트만 제거한다. YakuzaPlayerMovementComponent도 같은 기준으로 Mass 후보를 건너뛴다. 다른 Pawn과 지형의 충돌 설정은 유지한다. 향후 다른 필터에 같은 비트를 할당하지 않아야 한다.
- MassEnemyTests에 DodgeEnemyRank 검사를 추가했다. 첫 빌드에서 AugmentTests.cpp의 불완전 타입 오류가 발생해 직접 사용하는 EnemySimulationFragment 헤더를 포함했다. 애셋과 Config 변경, 신규 예약과 체크인은 없다.

## 검증

- Win64 Development Editor 일반 빌드와 git diff --check 통과. 기존 Fab 플러그인 의존성 및 Git의 GA_Dodge 줄바꿈 안내가 있었다. ProjectYakuza.Wave 자동 검사 8건 모두 통과했다.
- MCP에서 기존 DA_Enemy_Larvae 등급은 Normal이었다. TestLevel 단독 PIE에서 임시 웨이브와 적 데이터로 약 150cm 앞에 한 마리를 생성해 IA_Dodge 입력을 주입했다. 관찰을 위해 시간 배율 0.16을 사용하고 적의 이동을 제한했다.
- Mass Normal과 Actor Normal은 약 300.15cm 이동했다. Mass Elite, MiniBoss, Boss는 시작점에서 각각 약 71.5, 73.6, 67.0cm 이동 후 막혔다. 기본값 Normal인 Actor를 중간 및 최종 보스 이벤트로 각각 생성해 등급을 조회했고 이동 거리는 66.6, 73.8cm였다.
- 통과 후 반대 방향으로 일반 이동을 입력했다. 두 방식 모두 적 반대편에서 시작점 기준 약 233cm 지점에 다시 막혔다. PIE 종료 후 미저장 맵과 콘텐츠가 없었다.
- Actor Elite 개별 BP, 대규모 혼합 대열, 적과 겹친 채 회피 취소, 패키지 검증은 미실시다.

## 인계 및 후속 작업

- 기존 회피 애셋 조합을 유지한 채 소스를 빌드하고 에디터를 다시 열면 된다. 복구할 때는 이번 변경만 분리해 기준 HEAD의 코드로 되돌리고 신규 EnemyRank.h를 제외한 뒤 재빌드한다. 기존 UVCS 대기본과 개인 BS는 보존한다.
- 독립 검토, 커밋, 게시 및 병합은 남아 있다.
