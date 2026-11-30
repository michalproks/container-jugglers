#include "PortGameMode.h"

#include "Engine/World.h"
#include "PortHUD.h"
#include "PortPlayerController.h"
#include "PortScene.h"
#include "QuayScene.h"
#include "RailScene.h"
#include "SharedWorldLayout.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogContainerJugglers, Log, All);

namespace
{
	static_assert(ContainerJugglers::SharedWorldLayout::QuayOffsetX + ContainerJugglers::QuayLayout::MinX
		== ContainerJugglers::SharedWorldLayout::MinX);
	static_assert(ContainerJugglers::SharedWorldLayout::QuayOffsetX + ContainerJugglers::QuayLayout::MaxX
		== ContainerJugglers::SharedWorldLayout::MaxX);
	static_assert(ContainerJugglers::SharedWorldLayout::QuayOffsetY + ContainerJugglers::QuayLayout::MinY
		== ContainerJugglers::SharedWorldLayout::MinY);
	static_assert(ContainerJugglers::SharedWorldLayout::QuayOffsetY + ContainerJugglers::QuayLayout::MaxY
		== -1.5f * ContainerJugglers::SharedWorldLayout::DistrictDepth);
	static_assert(ContainerJugglers::SharedWorldLayout::QuayOffsetY + ContainerJugglers::QuayLayout::WaterEdgeY
		== ContainerJugglers::SharedWorldLayout::WaterEdgeY);
	static_assert(ContainerJugglers::SharedWorldLayout::RailOffsetY + ContainerJugglers::RailLayout::MinY
		>= 1.5f * ContainerJugglers::SharedWorldLayout::DistrictDepth);
	static_assert(ContainerJugglers::SharedWorldLayout::RailOffsetY + ContainerJugglers::RailLayout::MaxY
		<= ContainerJugglers::SharedWorldLayout::MaxY);

	void CreateSharedTerrain(UWorld& World)
	{
		using namespace ContainerJugglers::SharedWorldLayout;
		AActor* Terrain = World.SpawnActor<AActor>();
		if (!ensure(Terrain))
		{
			return;
		}
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Terrain, TEXT("SharedTerrain"));
		Terrain->SetRootComponent(Mesh);
		Terrain->AddInstanceComponent(Mesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);

		TArray<FVector> Vertices;
		TArray<int32> Indices;
		TArray<FVector> Normals;
		TArray<FLinearColor> Colors;
		TArray<FProcMeshTangent> Tangents;
		const auto AddSurface = [&](float FirstY, float LastY, float Z, const FLinearColor& Color)
		{
			const int32 Start = Vertices.Num();
			for (const FVector& Point : {FVector(MinX, FirstY, Z), FVector(MaxX, FirstY, Z),
				FVector(MaxX, LastY, Z), FVector(MinX, LastY, Z)})
			{
				Vertices.Add(Point);
				Normals.Add(FVector::UpVector);
				Colors.Add(Color);
				Tangents.Add(FProcMeshTangent(FVector::ForwardVector, false));
			}
			Indices.Append({Start, Start + 2, Start + 1, Start, Start + 3, Start + 2});
		};
		AddSurface(WaterEdgeY, MaxY, -2.f, FLinearColor(0.17f, 0.23f, 0.28f));
		AddSurface(MinY, WaterEdgeY, 9.f, FLinearColor(0.025f, 0.16f, 0.24f));
		Mesh->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, Colors, Tangents, false);
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial")))
		{
			Mesh->SetMaterial(0, Material);
		}
		Mesh->RegisterComponent();
	}
}

APortGameMode::APortGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	PlayerControllerClass = APortPlayerController::StaticClass();
	HUDClass = APortHUD::StaticClass();
}

