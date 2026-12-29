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

			// 레이어 0은 기본 자세, 레이어 1은 실제 평면 속도(cm/s)를 쓴다.
			// 군집에 막혔을 때는 설정된 최고 속도와 관계없이 대기 자세로 돌아간다.
			auto& Movement = Layers[I].BlendSpaceLayers;
			if (Movement.IsEmpty())
			{
				Movement.AddDefaulted_GetRef().LayerIndex = 1;
				// 첫 프레임은 이전 위치가 없으므로 스폰 위치에서 시작한다.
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
