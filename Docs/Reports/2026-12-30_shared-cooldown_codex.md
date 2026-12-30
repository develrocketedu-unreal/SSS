# 공통 쿨다운 GE와 회피 GA 전환

- 작업 ID `shared-cooldown` · Codex · 2026-12-30 · 로컬 구현과 검증 완료, 미게시
- 목표는 공통 GE 하나를 사용하면서 회피의 기존 1초 제한을 유지하고 다른 태그의 쿨다운과 독립적으로 발동·만료되도록 하는 것이다.
- Gameplay/GAS, Shared / Integration. [프로젝트 지침](../../AGENTS.md), [회피 구현](2026-12-30_player-dodge_codex.md), UE 5.9 GameplayAbility.cpp의 CheckCooldown, ApplyCooldown, IsDataValid, 남은 시간 조회 및 GameplayEffect.cpp의 SetByCaller 처리 확인. 별도 이슈와 PR 없음.
- UE 5.9.0-61469031의 ProjectYakuza TestLevel을 Unreal MCP에서 작업 시작, 재실행 및 중단 후 재개 시 확인했다.
- Git `feature/player-dodge` HEAD `e891a37d28e08a8be80e8eb43fa8bfe9b4f2d337`, origin/main `978ba9f552e4cf7eeb89227bb536bf8f5e465410`. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity` /main changeset 48과 기존 회피 작업의 로컬 대기본 기준이다.

## 변경 내용

- Source/ProjectYakuza의 ProjectGameplayAbility.h/.cpp에 UProjectGameplayAbility를 추가했다. GA_Dodge가 이를 상속하고 전용 GE 태그 검사를 제거했다. ProjectGameplayTags에 Data.Cooldown을 등록했다. GA_BasicFire와 Config는 변경하지 않았다.
- 공통 GE는 HasDuration, SetByCaller Data.Cooldown, Stacking None이며 고정 부여 태그는 Cooldown 하나다. UE 5.9의 기본 BP 검증에서 고정 태그가 비어 있으면 컴파일 오류가 나므로 상위 태그를 부여했다. 실제 검사와 남은 시간 조회에는 GA별 CooldownTags만 반환한다. 발동마다 별도 Spec에 레벨별 FScalableFloat 초 값과 동적 태그를 전달한다.
- 새 스킬은 UProjectGameplayAbility를 상속하고 Cooldown Gameplay Effect Class에 GE_CommonCooldown, Cooldown Duration에 양수, Cooldown Tags에 스킬별 하위 태그를 설정한다. 발동 확정 시 CommitAbility를 호출한다. 같은 태그를 공유하면 함께 제한된다. 효과·태그·시간을 모두 비워 두면 쿨다운을 사용하지 않는다.
- UVCS 현재 작업공간에서 다음 경로를 처리했다. 타인 잠금 충돌은 확인되지 않았다.
  - `Content/Game/AbilitySystem/Abilities/GA_Dodge_Player.uasset` 기존 추가 대기본 수정. Cooldown.Dodge, 1초, 기존 거리 300cm와 회피 동작 0.2초 유지.
  - `Content/Game/AbilitySystem/Effects/GE_CommonCooldown.uasset` 신규 추가 대기.
  - `Content/Game/AbilitySystem/Effects/GE_DodgeCooldown.uasset` 대체 후 코드·설정과 애셋 참조 없음 확인. 승인에 따라 에디터에서 삭제하고 기존 추가 대기 해제 확인.

## 검증

- Win64 Development 게임과 Editor 타깃 빌드 성공. 첫 에디터 종료 처리 중 UnrealEd 접근 위반 발생. 미저장 패키지는 없었고 재실행 시 기존 참조를 확인했다. 이후 창 닫기 방식으로 정상 종료했다. 최초 고정 태그 누락 오류는 위 설정으로 해결했고 재빌드·재실행 후 GA와 GE 저장값을 확인했다. 기존 Fab 및 GameplayCueNotifyPaths 경고가 있다.
- Private/Tests/Combat/SharedCooldownTests.cpp의 ProjectYakuza.Abilities.SharedCooldown 1건 성공. 백그라운드 FPS 대기 시간이 만료된 후 검사가 실행돼 성공한 로그를 재개 시 확인했다. 5초짜리 다른 태그가 있는 상태에서 실제 회피 쿨다운 커밋 및 재발동 제한, 다른 효과 제거 후 남은 시간을 검사한다.
- TestLevel 단독 PIE에서 같은 GE에 Cooldown.Test.SelfDamage를 1.65초로 적용하고 IA_Dodge를 주입했다. 전용 GE 삭제 후 재검사에서 게임 시간 0.133초 회피 성공, 0.6초 입력 차단, 1.333초 두 번째 회피 성공. 1.667초에 다른 태그만 만료되고 2.4초에는 둘 다 해제됐다. 별도 액티브 스킬 제작 없이 두 효과로 검증했다. 종료 후 미저장 패키지 없음.
- git diff --check 통과. GA_Dodge 두 파일의 LF/CRLF 변환 안내가 있다. 패키징, 멀티플레이, 전체 자동화 검사는 미실시다.

## 인계 및 복구

- 코드 빌드 후 대응 회피 BP와 공통 GE를 함께 수신한다. UVCS 48 단독에는 기존 회피 애셋도 포함되지 않는다. 통합 전 독립 검토와 호환 리비전 기록이 필요하다. 커밋·게시·체크인·병합은 하지 않았다.
- 복구 시 기존 추가 대기본을 먼저 보존한다. 이전 회피 전용 GE는 미게시였으므로 필요 시 에디터에서 HasDuration 고정 1초, Cooldown.Dodge 부여, Stacking None으로 재생성한다. 이번 소스 변경만 되돌려 빌드하고 GA_Dodge_Player를 전용 효과에 재연결한다. 공통 GE는 참조 해제 후 격리한다.
