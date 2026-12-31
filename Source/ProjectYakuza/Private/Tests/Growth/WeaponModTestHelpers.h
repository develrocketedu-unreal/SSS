#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Growth/WeaponModTypes.h"
#include "Combat/Projectile/ProjectileTypes.h"

namespace WeaponModTest
{
	bool VerifyValidation(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponModRow& Row, EDataValidationResult ExpectedResult, uint32 ExpectedErrors);
	bool VerifyMods(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Actual, const FWeaponMods& Expected, float Tolerance = 0.0001f);
	bool VerifyCombineFailure(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Original, const FWeaponMods& Incoming);
	FProjectileSpawnParams MakeProjectileParams();
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
