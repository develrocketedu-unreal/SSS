#include "AbilitySystem/Abilities/GA_BasicFire.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameplayEffect.h"
#include "Character/EnemyCharacter.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Combat/Targeting/TargetingComponent.h"
#include "Growth/GrowthComponent.h"
#include "Growth/WeaponModTypes.h"
#include "ProjectYakuza.h"

UGA_BasicFire::UGA_BasicFire()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ProjectGameplayTags::Ability_Attack_BasicFire);
	
	SetAssetTags(AssetTags);
	
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Stunned);
}

void UGA_BasicFire::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	APlayerController* PlayerController = ActorInfo ? ActorInfo->PlayerController.Get() : nullptr;
	AProjectYakuzaCharacter* Character = Cast<AProjectYakuzaCharacter>(AvatarActor);
	UWorld* World = IsValid(AvatarActor) ? AvatarActor->GetWorld() : nullptr;
	
	if (!IsValid(ASC)
		|| !IsValid(Character)
		|| !IsValid(AvatarActor)
		|| !IsValid(PlayerController)
		|| !PlayerController->IsLocalController()
		|| !World
		|| !World->GetSubsystem<UProjectileSubsystem>())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		
		return;
	}
	
	UTargetingComponent* Targeting = Character->GetTargetingComponent();
	
	if (!IsValid(Targeting) || !ASC->HasAttributeSetForAttribute(UBaseAttributeSet::GetAttackSpeedAttribute()))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);

		return;
	}
	
	// 무기 개조 적용 전 투사체의 최대 이동 거리를 계산한다.
	const float MaxTravelDistance = ProjectileSpeed * ProjectileLifeTime;

	// 성장 컴포넌트가 없거나 무기 개조 계산에 실패한 경우에도
	// 기존 기본 공격 탐색 반경을 사용할 수 있도록 보관한다.
	float SearchRadius = FMath::Min(TargetSearchRadius, MaxTravelDistance);
	
	
	if (!DamageEffectClass
		|| !FMath::IsFinite(ProjectileDamage)
		|| ProjectileDamage <= 0.0f
		|| !FMath::IsFinite(ProjectileSpeed)
		|| ProjectileSpeed <= 0.0f
		|| !FMath::IsFinite(ProjectileLifeTime)
		|| ProjectileLifeTime <= 0.0f
		|| !FMath::IsFinite(TargetSearchRadius)
		|| TargetSearchRadius <= 0.0f
		|| !FMath::IsFinite(MaxTravelDistance)
		|| !FMath::IsFinite(SearchRadius)
		|| SearchRadius <= 0.0f
		|| !FMath::IsFinite(ProjectileCollisionRadius)
		|| ProjectileCollisionRadius <= 0.0f)
	{
		UE_LOG(
			LogProjectYakuza,
			Error,
			TEXT("BasicFire has invalid damage settings."));

		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);

		return;
	}
	
	// 플레이어가 보유한 무기 개조 증강의 최종 수치를 조회한다.
	// 기존 발사 처리와 동일하게 GrowthComponent의 캐시를 재사용한다.
	UGrowthComponent* Growth = AvatarActor->FindComponentByClass<UGrowthComponent>();

	if (IsValid(Growth))
	{
		const FWeaponMods WeaponMods = Growth->GetWeaponMods();

		// 사거리 증강을 반영한 최종 탐색 반경을 계산한다.
		// 계산 실패 시 기존 SearchRadius가 유지되므로
		// 잘못된 증강 데이터가 기본 공격 전체를 중단시키지 않는다.
		TryCalculateSearchRadius(WeaponMods, TargetSearchRadius, MaxTravelDistance, SearchRadius);
	}

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		
		return;
	}
	
	if (!IsActive())
	{
		return;
	}
	
	if (!Targeting->StartTargeting(
		SearchRadius,
		ProjectileCollisionRadius,
		bRequireClearShot))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);

		return;
	}
	
	BoundTargeting = Targeting;
	
	BoundASC = ASC;
	AttackWorld = World;
	
	AttackSpeedChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(
		UBaseAttributeSet::GetAttackSpeedAttribute())
		.AddUObject(this, &UGA_BasicFire::OnAttackSpeedChanged);
	
	// 기본 공격이 활성화된 동안 무기 개조 변경 이벤트를 수신한다.
	// 기존 공격속도 변경 이벤트와 동일하게 핸들을 보관한다.
	if (IsValid(Growth) && !WeaponModsChangedHandle.IsValid())
	{
		BoundGrowth = Growth;

		WeaponModsChangedHandle = Growth->OnWeaponModsChanged.AddUObject(this, &UGA_BasicFire::OnWeaponModsChanged);
	}

	FireAndScheduleNext();
}

