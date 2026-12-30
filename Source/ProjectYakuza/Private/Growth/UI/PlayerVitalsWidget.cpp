#include "Growth/UI/PlayerVitalsWidget.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UPlayerVitalsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 위젯이 재생성되더라도 기존 이벤트가 중복 등록되지 않도록 정리한다.
	UnbindPlayer();

	APlayerController* Controller = GetOwningPlayer();

	if (!IsValid(Controller))
	{
		OnVitalsUnavailable();
		return;
	}

	BoundController = Controller;

	// 리스폰이나 캐릭터 교체가 발생하면 새 플레이어에 다시 연결한다.
	PawnChangedHandle =
	    Controller->GetOnNewPawnNotifier().AddUObject(this, &UPlayerVitalsWidget::HandlePawnChanged);

	// 위젯이 생성되기 전에 이미 플레이어가 존재할 수 있으므로
	// 현재 조종 중인 Pawn에도 즉시 연결한다.
	BindAttributes(Controller->GetPawn());
}

void UPlayerVitalsWidget::BindAttributes(APawn* Pawn)
{
	// 이전 플레이어의 체력 변경 이벤트부터 해제한다.
	UnbindAttributes();

	if (!IsValid(Pawn))
	{
		OnVitalsUnavailable();
		return;
	}

	// GAS의 기존 ASC 조회 기능을 사용한다.
	// 특정 플레이어 캐릭터 클래스에 직접 의존하지 않는다.
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);

	if (!IsValid(ASC))
	{
		OnVitalsUnavailable();
		return;
	}

	const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

	const FGameplayAttribute MaxHealthAttribute = UBaseAttributeSet::GetMaxHealthAttribute();

	// ASC가 존재해도 필요한 AttributeSet이 없을 수 있다.
	if (!ASC->HasAttributeSetForAttribute(HealthAttribute) ||
	    !ASC->HasAttributeSetForAttribute(MaxHealthAttribute))
	{
		OnVitalsUnavailable();
		return;
	}

	BoundASC = ASC;

	// 피격 및 회복으로 인한 현재 체력 변경을 감지한다.
	HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(HealthAttribute)
	                          .AddUObject(this, &UPlayerVitalsWidget::HandleAttributeChanged);

	// 복합 장갑 등의 효과로 인한 최대 체력 변경을 감지한다.
	MaxHealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(MaxHealthAttribute)
	                             .AddUObject(this, &UPlayerVitalsWidget::HandleAttributeChanged);

	// 변경 이벤트가 발생하기 전에도 정확한 초기 체력을 표시한다.
	RefreshVitals(true);
}

void UPlayerVitalsWidget::RefreshVitals(bool bInitialSync)
{
	UAbilitySystemComponent* ASC = BoundASC.Get();

	if (!IsValid(ASC))
	{
		OnVitalsUnavailable();
		return;
	}

	// GameplayEffect가 반영된 현재 Attribute 값을 조회한다.
	const float Health = ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

	const float MaxHealth = ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute());

	// 비정상적인 값이나 0으로 나누는 상황을 방지한다.
	if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth) || MaxHealth <= 0.0f)
	{
		OnVitalsUnavailable();
		return;
	}

	// 표시 범위를 제한한다.
	// 실제 GAS Attribute 값은 변경하지 않는다.
	const float DisplayHealth = FMath::Clamp(Health, 0.0f, MaxHealth);

	const float HealthRatio = DisplayHealth / MaxHealth;

#if WITH_DEV_AUTOMATION_TESTS

	// 실제 Blueprint 이벤트에 전달될 값을 테스트에서도 확인한다.
	// 테스트에서 관측 함수를 등록한 경우에만 실행한다.
	if (VitalsTestObserver)
	{
		VitalsTestObserver(DisplayHealth, MaxHealth, HealthRatio, bInitialSync);
	}

#endif // WITH_DEV_AUTOMATION_TESTS

	// 실제 체력바와 애니메이션 처리는 Blueprint에서 수행한다.
	OnVitalsChanged(DisplayHealth, MaxHealth, HealthRatio, bInitialSync);
}

void UPlayerVitalsWidget::HandleAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	// 현재 체력과 최대 체력 중 하나가 변경되더라도
	// 두 값을 다시 조회해 최신 체력 비율을 표시한다.
	RefreshVitals(false);
}

void UPlayerVitalsWidget::HandlePawnChanged(APawn* NewPawn)
{
	// 기존 연결 정리와 새로운 플레이어 연결은
	// BindAttributes에서 공통으로 처리한다.
	BindAttributes(NewPawn);
}

void UPlayerVitalsWidget::UnbindAttributes()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		// 이 위젯이 등록한 현재 체력 이벤트만 제거한다.
		if (HealthChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
			    .Remove(HealthChangedHandle);
		}

		// 이 위젯이 등록한 최대 체력 이벤트만 제거한다.
		if (MaxHealthChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetMaxHealthAttribute())
			    .Remove(MaxHealthChangedHandle);
		}
	}

	// ASC가 이미 파괴된 경우에도 내부 참조와 핸들을 정리한다.
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
	BoundASC.Reset();
}

void UPlayerVitalsWidget::UnbindPlayer()
{
	// 현재 연결된 GAS 이벤트를 해제한다.
	UnbindAttributes();

	if (APlayerController* Controller = BoundController.Get())
	{
		// 플레이어 교체 이벤트 구독을 해제한다.
		if (PawnChangedHandle.IsValid())
		{
			Controller->GetOnNewPawnNotifier().Remove(PawnChangedHandle);
		}
	}

	PawnChangedHandle.Reset();
	BoundController.Reset();
}

void UPlayerVitalsWidget::NativeDestruct()
{
	// 위젯 제거 후에도 기존 플레이어의 이벤트를
	// 계속 수신하는 문제를 방지한다.
	UnbindPlayer();

	Super::NativeDestruct();
}
