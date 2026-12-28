#include "Character/EnemyCharacter.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AI/EnemyAIController.h"
#include "ProjectYakuza.h"

AEnemyCharacter::AEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	
	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
	
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	
	AIControllerClass = AEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	
	Movement->bOrientRotationToMovement = true;
	Movement->bUseControllerDesiredRotation = false;
	Movement->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	
	Movement->MaxWalkSpeed = 180.0f;
	Movement->MaxAcceleration = 2048.0f;

	Movement->bConstrainToPlane = false;
	
	bCanAffectNavigationGeneration = false;

	GetCapsuleComponent()->SetCanEverAffectNavigation(false);

	GetMesh()->SetCanEverAffectNavigation(false);
}

bool AEnemyCharacter::IsDead() const
{
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();

	return bDeathHandled
		|| (ASC && ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead))
		|| (ASC && ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()) <= 0.0f);
}

void AEnemyCharacter::BeginPlay()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();

	if (IsValid(ASC))
	{
		ASC->InitAbilityActorInfo(this, this);
	}
	
	Super::BeginPlay();
	
	if (!IsValid(ASC))
	{
		UE_LOG(
			LogProjectYakuza,
			Error,
			TEXT("Enemy '%s' has no valid ASC."),
			*GetName());

		return;
	}
	
	HealthChangedHandle =
	   ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
	   .AddUObject(this, &AEnemyCharacter::OnHealthChanged);

	if (ASC->GetNumericAttribute(
		UBaseAttributeSet::GetHealthAttribute()) <= 0.0f)
	{
		HandleDeath();
	}
}

void AEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAbilitySystemComponent* ASC =
		GetAbilitySystemComponent())
	{
		if (HealthChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(
				UBaseAttributeSet::GetHealthAttribute())
				.Remove(HealthChangedHandle);
		}
	}
	
	HealthChangedHandle.Reset();
	
	Super::EndPlay(EndPlayReason);
}

void AEnemyCharacter::HandleDeath()
{
	if (bDeathHandled)
	{
		return;
	}

	bDeathHandled = true;

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AddLooseGameplayTag(ProjectGameplayTags::State_Dead);
		ASC->CancelAllAbilities();
	}
	
	if (AEnemyAIController* EnemyAI = Cast<AEnemyAIController>(GetController()))
	{
		EnemyAI->StopChasing();
	}

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	SetActorEnableCollision(false);

	//서버 권한에서 사망 보상 이벤트를 한번만 실행
	if (HasAuthority())
	{
		// 보상 BP가 액터를 삭제할 수 있어 사망을 먼저 알린다.
		EnemyDeath.Broadcast(this);
		if (IsValid(this))
		{
			OnDeath();
		}
	}

	if (!IsValid(this))
	{
		return;
	}

	UE_LOG(
		LogProjectYakuza,
		Log,
		TEXT("Enemy '%s' died."),
		*GetName());

	SetLifeSpan(0.01f);
}

void AEnemyCharacter::OnHealthChanged(const FOnAttributeChangeData& ChangeData)
{
	UE_LOG(
		LogProjectYakuza,
		Log,
		TEXT("Enemy '%s' Health: %.1f -> %.1f"),
		*GetName(),
		ChangeData.OldValue,
		ChangeData.NewValue);

	if (ChangeData.NewValue <= 0.0f)
	{
		HandleDeath();
	}
}

