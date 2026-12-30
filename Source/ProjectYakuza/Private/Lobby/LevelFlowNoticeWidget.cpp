#include "Lobby/LevelFlowNoticeWidget.h"

#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "ProjectYakuza.h"
#include "TimerManager.h"

void ULevelFlowNoticeWidget::ShowMessage(const FText& Message)
{
	UWorld* const World = GetWorld();
	const bool bIsMessageTextValid = IsValid(MessageText);
	const bool bIsWorldValid = IsValid(World);
	if (!bIsMessageTextValid || !bIsWorldValid)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Cannot show level flow notice '%s' (MessageText valid=%d, World valid=%d)."),
			*GetName(), bIsMessageTextValid, bIsWorldValid);
		return;
	}

	MessageText->SetText(Message);
	AddToViewport(Layer);
	World->GetTimerManager().SetTimer(DismissTimer, this, &ThisClass::RemoveFromParent, DisplayDuration);
}

void ULevelFlowNoticeWidget::NativeDestruct()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DismissTimer);
	}
	Super::NativeDestruct();
}
