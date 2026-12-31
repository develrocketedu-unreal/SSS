#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "AbilitySystem/Tasks/AbilityTask_AimSkill.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

/**
 * 액티브 스킬 조준 AbilityTask의 생명주기 검증.
 *
 * 기존 GAS 테스트 환경을 재사용하여
 * 실제 Ability 활성화 및 Task 실행 경로를 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAbilityTaskAimSkillTest, "ProjectYakuza.Growth.AbilityTask.AimSkill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAbilityTaskAimSkillTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 각 검증 조건을 독립적인 자동화 테스트로 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("InvalidOwner"),
		TEXT("InactiveAbility"),
		TEXT("NoAim"),
		TEXT("InitialUpdate"),
		TEXT("TickUpdate"),
		TEXT("Confirm"),
		TEXT("ConfirmContinue"),
		TEXT("Cancel"),
		TEXT("InvalidCursor"),
		TEXT("OwnerLost"),
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FAbilityTaskAimSkillTest::RunTest(const FString& Parameters)
{
	// 뷰포트 및 마우스가 필요하지 않은
	// 자기 중심 원형 스킬을 기본 조건으로 사용한다.
	FSkillAimValues Values;

	Values.Shape = ESkillAimShape::Circle;
	Values.Origin = ESkillAimOrigin::Caster;
	Values.Radius = 500.0f;

	// 1. 소유 GameplayAbility가 없으면
	// 조준 Task가 생성되지 않아야 한다.
	if (Parameters == TEXT("InvalidOwner"))
	{
		UAbilityTask_AimSkill* InvalidTask = UAbilityTask_AimSkill::CreateAimTask(nullptr, Values);

		TestNull(TEXT("소유 Ability 누락 시 생성 차단"), InvalidTask);

		return !HasAnyErrors();
	}

	// 기존 증강 테스트에서 사용하는 World와 ASC를 재사용한다.
	AugmentTest::FPassiveTestContext Context;

	// 중간에 테스트가 실패하더라도 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("GAS 테스트 환경 생성"),
		Context.Initialize()))
	{
		return false;
	}

	UWorld* World = Context.World;
	UAbilitySystemComponent* ASC = Context.ASC;

	// 조준 결과 전달 횟수를 기록한다.
	int32 UpdatedCount = 0;
	int32 ConfirmedCount = 0;
	int32 InvalidatedCount = 0;
	int32 CancelledCount = 0;

	// 실제 이벤트에서 전달된 결과를 보관한다.
	FSkillAimResult LastUpdated;
	FSkillAimResult LastConfirmed;

	// 캐릭터 이동 컴포넌트와 발 위치 계산에 사용할
	// 기본 엔진 Character를 생성한다.
	ACharacter* Character = World->SpawnActor<ACharacter>();

	if (!TestNotNull(TEXT("테스트 캐릭터 생성"), Character))
	{
		return false;
	}

	// 실제 게임의 PlayerController BP에 의존하지 않도록
	// 엔진 기본 PlayerController를 사용한다.
	APlayerController* PC = World->SpawnActor<APlayerController>();

	if (!TestNotNull(TEXT("테스트 컨트롤러 생성"), PC))
	{
		return false;
	}

	// 독립 테스트 월드는 실제 LocalPlayer가 없으므로
	// 테스트용 컨트롤러를 로컬 컨트롤러로 지정한다.
	PC->SetAsLocalPlayerController();

	// 실제 Possess 경로를 통해 캐릭터와 연결한다.
	PC->Possess(Character);

	if (!TestTrue(TEXT("캐릭터 Possess 확인"), PC->GetPawn() == Character))
	{
		return false;
	}

	if (!TestTrue(TEXT("로컬 컨트롤러 확인"), PC->IsLocalController()))
	{
		return false;
	}

	// 기존 ASC의 소유 Actor를 유지하면서
	// 컨트롤러를 소유 관계에 연결한다.
	Context.Owner->SetOwner(PC);

	// 스킬을 실제로 사용하는 Avatar는 Character로 지정한다.
	ASC->InitAbilityActorInfo(Context.Owner, Character);

	if (!TestTrue(TEXT("GAS 컨트롤러 연결 확인"), ASC->AbilityActorInfo.IsValid()
		&& ASC->AbilityActorInfo->PlayerController.Get() == PC))
	{
		return false;
	}

	// 기존 액티브 스킬 테스트용 GameplayAbility를 지급한다.
	FGameplayAbilitySpec Spec(UGA_ActiveSkillTest::StaticClass(), 1);

	const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(Spec);

	if (!TestTrue(TEXT("테스트 GA 지급"), Handle.IsValid()))
	{
		return false;
	}

	// 델리게이트가 참조하는 지역 변수가 살아 있는 동안
	// 활성화된 Ability 및 Task를 먼저 종료한다.
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->CancelAbilityHandle(Handle);
			ASC->ClearAbility(Handle);
		}
	};

	FGameplayAbilitySpec* GrantedSpec = ASC->FindAbilitySpecFromHandle(Handle);

	if (!TestNotNull(TEXT("지급된 AbilitySpec 조회"), GrantedSpec))
	{
		return false;
	}

	// 클래스 기본 객체가 아닌 실제 지급된 인스턴스를 사용한다.
	UGA_ActiveSkillTest* TestAbility = Cast<UGA_ActiveSkillTest>(GrantedSpec->GetPrimaryInstance());

	if (!TestNotNull(TEXT("테스트 GA 인스턴스 조회"), TestAbility))
	{
		return false;
	}

	// 2. 지급만 되고 실행되지 않은 Ability에서는
	// 조준 Task를 생성할 수 없어야 한다.
	if (Parameters == TEXT("InactiveAbility"))
	{
		TestFalse(TEXT("발동 전 GA 비활성 확인"), TestAbility->IsActive());

		TestNull(TEXT("비활성 Ability Task 생성 차단"), UAbilityTask_AimSkill::CreateAimTask(TestAbility, Values));

		return !HasAnyErrors();
	}

	// 조준 검증 중에는 Ability가 즉시 종료되지 않도록 설정한다.
	TestAbility->bKeepActiveForTaskTest = true;

	// ASC를 통한 실제 GAS 활성화 경로를 사용한다.
	if (!TestTrue(TEXT("테스트 GA 발동"), ASC->TryActivateAbility(Handle, false)))
	{
		return false;
	}

	if (!TestTrue(TEXT("GA 활성 상태 유지"),
		TestAbility->IsActive()))
	{
		return false;
	}

	// 3. 조준을 사용하지 않는 스킬은 Task를 생성하지 않는다.
	if (Parameters == TEXT("NoAim"))
	{
		Values.Shape = ESkillAimShape::None;

		TestNull(TEXT("조준 미사용 스킬 Task 생성 차단"), UAbilityTask_AimSkill::CreateAimTask(TestAbility, Values));

		return !HasAnyErrors();
	}

	// 실제 마우스가 없는 테스트 환경에서
	// 커서 위치 계산 실패를 재현한다.
	if (Parameters == TEXT("InvalidCursor"))
	{
		Values.Shape = ESkillAimShape::Cone;
		Values.Origin = ESkillAimOrigin::Caster;
		Values.Range = 800.0f;
		Values.Angle = 60.0f;
	}

	// 기존 GAS 생성 경로로 조준 Task를 생성한다.
	UAbilityTask_AimSkill* Task = UAbilityTask_AimSkill::CreateAimTask(TestAbility, Values);

	if (!TestNotNull(TEXT("조준 Task 생성"), Task))
	{
		return false;
	}

	// 종료 이후 파괴된 UObject를 직접 접근하지 않도록
	// 약한 참조를 통해 생명주기를 확인한다.
	TWeakObjectPtr<UAbilityTask_AimSkill> WeakTask(Task);

	// 조준 갱신 횟수 및 최근 결과를 기록한다.
	Task->OnAimUpdated.AddLambda([&](const FSkillAimResult& Result)
		{
			++UpdatedCount;
			LastUpdated = Result;
		});

	// 최종 확정 결과를 기록한다.
	Task->OnAimConfirmed.AddLambda([&](const FSkillAimResult& Result)
		{
			++ConfirmedCount;
			LastConfirmed = Result;
		});

	// 무효 상태 전환 횟수를 기록한다.
	Task->OnAimInvalidated.AddLambda([&]() { ++InvalidatedCount; });

	// 취소 횟수를 기록한다.
	Task->OnAimCancelled.AddLambda([&]() { ++CancelledCount; });

	// GAS에서 제공하는 정식 Task 활성화 경로를 사용한다.
	Task->ReadyForActivation();

	if (!TestTrue(TEXT("조준 Task 활성 상태 확인"), WeakTask.IsValid() && Task->IsActive()))
	{
		return false;
	}

	// UE 기본 위치 단위 기준 허용 오차
	constexpr double PositionTolerance = 1.0e-4;

	// 4. 최초 Tick 실행 전에도 조준 결과가 전달되어야 한다.
	if (Parameters == TEXT("InitialUpdate"))
	{
		const FVector Feet = Character->GetCharacterMovement()->GetActorFeetLocation();

		TestEqual(TEXT("활성화 즉시 갱신 1회"), UpdatedCount, 1);

		TestTrue(TEXT("시전자 발 위치 기준 조준"), LastUpdated.Origin.Equals(Feet, PositionTolerance));

		TestTrue(TEXT("자기 중심 목표 위치 유지"), LastUpdated.TargetLocation.Equals(Feet, PositionTolerance));

		TestTrue(TEXT("자기 중심 조준 방향 없음"), LastUpdated.Direction.IsNearlyZero());

		TestEqual(TEXT("불필요한 취소 방지"), CancelledCount, 0);

		TestEqual(TEXT("불필요한 무효 이벤트 방지"), InvalidatedCount, 0);

		return !HasAnyErrors();
	}

	// 5. 캐릭터 위치가 변경되면 조준 중심도 함께 이동해야 한다.
	if (Parameters == TEXT("TickUpdate"))
	{
		const FVector OriginalLocation = LastUpdated.Origin;

		constexpr float DeltaTime = 1.0f / 60.0f;

		// 60프레임 동안 캐릭터를 조금씩 이동시킨다.
		for (int32 Index = 0; Index < 60; ++Index)
		{
			Character->AddActorWorldOffset(FVector(10.0, 0.0, 0.0), false);

			Task->TickTask(DeltaTime);
		}

		const FVector Feet = Character->GetCharacterMovement()->GetActorFeetLocation();

		// 최초 Activate 1회와 Tick 60회
		TestEqual(TEXT("조준 갱신 총 61회"), UpdatedCount, 61);

		TestTrue(TEXT("갱신된 캐릭터 위치 반영"), LastUpdated.Origin.Equals(Feet, PositionTolerance));

		TestTrue(TEXT("캐릭터 이동 거리 600cm 확인"), FMath::IsNearlyEqual(LastUpdated.Origin.X - OriginalLocation.X,
				600.0, PositionTolerance));

		TestEqual(TEXT("불필요한 확정 방지"), ConfirmedCount, 0);

		AddInfo(FString::Printf(TEXT("[AimTask] Updates=%d | Distance=%.1f"),
			UpdatedCount, LastUpdated.Origin.X - OriginalLocation.X));

		return !HasAnyErrors();
	}

	// 6. 확정 시 마지막 갱신 위치를 그대로 사용하지 않고
	// 현재 위치를 다시 계산해야 한다.
	if (Parameters == TEXT("Confirm"))
	{
		const FVector PreviousOrigin = LastUpdated.Origin;

		// Tick 없이 캐릭터 위치만 변경한다.
		Character->AddActorWorldOffset(FVector(300.0, 0.0, 0.0), false);

		const FVector CurrentFeet =
			Character->GetCharacterMovement()->GetActorFeetLocation();

		// 조준 확정과 동시에 Task를 종료한다.
		Task->ExternalConfirm(true);

		TestEqual(TEXT("확정 이벤트 1회"), ConfirmedCount, 1);

		TestEqual(TEXT("확정 시 취소 이벤트 방지"), CancelledCount, 0);

		TestTrue(TEXT("최신 위치 재계산"), LastConfirmed.Origin.Equals(CurrentFeet, PositionTolerance));

		TestFalse(TEXT("이전 조준 위치 사용 방지"), LastConfirmed.Origin.Equals(PreviousOrigin, PositionTolerance));

		// UE 5.9의 Task 종료 경로에서
		// 종료된 Task는 Garbage로 표시된다.
		TestFalse(TEXT("확정 이후 Task 종료"), WeakTask.IsValid());

		return !HasAnyErrors();
	}

	// 7. 확정 이후에도 조준 상태를 유지할 수 있어야 한다.
	if (Parameters == TEXT("ConfirmContinue"))
	{
		// 첫 번째 시전 이후 조준 유지
		Task->ExternalConfirm(false);

		TestEqual(TEXT("첫 번째 확정"), ConfirmedCount, 1);

		if (!TestTrue(TEXT("첫 번째 확정 이후 Task 유지"), WeakTask.IsValid() && Task->IsActive()))
		{
			return false;
		}

		// 다음 시전을 위한 조준 갱신
		Task->TickTask(1.0f / 60.0f);

		TestEqual(TEXT("확정 이후 조준 갱신 유지"), UpdatedCount, 2);

		// 두 번째 확정 이후 종료
		Task->ExternalConfirm(true);

		TestEqual(TEXT("두 번째 확정"), ConfirmedCount, 2);

		TestEqual(TEXT("불필요한 취소 방지"), CancelledCount, 0);

		TestFalse(TEXT("최종 확정 이후 Task 종료"), WeakTask.IsValid());

		return !HasAnyErrors();
	}

	// 8. 외부 취소 요청이 정상적으로 처리되는지 확인한다.
	if (Parameters == TEXT("Cancel"))
	{
		Task->ExternalCancel();

		TestEqual(TEXT("취소 이벤트 1회"), CancelledCount, 1);

		TestEqual(TEXT("취소 시 확정 이벤트 방지"), ConfirmedCount, 0);

		TestFalse(TEXT("취소 이후 Task 종료"), WeakTask.IsValid());

		// Task 자체가 소유 Ability 종료를 결정하지 않는다.
		TestTrue(TEXT("소유 Ability 활성 상태 유지"), TestAbility->IsActive());

		return !HasAnyErrors();
	}

	// 9. 실제 뷰포트가 없는 상황에서
	// 커서 기반 방향형 스킬은 조준에 실패해야 한다.
	if (Parameters == TEXT("InvalidCursor"))
	{
		TestEqual(TEXT("최초 무효 이벤트 1회"), InvalidatedCount, 1);

		TestEqual(TEXT("잘못된 조준 결과 전달 방지"), UpdatedCount, 0);

		// 동일한 무효 상태가 100회 지속되는 상황을 재현한다.
		for (int32 Index = 0; Index < 100; ++Index)
		{
			Task->TickTask(1.0f / 60.0f);
		}

		TestEqual(TEXT("무효 이벤트 반복 발생 방지"), InvalidatedCount, 1);

		// 유효한 위치가 없으므로 확정을 요청해도
		// 조준 상태가 종료되지 않아야 한다.
		Task->ExternalConfirm(true);

		TestEqual(TEXT("잘못된 조준 확정 차단"), ConfirmedCount, 0);

		TestEqual(TEXT("무효 확정 시 취소 방지"), CancelledCount, 0);

		TestTrue(TEXT("재조준 가능 상태 유지"), WeakTask.IsValid() && Task->IsActive());

		AddInfo(FString::Printf(TEXT("[AimTask] InvalidTicks=100 | Invalidated=%d | Confirmed=%d"),
			InvalidatedCount, ConfirmedCount));

		return !HasAnyErrors();
	}

	// 10. 조준 도중 캐릭터 소유 관계가 해제되는 상황을 검증한다.
	if (Parameters == TEXT("OwnerLost"))
	{
		// 캐릭터 교체 또는 제거 상황을 재현한다.
		PC->UnPossess();

		TestNull(TEXT("Possess 해제 확인"), PC->GetPawn());

		// 다음 조준 갱신에서 소유 관계 상실을 감지한다.
		Task->TickTask(1.0f / 60.0f);

		TestEqual(TEXT("소유자 상실 시 자동 취소"), CancelledCount, 1);

		TestEqual(TEXT("소유자 상실 시 확정 방지"), ConfirmedCount, 0);

		TestFalse(TEXT("소유자 상실 이후 Task 종료"), WeakTask.IsValid());

		return !HasAnyErrors();
	}
	// STEP 9-10-4-6부터 이 위치에 작성한다.

	// 등록되지 않은 테스트 이름을 성공으로 처리하지 않는다.
	AddError(FString::Printf(TEXT("Unknown aim task test: %s"), *Parameters));

	return false;
}



#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR