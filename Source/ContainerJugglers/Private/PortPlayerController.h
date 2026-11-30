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

	FVector Focus = FVector(0.0, -25.0, 0.0);
	float Yaw = 45.f;
	float Pitch = -35.26439f;
	float OrbitDistance = 6500.f;
	float TargetYaw = Yaw;
	float TargetPitch = Pitch;
	float TargetOrbitDistance = OrbitDistance;
};