void APortGameMode::BeginPlay()
{
	Super::BeginPlay();
	CreateSharedTerrain(*GetWorld());
	Scene = GetWorld()->SpawnActor<APortScene>(ContainerJugglers::SharedWorldLayout::TruckOffset(), FRotator::ZeroRotator);
	if (ensureMsgf(Scene, TEXT("Failed to spawn the procedural port scene")))
	{
		Scene->InitializeScene();
		Scene->Present(GetSnapshot());
		UE_LOG(LogContainerJugglers, Display, TEXT("Procedural port initialized; truck scenario started."));
	}
	QuayScene = GetWorld()->SpawnActor<AQuayScene>(ContainerJugglers::SharedWorldLayout::QuayOffset(), FRotator::ZeroRotator);
	if (ensureMsgf(QuayScene, TEXT("Failed to spawn the procedural quay scene")))
	{
		QuayScene->InitializeScene();
		QuayScene->Present(GetQuaySnapshot());
		UE_LOG(LogContainerJugglers, Display, TEXT("Procedural quay initialized; ship call started."));
	}
	RailScene = GetWorld()->SpawnActor<ARailScene>(ContainerJugglers::SharedWorldLayout::RailOffset(), FRotator::ZeroRotator);
	if (ensureMsgf(RailScene, TEXT("Failed to spawn the procedural rail scene")))
	{
		RailScene->InitializeScene();
		RailScene->Present(GetRailSnapshot());
		UE_LOG(LogContainerJugglers, Display, TEXT("Procedural rail yard initialized; train call started."));
	}
}

bool APortGameMode::IsPlaybackFinished() const
{
	return GetSnapshot().Job == ContainerJugglers::EJob::Complete
		&& (GetQuaySnapshot().Phase == ContainerJugglers::EQuayCallPhase::Complete || GetQuaySnapshot().bFaulted)
		&& (GetRailSnapshot().Phase == ContainerJugglers::ERailCallPhase::Complete || GetRailSnapshot().bFaulted);
}

void APortGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bSimulationPaused)
	{
		return;
	}
	const float SimulationDelta = DeltaSeconds * SimulationSpeed;
	if (GetSnapshot().Job != ContainerJugglers::EJob::Complete)
	{
		Simulation.Advance(SimulationDelta);
		if (Scene)
		{
			Scene->Present(GetSnapshot());
		}
		if (GetSnapshot().Job == ContainerJugglers::EJob::Complete)
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Truck scenario complete; holding the final yard state."));
		}
	}
	if (GetQuaySnapshot().Phase != ContainerJugglers::EQuayCallPhase::Complete && !GetQuaySnapshot().bFaulted)
	{
		QuaySimulation.Advance(SimulationDelta);
		if (QuayScene)
		{
			QuayScene->Present(GetQuaySnapshot());
		}
		if (GetQuaySnapshot().Phase == ContainerJugglers::EQuayCallPhase::Complete)
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Ship call complete; holding the final quay yard state."));
		}
	}
	if (GetRailSnapshot().Phase != ContainerJugglers::ERailCallPhase::Complete && !GetRailSnapshot().bFaulted)
	{
		RailSimulation.Advance(SimulationDelta);
		if (RailScene)
		{
			RailScene->Present(GetRailSnapshot());
		}
		if (GetRailSnapshot().bFaulted)
		{
			UE_LOG(LogContainerJugglers, Error, TEXT("Rail yard scenario faulted; holding the last yard state."));
		}
		else if (GetRailSnapshot().Phase == ContainerJugglers::ERailCallPhase::Complete)
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Rail yard scenario complete; holding the final yard state."));
		}
	}
}

void APortGameMode::SetSimulationSpeed(int32 Speed)
{
	if (!IsPlaybackFinished())
	{
		SimulationSpeed = Speed;
		bSimulationPaused = false;
		UE_LOG(LogContainerJugglers, Display, TEXT("Simulation speed set to %dx."), SimulationSpeed);
	}
}

void APortGameMode::ToggleSimulationPaused()
{
	if (!IsPlaybackFinished())
	{
		bSimulationPaused = !bSimulationPaused;
		if (bSimulationPaused)
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Simulation paused."));
		}
		else
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Simulation resumed at %dx."), SimulationSpeed);
		}
	}
}

void APortGameMode::RestartSimulation()
{
	Simulation.Reset();
	QuaySimulation.Reset();
	RailSimulation.Reset();
	SimulationSpeed = 1;
	bSimulationPaused = false;
	UE_LOG(LogContainerJugglers, Display, TEXT("All three scenarios restarted."));
	if (Scene)
	{
		Scene->Present(GetSnapshot());
	}
	if (QuayScene)
	{
		QuayScene->Present(GetQuaySnapshot());
	}
	if (RailScene)
	{
		RailScene->Present(GetRailSnapshot());
	}
}
