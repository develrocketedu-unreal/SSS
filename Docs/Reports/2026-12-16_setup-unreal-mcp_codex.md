# ProjectYakuza Unreal MCP 연결

- 작업 ID `setup-unreal-mcp` / 작성자 Codex / 날짜 2026-12-16 / 상태 완료
- 목표 및 완료 조건은 ProjectYakuza 에디터에 Unreal MCP를 연결하고, 읽기 전용 호출과 새 Codex 클라이언트에서 연결을 확인하는 것이다.
- 관련 작업은 TopDownTest GAS 이식이다. 분야는 Shared / Integration이며 `AGENTS.md` §10, §11, §14를 적용했다. 관련 이슈·PR은 해당 없음.
- 시작 환경은 설치된 UE `5.9.0-61469031`과 `ProjectYakuza.uproject`다. 에디터가 닫혀 있었고 Codex에 Unreal MCP가 미등록 상태였다. 이전 에디터 로그에 기록된 주소로 연결을 시도했으나 응답이 없었다.
- ProjectYakuza 기준 Git 브랜치·SHA는 해당 없음. 프로젝트 루트에서 Git 저장소를 찾지 못했다. 애셋 VCS 기준 리비전은 확인 불가. UVCS CLI에서 해당 경로에 작업공간이 없음을 확인했다.

## 변경 내용

- 프로젝트의 `.codex/config.toml`과 Codex 사용자 설정에 서버 이름 `unreal`과 로컬 주소 `http://127.0.0.1:8000/mcp`를 등록했다. 프로젝트 설정 추가 후 CLI에서 서버를 찾지 못해 해당 서버를 사용자 설정에도 등록했다.
- 닫혀 있던 ProjectYakuza를 기존 UE 설치에서 `-ModelContextProtocolStartServer` 인수로 실행했다. 엔진 설치본과 UE 프로젝트 설정에 영구 변경을 적용할 필요는 없었다.
- 공용 API·소스·애셋 변경, 애셋 잠금 및 리비전, Git 반영은 해당 없음.

## 검증

- `127.0.0.1:8000` 리스너의 소유 프로세스와 `ProjectYakuza.uproject` 실행 경로 및 에디터 창 제목을 대조했다.
- MCP `initialize` 응답에서 서버 `unreal-mcp`, UE `5.9.0-61469031`, 프로토콜 `2025-11-25`를 확인했다. `GetCurrentLevel`은 `/Game/TopDown/Lvl_TopDown`을 반환했다.
- Blueprint `GetParent`에서 `BP_TopDownCharacter`의 부모 `/Script/Engine.Character`를 확인했다. GAS `FindAttributeSetClasses`는 엔진 테스트 AttributeSet 두 개를 반환했다. 에셋 조회 도구도 목록에 표시됐다.
- Codex CLI `mcp get unreal`에 서버가 표시됐고, 별도로 실행한 새 Codex 앱 서버의 `mcpServerStatus/list`에서 Unreal 도구 네 개가 로드됐다. 진행 중인 Rider 대화에서 네이티브 도구 목록을 즉시 갱신하는 동작은 미검증이며, 해당 대화에서 로컬 MCP에 직접 호출해 검증했다.
- 애셋 저장·수정, GAS 이식, 빌드 및 PIE 검증은 해당 없음.

## 인계 및 후속 작업

- 에디터와 MCP 서버는 실행 중이다. 이후 GAS 작업 시 현재 프로젝트와 에셋 작업공간·예약을 다시 확인한다. GAS 이식은 연결을 우선해 달라는 요청에 따라 대기 중이다.
- 팀 통합에 적용할 소스·애셋 조합과 순서는 해당 없음. 개인 서버 등록을 되돌릴 때는 `codex mcp remove unreal`을 사용하고, 프로젝트 등록도 되돌릴 경우 `.codex/config.toml`의 동일 항목을 제거한다.
- 포트는 UE 설치본과 현재 에디터 로그에 나타난 기본값 8000을 사용했다. 이후 에디터를 다시 열었을 때 서버가 자동으로 시작되지 않으면 동일 실행 인수로 시작하거나 에디터에서 Model Context Protocol 서버를 시작한다.
