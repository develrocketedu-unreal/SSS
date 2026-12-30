#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Enemy/EnemySweep.h"
#include "Combat/Enemy/EnemyAttackProcessor.h"
#include "Combat/Enemy/EnemyAttackPlayback.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySteering.h"
#include <limits>
#include "Combat/Enemy/EnemyNavigation.h"
#include "Combat/Wave/StageWaveData.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCrowdSteeringTest, "ProjectYakuza.Wave.CrowdSteering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnemyCrowdSteeringTest::RunTest(const FString& Parameters)
{
	FEnemyMovementSettings Settings;
	FEnemySimulationFragment E;
	E.Transform = FTransform::Identity;
	E.Velocity = FVector(-0.001, 0., 0.);
	EnemySteering::UpdateFacing(E, FVector::RightVector, false, Settings, 1.f);
	TestTrue(TEXT("Contact noise preserves facing"), E.Transform.GetRotation().IsIdentity());
	E.Velocity = FVector::RightVector * 180.;
	EnemySteering::UpdateFacing(E, FVector::RightVector, false, Settings, 0.1f);
	TestTrue(TEXT("Turn rate bounds yaw"), FMath::IsNearlyEqual(E.Transform.Rotator().Yaw, 36., 0.001));
	E.Velocity = FVector::RightVector * 8.;
	EnemySteering::UpdateFacing(E, FVector::RightVector, false, Settings, 0.1f);
	TestTrue(TEXT("Keep turning above stop threshold"), E.bFacingMovement);
	E.Action = EEnemyActionState::Recovery;
	const FQuat Locked = E.Transform.GetRotation();
	EnemySteering::UpdateFacing(E, FVector::ForwardVector, true, Settings, 1.f);
	TestTrue(TEXT("Recovery holds facing"), E.Transform.GetRotation().Equals(Locked));
	TestEqual(TEXT("Eight capsules fit"), EnemySteering::SlotCount(114., 42., Settings), 8);
	TestTrue(TEXT("Larger capsules need more space"), EnemySteering::SlotCount(114., 55., Settings) < 8);
	E.ApproachOffset = FVector2D(-114., 0.);
	const FVector Dir = EnemySteering::ApproachDirection(FVector(150., 0., 0.), E.ApproachOffset, 1);
	TestTrue(TEXT("Tangent avoids center"), FMath::IsNearlyEqual(Dir.Y * 150., 114., 0.001));
	EnemySteering::StopChase(E);
	TestTrue(TEXT("Target loss resets steering"), E.ApproachOffset.IsZero() && E.Velocity.IsZero() && !E.bFacingMovement);
	Settings.FacingStopSpeed = Settings.FacingStartSpeed + 1.f;
	TestFalse(TEXT("Reject inverted thresholds"), Settings.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDodgeEnemyRankTest, "ProjectYakuza.Wave.DodgeEnemyRank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDodgeEnemyRankTest::RunTest(const FString& Parameters)
{
	const FMassEnemyDefinition DefaultEnemy;
	TestEqual(TEXT("Existing data defaults to Normal"), DefaultEnemy.EnemyRank, EEnemyRank::Normal);
	TestTrue(TEXT("Normal allows dodge"), EnemyCollision::CanDodgeThrough(EEnemyRank::Normal));
	TestFalse(TEXT("Elite blocks dodge"), EnemyCollision::CanDodgeThrough(EEnemyRank::Elite));
	FBossSpawnEvent Event;
	TestEqual(TEXT("Intermediate event"), Event.GetSpawnRank(), EEnemyRank::MiniBoss);
	TestFalse(TEXT("MiniBoss blocks dodge"), EnemyCollision::CanDodgeThrough(Event.GetSpawnRank()));
	Event.bIsFinalBoss = true;
	TestEqual(TEXT("Final event"), Event.GetSpawnRank(), EEnemyRank::Boss);
	TestFalse(TEXT("Boss blocks dodge"), EnemyCollision::CanDodgeThrough(Event.GetSpawnRank()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyAttackPlaybackTest, "ProjectYakuza.Wave.AttackPlayback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnemyAttackPlaybackTest::RunTest(const FString& Parameters)
{
	FEnemyAttackPlayback Clip;
	float Position = 0.f;
	float Weight = 0.f;
	TestFalse(TEXT("Optional clip"), Clip.Sample(0.f, 0.5f, Position, Weight));
	Clip.SequenceIndex = 2;
	Clip.Length = 1.f;
	Clip.BlendTime = 0.125f;
	TestTrue(TEXT("Fade in"), Clip.Sample(0.f, 0.5f, Position, Weight) && Weight == 0.f);
	TestTrue(TEXT("Compressed middle"), Clip.Sample(0.25f, 0.5f, Position, Weight) && Position == 0.5f && Weight == 1.f);
	TestTrue(TEXT("Fade out"), Clip.Sample(0.4375f, 0.5f, Position, Weight) && FMath::IsNearlyEqual(Weight, 0.5f));
	TestFalse(TEXT("Return to movement"), Clip.Sample(0.5f, 0.5f, Position, Weight));
	TestTrue(TEXT("Restart"), Clip.Sample(0.f, 0.5f, Position, Weight) && Position == 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyAttackTest, "ProjectYakuza.Wave.MassEnemyAttack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnemyAttackTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UStageWaveData> Data(NewObject<UStageWaveData>());
	auto& Entry = Data->Waves.AddDefaulted_GetRef().EnemyEntries.AddDefaulted_GetRef();
	Entry.bUseMass = true;
	Entry.MassEnemyData = NewObject<UMassEnemyData>(Data.Get());
	auto& Def = Entry.MassEnemyData->Definition;
	Def.Mesh = NewObject<USkeletalMesh>();
	TestTrue(TEXT("Opt in"), !Def.bCanAttack && Data->GetValidationError().IsEmpty());
	Def.bCanAttack = true;
	Def.AttackHitTimeRatio = -0.1f;
	TestFalse(TEXT("Negative hit time"), Def.IsConfigured());
	Def.AttackHitTimeRatio = 1.01f;
	TestFalse(TEXT("Late hit time"), Def.IsConfigured());
	Def.AttackHitTimeRatio = 0.75f;
	Def.AttackHalfAngle = 181.f;
	TestFalse(TEXT("Invalid half angle"), Def.IsConfigured());
	Def.AttackHalfAngle = 60.f;
	for (float Invalid : { -1.f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() })
	{
		Def.AttackRange = Invalid;
		TestFalse(TEXT("Reject invalid range"), Data->GetValidationError().IsEmpty());
		Def.AttackRange = 50.f;
		Def.AttackInterval = Invalid;
		TestFalse(TEXT("Reject invalid interval"), Data->GetValidationError().IsEmpty());
		Def.AttackInterval = 1.f;
	}
	Def.AttackRange = Def.AcceptanceRadius - 1.f;
	TestFalse(TEXT("Out of reach"), Def.IsConfigured());
	Def.AttackRange = Def.AcceptanceRadius;
	Def.AttackInterval = 0.009f;
	TestFalse(TEXT("Interval too short"), Def.IsConfigured());
	Def.AttackInterval = 0.01f;
	TestTrue(TEXT("Both limits inclusive"), Def.IsConfigured());

	FEnemySimulationFragment E;
	E.Health = 100;
	E.Radius = 42;
	E.HalfHeight = 96;
	E.AttackRange = 50;
	E.AttackPower = 10;
	E.Transform = FTransform::Identity;
	int32 Requests = 0;
	auto Attempt = [&](double X, float Dt, double Z = 0., bool bAccept = true)
	{
		return EnemyAttack::TryAttack(E, Dt, FVector(X,0,Z), 42, 96, [&]()
		{
			++Requests;
			return bAccept;
		});
	};
	TestFalse(TEXT("Disabled"), Attempt(114, 1));
	E.bCanAttack = true;
	E.Health = 0;
	TestFalse(TEXT("Dead"), Attempt(114, 1));
	E.Health = 100;
	E.AttackPower = 0;
	TestFalse(TEXT("Zero damage"), Attempt(114, 1));
	E.AttackPower = 10;
	TestFalse(TEXT("Too far"), Attempt(134.01, 1));
	TestFalse(TEXT("Vertical separation"), Attempt(114, 1, 200));
	TestEqual(TEXT("No traces"), Requests, 0);
	TestFalse(TEXT("Blocked before start"), Attempt(114, 1, 0, false));
	TestTrue(TEXT("Immediate at stop"), Attempt(114, 0.01f));
	TestFalse(TEXT("Outside"), Attempt(200, 0.5f));
	TestFalse(TEXT("Reentry keeps cooldown"), Attempt(114, 0.25f));
	TestTrue(TEXT("Cooldown expires at range boundary"), Attempt(134, 0.25f));
	TestTrue(TEXT("Long frame"), Attempt(114, 10));
	TestEqual(TEXT("One rejection and three attacks"), Requests, 4);
	TestEqual(TEXT("No backlog"), E.RemainingAttackCooldown, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyStrikeTest, "ProjectYakuza.Wave.MeleeTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnemyStrikeTest::RunTest(const FString& Parameters)
{
	FEnemySimulationFragment E;
	E.bCanAttack = true;
	E.AttackPower = 10.f;
	E.Health = 100.f;
	E.Radius = 42.f;
	E.HalfHeight = 96.f;
	E.AttackRange = 50.f;
	E.AttackDuration = 0.5f;
	E.HitTime = 0.25f;
	E.AttackFacingCos = 0.5f;
	E.Transform = FTransform::Identity;
	E.Velocity = FVector(180,0,0);
	const FVector Front(0,114,0);
	auto Step = [&](float Dt, FVector Target, bool bClear = true, bool bHasTarget = true)
	{
		return EnemyAttack::TryAttack(E, Dt, Target, 42, 96, [=](){ return bClear; }, bHasTarget);
	};
	TestFalse(TEXT("No damage on start"), Step(0.01f, Front));
	TestTrue(TEXT("Locked"), E.IsAttacking() && E.Velocity.IsZero());
	const FTransform Start = E.Transform;
	TestFalse(TEXT("Still winding up"), Step(0.125f, -Front));
	TestTrue(TEXT("Hit at boundary"), Step(0.125f, Front));
	TestFalse(TEXT("No double hit"), Step(0.125f, -Front));
	TestTrue(TEXT("Locked through recovery"), E.IsAttacking() && E.Transform.Equals(Start));
	TestFalse(TEXT("After recovery"), Step(0.125f, Front));
	TestFalse(TEXT("Unlocked"), E.IsAttacking());
	TestFalse(TEXT("Wait for attack interval"), Step(0.25f, Front));
	TestFalse(TEXT("Second windup"), Step(0.25f, Front));
	TestFalse(TEXT("Dodge behind"), Step(0.25f, -Front));
	TestFalse(TEXT("Miss consumed"), Step(0.1f, Front));
	for (int32 Case = 0; Case < 4; ++Case)
	{
		E.Action = EEnemyActionState::Chase;
		E.RemainingAttackCooldown = 0.f;
		Step(0.01f, Front);
		const bool bHit = Step(2.f, Case == 0 ? Front * 2 : Front, Case != 1, Case != 2);
		TestEqual(TEXT("Range, wall, combat loss, hitch"), bHit, Case == 3);
		TestFalse(TEXT("Hitch releases lock"), E.IsAttacking());
	}
	E.HitTime = 0.f;
	TestTrue(TEXT("Zero ratio strikes on start"), Step(0.01f, Front));
	TestFalse(TEXT("Zero ratio only once"), Step(0.25f, Front));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMovementTest, "ProjectYakuza.Wave.MovementBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnemyMovementTest::RunTest(const FString& Parameters)
{
	FEnemyMovementSettings Settings;
	TestTrue(TEXT("Default movement settings"), Settings.IsValid());
	for (const int32 Budget : {1, 3, 8})
	{
		Settings.MaxMovementSteps = Budget;
		for (const int32 FPS : {1, 5, 30, 120})
		{
			for (const double Speed : {180., 1350.})
			{
				double Travelled = 0.;
				for (int32 Frame = 0; Frame < FPS; ++Frame)
				{
					double Remaining = Speed / FPS;
					for (int32 Left = Budget; Left > 0 && Remaining > 0.; --Left)
					{
						const double Step = EnemyNavigation::NextStep(Remaining, Left, Settings);
						Remaining -= Step;
						Travelled += Step;
					}
				}
				TestTrue(FString::Printf(TEXT("%d steps, %d FPS, %.0f cm/s"), Budget, FPS, Speed),
					FMath::IsNearlyEqual(Travelled, Speed, UE_KINDA_SMALL_NUMBER));
			}
		}
	}
	Settings.MaxMovementSteps = 0;
	TestFalse(TEXT("Reject zero movement budget"), Settings.IsValid());
	Settings = {};
	Settings.CellSize = 0.f;
	TestFalse(TEXT("Reject invalid grid"), Settings.IsValid());
	return true;
}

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
	Entry.MassEnemyData = NewObject<UMassEnemyData>(Data.Get());
	auto& Def = Entry.MassEnemyData->Definition;
	Def.Mesh = NewObject<USkeletalMesh>();
	TestTrue(TEXT("No Actor needed"), Data->GetValidationError().IsEmpty());
	FEnemySpawnEntry Other = Entry;
	Other.MassEnemyData = NewObject<UMassEnemyData>(Data.Get());
	Other.MassEnemyData->Definition = Def;
	Other.MassEnemyData->Definition.AttackHitTimeRatio = 0.8f;
	FMassEnemyDefinition Resolved;
	TestTrue(TEXT("Distinct archetype"), Other.ResolveMassEnemy(Resolved) && Resolved.AttackHitTimeRatio == 0.8f);
	TestTrue(TEXT("Original unchanged"), Entry.ResolveMassEnemy(Resolved) && Resolved.AttackHitTimeRatio == 0.5f);
	Def.MovementProvider = NewObject<UAnimSequenceTransformProviderData>();
	TestFalse(TEXT("Reject incomplete instance provider"), Data->GetValidationError().IsEmpty());
	Def.MovementProvider = nullptr;
	Def.XP = 50;
	TestFalse(TEXT("Reward without orb"), Data->GetValidationError().IsEmpty());
	Def.XP = 0;
	Def.Radius = Def.HalfHeight + 1;
	TestFalse(TEXT("Invalid capsule"), Data->GetValidationError().IsEmpty());
	return true;
}
#endif
