# CombatManager 이름 변경
- combat-manager-rename / Codex / 2026-12-28 / 로컬 완료. 기존 배치와 웨이브 설정을 보존하며 클래스 및 인스턴스 이름을 변경했다.
- Gameplay·Shared·TA, AGENTS.md, [웨이브 구현](2026-12-28_wave-system_codex.md), [맵 연결](2026-12-28_wave-testlevel_codex.md). 이슈·PR 없음.
- UE 5.9 ProjectYakuza에서 종료 전과 재실행 후 MCP로 TestLevel 확인. 승인 후 미저장 변경 없이 정상 종료했다.
- Git feature/wave-system HEAD 및 origin/main caaf618390b0f33d91036bd14aae765b53c52882 + 기존 미커밋 구현. UVCS ProjectYakuza/ProjectYakuza /main cs29 + 기존 로컬 변경.

## 변경 내용
- Source/ProjectYakuza의 Public·Private/Combat/Wave/CombatDirector.h·cpp를 CombatManager.h·cpp로 변경했다. ACombatManager와 Combat/Enemy/EnemySpawner.h·cpp의 참조, ClaimForManager, ReleaseManager, ActiveManager 이름을 맞췄다.
- Config/DefaultEngine.ini의 ClassRedirects로 이전 클래스 참조를 지원한다. 기존 체크아웃 중인 Content/Game/Levels/TestLevel.umap에서 액터를 유지하고 라벨과 인스턴스명을 CombatManager 및 CombatManager_0으로 변경했다. 별도 독점 잠금 소유자 미확인. 기존 데이터 및 BP 파일 변경 없음.

## 검증
- git diff --check, ProjectYakuzaEditor Win64 Development 일반 빌드, ProjectYakuza.Wave.DataAndBudget, BP_EnemySpawner 컴파일 통과. 기존 맵이 리다이렉트로 새 클래스를 로드하고 스포너 및 DA_TestStage_Waves를 유지하는 것을 확인했다. 저장 후 맵에서 이전 이름 문자열 미검출.
- PIE에서 시작 후 시간 배율 6 적용. 1→2→3웨이브, 65.05초 100마리, 90.02초 Completed. 종료 후 맵과 콘텐츠 미저장 변경 없음. 명칭 변경 범위여서 Cook 및 부하 재검증 미실시.

## 인계 및 후속 작업
- 변경 소스·Config 적용 → 일반 빌드 → 호환 TestLevel과 데이터 수신 → PIE. 복구 시 기존 액터명과 클래스, 스포너 참조, 맵을 같은 조합으로 되돌린다. 기존 미커밋 작업 보존 필요. 고위험 변경 독립 검토 2명 및 승인 후 통합과 체크아웃 정리 필요. 커밋·체크인·병합 미반영.
