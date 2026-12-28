#include <limits>
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/EnemyCharacter.h"
#include "Combat/Wave/WaveSpawnBudget.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaveDataTest, "ProjectYakuza.Wave.DataAndBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWaveDataTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UStageWaveData> Data(NewObject<UStageWaveData>());
	TestFalse(TEXT("Empty waves"), Data->GetValidationError().IsEmpty());
	FWaveDefinition& Wave = Data->Waves.AddDefaulted_GetRef();
	Wave.MaxAliveEnemies = 1000;
	Wave.SpawnRate = 30.f;
	FEnemySpawnEntry& Entry = Wave.EnemyEntries.AddDefaulted_GetRef();
	TestFalse(TEXT("Null enemy"), Data->GetValidationError().IsEmpty());
	Entry.EnemyClass = AEnemyCharacter::StaticClass();
	TestFalse(TEXT("Abstract enemy"), Data->GetValidationError().IsEmpty());
	Entry.EnemyClass = LoadClass<AEnemyCharacter>(nullptr, TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));
	if (!TestNotNull(TEXT("Test enemy class"), Entry.EnemyClass.Get()))
	{
		return false;
	}
	Entry.SpawnWeight = -1.f;
	TestFalse(TEXT("Negative weight"), Data->GetValidationError().IsEmpty());
	Entry.SpawnWeight = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("NaN weight"), Data->GetValidationError().IsEmpty());
	Entry.SpawnWeight = 1.f;
	// 가중치 1, 0, 3을 배치해 경계값 0.25에서 가운데 항목을 건너뛰는지 확인한다.
	const FEnemySpawnEntry Copy = Entry;
	Wave.EnemyEntries.AddDefaulted_GetRef().SpawnWeight = 0.f;
	Wave.EnemyEntries.Add(Copy);
	Wave.EnemyEntries.Last().SpawnWeight = 3.f;
	TestTrue(TEXT("Valid 1000 wave"), Data->GetValidationError().IsEmpty());
	TestEqual(TEXT("First interval"), Wave.SelectEntry(0.249), 0);
	TestEqual(TEXT("Boundary skips zero"), Wave.SelectEntry(0.25), 2);
	TestEqual(TEXT("Rounded endpoint"), Wave.SelectEntry(1.0), 2);
	TestEqual(TEXT("Full population"), WaveSpawn::NormalCap(Wave, 0), 1000);
	TestEqual(TEXT("Reserve four bosses"), WaveSpawn::NormalCap(Wave, 4), 996);
	TestEqual(TEXT("Hitch budget"), WaveSpawn::Accumulate(Wave, 5., 6., 10., 9.), 6.);
	Wave.MaxAliveEnemies = 1001;
	TestFalse(TEXT("Above hard limit"), Data->GetValidationError().IsEmpty());
	Wave.MaxAliveEnemies = 1000;
	const FWaveDefinition Second = Wave;
	Data->Waves.Add(Second);
	TestFalse(TEXT("Duplicate start"), Data->GetValidationError().IsEmpty());
	Data->Waves.Last().StartTime = 30.f;
	TestEqual(TEXT("Unconfigured multiplier"), Data->GetSpawnScaling(0, 15.).HealthMultiplier, 1.f);
	FEnemyStatScaling& Scaling = Data->Waves.Last().StatScaling;
	Scaling.HealthMultiplier = 0.f;
	TestFalse(TEXT("Reject zero health"), Data->GetValidationError().IsEmpty());
	Scaling.HealthMultiplier = 2.f;
	Scaling.AttackPowerMultiplier = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("Reject NaN power"), Data->GetValidationError().IsEmpty());
	Scaling.AttackPowerMultiplier = -1.f;
	TestFalse(TEXT("Reject negative power"), Data->GetValidationError().IsEmpty());
	Scaling.AttackPowerMultiplier = 1.5f;
	TestEqual(TEXT("Start power"), Data->GetSpawnScaling(0, 0.).AttackPowerMultiplier, 1.f);
	TestEqual(TEXT("Halfway health"), Data->GetSpawnScaling(0, 15.).HealthMultiplier, 1.5f);
	TestEqual(TEXT("Halfway power"), Data->GetSpawnScaling(0, 15.).AttackPowerMultiplier, 1.25f);
	TestEqual(TEXT("At boundary"), Data->GetSpawnScaling(0, 30.).HealthMultiplier, 2.f);
	TestEqual(TEXT("Last wave stays constant"), Data->GetSpawnScaling(1, 500.).AttackPowerMultiplier, 1.5f);
	TestEqual(TEXT("New wave only"), WaveSpawn::Accumulate(Data->Waves.Last(), 0., 6., 30.125, 4.), 3.75);
	// 종료 시각에는 최종 보스만 배치할 수 있다.
	FBossSpawnEvent& Boss = Data->BossEvents.AddDefaulted_GetRef();
	Boss.BossClass = Copy.EnemyClass;
	Boss.SpawnTime = Data->StageDuration;
	TestFalse(TEXT("Late mid boss"), Data->GetValidationError().IsEmpty());
	Boss.bIsFinalBoss = true;
	TestTrue(TEXT("Final at end"), Data->GetValidationError().IsEmpty());
	Data->BossEvents.AddDefaulted();
	TestFalse(TEXT("Event after final"), Data->GetValidationError().IsEmpty());
	return true;
}

#endif
