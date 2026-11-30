#include "PortHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PortGameMode.h"

namespace
{
	using namespace ContainerJugglers;

	const TCHAR* JobText(EJob Job)
	{
		switch (Job)
		{
		case EJob::Delivery:         return TEXT("Job 1 / 3   Deliver C04");
		case EJob::BuriedPickup:     return TEXT("Job 2 / 3   Retrieve buried C01");
		case EJob::DeliveredPickup:  return TEXT("Job 3 / 3   Pick up C04");
		case EJob::Complete:         return TEXT("All 3 jobs complete");
		}
		return TEXT("No active job");
	}

	const TCHAR* ActionText(EAction Action)
	{
		switch (Action)
		{
		case EAction::AwaitingTruck:   return TEXT("Waiting for truck");
		case EAction::Driving:         return TEXT("Driving to position");
		case EAction::Lifting:         return TEXT("Lifting");
		case EAction::Carrying:        return TEXT("Carrying");
		case EAction::Lowering:        return TEXT("Lowering spreader / cargo");
		case EAction::TruckDeparting:  return TEXT("Truck departing");
		case EAction::Complete:        return TEXT("Operations finished");
		}
		return TEXT("Idle");
	}

	const TCHAR* TruckText(ETruckState State)
	{
		switch (State)
		{
		case ETruckState::Incoming:   return TEXT("Inbound");
		case ETruckState::Queued:     return TEXT("Queued");
		case ETruckState::Advancing:  return TEXT("To bay");
		case ETruckState::AtBay:      return TEXT("At bay");
		case ETruckState::Departing:  return TEXT("Leaving");
		case ETruckState::Gone:       return TEXT("Gone");
		}
		return TEXT("-");
	}

	const TCHAR* QuayPhaseText(const FQuaySnapshot& Quay)
	{
		if (Quay.bFaulted)
		{
			return TEXT("Operations stopped");
		}
		switch (Quay.Phase)
		{
		case EQuayCallPhase::Arriving:  return TEXT("Ship approaching");
		case EQuayCallPhase::Unloading: return TEXT("Unloading imports");
		case EQuayCallPhase::Loading:   return TEXT("Loading exports");
		case EQuayCallPhase::Departing: return TEXT("Ship departing");
		case EQuayCallPhase::Complete:  return TEXT("Ship departed");
		}
		return TEXT("No active call");
	}
}

void APortHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine || Canvas->SizeX <= 0 || Canvas->SizeY <= 0)
	{
		return;
	}

	const APortGameMode* GameMode = GetWorld()->GetAuthGameMode<APortGameMode>();
	if (!GameMode)
	{
		return;
	}

	const FPortSnapshot& Snapshot = GameMode->GetSnapshot();
	const FQuaySnapshot& Quay = GameMode->GetQuaySnapshot();
	const FRailSnapshot& Rail = GameMode->GetRailSnapshot();
	const float Scale = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 800.f);
	constexpr float TextScale = 1.35f;
	UFont* Font = GEngine->GetMediumFont();
	const FLinearColor Panel(0.015f, 0.025f, 0.04f, 0.93f);
	const FLinearColor Ink(0.92f, 0.96f, 1.f);
	const FLinearColor Secondary(0.62f, 0.75f, 0.84f);
	const FLinearColor Accent(0.38f, 0.87f, 0.98f);

	const auto Rect = [this, Scale](FLinearColor Color, float X, float Y, float Width, float Height)
	{
		DrawRect(Color, X * Scale, Y * Scale, Width * Scale, Height * Scale);
	};
	const auto Text = [this, Scale, Font](const FString& Value, FLinearColor Color, float X, float Y)
	{
		DrawText(Value, Color, X * Scale, Y * Scale, Font, TextScale * Scale, false);
	};

	const bool bComplete = GameMode->IsPlaybackFinished();
	const bool bPaused = GameMode->IsSimulationPaused();
	const bool bFaulted = Quay.bFaulted || Rail.bFaulted;
	const FLinearColor StatusColor = bComplete && bFaulted ? FLinearColor(1.f, 0.47f, 0.4f)
		: bComplete ? FLinearColor(0.51f, 0.94f, 0.71f)
		: bPaused ? FLinearColor(1.f, 0.79f, 0.4f) : Accent;
	const FString Status = bComplete ? (bFaulted ? TEXT("STOPPED") : TEXT("COMPLETE")) : bPaused ? TEXT("PAUSED")
		: FString::Printf(TEXT("%dx SPEED"), GameMode->GetSimulationSpeed());

	int32 Queued = 0;
	for (const FTruck& Truck : Snapshot.Trucks)
	{
		Queued += Truck.State == ETruckState::Queued ? 1 : 0;
	}
	FString Action = FString::Printf(TEXT("Action: %s"), ActionText(Snapshot.Action));
	if (Snapshot.HandlingContainer >= 0 && Snapshot.HandlingContainer < ContainerCount)
	{
		Action += FString::Printf(TEXT("  |  C%02d"), Snapshot.HandlingContainer + 1);
	}

	Rect(Panel, 16.f, 16.f, 444.f, 241.f);
	Rect(StatusColor, 16.f, 16.f, 3.f, 241.f);
	DrawText(TEXT("Container Jugglers"), Ink, 32.f * Scale, 25.f * Scale, Font, 1.8f * Scale, false);
	Rect(FLinearColor(0.07f, 0.13f, 0.19f), 346.f, 26.f, 100.f, 27.f);
	float StatusWidth = 0.f;
	float StatusHeight = 0.f;
	GetTextSize(Status, StatusWidth, StatusHeight, Font, TextScale);
	Text(Status, StatusColor, 346.f + (100.f - StatusWidth) * 0.5f, 26.f + (27.f - StatusHeight) * 0.5f);
	Rect(FLinearColor(0.12f, 0.21f, 0.27f), 32.f, 61.f, 412.f, 1.f);
	Text(JobText(Snapshot.Job), Ink, 32.f, 70.f);
	Text(Action, Ink, 32.f, 95.f);
	Text(FString::Printf(TEXT("Queue: %d waiting"), Queued), Secondary, 32.f, 126.f);
	for (int32 Index = 0; Index < TruckCount; ++Index)
	{
		Text(FString::Printf(TEXT("T%d  %s"), Index + 1, TruckText(Snapshot.Trucks[Index].State)),
			Index == Snapshot.ServiceTruck ? Accent : Secondary, 32.f + 136.f * Index, 153.f);
	}
	Rect(FLinearColor(0.12f, 0.21f, 0.27f), 32.f, 181.f, 412.f, 1.f);
	Text(FString::Printf(TEXT("Quay: %s"), QuayPhaseText(Quay)), Ink, 32.f, 190.f);
	Text(FString::Printf(TEXT("Imports %d/%d   |   Exports %d/%d"),
		Quay.ImportsCompleted, QuayLayout::ImportCount, Quay.ExportsCompleted, QuayLayout::ExportCount),
		Secondary, 32.f, 218.f);

	constexpr float ControlsWidth = 686.f;
	constexpr float ControlsHeight = 66.f;
	const float ControlsX = (Canvas->SizeX / Scale - ControlsWidth) * 0.5f;
	const float ControlsY = Canvas->SizeY / Scale - ControlsHeight - 16.f;
	Rect(Panel, ControlsX, ControlsY, ControlsWidth, ControlsHeight);
	Rect(Accent, ControlsX, ControlsY, ControlsWidth, 2.f);
	Text(TEXT("WASD  Pan    Q / E  Orbit    Middle drag  Orbit / tilt    Z / X or wheel  Zoom"),
		Ink, ControlsX + 16.f, ControlsY + 9.f);
	Text(TEXT("1 / 2 / 3  1x / 2x / 4x    Pause or Space  Pause / resume    R  Restart"),
		Ink, ControlsX + 16.f, ControlsY + 35.f);
}
