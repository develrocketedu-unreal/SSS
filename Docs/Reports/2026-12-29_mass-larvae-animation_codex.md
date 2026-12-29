# Mass 적 Larvae 이동 애니메이션

- 작업 ID mass-larvae-animation / Codex / 2026-12-29 / 로컬 구현 및 PIE 확인 완료, 미게시
- 목표와 완료 조건은 TestLevel 1웨이브 큐브를 유지하고 2·3웨이브에서 개별 Pawn 없이 실제 이동 속도로 Larvae 대기와 걷기를 재생하는 것이다.
- Gameplay, Presentation, Art/TA, Shared 분야. AGENTS.md, SSS_Mass_Entity_Refactoring_Codex_Spec.md, [이전 구현](2026-12-28_mass-enemy-refactor_codex.md), [원인 분석](2026-12-29_mass-larvae-animation-analysis_codex.md), UE 5.9 설치 소스 및 [릴리스 노트](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-release-notes?application_version=5.9) 참고. 별도 이슈·PR 없음.
- Unreal MCP 사용 가능. UE 5.9.0-61469031 ProjectYakuza TestLevel에서 Python, 애셋 편집, PIE, 화면 조회 사용. 재실행 후 재연결 확인.
- Git feature/mass-enemy HEAD 및 origin/main 모두 0958971ae0e1cd2d1a8aab6ded72493148ba4cb0. 기존 Mass 전환 미커밋 작업 위에 구현했다. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs37 기준. 변경 changeset 미발행.

## 변경 내용

- 기존 ABP의 Pawn 속도 조회는 스포너 소유 메시에서 동작하지 않았다. ProjectYakuza.uproject에서 실험 기능 MassGameplay를 활성화하고 ProjectYakuza.Build.cs에 MassRepresentation을 Private으로 추가했다.
- Source/ProjectYakuza 아래 Public/Combat/Wave/StageWaveData.h와 Private/Combat/Wave/StageWaveData.cpp에 선택형 MovementProvider 및 메시·레이어·시퀀스·BlendSpace 검사를 추가했다. 미지정 시 기존 경로를 사용한다. Private/Tests/Combat/MassEnemyTests.cpp에 불완전한 설정 거부 검사를 추가했다.
- Private/Combat/Enemy/MassEnemySubsystem.h 및 .cpp, EnemyAnimationProcessor.cpp에서 월드 전용 MassVisualizer와 애니메이션 프래그먼트를 사용한다. 기존 추적 계산 직후 이전·현재 변환과 평면 실속도(cm/s)를 엔진의 인스턴스 스킨드 메시 및 애니메이션 처리기에 전달한다. 마지막 제거도 일괄 반영한다. 추적·피해·GAS 규칙은 유지했다.
- 플러그인 활성화 이후 초기 PIE에서 Mass 처리 중 동기 생성이 막혀 적이 생성되지 않았다. Private/Combat/Wave/CombatManager.cpp의 틱을 TG_PostUpdateWork로 옮겼다. 재빌드 후 BP 기본값과 스폰을 확인했다.

### UVCS 변경 경로

현재 작업공간에서 다음 세 파일의 체크아웃을 확인했다. 공유 메시와 재질은 승인된 플래그만 편집했다.

- Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset — 기존 체크아웃, 2·3웨이브 MovementProvider 연결. AnimClass 유지
- Content/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.uasset — LOD0 Optimize for Instancing 활성화
- Content/Game/Enemies/Megaspikan/MegaspikanLarvae/Materials/M_MegaspikanLarvae.uasset — Used with Instanced Skinned Mesh 활성화

다음 두 파일은 UVCS Added 상태다. 패키지 경로는 Content/를 /Game/으로 바꾸고 확장자를 제외한다.

- Content/Game/Enemies/Gameplay/Enemies/Animation/BS_MegaspikanLarvae_Movement.uasset — 1D BlendSpace, 기존 ANIM_MegaspikanLarvae_Idle과 Walk를 0과 180 cm/s에 배치
- Content/Game/Enemies/Gameplay/Enemies/Animation/ASTP_MegaspikanLarvae.uasset — AnimSequenceTransformProviderData, 기본 Idle 레이어 0과 이동 BlendSpace 레이어 1. 루트 모션 없이 시뮬레이션이 위치를 결정한다.

기존 BP_WraithCharacter 체크아웃과 개인 BS_Wraith_CombatMovement는 이번 변경에서 제외했다.

## 검증

- Win64 Development Editor 일반 빌드 및 재실행 성공. ABP_MegaspikanLarvae, BP_TestEnemy_Larvae, BP_GrowthEnemy, BP_EnemySpawner, BP_CombatManager 컴파일 오류 없음. 메시 검증에서 요구한 인스턴싱 설정과 PIE에서 기본 재질 대체를 유발한 사용 플래그를 수정했다. 최종 PIE에서 재질 경고 재발 없음.
- ProjectYakuza.Wave의 DataAndBudget, MassEnemy 및 Growth.Augment의 UniqueCandidates, InsufficientPool 총 4건 성공. git diff --check 통과.
- TestLevel에서 초기 시간 가속 및 자동 공격 중지로 웨이브 전환 확인. 90.05초에 Completed, 큐브 20개와 Larvae 80개가 함께 보였다. 정지 트랙 12개에서 속도 0, 플레이어 이동 후 일부 트랙에서 161.5~177.25 cm/s 및 재생 위치 변경을 확인했다. 원본 재질과 모델은 화면에서 확인했다. 개별 본 변형의 프레임별 대조는 미실시.
- 별도 PIE에서 저장하지 않는 런타임 복사본으로 Larvae만 초당 30마리, 반경 1500~3000 cm로 생성하고 상한을 단계별로 올렸다. 각 구간 인스턴스 수와 생존 수 일치, 개별 스켈레탈 컴포넌트·EnemyCharacter·AIController 각각 0. 전투 중지 시 생존 개체 유지, PIE 스포너 제거 후 인스턴스 컴포넌트 없음. 종료 후 미저장 맵·콘텐츠 없음.
- Windows 11, Ryzen 5 5600X, RTX 3060 Ti. Saved/Profiling/CSV의 20261229 Profile 기록에서 각 36프레임 평균, 시간 단위 ms. 메모리는 에디터 전체 PhysicalUsedMB다.

| CSV 시각 | 개체 수 | 자동 공격 | 프레임 | 게임 스레드 | GPU | 추적 | 표현 | MB |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| 092953 | 100 | 끔 | 13.41 | 13.32 | 4.63 | 0.32 | 0.15 | 5021 |
| 093013 | 500 | 끔 | 12.51 | 12.50 | 6.59 | 0.86 | 0.49 | 4967 |
| 093036 | 1000 | 끔 | 14.22 | 14.21 | 8.73 | 1.56 | 0.99 | 4977 |
| 093043 | 1000 | 켬 | 13.76 | 13.74 | 8.73 | 1.43 | 0.99 | 4980 |

짧은 표본이고 화면 내 개체 수는 통제하지 않았다. 공격 유무의 성능 차이나 지속 프레임 보장 근거로 사용할 수 없다. PIE 중 에디터 월드 조회 오류 1회는 종료 후 정상 조회했다. 기존 증강 데이터 경고는 범위 밖이다. Cook·Shipping, 장시간 부하 및 공유 메시를 사용하는 일반 Actor의 별도 플레이는 미검증이다.

## 인계 및 후속 작업

- 기존 Mass 전환을 포함한 Git 소스와 플러그인을 먼저 빌드하고 위 다섯 애셋을 함께 받아 TestLevel을 연다. 기존 main 단독으로는 새 필드와 표현을 사용할 수 없다. 저장된 웨이브 상한은 변경하지 않았다.
- 별도 지시 없이 기존 이동 계산을 유지하고 단일 표현 단계에서 거리별 애니메이션 생략을 끈 구성을 선택했다. 이후 패키지에서 장시간 밀집 전투, 일반 Actor 재질 및 보행을 확인한다.
- 복구 시 기존 작업을 보존한 상태에서 웨이브 제공자 연결부터 해제하고 신규 참조 제거 확인 후 공유 플래그와 이번 소스 변경을 함께 되돌린다. cs37에 없는 이전 Mass 웨이브 작업을 보존해야 하므로 파일 전체를 일괄 복원하지 않는다.
- 독립 검토·Git 커밋·UVCS 체크인·병합 미실시. 담당자가 고위험 독립 검토 2명과 호환 리비전 조합을 확보하고 통합 확인 후 예약을 인계한다.
