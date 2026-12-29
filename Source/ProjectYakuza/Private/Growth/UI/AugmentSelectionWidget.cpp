#include "Growth/UI/AugmentSelectionWidget.h"
#include "Growth/UI/AugmentCardWidget.h"
#include "Growth/GrowthComponent.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#define LOCTEXT_NAMESPACE "AugmentSelection"

void UAugmentSelectionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetVisibility(ESlateVisibility::Collapsed);
    APlayerController* PC = GetOwningPlayer();
    if (!PC || !PC->IsLocalController() || !LeftCard || !CenterCard || !RightCard || !RemainingText || !ConfirmButton)
    {
        UE_LOG(LogTemp, Error, TEXT("[AugmentSelection] Missing local owner or required widget."));
        return;
    }

    ConfirmButton->SetIsEnabled(false);
    ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CommitSelection);
    SetIsFocusable(true);
    if (Heading)
    {
        DefaultHeading = Heading->GetText();
    }
    Controller = PC;
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        Card->OnCardSelected.AddUniqueDynamic(this, &ThisClass::Select);
    }
    PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnChanged);
    HandlePawnChanged(nullptr, PC->GetPawn());
}

void UAugmentSelectionWidget::NativeDestruct()
{
    if (APlayerController* PC = Controller.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
    }
    HandlePawnChanged(nullptr, nullptr);
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        if (Card)
        {
            Card->OnCardSelected.RemoveDynamic(this, &ThisClass::Select);
        }
    }
    if (ConfirmButton)
    {
        ConfirmButton->OnClicked.RemoveDynamic(this, &ThisClass::CommitSelection);
    }
    Controller.Reset();
    Super::NativeDestruct();
}

void UAugmentSelectionWidget::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    if (Growth.IsValid())
    {
        Growth->OnChoicesChanged.RemoveDynamic(this, &ThisClass::Refresh);
    }
    CloseSelection();
    Growth = NewPawn ? NewPawn->FindComponentByClass<UGrowthComponent>() : nullptr;
    if (Growth.IsValid())
    {
        Growth->OnChoicesChanged.AddUniqueDynamic(this, &ThisClass::Refresh);
        Refresh(Growth->GetPendingChoices());
    }
}

void UAugmentSelectionWidget::EnableCards(bool bEnabled)
{
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        Card->SetSelectable(bEnabled);
    }
}

void UAugmentSelectionWidget::Refresh(int32 PendingChoices)
{
    // 선택 도중 동기적으로 발생한 이벤트는 적용 함수가 반환된 뒤 한 번만 처리한다.
    if (bApplying || !ConfirmedId.IsNone())
    {
        return;
    }
    APlayerController* PC = Controller.Get();
    if (!PC || !Growth.IsValid() || PendingChoices <= 0)
    {
        CloseSelection();
        return;
    }

    TArray<FName> Offers;
    UAugmentCardWidget* Cards[] = {LeftCard, CenterCard, RightCard};
    if (!Growth->TryGetOffers(Offers) || Offers.Num() != UE_ARRAY_COUNT(Cards))
    {
        UE_LOG(LogTemp, Warning, TEXT("[AugmentSelection] Cannot obtain three offers."));
        CloseSelection();
        return;
    }
    FAugmentCardData Data[UE_ARRAY_COUNT(Cards)];
    for (int32 Index = 0; Index < Offers.Num(); ++Index)
    {
        if (!Growth->TryGetCardData(Offers[Index], Data[Index]))
        {
            UE_LOG(LogTemp, Warning, TEXT("[AugmentSelection] Missing card %s"), *Offers[Index].ToString());
            CloseSelection();
            return;
        }
    }
    PreviewId = NAME_None;
    ConfirmButton->SetVisibility(ESlateVisibility::Visible);
    ConfirmButton->SetIsEnabled(false);
    ConfirmButton->SetRenderOpacity(0.45f);
    SetRenderOpacity(1.f);
    if (Heading)
    {
        Heading->SetText(DefaultHeading);
    }
    RemainingText->SetText(FText::Format(LOCTEXT("Remaining", "남은 선택  {0}"), FText::AsNumber(PendingChoices)));
    for (int32 Index = 0; Index < Offers.Num(); ++Index)
    {
        Cards[Index]->SetRenderScale(FVector2D(1, 1));
        Cards[Index]->SetRenderTranslation(FVector2D(0, 28));
        Cards[Index]->SetColorAndOpacity(FLinearColor::White);
        Cards[Index]->SetCardData(Data[Index]);
        Cards[Index]->SetRenderOpacity(0.f);
    }
    // 월드가 멈춰 있어도 진행되도록 공개 중에만 엔진 타이머를 사용한다.
    FTSTicker::RemoveTicker(TransitionHandle);
    TransitionHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &ThisClass::Reveal));
    Elapsed = 0.f;
    bRevealing = true;
    if (!bOpen)
    {
        bOpen = true;
        bCursorWasVisible = PC->bShowMouseCursor;
        PreviousFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
        bPausedHere = !UGameplayStatics::IsGamePaused(this) && UGameplayStatics::SetGamePaused(this, true);
        SetVisibility(ESlateVisibility::Visible);
        PC->SetShowMouseCursor(true);
        PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(TakeWidget()).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    }
}

