# HUD-Combat-03 전투 HUD 후속 수정 및 통합 검증

2026-12-31 작업자 Codex. 대상은 Input Presentation, Gameplay, Shared. 로컬 수정과 검증까지 진행했다. 배포 및 브랜치 반영 전이다.

## 목표와 기준

- 이전 [HUD-Cleanup-02](2026-12-31_hud-cleanup-02_codex.md)에서 웨이브 시작 실패가 남았고, 준비 상태 이후의 GAS 쿨다운은 검증되지 않았다. 실제 PIE의 웨이브 진행, 적 생존, 스킬 지급, 재입력 차단, 만료와 재사용, 조기 제거, 기존 성장 및 UI 회귀 검사를 완료 조건으로 삼았다.
- 관련 이슈 및 PR은 해당 없음. AGENTS.md, 기존 성장·전투 계약, 액티브 스킬 지급 및 발동 코드, 기존 HUD 보고서와 UE 5.9 설치 소스를 대조했다. 별도 읽기 전용 검토에서 클래스 기본값 조회, 슬롯 유효성 및 로비 노출 문제를 지적했다. 최종 변경분의 독립 승인 리뷰는 미실시다.
- UE 5.9 Win64 Development Editor. 세션에 Unreal MCP 도구가 등록되지 않아 UBT 및 UnrealEditor-Cmd 자동화를 사용했다. GUI로 사용자 작업 중인 에디터를 조작하지 않았다.
- 작업 기준은 feature/combat-hud 9e25920 작업 트리다. GitHub 및 origin/main 95fbb65, feature/active-skills c6606a3을 비교했다. 원본 UVCS 셀렉터는 /main이다. cm의 샌드박스 클라이언트 설정 부재로 서버 리비전, pending, 잠금은 미확인이다. 작업 트리의 Content는 독립 사본이다.

## 변경 및 영향

- PlayerVitalsWidget.h/.cpp에서 ASC의 장착 스펙과 지급 출처, 유효한 랭크, 제거 상태를 검증한다. 캐릭터별 어빌리티 인스턴스의 쿨다운을 우선 조회한다. 기본값 조회만으로는 인스턴스에서 부여한 쿨다운이 표시되지 않았다.
- 쿨다운 태그가 있는 커밋 및 현재 공용 GE의 동적 부여 태그 제거를 처리한다. 초 단위 경계에서만 타이머를 다시 예약하고 재소유와 위젯 해제 시 구독과 타이머를 해제한다. Pawn이 없을 때 숨기고 유효한 체력 재동기화 후 표시한다.
- GrowthComponent.h와 GrowthSkillQuery.cpp에서 읽기 전용 GetEquippedSkillHandle에 랭크 출력값을 추가했다. 활성 슬롯 API가 없는 HUD 단독 브랜치에서는 잠금 상태를 유지한다. 통합 후 슬롯 ID와 기존 지급 핸들을 사용한다.
- PlayerHUDComponent.cpp에서 로컬 컨트롤러 BeginPlay 시 전투 매니저가 있는지 한 번 확인한다. 현재 로비와 전투 맵 구성을 전제로 했다. 전투 매니저를 나중에 스트리밍하는 구조는 지원 범위에 포함하지 않았다.
- SteelVitalsTests.cpp에 위젯 상태 해제 검사와 통합용 ProjectYakuza.UI.Vitals.CombatCooldown을 추가했다. 액티브 테스트 헤더가 있는 브랜치에서만 후자가 등록된다. XPOrbTests.cpp는 중복 Growth 컴포넌트 경고가 있던 테스트 자식 BP 대신 실제 부모 BP_WraithCharacter를 사용한다. 통합 트리에서는 XP/XPOrbTests.cpp로 자동 병합됐다.
- Config/DefaultGame.ini에 GameplayCueNotifyPaths를 프로젝트 에셋 루트 /Game/Game으로 명시했다. 이 루트 밖으로 GameplayCue를 추가할 경우 경로도 추가해야 한다. 기존 증강, 경험치, 플레이어 BP, 스킬 밸런스, 레벨과 웨이브 에셋은 수정하지 않았다.

