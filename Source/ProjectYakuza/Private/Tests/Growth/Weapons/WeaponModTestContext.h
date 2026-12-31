#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "UObject/StrongObjectPtr.h"
#include "Growth/WeaponModTypes.h"

/**
 * 무기 개조 증강의 재계산 및 캐싱 검증을 위한 공통 테스트 환경.
 *
 * 기존 패시브 테스트 환경의 World, Actor, ASC 및
 * GrowthComponent 생성 로직을 재사용한다.
 */
struct FWeaponModTestContext : public AugmentTest::FPassiveTestContext
{
	// 테스트 전용 무기 개조 테이블을 GC로부터 보호한다.
	TStrongObjectPtr<UDataTable> WeaponTable;

	// 각 테스트에서 공통으로 사용하는 증강 ID.
	const FName MultiId = FName(TEXT("TestMultiShot"));
	const FName PierceId = FName(TEXT("TestPiercing"));
	const FName NormalId = FName(TEXT("TestNormal"));
	const FName InvalidId = FName(TEXT("TestInvalidWeapon"));

	/**
	 * 기존 패시브 테스트 환경과 임시 데이터테이블을 생성한다.
	 */
	bool InitializeWeaponTest()
	{
		// 기존 테스트 World 및 GAS 구성 로직을 재사용한다.
		if (!AugmentTest::FPassiveTestContext::Initialize())
		{
			return false;
		}

		// 기존 무기 개조 유효성 검사에서 사용한 테이블을 재사용한다.
		WeaponTable.Reset(AugmentTest::MakeWeaponModTable());

		if (!WeaponTable.Get())
		{
			return false;
		}

		// 증강 정의를 저장할 테스트 전용 데이터테이블을 생성한다.
		Growth->AugmentTable = NewObject<UDataTable>(Growth);

		if (!IsValid(Growth->AugmentTable))
		{
			return false;
		}

		Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

		// 추가 탄환 2발을 제공하는 기존 무기 개조 행을 연결한다.
		AddWeaponAugment(MultiId, FName(TEXT("ParallelBarrels")));

		// 복수 증강 결합을 검증하기 위한 관통 증강을 추가한다.
		{
			FWeaponModRow Row;

			Row.PierceCount.Value = 2.0f;
			Row.DamageMultiplier.Value = 1.5f;

			WeaponTable->AddRow(FName(TEXT("Piercing")), Row);

			AddWeaponAugment(PierceId, FName(TEXT("Piercing")));
		}

		// 무기 개조가 없는 보유 증강을 구성한다.
		// 재계산 과정에서 제외되는지 확인하기 위한 데이터이다.
		{
			FAugmentRow Row = AugmentTest::MakeValidationRow();

			Growth->AugmentTable->AddRow(NormalId, Row);
		}

		// 기존 테스트 테이블에 정의된 음수 탄환 데이터를 연결한다.
		AddWeaponAugment(InvalidId, FName(TEXT("InvalidProjectiles")));

		return true;
	}

	/**
	 * 테스트용 패시브 증강과 무기 개조 행을 연결한다.
	 */
	void AddWeaponAugment(FName AugmentId, FName WeaponRowName)
	{
		FAugmentRow Row = AugmentTest::MakeValidationRow();

		Row.WeaponMod.DataTable = WeaponTable.Get();
		Row.WeaponMod.RowName = WeaponRowName;

		Growth->AugmentTable->AddRow(AugmentId, Row);
	}

	/**
	 * 실제 증강 선택에 필요한 선택권과 후보 3개를 준비한다.
	 */
	void PrepareSelection(FName SelectedId)
	{
		Growth->PendingChoices = 1;

		Growth->CurrentOffers = { SelectedId, FName(TEXT("TestOtherB")), FName(TEXT("TestOtherC")) };
	}

	/**
	 * 실제 재계산 함수를 호출한다.
	 */
	bool Build(const TMap<FName, int32>& Ranks, FWeaponMods& OutMods) const
	{
		return Growth->TryBuildWeaponMods(Ranks, OutMods);
	}

	/**
	 * 현재 선택 후보를 반환한다.
	 * 선택 실패 시 후보가 유지되는지 검증할 때 사용한다.
	 */
	const TArray<FName>& GetOffers() const
	{
		return Growth->CurrentOffers;
	}

	/**
	 * 테스트 대상 증강의 정의를 조회한다.
	 * 테스트 전용 데이터테이블에서만 사용한다.
	 */
	FAugmentRow* FindAugment(FName AugmentId) const
	{
		return Growth->AugmentTable->FindRow<FAugmentRow>(AugmentId, TEXT("FWeaponModTestContext::FindAugment"), false);
	}

	/**
	 * 지정한 성장 컴포넌트에 테스트용 무기 개조 수치를 설정한다.
	 * 실제 증강 추첨과 강화 과정을 생략하고
	 * 기본 공격의 무기 개조 연동만 독립적으로 검증한다.
	 */
	static void SetCachedMods(UGrowthComponent& TargetGrowth, const FWeaponMods& Mods)
	{
		TargetGrowth.CachedWeaponMods = Mods;
	}

	/**
	 * 기존 테스트 환경의 성장 컴포넌트에
	 * 테스트용 무기 개조 수치를 설정한다.
	 */
	void SetWeaponModsForTest(const FWeaponMods& Mods)
	{
		SetCachedMods(*Growth, Mods);
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
