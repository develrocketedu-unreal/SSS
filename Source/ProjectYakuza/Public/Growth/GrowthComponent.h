// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Growth/AugmentTypes.h"
#include "Growth/WeaponModTypes.h"
#include "Growth/UI/AugmentCardData.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayAbilitySpecHandle.h"
#include "GrowthComponent.generated.h"

class UDataTable;
class UCurveTable;
class UAbilitySystemComponent;
class UGA_ActiveSkill;

// 경험치 획득 후 현재 경험치와 다음 레벨 요구 경험치를 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnXPChanged, int32, CurrentXP, int32, RequiredXP);

// 다중 레벨업을 포함하여 이전 레벨과 최종 레벨을 한 번만 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLevelUp, int32, OldLevel, int32, NewLevel);

// 사용 가능한 증강 선택권 수가 변경되었음을 알린다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChoicesChanged, int32, PendingChoices);

// 무기 개조 증강이 적용되어 최종 개조 캐시가 갱신되었음을 알린다.
// 실제 수치는 이벤트 수신자가 기존 GetWeaponMods()로 조회한다.
DECLARE_MULTICAST_DELEGATE(FOnWeaponModsChanged);

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PROJECTYAKUZA_API UGrowthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UGrowthComponent();

	UFUNCTION(BlueprintCallable, Category = "Growth")
	void AddXP(int32 Amount);

	//경험치 획득을 시도하고 실제 지급 성공 여부 반환, 경험치 오브 등 지급 결과가 필요한 시스템에서 사용
	UFUNCTION(BlueprintCallable, Category = "Growth")
	bool TryAddXP(int32 Amount);

	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetRequiredXP() const;

	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetLevel() const { return Level; }

	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetXP() const { return XP; }

	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetPendingChoices() const { return PendingChoices; }

	/**
	 * 이번 게임에서 대체 보상으로 획득한 재화를 반환한다.
	 * 결과 정산 시스템은 캐릭터가 제거되기 전에 이 값을 조회한다.
	 *
	 * @return 현재 누적된 대체 보상 재화
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Reward")
	int64 GetRewardCurrency() const
	{
		return RewardCurrency;
	}

	/**
	 * 지정된 레벨의 등급별 가중치를 기반으로 증강 등급을 추첨한다.
	 *
	 * @param InLevel 추첨 기준 레벨
	 * @param OutGrade 추첨에 성공한 증강 등급
	 * @return 정상적으로 등급을 추첨했으면 true
	 */
	UFUNCTION(BlueprintCallable, Category = "Growth|Augment")
	bool TryRollGrade(int32 InLevel, EAugmentGrade& OutGrade);

	/**
	* 현재 선택 가능한 증강 후보를 요청한다.
	*
	* 기존 후보가 존재하면 동일한 후보를 반환한다.
	* 후보가 없는 경우에만 새로 추첨한다.
	*
	* @param OutOffers 플레이어에게 제시할 증강 ID 목록
	* @return 유효한 후보 3개를 확보하면 true
	*/
	UFUNCTION(BlueprintCallable, Category = "Growth|Augment")
	bool TryGetOffers(TArray<FName>& OutOffers);

	/**
	* 지정된 증강을 현재 선택할 수 있는지 검사한다.
	*
	* 선택권 보유 여부, 현재 후보 포함 여부,
	* 데이터 유효성 및 최대 강화 단계를 확인한다.
	*
	* @param AugmentId 선택하려는 증강의 RowName
	* @return 선택 가능한 증강이면 true
	*/
	UFUNCTION(BlueprintPure, Category = "Growth|Augment")
	bool CanSelectAugment(FName AugmentId) const;

	/**
	* 현재 제시된 증강 중 하나를 선택한다.
	*
	* 효과 적용이 성공한 경우에만 강화 단계를 갱신하고
	* 증강 선택권을 1회 소모한다.
	*
	* @param AugmentId 선택한 증강의 RowName
	* @return 증강 선택 및 효과 적용 성공 여부
	*/
	UFUNCTION(BlueprintCallable, Category = "Growth|Augment")
	bool TrySelectAugment(FName AugmentId);

	/**
	 * 현재 보유한 증강의 강화 단계를 반환한다.
	 *
	 * @param AugmentId DT_Augment의 RowName
	 * @return 현재 강화 단계. 미보유 상태라면 0을 반환한다.
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Augment")
	int32 GetAugmentRank(FName AugmentId) const;

	/**
	 * 지정한 액티브 슬롯에 장착된 증강 ID를 반환한다.
	 *
	 * @param SlotIndex 조회할 슬롯 인덱스
	 * @return 장착된 증강 ID. 빈 슬롯 또는 유효하지 않은 인덱스는 NAME_None
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Active")
	FName GetActiveSlot(int32 SlotIndex) const;

	/**
	 * 지정한 액티브 증강이 장착된 슬롯을 찾는다.
	 *
	 * @param AugmentId 조회할 증강 ID
	 * @return 장착된 슬롯 인덱스. 미장착 상태는 INDEX_NONE
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Active")
	int32 FindActiveSlot(FName AugmentId) const;

	/**
	 * 신규 액티브 스킬을 장착할 빈 슬롯이 있는지 확인한다.
	 *
	 * @return 빈 슬롯이 하나 이상 존재하면 true
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Active")
	bool HasEmptyActiveSlot() const;

	/**
	 * 지정한 슬롯에 장착된 액티브 스킬의 발동을 요청한다.
	 *
	 * 슬롯에 저장된 증강 ID를 통해 기존에 지급한
	 * GameplayAbility 핸들을 조회하고 발동한다.
	 *
	 * @param SlotIndex 액티브 슬롯 인덱스 (0: Q, 1: W, 2: E, 3: R)
	 * @return GameplayAbility 발동 요청 성공 여부
	 */
	UFUNCTION(BlueprintCallable, Category = "Growth|Active")
	bool TryActivateActiveSlot(int32 SlotIndex);

	/**
	 * 액티브 스킬 슬롯 입력을 처리한다.
	 *
	 * 조준 중인 스킬이 없으면 기존 슬롯 발동을 요청한다.
	 * 동일 슬롯을 다시 입력하면 현재 조준을 취소한다.
	 * 다른 슬롯의 입력은 현재 조준을 유지한다.
	 */
	void HandleActiveSkillInput(int32 SlotIndex);

	/**
	 * 현재 조준 중인 액티브 스킬의 확정을 요청한다.
	 *
	 * 실제 커서 위치 검증 및 비용 처리는
	 * 기존 GameplayAbility와 AbilityTask에 위임한다.
	 */
	void ConfirmActiveSkillAim();

	/**
	 * 현재 조준 중인 액티브 스킬을 취소한다.
	 *
	 * 동일 슬롯 재입력 및 향후 UI 전환 등의
	 * 외부 취소 처리에서 재사용한다.
	 */
	void CancelActiveSkillAim();

	/**
	 * 현재 보유 중인 무기 개조 증강의 최종 계산 결과를 반환한다.
	 *
	 * 데이터테이블 조회 및 강화 단계별 재계산을 수행하지 않고
	 * 증강 변경 시 갱신된 캐시를 반환한다.
	 *
	 * @return 현재 적용 중인 무기 개조 수치
	 */
	UFUNCTION(BlueprintPure, Category = "Growth|Weapon")
	FWeaponMods GetWeaponMods() const
	{
		return CachedWeaponMods;
	}

	/**
	 * 현재 선택 후보의 카드 표시 데이터를 생성한다.
	 *
	 * 증강의 정적 정보와 현재 보유 단계, 다음 단계의 효과 수치를 조회한다.
	 * 후보 목록, 선택권 및 보유 상태는 변경하지 않는다.
	 *
	 * @param AugmentId 현재 선택 후보의 데이터테이블 RowName
	 * @param OutCardData 생성된 카드 표시 데이터
	 * @return 카드 정보를 정상적으로 생성했으면 true
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Growth|Augment")
	bool TryGetCardData(FName AugmentId, FAugmentCardData& OutCardData) const;

	/**
	 * 현재 레벨과 보유 증강을 기준으로
	 * 중복되지 않는 증강 후보 3개를 추첨한다.
	*
	* @param OutAugments 추첨된 증강의 RowName 목록
	* @return 후보 3개를 모두 확보하면 true
	*/
	UFUNCTION(BlueprintCallable, Category = "Growth|Augment")
	bool TryRollAugments(TArray<FName>& OutAugments);

	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnXPChanged OnXPChanged;

	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnLevelUp OnLevelUp;

	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnChoicesChanged OnChoicesChanged;

	// 무기 개조 캐시 변경 시 기본 공격 등의 전투 시스템에 전달한다.
	FOnWeaponModsChanged OnWeaponModsChanged;

