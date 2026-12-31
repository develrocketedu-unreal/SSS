# 전투 HUD 통합 및 그래픽 PIE 검증

- HUD-Integration-01 / 2026-12-30 / Codex / 입력·표시
- 참고 문서 AGENTS.md, 2026-12-30_hud-visual-01_codex.md, 2026-12-30_steel-vitals-hud_codex.md
- feature/combat-hud 9e25920, 로컬 main 978ba9f. UE 5.9.0. Unreal MCP 미등록. 작업 폴더 SSS-combat-hud의 기존 로컬 에셋 사용. UVCS 리비전 미확인. 에셋 동기화와 체크인 없음.

## 목적과 판정 기준

기존 성장·체력 이벤트를 사용하고 같은 플레이어의 레벨 중복을 없앤다. 상단 경험치, 하단 독립 슬롯, 발밑 게이지, 보유 효과, 보스 및 증강 선택이 서로 가리지 않는지 TestLevel에서 확인한다. 소스 빌드와 성장 회귀, 렌더링 PIE를 분리해서 판정한다.

## 구현과 연동 조건

- PlayerVitalsWidget.h/.cpp 및 CombatHUD.cpp에서 기존 GAS 체력과 성장 컴포넌트를 사용한다. 플레이어 교체 시 이벤트를 해제하고 기존 경험치 위젯 표시 상태를 복구한다. GrowthComponent.h의 조회 함수 두 개로 소유 랭크와 행을 읽는다. 선택 수 변경 시 패시브와 무기 개조를 분류하고 보상은 제외한다.
- ShowSkill은 Q부터 0~3 순서로 문양, 남은 초, 전체 초를 받는다. 잠금에서 풀리는 순간 셔터가 열린다. ShowDodge는 현재 횟수, 최대 횟수와 다음 충전 비율을 받는다. ShowBoss는 이름, 현재 체력, 최대 체력, 구간 수를 받는다. 최대치가 0이면 숨긴다. 게임 측 공급자 연결 전에는 스킬 잠금, 회피와 보스 숨김이 기본이다.
- AugmentCardWidget.h/.cpp에서 기존 버튼 위에 등급별 모서리와 표식을 그린다. 기존 3장 배치, 애니메이션, 선택과 확정 절차를 유지한다. 리롤 규칙 및 기능 추가 없음. 공용 BP, 데이터와 텍스처 수정 없음.
- SteelVitalsTests.cpp의 CaptureVitalsHUD 옵션은 독립 PIE에서만 체력 속성, 경험치, 표시용 예시를 변경한다. 실제 적 공격, 스킬 획득, 회피 소모, 보스 출현 및 웨이브 검증은 별도다.

## 검증 결과

- UE 5.9 ProjectYakuzaEditor Win64 Development 빌드 성공. UBA 일부 결과 캐시 저장 실패 메시지 있음. git diff --check 성공. Git의 LF→CRLF 변환 예고 있음.
- D3D11 RenderOffscreen, 메모리 DDC, /Game/Game/Levels/TestLevel, CaptureVitalsHUD, ProjectYakuza.Growth 및 ProjectYakuza.UI.Vitals. Saved/Logs/CombatHudBuild.log 및 CombatHudVisual.log 참고. 82개 성공, 실패 0, 종료 코드 0. 자동화 경고 10줄은 GameplayCue 경로 1, 테스트 BP의 Growth 이름 충돌 1, EOS 연결 8. 테스트 시작 전 LogAutomationTest Condition failed 14줄은 이전에도 관측됐고 원인 미확정.
- 최초 82개 성공 후에도 캡처에서 카드 장식 오프셋, 잠금 셔터 지연, 배지 선 번짐 확인. 버튼 페인트 좌표와 실시간 셔터, 배지 내부 채움 수정 후 재빌드 및 재실행. 최종 Saved/VitalsPIE, VitalsDamage, VitalsHeal, VitalsCritical, VitalsReady, VitalsCards, VitalsOwned PNG 7개. 뷰포트 1013×550.
- BP_WraithCharacter_C_0에 WBP_PlayerVitals_C_0 하나, 초기 100/100. GAS 직접 변경 50→75→14. 실제 경험치 절반과 레벨업, 카드 세 장. RequestSelection 후 선택권 1, 확정 버튼 이벤트 후 0. 이번 후보에서 복합 장갑 적용 후 14/120, LV.2와 배지 1 확인. 마우스 입력 대신 위젯 이벤트 호출. 등급별 외형 중 브론즈만 실화면 확인. 예시 보스와 회피, 개조 배지, QWE 개방 및 R 잠금→개방, W 잔여 숫자와 원호 확인. 쿨다운 종료까지는 확인하지 않음.
- 작업 시작 C 여유 39,954,231,296바이트, 재검증 직후 39,924,854,784바이트. 시스템 전체 변동 포함. 새 프로젝트 사본 없음.

## 인계와 복구

- 다음 통합 시 스킬·회피·보스 공급자의 변경 이벤트와 초기 상태를 연결하고 실전 레벨에서 검증한다. 시안의 재질과 동일한 추가 원화 작업은 하지 않았다. 독립 검토, 커밋, 푸시, PR, UVCS 체크인 없음.
- 되돌릴 때는 이번 소스 변경분만 역적용한다. 기존 SteelVitalsTests.cpp 캡처 변경과 기존 보고서는 보존하고 새 CombatHUD.cpp는 이번 코드와 일치할 때만 제거한다. 공용 BP 복구 불필요.
