# 기존 TestLevel 웨이브 연결
- wave-testlevel / Codex / 2026-12-28 / 로컬 완료. 목표는 개인 맵과 전용 폴더 제거, TestLevel 3웨이브 실행 확인.
- Gameplay·Art/TA·Shared. AGENTS.md, [이전 웨이브 구현](2026-12-28_wave-system_codex.md), [기존 맵](2026-12-17_testlevel-flat-ground_codex.md). 이슈·PR 없음.
- UE 5.9 ProjectYakuza MCP 정상. 시작 시 L_WaveTest, PIE 꺼짐, 미저장 변경 없음.
- feature/wave-system 및 origin/main caaf618390b0f33d91036bd14aae765b53c52882 + 기존 로컬 웨이브 코드. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs29.

## 변경 내용
- Content/Game/Levels/TestLevel.umap을 ProjectYakuza 작업공간에서 체크아웃하고 저장했다. 별도 독점 잠금 기록은 확인되지 않았다. 기존 BP_EnemySpawner 자동 시작을 끄고 CombatDirector 1개에 해당 인스턴스와 Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset을 지정했다. 자동 전투 시작, 기존 위치 설정과 90초 데이터 유지.
- 참조 없는 Content/Game/Developers/Yasasayi/L_WaveTest.umap 삭제. 에디터 삭제 후 남은 UVCS 추가 대기를 취소하고 잔여 파일과 빈 Yasasayi 및 Developers 폴더를 제거했다. 기존 공유 BP, 코드, 설정, 타인 private 파일은 수정하지 않았다.

## 검증
- TestLevel PIE 시작 후 시간 배율 5 적용. 2.73초 1웨이브 2마리, 34.28초 2웨이브 38마리, 65.78초 3웨이브 100마리, 90.02초 Completed 확인 후 PIE 종료.
- MCP에서 데이터 참조자가 TestLevel 하나임을 확인했다. 맵 미저장 변경 없음. 개인 맵 및 폴더 부재를 MCP·디스크·UVCS로 확인했다. git diff --check 통과. 맵 연결만 변경해 재빌드·Cook 및 1000마리 부하 재측정은 미실시.

## 인계 및 후속 작업
- 웨이브 소스 → Editor 빌드 → TestLevel과 DA_TestStage_Waves 동시 적용 → 통합 PIE 순서. 공유 맵 독립 검토 및 체크인·병합 미반영. 승인 후 담당자가 인계 및 체크아웃 정리. 복구 시 cs29 TestLevel로 되돌려 독립 스폰을 복원한다. 개인 맵은 미게시였으며 필요 시 이전 보고서의 설정으로 재구성한다.
