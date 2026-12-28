# 조준 대상 전환 시 즉시 회전

- 작업 ID instant-target-facing / Codex / 2026-12-28 / 로컬 구현 및 PIE 검증 완료
- 목표는 새 적을 선택한 시점에 캐릭터의 수평 방향을 맞춰 발사 모션과 투사체 방향이 어긋나는 구간을 없애는 것이다. 동일 대상 추적과 비전투 회전은 유지한다.
- Gameplay, Input / Presentation. AGENTS.md 및 [우클릭 이동 회전 기록](2026-12-22_smooth-held-click-turning_codex.md) 참고. 별도 이슈 및 게시 PR 없음.
- UE 5.9.0-61469031 ProjectYakuza. Unreal MCP로 재시작 전후 TestLevel과 대상 프로젝트를 확인했다.
- Git feature/wraith-fire-animation HEAD와 origin/main 기준 beab41692d8e16caea562740ac59df015777e41e. 이전 GA_BasicFire 변경이 포함된 미커밋 작업본이다. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs32와 기존 애니메이션 pending 조합이다.

## 변경 내용

- Source/ProjectYakuza/Public 및 Private의 Combat/Targeting/TargetingComponent.h·cpp에 네이티브 OnTargetAcquired 이벤트를 추가했다. RefreshTarget에서 유효한 새 적을 확정하고 CurrentTarget을 갱신한 직후 게임 스레드에서 동기 통지한다. 정기 탐색과 GetTargetForShot의 재탐색 모두 적용한다. 동일 대상과 대상 해제 시에는 통지하지 않는다.
- 같은 모듈의 Character/ProjectYakuzaCharacter.h·cpp에서 BeginPlay에 구독하고 EndPlay에 해제한다. 첫 조준도 전환에 포함했다. 전환 시 보간 없이 Yaw를 맞추고 이후 Tick은 기존 CombatRotationSpeed로 추적한다. 타깃 선택 기준, 발사 간격, 투사체 생성, 애니메이션 및 입력 규칙은 그대로다.
- 승인에 따라 기존 작업공간에서 체크아웃한 Content/Game/Characters/BP_WraithCharacter.uasset의 미저장 변경을 저장했다. 별도 독점 잠금 기록은 확인되지 않았다. 재시작 전후 확인한 CombatRotationSpeed는 약 178.495°/초다. 이번 수정에서 BP 값을 덮어쓰지 않았다.

## 검증

- UE 5.9 Win64 Development Editor 일반 빌드 및 BP_WraithCharacter 컴파일, git diff --check 통과. 빌드 시 기존 Fab 플러그인 의존성 경고가 있었다.
- TestLevel 단독 PIE에서 전투 진행과 적 이동을 일시 중단하고 플레이어 정면을 +X로 설정했다. -X 850cm와 +X 1300cm에 적을 배치해 자동 공격을 시작하고 +X 적을 400cm로 옮겼다. 조준 오차는 GetCombatAimYawOffset으로 측정했다. 레벨에 테스트 배치를 저장하지 않았다.
- 변경 전 첫 발사 시 몽타주가 활성화됐지만 방향 오차는 180°였다. 반대편 적을 선택한 직후 180°, 0.25초 후에도 135.16°였다.
- 변경 후 첫 발사 때 캐릭터 Yaw 180°, 오차 0°였다. 첫 적이 먼저 죽는 경우를 피하려고 두 번째 실행에서는 교체 전 대기를 0.18초로 줄였다. 두 번째 적으로 바뀐 최초 관측에서 Yaw 0°, 오차 0°였다. 동일한 두 번째 적을 +Y로 옮기자 0.15초 뒤 Yaw 26.805°, 추가 0.43초 뒤 90°였다. 첫 적 사망 후 남은 적을 범위 밖으로 이동하자 대상이 해제됐고 자동 공격 종료 후 이동 방향 회전 설정이 복구됐다.
- PIE 종료 및 미저장 맵·콘텐츠 없음 확인. 발사 직전 재탐색만 별도로 강제하는 테스트, 우클릭 조작 전체 회귀, 영상 비교 및 패키지 검증은 미실시다.

## 인계 및 후속 작업

- 기존 사격 애니메이션 작업과 함께 소스 반영, 에디터 빌드, 호환 UVCS 애셋 수신 후 통합 검증한다. 별도 설정 변경은 필요 없다. 롤백은 이번 캐릭터 및 타기팅 코드 4개 파일의 해당 변경만 되돌리고 기존 GA 및 사용자 BP 변경은 보존한다.
- 독립 검토, 커밋, UVCS 체크인 및 main 반영은 미실시다. 최종 호환 리비전은 게시 후 기록한다.
