#include "Combat/Enemy/MassEnemySubsystem.h"

#include "Animation/AnimSequenceTransformProviderData.h"
#include "Combat/Wave/StageWaveData.h"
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
	// This world runs chase outside the global Mass phases. Own a separate batch
	// so submitting enemies cannot flush any other system's pending transforms.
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
	Entry.bCastShadows = true;
	Entry.AnimationMinScreenSize = -1.f;
	return Visualizer->GetVisualizationComponent().FindOrAddSkinnedMeshInstanceVisualDesc(Desc).ToIndex();
}

void UMassEnemySubsystem::UpdateInstances(float DeltaTime)
{
	if (!Visualizer.IsValid())
	{
		return;
	}
	auto& Visuals = Visualizer->GetVisualizationComponent();
	Visuals.BeginVisualChanges();
	{
		UE::Mass::FProcessingContext Context(*Manager, DeltaTime);
		UE::Mass::Executor::Run(*Animation, Context);
	}
	Visuals.EndVisualChanges();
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

			// AutoPlay layer 0 supplies the base pose. Layer 1 uses actual planar
			// speed in cm/s, including zero when the crowd blocks movement.
			auto& Movement = Layers[I].BlendSpaceLayers;
			if (Movement.IsEmpty())
			{
				Movement.AddDefaulted_GetRef().LayerIndex = 1;
				Item->Previous = Enemy.Transform;
			}
			Movement[0].Data.BlendPosition.X = static_cast<float>(Enemy.Velocity.Size2D());
			auto& Info = Infos[Item->VisualIndex];
			UMassUpdateInstancedSkinnedMeshProcessor::UpdateMeshTransform(
				Entity, Info, Enemy.Transform, Item->Previous, 0.f);
			UMassConsumeInstancedSkinnedMeshAnimationProcessor::UpdateMeshAnimation(
				Entity, Info, Base[I], &Layers[I], nullptr, 0.f);
			Item->Previous = Enemy.Transform;
		}
	});
}
