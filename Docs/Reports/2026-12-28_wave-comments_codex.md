# 웨이브 코드 주석 정리
- wave-comments / Codex / 2026-12-28 / 완료. 웨이브 구현의 주요 규칙을 짧은 한국어 주석으로 설명하고 실행 코드를 보존했다.
- Gameplay·Shared / AGENTS.md, [웨이브 구현](2026-12-28_wave-system_codex.md), [맵 연결](2026-12-28_wave-testlevel_codex.md). 연결 이슈·PR 없음.
- UE 5.9 ProjectYakuza MCP 정상, TestLevel 조회 성공. Git feature/wave-system 및 origin/main caaf618390b0f33d91036bd14aae765b53c52882와 기존 미커밋 변경, UVCS ProjectYakuza/ProjectYakuza /main cs29 기준.

## 변경 내용
- Source/ProjectYakuza의 EnemyCharacter, EnemySpawner, CombatDirector, StageWaveData 헤더·구현과 WaveSpawnBudget.h, WaveSystemTests.cpp에 스폰 제어권, 예산, 가중치, 보스 사망 판정 및 테스트 의도를 설명했다.
- 실행 로직·공용 API·설정·애셋 및 잠금 변경 없음.

## 검증
- 변경 전후 10개 파일에서 독립 줄 주석만 제외하고 본문 일치 확인. 저장 내용 재확인 및 git diff --check 통과. 주석만 변경해 빌드·PIE는 재실행하지 않았다.

## 인계 및 후속 작업
- 별도 적용 순서나 차단 사항 없음. 필요 시 이번 주석만 되돌리고 기존 미커밋 구현은 유지한다. 커밋·체크인·독립 리뷰 미실시.
