#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Enemy/EnemySweep.h"
#include "Combat/Wave/StageWaveData.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerMassContactTest, "ProjectYakuza.Wave.PlayerMassContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPlayerMassContactTest::RunTest(const FString& Parameters)
{
	EnemySweep::FPlayerContact Hit;
	const FVector Fast(1000, 0, 0);
	// 먼 적을 먼저 방문해도 실제 이동 경로에서 가장 먼저 만나는 캡슐이 우선이다.
	Hit.Consider({-700,0,0}, Fast, 84, 192);
	Hit.Consider({-500,0,0}, Fast, 84, 192);
	TestEqual(TEXT("Nearest capsule wins across a long frame"), Hit.Time, 0.416);
	TestTrue(TEXT("Head-on movement stops"), FVector::VectorPlaneProject(Fast, Hit.Normal).IsNearlyZero());
	Hit = {};
	Hit.Consider({-80,0,0}, {-10,0,0}, 84, 192);
	Hit.Consider({-84,0,0}, {0,10,0}, 84, 192);
	Hit.Consider({-500,0,193}, Fast, 84, 192);
	TestEqual(TEXT("Escape, tangent and different floor pass"), Hit.Time, 1.);
	Hit.Consider({-80,0,0}, {10,10,0}, 84, 192);
	TestEqual(TEXT("Cannot deepen overlap"), Hit.Time, 0.);
	const FVector Slide = FVector::VectorPlaneProject(FVector(10,10,0), Hit.Normal);
	TestEqual(TEXT("Slide retains tangent"), Slide, FVector(0,10,0));
	Hit = {};
	Hit.Consider({0,-89,0}, Slide, 84, 192);
	TestEqual(TEXT("Second enemy blocks slide"), Hit.Time, 0.5);
	return true;
}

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
