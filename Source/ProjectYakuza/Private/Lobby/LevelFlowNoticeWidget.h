#pragma once

#include "Blueprint/UserWidget.h"
#include "Engine/TimerHandle.h"
#include "LevelFlowNoticeWidget.generated.h"

class UTextBlock;

UCLASS(Abstract, Blueprintable)
class ULevelFlowNoticeWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowMessage(const FText& Message);

protected:
	virtual void NativeDestruct() override;

private:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MessageText;

	UPROPERTY(EditDefaultsOnly, Category = "Notice", meta = (ClampMin = "0.1", Units = "s"))
	float DisplayDuration = 8.f;

	UPROPERTY(EditDefaultsOnly, Category = "Notice")
	int32 Layer = 100;

	FTimerHandle DismissTimer;
};
