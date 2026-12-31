# HUD-Emblem-04 증강 카드 및 보유 문양 통일

2026-12-30 Codex, 표시 계층. AGENTS.md, 2026-12-30_hud-art-03_codex.md 참고. UE 5.9.0, feature/combat-hud 9e25920, 로컬 main 978ba9f. Unreal MCP 미등록으로 에디터 CLI 사용. 기존 로컬 에셋, UVCS 리비전 미확인. 공용 BP 변경 없음.

## 목적과 확인 기준

카드에서 본 증강을 전투 중 같은 원화로 확인할 수 있어야 한다. 급속 재장전, 복합 장갑, 나노 수복은 기존 T_Augment_AttackSpeed, MaxHealth, HealthRegen 시트를 사용한다. 병렬 총열은 카드와 HUD에서 동일한 발광 문양을 그린다. 선택권이 남은 동안 QWER 키캡을 접는다.

## 변경과 제약

PlayerVitalsWidget.h/.cpp에서 시트를 한 번 읽고 CombatHUD.cpp에서 8×8 UV를 초당 32칸 갱신한다. AugmentEmblem.h와 AugmentCardWidget.cpp에서 병렬 총열을 공유한다. 화염, 중력, 폭발 및 총열은 64단계로 움직이는 Slate 도형이며 원화 시트가 아니다. Q는 급속 재장전 원화를 재사용해 같은 아이콘으로 보인다. ProjectYakuza.Build.cs에서 Badges.png 등록 제거. 기존 파일은 보존. Skills.png의 잠금문과 Frame.png는 계속 사용한다. 추가 텍스처 없음.

## 검증 및 인계

첫 실행 82개 성공 후 병렬 총열 실루엣 및 선택 시 키캡 수정. Saved/Logs/CombatHudBuild.log, CombatHudVisual.log 및 Saved/VitalsCritical.png, VitalsCards.png, VitalsOwned.png 확인. D3D11 오프스크린 TestLevel, 메모리 DDC, CaptureVitalsHUD. 체력 속성, 경험치, 카드 확정은 실 컴포넌트 사용. 스킬, 보스, 회피, 개조는 예시 입력이다. 실전 웨이브와 패키징, 전체 프레임 영상 검증 제외.
이전 미커밋 상태 보존을 위해 복구 시 위 파일의 이번 변경만 역적용한다. 에셋 동기화, 커밋, 체크인, 푸시와 독립 리뷰 없음.

20시 24분 빌드 및 82개 테스트 성공, 자동화 경고 16줄과 시작 오류 14줄 별도. 카드 확정 버튼 뒤 키캡 제거, 총열 형태, 복합 장갑 선택 후 14/120과 동일 방패 확인. git diff --check 통과.