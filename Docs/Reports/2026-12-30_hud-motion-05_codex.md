# HUD-Motion-05 스킬과 병렬 총열 64프레임
2026-12-30 Codex, 표시 계층. AGENTS.md 및 2026-12-30_hud-emblem-04_codex.md 참고. UE 5.9.0, feature/combat-hud 9e25920, main 978ba9f. Unreal MCP 미등록, CLI로 검증. 로컬 사본 에셋으로 UVCS 리비전 미확인.

## 목표 및 구현
기존 카드의 8×8, 160px, 32fps 규격을 맞춘다. Tools/HUD/Motion64.cjs로 Content/UI/Vitals/Motion_*.png 다섯 장과 Saved/Motion64.png 미리보기를 생성했다. 실행 시 같은 이름의 파일을 덮어쓴다. 전기 방전, 불씨, 중력 회전, 충격파, 교차 점화. 게임 PNG 합계 6,572,472바이트. RGBA8 5장 압축 해제 시 약 31.25MiB이며 런타임 총 메모리는 측정하지 않았다.
PlayerVitalsWidget.cpp, AugmentCardWidget.h/.cpp, AugmentEmblem.h, CombatHUD.cpp에서 약한 참조 캐시와 위젯 소유 참조로 재사용하고 같은 UV와 시간 기준을 사용한다. ProjectYakuza.Build.cs에 UFS 등록. SteelVitalsTests.cpp 그래픽 검사에 다섯 시트 로드 확인 추가. 공용 BP 수정 없음.

## 확인
20시 33분 D3D11 오프스크린 TestLevel, 메모리 DDC, CaptureVitalsHUD. 빌드 성공, 성장 및 UI.Vitals 82개 성공, 실패 0. 자동화 경고 2줄과 시작 단계 LogAutomationTest 오류 14줄 별도. Saved/Logs/CombatHudVisual.log, VitalsCritical, VitalsCards, VitalsOwned 캡처에서 슬롯 및 병렬 총열 확인. 디스크에서 각 시트 64개 고유 칸 확인, APNG 64프레임 1/32초 확인. git diff --check 통과. 스킬과 무기 개조 보유 예시 주입, 실제 스킬 사용과 실전 웨이브, 패키징, PIE 전체 프레임 영상 미검증.

## 인계
신규 PNG는 Git 제외로 별도 에셋 인계 필요. 기존 Frame.png, Skills.png 유지. 복구 시 이번 소스 변경분과 신규 시트만 분리하며 기존 미커밋 작업은 보존한다. 독립 검토, 커밋, 푸시, 체크인 없음.