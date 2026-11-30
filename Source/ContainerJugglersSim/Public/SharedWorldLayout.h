#pragma once

#include "CoreMinimal.h"

namespace ContainerJugglers::SharedWorldLayout
{
	// X runs west to east; negative Y is north. All distances are centimeters.
	inline constexpr float DistrictDepth = 8500.f;
	inline constexpr float MinX = -7000.f;
	inline constexpr float MaxX = 7000.f;
	inline constexpr float MinY = -2.5f * DistrictDepth;
	inline constexpr float MaxY = 2.5f * DistrictDepth;

	// District centers are at -2, 0 and +2 depths, leaving one empty band
	// between each pair. The offsets translate unchanged simulation coordinates.
	inline constexpr float TruckOffsetX = 0.f;
	inline constexpr float TruckOffsetY = 0.f;
	inline constexpr float QuayOffsetX = -12000.f;
	inline constexpr float QuayOffsetY = -16250.f;
	inline constexpr float RailOffsetX = -27500.f;
	inline constexpr float RailOffsetY = 18050.f;
	inline constexpr float WaterEdgeY = -19450.f;

	inline constexpr float TruckLocalMinX = MinX - TruckOffsetX;
	inline constexpr float TruckLocalMaxX = MaxX - TruckOffsetX;
	inline constexpr float RailLocalMinX = MinX - RailOffsetX;
	inline constexpr float RailLocalMaxX = MaxX - RailOffsetX;

	inline FVector TruckOffset() { return FVector(TruckOffsetX, TruckOffsetY, 0.f); }
	inline FVector QuayOffset() { return FVector(QuayOffsetX, QuayOffsetY, 0.f); }
	inline FVector RailOffset() { return FVector(RailOffsetX, RailOffsetY, 0.f); }
	inline FVector CameraFocus() { return TruckOffset(); }

	inline bool OverlapsMapX(const FBox& Bounds) { return Bounds.Max.X > MinX && Bounds.Min.X < MaxX; }
}
