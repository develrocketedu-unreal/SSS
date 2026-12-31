#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerVitalsWidget.generated.h"

class UGrowthComponent;
class APlayerController;

class UProgressBar;
class UTextBlock;
class APawn;
class UAbilitySystemComponent;

struct FOnAttributeChangeData;

/**
 * 플레이어의 GAS 체력 정보를 화면에 전달하는 위젯.
 *
 * 체력과 최대 체력의 실제 값은 AttributeSet에서 관리한다.
 * 이 위젯은 값의 변경을 감지하고 표시 정보를 전달한다.
 *
 * 피해 계산, 회복 처리, 사망 판정은 수행하지 않는다.
 */
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UPlayerVitalsWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	// 위젯 생성 시 현재 플레이어와 GAS 이벤트를 연결한다.
	virtual void NativeConstruct() override;

	// 위젯 제거 시 등록했던 이벤트를 해제한다.
	virtual void NativeDestruct() override;

	/**
     * 현재 체력 정보를 Blueprint에 전달한다.
     *
     * @param Health       현재 체력
     * @param MaxHealth    최대 체력
     * @param HealthRatio  체력 비율 (0~1)
     * @param bInitialSync 최초 연결 또는 플레이어 교체에 따른 동기화 여부
     */
	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnVitalsChanged(float Health, float MaxHealth, float HealthRatio, bool bInitialSync);

	// 유효한 플레이어나 체력 정보를 사용할 수 없을 때 호출한다.
	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnVitalsUnavailable();

private:
	// 배치, 폰트, 키 표시 및 색상은 WBP의 Designer에서 관리한다.
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProgressBar> HealthFill;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> HealthValue;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SlotState0;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SlotState1;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SlotState2;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SlotState3;

	UPROPERTY(EditDefaultsOnly, Category="HUD")
	FText LockedText = NSLOCTEXT("PlayerVitals", "Locked", "LOCK");

	UPROPERTY(EditDefaultsOnly, Category="HUD")
	FText ReadyText = NSLOCTEXT("PlayerVitals", "Ready", "READY");

	void ClearVitals();
	void RefreshSkills();
	void SetSlotState(UTextBlock* Label, bool bEquipped, int32 Seconds);
	UFUNCTION()
	void HandleChoicesChanged(int32 Pending);

	TWeakObjectPtr<UGrowthComponent> GrowthSource;
	FTimerHandle CooldownTimer;
	FDelegateHandle CommitHandle;
	FDelegateHandle RemovalHandle;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FVerifyCombatHUD;
	friend class FSteelVitalsGASTest;
    friend class FCheckPlayerVitalsPIE;
    friend class FCaptureVitalsViewport;
#endif
	// 현재 위젯과 연결된 플레이어 컨트롤러.
	TWeakObjectPtr<APlayerController> BoundController;

	// 체력 변경 이벤트를 구독 중인 ASC.
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;

	// 플레이어 교체 이벤트 구독 핸들.
	FDelegateHandle PawnChangedHandle;

	// 현재 체력 변경 이벤트 구독 핸들.
	FDelegateHandle HealthChangedHandle;

	// 최대 체력 변경 이벤트 구독 핸들.
	FDelegateHandle MaxHealthChangedHandle;

	// 플레이어 컨트롤러 및 GAS 이벤트 연결을 모두 해제한다.
	void UnbindPlayer();

	// 전달받은 플레이어의 ASC에 체력 변경 이벤트를 등록한다.
	void BindAttributes(APawn* Pawn);

	// 기존 ASC에 등록한 체력 변경 이벤트를 해제한다.
	void UnbindAttributes();

	// 현재 ASC에서 최신 체력 정보를 읽어 Blueprint에 전달한다.
	void RefreshVitals(bool bInitialSync);

	// 플레이어의 조종 대상이 변경되면 GAS 연결을 갱신한다.
	void HandlePawnChanged(APawn* NewPawn);

	// 현재 체력 또는 최대 체력이 변경되면 표시 정보를 갱신한다.
	void HandleAttributeChanged(const FOnAttributeChangeData& ChangeData);

#if WITH_DEV_AUTOMATION_TESTS

	// 체력 위젯 자동화 테스트의 공통 환경에서만 내부 연결 함수에 접근한다.
	friend struct FPlayerVitalsFixture;

	/**
     * Blueprint에 전달되는 체력 정보를 자동화 테스트에서 관측한다.
     *
     * 실제 게임의 체력 계산과 UI 처리에는 관여하지 않는다.
     * 개발 자동화 테스트가 비활성화된 빌드에서는 제외된다.
     */
	TFunction<void(float, float, float, bool)> VitalsTestObserver;

#endif // WITH_DEV_AUTOMATION_TESTS
};
