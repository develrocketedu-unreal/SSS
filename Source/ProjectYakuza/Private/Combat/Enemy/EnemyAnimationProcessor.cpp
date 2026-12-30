#include "Combat/Enemy/EnemyAnimationProcessor.h"

#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "MassExecutionContext.h"

#include "Animation/AnimSequenceTransformProviderData.h"
#include "Combat/Wave/StageWaveData.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "MassExecutor.h"
#include "MassProcessingContext.h"
#include "MassRepresentationAnimationProcessor.h"
#include "MassRepresentationFragments.h"
#include "MassUpdateSkinnedMeshProcessor.h"
#include "MassVisualizationComponent.h"
#include "MassVisualizer.h"

int32 UMassEnemySubsystem::RegisterVisual(const FMassEnemyDefinition& Def)
{
	// 일반 적의 갱신을 별도로 묶어 다른 Mass 시스템이 대기 중인 변환까지 함께 반영하지 않도록 한다.
	if (!Visualizer.IsValid())
	{
		Visualizer = GetWorld()->SpawnActor<AMassVisualizer>();
		if (!Visualizer.IsValid())
		{
			return INDEX_NONE;
		}
	}

	FSkinnedMeshInstanceVisualizationDesc Desc;
	Desc.bUseTransformOffset = true;
	Desc.TransformOffset = Def.MeshOffset;
	auto& Entry = Desc.Meshes.AddDefaulted_GetRef();
	Entry.Asset = Def.Mesh;
	Entry.TransformProvider = Def.MovementProvider;
	Entry.bCastShadows = Def.bCastInstanceShadows;
	Entry.AnimationMinScreenSize = Def.AnimationMinScreenSize;
	return Visualizer->GetVisualizationComponent().FindOrAddSkinnedMeshInstanceVisualDesc(Desc).ToIndex();
}

void UMassEnemySubsystem::UpdateInstances(float DeltaTime)
{
	if (!Visualizer.IsValid())
	{
		return;
	}
	auto& Visuals = Visualizer->GetVisualizationComponent();
	AttackLayerWeights.Reset();
	Visuals.BeginVisualChanges();
	{
		UE::Mass::FProcessingContext Context(*Manager, DeltaTime);
		UE::Mass::Executor::Run(*Animation, Context);
	}
	Visuals.EndVisualChanges();
	// UE 5.9의 Mass 배치는 생략된 수동 레이어의 가중치를 0으로 만든다.
	// 같은 시퀀스를 다시 재생할 때는 위치만 바뀌므로 개체별 가중치도 명시적으로 복원한다.
	if (!AttackLayerWeights.IsEmpty())
	{
		TInlineComponentArray<UInstancedSkinnedMeshComponent*> Components(Visualizer.Get());
		for (UInstancedSkinnedMeshComponent* Component : Components)
		{
			auto* Provider = Cast<UAnimSequenceTransformProviderDataInstance>(Component->GetTransformProvider());
			const auto* Shared = Visuals.GetSharedDataForInstancedSkinnedMeshComponent(Component);
			if (!Shared || !Provider || Provider->GetNumLayers() <= FMassEnemyDefinition::AttackLayer)
			{
				continue;
			}
			const auto& Tracks = Shared->GetEntityToTrackMap();
			for (const auto& Update : AttackLayerWeights)
			{
				const auto Id = Tracks.FindId(Update.Entity);
				if (Id.IsValid())
				{
					Provider->SetLayerWeight(Tracks.GetByElementId(Id).Value, FMassEnemyDefinition::AttackLayer, Update.Weight);
				}
			}
		}
	}
	bPendingRemoval = false;
}

UEnemyAnimationProcessor::UEnemyAnimationProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = false;
	bRequiresGameThreadExecution = true;
}

void UEnemyAnimationProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	Query.AddRequirement<FEnemySimulationFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassRepresentationAnimationFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassRepresentationAnimationBlendSpaceLayersFragment>(EMassFragmentAccess::ReadWrite);
}

void UEnemyAnimationProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	auto& System = *Context.GetWorld()->GetSubsystem<UMassEnemySubsystem>();
	auto Infos = System.Visualizer->GetVisualizationComponent().GetMutableInstanceVisualInfos();
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		const auto Enemies = Chunk.GetFragmentView<FEnemySimulationFragment>();
		const auto Base = Chunk.GetFragmentView<FMassRepresentationAnimationFragment>();
		auto Layers = Chunk.GetMutableFragmentView<FMassRepresentationAnimationBlendSpaceLayersFragment>();
		for (int32 I = 0; I < Chunk.GetNumEntities(); ++I)
		{
			const auto Entity = Chunk.GetEntity(I);
			const auto& Enemy = Enemies[I];
			auto* Item = System.Active.Find(Entity);
			if (!Item || Enemy.Health <= 0 || !Infos.IsValidIndex(Item->VisualIndex))
			{
				continue;
			}

			// 레이어 0은 기본 자세, 레이어 1은 실제 평면 속도(cm/s)를 쓴다.
			// 군집에 막혔을 때는 설정된 최고 속도와 관계없이 대기 자세로 돌아간다.
			auto& Movement = Layers[I].BlendSpaceLayers;
			const bool bFirstFrame = Movement.IsEmpty();
			if (bFirstFrame)
			{
				Movement.AddDefaulted_GetRef().LayerIndex = 1;
				// 첫 프레임은 이전 위치가 없으므로 스폰 위치에서 시작한다.
				Item->Previous = Enemy.Transform;
			}
			Movement[0].Data.BlendPosition.X = static_cast<float>(Enemy.Velocity.Size2D());
			// 이동 레이어는 계속 진행하고 공격 중에만 수동 레이어를 덮어쓴다.
			FTransform Display = Enemy.Transform;
			FMassRepresentationAnimationManualLayersFragment Manual;
			float Position = 0.f;
			float Weight = 0.f;
			const bool bAttacking = Item->Playback.Sample(Context.GetDeltaTimeSeconds(), Position, Weight);
			if (bAttacking)
			{
				auto& Layer = Manual.ManualLayers.AddDefaulted_GetRef();
				Layer.LayerIndex = FMassEnemyDefinition::AttackLayer;
				Layer.Data.SequenceIndex = Item->Playback.SequenceIndex;
				Layer.Data.Position = Position;
				Layer.Data.LoopMode = EAnimSequenceTrackLoopMode::Clamp;
				Display.SetRotation(FRotator(0., Item->Playback.FacingYaw, 0.).Quaternion());
			}
			if (bFirstFrame || bAttacking)
			{
				System.AttackLayerWeights.Add({Entity, Weight});
			}
			auto& Info = Infos[Item->VisualIndex];
			UMassUpdateInstancedSkinnedMeshProcessor::UpdateMeshTransform(
				Entity, Info, Display, Item->Previous, 0.f);
			UMassConsumeInstancedSkinnedMeshAnimationProcessor::UpdateMeshAnimation(
				Entity, Info, Base[I], &Layers[I], bAttacking ? &Manual : nullptr, 0.f);
			Item->Previous = Display;
		}
	});
}
