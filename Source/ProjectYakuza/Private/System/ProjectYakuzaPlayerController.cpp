// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "System/ProjectYakuzaPlayerController.h"

#include "AITypes.h"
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

namespace
{
	constexpr double MoveUpdateIntervalSeconds = 0.10;
	constexpr double MoveDestinationToleranceCm = 10.0;
}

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
		MoveAction, ETriggerEvent::Started, this, &AProjectYakuzaPlayerController::ResetMoveUpdateTime).GetHandle();
	MovementBindingHandle = EnhancedInput->BindAction(
		MoveAction, ETriggerEvent::Triggered, this, &AProjectYakuzaPlayerController::Move).GetHandle();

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

void AProjectYakuzaPlayerController::ResetMoveUpdateTime()
{
	NextMoveUpdateTime = 0.0;
}

void AProjectYakuzaPlayerController::Move(const FInputActionValue& Value)
{
	if (!Value.Get<bool>() || !GetPawn() || IsMoveInputIgnored())
	{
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
		PathFollowing->RequestMove(FAIMoveRequest(Destination), Result.Path);
	}
}

void AProjectYakuzaPlayerController::RemoveMovementInput()
{
	if (UEnhancedInputComponent* EnhancedInput = MovementInputComponent.Get())
	{
		EnhancedInput->RemoveBindingByHandle(MovementStartBindingHandle);
		EnhancedInput->RemoveBindingByHandle(MovementBindingHandle);
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = MovementInputSubsystem.Get())
	{
		InputSubsystem->RemoveMappingContext(DefaultMappingContext);
	}

	MovementInputComponent.Reset();
	MovementInputSubsystem.Reset();
}
