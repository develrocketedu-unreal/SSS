# 프로필 SaveGame 데이터 구조 추가
- 작업 ID / 작성자 / 날짜 / 상태 / 목표 / 완료 조건: profile-save-structure / Codex / 2026-12-24 / 구현 및 Editor 빌드 완료 / 영구 재화와 강화 보유 상태를 저장할 최소 SaveGame 구조 추가 / GAS Tag ID·강화 단계·재화 잔액·스키마 버전을 직렬화할 수 있는 UCLASS 작성
- 관련 이슈·PR·이전 보고서 / 분야·참고 문서: 해당 없음 / Gameplay·Shared·Integration / AGENTS.md 5~7절, 11절, 사용자 제공 GitHub·UVCS 버전관리 컨벤션
- 시작 UE 환경 / Unreal MCP 확인 결과 및 제한: UE 5.9; Rider `ue_status`는 `connected:false`. 로컬 Unreal MCP endpoint는 응답했고 읽기 전용 project-context 요청은 반환됐으나 context 문자열은 비어 있었음.
- 기준 Git 브랜치·SHA / 애셋 VCS 기준 리비전: `feature/profile-save` / `2873544a50ebc3cc5ea608d55660fa80e1a20c00` (`origin/main` 기준). UVCS `/main@ProjectYakuza/ProjectYakuza@sms1599@unity`, changeset 18, 시작 시 pending 없음.

## 변경 내용
- 파일·코드·설정 / 변경 애셋 경로·잠금·리비전: `Source/ProjectYakuza/Public/System/ProjectYakuzaSaveGame.h` 추가. `USaveGame` 파생 객체에 `SaveSchemaVersion`, `CurrencyBalance`, `FGameplayTag` 기반 영구 강화 ID와 단계 배열을 추가. Content 애셋은 수정하지 않았으며 UVCS pending 변경 없음.
- 공용 계약 / 영향받는 소비자: 저장 데이터 형태만 정의. 구매 처리, 로드/저장 호출, 시작 재화, 구체 강화 Tag·가격·효과는 구현/결정하지 않음. 임시 인게임 증강은 저장하지 않음.

## 검증
- 실제 검사·환경·조건·결과: UE 5.9 `ProjectYakuzaEditor Win64 Development` UBT 빌드 성공(사용자가 Live Coding 비활성화 후 실행). UHT·컴파일·링크 완료. `git diff --check` 통과. `Fab` → `ToolsetRegistry` 의존성 경고가 출력됐으나 빌드는 성공함.
- 실패 및 해결 여부 / 미검증 항목·이유: 첫 빌드는 Live Coding 활성으로 거부됐고 사용자가 Live Coding을 끈 뒤 재실행해 해결. Rider 솔루션 갱신은 Unreal Editor의 `Refresh Rider Project` 실행을 시도했으나 사용자의 Escape 입력으로 UI 조작이 중단되어 미검증. PIE/저장 슬롯 런타임 왕복은 구현 범위가 아니므로 미검증.

## 인계 및 후속 작업
- 완료 / 미완료 / blocker / 정확한 다음 단계: SaveGame 컨테이너 코드 및 Editor 타깃 빌드 완료. Rider 솔루션 갱신 상태 확인 필요. 실제 저장·로드 흐름은 별도 작업.
- 소스·애셋 적용 순서·호환 조합·복구 방법: 소스 전용 변경. Git 변경은 별도 PR 절차에 따름. 애셋 변경 없음.
- 수동 조치 / 가정 / 별도 지시 없이 선택한 결정: 새 프로필의 기본 재화는 0, schema version은 1. FGameplayTag를 강화 안정 ID로 사용하되 구체 Native Tag 등록은 후속 계약 확정 전 보류. UVCS 변경 없음.
