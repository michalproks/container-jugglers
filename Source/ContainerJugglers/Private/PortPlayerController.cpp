#include "PortPlayerController.h"

#include "Camera/CameraTypes.h"
#include "Components/InputComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "PortGameMode.h"
#include "SharedWorldLayout.h"

namespace
{
	constexpr float OrbitSpeed = 75.f;
	constexpr float DragSensitivity = 0.25f;
	constexpr float MinPitch = -75.f;
	constexpr float MaxPitch = -15.f;
	constexpr float HorizontalFOV = 55.f;
	constexpr float MinOrbitDistance = 2000.f;
	constexpr float MaxOrbitDistance = 35000.f;
}

APortPlayerController::APortPlayerController()
{
	bAutoManageActiveCameraTarget = false;
	bShowMouseCursor = true;
}

void APortPlayerController::BeginPlay()
{
	Super::BeginPlay();
	Focus = ContainerJugglers::SharedWorldLayout::CameraFocus();
	if (IsLocalController())
	{
		SetViewTarget(this);
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
	}
}

void APortPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &APortPlayerController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &APortPlayerController::ZoomOut);
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &APortPlayerController::SelectSimulationSpeed<1>);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &APortPlayerController::SelectSimulationSpeed<2>);
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &APortPlayerController::SelectSimulationSpeed<4>);
	InputComponent->BindKey(EKeys::Pause, IE_Pressed, this, &APortPlayerController::ToggleSimulationPause);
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

	TargetYaw += KeyAxis(EKeys::Q, EKeys::E) * OrbitSpeed * DeltaSeconds;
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
	OrbitDistance = FMath::Lerp(OrbitDistance, TargetOrbitDistance, Blend);

	const FVector PanForward = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector PanRight(-PanForward.Y, PanForward.X, 0.0);
	const FVector Pan = PanForward * KeyAxis(EKeys::W, EKeys::S) + PanRight * KeyAxis(EKeys::D, EKeys::A);
	Focus += Pan.GetClampedToMaxSize(1.0) * (OrbitDistance * 0.35f * DeltaSeconds);
	Focus.X = FMath::Clamp(Focus.X, static_cast<double>(ContainerJugglers::SharedWorldLayout::MinX),
		static_cast<double>(ContainerJugglers::SharedWorldLayout::MaxX));
	Focus.Y = FMath::Clamp(Focus.Y, static_cast<double>(ContainerJugglers::SharedWorldLayout::MinY),
		static_cast<double>(ContainerJugglers::SharedWorldLayout::MaxY));
}

void APortPlayerController::CalcCamera(float, FMinimalViewInfo& OutResult)
{
	OutResult = FMinimalViewInfo();
	OutResult.Rotation = FRotator(Pitch, Yaw, 0.f);
	OutResult.Location = Focus - OutResult.Rotation.Vector() * OrbitDistance;
	OutResult.ProjectionMode = ECameraProjectionMode::Perspective;
	OutResult.FOV = HorizontalFOV;
	OutResult.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
}

void APortPlayerController::ChangeZoom(float Steps)
{
	if (Steps != 0.f)
	{
		TargetOrbitDistance = FMath::Clamp(TargetOrbitDistance * FMath::Pow(0.86f, Steps),
			MinOrbitDistance, MaxOrbitDistance);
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

template <int32 Speed>
void APortPlayerController::SelectSimulationSpeed()
{
	if (APortGameMode* GameMode = GetWorld()->GetAuthGameMode<APortGameMode>())
	{
		GameMode->SetSimulationSpeed(Speed);
	}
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
