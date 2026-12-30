#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DodgeTrailComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

USTRUCT(BlueprintType)
struct FDodgeTrailSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category="Trail")
	TObjectPtr<UMaterialInterface> Material;

	/** 정상 거리 기준 잔상 수. 0이면 비활성화한다. */
	UPROPERTY(EditDefaultsOnly, Category="Trail", meta=(ClampMin="0", ClampMax="16"))
	int32 Count = 5;

	UPROPERTY(EditDefaultsOnly, Category="Trail", meta=(ClampMin="0.01", Units="s"))
	float Lifetime = 0.32f;

	UPROPERTY(EditDefaultsOnly, Category="Trail", meta=(ClampMin="0", ClampMax="1"))
	float Opacity = 0.62f;

	UPROPERTY(EditDefaultsOnly, Category="Trail", meta=(HideAlphaChannel))
	FLinearColor StartTint = FLinearColor(0.02f, 1.f, 0.55f);

	UPROPERTY(EditDefaultsOnly, Category="Trail", meta=(HideAlphaChannel))
	FLinearColor EndTint = FLinearColor(0.55f, 0.04f, 1.f);
};

/** 한 번의 회피에서 남긴 포즈가 모두 사라지면 함께 제거된다. */
UCLASS(Transient)
class UDodgeTrailComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDodgeTrailComponent();
	void StartTrail(USkeletalMeshComponent* Mesh, const FDodgeTrailSettings& Settings, float Distance);
	void StopTrail();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FSnapshot
	{
		TWeakObjectPtr<UPoseableMeshComponent> Pose;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		double CreatedAt;
	};

	void SamplePath();
	void Capture(const FVector& Location);

	UPROPERTY(Transient)
	FDodgeTrailSettings Trail;

	TWeakObjectPtr<USkeletalMeshComponent> Source;
	TArray<FSnapshot> Snapshots;
	FVector LastSample = FVector::ZeroVector;
	double Spacing = 0.;
	int32 Captured = 0;
};
