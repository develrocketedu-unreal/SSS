// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "System/ProjectYakuzaPlayerController.h"

#include "AITypes.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "NavMesh/RecastNavMesh.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "ProjectYakuza.h"
#include "UObject/UObjectGlobals.h"
#include "Growth/GrowthComponent.h"
#include "Combat/Targeting/AimIndicator.h"

void AProjectYakuzaPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	RemoveMovementInput();

	if (!IsLocalPlayerController())
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());

	if (!EnhancedInput || !InputSubsystem)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("'%s' requires an Enhanced Input component and a local player subsystem for movement."), *GetNameSafe(this));
		return;
	}

	if (!DefaultMappingContext || !MoveAction || MoveAction->ValueType != EInputActionValueType::Boolean)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Set Default Mapping Context and a Boolean Move Action in the Class Defaults of '%s'."), *GetNameSafe(GetClass()));
		return;
	}

	MovementInputComponent = EnhancedInput;
	MovementStartBindingHandle = EnhancedInput->BindAction(
		MoveAction, ETriggerEvent::Started, this, &AProjectYakuzaPlayerController::OnMoveStarted).GetHandle();
	MovementBindingHandle = EnhancedInput->BindAction(
		MoveAction, ETriggerEvent::Triggered, this, &AProjectYakuzaPlayerController::Move).GetHandle();

	if (DodgeAction && DodgeAction->ValueType == EInputActionValueType::Boolean)
	{
		DodgeBindingHandle = EnhancedInput->BindAction(
			DodgeAction, ETriggerEvent::Started, this, &AProjectYakuzaPlayerController::Dodge).GetHandle();
	}

	// QWER 입력 액션을 성장 시스템의 슬롯 순서에 맞춰 구성한다.
	const UInputAction* SkillActions[] =
	{
		SkillQAction.Get(),
		SkillWAction.Get(),
		SkillEAction.Get(),
		SkillRAction.Get()
	};

	// 동일한 입력 처리 함수에 슬롯 인덱스를 전달한다.
	for (int32 SlotIndex = 0; SlotIndex < UE_ARRAY_COUNT(SkillActions); ++SlotIndex)
	{
		const UInputAction* Action = SkillActions[SlotIndex];

		// 아직 설정되지 않은 액션은 건너뛴다.
		// 기존 이동 및 회피 입력에는 영향을 주지 않는다.
		if (!IsValid(Action))
		{
			continue;
		}

		// 액티브 스킬은 버튼 입력 방식만 허용한다.
		if (Action->ValueType != EInputActionValueType::Boolean)
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Active skill action must be Boolean: %s"), *GetNameSafe(Action));

			continue;
		}

		// 버튼을 누르는 순간 한 번만 발동을 요청한다.
		// 입력을 유지하는 동안 매 프레임 실행되는 것을 방지한다.
		const uint32 BindingHandle = EnhancedInput->BindAction(Action, ETriggerEvent::Started,
			this, &AProjectYakuzaPlayerController::OnActiveSkillPressed, SlotIndex).GetHandle();

		ActiveSkillBindingHandles.Add(BindingHandle);
	}

	// 조준 확정 액션이 설정된 경우에만 바인딩한다.
	// 에셋 설정 전에도 기존 이동 및 QWER 입력은 유지한다.
	if (IsValid(SkillConfirmAction))
	{
		if (SkillConfirmAction->ValueType == EInputActionValueType::Boolean)
		{
			// 좌클릭을 누르는 순간 한 번만 확정을 요청한다.
			// 버튼 유지에 의한 연속 발동을 방지한다.
			const uint32 ConfirmBindingHandle = EnhancedInput->BindAction(SkillConfirmAction, ETriggerEvent::Started,
				this, &AProjectYakuzaPlayerController::OnSkillConfirmPressed).GetHandle();

			// 기존 QWER 바인딩 해제 구조를 함께 사용한다.
			ActiveSkillBindingHandles.Add(ConfirmBindingHandle);
		}
		else
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Skill confirm action must be Boolean: %s"),
				*GetNameSafe(SkillConfirmAction));
		}
	}

	if (!InputSubsystem->HasMappingContext(DefaultMappingContext))
	{
		InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
		MovementInputSubsystem = InputSubsystem;
	}
}

AAimIndicator* AProjectYakuzaPlayerController::GetOrCreateAimIndicator()
{
	// 조준 범위는 해당 플레이어의 화면에서만 사용한다.
	if (!IsLocalController())
	{
		return nullptr;
	}

	// 조종 중인 캐릭터가 없는 상태에서는 생성하지 않는다.
	if (!IsValid(GetPawn()))
	{
		return nullptr;
	}

	// 이미 생성된 Actor가 정상적으로 존재하면 재사용한다.
	if (IsValid(AimIndicator.Get()))
	{
		return AimIndicator.Get();
	}

	UWorld* World = GetWorld();

	// 월드 종료 과정에서 새로운 Actor가 생성되는 것을 방지한다.
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;

	// 표시 Actor의 소유자는 로컬 PlayerController다.
	SpawnParams.Owner = this;

	// 조준 표시는 물리 충돌이나 생성 위치의 영향을 받지 않는다.
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 실행 중에만 사용하는 표시 객체다.
	SpawnParams.ObjectFlags |= RF_Transient;

	AimIndicator = World->SpawnActor<AAimIndicator>(AAimIndicator::StaticClass(),
		FTransform::Identity, SpawnParams);

	return AimIndicator.Get();
}

