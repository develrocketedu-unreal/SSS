# main 병합 후 전투 진입 영구 강화 재검토

- recheck-lobby-upgrades-after-main · Codex · 2026-12-30 · 재검토 완료. 전투 시작 순서, 중복 적용, 데이터 실패 경로 및 체력 보정을 현재 병합본에서 확인했다.
- Gameplay · Shared / Integration. AGENTS.md 5~7, 10~12절, [직전 검증](2026-12-30_review-lobby-upgrade-entry_codex.md), [적 데이터 이관](2026-12-30_mass-melee-timing_codex.md) 참고. 관련 main 병합 PR #20.
- `feature/lobby-profile-and-game-flow` HEAD `9510691af41c185141ccb8e737e45f414b5052d7` 및 작업 트리의 기존 로비 강화 변경으로 검증했다. 현재 HEAD에 실제 원격 main `978ba9f552e4cf7eeb89227bb536bf8f5e465410`이 포함됐다. 로비 적용 코드 및 BaseAttributeSet은 직전 Git 기준에서 병합으로 변경되지 않았다.
- UE `5.9.0-61469031` Win64. 작업공간 Unreal MCP 포트 8000 연결 거부. 로컬 작업공간에서 빌드한 동일 DLL을 격리 에디터의 MCP로 실행했다. UVCS `/main` 작업공간은 `cs45`, 서버는 `cs48`이다. cs48 시험은 45→48의 파일 변경 10건을 서버에서 읽어 격리 사본에만 대입했다.

## 검토 결과

아래 소스 경로는 `Source/ProjectYakuza/Private/` 기준이다.

| 우선순위 | 위치 | 조건과 관측 | 수정 방향 |
| --- | --- | --- | --- |
| P0 | `Combat/Wave/StageWaveData.cpp:7,103` | 새 소스와 cs45 조합은 기존 웨이브에 `MassEnemyData` 참조가 없어 `Waves[0].EnemyEntries[0] invalid SpawnWeight or enemy definition`으로 0초에 실패한다. 직접 시작에서는 강화 2.1, 105/105가 반영됐고, 로비 출격에서는 전투 실패 직후 자동 복귀했다. cs48에서는 같은 DLL로 정상 출격과 적 1마리 생성을 확인했다. | 팀에서 이관한 cs48 패키지 조합을 소스 검증 기준으로 맞춘다. 검증 로직이나 로비 강화 코드를 수정할 근거는 없다. |
| P0 확인 | `Combat/Wave/CombatManager.cpp:171,217,225`, `System/LevelFlowSubsystem.cpp:274` | 지연된 Pawn은 준비 확인을 통과한 뒤 `Running` 알림 안에서 강화된다. 브레이크포인트에 두 강화 레벨 1과 Wraith ASC가 보였고, 콜스택은 `CheckPlayer` 통과 후의 `Tick → SetState → HandleCombatStateChanged → ApplyToPlayer`였다. 첫 시간 증가 직전 `Running`, 경과 0초였다. `Running` 대입과 Mass 공격 소유자 설정은 알림보다 앞서며, 준비 검사는 미래의 별도 비동기 기본 스탯 초기화까지 보장하지 않는다. | 현재 테스트 캐릭터와 웨이브 흐름에서 적용 위치를 유지한다. 이후 초기화나 Running 소비자가 추가되면 순서를 다시 검증한다. |
| P1 조건부 | `Lobby/LobbyPermanentUpgrades.cpp:105`, `System/LevelFlowSubsystem.cpp:177,274` | 동일 ASC에 함수를 직접 다시 호출하면 이미 강화된 Base에 보너스를 더한다. 공격 속도 두 번째 호출의 계산 결과는 2.1에서 2.205다. 소스 검색에서 현재 호출자는 게임플로우 한 곳이며, 같은 `Running` 이벤트를 다시 보낸 PIE에서는 2.1로 유지됐다. | 현 단일 호출 계약을 유지한다. 다른 호출 경로를 추가하는 경우 ASC의 초기화 단위와 중복 정책을 함께 정의한다. |
| P1 | `System/LevelFlowSubsystem.cpp:233,235`, `Lobby/LobbyPermanentUpgrades.cpp:103` | 격리 메모리에서 보유한 최대 체력 행을 빼면 경고를 기록하고 두 강화를 모두 생략한다. cs48에서 기본 2.0과 100/100으로 실제 전투가 시작됐으며 적용 실패를 UI에 전달하는 호출은 없다. | 실패한 출격을 계속할지 결정하고, 기본 스탯으로 진행하는 경우 해당 출격에서 강화 적용 실패를 플레이어에게 알린다. |
| P1 조건부 | `Lobby/LobbyPermanentUpgrades.cpp:44`, `AbilitySystem/Attribute/BaseAttributeSet.cpp:20,42,64` | 체력 Base 50에 지속 GE 체력 ×1.5를 걸어 표시 75/100으로 시작했다. 최대 체력 +5 뒤 표시 82.5/105가 되어 결손 25가 22.5로 줄었다. 기준이 다른 값을 섞으면 체력 집계기가 보정량에도 배율을 적용한다. AttributeSet은 범위를 클램프하며 이 차이를 유지하지 않는다. | 최종 표시 체력의 결손 유지가 정책이면 체력 GE가 적용되기 전 순서를 보장하거나, 활성 GE를 포함한 보정 계약을 별도로 정의하고 테스트한다. |

