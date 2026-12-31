# HUD-Handoff-04 전투 HUD 로컬 보관

2026-12-31 Codex. 입력·표시 및 성장 연동 작업을 중단하고 현재 상태를 feature/combat-hud에 보관한다. 관련 이슈나 새 PR은 없다. 기준은 AGENTS.md와 [HUD-Combat-03](2026-12-31_hud-combat-03_codex.md)이다. 이전 시안과 녹화 보고서는 작업 당시의 기록이며 현재 위젯의 인수 기준은 HUD-Combat-03이다.

## 기준과 범위

- 작업 전 HEAD 9e25920, 원격 추적 브랜치 d433b47, origin/main 95fbb65, feature/active-skills 9d1a396. 커밋 범위는 전투 HUD 관련 소스·설정 13개와 작업 기록이다. 다른 브랜치 및 공용 에셋은 변경하지 않는다.
- UE 5.9. Unreal MCP 읽기 조회 결과 열린 에디터는 원본 SSS를 가리킨다. 전용 HUD 작업 트리와 달라 에디터를 조작하지 않았다.
- PlayerHUDComponent에서 위젯 수명을 관리한다. PlayerVitalsWidget은 GAS 체력과 스킬 상태를 갱신하고 GrowthSkillQuery에서 기존 지급 정보를 조회한다. 액티브 슬롯이 없는 브랜치에서는 잠금 상태다. 사용자 인터페이스 디자인 작업은 보류한다.

## 검증과 인계

- 로컬 소스·설정을 이전 검증용 인덱스와 비교해 차이 없음을 확인했다. 이전 UE 자동화는 단독 82개, 통합 사본 264개 통과했다. 이번에는 로컬 보관만 진행해 빌드·PIE를 반복하지 않았다. 패키징 및 독립 승인 리뷰는 미실시다.
- HUD와 별개로 공용 투사체 시각 프로필 클래스의 버전 차이가 남아 있다. 이전 로그와 검사 범위는 HUD-Combat-03을 참조한다.
- UVCS /main 원본의 리비전과 잠금은 미확인이다. Git에서 제외된 Content/Game/Gameplay/Growth/UI/WBP_PlayerVitals.uasset 수정본은 HUD 작업 트리에만 있다. SHA-256은 6AA0797E4886BA73EF41785C07AE9EB8C5352D928AE3169AAF688B517F22D553이다.
- 재개할 때 팀원 위젯과 BindWidget 계약을 대조하고 대응 에셋과 코드를 함께 적용한 뒤 에디터 빌드와 PIE를 확인한다. 에셋을 별도로 보존하기 전에는 작업 트리를 삭제하지 않는다. 이전 상태 비교에는 9e25920 및 Saved/HudCleanup-1231, Saved/HudFollowup의 작업 전 사본을 사용한다. 푸시·병합·PR·UVCS 체크인은 진행하지 않는다.