## 검증

- 임시 인덱스에서 신규 소스까지 포함하여 merge-tree를 실행했다. origin/main과 충돌 0건(트리 9e0040f), feature/active-skills와 충돌 0건(트리 a604ff4). 통합본의 Source와 Config를 해당 트리와 다시 대조한 결과 차이 없음. git diff --check 통과. 실제 스테이징과 병합은 하지 않았다.
- 이전 실패 원인은 오래된 DA_TestStage_Waves와 누락된 DA_Enemy_Larvae로 통합 코드의 적 정의 조건을 만족하지 못한 것이었다. 원본 active-skills 작업 공간의 현재 Content를 임시 검증 공간에 복사하고 전투 HUD 위젯 한 파일만 교체했다. 웨이브 유효성 검사를 우회하거나 팀원 에셋을 수정하지 않았다.
- 양쪽 Editor 빌드 성공. ProjectYakuza.Growth 및 ProjectYakuza.UI.Vitals를 실행했다. 단독 82/82 통과(NullRHI, Saved/Logs/HudBaseFinal.log), 통합 264/264 통과(D3D11 오프스크린 PIE, Saved/HudFollowup/HudFinal.log). 통합 한국어 실행에서도 프로젝트 테스트는 264/264 통과했다(Saved/HudFollowup/HudCombat.log).
- TestLevel 첫 웨이브, 살아 있는 적 1, 장착 인덱스 1, 랭크 1 확인. W만 READY, 나머지 잠금. TrySelectAugment, TryActivateActiveSlot, GAS 커밋을 거쳐 4 → 3 → 2 → 1 → READY, 쿨다운 중 중복 발동 거부, 만료 후 재발동, 조기 제거 후 태그 및 타이머 해제를 확인했다. 원본 캡처는 Saved/HudFollowup/HUD-Equipped.png, HUD-Cooldown.png, HUD-Ready.png에 있고 HUD-States.png는 세 화면의 같은 위치 발췌다.
- 운영 액티브 행과 구체적인 스킬 에셋이 없어 PIE 중 복제한 테이블, UGA_ActiveSkillTest 인스턴스, 실제 GE_CommonCooldown과 3.5초 설정을 사용했다. 운영 테이블과 클래스 기본값을 바꾸지 않았다. 실물 키 입력, 출시용 스킬의 타격 및 피해 검증은 포함하지 않았다.
- 작업 중이던 AimIndicator.cpp와 AimPreview76.cpp 두 파일을 복사한 조합도 충돌 0건(트리 e04e2bb), 빌드 성공, 264/264 통과(Saved/HudFollowup/ActiveSnapshot.log). 별도 임시 로비 테스트에서 RobbyLevel PIE, BP_YakuzaPlayerController_C, HUD 컴포넌트 있음, 전투 위젯 0개 확인(Saved/HudFollowup/Lobby.log). 로비 검사용 소스는 수행 증거로 Saved/HudFollowup에만 보관했다. 사용자 원본에는 반영하지 않았다.

## 실패 원인과 남은 위험

