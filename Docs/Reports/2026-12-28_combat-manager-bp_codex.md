# 웨이브 스폰 통합 및 BP_CombatManager 배치
- combat-manager-bp / Codex / 2026-12-28 / 로컬 완료. 독립 설정 제거와 BP 교체 후 기존 웨이브 진행 확인.
- Gameplay·Shared·TA / AGENTS.md, [이전 작업](2026-12-28_combat-manager-rename_codex.md). 선행 PR #9 병합 후 사용자 지정으로 feature/wave-system 유지.
- Git HEAD 81aa6383a1507547633d9a375d57e6410716023c, origin/main e4fdb76a038630f04286372343ddf3414a08adbd와 시작 시 파일 차이 없음. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs30. 원격 cs31은 별도 성장 데이터·캐릭터 변경이며 이번 조합에 미적용.
- UE 5.9 ProjectYakuza TestLevel MCP 정상. 승인 후 기존 미저장 웨이브 데이터 저장, 정상 종료 및 재실행, MCP 재연결.

## 변경 내용
- Source/ProjectYakuza의 Public·Private/Combat/Enemy/EnemySpawner.h·cpp에서 EnemyClass, SpawnInterval, MaxAliveEnemies, bAutoStartSpawning, StartSpawning/StopSpawning과 타이머 제거. 기존 호출자 조사 후 승인된 API 변경이다. 권한 및 제어권 확인 후 매니저가 선택한 클래스만 생성한다. 위치 검사와 1000마리 안전 상한 유지.
- Content/Game/Actors/BP_CombatManager.uasset 신규 추가. ACombatManager 자식이며 기존 스테이지 데이터를 기본값으로 갖는다. Content/Game/Levels/TestLevel.umap의 네이티브 액터를 해당 BP 하나로 교체하고 기존 BP_EnemySpawner 인스턴스 연결.
- Content/Game/Actors/BP_EnemySpawner.uasset 컴파일 및 저장으로 이전 적 클래스 참조 제거. Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset은 사용자 미저장 변경을 그대로 저장했다. 1웨이브 BP_TestEnemy, 2·3웨이브 BP_GrowthEnemy. 맵 및 기존 두 애셋은 ProjectYakuza 작업공간 체크아웃 확인, 별도 독점 잠금 소유자는 미확인.

## 검증
- UE 5.9 Win64 Development Editor 빌드, ProjectYakuza.Wave.DataAndBudget, 두 BP 컴파일, git diff --check 통과. MCP에서 TestLevel → BP_CombatManager → DA_TestStage_Waves 참조 확인.
- 초기 PIE 검증 스크립트의 에디터 전용 조회에서 LogUtils 오류 발생. 해당 조회를 제외하고 게임 월드에서 재검증했다. 시작 후 배율 6으로 2.73초 2마리, 33.95초 36마리, 65.21초 100마리, 90.04초 Completed. 별도 PIE에서 자동 공격과 전투 중단 후 3.1초간 시간과 생존 수 2 유지. PIE 종료.
- Cook·패키지 및 1000마리 재측정 미실시. 이번 검증은 BP 교체와 스폰 제어 경로에 집중했다.

## 인계 및 후속 작업
- 소스 적용 및 빌드 후 호환 BP와 맵, 데이터 적용. 외부 소비자는 매니저 StartCombat/StopCombat 사용. cs31 조합 검증 및 독립 리뷰 2인 필요. Git 커밋과 UVCS 체크인 미반영.
- 복구 시 이전 스포너 소스와 cs30 맵·스포너 BP를 함께 복구하고 신규 BP를 제외한다. 사용자 웨이브 데이터와 기존 private 파일은 보존한다.
