#include "Character/DodgeTrailComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

UDodgeTrailComponent::UDodgeTrailComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UDodgeTrailComponent::StartTrail(USkeletalMeshComponent* Mesh, const FDodgeTrailSettings& Settings, float Distance)
{
	if (!IsValid(Mesh) || !Mesh->GetSkinnedAsset() || !Settings.Material || Settings.Count <= 0
		|| Settings.Lifetime <= 0.f || Settings.Opacity <= 0.f || Distance <= 0.f)
	{
		DestroyComponent();
		return;
	}
	Source = Mesh;
	Trail = Settings;
	Spacing = Distance / Trail.Count;
	LastSample = Mesh->GetComponentLocation();
	Capture(LastSample);
}

void UDodgeTrailComponent::Capture(const FVector& Location)
{
	USkeletalMeshComponent* Mesh = Source.Get();
	UPoseableMeshComponent* Pose = NewObject<UPoseableMeshComponent>(GetOwner());
	Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pose->SetGenerateOverlapEvents(false);
	Pose->SetCanEverAffectNavigation(false);
	Pose->SetCastShadow(false);
	Pose->SetSkinnedAssetAndUpdate(Mesh->GetSkinnedAsset());
	FTransform Transform = Mesh->GetComponentTransform();
	Transform.SetLocation(Location);
	Pose->SetWorldTransform(Transform);

	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Trail.Material, Pose);
	const float Alpha = float(Captured) / FMath::Max(1, Trail.Count - 1);
	Material->SetVectorParameterValue(TEXT("TrailTint"), FLinearColor::LerpUsingHSV(Trail.StartTint, Trail.EndTint, Alpha));
	Material->SetScalarParameterValue(TEXT("TrailOpacity"), Trail.Opacity);
	for (int32 Slot = 0; Slot < Pose->GetNumMaterials(); ++Slot)
	{
		Pose->SetMaterial(Slot, Material);
	}

	// 월드에 고정하고 등록 후 뼈 배열이 초기화된 시점에 포즈만 복사한다.
	Pose->RegisterComponent();
	Pose->CopyPoseFromSkeletalComponent(Mesh);
	Pose->RefreshBoneTransforms();
	Snapshots.Add(FSnapshot{Pose, Material, GetWorld()->GetTimeSeconds()});
	++Captured;
}

void UDodgeTrailComponent::SamplePath()
{
	if (!Source.IsValid() || !Source->GetSkinnedAsset() || Captured >= Trail.Count)
	{
		return;
	}
	// 프레임이 길면 지나온 구간을 나누고, 충돌로 멈추면 같은 위치에 중첩하지 않는다.
	const FVector Delta = Source->GetComponentLocation() - LastSample;
	const double Length = Delta.Size2D();
	if (Length < Spacing)
	{
		return;
	}
	const FVector Step = Delta * (Spacing / Length);
	for (double Remaining = Length; Remaining >= Spacing && Captured < Trail.Count; Remaining -= Spacing)
	{
		LastSample += Step;
		Capture(LastSample);
	}
}

void UDodgeTrailComponent::StopTrail()
{
	SamplePath();
	Source.Reset();
}

void UDodgeTrailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	SamplePath();
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Snapshots.Num() - 1; Index >= 0; --Index)
	{
		const FSnapshot& Snapshot = Snapshots[Index];
		const float Remaining = 1.f - float((Now - Snapshot.CreatedAt) / Trail.Lifetime);
		if (Remaining > 0.f && Snapshot.Material.IsValid() && Snapshot.Pose.IsValid())
		{
			Snapshot.Material->SetScalarParameterValue(TEXT("TrailOpacity"), Trail.Opacity * Remaining);
		}
		else
		{
			if (Snapshot.Pose.IsValid())
			{
				Snapshot.Pose->DestroyComponent();
			}
			Snapshots.RemoveAtSwap(Index);
		}
	}
	if (!Source.IsValid() && Snapshots.IsEmpty())
	{
		DestroyComponent();
	}
}

void UDodgeTrailComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const FSnapshot& Snapshot : Snapshots)
	{
		if (Snapshot.Pose.IsValid())
		{
			Snapshot.Pose->DestroyComponent();
		}
	}
	Snapshots.Reset();
	Super::EndPlay(Reason);
}