void UGA_BasicFire::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	StopAttackLoop();
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_BasicFire::FireAndScheduleNext()
{
	if (!IsActive())
	{
		return;
	}
	
	UAbilitySystemComponent* ASC = BoundASC.Get();
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	
	if (!IsValid(ASC) || !IsValid(AvatarActor) || !AttackWorld.IsValid())
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(), 
			ActorInfo,
			GetCurrentActivationInfo(), 
			false, 
			true);
		
		return;
	}
	
	const bool bIsDead = 
		ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead) 
	|| ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()) <= 0.0;
	
	if (bIsDead)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			ActorInfo,
			GetCurrentActivationInfo(),
			false,
			true);
		
		return;
	}
	
	const bool bIsStunned =  ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Stunned);
	
	if (!bIsStunned && FireProjectile())
	{
		OnProjectileFired(GetAttackInterval());
	}
	
	ScheduleNextAttack();
}

bool UGA_BasicFire::FireProjectile()
{
	UWorld* World = AttackWorld.Get();
	
	if (!World)
	{
		return false;
	}
	
	UProjectileSubsystem* ProjectileSubsystem = World->GetSubsystem<UProjectileSubsystem>();
	
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	
	if (!ProjectileSubsystem || !ActorInfo)
	{
		return false;
	}
	
	AActor* AvatarActor = ActorInfo->AvatarActor.Get();
	
	if (!IsValid(AvatarActor))
	{
		return false;
	}
	
	FVector SpawnPosition;
	FVector FireDirection;
	
	if (!CalculateAimDirection(SpawnPosition, FireDirection))
	{
		return false;
	}
	
	FProjectileSpawnParams Params;
	
	Params.SourceActor = AvatarActor;
	Params.Position = SpawnPosition;
	Params.Direction = FireDirection;

	Params.Speed = ProjectileSpeed;
	Params.LifeTime = ProjectileLifeTime;
	Params.CollisionRadius = ProjectileCollisionRadius;
	
	Params.Damage = ProjectileDamage;
	Params.DamageEffectClass = DamageEffectClass;

	// 기존 타기팅 및 기본 공격 설정을 유지하고
	// 무기 개조 적용과 실제 투사체 생성을 위임한다.
	return FireWithWeaponMods(ProjectileSubsystem, Params);
}

bool UGA_BasicFire::TryCalculateSearchRadius(const FWeaponMods& WeaponMods, float BaseSearchRadius,
	float BaseTravelDistance, float& OutSearchRadius)
{
	// 기존 기본 공격의 탐색 반경에 사거리 배율을 적용한다.
	float ModifiedSearchRadius = 0.0f;

	if (!WeaponMods.TryCalculateRange(BaseSearchRadius, ModifiedSearchRadius))
	{
		return false;
	}

	// 투사체 최대 이동 거리에도 동일한 사거리 배율을 적용한다.
	// 탄속 배율은 사거리 계산에 직접 관여하지 않는다.
	float ModifiedTravelDistance = 0.0f;

	if (!WeaponMods.TryCalculateRange(BaseTravelDistance, ModifiedTravelDistance))
	{
		return false;
	}

	// 투사체가 도달할 수 있는 범위 안에서만 적을 탐색한다.
	// 두 계산이 모두 성공한 경우에만 출력값을 갱신한다.
	OutSearchRadius = FMath::Min(ModifiedSearchRadius, ModifiedTravelDistance);

	return true;
}

