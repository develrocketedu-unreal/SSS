#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Enemy/EnemySweep.h"
#include "Combat/Wave/StageWaveData.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassEnemyTest, "ProjectYakuza.Wave.MassEnemy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMassEnemyTest::RunTest(const FString& Parameters)
{
	using EnemySweep::FirstHit;
	TestEqual(TEXT("Fast shot crosses cylinder"), FirstHit({-500,0,0}, {1000,0,0}, 50, 54), 0.45);
	TestEqual(TEXT("Top cap"), FirstHit({0,0,204}, {0,0,-200}, 50, 54), 0.5);
	TestEqual(TEXT("Starts inside"), FirstHit({0,0,-54}, {}, 50, 54), 0.);
	TestEqual(TEXT("Tangent"), FirstHit({-100,50,0}, {200,0,0}, 50, 54), 0.5);
	TestTrue(TEXT("Above capsule"), FirstHit({-100,0,105}, {200,0,0}, 50, 54) > 1.);
	TestTrue(TEXT("Moving away"), FirstHit({-100,0,0}, {-200,0,0}, 50, 54) > 1.);

	TStrongObjectPtr<UStageWaveData> Data(NewObject<UStageWaveData>());
	auto& Entry = Data->Waves.AddDefaulted_GetRef().EnemyEntries.AddDefaulted_GetRef();
	Entry.bUseMass = true;
	TestFalse(TEXT("Missing presentation"), Data->GetValidationError().IsEmpty());
	Entry.MassEnemy.Mesh = NewObject<USkeletalMesh>();
	TestTrue(TEXT("No Actor needed"), Data->GetValidationError().IsEmpty());
	Entry.MassEnemy.MovementProvider = NewObject<UAnimSequenceTransformProviderData>();
	TestFalse(TEXT("Reject incomplete instance provider"), Data->GetValidationError().IsEmpty());
	Entry.MassEnemy.MovementProvider = nullptr;
	Entry.MassEnemy.XP = 50;
	TestFalse(TEXT("Reward without orb"), Data->GetValidationError().IsEmpty());
	Entry.MassEnemy.XP = 0;
	Entry.MassEnemy.Radius = Entry.MassEnemy.HalfHeight + 1;
	TestFalse(TEXT("Invalid capsule"), Data->GetValidationError().IsEmpty());
	return true;
}
#endif
