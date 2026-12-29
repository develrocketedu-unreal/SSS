# Wraith 성장 HUD 연결과 웨이브 적 클래스 통일

- wraith-growth-hud-larvae / Codex / 2026-12-29 / 로컬 저장 및 PIE 확인 완료. 목표는 실제 플레이어의 성장 상태 표시와 세 웨이브의 Larvae 클래스 통일이다.
- Gameplay·UI·공유 데이터. AGENTS.md, [성장 컴포넌트](2026-12-29_growth-component-binding_codex.md), [오브 드롭 비교](2026-12-29_larvae-xp-drop-comparison_codex.md), BP_GrowthCharacter 그래프 참고. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel, Unreal MCP 사용 가능. Python·Blueprint DSL·PIE 사용.
- Git feature/mass-enemy d5685d017f46f7096af7a07a98c6920c962dd5fa, origin/main edf78c11ed45483a196df119810541e9ba406692. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38 기준. 두 파일 모두 현재 작업공간 체크아웃 확인, 변경 changeset 미게시.

## 변경 내용

- Content/Game/Characters/BP_WraithCharacter.uasset을 체크아웃했다. 로컬 PlayerController가 조종을 시작하면 WBP_GrowthHUD를 생성하고 부모 BP의 Growth를 위젯에 전달한 뒤 ZOrder 10으로 추가한다. 기존 참조를 제거한 뒤 생성하며 조종 해제 시 화면에서 제거하고 WraithGrowthHUD 참조를 비운다. 자식의 GrowthHUD와 이름 충돌을 피했다.
- Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset은 이미 체크아웃된 로컬 작업본에서 1~3웨이브의 EnemyClass만 BP_GrowthEnemy에서 BP_TestEnemy_Larvae로 변경했다. Use Mass, 오브 및 XP 10·50·50을 비롯한 나머지 값은 유지했다.
- HUD는 WBP_GrowthHUD로 해석했다. 별도 WBP_AugmentSelection, 테스트 키, 자식의 Growth_0 및 기존 조종 이벤트는 수정하지 않았다. 기존 C++ 로컬 변경과 미저장 BP_YakuzaGameMode도 보존했다.

## 검증

- 위젯 내부의 Append 노드 DSL 읽기와 기존 호출 형태의 위젯 생성 시도는 도구 제약으로 실패했다. 지원되는 CreateWidget 노드로 연결하고 BP 컴파일 및 두 대상만 저장했다. 위젯 원본 변경 없음.
- TestLevel PIE에서 BP_WraithCharacter의 HUD 1개, 소유 플레이어 및 Growth 참조 일치. LV. 1, 0 / 100에서 임시 XP 30 지급 후 30 / 100 표시. 조종 해제 시 0개, 재조종 시 1개 및 30 / 100 유지 확인. PIE 종료 뒤 기존 미저장 게임 모드만 남았다.
- 웨이브 세 구조체의 내보낸 텍스트를 비교해 클래스 경로만 변경됐음을 확인했다. 저장 후 Asset Registry에서 HUD와 Larvae, 오브, 인스턴스 제공자 참조 및 BP_GrowthEnemy 참조 제거 확인. Mass가 켜져 있어 Actor BP 자체를 스폰하지 않는다.
- 자식 테스트 캐릭터의 별도 PIE, 증강 선택, 전체 스테이지 완주 및 Cook은 미검증이다. C++ 변경이 없어 재빌드하지 않았다.

## 인계 및 후속 작업

현재 소스와 cs38 위의 두 변경 애셋을 함께 검토한다. Actor로 전환할 경우 부모 Larvae에 별도 XP 드롭 설정이 필요하다. 복구 시 Wraith의 이번 HUD 연결과 변수를 제거하고 웨이브 세 클래스만 BP_GrowthEnemy로 복원해 기존 편집을 보존한다. 독립 리뷰·체크인·병합 미실시. 검토와 통합 후 예약 인계 필요.
