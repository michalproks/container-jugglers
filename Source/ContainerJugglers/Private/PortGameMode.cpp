#include "PortGameMode.h"

#include "Engine/World.h"
#include "PortHUD.h"
#include "PortPlayerController.h"
#include "PortScene.h"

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
}

void APortGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSimulationPaused && GetSnapshot().Job != ContainerJugglers::EJob::Complete)
	{
		Simulation.Advance(DeltaSeconds);
		if (Scene)
		{
			Scene->Present(GetSnapshot());
		}
		if (GetSnapshot().Job == ContainerJugglers::EJob::Complete)
		{
			UE_LOG(LogContainerJugglers, Display, TEXT("Truck scenario complete; holding the final yard state."));
		}
	}
}

void APortGameMode::ToggleSimulationPaused()
{
	if (GetSnapshot().Job != ContainerJugglers::EJob::Complete)
	{
		bSimulationPaused = !bSimulationPaused;
		UE_LOG(LogContainerJugglers, Display, TEXT("Simulation %s."), bSimulationPaused ? TEXT("paused") : TEXT("resumed"));
	}
}

void APortGameMode::RestartSimulation()
{
	Simulation.Reset();
	bSimulationPaused = false;
	UE_LOG(LogContainerJugglers, Display, TEXT("Truck scenario restarted."));
	if (Scene)
	{
		Scene->Present(GetSnapshot());
	}
}
