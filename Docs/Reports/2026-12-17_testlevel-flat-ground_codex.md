# TestLevel 평면 바닥 구성

- 작업 ID `testlevel-flat-ground`, 작성자 Codex, 날짜 2026-12-17, 상태 로컬 저장 완료
- 목표는 기존 TestLevel에 테스트용 평면 바닥을 만드는 것이다. 에디터에서 크기·표면 높이·충돌·가시성·저장을 확인하는 것을 완료 기준으로 삼았다.
- 분야는 Art / TA와 Shared / Integration이다. `AGENTS.md` §§9–15를 적용했다. 관련 이슈·PR·이전 보고서는 해당 없음.
- Unreal MCP 사용 가능. UE `5.9.0-61469031`의 ProjectYakuza 에디터에서 열린 맵 `/Game/Game/Levels/TestLevel`을 조회했다. 수정 전 대상 맵은 저장된 상태였으며 PIE는 종료 상태였다.
- 기준 Git은 `main` 및 로컬 `origin/main`의 `6233fad0bdcc8531a6428c46ecda19a321b51ac3`이다. UVCS의 ProjectYakuza 작업공간은 `/main` 기준 changeset `1`이며, 대상 맵은 현재 작업공간에서 새로 추가된 파일이었다. 타인 체크아웃과 충돌이 없었으며 맵에 외부 액터 패키지가 없었다.

## 변경 내용

- `Content/Game/Levels/TestLevel.umap` 안에 엔진 기본 Cube를 쓰는 Static Mesh Actor `TestGround`를 배치했다. 바닥은 X/Y 각각 −2500~2500cm, Z −20~0cm이며 윗면은 월드 원점 높이 Z=0이다.
- 같은 맵에 이동형 Directional Light `TestLevelLight` 하나를 배치했다. 기존 기본 월드 액터를 유지하고 새 장식이나 개별 메시 패키지를 만들지 않았다. 공용 코드·설정과 소비 계약 변경은 해당 없음. UVCS 체크인은 미반영이다.

## 검증

- 에디터에서 바닥 경계 상자를 조회했다. 중앙과 (2400, 2400)cm의 Pawn 프로파일 충돌, (−2400, −2400)cm의 Visibility 충돌이 Z=0에서 예상한 메시를 맞혔고, 바깥쪽 (2600, 0)cm에서는 충돌이 없었다.
- 에디터 뷰포트 캡처에서 평면 가시성을 확인했고, 조명 Mobility가 Movable임을 조회했다. 레벨 저장 후 dirty 상태가 false였으며 디스크의 맵 패키지에서 두 액터 이름과 SHA-256 `3C663153DBB2DB40CAAE1A705C7C08F7A56A63E5FB771FDD73A9F0048C6E8642`를 확인했다.
- PIE와 Cook은 미실행이다. 이번 검증은 에디터의 맵 배치, 가시성, 충돌과 저장을 대상으로 했다.

## 인계 및 후속 작업

- 에디터에 TestLevel을 열어 둔 상태다. 별도 소스 적용 순서나 빌드는 필요 없다. 이 작업에서 생성한 바닥과 조명을 Editor의 Undo로 되돌릴 수 있다.
- 저장 전 맵의 검증된 백업은 `%TEMP%/ProjectYakuza-TestLevel-7749acc91d64417781028468b1e4b153/TestLevel.umap`이다. 원본 SHA-256은 `2EE4B80A4E2C2B28006393576D9ACE8A3A7817B8B7033A99C9029D82A319647A`다.
- 크기는 요청에 따라 50 × 50m로 선택했다. 바닥이 Lit 뷰에서 보이도록 조명 하나를 배치했다.