bool UGA_BasicFire::FireWithWeaponMods(UProjectileSubsystem* ProjectileSubsystem, const FProjectileSpawnParams& Params)
{
	// 발사 처리에 필요한 객체를 먼저 검증한다.
	if (!IsValid(ProjectileSubsystem) || !IsValid(Params.SourceActor))
	{
		return false;
	}

	// 플레이어가 보유한 무기 개조 증강의 최종 수치를 조회한다.
	// 개별 증강 데이터는 매 발사마다 다시 계산하지 않고
	// GrowthComponent에서 관리하는 캐시를 재사용한다.
	const UGrowthComponent* Growth = Params.SourceActor->FindComponentByClass<UGrowthComponent>();

	// 성장 컴포넌트가 없는 캐릭터도
	// 기존 기본 공격을 정상적으로 사용할 수 있도록 한다.
	if (!IsValid(Growth))
	{
		return ProjectileSubsystem->SpawnProjectile(Params);
	}

	const FWeaponMods WeaponMods = Growth->GetWeaponMods();

	// 기본 투사체 데이터에 무기 개조 수치를 적용한다.
	// 피해량, 탄속, 사거리 및 충돌 반경을 계산하며
	// 발사 주체와 GameplayEffect 설정은 그대로 유지한다.
	FProjectileSpawnParams ModifiedParams;

	if (!WeaponMods.TryApplyToProjectile(Params, ModifiedParams))
	{
		// 잘못된 무기 개조 데이터로 인해
		// 플레이어의 기본 공격 전체가 중단되는 것을 방지한다.
		return ProjectileSubsystem->SpawnProjectile(Params);
	}

	// 단일 탄환은 별도의 방향 배열을 생성하지 않고
	// 기존 조준 방향과 개조된 투사체 수치를 사용한다.
	if (WeaponMods.ExtraProjectiles == 0)
	{
		return ProjectileSubsystem->SpawnProjectile(ModifiedParams);
	}

	// 추가 탄환 수와 확산각을 기준으로
	// 각 투사체의 발사 방향을 계산한다.
	TArray<FVector> FireDirections;

	if (!WeaponMods.TryBuildFireDirections(Params.Direction, FireDirections))
	{
		// 발사 방향 계산 실패 시 부분적으로 적용된 개조 수치를
		// 사용하지 않고 기존 기본 공격으로 복귀한다.
		return ProjectileSubsystem->SpawnProjectile(Params);
	}

	// 전체 무기 개조 피해 배율이 적용된 공통 피해량을 보관한다.
	// 이전 탄환의 계산 결과가 다음 탄환에 누적 적용되는 것을 방지한다.
	const float CommonDamage = ModifiedParams.Damage;

	// 각 발사 방향에 대응하는 최종 피해량을 임시 보관한다.
	// 일반적인 다중 발사에서는 별도의 힙 할당이 발생하지 않도록
	// 최대 8개의 피해량을 인라인 저장한다.
	TArray<float, TInlineAllocator<8>> ProjectileDamages;

	ProjectileDamages.Reserve(FireDirections.Num());

	// 실제 투사체를 생성하기 전에 모든 탄환의 피해량을 계산한다.
	// 계산 도중 실패하더라도 개조 탄환이 일부만 발사되거나
	// 기본 공격이 중복 발사되지 않도록 한다.
	for (int32 Index = 0; Index < FireDirections.Num(); ++Index)
	{
		float ProjectileDamage = 0.0f;

		// 기존 발사 방향 배열의 인덱스에 맞춰
		// 기본 탄환과 추가 탄환의 최종 피해량을 계산한다.
		if (!WeaponMods.TryGetProjectileDamage(Index, CommonDamage, ProjectileDamage))
		{
			// 아직 실제 투사체가 생성되지 않은 상태이므로
			// 기존 기본 공격으로 안전하게 복귀할 수 있다.
			return ProjectileSubsystem->SpawnProjectile(Params);
		}

		// 모든 계산이 성공한 이후 실제 발사 단계에서 사용한다.
		ProjectileDamages.Add(ProjectileDamage);
	}

	// 하나 이상의 투사체가 정상적으로 생성되었는지 기록한다.
	bool bFiredAny = false;

	// 모든 방향 및 피해량 계산이 완료된 이후에만
	// 실제 투사체 생성을 시작한다.
	for (int32 Index = 0; Index < FireDirections.Num(); ++Index)
	{
		// 기존 공통 발사 설정을 재사용하고
		// 개별 탄환의 발사 방향과 피해량만 변경한다.
		ModifiedParams.Direction = FireDirections[Index];
		ModifiedParams.Damage = ProjectileDamages[Index];

		// 일부 투사체 생성에 실패하더라도
		// 나머지 투사체의 발사는 계속 시도한다.
		// 실제 생성 단계에서는 중복 발사를 방지하기 위해
		// 기본 공격으로 다시 복귀하지 않는다.
		if (ProjectileSubsystem->SpawnProjectile(ModifiedParams))
		{
			bFiredAny = true;
		}
	}

	// 다중 발사도 한 번의 기본 공격으로 처리한다.
	// 공격 연출 및 다음 공격 예약은 기존 공격 루프에서 담당한다.
	return bFiredAny;
}

