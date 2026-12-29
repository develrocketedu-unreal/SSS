#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "AugmentSelectionWidget.generated.h"

class UAugmentCardWidget;
class UGrowthComponent;
class UTextBlock;
class UButton;

// 로컬 플레이어의 성장 이벤트를 구독한다. 추첨과 적용은 GrowthComponent가 담당한다.
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UAugmentSelectionWidget : public UUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

private:
    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UAugmentCardWidget> LeftCard;
    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UAugmentCardWidget> CenterCard;
    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UAugmentCardWidget> RightCard;
    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UTextBlock> RemainingText;

    UPROPERTY(EditDefaultsOnly, Category="Augment", meta=(ClampMin="0", ClampMax="1", Units="s"))
    float RevealDelay = 0.09f;

    UFUNCTION()
    void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);
    UFUNCTION()
    void Refresh(int32 PendingChoices);
    UFUNCTION()
    void Select(FName Id);

    // 미리보기는 UI에만 보관한다. 후보를 갱신할 때마다 폐기한다.
    FName PreviewId = NAME_None;

    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UButton> ConfirmButton;

    UFUNCTION()
    void CommitSelection();

    bool Confirm(float DeltaSeconds);
    void CloseSelection();
    void EnableCards(bool bEnabled);

    TWeakObjectPtr<UGrowthComponent> Growth;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakPtr<SWidget> PreviousFocus;
    bool Reveal(float DeltaSeconds);
    FTSTicker::FDelegateHandle TransitionHandle;
    float Elapsed = 0.f;
    // GameplayEffect 적용은 동기 처리하고, 성공한 선택만 짧게 표시한다.
    UPROPERTY(EditDefaultsOnly, Category="Augment", meta=(ClampMin="0.55", ClampMax="2.5", Units="s"))
    float ConfirmDuration = 1.05f;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> Heading;

    FText DefaultHeading;
    FName ConfirmedId = NAME_None;
    bool bOpen = false;
    bool bPausedHere = false;
    bool bCursorWasVisible = false;
    bool bApplying = false;
    bool bRevealing = false;
};
