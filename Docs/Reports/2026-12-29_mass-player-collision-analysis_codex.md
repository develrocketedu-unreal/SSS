# 플레이어와 Mass 적의 이동 차단 분석

- mass-player-collision-analysis / Codex / 2026-12-29 / 분석 완료. 목표 및 완료 조건은 이동 방향별 검사와 물리 차단 누락 원인 확인이다.
- Gameplay·Shared. AGENTS.md, [Mass 전환](2026-12-28_mass-enemy-refactor_codex.md), [인스턴스 표현](2026-12-29_mass-larvae-animation_codex.md) 참고. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel, Unreal MCP 사용 가능. 에디터와 BP 기본값 조회.
- feature/mass-enemy 2cf7ebf5ca2f069955869477a09f81e195e3c106, origin/main 055a45ce01b80a4103ca4699a13f247ce5a9f514. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38.

## 변경 내용

분석 문서만 추가. 소스·공용 계약·애셋·예약 변경 없음. 관련 소비자는 플레이어 CharacterMovement와 Mass 추적, 투사체다.

## 검증

- BP_WraithCharacter 캡슐 기본값은 반경 42cm, Pawn, QueryAndPhysics, Pawn Block이다.
- EnemyChaseProcessor.cpp는 플레이어 반경과 여유 거리를 빼고 접근을 멈춘다. 적 이동 방향에는 Pawn 스윕과 이웃 간 제한이 있다. 이미 겹친 플레이어를 밀어내지는 않는다.
- MassEnemySubsystem.cpp는 개별 표시 메시의 충돌을 끈다. EnemyAnimationProcessor.cpp의 인스턴스 표현에도 적별 차단 캡슐을 만들지 않는다. 투사체용 Sweep과 공간 조회 Visit은 플레이어 이동에 연결되지 않았다.
- 코드 및 BP 기본값을 확인했다. 분석 범위여서 PIE 관통 재현, 빌드와 성능 검사는 미실시다.

## 인계 및 후속 작업

플레이어 관통을 막는 것이 목표라면 기존 공간 인덱스로 이동 구간 후보를 구하고 양쪽 캡슐 크기를 반영해 최초 접촉에서 이동을 제한하고 접선으로 미끄러지도록 구현하는 방안을 권장한다. 초기 겹침, 벽 끼임, 포위, 저프레임 및 1,000마리 부하를 검증한다. 접촉 피해는 별도 게임 규칙으로 이번 분석에서 가정하지 않았다. 차단 사항·소스 적용 순서·복구·수동 조치 없음. 독립 리뷰·게시 미실시.