bool UGA_BasicFire::CalculateAimDirection(FVector& OutPosition, FVector& OutDirection) const
{
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();

	if (!ActorInfo)
	{
		return false;
	}

	AActor* AvatarActor = ActorInfo->AvatarActor.Get();

	UTargetingComponent* Targeting = BoundTargeting.Get();

	if (!IsValid(AvatarActor) || !IsValid(Targeting))
	{
		return false;
	}

	FVector Point;
	// 적의 구현 방식과 관계없이 발사 시점에 확인한 월드 위치로 방향을 계산한다.
	if (!Targeting->GetTargetForShot(Point))
	{
		return false;
	}

	OutPosition = AvatarActor->GetActorLocation();
	OutDirection = (Point - OutPosition).GetSafeNormal();

	return !OutDirection.IsNearlyZero() && !OutDirection.ContainsNaN();
}

float UGA_BasicFire::GetAttackInterval() const
{
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	
	if (!ASC)
	{
		return 0.0f;
	}

	const float AttackSpeed = ASC->GetNumericAttribute(UBaseAttributeSet::GetAttackSpeedAttribute());
	
	if (!FMath::IsFinite(AttackSpeed) || AttackSpeed <= 0.0f)
	{
		return 0.0f;
	}
	
	return 1.0f / AttackSpeed;
}

void UGA_BasicFire::ScheduleNextAttack()
{
	if (!IsActive())
	{
		return;
	}
	
	UWorld* World = AttackWorld.Get();
	
	const float AttackInterval = GetAttackInterval();
	
	if (!World || AttackInterval <= 0.0f)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			GetCurrentActorInfo(),
			GetCurrentActivationInfo(),
			false,
			true);

		return;
	}
	
	ScheduledInterval = AttackInterval;

	World->GetTimerManager().SetTimer(
		AttackTimerHandle,
		this,
		&UGA_BasicFire::FireAndScheduleNext,
		AttackInterval,
		false);
}

