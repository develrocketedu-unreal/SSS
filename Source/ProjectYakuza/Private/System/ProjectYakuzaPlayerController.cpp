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
#include "Growth/UI/PlayerHUDComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "ProjectYakuza.h"
#include "UObject/UObjectGlobals.h"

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

	if (!InputSubsystem->HasMappingContext(DefaultMappingContext))
	{
		InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
		MovementInputSubsystem = InputSubsystem;
	}
}

void AProjectYakuzaPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveMovementInput();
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
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = MovementInputSubsystem.Get())
	{
		InputSubsystem->RemoveMappingContext(DefaultMappingContext);
	}

	MovementInputComponent.Reset();
	MovementInputSubsystem.Reset();
}

AProjectYakuzaPlayerController::AProjectYakuzaPlayerController()
{
	CreateDefaultSubobject<UPlayerHUDComponent>(TEXT("PlayerHUD"));
}
