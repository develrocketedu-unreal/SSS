# HUD-Art-03 전투 HUD 원화 적용

- 2026-12-30 Codex. 표시 계층. AGENTS.md 및 2026-12-30_hud-metal-02_codex.md 참고.
- UE 5.9.0, feature/combat-hud 9e25920, 로컬 main 978ba9f. Unreal MCP 미등록으로 에디터 CLI 사용. 기존 로컬 에셋 사용. UVCS 리비전 미확인.
- 기준은 폐허 옥상 전투 시안. 하단 중앙 네 슬롯을 시안 비율에서 약 20% 축소하고 체력과 상단 경험치, 보스와 좌우 보유 효과의 실루엣을 맞춘다. 전투 배경은 적용 범위에서 제외.

## 변경과 연동

- 신규 Content/UI/Vitals/Skills.png 및 Badges.png는 생성 원화 8종을 담은 두 장으로 5,044,542바이트. Git 제외 대상이라 별도로 에셋 인계 필요. 기존 Frame.png도 필요하다. ProjectYakuza.Build.cs에 UFS 스테이징 등록. 패키징 자체는 미검증.
- PlayerVitalsWidget.h/.cpp에서 원화를 위젯 단위로 로드한다. CombatHUD.cpp에서 칸별 UV, 잠금문 좌우 개방, 원형 재사용 대기시간, 보유 효과 및 총열 표시를 처리한다. 표시 API와 성장 이벤트 유지. 공용 BP 수정 없음.
- 독립 TestLevel D3D11 RenderOffscreen, 메모리 DDC, CaptureVitalsHUD. 실제 체력 속성 변경과 경험치 및 증강 선택을 사용한다. 스킬, 보스, 회피와 다중 배지 예시는 테스트 입력이다. 실전 웨이브 및 전 해상도 검증 제외.
- 첫 빌드에서 배지 참조 오류 수정. 첫 PIE 82개 성공 후 원형 배지 외곽 이음새를 둥근 브러시로 교체했다. 

## 최종 확인

20시 11분 에디터 빌드 성공, 성장 및 UI.Vitals 82개 통과, 실패 0, 자동화 경고 10줄과 시작 단계 LogAutomationTest 오류 14줄 별도. Saved/Logs/CombatHudVisual.log, Saved/VitalsCritical.png와 VitalsOwned.png 확인. R 잠금 및 해제, W 원호, 복합 장갑 적용 14/120 확인. 1013×550에서 좌상단 아이콘의 사각 바탕이 일부 보임. git diff --check 성공. C 여유 39,839,989,760바이트.
복구 시 위 네 소스 파일의 이번 변경만 역적용하고 전용 PNG 두 장만 분리한다. 이전 미커밋 작업은 보존한다. 공급자 연동 및 실전 검증 후 에셋 동기화 필요. 커밋, 체크인, 푸시, 독립 검토 없음.