#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "AbilitySystem/ProjectGameplayTags.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

/**
 * 액티브 스킬 공통 GA와 실시간 조준 Task의 통합 검증.
 *
 * 실제 GAS 활성화 경로를 사용하여 조준 시작, 확정,
 * 취소 및 스킬 실행 조건을 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FActiveSkillAimIntegrationTest, "ProjectYakuza.Growth.ActiveSkill.AimIntegration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FActiveSkillAimIntegrationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 각 시전 조건을 독립적인 테스트로 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("Immediate"),
		TEXT("AimStart"),
		TEXT("AimConfirm"),
		TEXT("AimCancel"),
		TEXT("DoubleConfirm"),
		TEXT("InvalidConfig"),
		TEXT("ExecutionRejected"),
		TEXT("StunnedBeforeConfirm"),
		TEXT("ExternalCancel"),
		TEXT("Reactivation"),
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FActiveSkillAimIntegrationTest::RunTest(const FString& Parameters)
{
	// 기존 증강 및 조준 Task 테스트 환경을 재사용한다.
	AugmentTest::FPassiveTestContext Context;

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

	// 실제 시전자와 동일하게 Character를 Avatar로 사용한다.
	ACharacter* Character = World->SpawnActor<ACharacter>();

	if (!TestNotNull(TEXT("테스트 캐릭터 생성"), Character))
	{
		return false;
	}

	// 게임 전용 PlayerController BP에 대한 의존성을 제거한다.
	APlayerController* PC = World->SpawnActor<APlayerController>();

	if (!TestNotNull(TEXT("테스트 컨트롤러 생성"), PC))
	{
		return false;
	}

	// 독립 테스트 월드에서 로컬 입력 환경을 구성한다.
	PC->SetAsLocalPlayerController();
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
	// 실제 조준에 필요한 Controller와 Avatar를 연결한다.
	Context.Owner->SetOwner(PC);

	ASC->InitAbilityActorInfo(Context.Owner, Character);

	if (!TestTrue(TEXT("GAS 컨트롤러 연결 확인"), ASC->AbilityActorInfo.IsValid()
		&& ASC->AbilityActorInfo->PlayerController.Get() == PC))
	{
		return false;
	}

	// 기존 테스트용 액티브 스킬을 ASC에 지급한다.
	FGameplayAbilitySpec Spec(UGA_ActiveSkillTest::StaticClass(), 1);

	const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(Spec);

	if (!TestTrue(TEXT("테스트 GA 지급"), Handle.IsValid()))
	{
		return false;
	}

	// 테스트 도중 실패하더라도 지급한 Ability를 정리한다.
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

	// 클래스 기본 객체 대신 ASC에 생성된 실제 인스턴스를 사용한다.
	UGA_ActiveSkillTest* TestAbility = Cast<UGA_ActiveSkillTest>(GrantedSpec->GetPrimaryInstance());

	if (!TestNotNull(TEXT("테스트 GA 인스턴스 조회"), TestAbility))
	{
		return false;
	}

	// 이번 테스트에서만 부모 GA의 실제 시전 절차를 실행한다.
	TestAbility->bUseParentActivation = true;

	// 실제 GAS 커밋 성공 횟수를 기록한다.
	int32 CommitCount = 0;

	const FDelegateHandle CommitDelegateHandle = ASC->AbilityCommittedCallbacks.AddLambda(
		[&CommitCount, TestAbility](UGameplayAbility* Ability)
		{
			// 다른 Ability의 커밋은 집계하지 않는다.
			if (Ability == TestAbility)
			{
				++CommitCount;
			}
		});

	// 지역 변수가 소멸하기 전에 델리게이트를 해제한다.
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->AbilityCommittedCallbacks.Remove(CommitDelegateHandle);
		}
	};

	// 마우스나 실제 뷰포트가 없어도 검증할 수 있도록
	// 자기 중심 원형 스킬을 기본 조건으로 사용한다.
	FSkillAimConfig Config;

	Config.Shape = ESkillAimShape::Circle;
	Config.Origin = ESkillAimOrigin::Caster;
	Config.Radius = FScalableFloat(500.0f);

	// 즉시 시전 스킬은 조준을 사용하지 않는다.
	if (Parameters == TEXT("Immediate"))
	{
		Config.Shape = ESkillAimShape::None;
	}

	// 원형 스킬의 반경이 0이면 수치 평가에 실패해야 한다.
	if (Parameters == TEXT("InvalidConfig"))
	{
		Config.Radius = FScalableFloat(0.0f);
	}

	// 개별 스킬의 필수 데이터가 누락된 상황을 재현한다.
	if (Parameters == TEXT("ExecutionRejected"))
	{
		TestAbility->bAllowSkillExecution = false;
	}

	TestAbility->SetTestAimConfig(Config);

	// 실제 GAS 활성화 경로를 통해 스킬을 실행한다.
	if (!TestTrue(TEXT("테스트 GA 활성화 요청"), ASC->TryActivateAbility(Handle, false)))
	{
		return false;
	}

	TestEqual(TEXT("최초 활성화 횟수"), TestAbility->ActivationCount, 1);

	// 종료된 Ability에 조준 상태와 캐시가 남지 않는지 검사한다.
	const auto VerifyFinished = [&]()
	{
		FSkillAimResult Preview{};

		TestFalse(TEXT("Ability 종료 확인"), TestAbility->IsActive());

		TestFalse(TEXT("조준 종료 확인"), TestAbility->IsAiming());

		TestFalse(TEXT("종료 후 조준 결과 조회 차단"), TestAbility->TryGetAimPreview(Preview));
	};

	// GAS 커밋과 실제 스킬 효과 실행 횟수를 함께 검사한다.
	const auto VerifyExecution = [&](int32 ExpectedCount)
	{
		TestEqual(TEXT("GAS 커밋 횟수"), CommitCount, ExpectedCount);

		TestEqual(TEXT("스킬 효과 실행 횟수"), TestAbility->ExecutionCount, ExpectedCount);
	};

	// 1. 즉시 시전 스킬은 조준 없이 한 번 실행되어야 한다.
	if (Parameters == TEXT("Immediate"))
	{
		VerifyExecution(1);
		VerifyFinished();

		TestTrue(TEXT("즉시 시전 기준 위치 확인"),
			TestAbility->LastExecutedAim.Origin.Equals(Character->GetActorLocation()));

		return !HasAnyErrors();
	}

	// 2. 잘못된 조준 설정은 커밋 전에 차단되어야 한다.
	if (Parameters == TEXT("InvalidConfig"))
	{
		VerifyExecution(0);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 나머지 테스트는 정상적인 조준 상태에서 시작한다.
	if (!TestTrue(TEXT("Ability 실행 상태 유지"), TestAbility->IsActive()))
	{
		return false;
	}

	if (!TestTrue(TEXT("조준 상태 진입"), TestAbility->IsAiming()))
	{
		return false;
	}

	FSkillAimResult Preview{};

	if (!TestTrue(TEXT("최초 조준 결과 조회"),
		TestAbility->TryGetAimPreview(Preview)))
	{
		return false;
	}

	// 조준 시작만으로 비용이나 스킬 효과가 적용되면 안 된다.
	VerifyExecution(0);

	// 3. 최초 조준 결과가 실제 캐릭터 발 위치와 일치하는지 확인한다.
	if (Parameters == TEXT("AimStart"))
	{
		const FVector Feet = Character->GetCharacterMovement()->GetActorFeetLocation();

		TestTrue(TEXT("시전자 발 위치 확인"), Preview.CasterLocation.Equals(Feet));

		return !HasAnyErrors();
	}

	// 4. 정상적인 확정은 한 번만 실행되어야 한다.
	if (Parameters == TEXT("AimConfirm"))
	{
		TestAbility->ConfirmAim();

		VerifyExecution(1);
		VerifyFinished();

		TestTrue(TEXT("최종 조준 위치 전달 확인"), TestAbility->LastExecutedAim.Origin.Equals(Preview.Origin));

		return !HasAnyErrors();
	}

	// 5. 조준 취소 시 비용과 스킬 효과가 적용되지 않아야 한다.
	if (Parameters == TEXT("AimCancel"))
	{
		TestAbility->CancelAim();

		VerifyExecution(0);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 6. 확정 입력이 연속으로 발생해도 한 번만 실행되어야 한다.
	if (Parameters == TEXT("DoubleConfirm"))
	{
		TestAbility->ConfirmAim();
		TestAbility->ConfirmAim();
		TestAbility->ConfirmAim();

		VerifyExecution(1);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 7. 개별 스킬의 실행 조건이 충족되지 않으면
	// GAS 커밋 이전에 취소되어야 한다.
	if (Parameters == TEXT("ExecutionRejected"))
	{
		TestAbility->ConfirmAim();

		VerifyExecution(0);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 8. 조준 시작 이후 기절한 상황을 재현한다.
	if (Parameters == TEXT("StunnedBeforeConfirm"))
	{
		const FGameplayTag BlockTag = ProjectGameplayTags::State_Stunned;

		ASC->AddLooseGameplayTag(BlockTag);

		ON_SCOPE_EXIT
		{
			ASC->RemoveLooseGameplayTag(BlockTag);
		};

		TestTrue(TEXT("기절 태그 적용 확인"), ASC->HasMatchingGameplayTag(BlockTag));

		// 조준 중 기절했으므로 확정해도 발동되지 않아야 한다.
		TestAbility->ConfirmAim();

		VerifyExecution(0);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 9. GAS에서 외부 취소가 발생하더라도
	// 조준 상태와 캐시가 정상적으로 정리되어야 한다.
	if (Parameters == TEXT("ExternalCancel"))
	{
		ASC->CancelAbilityHandle(Handle);

		VerifyExecution(0);
		VerifyFinished();

		// 종료된 Ability에 다시 확정을 요청해도 실행되면 안 된다.
		TestAbility->ConfirmAim();

		VerifyExecution(0);

		return !HasAnyErrors();
	}

	// 10. InstancedPerActor 인스턴스를 재사용하더라도
	// 이전 실행의 조준 상태가 남지 않아야 한다.
	if (Parameters == TEXT("Reactivation"))
	{
		TestAbility->CancelAim();

		VerifyExecution(0);
		VerifyFinished();

		// 동일한 AbilitySpec을 사용하여 다시 발동한다.
		if (!TestTrue(TEXT("취소 후 재발동"), ASC->TryActivateAbility(Handle, false)))
		{
			return false;
		}

		TestEqual(TEXT("누적 활성화 횟수"), TestAbility->ActivationCount, 2);

		TestTrue(TEXT("재발동 후 조준 상태 진입"), TestAbility->IsAiming());

		FSkillAimResult NewPreview{};

		TestTrue(TEXT("재발동 후 조준 결과 생성"), TestAbility->TryGetAimPreview(NewPreview));

		// 새로운 실행에서 정상적인 확정이 가능해야 한다.
		TestAbility->ConfirmAim();

		VerifyExecution(1);
		VerifyFinished();

		return !HasAnyErrors();
	}

	// 등록되지 않은 테스트 명령을 실수로 통과시키지 않는다.
	AddError(FString::Printf(TEXT("알 수 없는 조준 통합 테스트 조건: %s"), *Parameters));

	return false;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR