#include "AbilitySystem/Abilities/GA_FireRound.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Curves/RealCurve.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameplayEffect.h"
#include "Growth/WeaponModTypes.h"
#include "NativeGameplayTags.h"
#include "ProjectYakuza.h"

// 화염탄의 재사용 대기시간을 구분하는 전용 태그.
// 기존 공용 쿨다운 GameplayEffect에서 사용한다.
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Cooldown_FireRound, "Cooldown.FireRound");

UGA_FireRound::UGA_FireRound()
{
	// 시전자의 위치를 중심으로
	// 마우스 방향을 따라가는 부채꼴 조준을 사용한다.
	AimConfig.Shape = ESkillAimShape::Cone;
	AimConfig.Origin = ESkillAimOrigin::Caster;

	// 기존 조준 표시 테스트에서 사용한 사거리와 확산각.
	// 실제 밸런스 수치는 자식 BP에서 조정할 수 있다.
	AimConfig.Range = FScalableFloat(800.0f);
	AimConfig.Angle = FScalableFloat(60.0f);
}

UProjectileSubsystem* UGA_FireRound::TryPrepareShot(
	const FSkillAimResult& AimResult, FProjectileSpawnParams& OutParams) const
{
	// 현재 스킬을 실행 중인 GAS 정보를 조회한다.
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();

	if (!ActorInfo)
	{
		return nullptr;
	}

	// 실제 투사체의 발사 주체가 되는 캐릭터.
	AActor* Avatar = ActorInfo->AvatarActor.Get();

	if (!IsValid(Avatar))
	{
		return nullptr;
	}

	// 기존 투사체 피해 처리는 발사자의
	// IAbilitySystemInterface를 통해 ASC를 조회한다.
	const IAbilitySystemInterface* SourceInterface = Cast<IAbilitySystemInterface>(Avatar);

	if (!SourceInterface || !IsValid(SourceInterface->GetAbilitySystemComponent()))
	{
		return nullptr;
	}

	UWorld* World = Avatar->GetWorld();

	if (!IsValid(World) || World->bIsTearingDown)
	{
		return nullptr;
	}

	// 기존 월드 단위 투사체 시스템을 재사용한다.
	UProjectileSubsystem* ProjectileSubsystem = World->GetSubsystem<UProjectileSubsystem>();

	if (!IsValid(ProjectileSubsystem) || !ProjectileSubsystem->IsInitialized())
	{
		return nullptr;
	}

	// 현재 AbilitySpec과 조준 설정이
	// 실제 실행 가능한 상태인지 다시 확인한다.
	FSkillAimValues AimValues{};

	if (!TryEvaluateAimValues(CurrentSpecHandle, ActorInfo, AimValues))
	{
		return nullptr;
	}

	// 화염탄은 시전자 중심 부채꼴로만 발사한다.
	// 최초 구현에서는 조준 도중 강화되더라도
	// 표시와 발사 각도가 달라지지 않도록 고정 각도를 사용한다.
	if (AimValues.Shape != ESkillAimShape::Cone || AimValues.Origin != ESkillAimOrigin::Caster ||
		!AimConfig.Angle.IsStatic())
	{
		return nullptr;
	}

	// 확정된 조준 결과를 검사한다.
	if (AimResult.Origin.ContainsNaN() || AimResult.Direction.ContainsNaN() || AimResult.Direction.IsNearlyZero() ||
		!FMath::IsFinite(AimResult.Distance) || AimResult.Distance <= 0.0f)
	{
		return nullptr;
	}

	// 기존 다중 발사 방향 계산이 지원하는 범위를 사용한다.
	if (ProjectileCount < 1 || ProjectileCount > 64)
	{
		return nullptr;
	}

	// 투사체 생성에 필요한 설정을 검사한다.
	if (!DamageEffectClass || !FMath::IsFinite(ProjectileSpeed) || ProjectileSpeed <= 0.0f ||
		!FMath::IsFinite(ProjectileCollisionRadius) || ProjectileCollisionRadius <= 0.0f)
	{
		return nullptr;
	}

	// GrowthComponent가 갱신한 AbilitySpec의
	// 강화 단계를 그대로 사용한다.
	const int32 Rank = GetAbilityLevel();

	float Damage = 0.0f;
	const FRealCurve* EvaluatedCurve = nullptr;

	// 잘못된 CurveTable 또는 RowName도 차단한다.
	if (!DamagePerRound.EvaluateCurveAtLevel(Damage, EvaluatedCurve, static_cast<float>(Rank),
		TEXT("UGA_FireRound::TryPrepareShot"), false) || !FMath::IsFinite(Damage) || Damage <= 0.0f)
	{
		return nullptr;
	}

	// 조준 표시의 사거리와 실제 투사체 이동 거리를 일치시킨다.
	const float LifeTime = AimResult.Distance / ProjectileSpeed;

	if (!FMath::IsFinite(LifeTime) || LifeTime <= 0.0f)
	{
		return nullptr;
	}

	// 조준 원점은 캐릭터 발 위치이므로
	// 투사체는 기존 기본 공격과 같은 높이에서 생성한다.
	FVector SpawnPosition = AimResult.Origin;
	SpawnPosition.Z = Avatar->GetActorLocation().Z;

	if (SpawnPosition.ContainsNaN())
	{
		return nullptr;
	}

	// 모든 검사가 성공한 이후 발사 데이터를 구성한다.
	FProjectileSpawnParams Params{};

	Params.SourceActor = Avatar;
	Params.Position = SpawnPosition;
	Params.Direction = AimResult.Direction;

	Params.Speed = ProjectileSpeed;
	Params.LifeTime = LifeTime;
	Params.CollisionRadius = ProjectileCollisionRadius;

	Params.Damage = Damage;
	Params.DamageEffectClass = DamageEffectClass;

	// 최초 화염탄은 관통하지 않는다.
	Params.PierceCount = 0;

	OutParams = Params;

	return ProjectileSubsystem;
}