void UGA_BasicFire::OnAttackSpeedChanged(const FOnAttributeChangeData& ChangeData)
{
	if (!IsActive())
	{
		return;
	}
	
	UWorld* World = AttackWorld.Get();
	
	if (!World || ScheduledInterval <= 0.0f)
	{
		return;
	}
	
	FTimerManager& TimerManager = World->GetTimerManager();
	
	const float RemainingTime = TimerManager.GetTimerRemaining(AttackTimerHandle);
	
	if (RemainingTime < 0.0f)
	{
		return;
	}
	
	if (FMath::IsNearlyEqual(ChangeData.OldValue, ChangeData.NewValue))
	{
		return;
	}
	
	const float NewInterval = GetAttackInterval();
	
	if (NewInterval <= 0.0f)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			GetCurrentActorInfo(),
			GetCurrentActivationInfo(),
			false,
			true);

		return;
	}
	
	const float RemainingRatio = FMath::Clamp(RemainingTime / ScheduledInterval, 0.0f, 1.0f);
	const float NewRemainingTime = NewInterval * RemainingRatio;
	
	ScheduledInterval = NewInterval;
	
	TimerManager.SetTimer(
		AttackTimerHandle,
		this,
		&UGA_BasicFire::FireAndScheduleNext,
		NewInterval,
		false,
		FMath::Max(NewRemainingTime, 0.001f));
}

void UGA_BasicFire::OnWeaponModsChanged()
{
	// 기본 공격이 종료된 이후에는 갱신을 처리하지 않는다.
	if (!IsActive())
	{
		return;
	}

	UGrowthComponent* Growth = BoundGrowth.Get();
	UTargetingComponent* Targeting = BoundTargeting.Get();

	// 캐릭터 제거 또는 컴포넌트 해제 상황을 방어한다.
	if (!IsValid(Growth) || !IsValid(Targeting))
	{
		return;
	}

	// 증강 적용이 완료된 최신 무기 개조 캐시를 조회한다.
	const FWeaponMods WeaponMods = Growth->GetWeaponMods();

	// 기본 공격 활성화 시점과 동일한 사거리 계산을 사용한다.
	const float MaxTravelDistance = ProjectileSpeed * ProjectileLifeTime;

	// 개조 계산 실패 시 기존 기본 공격의 탐색 반경을 사용한다.
	float SearchRadius = FMath::Min(TargetSearchRadius, MaxTravelDistance);

	TryCalculateSearchRadius(WeaponMods, TargetSearchRadius,
		MaxTravelDistance, SearchRadius);

	// 공격을 재시작하지 않고 현재 탐색 반경만 갱신한다.
	Targeting->UpdateSearchRadius(SearchRadius);
}

void UGA_BasicFire::StopAttackLoop()
{
	// 기본 공격 종료 이후 무기 개조 이벤트가 전달되지 않도록
	// 등록했던 성장 컴포넌트에서 델리게이트를 해제한다.
	if (UGrowthComponent* Growth = BoundGrowth.Get())
	{
		if (WeaponModsChangedHandle.IsValid())
		{
			Growth->OnWeaponModsChanged.Remove(WeaponModsChangedHandle);
		}
	}

	// 컴포넌트가 먼저 제거된 경우에도 핸들과 참조는 초기화한다.
	WeaponModsChangedHandle.Reset();
	BoundGrowth.Reset();

	if (UTargetingComponent* Targeting = BoundTargeting.Get())
	{
		Targeting->StopTargeting();
	}

	BoundTargeting.Reset();
	
	if (UWorld* World = AttackWorld.Get())
	{
		World->GetTimerManager().ClearTimer(AttackTimerHandle);
	}
	
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		if (AttackSpeedChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(
				UBaseAttributeSet::GetAttackSpeedAttribute())
			.Remove(AttackSpeedChangedHandle);
		}
	}
	
	AttackTimerHandle.Invalidate();
	AttackSpeedChangedHandle.Reset();
	
	BoundASC.Reset();
	AttackWorld.Reset();
	
	ScheduledInterval = 0.0f;
}
