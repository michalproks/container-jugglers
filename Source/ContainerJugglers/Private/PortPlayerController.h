#pragma once

#include "GameFramework/PlayerController.h"
#include "PortPlayerController.generated.h"

UCLASS()
class APortPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APortPlayerController();

	void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

protected:
	void BeginPlay() override;
	void SetupInputComponent() override;
	void PlayerTick(float DeltaSeconds) override;

private:
	void ChangeZoom(float Steps);
	void ZoomIn();
	void ZoomOut();
	template <int32 Speed>
	void SelectSimulationSpeed();
	void ToggleSimulationPause();
	void RestartSimulation();

	FVector Focus = FVector(7500.0, -950.0, 0.0);
	float Yaw = -80.f;
	float Pitch = -55.f;
	float OrbitDistance = 26500.f;
	float TargetYaw = Yaw;
	float TargetPitch = Pitch;
	float TargetOrbitDistance = OrbitDistance;
};
