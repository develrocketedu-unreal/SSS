#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"
#include "Tests/Growth/Shared/AimTestPlayerController.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"

#include "AbilitySystem/Tasks/AbilityTask_AimSkill.h"
#include "Combat/Targeting/AimIndicator.h"

#include "Engine/World.h"
#include "EngineUtils.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

#include "UObject/UObjectIterator.h"

/**
 * 실제 GAS 액티브 스킬과 조준 표시 Actor의 통합 검증.
 *
 * Ability 활성화부터 Task 갱신, 취소, 확정 및 종료까지
 * 실제 프로젝트의 표시 생명주기를 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FActiveSkillIndicatorTest, "ProjectYakuza.Growth.ActiveSkill.Indicator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FActiveSkillIndicatorTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TCHAR* Cases[] =
	{
		TEXT("AimStart"),
		TEXT("AimUpdate"),
		TEXT("InvalidateRecovery"),
		TEXT("Cancel"),
		TEXT("Confirm"),
		TEXT("ExternalCancel"),
		TEXT("Reuse"),
		TEXT("StaleRequest"),
		TEXT("PawnChanged"),
		TEXT("MissingIndicator")
	};

	// 각 검증 조건을 독립적인 자동화 테스트로 등록한다.
	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FActiveSkillIndicatorTest::RunTest(const FString& Parameters)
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

	// 전용 컨트롤러가 없는 환경에서도 스킬이
	// 정상적으로 발동하는지 별도 검증한다.
	const bool bMissingIndicator = Parameters == TEXT("MissingIndicator");

	APlayerController* PC = nullptr;

	if (bMissingIndicator)
	{
		// 프로젝트 전용 컨트롤러가 없는 상황을 재현한다.
		PC = World->SpawnActor<APlayerController>();
	}
	else
	{
		// 프로젝트 컨트롤러의 실제 Indicator 생성 경로를 사용한다.
		PC = World->SpawnActor<AAimTestPlayerController>();
	}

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

	// 실제 공통 부모 GA가 조준 절차를 수행하도록 설정한다.
	TestAbility->SetTestAimConfig(Config);

	// 현재 테스트 월드에서 해당 컨트롤러가 소유한
	// Indicator만 조회한다.
	//
	// GetOrCreateAimIndicator를 직접 호출하면 테스트 자체가
	// Actor를 생성하여 최초 생성 검증에 영향을 줄 수 있다.
	const auto FindIndicator = [&]() -> AAimIndicator*
	{
		for (TActorIterator<AAimIndicator> It(World); It; ++It)
		{
			AAimIndicator* Indicator = *It;

			if (IsValid(Indicator) && Indicator->GetOwner() == PC)
			{
				return Indicator;
			}
		}

		return nullptr;
	};

	// 동일 컨트롤러에 Indicator가 중복 생성됐는지 검사한다.
	const auto CountIndicators = [&]() -> int32
	{
		int32 Count = 0;

		for (TActorIterator<AAimIndicator> It(World); It; ++It)
		{
			AAimIndicator* Indicator = *It;

			if (IsValid(Indicator) && Indicator->GetOwner() == PC)
			{
				++Count;
			}
		}

		return Count;
	};

	// 현재 테스트 Ability에 연결된 실제 조준 Task를 찾는다.
	//
	// 자동화 테스트에서만 UObject 순회를 사용한다.
	// 런타임 전투 코드에서는 사용하지 않는다.
	const auto FindAimTask = [&]() -> UAbilityTask_AimSkill*
	{
		for (TObjectIterator<UAbilityTask_AimSkill> It; It; ++It)
		{
			UAbilityTask_AimSkill* Task = *It;

			if (!IsValid(Task) || !Task->IsActive())
			{
				continue;
			}

			// 다른 테스트 월드의 Task를 제외한다.
			if (Task->GetWorld() != World)
			{
				continue;
			}

			// 현재 GA가 갱신 이벤트에 연결된 Task만 사용한다.
			if (Task->OnAimUpdated.IsBoundToObject(TestAbility))
			{
				return Task;
			}
		}

		return nullptr;
	};

	// GAS 비용 커밋과 실제 스킬 실행 횟수를 구분하여 검증한다.
	const auto VerifyExecution = [&](int32 ExpectedCount)
	{
		TestEqual(TEXT("GAS 커밋 횟수"), CommitCount, ExpectedCount);

		TestEqual(TEXT("실제 스킬 실행 횟수"), TestAbility->ExecutionCount, ExpectedCount);
	};

	// 스킬 활성화 이전에는 Indicator가 없어야 한다.
	TestEqual(TEXT("최초 Indicator 미생성"), CountIndicators(), 0);

	// 기존 GAS 활성화 경로를 사용한다.
	if (!TestTrue(TEXT("테스트 스킬 활성화"), ASC->TryActivateAbility(Handle, false)))
	{
		return false;
	}

	if (!TestTrue(TEXT("실제 조준 시작 확인"), TestAbility->IsAiming()))
	{
		return false;
	}

	// 조준 시작만으로 비용이나 효과가 적용되면 안 된다.
	VerifyExecution(0);

	// 10. 전용 Indicator가 없는 환경에서도
	// 조준 확정과 실제 스킬 실행은 정상적으로 동작해야 한다.
	if (bMissingIndicator)
	{
		TestEqual(TEXT("전용 컨트롤러가 없으면 Indicator 미생성"), CountIndicators(), 0);

		TestAbility->ConfirmAim();

		VerifyExecution(1);

		TestFalse(TEXT("확정 후 Ability 종료"), TestAbility->IsActive());

		TestEqual(TEXT("확정 후에도 Indicator 미생성"), CountIndicators(), 0);

		return !HasAnyErrors();
	}

	// 실제 GA가 생성한 Indicator를 조회한다.
	AAimIndicator* Indicator = FindIndicator();

	if (!TestNotNull(TEXT("조준 시작 시 Indicator 생성"), Indicator))
	{
		return false;
	}

	TestEqual(TEXT("Indicator 단일 생성"), CountIndicators(), 1);

	TestTrue(TEXT("Indicator 소유자 확인"), Indicator->GetOwner() == PC);

	TestTrue(TEXT("조준 표시 요청 활성화"), Indicator->HasActiveAim());

	TestTrue(TEXT("최초 조준 결과 전달"), Indicator->HasValidAim());

	TestTrue(TEXT("액티브 스킬 표시 목적 확인"), Indicator->GetAimPurpose() == EAimPurpose::Skill);

	TestFalse(TEXT("정상 조준 결과 표시"), Indicator->IsHidden());

	// 실제 전달된 범위 설정과 위치를 조회한다.
	FSkillAimValues Values{};
	FSkillAimResult Result{};

	if (!TestTrue(TEXT("Indicator 조준 데이터 조회"), Indicator->TryGetAimData(Values, Result)))
	{
		return false;
	}

	TestTrue(TEXT("원형 범위 전달"), Values.Shape == ESkillAimShape::Circle);

	TestTrue(TEXT("시전자 중심 범위 전달"), Values.Origin == ESkillAimOrigin::Caster);

	TestTrue(TEXT("반경 500 전달"), FMath::IsNearlyEqual(Values.Radius, 500.0f));

	// 1. 최초 조준 시 표시 요청 및 데이터 전달 확인.
	if (Parameters == TEXT("AimStart"))
	{
		VerifyExecution(0);

		return !HasAnyErrors();
	}

	// 2. 시전자가 이동하면 기존 Task의 갱신 결과가
	// 동일한 Indicator에 반영되어야 한다.
	if (Parameters == TEXT("AimUpdate"))
	{
		UAbilityTask_AimSkill* Task = FindAimTask();

		if (!TestNotNull(TEXT("실제 조준 Task 조회"), Task))
		{
			return false;
		}

		const FVector PreviousOrigin = Result.Origin;

		// 시전자를 X축 방향으로 300 이동시킨다.
		const FVector NewLocation = Character->GetActorLocation() + FVector(300.0, 0.0, 0.0);

		if (!TestTrue(TEXT("테스트 캐릭터 이동"), Character->SetActorLocation(NewLocation)))
		{
			return false;
		}

		// 기존 조준 Task의 실제 갱신 경로를 호출한다.
		Task->TickTask(1.0f / 60.0f);

		FSkillAimValues UpdatedValues{};
		FSkillAimResult UpdatedResult{};

		if (!TestTrue(TEXT("이동 후 표시 데이터 조회"), Indicator->TryGetAimData(UpdatedValues, UpdatedResult)))
		{
			return false;
		}

		const FVector ExpectedOrigin = Character->GetCharacterMovement()->GetActorFeetLocation();

		TestFalse(TEXT("이전 조준 위치에서 변경"), UpdatedResult.Origin.Equals(PreviousOrigin));

		TestTrue(TEXT("실제 캐릭터 발 위치와 표시 중심 일치"), UpdatedResult.Origin.Equals(ExpectedOrigin, 0.01));

		TestTrue(TEXT("이동 후에도 동일 Indicator 유지"), FindIndicator() == Indicator);

		VerifyExecution(0);

		return !HasAnyErrors();
	}

	// 3. 조준 결과가 무효화되면 표시만 숨겨야 한다.
	// 정상 결과가 다시 전달되면 기존 요청으로 복구해야 한다.
	if (Parameters == TEXT("InvalidateRecovery"))
	{
		UAbilityTask_AimSkill* Task = FindAimTask();

		if (!TestNotNull(TEXT("실제 조준 Task 조회"), Task))
		{
			return false;
		}

		// 커서 좌표를 얻지 못한 상황의 이벤트를 재현한다.
		Task->OnAimInvalidated.Broadcast();

		TestTrue(TEXT("무효화 이후에도 표시 요청 유지"), Indicator->HasActiveAim());

		TestFalse(TEXT("무효화 이후 표시 데이터 차단"), Indicator->HasValidAim());

		TestTrue(TEXT("무효화 이후 Indicator 숨김"), Indicator->IsHidden());

		TestTrue(TEXT("무효화 이후에도 스킬 조준 유지"), TestAbility->IsAiming());

		// 다음 정상 Task 갱신으로 복구한다.
		Task->TickTask(1.0f / 60.0f);

		TestTrue(TEXT("정상 조준 결과 복구"), Indicator->HasValidAim());

		TestFalse(TEXT("복구 이후 Indicator 재표시"), Indicator->IsHidden());

		TestTrue(TEXT("기존 Indicator 재사용"), FindIndicator() == Indicator);

		VerifyExecution(0);

		return !HasAnyErrors();
	}

	// 4~6. 종료 경로와 관계없이 표시 요청이 제거되어야 한다.
	// 확정된 스킬만 커밋과 실제 효과 실행을 허용한다.
	if (Parameters == TEXT("Cancel") || Parameters == TEXT("Confirm") || Parameters == TEXT("ExternalCancel"))
	{
		const bool bConfirm = Parameters == TEXT("Confirm");

		if (bConfirm)
		{
			// 사용자 좌클릭 확정에 해당하는 경로.
			TestAbility->ConfirmAim();
		}
		else if (Parameters == TEXT("ExternalCancel"))
		{
			// GAS에서 외부 원인으로 Ability를 취소하는 경로.
			ASC->CancelAbilityHandle(Handle);
		}
		else
		{
			// 동일한 스킬 키를 다시 눌러 취소하는 경로.
			TestAbility->CancelAim();
		}

		TestFalse(TEXT("Ability 종료"), TestAbility->IsActive());

		TestFalse(TEXT("표시 요청 종료"), Indicator->HasActiveAim());

		TestFalse(TEXT("표시 데이터 초기화"), Indicator->HasValidAim());

		TestTrue(TEXT("종료 이후 Indicator 숨김"), Indicator->IsHidden());

		TestTrue(TEXT("종료 이후 기존 Actor 유지"), FindIndicator() == Indicator);

		VerifyExecution(bConfirm ? 1 : 0);

		AddInfo(FString::Printf(TEXT("[SkillIndicator] Case=%s | Commits=%d | Executions=%d"),
			*Parameters, CommitCount, TestAbility->ExecutionCount));

		return !HasAnyErrors();
	}

	// 7. 실제 Ability 활성화와 취소를 반복해도
	// 동일한 표시 Actor를 재사용해야 한다.
	if (Parameters == TEXT("Reuse"))
	{
		constexpr int32 RepeatCount = 100;

		// 최초 활성화는 공통 초기화에서 이미 처리했다.
		for (int32 Index = 0; Index < RepeatCount; ++Index)
		{
			if (Index > 0)
			{
				if (!TestTrue(TEXT("반복 스킬 활성화"), ASC->TryActivateAbility(Handle, false)))
				{
					return false;
				}
			}

			if (!TestTrue(TEXT("반복 조준 상태 확인"), TestAbility->IsAiming()))
			{
				return false;
			}

			if (!IsValid(Indicator) || FindIndicator() != Indicator || CountIndicators() != 1 || !Indicator->HasValidAim())
			{
				AddError(FString::Printf(TEXT("Indicator 재사용 실패. 반복 횟수=%d"), Index + 1));

				return false;
			}

			TestAbility->CancelAim();

			if (!IsValid(Indicator) || Indicator->HasActiveAim() || !Indicator->IsHidden())
			{
				AddError(FString::Printf(TEXT("Indicator 종료 처리 실패. 반복 횟수=%d"), Index + 1));

				return false;
			}
		}

		TestEqual(TEXT("실제 Ability 활성화 100회"), TestAbility->ActivationCount, RepeatCount);

		TestEqual(TEXT("반복 이후 Indicator 1개 유지"), CountIndicators(), 1);

		VerifyExecution(0);

		AddInfo(FString::Printf(TEXT("[SkillIndicator Reuse] Activations=%d | Actors=%d | Commits=%d | Executions=%d"),
			TestAbility->ActivationCount, CountIndicators(), CommitCount, TestAbility->ExecutionCount));

		return !HasAnyErrors();
	}

	// 8. 일반 공격 표시가 새롭게 시작된 이후
	// 이전 스킬의 종료 이벤트가 신규 표시를 제거하면 안 된다.
	if (Parameters == TEXT("StaleRequest"))
	{
		// 실제 일반 공격 사거리 표시와 동일한
		// 시전자 중심 원형 범위를 구성한다.
		FSkillAimValues AttackValues = Values;
		AttackValues.Radius = 1200.0f;

		// 기존 스킬 표시를 일반 공격 표시로 교체한다.
		const FGuid AttackRequestId = Indicator->BeginAim(EAimPurpose::BasicAttack, AttackValues);

		if (!TestTrue(TEXT("일반 공격 표시 요청 생성"), AttackRequestId.IsValid()))
		{
			return false;
		}

		if (!TestTrue(TEXT("일반 공격 표시 결과 전달"), Indicator->UpdateAim(AttackRequestId, Result)))
		{
			return false;
		}

		// 이전 스킬에 연결된 GA를 종료한다.
		TestAbility->CancelAim();

		TestTrue(TEXT("신규 일반 공격 요청 유지"), Indicator->IsCurrentRequest(AttackRequestId));

		TestTrue(TEXT("일반 공격 표시 목적 유지"), Indicator->GetAimPurpose() == EAimPurpose::BasicAttack);

		TestTrue(TEXT("일반 공격 조준 결과 유지"), Indicator->HasValidAim());

		TestFalse(TEXT("일반 공격 표시 유지"), Indicator->IsHidden());

		VerifyExecution(0);

		// 테스트에서 직접 생성한 표시 요청을 정리한다.
		Indicator->EndAim(AttackRequestId);

		return !HasAnyErrors();
	}

	// 9. 조종하는 캐릭터가 변경되면 이전 캐릭터에서 사용하던
	// 표시 Actor와 조준 Task를 정리해야 한다.
	if (Parameters == TEXT("PawnChanged"))
	{
		UAbilityTask_AimSkill* Task = FindAimTask();

		if (!TestNotNull(TEXT("실제 조준 Task 조회"), Task))
		{
			return false;
		}

		TWeakObjectPtr<AAimIndicator> PreviousIndicator = Indicator;
		TWeakObjectPtr<UAbilityTask_AimSkill> PreviousTask = Task;

		FActorSpawnParameters SpawnParams;

		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// 기존 캐릭터와 다른 위치에 새로운 캐릭터를 생성한다.
		ACharacter* NewCharacter = World->SpawnActor<ACharacter>(ACharacter::StaticClass(),
			FVector(1000.0, 0.0, 0.0), FRotator::ZeroRotator, SpawnParams);

		if (!TestNotNull(TEXT("교체 캐릭터 생성"), NewCharacter))
		{
			return false;
		}

		// 실제 Possess 경로를 통해 SetPawn을 호출한다.
		PC->Possess(NewCharacter);

		TestTrue(TEXT("새 캐릭터 Possess 확인"), PC->GetPawn() == NewCharacter);

		TestFalse(TEXT("이전 Indicator 제거"), PreviousIndicator.IsValid());

		TestEqual(TEXT("Pawn 교체 직후 Indicator 미생성"), CountIndicators(), 0);

		// 기존 Task가 아직 실행 중이라면 소유자 변경을 감지시킨다.
		if (PreviousTask.IsValid() && PreviousTask->IsActive())
		{
			PreviousTask->TickTask(1.0f / 60.0f);
		}

		TestFalse(TEXT("이전 캐릭터 조준 종료"), TestAbility->IsAiming());

		TestFalse(TEXT("이전 캐릭터 Ability 종료"), TestAbility->IsActive());

		VerifyExecution(0);

		return !HasAnyErrors();
	}

	// 등록된 테스트 이름과 실행 분기가 일치하지 않으면 실패한다.
	AddError(FString::Printf(TEXT("지원하지 않는 Indicator 테스트 조건: %s"), *Parameters));

	return false;
}

#endif
