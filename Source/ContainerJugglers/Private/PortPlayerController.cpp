#include "PortPlayerController.h"

#include "Camera/CameraTypes.h"
#include "Components/InputComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "PortGameMode.h"

namespace
{
	constexpr float OrbitSpeed = 75.f;
	constexpr float DragSensitivity = 0.25f;
	constexpr float MinPitch = -75.f;
	constexpr float MaxPitch = -15.f;
	constexpr float MinOrthoWidth = 2000.f;
	constexpr float MaxOrthoWidth = 11000.f;
}

APortPlayerController::APortPlayerController()
{
	bAutoManageActiveCameraTarget = false;
}

void APortPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		SetViewTarget(this);
		FInputModeGameOnly InputMode;
		InputMode.SetConsumeCaptureMouseDown(false);
		SetInputMode(InputMode);
	}
}

void APortPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &APortPlayerController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &APortPlayerController::ZoomOut);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &APortPlayerController::ToggleSimulationPause);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &APortPlayerController::RestartSimulation);
}

void APortPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!PlayerInput)
	{
		return;
	}

	const auto KeyAxis = [this](const FKey& Positive, const FKey& Negative)
	{
		return static_cast<float>(IsInputKeyDown(Positive)) - static_cast<float>(IsInputKeyDown(Negative));
	};

	TargetYaw += KeyAxis(EKeys::E, EKeys::Q) * OrbitSpeed * DeltaSeconds;
	if (IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		float MouseX = 0.f;
		float MouseY = 0.f;
		GetInputMouseDelta(MouseX, MouseY);
		TargetYaw += MouseX * DragSensitivity;
		TargetPitch = FMath::Clamp(TargetPitch + MouseY * DragSensitivity, MinPitch, MaxPitch);
	}
	TargetYaw = FMath::UnwindDegrees(TargetYaw);
	ChangeZoom(KeyAxis(EKeys::X, EKeys::Z) * 7.f * DeltaSeconds);

	const float Blend = 1.f - FMath::Exp(-12.f * DeltaSeconds);
	Yaw = FMath::UnwindDegrees(Yaw + FMath::FindDeltaAngleDegrees(Yaw, TargetYaw) * Blend);
	Pitch = FMath::Lerp(Pitch, TargetPitch, Blend);
	OrthoWidth = FMath::Lerp(OrthoWidth, TargetOrthoWidth, Blend);

	const FVector PanForward = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector PanRight(-PanForward.Y, PanForward.X, 0.0);
	const FVector Pan = PanForward * KeyAxis(EKeys::W, EKeys::S) + PanRight * KeyAxis(EKeys::D, EKeys::A);
	Focus += Pan.GetClampedToMaxSize(1.0) * (OrthoWidth * 0.35f * DeltaSeconds);
	Focus.X = FMath::Clamp(Focus.X, -3500.0, 3500.0);
	Focus.Y = FMath::Clamp(Focus.Y, -2200.0, 2200.0);
}

void APortPlayerController::CalcCamera(float, FMinimalViewInfo& OutResult)
{
	OutResult = FMinimalViewInfo();
	OutResult.Rotation = FRotator(Pitch, Yaw, 0.f);
	OutResult.Location = Focus - OutResult.Rotation.Vector() * 8000.0;
	OutResult.ProjectionMode = ECameraProjectionMode::Orthographic;
	OutResult.OrthoWidth = OrthoWidth;
	OutResult.AspectRatio = 16.f / 10.f;
	OutResult.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	// Keep the full port in depth without depending on the renderer's automatic plane placement.
	OutResult.bAutoCalculateOrthoPlanes = false;
	OutResult.bUpdateOrthoPlanes = false;
	OutResult.OrthoNearClipPlane = 10.f;
	OutResult.OrthoFarClipPlane = 18000.f;
}

void APortPlayerController::ChangeZoom(float Steps)
{
	if (Steps != 0.f)
	{
		TargetOrthoWidth = FMath::Clamp(TargetOrthoWidth * FMath::Pow(0.86f, Steps), MinOrthoWidth, MaxOrthoWidth);
	}
}

void APortPlayerController::ZoomIn()
{
	ChangeZoom(1.f);
}

void APortPlayerController::ZoomOut()
{
	ChangeZoom(-1.f);
}

void APortPlayerController::ToggleSimulationPause()
{
	if (APortGameMode* GameMode = GetWorld()->GetAuthGameMode<APortGameMode>())
	{
		GameMode->ToggleSimulationPaused();
	}
}

void APortPlayerController::RestartSimulation()
{
	if (APortGameMode* GameMode = GetWorld()->GetAuthGameMode<APortGameMode>())
	{
		GameMode->RestartSimulation();
	}
}