private:
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST

	// 개발용 콘솔 명령어에서 기존 증강 후보 및 선택 처리에 접근한다.
	// Shipping 및 Test 빌드에서는 디버그 접근 권한을 제거한다.
	friend struct FGrowthDebugCommands;

#endif

#if WITH_DEV_AUTOMATION_TESTS
	// 증강 추첨 무결성 테스트.
	// 실제 데이터테이블 및 플레이어 상태 설정을 허용
	friend class FAugmentUniqueCandidatesTest;

	// 증강 후보 부족 예외 테스트.
	// 테스트 전용 데이터테이블 설정을 허용
	friend class FAugmentInsufficientPoolTest;

	// 증강 후보 보관 및 재추첨 방지 검증.
	// 선택권, 후보 목록 및 난수 상태 확인을 허용
	friend class FAugmentOfferPersistenceTest;

	// 증강 선택 유효성 검증.
	// 보유 강화 단계 및 선택 후보 상태 설정을 허용
	friend class FAugmentSelectionValidationTest;

	// 일반 증강과 대체 보상의 후보 구성 검증.
	// 테스트 전용 데이터 및 선택권 설정을 허용한다.
	friend class FAugmentFallbackOffersTest;

	// 등급 가중치가 0인 경우의 대체 보상 처리 검증.
	friend class FAugmentZeroWeightFallbackTest;

	// 재화 지급 및 정수 오버플로 경계값 검증.
	friend class FAugmentCurrencyRewardTest;

	// 증강 카드 표시 데이터와 조회 과정의 상태 보존 검증.
	friend class FAugmentCardDataTest;

	// 조건부 패시브 GameplayAbility 최초 지급 검증
	friend class FAugmentPassiveAbilityGrantTest;

	// 조건부 패시브 GameplayAbility 중복 지급 방지 및 강화 검증
	friend class FAugmentPassiveAbilityUpgradeTest;

	// 외부 시스템이 지급한 GameplayAbility 중복 지급 차단 검증
	friend class FAugmentExternalAbilityTest;

	// 외부에서 제거된 GameplayAbility의 오래된 핸들 복구 검증
	friend class FAugmentStaleAbilityHandleTest;

	// 액티브 슬롯 초기화, 조회 및 포화 상태 검증
	friend class FAugmentActiveSlotStateTest;

	// 빈 슬롯 무작위 선택 및 난수 독립성 검증
	friend class FAugmentActiveSlotRandomTest;

	// 액티브 스킬 지급, 중복 강화 및 실패 상태 보존 검증
	friend class FAugmentActiveAbilityTest;

	// 액티브 스킬 발동 및 잘못된 슬롯 상태 검증
	friend class FAugmentActiveActivationTest;

	// 무기 개조 재계산 및 캐싱 테스트의 공통 환경 구성
	friend struct FWeaponModTestContext;

