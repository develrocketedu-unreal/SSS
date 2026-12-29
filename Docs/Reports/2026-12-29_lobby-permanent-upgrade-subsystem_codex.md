# TestLevel 시작 시 로비 영구 강화 적용

- `lobby-permanent-upgrades` · Codex · 2026-12-29 · 설계 수정 및 로컬 검증 완료. 로비 코드에서 `TestLevel`의 플레이어 초기화 이후에 저장된 강화 단계를 반영한다.
- Gameplay · Shared / Integration. AGENTS.md와 [로비 강화 데이터](2026-12-24_lobby-upgrade-data_codex.md)를 참고했다. 연결된 PR 없음.
- Windows, UE `5.9.0-61469031`. Unreal MCP로 작업공간 `TestLevel`과 별도 검증 에디터를 확인했다. 검증 에디터는 격리 세이브를 사용했다.
- `feature/lobby-profile-load` `6709546bdd409273531b89378b373ea349673ee6`, `origin/main` `b6d955fce22a0b34b65186d56e88a2ed50d35b27`, UVCS `/main` `cs45` 기준이다.

## 변경 내용

- 전용 `GameInstanceSubsystem`을 `Private/Lobby/LobbyPermanentUpgrades.cpp`의 함수로 교체했다. 현재 싱글플레이 `TestLevel`에서 엔진의 월드 시작 이벤트를 받으면, 플레이어의 `BeginPlay`와 ASC 초기화가 완료된 것을 확인하고 적용한다. 현재 체력에도 최대 체력 증가분을 더한다.
- `LobbyShopService.h/.cpp`에 태그 기준 고유 행 조회를 두어 구매와 적용에서 함께 사용한다. 보유한 두 단계에서 보너스가 모두 유효할 때 GAS 기본값을 갱신한다. 공용 캐릭터·설정·저장 형식 및 애셋 변경은 해당 없음이다.

## 검증

- Win64 Development Editor 빌드와 기존 자동화 31개를 통과했다. 기존 Fab 의존성 및 테스트 BP의 `Growth` 이름 충돌 경고가 있었다.
- `RobbyLevel`에서 두 강화를 실제 상점 버튼으로 1단계씩 구매했다. `TestLevel` 전환, 재시작과 세이브를 읽는 새 PIE에서 공격속도 2.1, 체력 105/105를 확인했다. 같은 Pawn의 조종 이벤트 직후에도 값이 같았다. 인게임 증강은 해당 플레이에서 공격속도 2.52와 최대 체력 125까지 올렸고, 재시작 때 영구 강화 수치가 복원됐다.
- 격리 에디터 메모리에서 카탈로그의 최대 체력 행만 제외했다. 두 단계를 모두 보유한 상태로 `TestLevel`을 시작했을 때 공격속도 2.0과 체력 100/100이 유지됐으며, 찾을 수 없는 행은 로그에 남았다. 행을 다시 넣은 다음 새 PIE에서 두 보너스가 정상 적용됐다.
- `git diff --check`, 작업 범위와 애셋·실제 세이브 해시를 확인했다. 증거는 `%TEMP%/ProjectYakuza-LobbyUpgradeStats-459fd559`의 `start-hook-build-editor.log`, `start-hook-pie.log`, `start-hook-verification.jsonl`이다. 이 구성의 Cook·패키지 실행은 미검증이다.

## 인계

- UE Editor를 신규 빌드로 열고 UVCS `cs45` 애셋 조합에서 사용한다. 적용 범위는 현재 `TestLevel`의 월드 시작이다. 복구 범위는 새 로비 적용 파일과 로비 서비스의 공통 행 조회다. Git 반영·체크인·독립 리뷰는 미실시다.

## 직접 호출 연동 준비

- `Private/Lobby/LobbyPermanentUpgrades.h/.cpp`에 `ApplyToPlayer()`를 분리했다. 프로필을 읽고 두 보너스를 검증한 뒤 ASC에 적용하며 결과를 반환한다. `UBaseAttributeSet`에서 공격속도·최대 체력·현재 체력을 함께 제공하는 것을 확인했다.
- 기존 전투 코드에서는 `ACombatManager`가 플레이어 `BeginPlay`와 ASC 준비를 확인한 직후 `Waiting`에서 `Running`으로 전환한다. 그 분기에 호출을 연결하려면 공용 `CombatManager.cpp` 변경이 필요해 승인 요청 중이다. 현재 자동 등록은 기존 연동 동작을 유지한다.
- 격리 Editor 빌드와 기존 호출 경로를 통한 새 함수의 PIE 확인을 마쳤다. 저장된 1단계 두 개는 공격속도 2.1과 체력 105/105로 적용됐다. 격리 메모리에서 최대 체력 행이 없을 때 두 스탯 모두 기본값을 유지했다. 공용 소스·설정과 실제 애셋·세이브의 변경 없음은 Git 및 해시로 확인했다. 이번 검증 로그는 `apply-api-build-editor.log`, `apply-api-pie.log`, `apply-api-verification.json`이다.