void AProjectYakuzaPlayerController::DestroyAimIndicator()
{
	// Destroy 과정에서 발생할 수 있는 재진입에 대비하여
	// 소유 참조를 먼저 해제한다.
	AAimIndicator* Indicator = AimIndicator.Get();

	AimIndicator = nullptr;

	// 이미 제거된 Actor에 대한 중복 Destroy를 방지한다.
	if (IsValid(Indicator))
	{
		Indicator->Destroy();
	}
}

void AProjectYakuzaPlayerController::SetPawn(APawn* InPawn)
{
	// 동일한 Pawn이 다시 지정될 때는 기존 표시 Actor를 유지한다.
	if (GetPawn() != InPawn)
	{
		DestroyAimIndicator();
	}

	// 엔진의 기존 Pawn 설정 절차를 유지한다.
	Super::SetPawn(InPawn);
}

void AProjectYakuzaPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 기존 이동 및 스킬 입력 바인딩을 해제한다.
	RemoveMovementInput();

	// 로컬 플레이어가 소유하던 표시 Actor를 정리한다.
	DestroyAimIndicator();

	Super::EndPlay(EndPlayReason);
}

void AProjectYakuzaPlayerController::OnMoveStarted()
{
	NextMoveUpdateTime = 0.0;
	PathSteeringYaw.Reset();
	bSmoothPathTurn = false;
}

void AProjectYakuzaPlayerController::Dodge()
{
	AProjectYakuzaCharacter* PlayerAvatar = Cast<AProjectYakuzaCharacter>(GetPawn());
	if (PlayerAvatar && !IsMoveInputIgnored())
	{
		PlayerAvatar->GetAbilitySystemComponent()->TryActivateAbilitiesByTag(
			FGameplayTagContainer(ProjectGameplayTags::Ability_Dodge), false);
	}
}

void AProjectYakuzaPlayerController::OnActiveSkillPressed(int32 SlotIndex)
{
	// 현재 컨트롤러가 조작하는 캐릭터를 조회한다.
	// 캐릭터 교체 이후에도 이전 캐릭터의 스킬이 실행되지 않도록 한다.
	APawn* ControlledPawn = GetPawn();

	if (!IsValid(ControlledPawn))
	{
		return;
	}

	// 공용 플레이어 캐릭터에 이미 존재하는
	// GrowthComponent를 재사용한다.
	UGrowthComponent* Growth = ControlledPawn->FindComponentByClass<UGrowthComponent>();

	if (!IsValid(Growth))
	{
		return;
	}

	// 조준 상태에 따른 신규 발동 및 동일 슬롯 취소 처리는
	// GrowthComponent에 위임한다.
	Growth->HandleActiveSkillInput(SlotIndex);
}

void AProjectYakuzaPlayerController::OnSkillConfirmPressed()
{
	// 현재 컨트롤러가 조작하는 캐릭터를 조회한다.
	APawn* ControlledPawn = GetPawn();

	if (!IsValid(ControlledPawn))
	{
		return;
	}

	// 기존 플레이어 캐릭터의 성장 컴포넌트를 재사용한다.
	UGrowthComponent* Growth = ControlledPawn->FindComponentByClass<UGrowthComponent>();

	if (!IsValid(Growth))
	{
		return;
	}

	// 조준 상태 및 스킬 실행 여부는 성장 시스템에서 판단한다.
	Growth->ConfirmActiveSkillAim();
}

