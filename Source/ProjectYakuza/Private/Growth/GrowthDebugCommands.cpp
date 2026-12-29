#include "Growth/GrowthComponent.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/OutputDevice.h"

// 성장 및 증강 시스템 검증을 위한 개발용 콘솔 명령어
// 실제 게임의 성장 처리와 증강 적용 로직을 재사용한다.
struct FGrowthDebugCommands
{
	// 현재 실행 중인 게임에서 로컬 플레이어의 성장 컴포넌트를 조회한다.
	// 여러 PIE 월드가 존재할 수 있으므로 명령어를 실행한 월드를 사용한다.
	static UGrowthComponent* FindGrowth(UWorld* World,FOutputDevice& Out)
	{
		// 에디터 편집 월드에서는 게임 데이터를 변경하지 않는다.
		if (!IsValid(World) || !World->IsGameWorld())
		{
			Out.Log(TEXT("[GrowthDebug] Game world not found."));
			return nullptr;
		}

		// 현재 디버그 명령어는 싱글 플레이 환경에서만 허용한다.
		if (World->GetNetMode() != NM_Standalone)
		{
			Out.Log(TEXT("[GrowthDebug] Standalone mode only."));
			return nullptr;
		}

		// 첫 번째 로컬 플레이어 컨트롤러를 조회한다.
		APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);

		if (!IsValid(PC) || !PC->IsLocalController())
		{
			Out.Log(TEXT("[GrowthDebug] Player controller not found."));
			return nullptr;
		}

		// 현재 플레이어가 조종하는 캐릭터를 조회한다.
		APawn* Pawn = PC->GetPawn();

		if (!IsValid(Pawn) || !Pawn->HasAuthority())
		{
			Out.Log(TEXT("[GrowthDebug] Valid player pawn not found."));
			return nullptr;
		}

		// 성장 컴포넌트가 중복 등록된 경우 잘못된 컴포넌트를
		// 변경하지 않도록 정확히 하나만 존재하는지 검사한다.
		TArray<UGrowthComponent*> Components;
		Pawn->GetComponents<UGrowthComponent>(Components);

		if (Components.Num() != 1 || !IsValid(Components[0]))
		{
			Out.Logf(TEXT("[GrowthDebug] Expected one GrowthComponent. Found=%d"),Components.Num());

			return nullptr;
		}

