#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/GrowthTestHelpers.h"

#include "Combat/Targeting/AimIndicator.h"
#include "Combat/Targeting/SkillAim.h"

#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"

#include "Engine/World.h"
#include "Materials/Material.h"

/**
 * 조준 표시 Actor와 실제 DecalComponent의 통합 검증.
 *
 * 기존 테스트 월드와 SkillAim 계산을 재사용하여
 * 컴포넌트 생성, 배치, 표시 및 재사용을 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAimIndicatorDecalTest, "ProjectYakuza.Growth.AimIndicatorDecal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAimIndicatorDecalTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TCHAR* Cases[] =
	{
		TEXT("ComponentCreation"),
		TEXT("InitialHidden"),
		TEXT("EffectTransform"),
		TEXT("RangeTransform"),
		TEXT("BasicAttack"),
		TEXT("Invalidate"),
		TEXT("Reset"),
		TEXT("Reuse"),
		TEXT("MissingMaterial"),
		TEXT("RequestReplacement")
	};

	// 각 컴포넌트 동작을 독립적인 테스트로 등록한다.
	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FAimIndicatorDecalTest::RunTest(const FString& Parameters)
{
	// 기존 성장 시스템 자동화 테스트 월드를 재사용한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("테스트 월드 생성"), World))
	{
		return false;
	}

	// 테스트 실패 및 조기 반환 시에도 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	// 실제 게임에서 사용하는 Indicator Actor를 생성한다.
	AAimIndicator* Indicator = World->SpawnActor<AAimIndicator>();

	if (!TestNotNull(TEXT("Indicator 생성"), Indicator))
	{
		return false;
	}

	// Indicator가 실제로 소유하는 DecalComponent를 조회한다.
	TArray<UDecalComponent*> Decals;

	Indicator->GetComponents<UDecalComponent>(Decals);

	if (!TestEqual(TEXT("DecalComponent 생성 개수"), Decals.Num(), 2))
	{
		return false;
	}

	UDecalComponent* EffectDecal = nullptr;
	UDecalComponent* RangeDecal = nullptr;

	// 컴포넌트 배열 순서는 보장되지 않으므로
	// 생성자에서 지정한 기본 서브오브젝트 이름으로 구분한다.
	for (UDecalComponent* Decal : Decals)
	{
		if (!IsValid(Decal))
		{
			continue;
		}

		if (Decal->GetFName() == FName(TEXT("EffectDecal")))
		{
			EffectDecal = Decal;
		}
		else if (Decal->GetFName() == FName(TEXT("RangeDecal")))
		{
			RangeDecal = Decal;
		}
	}

	if (!TestNotNull(TEXT("EffectDecal 조회"), EffectDecal) || !TestNotNull(TEXT("RangeDecal 조회"), RangeDecal))
	{
		return false;
	}

	// 위치 및 회전 비교 허용 오차.
	constexpr double Tolerance = 1.0e-4;

	// 월드 원점에 의존하는 잘못된 계산을 검출한다.
	const FVector Caster(100.0, 200.0, 50.0);
	const FVector Cursor(900.0, 200.0, 50.0);

	// 시전자 중심 부채꼴 스킬.
	FSkillAimValues ConeValues{};

	ConeValues.Shape = ESkillAimShape::Cone;
	ConeValues.Origin = ESkillAimOrigin::Caster;
	ConeValues.Range = 1000.0f;
	ConeValues.Angle = 60.0f;

	// 커서 지정형 범위 스킬.
	FSkillAimValues CursorValues{};

	CursorValues.Shape = ESkillAimShape::Circle;
	CursorValues.Origin = ESkillAimOrigin::Cursor;
	CursorValues.Range = 1000.0f;
	CursorValues.Radius = 250.0f;
	CursorValues.bClampToRange = true;

	// 향후 A키 수동 공격에서 사용하는 원형 사거리.
	FSkillAimValues AttackValues{};

	AttackValues.Shape = ESkillAimShape::Circle;
	AttackValues.Origin = ESkillAimOrigin::Caster;
	AttackValues.Radius = 1500.0f;

	// 기존 SkillAim을 통해 실제 조준 결과를 계산하고
	// Indicator의 정상적인 표시 요청 경로를 실행한다.
	const auto StartAim = [&](
		EAimPurpose Purpose,
		const FSkillAimValues& Values,
		const FVector& Target,
		FGuid& OutRequestId)
	{
		FSkillAimResult Result{};

		if (!TestTrue(
			TEXT("실제 조준 결과 계산"),
			SkillAim::TryResolveAim(
				Values, Caster, Target, Result)))
		{
			return false;
		}

		const FGuid RequestId =
			Indicator->BeginAim(Purpose, Values);

		if (!TestTrue(
			TEXT("조준 표시 요청 시작"),
			RequestId.IsValid()))
		{
			return false;
		}

		if (!TestTrue(
			TEXT("조준 표시 결과 갱신"),
			Indicator->UpdateAim(RequestId, Result)))
		{
			return false;
		}

		OutRequestId = RequestId;

		return true;
	};

	// Actor 숨김과 컴포넌트 자체의 표시 설정을 구분한다.
	const auto VerifyVisibility = [&](bool bActorHidden, bool bEffectVisible, bool bRangeVisible)
	{
		TestEqual(TEXT("Indicator Actor 숨김 상태"), Indicator->IsHidden(), bActorHidden);

		TestEqual(TEXT("EffectDecal 표시 설정"), EffectDecal->GetVisibleFlag(), bEffectVisible);

		TestEqual(TEXT("RangeDecal 표시 설정"), RangeDecal->GetVisibleFlag(), bRangeVisible);
	};

	FGuid RequestId;

	// 1. 기본 서브오브젝트 생성과 부착 구조 검증.
	if (Parameters == TEXT("ComponentCreation"))
	{
		USceneComponent* Root = Indicator->GetRootComponent();

		if (!TestNotNull(TEXT("SceneRoot 생성"), Root))
		{
			return false;
		}

		TestTrue(TEXT("서로 다른 DecalComponent 생성"), EffectDecal != RangeDecal);

		for (UDecalComponent* Decal : Decals)
		{
			TestTrue(TEXT("Indicator 소유 컴포넌트"), Decal->GetOwner() == Indicator);

			TestTrue(TEXT("공통 SceneRoot에 부착"), Decal->GetAttachParent() == Root);

			TestTrue(TEXT("컴포넌트 월드 등록"), Decal->IsRegistered());

			TestTrue(TEXT("이동 가능한 컴포넌트"), Decal->Mobility == EComponentMobility::Movable);

			TestTrue(TEXT("기본 DecalSize 단위 벡터"), Decal->DecalSize.Equals(FVector::OneVector, Tolerance));
		}

		TestFalse(TEXT("추가 Actor Tick 비활성화"), Indicator->PrimaryActorTick.bCanEverTick);

		return !HasAnyErrors();
	}

	// 2. 조준 요청이 없거나 최초 정상 결과가
	// 전달되지 않은 상태에서는 모든 범위를 숨긴다.
	if (Parameters == TEXT("InitialHidden"))
	{
		VerifyVisibility(true, false, false);

		TestFalse(TEXT("초기 표시 요청 없음"), Indicator->HasActiveAim());

		RequestId = Indicator->BeginAim(EAimPurpose::Skill, ConeValues);

		TestTrue(TEXT("표시 요청 시작 성공"), RequestId.IsValid());

		// 아직 UpdateAim이 호출되지 않았으므로 숨김 상태 유지.
		VerifyVisibility(true, false, false);

		TestFalse(TEXT("최초 결과 전달 전 표시 데이터 없음"), Indicator->HasValidAim());

		return !HasAnyErrors();
	}

	// 9. 표시 머티리얼이 없어도 실제 조준 데이터와
	// Decal 배치 계산은 정상적으로 유지되어야 한다.
	if (Parameters == TEXT("MissingMaterial"))
	{
		// 향후 기본 머티리얼이 추가되더라도
		// 이 테스트에서는 누락 상황을 명시적으로 재현한다.
		EffectDecal->SetDecalMaterial(nullptr);
		RangeDecal->SetDecalMaterial(nullptr);

		if (!StartAim(EAimPurpose::Skill, CursorValues, Cursor, RequestId))
		{
			return false;
		}

		TestTrue(TEXT("머티리얼 없이 조준 요청 유지"), Indicator->HasActiveAim());

		TestTrue(TEXT("머티리얼 없이 조준 결과 유지"), Indicator->HasValidAim());

		// Actor의 논리적 조준 상태는 활성화하되
		// 실제 DecalComponent는 숨겨야 한다.
		VerifyVisibility(false, false, false);

		TestTrue(TEXT("머티리얼 없이도 효과 위치 계산"), EffectDecal->GetComponentLocation().Equals(Cursor, Tolerance));

		TestTrue(TEXT("머티리얼 없이도 사거리 위치 계산"), RangeDecal->GetComponentLocation().Equals(Caster, Tolerance));

		return !HasAnyErrors();
	}

	// 실제 게임 머티리얼 에셋에 의존하지 않도록
	// UE에서 제공하는 기본 Deferred Decal 머티리얼을 사용한다.
	UMaterial* TestMaterial = UMaterial::GetDefaultMaterial(MD_DeferredDecal);

	if (!TestNotNull(TEXT("엔진 기본 Decal 머티리얼 조회"), TestMaterial))
	{
		return false;
	}

	// 테스트 월드에 생성된 컴포넌트에만 적용한다.
	EffectDecal->SetDecalMaterial(TestMaterial);
	RangeDecal->SetDecalMaterial(TestMaterial);

	// 3. 실제 부채꼴 Decal의 최종 위치, 회전 및 크기 검증.
	if (Parameters == TEXT("EffectTransform"))
	{
		if (!StartAim(EAimPurpose::Skill, ConeValues, Cursor, RequestId))
		{
			return false;
		}

		VerifyVisibility(false, true, false);

		// Component Scale과 DecalSize가 모두 반영된
		// 엔진의 실제 투영 Transform을 조회한다.
		const FTransform Transform = EffectDecal->GetTransformIncludingDecalSize();

		TestTrue(TEXT("부채꼴 중심 위치"), Transform.GetLocation().Equals(FVector(600.0, 200.0, 50.0), Tolerance));

		TestTrue(TEXT("부채꼴 최종 투영 크기"), Transform.GetScale3D().Equals(FVector(100.0, 500.0, 500.0), Tolerance));

		TestTrue(TEXT("투영 방향은 지면 아래"), Transform.GetRotation().GetAxisX().Equals(FVector::DownVector, Tolerance));

		TestTrue(TEXT("부채꼴 전방 방향 일치"), Transform.GetRotation().GetAxisZ().Equals(FVector::ForwardVector, Tolerance));

		return !HasAnyErrors();
	}

	// 4. 커서 지정형 스킬의 효과와 최대 사거리 표시가
	// 서로 독립적인 Transform을 사용하는지 검증한다.
	if (Parameters == TEXT("RangeTransform"))
	{
		if (!StartAim(EAimPurpose::Skill, CursorValues, Cursor, RequestId))
		{
			return false;
		}

		VerifyVisibility(false, true, true);

		const FTransform EffectTransform = EffectDecal->GetTransformIncludingDecalSize();

		const FTransform RangeTransform = RangeDecal->GetTransformIncludingDecalSize();

		TestTrue(TEXT("실제 효과는 커서 위치"), EffectTransform.GetLocation().Equals(Cursor, Tolerance));

		TestTrue(TEXT("효과 반경 250 적용"), EffectTransform.GetScale3D().Equals(FVector(100.0, 250.0, 250.0), Tolerance));

		TestTrue(TEXT("최대 사거리는 시전자 중심"), RangeTransform.GetLocation().Equals(Caster, Tolerance));

		TestTrue(TEXT("최대 사거리 1000 적용"), RangeTransform.GetScale3D().Equals(FVector(100.0, 1000.0, 1000.0), Tolerance));

		return !HasAnyErrors();
	}

	// 5. 일반 공격은 시전자 중심 원형 범위만 표시한다.
	if (Parameters == TEXT("BasicAttack"))
	{
		if (!StartAim(EAimPurpose::BasicAttack, AttackValues, Caster, RequestId))
		{
			return false;
		}

		VerifyVisibility(false, true, false);

		TestTrue(TEXT("일반 공격 표시 목적 유지"), Indicator->GetAimPurpose() == EAimPurpose::BasicAttack);

		const FTransform Transform = EffectDecal->GetTransformIncludingDecalSize();

		TestTrue(TEXT("일반 공격 사거리 중심"), Transform.GetLocation().Equals(Caster, Tolerance));

		TestTrue(TEXT("일반 공격 반경 1500 적용"), Transform.GetScale3D().Equals(FVector(100.0, 1500.0, 1500.0), Tolerance));

		return !HasAnyErrors();
	}

	// 6. 기존 표시 요청을 유지하면서
	// 일시적인 좌표 무효화와 정상 복귀를 검증한다.
	if (Parameters == TEXT("Invalidate"))
	{
		if (!StartAim(EAimPurpose::Skill, CursorValues, Cursor, RequestId))
		{
			return false;
		}

		VerifyVisibility(false, true, true);

		TestTrue(TEXT("기존 조준 결과 무효화"), Indicator->InvalidateAim(RequestId));

		VerifyVisibility(true, false, false);

		TestTrue(TEXT("무효화 후 기존 요청 유지"), Indicator->IsCurrentRequest(RequestId));

		// 이전 위치와 다른 정상 커서 위치를 전달한다.
		const FVector NewCursor = Caster + FVector(0.0, 600.0, 0.0);

		FSkillAimResult NewResult{};

		if (!TestTrue(TEXT("복구용 조준 결과 계산"), SkillAim::TryResolveAim(CursorValues, Caster, NewCursor, NewResult)))
		{
			return false;
		}

		TestTrue(TEXT("동일한 요청으로 조준 복구"), Indicator->UpdateAim(RequestId, NewResult));

		VerifyVisibility(false, true, true);

		TestTrue(TEXT("복구된 효과 위치 갱신"), EffectDecal->GetComponentLocation().Equals(NewCursor, Tolerance));

		return !HasAnyErrors();
	}

	// 7. 조준 종료 시 기존 표시를 모두 숨기고
	// 컴포넌트 자체는 재사용할 수 있도록 유지한다.
	if (Parameters == TEXT("Reset"))
	{
		if (!StartAim(EAimPurpose::Skill, CursorValues, Cursor, RequestId))
		{
			return false;
		}

		VerifyVisibility(false, true, true);

		TestTrue(TEXT("정상 조준 종료"), Indicator->EndAim(RequestId));

		VerifyVisibility(true, false, false);

		TestFalse(TEXT("종료 후 활성 요청 없음"), Indicator->HasActiveAim());

		TestFalse(TEXT("종료 후 유효 결과 없음"), Indicator->HasValidAim());

		TestTrue(TEXT("종료 후 EffectDecal 유지"), IsValid(EffectDecal) && EffectDecal->IsRegistered());

		TestTrue(TEXT("종료 후 RangeDecal 유지"), IsValid(RangeDecal) && RangeDecal->IsRegistered());

		return !HasAnyErrors();
	}

	// 8. 반복 조준 과정에서 DecalComponent가
	// 새로 생성되거나 교체되는 것을 방지한다.
	if (Parameters == TEXT("Reuse"))
	{
		constexpr int32 RepeatCount = 100;

		// 최초 생성된 컴포넌트의 객체 식별 정보를 보관한다.
		TWeakObjectPtr<UDecalComponent> OriginalEffect = EffectDecal;

		TWeakObjectPtr<UDecalComponent> OriginalRange = RangeDecal;

		int32 Completed = 0;

		// 매 반복마다 배열을 새로 생성하지 않도록 재사용한다.
		TArray<UDecalComponent*> CurrentDecals;
		CurrentDecals.Reserve(2);

		for (int32 Index = 0; Index < RepeatCount; ++Index)
		{
			// 부채꼴과 커서 지정형 범위를 번갈아 사용한다.
			const bool bCursorSkill = Index % 2 == 0;

			const FSkillAimValues& Values = bCursorSkill ? CursorValues : ConeValues;

			if (!StartAim(EAimPurpose::Skill, Values, Cursor, RequestId))
			{
				return false;
			}

			CurrentDecals.Reset();

			Indicator->GetComponents<UDecalComponent>(CurrentDecals);

			// 개수뿐 아니라 최초 생성된 실제 객체인지도 확인한다.
			if (!OriginalEffect.IsValid()
				|| !OriginalRange.IsValid()
				|| CurrentDecals.Num() != 2
				|| !CurrentDecals.Contains(OriginalEffect.Get())
				|| !CurrentDecals.Contains(OriginalRange.Get()))
			{
				AddError(FString::Printf(TEXT("DecalComponent 재사용 실패. 반복=%d"), Index + 1));

				return false;
			}

			VerifyVisibility(false, true, bCursorSkill);

			if (!TestTrue(TEXT("반복 조준 종료"), Indicator->EndAim(RequestId)))
			{
				return false;
			}

			VerifyVisibility(true, false, false);

			++Completed;
		}

		TestEqual(TEXT("100회 반복 완료"), Completed, RepeatCount);

		AddInfo(FString::Printf(
			TEXT("[AimIndicator Decal Reuse] Requests=%d | Components=%d | SameEffect=%d | SameRange=%d"),
			Completed, CurrentDecals.Num(), OriginalEffect.Get() == EffectDecal ? 1 : 0,
			OriginalRange.Get() == RangeDecal ? 1 : 0));

		return !HasAnyErrors();
	}

	// 10. 커서 지정형 스킬에서 부채꼴 스킬로 교체할 때
	// 기존 최대 사거리 표시가 남지 않아야 한다.
	if (Parameters == TEXT("RequestReplacement"))
	{
		FGuid PreviousRequestId;

		if (!StartAim(EAimPurpose::Skill, CursorValues, Cursor, PreviousRequestId))
		{
			return false;
		}

		// 효과 범위와 최대 사거리 표시를 모두 활성화한다.
		VerifyVisibility(false, true, true);

		// 기존 요청을 별도로 종료하지 않고 신규 요청으로 교체한다.
		if (!StartAim(EAimPurpose::Skill, ConeValues, Cursor, RequestId))
		{
			return false;
		}

		TestTrue(TEXT("신규 요청 식별자 생성"), RequestId != PreviousRequestId);

		// 부채꼴은 효과 범위만 표시해야 한다.
		VerifyVisibility(false, true, false);

		TestFalse(TEXT("이전 요청의 지연 종료 차단"), Indicator->EndAim(PreviousRequestId));

		TestFalse(TEXT("이전 요청의 무효화 차단"), Indicator->InvalidateAim(PreviousRequestId));

		// 이전 요청의 종료 이벤트가 신규 표시를 제거하면 안 된다.
		VerifyVisibility(false, true, false);

		TestTrue(TEXT("신규 조준 요청 유지"), Indicator->IsCurrentRequest(RequestId));

		return !HasAnyErrors();
	}

	// 등록된 테스트 이름과 실행 분기의 불일치를 차단한다.
	AddError(FString::Printf(TEXT("지원하지 않는 Indicator Decal 테스트 조건: %s"), *Parameters));

	return false;
}

#endif