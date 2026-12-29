#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Growth/UI/AugmentCardData.h"
#include "AugmentCardWidget.generated.h"

class UButton;
class UImage;

/**
 * 개별 증강 카드의 선택 요청을 상위 선택창에 전달한다.
 * 실제 증강 적용 여부는 GrowthComponent에서 결정한다.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAugmentCardSelected,FName, AugmentId);

/**
 * 증강 선택창에서 개별 후보 하나를 표시하는 카드 위젯.
 *
 * 카드 데이터 보관, 입력 유효성 검사 및 선택 요청 전달을 담당한다.
 * 후보 추첨, 선택권 차감 및 GameplayEffect 적용은 수행하지 않는다.
 */
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UAugmentCardWidget : public UUserWidget
{
    GENERATED_BODY()

public:

    /**
     * 카드에 표시할 증강 데이터를 설정한다.
     * 기존 카드 정보를 교체하고 선택 입력을 잠근 상태로 초기화한다.
     *
     * @param InCardData 표시할 증강 카드 데이터
     */
    UFUNCTION(BlueprintCallable, Category = "Augment|Card")
    void SetCardData(const FAugmentCardData& InCardData);

    /**
     * 카드 선택 가능 여부를 변경한다.
     * 카드 공개 연출 및 선택 처리 중 입력을 제한할 때 사용한다.
     *
     * @param bInSelectable 선택 허용 여부
     */
    UFUNCTION(BlueprintCallable, Category = "Augment|Card")
    void SetSelectable(bool bInSelectable);

    /**
     * 현재 카드에 설정된 증강 데이터를 반환한다.
     */
    UFUNCTION(BlueprintPure, Category = "Augment|Card")
    FAugmentCardData GetCardData() const
    {
        return CardData;
    }

    /**
     * 현재 카드가 플레이어의 선택을 받을 수 있는지 반환한다.
     */
    UFUNCTION(BlueprintPure, Category = "Augment|Card")
    bool IsSelectable() const
    {
        return bSelectable && !CardData.Id.IsNone();
    }

    /**
     * 현재 카드의 선택을 요청한다.
     * 마우스 클릭과 키보드 단축키에서 공통으로 사용한다.
     */
    UFUNCTION(BlueprintCallable, Category = "Augment|Card")
    void RequestSelection();

    /**
     * 원본 효과 수치를 지정된 표시 형식에 맞는 텍스트로 변환한다.
     */
    UFUNCTION(BlueprintPure, Category = "Augment|Card")
    static FText FormatValue(
        float Value, EAugmentValueFormat ValueFormat);

    // 플레이어가 카드를 선택했을 때 상위 선택창에 증강 ID를 전달한다.
    UPROPERTY(BlueprintAssignable, Category = "Augment|Card")
    FOnAugmentCardSelected OnCardSelected;

protected:

    // 위젯 인스턴스 초기화 시 버튼 클릭 이벤트를 연결한다.
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

    /**
     * 새로운 카드 데이터가 설정되면 호출된다.
     * 카드 이름, 설명, 아이콘 및 등급별 디자인은 BP에서 갱신한다.
     */
    UFUNCTION(BlueprintImplementableEvent, Category = "Augment|Card")
    void OnCardDataChanged(const FAugmentCardData& InCardData);

    /**
     * 카드 선택 가능 상태가 변경되면 호출된다.
     * 비활성화 표시 및 시각적 피드백을 BP에서 처리한다.
     */
    UFUNCTION(BlueprintImplementableEvent, Category = "Augment|Card")
    void OnSelectableChanged(bool bInSelectable);

private:
    // 카드에 지정한 아이콘 중 프레임 영역이 설정된 이미지만 재생한다.
    TWeakObjectPtr<UImage> MotionIcon;
    FVector2f CellSize = FVector2f::ZeroVector;
    float MotionTime = 0.f;
    float Hover = 0.f;
    int32 LastCell = INDEX_NONE;


    // WBP_AugmentCard에 동일한 이름으로 배치할 선택 버튼.
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> SelectButton;

    // 현재 카드가 표시하는 데이터. 실제 게임의 보유 상태와 분리한다.
    UPROPERTY(Transient)
    FAugmentCardData CardData;

    // 카드 공개가 완료되고 선택이 허용된 경우에만 true가 된다.
    bool bSelectable = false;

    // UButton의 클릭 이벤트를 공통 선택 요청 함수로 전달한다.
    UFUNCTION()
    void HandleClicked();
};
