#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerHUDComponent.generated.h"

class UPlayerVitalsWidget;

// 로컬 컨트롤러가 소유한다. Pawn 교체는 위젯이, 레벨 종료는 컴포넌트가 처리한다.
UCLASS(Config=Game)
class PROJECTYAKUZA_API UPlayerHUDComponent : public UActorComponent
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 프로젝트 기본값을 사용하되 컨트롤러 BP에서 화면을 교체할 수 있다.
	UPROPERTY(EditDefaultsOnly, Config, Category="HUD")
	TSoftClassPtr<UPlayerVitalsWidget> VitalsClass;

	UPROPERTY(EditDefaultsOnly, Category="HUD")
	int32 Layer = 0;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerVitalsWidget> Vitals;
};