- 엔진 한국어 실행 시 FUnifiedErrorTest_CreateErrorMessage, FUnifiedErrorTest_CreateErrorMessageWithContext, FStructuredLogFormatTest에서 Condition failed 14줄을 확인했다. 검증 프로세스에만 -culture=en을 적용했을 때 세 테스트 모두 성공했다. 프로젝트와 사용자 언어를 바꾸지 않았으며 한국어 엔진 오류는 남는다.
- 임시 실행에서 전용 로컬 DDC와 MCP 자동 시작 비활성화 옵션을 사용해 캐시 쓰기와 8000번 포트 충돌을 피했다. 최종 통합 로그의 에러 4줄은 MachineId 저장 권한 거부였다. 자동화 경고 33줄은 EOS 27줄, HTTP 6줄이다. 실행 시작 시 Trace Server, 로컬 파일 DDC 사용 중단 예고, TextureGraph, CPU 카운터, 빌드 시 Fab 의존성과 UBA 캐시 저장 경고도 남아 있다. 설치 엔진 및 OS 설정은 변경하지 않았다.
- 공용 GA_BasicFire_Player에서 DA_ProjectileVisual_Default를 참조한다. HUD 작업 트리, active-skills 및 origin/main 소스에 ProjectileVisualProfile 클래스가 없어 통합 실행에서 이 데이터 에셋의 로드 경고가 발생한다. 원본 작업 공간의 별도 AimPIE76, AimPIE76B, AimPIE76C, AimPIE76D 로그에도 동일한 경고가 있다. 현재 Content에서 이 클래스 이름 또는 DA_ProjectileVisual 참조가 발견된 파일은 기본 공격 BP와 4종 프로필이다. 투사체 시각 데이터 담당 코드와 해당 UVCS 에셋 버전의 동기화가 필요하다. 클래스 모조 구현이나 공용 BP 덮어쓰기는 하지 않았다.
- 대조 실험에서 사본의 기본 공격 GA만 HUD 트리의 구버전으로 교체하고 실행 중 갱신된 AimPreview76.cpp를 다시 복사했다. 충돌 0건(트리 3874800), 빌드 및 264/264 성공, 위 로드 경고 1건에서 0건으로 변화(Saved/HudFollowup/BasicFireControl.log). 이 구버전은 진단에만 사용했다. 원본에 적용하지 않았다.
- 이후 원본에서 임시 AimPreview76.cpp가 사라진 시점에 남은 AimIndicator.cpp 포함 조합도 병합 충돌 0건으로 재확인했다(548be83). 이 마지막 조합은 병합 검사만 진행했다. 원본 브랜치와 그 인덱스에 기록하지 않았다. 임시 통합 프로젝트 7,328,374,323바이트 정리 완료. 검증 로그, 캡처, 복구 사본은 유지했다.

## 이관 및 복구

- 통합에 필요한 HUD 에셋은 Content/Game/Gameplay/Growth/UI/WBP_PlayerVitals.uasset 한 개다. 이전에 만든 HUD 작업 사본과 통합 검증본 SHA-256은 6AA0797E4886BA73EF41785C07AE9EB8C5352D928AE3169AAF688B517F22D553, 원본은 D6ABEA42646A4068329A77C29BC530BAA9C8ED5DAFD4DCE6076F77889BD3D117이다. 이 후속 작업에서 원본 에셋 변경은 없다.
- UVCS /main의 최신 리비전과 잠금, 원본 변경 여부를 확인하고 위 WBP와 대응 Git 소스를 한 조합으로 배포해야 한다. 기존 빈 WBP에 Git 소스만 적용하면 BindWidget 연결이 실패할 수 있다. 조준 사본, 별도 검증 도구, 이전 기본 공격 에셋과 전체 Content는 이관하지 않는다.
- 신규 소스 GrowthSkillQuery.cpp, PlayerHUDComponent.h/.cpp 포함, 이전 보고서와 이번 변경을 함께 검토한다. 복구 시 Saved/HudFollowup의 후속 작업 전 사본과 Saved/HudCleanup-1231의 이전 사본을 대조해 본인 변경만 복원한다. 설정, 소스, WBP의 호환 조합을 유지한다.
- Git 스테이지, 커밋, 병합, 푸시, PR, UVCS 체크인은 하지 않았다. main과 HUD만 합친 별도 빌드, 실제 배포용 쿠킹, 성능 실측, 런타임 키 리매핑은 미검증이다. 액티브 스킬 커밋은 origin/main을 포함하고 있다. 결과는 기록된 시점의 소스 및 애셋에 한정한다.
