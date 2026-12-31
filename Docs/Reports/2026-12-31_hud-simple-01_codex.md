# HUD-Simple-01 기본 전투 표시
2026-12-31 Codex / Input Presentation / 구현 및 로컬 검증. AGENTS.md, 2026-12-30_steel-vitals-hud_codex.md, 2026-12-30_hud-movie-06_codex.md 참고.
UE 5.9 feature/combat-hud 9e25920, main 978ba9f, origin/main 95fbb65. Unreal MCP 미등록, 별도 PIE MCP 8000 바인딩 실패. UVCS 클라이언트 설정 접근 불가로 리비전과 pending 미확인. Content 및 BP 변경 없음.
PlayerVitalsWidget.cpp/h 및 CombatHUD.cpp에서 기존 XP 숨김과 장식 로드를 제거하고 GAS 체력과 ShowSkill 상태를 단순 표시한다. 증강 소스와 기존 미커밋 변경 보존. 별도 active-skills 브랜치의 실제 슬롯 연동 미검증. 이 브랜치에서는 스킬 공급자가 없어 기본 잠금이다.
SteelVitalsTests.cpp 캡처 검증 변경. UBT Win64 Development 성공, Fab 의존성 및 UBA 결과 저장 경고. TestLevel D3D11 오프스크린 PIE에서 Growth와 UI.Vitals 총 82/82 성공. Saved/Logs/SimpleHud.log. 자동화 경고 2줄은 GameplayCue 경로와 BP_GrowthCharacter Growth 이름 충돌. 시작 시 Condition failed 14줄 원인 미확정, MachineId 저장 4줄, DDC 쓰기와 HTTP/MCP 오류 3줄. 메모리 캐시로 실행.
Saved/VitalsPIE.png, VitalsDamage.png 확인. GAS 수치 직접 변경, 스킬과 보스 및 회피는 테스트 입력. 실제 타격 및 여러 화면비 미검증. 복구는 Saved/HudBeforeSimple-20261231162903의 동일 파일 4개 대조 후 재빌드. 커밋, 체크인, 독립 리뷰 및 main 반영 없음.
