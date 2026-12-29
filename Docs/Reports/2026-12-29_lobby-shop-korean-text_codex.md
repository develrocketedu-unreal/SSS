# 로비 상점 재화·저장 문구 수정

- 작업 ID `lobby-shop-korean-text` · 작성자 Codex · 2026-12-29 · 로컬 적용 및 검증 완료. 로비 상점에서 재화 잔액과 구매 저장 성공 문구를 한국어로 표시한다.
- 분야는 Input / Presentation, Art / TA, Shared / Integration이다. `AGENTS.md`, `README.md`, [로비 강화 데이터](2026-12-24_lobby-upgrade-data_codex.md), [로비 상점·저장 작업](2026-12-28_lobby-test-shop-save-reload_codex.md)을 참고했다. 이 작업에 별도 PR은 없다.
- UE `5.9.0-61469031` Windows. 작업공간 Unreal MCP는 연결 거절로 응답하지 않았다. 임시 작업공간의 별도 에디터에서 MCP가 반환한 프로젝트 경로와 `RobbyLevel`을 확인했다.
- Git `feature/lobby-profile-load` `b86439563a6f896711cb0f157a110f91c4053e24`, 로컬 `origin/main` `0958971ae0e1cd2d1a8aab6ded72493148ba4cb0`. UVCS `/main` `cs37`. 대상은 작업공간에서 추가한 비공개 신규 패키지이며 게시 리비전과 공급자 체크아웃은 해당 없음이다. 서버 잠금 목록 조회는 권한 부족으로 미검증이다.

## 변경 내용

- `/Game/Game/UI/Lobby/WBP_LobbyTestShop.WBP_LobbyTestShop`의 `DisplayBalance`를 `재화: {Balance}`로, `DisplayPurchaseResult`의 성공 분기 문구를 `저장되었습니다`로 바꿨다. 잔액과 결과 상태를 전달하는 공용 계약의 변경은 해당 없음이다.
- 격리 작업공간에서 위젯을 저장하고 확인한 패키지를 로컬 대상에 반영했다. 원본 해시를 비교한 뒤 교체했다. 소스·설정 및 다른 애셋은 이번 변경 범위에 포함하지 않았다.

## 검증

- Event Graph 전후를 비교해 대상 문자열 두 개가 바뀐 것을 확인했다. UE 5.9에서 위젯 Blueprint 컴파일이 통과했고 저장된 패키지와 적용본의 해시가 일치했다.
- 격리 `RobbyLevel` PIE에서 `재화: 200`을 확인했다. 최대 체력 1단계를 구매한 뒤 `재화: 100`, `최대 체력 Lv.1`, `저장되었습니다`가 표시됐다. PIE를 종료하고 다시 실행하자 재화 100과 최대 체력 1단계가 복원됐다. 테스트에는 기존 로컬 빌드와 격리 프로필을 사용했다.
- `git diff --check` 통과. 새 C++ 빌드, 패키징 및 독립 리뷰는 미실시다.

## 인계 및 후속 작업

- 현재 로컬 소스 및 UVCS `cs37`과 위젯 패키지를 함께 사용한다. 위젯 게시와 Git 반영은 미실시다.
- 복구에 필요한 원본은 임시 작업 폴더 `ProjectYakuza-ShopText-d3d3ec75`의 `WBP_LobbyTestShop.original.uasset`에 있다. 구매 실패나 강화 항목의 영문 표시 변경은 요청 범위에 포함하지 않았다.
