# Mass 일반 적의 걷기 애니메이션 분석

- mass-larvae-animation-analysis / Codex / 2026-12-29 / 분석 완료. 목표는 2웨이브의 걷기 전환 실패 원인과 UE 5.9 적용 경로를 확인하는 것이다. 구현은 이번 범위에서 제외했다.
- Gameplay, Presentation, TA, Shared. AGENTS.md, [기존 Mass 전환](2026-12-28_mass-enemy-refactor_codex.md), [UE 5.9 릴리스 노트](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-release-notes?application_version=5.9), 설치 엔진 MassRepresentation 및 AnimSequenceTransformProviderData 소스 참고. 관련 PR 없음.
- ProjectYakuza UE 5.9.0-61469031 Win64. Unreal MCP 연결 정상. TestLevel과 애셋, AnimGraph, PIE 런타임 조회 가능.
- Git feature/mass-enemy HEAD 및 origin/main 0958971ae0e1cd2d1a8aab6ded72493148ba4cb0 + 기존 로컬 변경. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs37 + 기존 BP_WraithCharacter 및 DA_TestStage_Waves 체크아웃 변경. 기존 private 파일 유지.

## 변경 내용

- 이 보고서만 추가했다. 코드·설정·애셋·잠금·API 변경 없음.
- DA_TestStage_Waves의 1웨이브는 SkeletalCube, 30초 및 60초 시작 웨이브는 SK_MegaspikanLarvae와 ABP_MegaspikanLarvae다. 해당 AnimGraph는 TryGetPawnOwner.GetVelocity의 XY 크기로 5cm/s 초과 시 Walk, 2cm/s 미만 시 Idle에 들어간다. 전환은 0.15초다.
- UMassEnemySubsystem::Spawn은 AEnemySpawner 소유의 USkeletalMeshComponent를 만든다. UEnemyChaseProcessor가 계산한 개별 속도는 FEnemySimulationFragment에 있지만 표현에는 월드 Transform만 전달한다. 스포너는 Pawn이 아니므로 기존 속도 입력이 끊긴다.

## 검증

- TestLevel 단독 PIE 2웨이브의 30.97~31.26초, 42.59~42.87초에 각각 Larvae 한 개를 표본으로 관측했다. 이동 속도는 약 180cm/s, AnimInstance는 ABP_MegaspikanLarvae_C, Pawn은 None, 소유자는 BP_EnemySpawner, 소유자 속도 0, PauseAnims는 false였다. 27개 본의 컴포넌트 공간 위치 변화 최댓값은 각각 4.37cm, 4.31cm였다. 포즈는 갱신되며 Walk 진입 조건이 충족되지 않는다는 진단이다. 상태 이름은 직접 조회하지 않았다.
- 종료 후 TestLevel, PIE 종료 및 미저장 콘텐츠 없음 확인. 신규 구현·빌드·Cook·성능 측정은 하지 않았다. 기존 큐브 측정은 애니메이션 성능 근거로 사용하지 않는다.

## 인계 및 후속 작업

- 단기 복구안은 Mass 전용 AnimBP에 실제 수평 속도를 전달해 기존 Idle/Walk 전환을 재사용하는 것이다. 정지 프레임에도 0을 전달한다. 기존 Actor용 AnimBP 경로는 보존한다.
- 대규모 적용안은 실험 기능인 MassGameplay의 MassRepresentation과 Instanced Skinned Mesh를 Larvae에만 시범 적용하는 것이다. 기존 MassCore·MassEntity 외 의존성과 표현 처리 단계가 필요하다. MassCharacters의 Actor 기반 핸들러 도입은 전제하지 않는다.
- 이동은 기존 Processor가 확정한다. 현재 수동 실행 Tick과 표현 단계의 순서를 맞추고 FTransformFragment, Representation, LOD, 공유 서브시스템, 시각화에 필요한 태그와 Fragment를 구성한다. 표현용 Transform은 확정된 위치의 단방향 복사본으로 관리한다. 이동 처리 중복과 한 프레임 지연을 검사한다.
- Larvae용 UAnimSequenceTransformProviderData에 Idle 및 루트 모션 없는 Walk를 등록한다. 먼저 FMassRepresentationAnimationFragment의 기본 AutoPlay로 전환을 확인한다. 이후 필요하면 레이어 1의 FMassRepresentationAnimationBlendSpaceLayersFragment에 속도 기반 BlendPosition을 쓰고 0~180cm/s에서 검증한다. UMassConsumeInstancedSkinnedMeshAnimationProcessor가 소비하기 전에 값을 기록한다. MeshOffset, LOD, 화면 크기별 애니메이션 정지, 사망 시 인스턴스 정리도 확인한다.
- 승인 후 소스와 플러그인 설정 빌드, 호환 표현 데이터 및 테스트용 웨이브 적용 순서다. 기존 표현과 중복 생성하지 않는다. 100·500·1000마리에서 동일 카메라로 이동·정지·재출발·밀집·사망 및 CPU/GPU를 비교한다. 실패 시 기존 개별 메시 표현으로 복귀한다. 게시·체크인·병합 없음.