bool UGA_FireRound::CanExecuteSkill(const FSkillAimResult& AimResult) const
{
	FProjectileSpawnParams Params{};

	// 실제 투사체를 생성하지 않고
	// 발사에 필요한 데이터와 시스템만 검사한다.
	//
	// 실패하면 부모 클래스가 CommitAbility 이전에
	// 시전을 취소하므로 쿨다운이 소비되지 않는다.
	return TryPrepareShot(AimResult, Params) != nullptr;
}

void UGA_FireRound::ExecuteSkill(const FSkillAimResult& AimResult)
{
	FProjectileSpawnParams Params{};

	// GAS 커밋 과정에서 캐릭터나 월드 상태가
	// 변경되었을 가능성을 고려하여 다시 조회한다.
	UProjectileSubsystem* ProjectileSubsystem = TryPrepareShot(AimResult, Params);

	if (!ProjectileSubsystem)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("[FireRound] Failed to prepare shot after commit."));

		return;
	}

	// 기존 무기 개조 시스템의 방향 계산 기능만 재사용한다.
	// 플레이어가 보유한 기본 공격 개조 수치는 적용하지 않는다.
	FWeaponMods Spread{};

	// 기존 계산 함수는 기본 탄환 1발을 포함하므로
	// 추가 탄환 수에는 전체 발사 수에서 1을 뺀 값을 전달한다.
	Spread.ExtraProjectiles = ProjectileCount - 1;

	// 조준 데칼과 동일한 전체 확산각을 사용한다.
	Spread.SpreadAngle = AimConfig.Angle.GetValueChecked();

	TArray<FVector> FireDirections;

	// 기존 다중 발사 계산을 재사용하여
	// 부채꼴 내부에 탄환 방향을 균등하게 배치한다.
	if (!Spread.TryBuildFireDirections(AimResult.Direction, FireDirections))
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("[FireRound] Failed to calculate fire directions."));

		return;
	}

	int32 SpawnedCount = 0;

	// 모든 탄환은 독립적인 투사체로 생성한다.
	// 동일 대상에게 여러 발이 명중할 수 있다.
	for (const FVector& Direction : FireDirections)
	{
		Params.Direction = Direction;

		if (ProjectileSubsystem->SpawnProjectile(Params))
		{
			++SpawnedCount;
		}
	}

	// 일부 탄환 생성에 실패하더라도 전체 발사를 재시도하지 않는다.
	// 이미 생성된 탄환이 중복 발사되는 것을 방지한다.
	if (SpawnedCount != FireDirections.Num())
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("[FireRound] Spawned=%d/%d"), SpawnedCount, FireDirections.Num());
	}

	// PIE 및 자동화 테스트에서 실제 발사 결과를 확인한다.
	UE_LOG(LogProjectYakuza, Log, TEXT("[FireRound] Rank=%d | Spawned=%d | ")
		TEXT("Damage=%.2f | Range=%.2f | Angle=%.2f"), GetAbilityLevel(),
		SpawnedCount, Params.Damage, AimResult.Distance, Spread.SpreadAngle);
}