#endif

	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data")
	TObjectPtr<UDataTable> LevelTable;

	//플레이어 레벨에 따른 증강 등급별 가중치, 에디터에서 CT_AugmentRate를 연결.
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data")
	TObjectPtr<UCurveTable> AugmentRateTable;

	// 증강의 기본 정보 및 GameplayEffect를 관리하는 데이터테이블.
	// 에디터에서 DT_Augment를 연결한다.
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data")
	TObjectPtr<UDataTable> AugmentTable;

	// 현재 플레이 중 획득한 증강별 강화 단계.
	// Key는 DT_Augment의 RowName, Value는 현재 강화 단계이다.
	// 예: AttackSpeed → 2 (급속 재장전 II)
	UPROPERTY(VisibleInstanceOnly, Category = "Growth|Augment")
	TMap<FName, int32> AugmentRanks;

	// 현재 보유한 무기 개조 증강의 최종 계산 결과.
	// 증강 획득 및 강화 시 갱신하며 기본 공격에서는 캐시를 재사용한다.
	// 플레이 중 생성되는 파생 데이터이므로 에셋에 저장하지 않는다.
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Growth|Weapon")
	FWeaponMods CachedWeaponMods;

	// 현재 플레이어에게 제시된 증강 후보 목록.
	// 선택이 완료될 때까지 동일한 후보를 유지, UI를 다시 열더라도 임의로 재추첨되지 않도록 관리
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Growth|Augment")
	TArray<FName> CurrentOffers;

	// 현재 적용 중인 패시브 증강의 GameplayEffect 핸들.
	// Key는 DT_Augment의 RowName.
	// 동일 증강 재획득 시 기존 효과의 수치를 갱신하는 데 사용
	UPROPERTY(Transient)
	TMap<FName, FActiveGameplayEffectHandle> ActiveEffects;

	// 증강을 통해 지급한 GameplayAbility의 핸들.
	// Key는 DT_Augment의 RowName.
	// 조건부 패시브와 액티브 스킬의 지급 및 강화를 공통으로 관리한다.
	// 동일 증강 재획득 시 기존 AbilitySpec의 Level을 갱신한다.
	UPROPERTY(Transient)
	TMap<FName, FGameplayAbilitySpecHandle> GrantedAbilities;

	// 액티브 스킬 슬롯별 증강 ID.
	// 인덱스 0~3은 기본 입력 Q, W, E, R에 대응한다.
	// 빈 슬롯은 NAME_None으로 유지한다.
	//
	// 강화 단계와 Ability 핸들은 기존 보유 데이터를 재사용한다.
	// 진화 및 스킬 교체 시에도 슬롯 위치를 유지할 수 있도록
	// 배열 원소를 제거하거나 자동 정렬하지 않는다.
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Growth|Active")
	TArray<FName> ActiveSlots;

	// 증강 적용 과정에서 발생하는 이벤트에 의해 동일한 선택 요청이 재진입하는 것을 방지한
	bool bSelectingAugment = false;

	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 Level = 1;

	//지정된 레벨의 요구 경험치 조회, 데이터 누락 또는 잘못된 값은 조회 실패로 처리
	bool TryGetRequiredXP(int32 InLevel, int32& OutXP) const;

	// 데이터테이블에서 직접 관리하는 마지막 레벨. 해당 레벨 이후부터 선형 증가 공식을 적용
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data", meta = (ClampMin = "1"))
	int32 TableEndLevel = 20;

	// 데이터테이블 구간 이후 레벨당 추가되는 요구 경험치.
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data", meta = (ClampMin = "1"))
	int32 XPIncrement = 300;

	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 XP = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 PendingChoices = 0;

	// 이번 게임에서 대체 보상으로 획득한 정산 예정 재화.
	// 게임 종료 시 결과 정산 시스템에서 조회하여 영구 재화에 반영한다.
	// 캐릭터의 일반 능력치 및 영구 프로필 잔액과 분리하여 관리한다.
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Growth|Reward")
	int64 RewardCurrency = 0;

	/**
	 * 일반 증강 추첨 후보에 포함할 수 있는지 판정한다.
	 *
	 * 일반 추첨 대상 여부, 등장 가중치,
	 * 최대 강화 단계 도달 여부를 검사한다.
	 */
	bool CanOfferAugment(FName AugmentId, const FAugmentRow& Row) const;

	/**
	 * 현재 비어 있는 액티브 슬롯 중 하나를 동일한 확률로 선택한다.
	 *
	 * 슬롯 배정 후보만 결정하며 실제 장착 상태는 변경하지 않는다.
	 * 지급 실패 시 난수 상태를 복구할 수 있도록 전달받은 스트림을 사용한다.
	 *
	 * @param Random 슬롯 선택에 사용할 난수 스트림
	 * @return 선택된 슬롯 인덱스. 빈 슬롯이 없으면 INDEX_NONE
	 */
	int32 PickEmptyActiveSlot(FRandomStream& Random) const;

	/**
	 * 현재 장착된 액티브 스킬 중 조준 중인 인스턴스를 조회한다.
	 *
	 * 기존 슬롯 정보와 GAS AbilitySpec 핸들을 재사용한다.
	 * 별도의 조준 상태나 Ability 인스턴스를 중복 저장하지 않는다.
	 *
	 * @param OutSlotIndex 현재 조준 중인 슬롯 인덱스
	 * @return 조준 중인 액티브 스킬 인스턴스 또는 nullptr
	 */
	UGA_ActiveSkill* FindAimingSkill(int32& OutSlotIndex) const;

	/**
	* 대체 보상 후보로 사용할 수 있는지 검사한다.
	*
	* 일반 증강과 달리 최대 강화 단계에 따른
	* 획득 제한을 적용하지 않는다.
	*
	* @param AugmentId 검사할 증강 ID
	* @param Row 증강 정의 데이터
	* @return 대체 보상 후보로 사용 가능하면 true
	*/
	bool CanOfferFallback(FName AugmentId, const FAugmentRow& Row) const;

	/**
	 * 부족한 선택지를 대체 보상으로 보충한다.
	 *
	 * 기존 일반 증강 추첨 결과를 유지하고
	 * 부족한 개수만큼 대체 보상을 중복 없이 추첨한다.
	 *
	 * @param InOutOffers 현재까지 추첨된 증강 목록
	 * @param Fallbacks 사용 가능한 대체 보상 후보 목록
	 * @return 최종 선택지 구성이 완료되면 true
	 */
	bool FillFallbacks(TArray<FName>& InOutOffers, TArray<FName>& Fallbacks);

	/**
	 * 지정된 증강 보유 목록을 기준으로 최종 무기 개조 수치를 계산한다.
	 *
	 * 증강 ID를 정렬하여 계산 순서를 고정하고,
	 * 각 증강의 현재 강화 단계에 해당하는 수치만 결합한다.
	 *
	 * 계산 도중 오류가 발생하면 기존 캐시와 출력값을 변경하지 않는다.
	 *
	 * @param Ranks 계산 대상 증강 ID 및 강화 단계
	 * @param OutMods 계산에 성공한 최종 무기 개조 수치
	 * @return 전체 무기 개조 계산 성공 여부
	 */
	bool TryBuildWeaponMods(const TMap<FName, int32>& Ranks, FWeaponMods& OutMods) const;

	/**
	 * 패시브 증강의 GameplayEffect를 적용하거나 갱신한다.
	 *
	 * 최초 획득 시 새로운 GameplayEffect를 적용하고,
	 * 재획득 시 기존 효과의 SetByCaller 수치를 갱신한다.
	 *
	 * @param AugmentId 증강의 RowName
	 * @param Row 증강 정의 데이터
	 * @param NewRank 적용할 강화 단계
	 * @return 효과 적용 또는 갱신 성공 여부
	 */
	bool ApplyPassive(FName AugmentId, const FAugmentRow& Row, int32 NewRank);

	/**
	 * 액티브 증강에 연결된 GameplayAbility를 지급하거나 강화한다.
	 *
	 * 신규 획득 시 빈 슬롯을 무작위로 결정하고
	 * Ability 지급에 성공한 경우에만 슬롯과 난수 상태를 확정한다.
	 *
	 * 기존 액티브 재획득 시 슬롯 위치를 유지하고
	 * 기존 AbilitySpec의 강화 단계만 갱신한다.
	 *
	 * @param AugmentId 증강 데이터테이블의 RowName
	 * @param Row 적용할 액티브 증강 데이터
	 * @param NewRank 적용할 강화 단계
	 * @return 액티브 지급 또는 강화 성공 여부
	 */
	bool ApplyActive(FName AugmentId, const FAugmentRow& Row, int32 NewRank);

	/**
	 * 증강에 연결된 GameplayAbility를 지급하거나 강화한다.
	 *
	 * 최초 획득 시 플레이어의 ASC에 Ability를 지급하고
	 * 지급된 핸들을 증강 ID와 함께 저장한다.
	 *
	 * 동일 증강 재획득 시 새로운 Ability를 지급하지 않고
	 * 기존 AbilitySpec의 Level을 갱신한다.
	 *
	 * @param AugmentId 증강 데이터테이블의 RowName
	 * @param Row 적용할 증강 데이터
	 * @param NewRank 적용할 강화 단계
	 * @param ASC 플레이어의 AbilitySystemComponent
	 * @return Ability 지급 또는 강화 성공 여부
	 */
	bool GrantOrUpgradeAbility(FName AugmentId, const FAugmentRow& Row, int32 NewRank, UAbilitySystemComponent* ASC);

	// 즉시 적용 또는 기간제 대체 보상을 지급한다.
	// 강화 단계와 지속형 패시브 효과 목록에는 등록하지 않는다.
	bool ApplyReward(FName AugmentId, const FAugmentRow& Row);

	/**
	 * 재화 보상의 지급량을 검사하고 이번 게임의 획득 재화에 누적한다.
	 *
	 * @param AugmentId 선택한 보상의 식별자
	 * @param Magnitude CurveTable에서 조회한 재화 지급량
	 * @return 재화 누적 성공 여부
	 */
	bool ApplyCurrencyReward(FName AugmentId, float Magnitude);

	/**
	 * 내부 등급 추첨 결과.
	 *
	 * 정상적인 후보 소진과 데이터 오류를 구분하여
	 * 대체 보상 보충 여부를 결정한다.
	 */
	enum class EGradeRollResult : uint8
	{
		// 정상적으로 등급 추첨에 성공했다.
		Success,

		// 현재 남은 등급의 등장 가중치가 모두 0이다.
		NoWeight,

		// 커브 누락, 잘못된 입력 또는 유효하지 않은 가중치.
		InvalidData
	};

	/**
	 * 현재 추첨 가능한 등급을 대상으로 가중치 추첨을 수행한다.
	 *
	 * @param InLevel 현재 플레이어 레벨
	 * @param AvailableGrades 일반 후보가 존재하는 등급 목록
	 * @param OutGrade 추첨에 성공한 등급
	 * @return 등급 추첨 결과
	 */
	EGradeRollResult RollGrade(int32 InLevel,const TSet<EAugmentGrade>& AvailableGrades,EAugmentGrade& OutGrade);

	// 레벨업 1회당 제공하는 증강 후보 개수.
	static constexpr int32 OfferCount = 3;

	// 플레이어가 동시에 장착할 수 있는 액티브 스킬 슬롯 개수.
	// 실제 입력 키는 PlayerController와 Enhanced Input에서 관리한다.
	static constexpr int32 ActiveSlotCount = 4;

	// 증강 추첨 전용 난수 스트림. 전투 및 몬스터 스폰 등의 난수 사용과 분리. 현재는 동일한 테스트 결과를 재현하기 위해 고정 시드를 사용.
	FRandomStream AugmentRandom{12345};

	// 신규 액티브의 빈 슬롯 배정에 사용하는 전용 난수 스트림.
	// 슬롯 배정이 이후 증강 후보 및 등급 추첨 결과에 영향을 주지 않도록 분리한다.
	// 개발 중에는 동일한 테스트 결과를 재현하기 위해 고정 시드를 사용한다.
	FRandomStream SlotRandom{67890};
};
