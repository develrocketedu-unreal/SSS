# 로비 프로필 개발용 화면 메시지

- 작업 ID `lobby-profile-debug-display` · 작성자 Codex · 2026-12-28 · 구현 및 화면 확인 완료
- 정식 로비 UI 연결 전 재화 잔액과 강화 단계를 게임 화면 좌측 상단에서 확인한다.
- 분야는 Input / Presentation, Shared / Integration이다. AGENTS.md §§5–6, 8, 10–14와 [로비 강화 및 프로필 슬롯 로드 보고서](2026-12-28_lobby-upgrade-tags_codex.md)를 참고했다. 선행 프로필 로드는 PR #12에서 검토 중이다.
- UE `5.9.0-61469031`. 작업 시작 시 에디터가 닫혀 있었고 Unreal MCP 읽기 호출은 연결 실패였다.
- Git `feature/lobby-profile-load` 기준 `173c91bbf9b1d8adf11615b4bce01622bad28e37`, 시작 원격 main `beab41692d8e16caea562740ac59df015777e41e`. UVCS 로컬 changeset 29, 서버 head 32, 기존 로비 테이블·CSV 체크아웃 상태였다.

## 변경 내용

- 기존 `UProjectYakuzaProfileSubsystem`에서 슬롯 로드 직후 개발용 화면 메시지를 한 번 표시한다. 기존 프로필 조회 API로 재화와 각 행의 태그에 해당하는 강화 단계를 읽는다.
- `DefaultGame.ini`에서 기존 `DA_LobbyUpgradeDataAsset`을 지정했다. 엔진 화면 메시지로 15초간 표시하고 Output Log에도 동일 값을 남긴다. 프로필 조회 실패는 오류 메시지로 표시한다.
- 이번 추가 UVCS 애셋 변경과 공용 저장 계약 변경은 해당 없음.

## 검증

- UE 5.9 Win64 Development Editor 빌드와 `git diff --check`를 통과했다. 기존 엔진 Fab 의존성 경고가 출력됐다.
- 격리된 사용자 디렉터리에서 기본 `TestLevel`을 스탠드얼론으로 실행했다. 빈 프로필 기준 `Currency: 0`, `AttackSpeed: Lv.0`, `MaxHealth: Lv.0`을 Output Log와 1280×720 좌측 상단 캡처에서 확인했다. 캡처는 UI를 포함한 엔진 screenshot 명령을 사용했다.
- PR #12 head `7124c31284ec582933650212b92be846d5f4d531`에서 값이 들어 있는 슬롯으로 재검증했다. 시작 시 Unreal MCP로 ProjectYakuza와 `TestLevel`을 확인했다.
- 격리된 사용자 디렉터리에 UE 저장 API로 재화 1,250, 공격속도 2단계, 최대 체력 4단계인 테스트 슬롯을 생성했다. 강화 저장 순서는 최대 체력 → 공격속도로 구성했다. 실제 `TestLevel` 스탠드얼론의 좌측 상단과 Output Log에 `Currency: 1250`, `AttackSpeed: Lv.2`, `MaxHealth: Lv.4`가 테이블 순서로 표시됐다. 실행 전후 테스트 슬롯의 내용은 일치했다.
- 추가 검증 증거는 임시 작업 폴더 `ProjectYakuza-PopulatedProfile-26a0d686af/IsolatedUser`의 `profile-values.log`와 `Saved/Screenshots/WindowsEditor/PopulatedProfile00000.png`에 있다. 실패 상태의 화면 캡처, 최신 main 통합 빌드, PIE, 패키징, 독립 리뷰는 미실시다.

## 인계 및 후속 작업

- 화면 표시 코드가 PR #12에 반영됐다. 이번 추가 검증에서는 소스·설정·애셋을 수정하지 않았으며 검증 기록의 커밋·push와 UVCS 체크인은 미반영이다.
- 프로필 로드 소스와 태그가 들어 있는 로비 테이블이 있는 환경에서 표시를 사용한다. 정식 로비 UI 연결 후 개발용 출력 코드와 설정을 정리한다.
- 별도 지시 없이 15초 표시와 기술용 행 이름을 선택했다. `[LobbyProfileDebug]`의 `UpgradeData` 설정을 비우면 표시를 끌 수 있다.
