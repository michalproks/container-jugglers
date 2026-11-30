#include "PortGameMode.h"

#include "Engine/World.h"
#include "PortHUD.h"
#include "PortPlayerController.h"
#include "PortScene.h"
#include "QuayScene.h"
#include "RailScene.h"

DEFINE_LOG_CATEGORY_STATIC(LogContainerJugglers, Log, All);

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
	Scene = GetWorld()->SpawnActor<APortScene>();
	if (ensureMsgf(Scene, TEXT("Failed to spawn the procedural port scene")))
	{
		Scene->InitializeScene();
		Scene->Present(GetSnapshot());
		UE_LOG(LogContainerJugglers, Display, TEXT("Procedural port initialized; truck scenario started."));
	}
	QuayScene = GetWorld()->SpawnActor<AQuayScene>();
	if (ensureMsgf(QuayScene, TEXT("Failed to spawn the procedural quay scene")))
	{
		QuayScene->InitializeScene();
		QuayScene->Present(GetQuaySnapshot());
		UE_LOG(LogContainerJugglers, Display, TEXT("Procedural quay initialized; ship call started."));
	}
	RailScene = GetWorld()->SpawnActor<ARailScene>();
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
