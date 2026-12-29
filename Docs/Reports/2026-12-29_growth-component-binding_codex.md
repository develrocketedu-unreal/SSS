# 성장 컴포넌트 연결 확인

- growth-component-binding / Codex / 2026-12-29 / 분석 완료. 두 캐릭터 BP의 직접 추가·상속 여부, 데이터와 소비자 확인.
- Gameplay·UI. AGENTS.md, [Mass 전환](2026-12-28_mass-enemy-refactor_codex.md), GrowthComponent.h, XPOrb.cpp, AugmentSelectionWidget.cpp 참조. 별도 이슈·PR 없음.
- Unreal MCP 사용 가능. UE 5.9.0-61469031 ProjectYakuza TestLevel 에디터에서 읽기 전용 확인.
- feature/mass-enemy d5685d017f46f7096af7a07a98c6920c962dd5fa, origin/main edf78c11ed45483a196df119810541e9ba406692, UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38.

## 변경 내용

분석 문서만 추가했다. 소스·공용 계약·애셋·잠금 변경 없음.

## 검증

- Asset Registry와 SubobjectDataSubsystem으로 부모 클래스와 컴포넌트 템플릿을 확인했다. /Game/Game/Characters/BP_WraithCharacter는 AProjectYakuzaCharacter를 상속하며 Growth를 직접 추가했다.
- /Game/Game/Gameplay/Growth/Tests/BP_GrowthCharacter는 BP_WraithCharacter를 상속한다. Growth는 상속된 항목이고 Growth_0는 자식에 직접 추가된 별도 UGrowthComponent다. 두 항목에서 읽은 LevelTable, AugmentTable, AugmentRateTable은 부모와 동일하게 /Game/Game/Gameplay/Growth/Data 아래 DT_Level, DT_Augment, CT_AugmentRate를 가리킨다.
- TestLevel의 BP_YakuzaGameMode 기본 Pawn은 현재 에디터에서 BP_WraithCharacter다. 게임 모드는 이미 미저장 상태여서 디스크 저장값과 일치하는지는 확인하지 않았다.
- Source/ProjectYakuza/Private/Growth/XPOrb.cpp 182·195행과 UI/AugmentSelectionWidget.cpp 69행은 클래스 기준으로 한 개를 조회한다. Tests/Growth/XPOrbTests.cpp는 자식 BP를 로드한다. PIE에서 자식의 실제 선택 인스턴스와 BP 그래프의 명시적 참조는 미검증이다.

## 인계 및 후속 작업

테스트 캐릭터에서 상태가 나뉠 수 있으므로 정리 시 Growth_0를 직접 참조하는 그래프와 테스트를 먼저 확인한다. 중복 지급 여부는 이 조사만으로 판단할 수 없다. 코드·애셋 복구나 적용 순서 없음. 기존 미저장 작업을 유지했으며 독립 검토·게시 미실시.
