#include "Growth/UI/PlayerVitalsWidget.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Growth/GrowthComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UPlayerVitalsWidget::NativeConstruct()
{
	// HUD가 클릭을 가로채지 않도록 한다. 기존 경험치 위젯은 그대로 둔다.
	SetVisibility(ESlateVisibility::HitTestInvisible);

	Super::NativeConstruct();

	// 위젯이 재생성되더라도 기존 이벤트가 중복 등록되지 않도록 정리한다.
	UnbindPlayer();

	APlayerController* Controller = GetOwningPlayer();

	if (!IsValid(Controller))
	{
		ClearVitals();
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
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	// GAS의 기존 ASC 조회 기능을 사용한다.
	// 특정 플레이어 캐릭터 클래스에 직접 의존하지 않는다.
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);

	if (!IsValid(ASC))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

	const FGameplayAttribute MaxHealthAttribute = UBaseAttributeSet::GetMaxHealthAttribute();

	// ASC가 존재해도 필요한 AttributeSet이 없을 수 있다.
	if (!ASC->HasAttributeSetForAttribute(HealthAttribute) ||
	    !ASC->HasAttributeSetForAttribute(MaxHealthAttribute))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	BoundASC = ASC;
	GrowthSource = Pawn->FindComponentByClass<UGrowthComponent>();
	if (UGrowthComponent* Growth = GrowthSource.Get())
	{
		Growth->OnChoicesChanged.AddUniqueDynamic(this, &ThisClass::HandleChoicesChanged);
		// 실제 Commit 결과만 읽는다. 입력 시도나 조준 시작으로 쿨다운을 만들지 않는다.
		CommitHandle = ASC->AbilityCommittedCallbacks.AddWeakLambda(this,
			[this](UGameplayAbility* Ability)
			{
				const auto* Tags = IsValid(Ability) ? Ability->GetCooldownTags() : nullptr;
				if (Tags && !Tags->IsEmpty()) RefreshSkills();
			});

		// 쿨다운 효과를 중간에 지워도 다음 숫자 경계까지 기다리지 않는다.
		RemovalHandle = ASC->OnAnyGameplayEffectRemovedDelegate().AddWeakLambda(this,
			[this](const FActiveGameplayEffect& Effect)
			{
				if (CooldownTimer.IsValid() && !Effect.Spec.DynamicGrantedTags.IsEmpty())
				{
					RefreshSkills();
				}
			});
	}
	RefreshSkills();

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
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	// GameplayEffect가 반영된 현재 Attribute 값을 조회한다.
	const float Health = ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

	const float MaxHealth = ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute());

	// 비정상적인 값이나 0으로 나누는 상황을 방지한다.
	if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth) || MaxHealth <= 0.0f)
	{
		ClearVitals();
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

	// Pawn 교체 중에는 감추고 정상적인 체력을 동기화한 후에만 복원한다.
	if (GetVisibility() == ESlateVisibility::Collapsed)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (HealthFill && HealthValue)
	{
		HealthFill->SetPercent(HealthRatio);
		HealthValue->SetText(FText::Format(NSLOCTEXT("PlayerVitals", "HP", "{0} / {1}"),
			FText::AsNumber(FMath::CeilToInt(DisplayHealth)), FText::AsNumber(FMath::CeilToInt(MaxHealth))));
	}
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
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CooldownTimer);
	}
	if (UGrowthComponent* Growth = GrowthSource.Get())
	{
		Growth->OnChoicesChanged.RemoveDynamic(this, &ThisClass::HandleChoicesChanged);
	}
	GrowthSource.Reset();
	if (CommitHandle.IsValid() && BoundASC.IsValid())
	{
		BoundASC->AbilityCommittedCallbacks.Remove(CommitHandle);
	}
	CommitHandle.Reset();
	if (RemovalHandle.IsValid() && BoundASC.IsValid())
	{
		BoundASC->OnAnyGameplayEffectRemovedDelegate().Remove(RemovalHandle);
	}
	RemovalHandle.Reset();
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

void UPlayerVitalsWidget::ClearVitals()
{
	SetVisibility(ESlateVisibility::Collapsed);
	if (HealthFill && HealthValue)
	{
		HealthFill->SetPercent(0.f);
		HealthValue->SetText(FText::GetEmpty());
	}
	RefreshSkills();
}

void UPlayerVitalsWidget::HandleChoicesChanged(int32 Pending)
{
	RefreshSkills();
}

void UPlayerVitalsWidget::SetSlotState(UTextBlock* Label, bool bEquipped, int32 Seconds)
{
	if (!Label) return;
	const FText State = !bEquipped ? LockedText : Seconds > 0 ? FText::AsNumber(Seconds) : ReadyText;
	if (!Label->GetText().EqualTo(State))
	{
		Label->SetText(State);
	}
}

void UPlayerVitalsWidget::RefreshSkills()
{
	UWorld* World = GetWorld();
	if (World) World->GetTimerManager().ClearTimer(CooldownTimer);

	UAbilitySystemComponent* ASC = BoundASC.Get();
	const UGrowthComponent* Growth = GrowthSource.Get();
	UTextBlock* Labels[] = {SlotState0, SlotState1, SlotState2, SlotState3};
	float NextUpdate = MAX_flt;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
	{
		int32 Rank = 0;
		const auto Handle = Growth ? Growth->GetEquippedSkillHandle(Index, Rank) : FGameplayAbilitySpecHandle();
		const auto* Spec = ASC && Handle.IsValid() ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
		// 활성화 경로와 동일하게 소유자, 강화 단계, 제거 상태를 검증한다.
		if (!Spec || !IsValid(Spec->Ability) || Spec->SourceObject.Get() != Growth ||
			Spec->PendingRemove || Spec->RemoveAfterActivation || Rank <= 0 || Spec->Level != Rank)
		{
			SetSlotState(Labels[Index], false, 0);
			continue;
		}
		// 캐릭터별 인스턴스에 설정된 태그를 읽는다. 인스턴스가 없을 때만 기본값을 쓴다.
		const UGameplayAbility* Ability = Spec->GetPrimaryInstance();
		if (!IsValid(Ability)) Ability = Spec->Ability.Get();
		float Remaining = Ability && ASC->AbilityActorInfo.IsValid()
			? Ability->GetCooldownTimeRemaining(ASC->AbilityActorInfo.Get()) : 0.f;
		if (!FMath::IsFinite(Remaining) || Remaining < 0.f) Remaining = 0.f;
		const int32 Seconds = FMath::CeilToInt(Remaining);
		SetSlotState(Labels[Index], Ability != nullptr, Seconds);
		// 표시할 정수가 바뀌는 가장 가까운 시점만 예약한다. 대기 상태에서는 타이머가 없다.
		if (Seconds > 0) NextUpdate = FMath::Min(NextUpdate, Remaining - (Seconds - 1));
	}
	if (World && NextUpdate < MAX_flt)
	{
		World->GetTimerManager().SetTimer(CooldownTimer, this, &ThisClass::RefreshSkills,
			FMath::Max(NextUpdate, .02f), false);
	}
}
