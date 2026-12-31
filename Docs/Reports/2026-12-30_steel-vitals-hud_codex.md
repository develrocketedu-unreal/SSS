# SSS 체력 HUD 적용 및 브랜치 정정

- Steel Vitals HUD, Codex, 2026-12-30. 원본 프로젝트의 체력 BP에 표시 계층을 연결하고 TestLevel에서 생성과 GAS 바인딩을 검증했다. 화면 검수는 미완료다.
- Input / Presentation, Gameplay, Shared. AGENTS.md, 2026-12-29_wraith-growth-hud-larvae_codex.md 및 기존 체력 위젯 계약 참고.
- UE 5.9.0. Unreal MCP 미등록으로 조회 호출 불가. 엔진 CLI와 로컬 파일로 확인했다.
- 최초 관통 브랜치 8230f5b에서 이번 소스 변경을 회수하고 깨끗한 소스 상태를 확인했다. 사용자 지시로 feature/combat-hud d433b47에서만 재적용했다. main 978ba9f. UVCS 셀렉터 /main. cm 설정 접근 제한으로 서버 리비전, pending 및 잠금 미확인.

## 변경 내용

- PlayerVitalsWidget.h/.cpp에 NativePaint, 프레임 로드, 피격과 회복 잔상 및 저체력 경고 추가. GAS와 기존 BP 이벤트 유지.
- ProjectYakuzaPlayerController.h/.cpp에서 로컬 플레이어별 WBP_PlayerVitals 생성 및 종료 시 해제. BP 파일 직접 변경 없음.
- ProjectYakuza.Build.cs에 UFS 프레임 및 에디터 전용 테스트 의존성 추가. Content/UI/Vitals/Frame.png는 Git과 별개인 신규 로컬 파일. SteelVitalsTests.cpp에 GAS 및 PIE 검사 추가.

## 검증

- UE 5.9 ProjectYakuzaEditor Win64 Development 성공. Fab 의존성 경고 및 UBA 캐시 저장 일부 실패. Saved/Logs/SSSVitalsHUDBuild.log 참고.
- Saved/Logs/SteelVitalsHUDRun.log 기준 Growth 81개와 UI.Vitals 1개 모두 성공. TestLevel NullRHI PIE에서 BP_WraithCharacter, WBP_PlayerVitals 1개, 소유자 및 ASC 일치, 클릭 통과, HP 100/100 확인.
- 자동화 경고 2건은 GameplayCue 경로와 BP_GrowthCharacter의 Growth 이름 충돌. 시작 시 Condition failed 14줄과 DDC 메모리 대체는 별도. 관통 브랜치 결과는 제외했다.

## 인계 및 후속 작업

- 그래픽 PIE에서 기존 경험치 표시와의 위치 중첩, 폰트, 피해 연출 확인 필요. Cook, 실전 가독성, 독립 리뷰 및 통합 미검증.
- 소스와 위 경로 PNG가 모두 필요하다. 다른 PC에서는 UVCS에 별도 반영 후 수신해야 한다. 복구 시 이번 컨트롤러 연결과 위젯 표시 계층, 빌드 규칙, 신규 검사와 프레임만 분리한다. 미커밋 변경은 브랜치 전환 시 따라갈 수 있다.
- 커밋, 푸시, 체크인, 병합 없음.
