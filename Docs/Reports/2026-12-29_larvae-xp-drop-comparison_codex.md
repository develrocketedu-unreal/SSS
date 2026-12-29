# Larvae 부모·자식 BP와 Mass 보상 비교

- larvae-xp-drop-comparison / Codex / 2026-12-29 / 분석 완료. 목표는 적 클래스 교체에 따른 오브 생성과 수량을 구분하는 것이다.
- Gameplay·Growth. AGENTS.md, [브랜치 개요](2026-12-29_mass-enemy-branch-overview_codex.md), 현재 BP 그래프와 로컬 웨이브 참조. 별도 이슈·PR 없음.
- UE 5.9.0-61469031 ProjectYakuza TestLevel, Unreal MCP 사용 가능. 그래프·기본값 확인 및 PIE 시험.
- feature/mass-enemy d5685d017f46f7096af7a07a98c6920c962dd5fa, origin/main edf78c11ed45483a196df119810541e9ba406692, UVCS ProjectYakuza/ProjectYakuza@sms1599@unity cs38 및 로컬 DA_TestStage_Waves 변경 기준.

## 변경 내용

분석 문서만 추가했다. 소스·BP·애셋·설정·예약 변경 없음. 기존 MassEnemySubsystem.cpp와 XPOrb.h의 로컬 수정 및 미저장 BP_YakuzaGameMode를 보존했다.

## 검증

- /Game/Game/Enemies/BP_TestEnemy_Larvae는 AEnemyCharacter의 자식이다. /Game/Game/Gameplay/Growth/Tests/BP_GrowthEnemy는 이를 상속하고 OnDeath에서 현재 위치에 BP_XPOrb를 AlwaysSpawn으로 생성한다. XPReward 기본값은 50이다. 부모에는 해당 그래프가 없다.
- 메시 SK_MegaspikanLarvae, 애니메이션 ABP_MegaspikanLarvae, AI BP_EnemyAIController, 반경 42cm, 반높이 96cm, 최고 보행 속도 180cm/s와 기본 공격력 10은 동일하다.
- EnemyCharacter.cpp의 사망 델리게이트를 구독하는 XPDropSubsystem.cpp는 ConfigureDrops와 실제 클래스 경로에 일치하는 등록값이 필요하다. Asset Registry에 XPDropData 테이블이 없었다. 향후 자식까지 등록하면 BP 보상과 중복될 수 있다.
- EnemySpawner.cpp의 Mass 경로는 EnemyClass를 인스턴스화하지 않는다. MassEnemySubsystem.cpp는 정의의 OrbClass와 XP를 보관해 사망 시 사용한다. 현재 세 웨이브 모두 Use Mass가 켜져 있고 EnemyClass는 BP_GrowthEnemy, 오브는 BP_XPOrb, XP는 10·50·50이다.
- TestLevel PIE에서 런타임 웨이브 사본에 한 마리만 생성하고 추가 스폰을 멈췄다. 자동 공격으로 생존 수가 1에서 0이 된 뒤 오브 수와 XPAmount를 확인했다. Actor는 즉시 획득을 피하려고 이동을 중지했다.

| 생성 방식 | EnemyClass | 보상 결과 |
|---|---|---|
| Actor | BP_TestEnemy_Larvae | 0개 |
| Actor | BP_GrowthEnemy | 1개, 50 XP |
| Mass 1웨이브 항목 | BP_TestEnemy_Larvae | 1개, 10 XP |
| Mass 2웨이브 항목 | BP_TestEnemy_Larvae | 1개, 50 XP |

3웨이브는 데이터만 확인했다. 실행 중인 에디터 기준이며 로컬 C++ 변경의 재빌드 및 패키지 검사는 미실시다. 종료 후 기존 미저장 게임 모드만 남았다.

## 인계 및 후속 작업

Mass 유지 시 보상은 웨이브 정의에서 조정한다. 부모 Actor로 전환할 경우 별도 보상 설정이 필요하다. 임시 조건은 PIE 종료로 폐기했다. 적용·복구·독립 리뷰·게시는 해당 없음.