void AProjectYakuzaPlayerController::Move(const FInputActionValue& Value)
{
	if (!Value.Get<bool>() || !GetPawn() || IsMoveInputIgnored())
	{
		return;
	}

	// 홀드를 유지한 경우에만 회피 후 다음 Triggered에서 새 경로를 요청한다.
	const AProjectYakuzaCharacter* PlayerAvatar = Cast<AProjectYakuzaCharacter>(GetPawn());
	if (PlayerAvatar && PlayerAvatar->GetAbilitySystemComponent()->HasMatchingGameplayTag(ProjectGameplayTags::State_Dodging))
	{
		OnMoveStarted();
		return;
	}

	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (Now < NextMoveUpdateTime)
	{
		return;
	}
	NextMoveUpdateTime = Now + MoveUpdateIntervalSeconds;

	FHitResult Hit;
	if (!GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_Visibility), true, Hit))
	{
		return;
	}

	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Navigation)
	{
		return;
	}

	const FVector Start = GetNavAgentLocation();
	const ANavigationData* NavData = Navigation->GetNavDataForProps(GetNavAgentPropertiesRef(), Start);
	if (const ARecastNavMesh* RecastNavMesh = Cast<ARecastNavMesh>(NavData); RecastNavMesh && !RecastNavMesh->HasValidNavmesh())
	{
		NavData = nullptr;
	}

	FVector Destination = Hit.ImpactPoint;
	if (NavData)
	{
		FNavLocation ProjectedDestination;
		if (!Navigation->ProjectPointToNavigation(Destination, ProjectedDestination, INVALID_NAVEXTENT, NavData))
		{
			return;
		}
		Destination = ProjectedDestination.Location;
	}

	// Levels without a navmesh use a straight path and still respect pawn collision.
	const ANavigationData* PathData = NavData ? NavData : Navigation->GetAbstractNavData();
	if (!PathData)
	{
		return;
	}

	UPathFollowingComponent* PathFollowing = FindComponentByClass<UPathFollowingComponent>();
	if (!PathFollowing)
	{
		PathFollowing = NewObject<UPathFollowingComponent>(this);
		PathFollowing->RegisterComponentWithWorld(World);
		PathFollowing->Initialize();
		PathFollowing->PostProcessMove.BindUObject(this, &AProjectYakuzaPlayerController::SmoothPathSteering);
	}

	if (!PathFollowing->IsPathFollowingAllowed())
	{
		return;
	}

	const EPathFollowingStatus::Type Status = PathFollowing->GetStatus();
	if (PathFollowing->HasReached(Destination, EPathFollowingReachMode::OverlapAgent))
	{
		if (Status != EPathFollowingStatus::Idle)
		{
			PathFollowing->RequestMoveWithImmediateFinish(EPathFollowingResult::Success);
		}
		return;
	}

	if (Status == EPathFollowingStatus::Moving
		&& FVector::DistSquared(PathFollowing->GetPathDestination(), Destination) <= FMath::Square(MoveDestinationToleranceCm))
	{
		return;
	}

	FPathFindingQuery Query(this, *PathData, Start, Destination);
	Query.SetAllowPartialPaths(false);
	const FPathFindingResult Result = Navigation->FindPathSync(Query);
	if (Result.IsSuccessful())
	{
		const FAIRequestID RequestId = PathFollowing->RequestMove(FAIMoveRequest(Destination), Result.Path);
		if (RequestId.IsValid())
		{
			// Keep the previous steering angle when a held click replaces an active path.
			bSmoothPathTurn = Status == EPathFollowingStatus::Moving && PathSteeringYaw.IsSet();
		}
	}
}

void AProjectYakuzaPlayerController::SmoothPathSteering(UPathFollowingComponent* PathFollowing, FVector& MoveInput)
{
	const double HorizontalMagnitude = MoveInput.Size2D();
	if (HorizontalMagnitude <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}

	const double TargetYaw = FMath::RadiansToDegrees(FMath::Atan2(MoveInput.Y, MoveInput.X));
	const double CurrentYaw = PathSteeringYaw.Get(TargetYaw);
	const double YawDelta = FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw);
	if (!bSmoothPathTurn || PathTurnSmoothingSeconds <= 0.0 || FMath::Abs(YawDelta) <= PathTurnToleranceDegrees)
	{
		PathSteeringYaw = TargetYaw;
		bSmoothPathTurn = false;
		return;
	}

	const double DeltaSeconds = PathFollowing->GetWorld()->GetDeltaSeconds();
	const double TurnAlpha = 1.0 - FMath::Exp(-DeltaSeconds / PathTurnSmoothingSeconds);
	PathSteeringYaw = FRotator::NormalizeAxis(CurrentYaw + YawDelta * TurnAlpha);

	// Retain the path follower's input strength for acceleration and braking.
	const FVector Heading = FRotator(0.0, PathSteeringYaw.GetValue(), 0.0).Vector();
	MoveInput.X = Heading.X * HorizontalMagnitude;
	MoveInput.Y = Heading.Y * HorizontalMagnitude;
}

void AProjectYakuzaPlayerController::RemoveMovementInput()
{
	if (UEnhancedInputComponent* EnhancedInput = MovementInputComponent.Get())
	{
		EnhancedInput->RemoveBindingByHandle(MovementStartBindingHandle);
		EnhancedInput->RemoveBindingByHandle(MovementBindingHandle);
		if (DodgeBindingHandle)
		{
			EnhancedInput->RemoveBindingByHandle(DodgeBindingHandle);
			DodgeBindingHandle = 0;
		}

		// 기존 액티브 스킬 입력 바인딩을 제거한다.
		// 입력 컴포넌트 재설정 시 중복 발동을 방지한다.
		for (const uint32 BindingHandle : ActiveSkillBindingHandles)
		{
			EnhancedInput->RemoveBindingByHandle(BindingHandle);
		}
	}

	// 이전 입력 컴포넌트가 이미 제거된 경우에도
	// 저장된 바인딩 핸들은 반드시 초기화한다.
	ActiveSkillBindingHandles.Reset();

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = MovementInputSubsystem.Get())
	{
		InputSubsystem->RemoveMappingContext(DefaultMappingContext);
	}

	MovementInputComponent.Reset();
	MovementInputSubsystem.Reset();
}