## 검증 및 인계

- `ProjectYakuzaEditor Win64 Development` 성공, cs48 격리 에디터에서 `ProjectYakuza.` 자동화 83/83 통과, `git diff --check` 통과. 기존 Fab 모듈 의존성 및 테스트 BP의 Growth 이름 충돌 경고가 있었다.
- 일반 출격은 2.1과 105/105로 `Running` 및 적 생성을 확인했다. 지연 Pawn과 체력 ×1.5는 격리 메모리에서 재현했다. 테스트용 변경은 디스크 저장 없이 복원했다. 정상 콘텐츠가 현재 체력 배율을 출격 전에 부여하는 경로, 전투 중 리스폰, 패키징, 독립 팀 리뷰는 미검증이다.
- 검증 로그는 `%TEMP%/ProjectYakuza-recheck-after-main-editor-2026-12-30.log`와 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `recheck-cs45.log`, `recheck-cs48.log`, `recheck-after-main-evidence.json`이다.
- 리뷰 중 코드·공용 애셋 수정과 적용은 해당 없음이다. 검토 대상 4개 소스와 작업공간 세이브 해시가 검토 전후 일치했고, UVCS pending도 없었다. 커밋·PR·체크인은 미반영이다.

## cs48 작업공간 업데이트 후 재검증

- 같은 통합 브랜치 `9510691`과 원격 main 기준 `978ba9f`에서 작업공간 UVCS `/main cs48`이 서버 최신과 일치했다. 업데이트된 10개 파일을 서버에서 읽어 둔 cs48 사본과 해시로 비교했다.
- 시작 시 Unreal MCP 8000 포트 연결이 거부됐다. 실제 작업공간 `.uproject`를 UE `5.9.0-61469031`의 검증 에디터로 열고 MCP 8160에서 프로젝트 경로와 `RobbyLevel`을 확인했다. 구매는 임시 `-UserDir`의 새 프로필에서 실행했다. 기존 통과 빌드와 DLL 해시가 일치했다.
- 로비 상점의 구매 콜백으로 공격 속도와 최대 체력을 각각 1단계 구매했다. 재화가 200 → 100 → 0으로 차감됐고 두 번 모두 저장 메시지가 표시됐다.
- 실제 로비 출격 요청 뒤 `TestLevel`이 `Running` 상태를 유지하고 적을 생성했다. 공격 속도 2.0 → 2.1, 현재/최대 체력 100/100 → 105/105를 관측했다. 적 공격으로 16.96초에 `Player defeated`가 발생한 뒤 로비로 자동 복귀했다.
- 복귀한 로비에서 두 강화 단계가 1로 유지됐다. PIE를 종료하고 새로 시작하자 임시 저장 슬롯이 `Loaded`였으며, 다시 출격해 동일한 2.1과 105/105를 확인했다.
- `git diff --check` 통과. 작업공간의 원본 프로필과 관련 소스 4개 해시가 앞선 검증 기준과 일치했고 UVCS pending이 없었다. 이번 재검증은 PIE 중심으로 진행했다. 새 빌드·패키징은 해당 없음이다.
- 실행 로그와 수치 기록은 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559/`의 `verify-workspace-cs48.log`, `verify-workspace-cs48-evidence.json`에 있다.
