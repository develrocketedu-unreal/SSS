# GitHub PR 기본 템플릿 추가

| 항목 | 내용 |
| --- | --- |
| 작업 ID · 작성자 · 날짜 | `pr-template` · Codex · 2026-12-17 |
| 상태 | 문서 검증 완료. 독립 검토와 병합 후 자동 입력 확인은 대기 중 |
| 목표와 완료 조건 | 팀 양식을 기본 브랜치에 반영한 뒤 새 PR 작성 화면에 다섯 개 섹션과 체크박스 여섯 개가 나타나는지 확인한다. |
| 분야 · 근거 | Shared / Integration. [프로젝트 지침](../../AGENTS.md) 11~14절, 팀 「GitHub · UVCS 버전관리 컨벤션」 5절, [GitHub 공식 문서](https://docs.github.com/en/communities/using-templates-to-encourage-useful-issues-and-pull-requests/creating-a-pull-request-template-for-your-repository) |
| 관련 이슈 · 이전 보고서 | 해당 없음. 이 작업을 제출하는 PR에서 최종 커밋과 검토 기록을 관리한다. |
| 기준 Git | `main` · `09ca943e58f83b6d08a4c221e2212441bd1aa437` |
| 엔진과 도구 | `ProjectYakuza.uproject`의 EngineAssociation은 5.9다. 작업 환경에서 Unreal MCP 연결이 거부되어 실행 중인 에디터 상태는 미검증이다. |
| UVCS | 에셋 변경·예약·게시 대상 없음. 작업 환경에 UVCS 클라이언트 설정이 없어 리비전과 잠금 상태는 미검증이다. |

## 변경 내용

- 기준 커밋에는 저장소 자체 PR 템플릿이 없었다. [기본 템플릿](../../.github/PULL_REQUEST_TEMPLATE.md)에 노션의 복사용 Markdown을 그대로 담았다.
- 새 PR 작성자와 검토자가 같은 양식으로 검증 결과, UVCS 의존성, 복구 절차를 확인할 수 있다. 기존 PR 본문, 브랜치 보호 규칙, 게임 코드, 설정, `Content/`는 변경하지 않는다.

## 검증

- Windows에서 기준 브랜치의 `.gitignore`와 `.gitattributes`를 적용한 임시 Git 저장소로 파일 경로와 추적 여부를 검사했다. `git check-ignore`에서 두 문서 모두 제외되지 않았고 `git diff --cached --check`를 통과했다.
- 원문 43줄 전체와 대조했다. 섹션 5개, 미선택 체크박스 6개, 병합 후 안내 주석 1개가 일치한다. 문서 내 상대 링크의 대상 경로도 확인했다.
- 문서 전용 변경으로 빌드·BP 컴파일·PIE는 해당 없음. GitHub의 새 PR 자동 입력은 기본 브랜치에 반영된 후 검증한다.

## 인계와 복구

1. 템플릿을 도입하는 PR은 본문을 수동으로 작성한다. 관련 없는 항목은 ‘해당 없음’, 실행하지 못한 검사는 ‘미검증’과 이유를 적는다.
2. 독립 검토와 최종 diff 확인 후 병합 담당자가 `Create a merge commit`으로 통합한다. UVCS에서 별도 적용할 변경은 없다.
3. 다음 작업 브랜치에서 새 PR 작성 화면을 열고 위 완료 조건을 확인한다. 양식에 문제가 있으면 문서 수정 PR을 만들거나 해당 변경을 되돌리는 PR을 제출한다.
