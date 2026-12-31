# HUD 그래픽 PIE 확인과 저장 공간 진단

- 2026-12-30 / Codex / HUD-Visual-01. 입력·표시 및 검증. AGENTS.md와 2026-12-30_steel-vitals-hud_codex.md 참고.
- feature/combat-hud 9e25920, main 978ba9f. UE 5.9.0, Unreal MCP 미등록. 별도 워크트리에서만 수행. 기존 검증 사본의 로컬 에셋 복사본 사용. UVCS 연결·리비전 미확인.

## 변경 내용

- SteelVitalsTests.cpp에서 CaptureVitalsHUD 옵션에 한해 그래픽 PIE 뷰포트를 저장하고 해당 세션의 GAS 체력을 순서대로 조절한다. 런타임 및 공용 BP 변경 없음.

## 검증

- Live Coding 전역 상태 접근 실패 후 정상 재시도 빌드 성공. RTX 3060 Ti, D3D11 오프스크린 TestLevel. Saved/Logs/HudVisual.log 기준 성장 81개와 PIE 1개 통과. 자동화 경고 10줄 및 시작 시 LogAutomationTest 오류 14줄 별도.
- Saved/VitalsPIE.png, VitalsDamage.png, VitalsHeal.png, VitalsCritical.png 확인. 정상, 피해 잔상, 회복, 빈사 출력. 기존 경험치 표시와 레벨 중복, 약한 경고등 확인. 실제 피해 연산 및 전투 밀집 상황 미검증.
- 기존 검증 사본 4곳의 Content를 원본과 SHA-256 대조. 일치 11.83 GiB, 사본별 상이하거나 없는 파일 10~11개. 기존 비활성 검증 폴더 두 곳의 Intermediate 5.47 GiB. 논리 용량 기준. 삭제 없음.

## 인계 및 후속 작업

- 다음 검토는 레벨 중복과 경고등 대비. 테스트 소스 변경만 분리 가능. 재현 시 동일 에셋 조합과 그래픽 RHI 필요. 원본 및 사용자 에디터 변경, 체크인, 커밋, 독립 리뷰, 통합 없음.
