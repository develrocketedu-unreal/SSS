# HUD-Cleanup-02 전투 HUD 병합 준비

2026-12-31 Codex / Input Presentation, Gameplay, Shared / 로컬 구현 및 조건부 검증
참고 AGENTS.md, 2026-12-31_hud-simple-01_codex.md, 기존 PlayerVitals 테스트 및 활성 스킬 지급 코드. 독립 리뷰와 배포 전.
UE 5.9 Win64 Development. Unreal MCP 도구 미등록, CLI로 작업했다. Unity VCS 원본 셀렉터 /main, 샌드박스의 cm 설정 부재로 리비전, 잠금, pending 미확인. 애셋 사본은 원본 작업 공간과 분리했다.

## 적용 범위
- feature/combat-hud 9e25920 작업 트리. 원본 feature/active-skills c6606a3, 로컬 main 978ba9f, GitHub 및 origin/main 95fbb65. 실제 Git 인덱스, 원본 작업 공간, 서버 미변경.
- ProjectYakuzaPlayerController.h/.cpp는 기본 컴포넌트만 생성. PlayerHUDComponent.h/.cpp는 로컬 소유자 BeginPlay에서 한 번 클래스를 읽고 AddToPlayerScreen, EndPlay에서 제거한다. Config/DefaultGame.ini 기본 클래스 및 UI 폴더 쿠킹 설정. Build.cs 파일 경로별 PNG 스테이징 제거.
- PlayerVitalsWidget.h/.cpp에서 위젯 트리 바인딩, GAS 체력 처리, 재소유 구독 해제, 동적 선택 이벤트 및 GAS 커밋 수신, 실제 남은 초 변화 시 단발 타이머, 제거 시 해제. NativePaint, 강제 volatile, 즉석 텍스처 로딩, 임의의 보스 및 회피 표시, 장식과 잔상은 제거. 위치, 크기, 색, 폰트 및 키 문자는 Designer에 저장되며 키 리매핑 추적은 없다. 상태명은 클래스 기본값. HP 값 포맷은 C++에 있다.
- GrowthComponent.h 및 GrowthSkillQuery.cpp에 읽기 전용 핸들 조회 추가. 액티브 슬롯 API가 없는 브랜치에서는 잠금을 유지한다. 통합 후 requires 분기를 직접 조회로 단순화할 수 있다. 테스트 헤더 이동은 PlayerVitalsTests.cpp, SteelVitalsTests.cpp에서 대응했다.
- 새 소스 3개는 GrowthSkillQuery.cpp와 PlayerHUDComponent.h/.cpp다. Git에 추가해야 한다. WBP_PlayerVitals.uasset은 별도 UVCS 대상이다. 기존 증강의 미커밋 장식 시도는 Saved/HudCleanup-1231로 옮기고 커밋된 증강 소스로 복귀했다. WBP_AugmentCard, WBP_AugmentSelection, WBP_GrowthHUD 해시는 원본과 동일하다.

## 검증
- 임시 인덱스로 Source 및 Config를 포함해 merge-tree 검사. 공통 기준 115e96a. 두 대상 모두 충돌 0, diff --check 통과. 이전 컨트롤러 양쪽 충돌 해소. 실제 병합 또는 커밋 없음.
- UE CLI로 기존 빈 WBP의 Designer 트리를 생성, 컴파일, 저장했다. 임시 마이그레이션 도구는 소스에서 제외했다. 전용 브랜치 빌드 성공. D3D11 TestLevel PIE 및 Growth/UI.Vitals 82/82 통과. Saved/Logs/CleanHud.log, Saved/VitalsPIE.png, Saved/VitalsDamage.png. 자동화 경고 10줄은 GameplayCue 설정, 테스트 BP Growth 이름, Epic 연결 관련. 마지막 테스트 헤더 경로 호환 수정 후 재빌드 성공.
- 활성 스킬 통합 사본에서 최초 테스트 헤더 이전 오류를 수정하고 재빌드 성공. NullRHI 264/264 통과. Saved/Logs/HudActiveIntegration.log. 추가 HudBinding 1건 포함. 실제 BP_WraithCharacter, WBP와 임시 테스트용 액티브 행으로 TrySelectAugment 후 장착 핸들 일치, 해당 한 슬롯만 READY 확인. 추가 검증 소스는 Saved/HudCleanup-1231에만 보존했다. 임시 프로젝트 4,907,470,743 바이트 정리.
- 통합 자동화 경고 8줄 중 HTTP, GameplayCue, 테스트 BP 외에 CombatManager 첫 웨이브 SpawnWeight 또는 적 정의 오류로 웨이브 시작 실패. 테스트 사본의 DA_TestStage_Waves와 원본 해시가 다르다. 웨이브 파일은 이관 대상이 아니다. 양쪽 시작 오류 각 21줄은 Condition failed 14줄(원인 미확정), MachineId 저장 4줄, DDC, HTTP/MCP 각 1줄. Fab 의존성 및 UBA 결과 캐싱 경고. 실제 전투 쿨다운, 패키징, 키 재지정, 성능 수치와 main 단독 빌드 미검증.

## 이관 및 복구
- Content/Game/Gameplay/Growth/UI/WBP_PlayerVitals.uasset 한 파일만 대응 소스와 함께 반영한다. 원본 SHA-256 D6ABEA42646A4068329A77C29BC530BAA9C8ED5DAFD4DCE6076F77889BD3D117, 수정본 6AA0797E4886BA73EF41785C07AE9EB8C5352D928AE3169AAF688B517F22D553. 원본 변경 및 UVCS 소유권을 재확인하고 동시 적용 후 재빌드한다. Git만 적용하면 이전 빈 트리에서 BindWidget이 실패할 수 있다.
- 복구 시 Saved/HudCleanup-1231의 작업 전 사본과 Git HEAD를 대조해 해당 변경만 되돌린다. 임시 검증용 ActiveSkillTests.cpp와 PlayerVitalsTests.cpp는 배포하지 않는다. PlayerVitalsTests.cpp의 작업 전 버전은 HEAD에 있다. 커밋, 푸시, PR, 체크인 없음.
