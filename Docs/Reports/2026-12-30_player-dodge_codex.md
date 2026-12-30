# 커서 방향 회피

- 작업 ID `player-dodge` · Codex · 2026-12-30 · 로컬 구현 및 PIE 검증 완료, 미게시
- Space 입력 한 번에 조준과 기존 모션을 유지한 채 커서 방향으로 이동하고, 재사용 제한과 우클릭 재개를 확인하는 작업이다.
- Gameplay, Input / Presentation, Shared / Integration. 사용자 승인안, AGENTS.md, [우클릭 조향](2026-12-22_smooth-held-click-turning_codex.md), UE 5.9의 AbilityTask_ApplyRootMotionConstantForce 및 RootMotionSource 구현을 참조했다. 연결 이슈와 PR은 없다.
- UE 5.9.0-61469031에서 Unreal MCP로 ProjectYakuza TestLevel을 확인했다. 정상 종료와 빌드 후 재접속해 BP 기본값, 애셋과 PIE를 조회했다.
- Git `feature/player-dodge`의 기준 HEAD 및 원격 main은 `978ba9f552e4cf7eeb89227bb536bf8f5e465410`이다. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity`의 `/main` changeset 48 기준이다.

## 변경 내용

- Source/ProjectYakuza의 ProjectYakuzaPlayerController가 Boolean DodgeAction의 Started에서 Ability.Dodge를 요청한다. 회피 중 경로 갱신을 차단하고 홀드가 유지되면 새로 요청한다.
- GA_Dodge는 발 높이 평면에 커서를 투영하고 지상 상태와 체력, 쿨타임을 확인한다. 발동 확정 후 경로를 취소하고 기존 CharacterMovement에 수평 RootMotionSource를 적용한다. 기본값은 300cm, 0.2초, 발동 시점부터 쿨타임 1초다. 무적과 적 관통을 추가하지 않았다.
- ProjectYakuzaCharacter는 회피 직전 속도와 방향을 ABP_Wraith에 전달한다. 체력 소진, 사망, 기절, 조종 해제와 종료 시 취소한다. ProjectGameplayTags에 Ability.Dodge, State.Dodging, Cooldown.Dodge를 등록하고 ProjectYakuza.Build.cs에 GameplayTasks 의존성을 추가했다.
- UVCS ProjectYakuza 작업공간에서 다음 3개를 체크아웃했다. 기존 비관리 BS_Wraith_CombatMovement와 폴더는 건드리지 않았다.
  - `Content/Game/Input/IMC_Default.uasset`
  - `Content/Game/System/BP_YakuzaPlayerController.uasset`
  - `Content/Game/Characters/BP_WraithCharacter.uasset`
- 신규 3개는 UVCS 추가 대기 중이다.
  - `Content/Game/Input/IA_Dodge.uasset`
  - `Content/Game/AbilitySystem/Abilities/GA_Dodge_Player.uasset`
  - `Content/Game/AbilitySystem/Effects/GE_DodgeCooldown.uasset`

## 검증

- UE 5.9 Win64 Development Editor 일반 빌드와 git diff --check 통과. 최초 컴파일의 멤버 이름 가림 오류를 수정했다. BP 컴파일과 저장 후 재실행해 SpaceBar / RightMouseButton 매핑, 두 시작 Ability와 쿨타임 참조를 확인했다.
- TestLevel 단일 PIE에서 Enhanced Input 액션을 주입했다. 초기 백그라운드 약 0.333초 프레임에서 500cm 이동해 ConstantForce의 DisablePartialEndTick을 해제했다. 재빌드 후 같은 긴 프레임에서 약 300.15cm 이동했다. 엔진의 마지막 시간 보정으로 약 0.15cm 오차가 있다.
- PIE 월드 시간 배율 0.1에서도 측정했다. 게임 시간 0.133초 입력 후 0.33초경 정지했고 0.567초 재입력은 무시됐다. 1.3초 반대 방향 입력은 발동했다. 대기 중 애니메이션 속도 0, 달리는 중 600cm/s가 회피 속도 1500cm/s 동안 유지됐다.
- 우클릭 유지 시 회피 후 새 커서 방향으로 재가속했다. 우클릭을 뗀 경우 회피 종료 후 게임 시간 1.37초까지 정지했다. 조준 상태에서 Fire_A_Slow_Montage 재생 위치가 회피 중 0.06에서 0.30초까지 증가했다.
- 실제 키보드 조작감과 화면 연출, 벽과 적 밀집 구간의 충돌, 사망·기절 중단, 자동화 스위트와 Cook/Shipping은 미검증이다. 에디터 빌드의 Fab 의존성 경고와 기존 GameplayCueNotifyPaths 경고는 남아 있다.

## 인계 및 후속 작업

- Git 변경과 UVCS 6개 애셋은 로컬 상태다. 코드 빌드 후 대응 애셋을 함께 수신하고 에디터를 열어 TestLevel에서 확인한다. 변경 전 main은 GA_Dodge 부모가 없으므로 신규 애셋과 혼용하지 않는다.
- 실패 시 이번 작업을 보존한 뒤 Git 기준 SHA와 changeset 48의 기존 세 패키지를 함께 복구하고 신규 세 패키지는 격리한다. 재빌드 후 기존 우클릭 이동을 확인한다.
- 독립 검토와 게시, 병합, 체크아웃 인계가 남아 있다. 거리와 시간은 GA_Dodge_Player에서, 재사용 시간은 GE_DodgeCooldown에서 조절한다.