		return Components[0];
	}

	// 기존 레벨업 선택권 또는 선택 중인 증강을 보호한다.
	static bool CanModifyGrowth(const UGrowthComponent* Growth,FOutputDevice& Out)
	{
		// 일시정지 및 증강 선택 연출 도중에는 상태를 변경하지 않는다.
		if (UGameplayStatics::IsGamePaused(Growth->GetWorld()))
		{
			Out.Log(TEXT("[GrowthDebug] Game is paused."));
			return false;
		}

		// 실제 증강 선택 처리 중 재진입을 차단한다.
		if (Growth->bSelectingAugment)
		{
			Out.Log(TEXT("[GrowthDebug] Selection is in progress."));
			return false;
		}

		// 실제 레벨업으로 획득한 선택권과 후보를 덮어쓰지 않는다.
		if (Growth->PendingChoices > 0 || !Growth->CurrentOffers.IsEmpty())
		{
			Out.Log(TEXT("[GrowthDebug] Resolve existing offers first."));
			return false;
		}

		return true;
	}

	// 콘솔에서 전달받은 문자열을 양의 정수로 변환한다.
	// 음수, 문자, 소수점 및 int32 범위 초과 입력을 거부한다.
	static bool TryParsePositiveInt(const FString& Input,int32& OutValue)
	{
		if (Input.IsEmpty())
		{
			return false;
		}

		// int32 범위를 초과하는 입력을 검사하기 위해
		// 계산 과정에서는 int64를 사용한다.
		int64 Value = 0;

		for (const TCHAR Character : Input)
		{
			if (Character < '0' || Character > '9')
			{
				return false;
			}

			Value = Value * 10 + (Character - '0');

			if (Value > MAX_int32)
			{
				return false;
			}
		}

		if (Value <= 0)
		{
			return false;
		}

		OutValue = static_cast<int32>(Value);
		return true;
	}

	// 실제 경험치 지급 경로를 통해 레벨업과 증강 선택창을 검증한다.
	static void AddXP(const TArray<FString>& Args,UWorld* World,FOutputDevice& Out)
	{
		int32 Amount = 0;

		// 지나치게 큰 경험치 지급으로 인한 반복 처리를 제한한다.
		if (Args.Num() != 1 || !TryParsePositiveInt(Args[0], Amount) || Amount > 100000)
		{
			Out.Log(TEXT("[GrowthDebug] Usage: Yakuza.Growth.AddXP <1-100000>"));

			return;
		}

		UGrowthComponent* Growth = FindGrowth(World, Out);

		if (!Growth || !CanModifyGrowth(Growth, Out))
		{
			return;
		}

		// 기존 경험치 처리와 레벨업 델리게이트를 재사용한다.
		if (!Growth->TryAddXP(Amount))
		{
			Out.Log(TEXT("[GrowthDebug] Failed to add XP."));
			return;
		}

		// 경험치 지급 이후 실제 성장 상태를 출력한다.
		Out.Logf(TEXT("[GrowthDebug] AddedXP=%d | Level=%d | XP=%d/%d | Choices=%d"),
			Amount,Growth->GetLevel(),Growth->GetXP(),Growth->GetRequiredXP(),Growth->GetPendingChoices());
	}

	// 현재 보유한 증강을 기반으로 계산된 최종 무기 개조 수치를 출력한다.
	static void Weapon(const TArray<FString>& Args,UWorld* World,FOutputDevice& Out)
	{
		if (!Args.IsEmpty())
		{
			Out.Log(TEXT("[GrowthDebug] Usage: Yakuza.Growth.Weapon"));
			return;
		}

		UGrowthComponent* Growth = FindGrowth(World, Out);

		if (!Growth)
		{
			return;
		}

		// 기존에 계산 및 캐싱된 무기 개조 결과를 조회한다.
		const FWeaponMods Mods = Growth->GetWeaponMods();

		Out.Log(TEXT("========== Growth Weapon Mods =========="));

		Out.Logf(TEXT("ExtraProjectiles = %d"),Mods.ExtraProjectiles);

		Out.Logf(TEXT("SpreadAngle      = %.2f"),Mods.SpreadAngle);

		Out.Logf(TEXT("DamageMultiplier = %.3f"),Mods.DamageMultiplier);

		// 중앙 탄환과 추가 탄환의 피해 배율을 구분하여 확인한다.
		Out.Logf(TEXT("ExtraDamageMultiplier = %.3f"),Mods.ExtraDamageMultiplier);

		Out.Logf(TEXT("SpeedMultiplier  = %.3f"),Mods.SpeedMultiplier);

		Out.Logf(TEXT("RangeMultiplier  = %.3f"),Mods.RangeMultiplier);

		Out.Logf(TEXT("RadiusMultiplier = %.3f"),Mods.RadiusMultiplier);

		Out.Logf(TEXT("PierceCount      = %d"),Mods.PierceCount);

		Out.Log(TEXT("========================================"));
	}

	// 지정한 일반 패시브 증강을 첫 번째 후보로 구성한다.
	// 호출 전에 실제 선택권과 기존 후보가 없는지 확인해야 한다.
	static bool PrepareOffer(UGrowthComponent* Growth,FName AugmentId,FOutputDevice& Out)
	{
		if (!CanModifyGrowth(Growth, Out))
		{
			return false;
		}

		// 현재 성장 컴포넌트에 연결된 실제 증강 테이블을 사용한다.
		if (!IsValid(Growth->AugmentTable))
		{
			Out.Log(TEXT("[GrowthDebug] AugmentTable not found."));
			return false;
		}

		const FAugmentRow* Row = Growth->AugmentTable->FindRow<FAugmentRow>
			(AugmentId,TEXT("GrowthDebug"),false);

		// 현재 단계에서는 일반 패시브 증강만 지원한다.
		// 히든 진화, 대체 보상, 최대 강화 증강은 제외한다.
		if (!Row || Row->Kind != EAugmentKind::Passive || !Growth->CanOfferAugment(AugmentId, *Row))
		{
			Out.Logf(TEXT("[GrowthDebug] Invalid or unavailable augment: %s"),*AugmentId.ToString());

			return false;
		}

		TArray<FName> Offers;

		// 개발용 후보 추첨으로 실제 게임의 난수 진행 상태가
		// 변경되지 않도록 현재 스트림을 보관한다.
		const FRandomStream SavedRandom = Growth->AugmentRandom;

		// 기존 일반 후보 및 대체 보상 추첨 알고리즘을 사용한다.
		const bool bRolled = Growth->TryRollAugments(Offers);

		// 추첨 성공 여부와 관계없이 기존 난수 상태를 복구한다.
		Growth->AugmentRandom = SavedRandom;

		if (!bRolled ||
			Offers.Num() != UGrowthComponent::OfferCount)
		{
			Out.Log(TEXT("[GrowthDebug] Failed to build offers."));
			return false;
		}

		// 지정 증강이 이미 추첨되었다면 중복을 제거한다.
		Offers.Remove(AugmentId);

		// 첫 번째 카드에 지정 증강을 배치하고 후보 수를 유지한다.
		Offers.Insert(AugmentId, 0);
		Offers.SetNum(UGrowthComponent::OfferCount);

		// 기존 증강 선택 유효성 검사를 통과할 수 있도록
		// 개발용 선택권과 실제 후보 목록을 구성한다.
		Growth->CurrentOffers = MoveTemp(Offers);
		Growth->PendingChoices = 1;

		// UI에 표시할 카드 데이터가 모두 정상인지 확인한다.
		for (const FName OfferId : Growth->CurrentOffers)
		{
			FAugmentCardData CardData;

			if (!Growth->TryGetCardData(OfferId, CardData))
			{
				// 실패한 개발용 선택권은 남기지 않는다.
				Growth->CurrentOffers.Reset();
				Growth->PendingChoices = 0;

				Out.Logf(TEXT("[GrowthDebug] Invalid card data: %s"),*OfferId.ToString());

				return false;
			}
		}

		return true;
	}

	// 지정 증강을 포함한 실제 증강 선택창을 표시한다.
	static void Offer(const TArray<FString>& Args,UWorld* World,FOutputDevice& Out)
	{
		if (Args.Num() != 1)
		{
			Out.Log(TEXT("[GrowthDebug] Usage: Yakuza.Growth.Offer <AugmentId>"));

			return;
		}

		UGrowthComponent* Growth = FindGrowth(World, Out);

		if (!Growth)
		{
			return;
		}

		// 선택권 변경 이벤트 수신자가 있는지 확인한다.
		if (!Growth->OnChoicesChanged.IsBound())
		{
			Out.Log(TEXT("[GrowthDebug] No choice event listener."));
			return;
		}

		const FName AugmentId(*Args[0]);

		if (!PrepareOffer(Growth, AugmentId, Out))
		{
			return;
		}

		// 기존 선택창의 후보 조회 및 표시 흐름을 재사용한다.
		Growth->OnChoicesChanged.Broadcast(Growth->PendingChoices);

		Out.Logf(TEXT("[GrowthDebug] Offer=%s | CurrentRank=%d"),*AugmentId.ToString(),Growth->GetAugmentRank(AugmentId));
	}

	// 선택창을 표시하지 않고 지정 증강을 목표 단계까지 강화한다.
	static void Give(const TArray<FString>& Args,UWorld* World,FOutputDevice& Out)
	{
		int32 TargetRank = 0;

		if (Args.Num() != 2 || !TryParsePositiveInt(Args[1], TargetRank))
		{
			Out.Log(TEXT("[GrowthDebug] Usage: Yakuza.Growth.Give <AugmentId> <TargetRank>"));

			return;
		}

		UGrowthComponent* Growth = FindGrowth(World, Out);

		if (!Growth || !CanModifyGrowth(Growth, Out))
		{
			return;
		}

		if (!IsValid(Growth->AugmentTable))
		{
			Out.Log(TEXT("[GrowthDebug] AugmentTable not found."));
			return;
		}

		const FName AugmentId(*Args[0]);

		const FAugmentRow* Row = Growth->AugmentTable->FindRow<FAugmentRow>
			(AugmentId,TEXT("GrowthDebugGive"),false);

		// 적용을 시작하기 전에 목표 강화 단계의 유효성을 검사한다.
		if (!Row || Row->Kind != EAugmentKind::Passive || TargetRank > Row->MaxRank)
		{
			Out.Log(TEXT("[GrowthDebug] Invalid augment or target rank."));

			return;
		}

		const int32 CurrentRank = Growth->GetAugmentRank(AugmentId);

		// 이미 목표 단계에 도달했거나 더 높은 단계라면 변경하지 않는다.
		if (CurrentRank >= TargetRank)
		{
			Out.Logf(TEXT("[GrowthDebug] Already owned. Rank=%d"),CurrentRank);

			return;
		}

		// 실제 증강 선택 경로를 단계별로 실행한다.
		// GAS 적용과 무기 개조 캐시 재계산을 기존 코드에 맡긴다.
		for (int32 Rank = CurrentRank; Rank < TargetRank; ++Rank)
		{
			if (!PrepareOffer(Growth, AugmentId, Out))
			{
				Out.Logf(TEXT("[GrowthDebug] Stopped at Rank=%d"),Growth->GetAugmentRank(AugmentId));

				return;
			}

			// 선택창 표시 이벤트 없이 기존 선택 함수를 직접 호출한다.
			if (!Growth->TrySelectAugment(AugmentId))
			{
				// 적용에 실패한 개발용 후보와 선택권을 정리한다.
				Growth->CurrentOffers.Reset();
				Growth->PendingChoices = 0;

				Out.Logf(TEXT("[GrowthDebug] Apply failed. CurrentRank=%d"),Growth->GetAugmentRank(AugmentId));

				return;
			}
		}

		Out.Logf(TEXT("[GrowthDebug] Given=%s | Rank=%d -> %d"),*AugmentId.ToString(),CurrentRank,
			Growth->GetAugmentRank(AugmentId));
	}
};

