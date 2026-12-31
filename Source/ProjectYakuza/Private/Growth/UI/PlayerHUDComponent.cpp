#include "Growth/UI/PlayerHUDComponent.h"

#include "GameFramework/PlayerController.h"
#include "Combat/Wave/CombatManager.h"
#include "EngineUtils.h"
#include "Growth/UI/PlayerVitalsWidget.h"

void UPlayerHUDComponent::BeginPlay()
{
	Super::BeginPlay();

	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->IsLocalPlayerController() || !PC->GetLocalPlayer() || Vitals)
	{
		return;
	}

	// 로비와 전투 레벨이 같은 컨트롤러를 공유하므로 레벨 이름 대신 전투 매니저를 확인한다.
	if (!TActorIterator<ACombatManager>(GetWorld()))
	{
		return;
	}

	// 로컬 플레이어 생성 시 한 번만 로드한다. 플레이어별 화면 영역을 사용한다.
	UClass* Class = VitalsClass.LoadSynchronous();
	if (!ensureMsgf(Class, TEXT("Missing HUD class %s"), *VitalsClass.ToString()))
	{
		return;
	}

	Vitals = CreateWidget<UPlayerVitalsWidget>(PC, Class);
	if (Vitals && !Vitals->AddToPlayerScreen(Layer))
	{
		Vitals = nullptr;
	}
}

void UPlayerHUDComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(Vitals))
	{
		Vitals->RemoveFromParent();
	}
	Vitals = nullptr;
	Super::EndPlay(EndPlayReason);
}
