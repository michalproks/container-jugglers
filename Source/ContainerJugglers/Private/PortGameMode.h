#pragma once

#include "GameFramework/GameModeBase.h"
#include "PortSimulation.h"
#include "QuaySimulation.h"
#include "PortGameMode.generated.h"

class APortScene;
class AQuayScene;

UCLASS()
class APortGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APortGameMode();

	const ContainerJugglers::FPortSnapshot& GetSnapshot() const { return Simulation.GetSnapshot(); }
	const ContainerJugglers::FQuaySnapshot& GetQuaySnapshot() const { return QuaySimulation.GetSnapshot(); }
	bool IsPlaybackFinished() const;
	bool IsSimulationPaused() const { return bSimulationPaused; }
	int32 GetSimulationSpeed() const { return SimulationSpeed; }
	void SetSimulationSpeed(int32 Speed);
	void ToggleSimulationPaused();
	void RestartSimulation();

protected:
	void BeginPlay() override;
	void Tick(float DeltaSeconds) override;

private:
	ContainerJugglers::FPortSimulation Simulation;
	ContainerJugglers::FQuaySimulation QuaySimulation;
	int32 SimulationSpeed = 1;
	bool bSimulationPaused = false;

	UPROPERTY()
	TObjectPtr<APortScene> Scene;

	UPROPERTY()
	TObjectPtr<AQuayScene> QuayScene;
};
