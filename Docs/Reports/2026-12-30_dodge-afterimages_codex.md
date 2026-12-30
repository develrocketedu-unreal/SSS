# 회피 무적과 포즈 잔상

- 작업 ID `dodge-afterimages` · Codex · 2026-12-30 · 로컬 구현 및 PIE 확인 완료, 미게시
- 회피가 지속되는 동안 체력 피해를 막고, 이동 경로에 현재 모션을 복사해 색이 다른 잔상을 남긴다. 정상 종료와 중단 시 무적이 해제되고 마지막 잔상도 제거되어야 한다.
- Gameplay, Input / Presentation, Art / TA, Shared / Integration. [프로젝트 지침](../../AGENTS.md), [회피](2026-12-30_player-dodge_codex.md), [적 공격](2026-12-30_mass-enemy-basic-attack_codex.md), UE의 PoseableMeshComponent와 GameplayEffectAggregator를 참조했다. 별도 이슈와 PR은 없다.
- Unreal MCP에서 UE 5.9.0-61469031 ProjectYakuza TestLevel과 미저장 변경 없음을 확인했다. 정상 종료 후 일반 빌드 및 재실행하고 연결을 재확인했다.
- `feature/player-dodge` 기준 HEAD 및 원격 main `978ba9f552e4cf7eeb89227bb536bf8f5e465410`. UVCS `ProjectYakuza/ProjectYakuza@sms1599@unity`의 /main changeset 48에 앞선 회피 작업을 포함한 로컬 변경이 있다.

## 변경 내용

- ProjectGameplayTags와 GA_Dodge에 State.Invulnerable을 추가했다. GAS가 Ability 활성화 기간에 태그를 관리한다. BaseAttributeSet의 PreGameplayEffectExecute에서 체력 기본값을 낮추는 실행을 거부한다. 회복, 충돌, 적 공격 상태와 쿨타임은 유지한다. 직접 속성 대입이나 최대 체력 변경, 상태 이상까지 막는 기능은 포함하지 않는다.
- DodgeTrailComponent는 출발점과 실제 이동 경로를 따라 포즈를 복사한다. 기본 300cm에서 60cm마다 총 5개다. 프레임 사이 위치는 보간하고 포즈는 해당 프레임의 것을 사용한다. 캐릭터와 분리된 메시에는 충돌과 그림자가 없고, 각각 0.32초 후 제거된다. 마지막 메시 제거 후 컴포넌트도 종료한다.
- 기존 ProjectYakuza 작업공간의 추가 대기 애셋 `Content/Game/AbilitySystem/Abilities/GA_Dodge_Player.uasset`에 신규 `Content/Game/Gameplay/Characters/Art/M_DodgeAfterimage.uasset`을 연결했다. 재질과 신규 Art 폴더도 추가 대기 상태다. 회피 BP에서 수량, 수명, 불투명도와 양쪽 색을 편집할 수 있다. 수량 0은 연출만 끈다. 기존 외부 Wraith 원본은 수정하지 않았다.

## 검증

- UE 5.9 Win64 Development Editor 일반 빌드 및 git diff --check 통과. BP 컴파일과 저장 후 TestLevel 단독 PIE에서 Enhanced Input을 주입했다. 관찰을 위해 해당 PIE 월드만 시간 배율 0.1을 사용했다.
- 실제 EnemyDamageEffectClass인 GE_ProjectileDamage에 Data.Damage -13을 지정해 적용했다. 회피 전 100 → 87, 회피 중 87 → 87, 회복 후 100, 회피 종료 후 100 → 87을 확인했다. GE_TestDamage -25도 같은 결과였다.
- 별도 PIE에서 기절 태그를 0.233초에 부여했다. 이동이 중단되고 0.300초에 다시 피해가 적용됐다. 정상 및 취소 양쪽에서 남은 포즈 개수가 0으로 돌아왔다.
- 로컬 `Saved/Screenshots/WindowsEditor/ScreenShot00001.png`에서 녹청색부터 보라색까지 5개 포즈를 확인했다. 캡처는 Git 대상이 아니다. 에디터의 기존 Fab 의존성 및 GameplayCueNotifyPaths 경고는 남아 있다. 실제 적 무리 전투와 GPU 비용, 패키징은 미검증이다.

## 인계 및 후속 작업

- 선행 회피 소스와 함께 빌드하고 대응 UVCS 회피 애셋과 재질을 함께 수신해야 한다. 독립 검토, 커밋, 게시와 병합은 미실시다.
- 이번 변경만 복구할 때는 기존 회피 작업을 보존하고 회피 BP에서 잔상 재질 연결을 먼저 해제한다. 무적 태그와 실행 검사, 잔상 컴포넌트 및 GA 연결만 제거하고 재빌드한다. 신규 재질은 참조 해제 확인 후 별도로 격리한다. 전체 기준으로 복구할 경우 선행 보고서의 Git 및 UVCS 조합을 따른다.