bool UAugmentSelectionWidget::Reveal(float DeltaSeconds)
{
    if (!bOpen || !Growth.IsValid() || !Controller.IsValid())
    {
        TransitionHandle.Reset();
        CloseSelection();
        return false;
    }
    Elapsed += DeltaSeconds;
    int32 Index = 0;
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        const float T = FMath::Clamp((Elapsed - RevealDelay * Index++) / 0.3f, 0.f, 1.f);
        Card->SetRenderOpacity(FMath::SmoothStep(0.f, 1.f, T));
        Card->SetRenderTranslation(FVector2D(0, 28.f * FMath::Square(1.f - T)));
    }
    if (Elapsed >= 2 * RevealDelay + 0.36f)
    {
        bRevealing = false;
        TransitionHandle.Reset();
        EnableCards(true);
        return false;
    }
    return true;
}

void UAugmentSelectionWidget::Select(FName Id)
{
    if (!bOpen || bRevealing || bApplying || !ConfirmedId.IsNone() || !Growth.IsValid())
    {
        return;
    }
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        const FAugmentCardData Data = Card->GetCardData();
        if (Data.Id != Id || Id.IsNone())
        {
            continue;
        }
        PreviewId = Id;
        if (Heading)
        {
            Heading->SetText(FText::Format(LOCTEXT("Preview", "{0}  ·  선택 중"), Data.DisplayName));
        }
        for (UAugmentCardWidget* Option : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
        {
            const bool bSelected = Option == Card;
            Option->SetRenderOpacity(bSelected ? 1.f : 0.62f);
            Option->SetRenderTranslation(FVector2D(0, bSelected ? -9.f : 0.f));
            Option->SetColorAndOpacity(bSelected ? FLinearColor(1.35f, 1.22f, 1.f) : FLinearColor::White);
        }
        ConfirmButton->SetRenderOpacity(1.f);
        ConfirmButton->SetIsEnabled(true);
        return;
    }
}

void UAugmentSelectionWidget::CommitSelection()
{
    if (!bOpen || bRevealing || bApplying || !ConfirmedId.IsNone() || !Growth.IsValid() || PreviewId.IsNone())
    {
        return;
    }
    // 확정 시점에만 성장 컴포넌트가 후보를 재검증하고 선택권을 소비한다.
    const FName Id = PreviewId;
    PreviewId = NAME_None;
    ConfirmButton->SetIsEnabled(false);
    ConfirmButton->SetVisibility(ESlateVisibility::Hidden);
    FAugmentCardData Chosen;
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        const FAugmentCardData Data = Card->GetCardData();
        if (Data.Id == Id)
        {
            Chosen = Data;
            break;
        }
    }

    EnableCards(false);
    bool bSuccess = false;
    {
        TGuardValue<bool> Guard(bApplying, true);
        bSuccess = !Chosen.Id.IsNone() && Growth->TrySelectAugment(Id);
    }
    if (!bOpen || !Growth.IsValid())
    {
        CloseSelection();
        return;
    }
    if (!bSuccess)
    {
        Refresh(Growth->GetPendingChoices());
        if (bOpen)
        {
            RemainingText->SetText(LOCTEXT("Retry", "적용하지 못했습니다. 다시 선택하세요."));
        }
        return;
    }

    ConfirmedId = Id;
    if (Heading)
    {
        Heading->SetText(FText::Format(LOCTEXT("Applied", "{0}  ·  적용 완료"), Chosen.DisplayName));
    }
    RemainingText->SetText(Chosen.NextRank > 0
        ? FText::Format(LOCTEXT("RankApplied", "{0}단계   ·   {1}  {2}"), FText::AsNumber(Chosen.NextRank),
            Chosen.EffectLabel, UAugmentCardWidget::FormatValue(Chosen.NextValue, Chosen.ValueFormat))
        : Chosen.Description);

    Elapsed = 0.f;
    TransitionHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &ThisClass::Confirm));
}

bool UAugmentSelectionWidget::Confirm(float DeltaSeconds)
{
    if (!Growth.IsValid() || !Controller.IsValid())
    {
        TransitionHandle.Reset();
        CloseSelection();
        return false;
    }

    Elapsed += DeltaSeconds;
    const float T = FMath::Min(1.f, Elapsed / FMath::Max(0.55f, ConfirmDuration));
    const float Rise = FMath::SmoothStep(0.f, 0.24f, T);
    const float Fade = FMath::SmoothStep(0.73f, 1.f, T);
    const float Pulse = FMath::Sin(PI * FMath::Min(1.f, T / 0.38f));
    for (UAugmentCardWidget* Card : {LeftCard.Get(), CenterCard.Get(), RightCard.Get()})
    {
        const bool bChosen = Card->GetCardData().Id == ConfirmedId;
        const float Scale = bChosen ? 1.f + 0.065f * Rise + 0.032f * Pulse : 1.f - 0.10f * Rise;
        Card->SetRenderScale(FVector2D(Scale, Scale));
        Card->SetRenderTranslation(FVector2D(0, bChosen ? -9.f - 5.f * Rise - 15.f * Fade : 24.f * Rise));
        Card->SetRenderOpacity((bChosen ? 1.f : 0.62f - 0.51f * Rise) * (1.f - Fade));
        if (bChosen)
        {
            Card->SetColorAndOpacity(FLinearColor(1.f + Pulse, 1.f + 0.8f * Pulse, 1.f + 0.45f * Pulse, 1.f));
        }
    }
    if (Growth->GetPendingChoices() == 0)
    {
        SetRenderOpacity(1.f - Fade);
    }
    if (T < 1.f)
    {
        return true;
    }

    // 마지막 선택은 닫고, 남은 선택권이 있으면 최신 후보로 자연스럽게 이어간다.
    TransitionHandle.Reset();
    ConfirmedId = NAME_None;
    Refresh(Growth->GetPendingChoices());
    return false;
}

void UAugmentSelectionWidget::CloseSelection()
{
    SetVisibility(ESlateVisibility::Collapsed);
    if (!bOpen)
    {
        return;
    }
    FTSTicker::RemoveTicker(TransitionHandle);
    TransitionHandle.Reset();
    ConfirmedId = NAME_None;
    SetRenderOpacity(1.f);
    if (Heading)
    {
        Heading->SetText(DefaultHeading);
    }
    PreviewId = NAME_None;
    bOpen = false;
    bRevealing = false;
    EnableCards(false);
    if (APlayerController* PC = Controller.Get())
    {
        PC->SetShowMouseCursor(bCursorWasVisible);
        
        // 증강 선택 종료 후 첫 마우스 입력이
        // 뷰포트 캡처에 소비되지 않도록 설정한다.
        FInputModeGameOnly InputMode;
        InputMode.SetConsumeCaptureMouseDown(false);

        PC->SetInputMode(InputMode);
        
        if (PreviousFocus.IsValid() && FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().SetKeyboardFocus(PreviousFocus.Pin());
        }
    }
    PreviousFocus.Reset();
    if (bPausedHere && GetWorld())
    {
        UGameplayStatics::SetGamePaused(this, false);
    }
    bPausedHere = false;
}
#undef LOCTEXT_NAMESPACE