namespace
{
	// 명령어를 실행한 월드와 입력 인자, 출력 장치를 함께 전달받는다.
	using FGrowthCommandDelegate = FConsoleCommandWithWorldArgsAndOutputDeviceDelegate;

	// 경험치 지급 및 레벨업 검증
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdGrowthAddXP(TEXT("Yakuza.Growth.AddXP"),
		TEXT("Add XP to the local player. Usage: Yakuza.Growth.AddXP 100"),
		FGrowthCommandDelegate::CreateStatic(&FGrowthDebugCommands::AddXP),ECVF_Cheat);

	// 지정 증강을 포함한 선택창 표시
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdGrowthOffer(TEXT("Yakuza.Growth.Offer"),
		TEXT("Show an augment offer. Usage: Yakuza.Growth.Offer ParallelBarrels"),
		FGrowthCommandDelegate::CreateStatic(&FGrowthDebugCommands::Offer),ECVF_Cheat);

	// 지정 증강을 목표 강화 단계까지 즉시 지급
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdGrowthGive(TEXT("Yakuza.Growth.Give"),
		TEXT("Grant an augment. Usage: Yakuza.Growth.Give ParallelBarrels 3"),
		FGrowthCommandDelegate::CreateStatic(&FGrowthDebugCommands::Give),ECVF_Cheat);

	// 최종 무기 개조 수치 조회
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdGrowthWeapon(TEXT("Yakuza.Growth.Weapon"),
		TEXT("Print current weapon modifications."),FGrowthCommandDelegate::CreateStatic(&FGrowthDebugCommands::Weapon),
		ECVF_Cheat);
}

#endif