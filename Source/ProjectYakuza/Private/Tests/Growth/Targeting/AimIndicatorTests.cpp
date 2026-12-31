#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "Combat/Targeting/AimIndicator.h"
#include "Combat/Targeting/SkillAim.h"

#include <limits>

/**
 * 일반 공격 및 액티브 스킬의 공통 조준 표시 생명주기 검증.
 *
 * 기존 테스트 월드와 SkillAim 계산을 재사용하여
 * 표시 요청 시작, 갱신, 무효화 및 종료를 검증한다.
 *
 * 실제 Material과 렌더링에 의존하지 않는다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAimIndicatorLifecycleTest, "ProjectYakuza.Growth.AimIndicator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAimIndicatorLifecycleTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 각 생명주기 조건을 독립적인 테스트로 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("InitialState"),
		TEXT("SkillBegin"),
		TEXT("BasicAttackBegin"),
		TEXT("InvalidRequest"),
		TEXT("Update"),
		TEXT("InvalidResult"),
		TEXT("Invalidate"),
		TEXT("RequestReplacement"),
		TEXT("StaleUpdate"),
		TEXT("StaleEnd"),
		TEXT("End"),
		TEXT("Reuse")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FAimIndicatorLifecycleTest::RunTest(const FString& Parameters)
{
	// 기존 성장 시스템 테스트 월드를 재사용한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("테스트 월드 생성"), World))
	{
		return false;
	}

	// 테스트 도중 실패하거나 조기 반환하더라도 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	// 실제 게임에서 사용할 Indicator Actor를 생성한다.
	AAimIndicator* Indicator = World->SpawnActor<AAimIndicator>();

	if (!TestNotNull(TEXT("Indicator Actor 생성"), Indicator))
	{
		return false;
	}

	// 실제 화염탄과 같은 시전자 중심 부채꼴 설정.
	FSkillAimValues SkillValues{};

	SkillValues.Shape = ESkillAimShape::Cone;
	SkillValues.Origin = ESkillAimOrigin::Caster;
	SkillValues.Range = 800.0f;
	SkillValues.Angle = 60.0f;

	// A키 일반 공격 사거리 표시를 위한 테스트용 원형 설정.
	// 실제 게임의 공격 사거리와 분리된 고정 테스트 값이다.
	FSkillAimValues AttackValues{};

	AttackValues.Shape = ESkillAimShape::Circle;
	AttackValues.Origin = ESkillAimOrigin::Caster;
	AttackValues.Radius = 1500.0f;

	// 시전자와 커서의 월드 좌표를 구성한다.
	const FVector CasterLocation(100.0, 200.0, 0.0);
	const FVector CursorLocation(1100.0, 200.0, 0.0);

	FSkillAimResult SkillResult{};
	FSkillAimResult AttackResult{};

	// 기존 SkillAim의 실제 부채꼴 조준 계산을 재사용한다.
	if (!TestTrue(TEXT("부채꼴 조준 결과 계산"),
		SkillAim::TryResolveAim(SkillValues, CasterLocation, CursorLocation, SkillResult)))
	{
		return false;
	}

	// 자기 중심 원형은 커서 방향 없이도 계산 가능해야 한다.
	if (!TestTrue(TEXT("일반 공격 범위 계산"),
		SkillAim::TryResolveAim(AttackValues, CasterLocation, CasterLocation, AttackResult)))
	{
		return false;
	}

	// 표시 요청과 조준 결과 및 Actor 숨김 상태를 함께 검사한다.
	const auto VerifyState = [&](bool bExpectedActive, bool bExpectedValid, bool bExpectedHidden)
	{
		TestEqual(TEXT("표시 요청 활성 상태"), Indicator->HasActiveAim(), bExpectedActive);

		TestEqual(TEXT("조준 결과 유효 상태"), Indicator->HasValidAim(), bExpectedValid);

		TestEqual(TEXT("Indicator 숨김 상태"), Indicator->IsHidden(), bExpectedHidden);
	};

	// 현재 표시 중인 부채꼴 데이터의 보존 여부를 검사한다.
	const auto VerifySkillData = [&]()
	{
		FSkillAimValues Values{};
		FSkillAimResult Result{};

		if (!TestTrue(TEXT("부채꼴 표시 데이터 조회"), Indicator->TryGetAimData(Values, Result)))
		{
			return;
		}

		TestTrue(TEXT("부채꼴 형태 유지"), Values.Shape == ESkillAimShape::Cone);

		TestEqual(TEXT("부채꼴 사거리 유지"), Values.Range, SkillValues.Range);

		TestEqual(TEXT("부채꼴 전체 각도 유지"), Values.Angle, SkillValues.Angle);

		TestTrue(TEXT("조준 방향 유지"), Result.Direction.Equals(SkillResult.Direction));

		TestTrue(TEXT("조준 목표 위치 유지"), Result.TargetLocation.Equals(SkillResult.TargetLocation));
	};

	// 1. 최초 생성 상태와 불필요한 실행 기능 비활성화 검증.
	if (Parameters == TEXT("InitialState"))
	{
		VerifyState(false, false, true);

		TestTrue(TEXT("초기 표시 목적 없음"), Indicator->GetAimPurpose() == EAimPurpose::None);

		TestFalse(TEXT("Actor Tick 사용 차단"), Indicator->PrimaryActorTick.bCanEverTick);

		TestFalse(TEXT("충돌 비활성화"), Indicator->GetActorEnableCollision());

		TestFalse(TEXT("네트워크 복제 비활성화"), Indicator->GetIsReplicated());

		TestFalse(TEXT("무효 요청 식별자 차단"), Indicator->IsCurrentRequest(FGuid{}));

		FSkillAimValues Values{};
		FSkillAimResult Result{};

		TestFalse(TEXT("초기 표시 데이터 조회 차단"), Indicator->TryGetAimData(Values, Result));

		return !HasAnyErrors();
	}

	// 2. 정상적인 액티브 스킬 표시 요청 시작.
	if (Parameters == TEXT("SkillBegin"))
	{
		const FGuid RequestId = Indicator->BeginAim(EAimPurpose::Skill, SkillValues);

		TestTrue(TEXT("유효한 요청 식별자 발급"), RequestId.IsValid());

		TestTrue(TEXT("현재 요청 식별자 확인"), Indicator->IsCurrentRequest(RequestId));

		TestTrue(TEXT("액티브 스킬 표시 목적"), Indicator->GetAimPurpose() == EAimPurpose::Skill);

		// 표시 요청이 시작되어도 정상 위치를 받기 전까지는 숨긴다.
		VerifyState(true, false, true);

		return !HasAnyErrors();
	}

	// 3. 시전자 중심의 일반 공격 사거리 표시 요청.
	if (Parameters == TEXT("BasicAttackBegin"))
	{
		const FGuid RequestId = Indicator->BeginAim(EAimPurpose::BasicAttack, AttackValues);

		if (!TestTrue(TEXT("일반 공격 요청 생성"), RequestId.IsValid()))
		{
			return false;
		}

		TestTrue(TEXT("일반 공격 표시 목적"), Indicator->GetAimPurpose() == EAimPurpose::BasicAttack);

		// 자기 중심 원형은 방향이 0이어도 정상이다.
		TestTrue(TEXT("일반 공격 범위 갱신"), Indicator->UpdateAim(RequestId, AttackResult));

		VerifyState(true, true, false);

		FSkillAimValues Values{};
		FSkillAimResult Result{};

		if (!TestTrue(TEXT("일반 공격 표시 데이터 조회"), Indicator->TryGetAimData(Values, Result)))
		{
			return false;
		}

		TestEqual(TEXT("일반 공격 반경 유지"), Values.Radius, 1500.0f);

		TestTrue(TEXT("일반 공격 중심 위치 확인"), Result.Origin.Equals(CasterLocation));

		TestTrue(TEXT("방향 없는 자기 중심 범위 허용"), Result.Direction.IsNearlyZero());

		return !HasAnyErrors();
	}

	// 나머지 테스트의 공통 시작 상태를 구성한다.
	const FGuid SkillRequestId = Indicator->BeginAim(EAimPurpose::Skill, SkillValues);

	if (!TestTrue(TEXT("공통 스킬 표시 요청 생성"), SkillRequestId.IsValid()))
	{
		return false;
	}

	if (!TestTrue(TEXT("공통 스킬 표시 갱신"), Indicator->UpdateAim(SkillRequestId, SkillResult)))
	{
		return false;
	}

	VerifyState(true, true, false);

	// 4. 잘못된 요청은 기존 정상 표시를 변경하지 않아야 한다.
	if (Parameters == TEXT("InvalidRequest"))
	{
		FSkillAimValues InvalidValues = SkillValues;

		// 부채꼴은 양수 사거리가 필요하다.
		InvalidValues.Range = 0.0f;

		TestFalse(TEXT("사거리 0 차단"),
			Indicator->BeginAim(EAimPurpose::Skill, InvalidValues).IsValid());

		TestFalse(TEXT("표시 목적 None 차단"),
			Indicator->BeginAim(EAimPurpose::None, SkillValues).IsValid());

		TestFalse(TEXT("일반 공격 부채꼴 요청 차단"),
			Indicator->BeginAim(EAimPurpose::BasicAttack, SkillValues).IsValid());

		// 일반 공격은 시전자 중심 원형만 허용한다.
		InvalidValues = AttackValues;
		InvalidValues.Origin = ESkillAimOrigin::Cursor;
		InvalidValues.Range = 1000.0f;

		TestFalse(TEXT("일반 공격 커서 중심 요청 차단"),
			Indicator->BeginAim(EAimPurpose::BasicAttack, InvalidValues).IsValid());

		// 실패한 요청이 기존 표시를 덮어쓰지 않아야 한다.
		TestTrue(TEXT("기존 요청 식별자 유지"), Indicator->IsCurrentRequest(SkillRequestId));

		VerifyState(true, true, false);
		VerifySkillData();

		return !HasAnyErrors();
	}

	// 5. 정상적인 실시간 조준 위치 및 방향 갱신.
	if (Parameters == TEXT("Update"))
	{
		VerifySkillData();

		// 기존 +X 방향에서 +Y 방향으로 커서를 이동한다.
		const FVector NewCursor(100.0, 1200.0, 0.0);

		FSkillAimResult NewResult{};

		if (!TestTrue(TEXT("변경된 커서 위치 계산"),
			SkillAim::TryResolveAim(SkillValues, CasterLocation, NewCursor, NewResult)))
		{
			return false;
		}

		TestTrue(TEXT("변경된 조준 결과 적용"),
			Indicator->UpdateAim(SkillRequestId, NewResult));

		FSkillAimValues Values{};
		FSkillAimResult Result{};

		if (!TestTrue(TEXT("갱신된 데이터 조회"),
			Indicator->TryGetAimData(Values, Result)))
		{
			return false;
		}

		TestTrue(TEXT("조준 방향 90도 변경"),
			Result.Direction.Equals(FVector::RightVector));

		TestTrue(TEXT("최대 사거리 기준 목표 위치 갱신"),
			Result.TargetLocation.Equals(FVector(100.0, 1000.0, 0.0)));

		TestEqual(TEXT("조준 중 기존 사거리 유지"), Values.Range, SkillValues.Range);

		VerifyState(true, true, false);

		return !HasAnyErrors();
	}

	// 6. 비정상적인 좌표와 방향은 표시하지 않아야 한다.
	if (Parameters == TEXT("InvalidResult"))
	{
		const auto VerifyInvalidResult = [&](const FSkillAimResult& InvalidResult)
			{
				TestFalse(TEXT("비정상 조준 결과 차단"),
					Indicator->UpdateAim(SkillRequestId, InvalidResult));

				// 요청 자체는 유지하고 잘못된 결과만 제거한다.
				VerifyState(true, false, true);

				TestTrue(TEXT("무효화 이후 정상 결과 복구"),
					Indicator->UpdateAim(SkillRequestId, SkillResult));

				VerifyState(true, true, false);
			};

		FSkillAimResult InvalidResult = SkillResult;

		// 좌표에 NaN이 포함된 경우.
		InvalidResult.Origin.X = std::numeric_limits<double>::quiet_NaN();

		VerifyInvalidResult(InvalidResult);

		// 조준 거리가 무한대인 경우.
		InvalidResult = SkillResult;
		InvalidResult.Distance = std::numeric_limits<float>::infinity();

		VerifyInvalidResult(InvalidResult);

		// 음수 거리 차단.
		InvalidResult = SkillResult;
		InvalidResult.Distance = -1.0f;

		VerifyInvalidResult(InvalidResult);

		// 부채꼴은 조준 방향이 반드시 필요하다.
		InvalidResult = SkillResult;
		InvalidResult.Direction = FVector::ZeroVector;

		VerifyInvalidResult(InvalidResult);

		return !HasAnyErrors();
	}

	// 7. 커서 위치 무효화 후 동일한 요청으로 정상 복귀한다.
	if (Parameters == TEXT("Invalidate"))
	{
		TestTrue(TEXT("현재 조준 결과 무효화"), Indicator->InvalidateAim(SkillRequestId));

		VerifyState(true, false, true);

		TestTrue(TEXT("무효화 이후 요청 식별자 유지"), Indicator->IsCurrentRequest(SkillRequestId));

		// 조회 실패 시 호출자의 기존 출력값을 유지해야 한다.
		FSkillAimValues Values{};
		FSkillAimResult Result{};

		Values.Range = 777.0f;
		Result.Distance = 333.0f;

		TestFalse(TEXT("무효화 상태에서 데이터 조회 차단"), Indicator->TryGetAimData(Values, Result));

		TestEqual(TEXT("기존 출력 범위 수치 보존"), Values.Range, 777.0f);

		TestEqual(TEXT("기존 출력 조준 결과 보존"), Result.Distance, 333.0f);

		// 별도의 BeginAim 없이 기존 요청으로 복구한다.
		TestTrue(TEXT("동일 요청을 통한 정상 복귀"), Indicator->UpdateAim(SkillRequestId, SkillResult));

		VerifyState(true, true, false);
		VerifySkillData();

		return !HasAnyErrors();
	}

	// 8~10. 기존 스킬 표시를 일반 공격 표시로 교체한다.
	if (Parameters == TEXT("RequestReplacement") || Parameters == TEXT("StaleUpdate") || Parameters == TEXT("StaleEnd"))
	{
		const FGuid AttackRequestId = Indicator->BeginAim(EAimPurpose::BasicAttack, AttackValues);

		if (!TestTrue(TEXT("새로운 일반 공격 요청 생성"), AttackRequestId.IsValid()))
		{
			return false;
		}

		TestTrue(TEXT("서로 다른 요청 식별자 발급"), AttackRequestId != SkillRequestId);

		TestFalse(TEXT("이전 스킬 요청 만료"), Indicator->IsCurrentRequest(SkillRequestId));

		TestTrue(TEXT("신규 일반 공격 요청 활성화"), Indicator->IsCurrentRequest(AttackRequestId));

		// 이전 스킬의 조준 결과가 새 요청에 남으면 안 된다.
		VerifyState(true, false, true);

		if (!TestTrue(TEXT("일반 공격 범위 표시"),
			Indicator->UpdateAim(AttackRequestId, AttackResult)))
		{
			return false;
		}

		// 9. 이전 요청에서 늦게 도착한 갱신 및 무효화 이벤트.
		if (Parameters == TEXT("StaleUpdate"))
		{
			TestFalse(TEXT("이전 요청의 위치 갱신 차단"), Indicator->UpdateAim(SkillRequestId, SkillResult));

			TestFalse(TEXT("이전 요청의 무효화 차단"), Indicator->InvalidateAim(SkillRequestId));
		}

		// 10. 이전 요청의 종료가 현재 표시를 제거하면 안 된다.
		if (Parameters == TEXT("StaleEnd"))
		{
			TestFalse(TEXT("이전 요청의 종료 차단"), Indicator->EndAim(SkillRequestId));
		}

		// 모든 경우에 신규 일반 공격 표시가 유지되어야 한다.
		VerifyState(true, true, false);

		TestTrue(TEXT("일반 공격 표시 목적 유지"), Indicator->GetAimPurpose() == EAimPurpose::BasicAttack);

		FSkillAimValues Values{};
		FSkillAimResult Result{};

		if (!TestTrue(TEXT("교체 이후 표시 데이터 조회"), Indicator->TryGetAimData(Values, Result)))
		{
			return false;
		}

		TestTrue(TEXT("교체 이후 원형 범위 유지"), Values.Shape == ESkillAimShape::Circle);

		TestEqual(TEXT("교체 이후 일반 공격 반경 유지"), Values.Radius, AttackValues.Radius);

		TestTrue(TEXT("신규 요청의 위치 데이터 유지"), Result.Origin.Equals(AttackResult.Origin));

		return !HasAnyErrors();
	}

	// 11. 표시 종료 시 요청 및 조준 상태를 초기화한다.
	if (Parameters == TEXT("End"))
	{
		TestTrue(TEXT("현재 표시 종료"), Indicator->EndAim(SkillRequestId));

		VerifyState(false, false, true);

		TestTrue(TEXT("표시 목적 초기화"), Indicator->GetAimPurpose() == EAimPurpose::None);

		TestFalse(TEXT("종료된 요청 식별자 무효화"), Indicator->IsCurrentRequest(SkillRequestId));

		TestFalse(TEXT("동일 요청 중복 종료 차단"), Indicator->EndAim(SkillRequestId));

		TestFalse(TEXT("종료 이후 위치 갱신 차단"), Indicator->UpdateAim(SkillRequestId, SkillResult));

		TestFalse(TEXT("종료 이후 무효화 요청 차단"), Indicator->InvalidateAim(SkillRequestId));

		FSkillAimValues Values{};
		FSkillAimResult Result{};

		TestFalse(TEXT("종료 이후 표시 데이터 조회 차단"), Indicator->TryGetAimData(Values, Result));

		return !HasAnyErrors();
	}

		// 12. 동일 Indicator Actor의 반복 재사용 검증.
	if (Parameters == TEXT("Reuse"))
	{
		// 공통 초기화 과정에서 시작한 요청을 먼저 종료한다.
		if (!TestTrue(TEXT("초기 표시 종료"),
			Indicator->EndAim(SkillRequestId)))
		{
			return false;
		}

		constexpr int32 RepeatCount = 100;

		const uint32 OriginalActorId = Indicator->GetUniqueID();

		TSet<FGuid> RequestIds;
		RequestIds.Reserve(RepeatCount);

		int32 SuccessfulUpdates = 0;
		int32 SuccessfulEnds = 0;

		for (int32 Index = 0; Index < RepeatCount; ++Index)
		{
			// 스킬과 일반 공격을 번갈아 표시한다.
			const bool bSkill = (Index % 2) == 0;

			const EAimPurpose Purpose = bSkill ? EAimPurpose::Skill : EAimPurpose::BasicAttack;

			const FSkillAimValues& Values = bSkill ? SkillValues : AttackValues;

			const FSkillAimResult& Result = bSkill ? SkillResult : AttackResult;

			const FGuid RequestId = Indicator->BeginAim(Purpose, Values);

			if (!RequestId.IsValid() || RequestIds.Contains(RequestId))
			{
				AddError(FString::Printf(TEXT("표시 요청 식별자 생성 실패: %d"), Index));

				return false;
			}

			RequestIds.Add(RequestId);

			if (Indicator->UpdateAim(RequestId, Result))
			{
				++SuccessfulUpdates;
			}

			if (Indicator->EndAim(RequestId))
			{
				++SuccessfulEnds;
			}

			// 매 반복 종료 시 기존 Actor가 유지되어야 한다.
			if (!IsValid(Indicator) || Indicator->GetUniqueID() != OriginalActorId)
			{
				AddError(TEXT("반복 사용 중 Indicator Actor 변경"));

				return false;
			}

			if (Indicator->HasActiveAim() || Indicator->HasValidAim() || !Indicator->IsHidden())
			{
				AddError(TEXT("반복 종료 이후 표시 상태 잔존"));

				return false;
			}
		}

		// 테스트 월드에 존재하는 실제 Indicator 수를 확인한다.
		int32 IndicatorCount = 0;

		for (TActorIterator<AAimIndicator> It(World); It; ++It)
		{
			++IndicatorCount;
		}

		TestEqual(TEXT("고유 요청 식별자 100개"), RequestIds.Num(), RepeatCount);

		TestEqual(TEXT("정상 갱신 100회"), SuccessfulUpdates, RepeatCount);

		TestEqual(TEXT("정상 종료 100회"), SuccessfulEnds, RepeatCount);

		TestEqual(TEXT("Indicator Actor 1개 유지"), IndicatorCount, 1);

		// 이후 포트폴리오 검증 자료에서 활용할 수 있도록
		// 반복 사용 결과를 로그에 기록한다.
		AddInfo(FString::Printf(
			TEXT("[AimIndicator Reuse] Requests=%d | UniqueIds=%d | Updates=%d | Ends=%d | Actors=%d"),
			RepeatCount, RequestIds.Num(), SuccessfulUpdates, SuccessfulEnds, IndicatorCount));

		return !HasAnyErrors();
	}

	// 정의되지 않은 테스트 조건이 성공으로 처리되는 것을 방지한다.
	AddError(FString::Printf(TEXT("알 수 없는 Indicator 테스트 조건: %s"), *Parameters));

	return false;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR