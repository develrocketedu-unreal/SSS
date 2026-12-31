# Mass Larvae 근접 공격 애니메이션

- mass-enemy-attack-animation / Codex / 2026-12-30 / 로컬 구현·검증 완료, 미게시
- 목표와 완료 조건은 기존 Mass Animation and Movement 이동 트랙을 유지하면서 공격한 인스턴스만 물기 동작을 재생하고 매 공격 후 기존 자세로 돌아가는 것이다.
- Gameplay · Presentation · Art/TA · Shared. AGENTS.md, [선행 공격 구현](2026-12-30_mass-enemy-basic-attack_codex.md), [이동 애니메이션](2026-12-29_mass-larvae-animation_codex.md), 설치 엔진 MassRepresentationAnimationProcessor, MassVisualizationComponent, AnimSequenceTransformProviderData 참고. 별도 이슈·PR 없음. 선행 명세에서 제외한 모션을 이번 사용자 요청으로 추가했다.
- UE 5.9.0-61469031 Win64. 시작과 정상 재실행 후 로컬 Unreal MCP로 ProjectYakuza TestLevel과 미저장 상태를 확인했다.
- Git feature/enemy-attack HEAD와 원격 main은 b6d955fce22a0b34b65186d56e88a2ed50d35b27이다. 선행 헤더 분리와 공격 구현 등 미커밋 변경을 포함한 조합에서 작업했다. UVCS ProjectYakuza/ProjectYakuza@sms1599@unity /main cs45 기준.

## 변경 내용

- Source/ProjectYakuza 아래 Public/Combat/Wave/StageWaveData.h 및 Private/Combat/Wave/StageWaveData.cpp에 선택형 AttackAnimation과 AttackBlendTime을 추가했다. 지정한 클립은 MovementProvider의 시퀀스 목록에 등록되어야 하고 레이어 2가 필요하다. 시퀀스 번호는 애셋 참조로 찾는다.
- Private/Combat/Enemy/MassEnemySubsystem.h 및 cpp에서 인스턴스 표시 데이터에 재생 상태를 추가했다. 공격자와 플레이어를 재검증한 뒤 GAS 호출 직전에 모션을 시작하고 공격 당시 방향을 표시용으로 저장한다. 유효한 공격 시도 기준이며 피해는 기존처럼 즉시 발생한다. 물기가 닿는 프레임에 맞춰 피해를 지연하지 않는다.
- 같은 폴더의 EnemyAttackPlayback.h와 EnemyAnimationProcessor.cpp에서 기존 레이어 0 기본 자세 및 레이어 1 이동 Blend Space 위에 레이어 2의 수동 재생 데이터를 제출한다. UE 5.9는 생략된 수동 레이어의 가중치를 0으로 설정하므로 배치 반영 후 엔티티별 트랙을 찾아 반복 공격에서도 가중치를 복원한다. 양끝 0.08초 블렌딩은 편집 가능한 초기값이다. 간격이 클립보다 짧으면 재생을 압축한다. 이동·충돌·쿨다운·GAS 수치는 유지했다.
- Private/Tests/Combat/MassEnemyTests.cpp에 AttackPlayback 검사를 추가했다.
- UVCS 계정 sms1599의 현 작업공간에서 아래 두 파일의 CO를 확인했다. 별도 서버 독점 잠금 표시는 없었다. 변경 changeset 미발행.
  - Content/Game/Enemies/Gameplay/Enemies/Animation/ASTP_MegaspikanLarvae.uasset 신규 체크아웃. 기존 Idle·Walk에 ANIM_MegaspikanLarvae_JumpBite 추가, 세 번째 Override 레이어의 RootMotionWeight는 0이다. 기존 메시와 스켈레톤이 같고 루트 모션이 꺼진 0.667초 클립을 선택했다.
  - Content/Game/Gameplay/Combat/Data/DA_TestStage_Waves.uasset 기존 체크아웃 유지. 세 웨이브에 동일 클립을 지정하고 구조체 내보내기 비교로 다른 설정이 유지됨을 확인했다.
- 원본 시퀀스·메시·맵·플레이어 BP는 이번에 변경하지 않았다. 기존 BP 체크아웃 및 개인 BS 작업 보존.

## 검증

- UE 5.9 ProjectYakuzaEditor Win64 Development 일반 빌드 및 링크 성공. Wave·Growth 자동 검사 32건 성공. 신규 검사는 선택적 미설정, 압축 재생, 시작·끝 블렌딩, 복귀와 재시작을 확인한다. git diff --check 통과.
- ASTP, 웨이브, JumpBite 모두 EditorValidator Valid. 두 애셋만 저장했다. PIE 종료 후 미저장 패키지 없음.
- TestLevel 단독 PIE에서 임시 사본으로 플레이어 자동 사격을 중지하고 적 한 마리를 생성했다. 이동 속도 입력 180cm/s에서 공격 가중치 0을 확인했다. 체력이 100→90→80→70으로 감소할 때마다 시퀀스 2의 위치가 처음부터 진행했다. 첫 공격 2.54초에 위치 0.072초·가중치 0.97, 3.16초에 가중치 0, 다음 공격 3.60초에 위치 0.126초·가중치 1이었다. 사망 후 Failed에서 가중치 0을 확인했다.
- 별도 PIE에서 공격 위치 0.307초·가중치 1인 화면과 종료 후 가중치 0인 화면을 일시정지해 플레이어를 향한 물기 자세와 대기 자세를 비교했다.
- 선행 1,000마리 시험과 같은 조건으로 PIE 사본에서만 공격력 0.1, 스폰 반경 1500~3000cm, 생성 가속 후 1배속으로 측정했다. 생존 및 인스턴스 1,000개, 측정 직후 가중치 양수 5개. Saved/Profiling/CSV/Profile(20261230_094423).csv 120프레임 평균 프레임 11.83ms, GT 11.80ms, 표시 1.039ms, 공격 판정 0.102ms, 피해 적용 0.0029ms. 단기 표본으로 지속 성능을 보장할 수 없다.
- Cook·Shipping, 다른 메시와 장시간 부하, 클립별 타격 프레임 정합성은 미검증이다.

## 인계 및 후속 작업

- 헤더 분리·근접 공격을 포함한 소스를 먼저 빌드하고 선행 플레이어 BP와 이번 ASTP·웨이브를 함께 적용한다. 복구 시 웨이브의 AttackAnimation만 먼저 비운 뒤 ASTP의 추가 레이어와 시퀀스를 원복하고 이번 코드만 되돌린다. 선행 공격 설정은 유지한다.
- 커밋·푸시·PR·병합·UVCS 체크인·독립 검토 미실시. 통합 전 담당자가 호환 리비전 및 리뷰를 확인하고 체크아웃을 인계한다.
