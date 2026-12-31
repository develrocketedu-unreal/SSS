#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"

#include "Growth/GrowthComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ProjectGameplayTags.h"

#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace AugmentTest
{
	bool RunActiveSkillInputTest(FAutomationTestBase& Test, const FString& Parameters, FPassiveTestContext& Context,
		UGA_ActiveSkillTest* TestAbility, int32 SlotIndex, UGA_ActiveSkillTest* OtherAbility,
		int32 OtherSlotIndex, TFunctionRef<void(bool)> SetSelecting)
	{
		UWorld* World = Context.World;
		UAbilitySystemComponent* ASC = Context.ASC;
		UGrowthComponent* Growth = Context.Growth;

		// 기존 테스트에서 생성하고 지급한 객체를 사용한다.
		if (!IsValid(World) || !IsValid(ASC) || !IsValid(Growth) || !IsValid(Context.Owner) || !IsValid(TestAbility))
		{
			Test.AddError(TEXT("슬롯 입력 테스트 환경이 유효하지 않습니다."));

			return false;
		}

		// 실시간 조준 Task에 필요한 Character를 생성한다.
		ACharacter* Character = World->SpawnActor<ACharacter>();

		if (!Test.TestNotNull(TEXT("조준용 캐릭터 생성"), Character))
		{
			return false;
		}

		// 공용 플레이어 BP에 의존하지 않는 테스트용 컨트롤러.
		APlayerController* PC = World->SpawnActor<APlayerController>();

		if (!Test.TestNotNull(TEXT("조준용 컨트롤러 생성"), PC))
		{
			return false;
		}

		PC->SetAsLocalPlayerController();
		PC->Possess(Character);

		if (!Test.TestTrue(TEXT("로컬 캐릭터 소유 확인"), PC->IsLocalController() && PC->GetPawn() == Character))
		{
			return false;
		}

		// 증강 지급에 사용한 기존 ASC와 Owner를 유지하고
		// 조준에 필요한 Avatar만 Character로 변경한다.
		Context.Owner->SetOwner(PC);

		ASC->InitAbilityActorInfo(Context.Owner, Character);

		if (!Test.TestTrue(TEXT("GAS 컨트롤러 연결 확인"), ASC->AbilityActorInfo.IsValid()
			&& ASC->AbilityActorInfo->PlayerController.Get() == PC))
		{
			return false;
		}

		// NullRHI에서도 검증할 수 있는 자기 중심 원형 스킬.
		FSkillAimConfig Config;

		Config.Shape = ESkillAimShape::Circle;
		Config.Origin = ESkillAimOrigin::Caster;
		Config.Radius = FScalableFloat(500.0f);

		// 실제 공통 부모 GA의 조준 경로를 활성화한다.
		TestAbility->bUseParentActivation = true;
		TestAbility->SetTestAimConfig(Config);

		if (IsValid(OtherAbility))
		{
			OtherAbility->bUseParentActivation = true;
			OtherAbility->SetTestAimConfig(Config);
		}

		// 첫 번째 스킬과 두 번째 스킬의 커밋을 구분한다.
		int32 CommitCount = 0;
		int32 OtherCommitCount = 0;

		const FDelegateHandle CommitHandle =
			ASC->AbilityCommittedCallbacks.AddLambda([&](UGameplayAbility* Ability)
			{
				if (Ability == TestAbility)
				{
					++CommitCount;
				}
				else if (OtherAbility && Ability == OtherAbility)
				{
					++OtherCommitCount;
				}
			});

		// 지역 변수에 대한 델리게이트 참조를 정리하고
		// 실행 중인 테스트용 Ability를 종료한다.
		ON_SCOPE_EXIT
		{
			if (IsValid(ASC))
			{
				ASC->AbilityCommittedCallbacks.Remove(CommitHandle);

				// 독립 테스트 ASC에 등록된 Ability만 정리한다.
				ASC->CancelAllAbilities();
			}
		};

		// GA 활성화, GAS 커밋, 실제 스킬 실행을 각각 검증한다.
		const auto VerifyCounts = [&](int32 ExpectedActivations, int32 ExpectedCommits, int32 ExpectedExecutions)
		{
			Test.TestEqual(TEXT("GA 활성화 횟수"), TestAbility->ActivationCount, ExpectedActivations);

			Test.TestEqual(TEXT("GAS 커밋 횟수"), CommitCount, ExpectedCommits);

			Test.TestEqual(TEXT("실제 스킬 실행 횟수"), TestAbility->ExecutionCount, ExpectedExecutions);
		};

		// 종료 이후 조준 상태와 이전 결과가 남지 않아야 한다.
		const auto VerifyFinished = [&]()
		{
			FSkillAimResult Preview{};

			Test.TestFalse(TEXT("GA 종료"), TestAbility->IsActive());

			Test.TestFalse(TEXT("조준 종료"), TestAbility->IsAiming());

			Test.TestFalse(TEXT("종료 후 조준 결과 조회 차단"), TestAbility->TryGetAimPreview(Preview));
		};

		// 1. 비어 있는 슬롯을 입력해도
		// 장착된 다른 스킬이 발동하지 않아야 한다.
		if (Parameters == TEXT("InputEmpty"))
		{
			int32 EmptyCount = 0;

			for (int32 Index = 0; Index < 4; ++Index)
			{
				if (Growth->GetActiveSlot(Index).IsNone())
				{
					Growth->HandleActiveSkillInput(Index);

					++EmptyCount;
				}
			}

			Test.TestEqual(TEXT("빈 슬롯 3개 확인"), EmptyCount, 3);

			VerifyCounts(0, 0, 0);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 2. 잘못된 슬롯 인덱스와 조준 중이 아닌 상태의
		// 확정 및 취소 요청을 안전하게 무시한다.
		if (Parameters == TEXT("InputInvalid"))
		{
			Growth->HandleActiveSkillInput(-1);
			Growth->HandleActiveSkillInput(4);
			Growth->HandleActiveSkillInput(MAX_int32);

			Growth->ConfirmActiveSkillAim();
			Growth->CancelActiveSkillAim();

			VerifyCounts(0, 0, 0);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 실제 증강 획득 시 무작위로 배정된 슬롯을 입력한다.
		Growth->HandleActiveSkillInput(SlotIndex);

		if (!Test.TestTrue(TEXT("슬롯 입력을 통한 조준 시작"), TestAbility->IsAiming()))
		{
			return false;
		}

		FSkillAimResult Preview{};

		if (!Test.TestTrue(TEXT("초기 조준 결과 조회"), TestAbility->TryGetAimPreview(Preview)))
		{
			return false;
		}

		// 조준 시작만으로 비용과 효과가 적용되면 안 된다.
		VerifyCounts(1, 0, 0);

		// 3. 정상적인 슬롯 입력으로 조준 상태에 진입한다.
		if (Parameters == TEXT("InputStart"))
		{
			return !Test.HasAnyErrors();
		}

		// 4. 같은 슬롯을 다시 입력하면 기존 조준을 취소한다.
		if (Parameters == TEXT("InputToggle"))
		{
			Growth->HandleActiveSkillInput(SlotIndex);

			VerifyCounts(1, 0, 0);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 5. 성장 컴포넌트를 통해 조준을 확정한다.
		if (Parameters == TEXT("InputConfirm"))
		{
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(1, 1, 1);
			VerifyFinished();

			Test.TestTrue(TEXT("최종 조준 위치 전달"), TestAbility->LastExecutedAim.Origin.Equals(Preview.Origin));

			return !Test.HasAnyErrors();
		}

		// 6. 연속 확정 입력으로 중복 실행되지 않아야 한다.
		if (Parameters == TEXT("InputDuplicate"))
		{
			Growth->ConfirmActiveSkillAim();
			Growth->ConfirmActiveSkillAim();
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(1, 1, 1);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 7. 외부 취소 요청은 비용을 적용하지 않고 종료한다.
		if (Parameters == TEXT("InputCancel"))
		{
			Growth->CancelActiveSkillAim();

			VerifyCounts(1, 0, 0);
			VerifyFinished();

			// 이미 취소된 조준에 대한 확정 요청도 무시한다.
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(1, 0, 0);

			return !Test.HasAnyErrors();
		}

		// 8. 다른 장착 스킬을 입력하더라도
		// 기존 조준을 유지하고 두 번째 스킬 발동을 차단한다.
		if (Parameters == TEXT("InputOtherSlot"))
		{
			if (!Test.TestNotNull(TEXT("두 번째 스킬 확인"), OtherAbility))
			{
				return false;
			}

			Growth->HandleActiveSkillInput(OtherSlotIndex);

			Test.TestTrue(TEXT("기존 조준 유지"), TestAbility->IsAiming());

			Test.TestFalse(TEXT("두 번째 스킬 조준 차단"), OtherAbility->IsAiming());

			Test.TestEqual(TEXT("두 번째 GA 활성화 차단"), OtherAbility->ActivationCount, 0);

			Test.TestEqual(TEXT("두 번째 GA 실행 차단"), OtherAbility->ExecutionCount, 0);

			Test.TestEqual(TEXT("두 번째 GA 커밋 차단"), OtherCommitCount, 0);

			VerifyCounts(1, 0, 0);

			// 이후 확정은 처음 조준한 스킬에 적용되어야 한다.
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(1, 1, 1);
			VerifyFinished();

			Test.TestEqual(TEXT("확정 이후 두 번째 GA 실행 없음"), OtherAbility->ExecutionCount, 0);

			Test.TestEqual(TEXT("확정 이후 두 번째 GA 커밋 없음"), OtherCommitCount, 0);

			return !Test.HasAnyErrors();
		}

		// 9. 조준 중 증강 선택이 시작되면
		// 마우스 확정 입력이 스킬로 전달되지 않아야 한다.
		if (Parameters == TEXT("InputSelecting"))
		{
			SetSelecting(true);

			Growth->ConfirmActiveSkillAim();

			SetSelecting(false);

			VerifyCounts(1, 0, 0);

			Test.TestTrue(TEXT("증강 선택 중 기존 조준 유지"), TestAbility->IsAiming());

			// 선택 상태가 해제되면 정상적으로 확정할 수 있다.
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(1, 1, 1);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 10. 동일 슬롯을 통해 취소한 후 다시 조준하고
		// 정상적으로 확정할 수 있어야 한다.
		if (Parameters == TEXT("InputReactivation"))
		{
			// 첫 번째 조준 취소.
			Growth->HandleActiveSkillInput(SlotIndex);

			VerifyCounts(1, 0, 0);
			VerifyFinished();

			// 동일한 슬롯으로 두 번째 조준 시작.
			Growth->HandleActiveSkillInput(SlotIndex);

			Test.TestTrue(TEXT("취소 후 재조준 성공"), TestAbility->IsAiming());

			VerifyCounts(2, 0, 0);

			// 두 번째 조준 확정.
			Growth->ConfirmActiveSkillAim();

			VerifyCounts(2, 1, 1);
			VerifyFinished();

			return !Test.HasAnyErrors();
		}

		// 등록되지 않은 테스트 조건이 통과하지 않도록 한다.
		Test.AddError(FString::Printf(TEXT("알 수 없는 슬롯 입력 테스트 조건: %s"), *Parameters));

		return false;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR