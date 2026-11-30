#pragma once

#include "PortSimulation.h"

namespace ContainerJugglers
{
	// All positions are world-space centimeters. Vehicle origins are ground-level
	// footprint centers; cargo and spreader positions are box bottom centers.
	namespace QuayLayout
	{
		inline constexpr int32 ImportCount = 4;
		inline constexpr int32 ExportCount = 3;
		inline constexpr int32 CargoCount = 13;
		inline constexpr int32 Rows = 2;
		inline constexpr int32 Columns = 4;
		inline constexpr int32 SlotCount = Rows * Columns;
		inline constexpr int32 StackLimit = 3;
		inline constexpr int32 ShipSlotCount = 4;
		inline constexpr int32 TruckCount = 3;

		// The existing platform ends at X=3990. Water begins at the quay edge.
		inline constexpr float MinX = 5000.f;
		inline constexpr float MaxX = 19000.f;
		inline constexpr float MinY = -5000.f;
		inline constexpr float MaxY = 3500.f;
		inline constexpr float WaterEdgeY = -3200.f;
		inline constexpr float ShipLength = 3800.f;
		inline constexpr float ShipBeam = 1000.f;
		inline constexpr float ShipY = -3700.f;
		inline constexpr float ShipApproachX = 7200.f;
		inline constexpr float ShipBerthX = 10500.f;
		inline constexpr float ShipDepartureX = 16500.f;
		inline constexpr float ShipDeckHeight = 220.f;

		// Crane portal rails lie on the quay; its boom reaches over the water.
		inline constexpr float CraneWaterRailY = -2950.f;
		inline constexpr float CraneLandRailY = -1850.f;
		inline constexpr float CraneMinX = 9600.f;
		inline constexpr float CraneMaxX = 11400.f;
		inline constexpr float CraneClearHeight = 1000.f;

		inline constexpr float TruckLength = 900.f;
		inline constexpr float TruckWidth = 280.f;
		inline constexpr float TruckDeckZ = TruckDeckHeight;
		inline constexpr float TruckRoadWidth = 500.f;
		inline constexpr float TruckWestX = 6500.f;
		inline constexpr float TruckEastX = 13000.f;
		inline constexpr float TruckQuayY = -2400.f;
		inline constexpr float TruckYardY = -1400.f;
		inline constexpr float TruckQuayX = 10500.f;
		inline constexpr float TruckHandoffX = 8200.f;
		inline constexpr float TruckTurnRadius = (TruckYardY - TruckQuayY) * 0.5f;
		inline constexpr float TruckSpacing = 1200.f;
		inline constexpr float TruckHalfTurnLength = PI * TruckTurnRadius;
		inline constexpr float TruckLoopLength = 2.f * (TruckEastX - TruckWestX) + 2.f * TruckHalfTurnLength;
		inline constexpr float TruckHandoffDistance = TruckEastX - TruckQuayX + TruckHalfTurnLength + TruckEastX - TruckHandoffX;

		// Distance is measured clockwise from the quay service point.  The
		// semicircles meet the straight lanes tangentially; yaw follows the tangent.
		inline FPose TruckLoopPose(float Distance)
		{
			float D = FMath::Fmod(Distance, TruckLoopLength);
			if (D < 0.f) D += TruckLoopLength;
			const float First = TruckEastX - TruckQuayX;
			const float Straight = TruckEastX - TruckWestX;
			if (D < First) return { FVector(TruckQuayX + D, TruckQuayY, 0.f), 0.f };
			D -= First;
			if (D < TruckHalfTurnLength)
			{
				const float A = D / TruckTurnRadius;
				return { FVector(TruckEastX + TruckTurnRadius * FMath::Sin(A),
					TruckQuayY + TruckTurnRadius * (1.f - FMath::Cos(A)), 0.f), FMath::RadiansToDegrees(A) };
			}
			D -= TruckHalfTurnLength;
			if (D < Straight) return { FVector(TruckEastX - D, TruckYardY, 0.f), 180.f };
			D -= Straight;
			if (D < TruckHalfTurnLength)
			{
				const float A = D / TruckTurnRadius;
				return { FVector(TruckWestX - TruckTurnRadius * FMath::Sin(A),
					TruckYardY - TruckTurnRadius * (1.f - FMath::Cos(A)), 0.f), 180.f + FMath::RadiansToDegrees(A) };
			}
			D -= TruckHalfTurnLength;
			return { FVector(TruckWestX + D, TruckQuayY, 0.f), 0.f };
		}

		// Boxes run along X; adjacent columns and rows have a 10 cm gap.
		inline constexpr float FirstColumnX = 8200.f;
		inline constexpr float ColumnPitch = 570.f;
		inline constexpr float SouthRowY = 1000.f;
		inline constexpr float NorthRowY = 1150.f;
		inline constexpr float SouthLaneY = -300.f;
		inline constexpr float NorthLaneY = 2450.f;
		inline constexpr float CrossoverX = 11500.f;
		inline constexpr float StackerLength = 600.f;
		inline constexpr float StackerWidth = 240.f;
		// The spreader is 500 cm in front of the vehicle origin during service.
		inline constexpr float StackerServiceReach = 500.f;
		inline constexpr float StackerTravelSpreaderHeight = 550.f;

		inline FVector ShipPosition(float X) { return FVector(X, ShipY, 0.f); }
		inline FVector ShipSlotPosition(int32 Slot, float ShipX)
		{
			check(Slot >= 0 && Slot < ShipSlotCount);
			return FVector(ShipX + (Slot - 1.5f) * 600.f, ShipY, ShipDeckHeight);
		}

		// Slot = row * Columns + column, south row first. Level zero is ground.
		inline FVector SlotPosition(int32 Slot, int32 Level = 0)
		{
			check(Slot >= 0 && Slot < SlotCount && Level >= 0 && Level < StackLimit);
			return FVector(FirstColumnX + (Slot % Columns) * ColumnPitch,
				Slot / Columns == 0 ? SouthRowY : NorthRowY, Level * ContainerHeight);
		}

		inline FPose TruckQuayPose()
		{
			return TruckLoopPose(0.f);
		}
		inline FPose TruckHandoffPose()
		{
			return TruckLoopPose(TruckHandoffDistance);
		}
		inline FVector TruckCargoPosition(const FPose& Truck)
		{
			return Truck.Position + FVector(0.f, 0.f, TruckDeckZ);
		}

		// Approach a row from its outward lane, facing the row. Back out to
		// the lane before rotating with a load; cross rows only at CrossoverX.
		inline FPose StackerSlotPose(int32 Slot)
		{
			const FVector Box = SlotPosition(Slot);
			const bool bSouth = Slot / Columns == 0;
			return { FVector(Box.X, Box.Y + (bSouth ? -StackerServiceReach : StackerServiceReach), 0.f),
				bSouth ? 90.f : -90.f };
		}
		inline FPose StackerHandoffPose()
		{
			return { FVector(TruckHandoffX, TruckYardY + StackerServiceReach, 0.f), -90.f };
		}
		inline FPose StackerInitialPose()
		{
			return { FVector(TruckHandoffX, SouthLaneY, 0.f), 0.f };
		}
		inline FPose CraneInitialSpreaderPose()
		{
			return { FVector(TruckQuayX, TruckQuayY, CraneClearHeight), 0.f };
		}
		inline FVector StackerLanePosition(int32 Row, float X)
		{
			check(Row >= 0 && Row < Rows);
			return FVector(X, Row == 0 ? SouthLaneY : NorthLaneY, 0.f);
		}

		// Each crossover leg joins the corresponding outward lane; it is the
		// only route between them. The stacker may reverse on approach legs.
		// At a service pose, the spreader and box run along X (yaw zero);
		// their yaw is independent of the stacker's heading.
		inline FVector StackerCrossoverPosition(int32 Row)
		{
			return StackerLanePosition(Row, CrossoverX);
		}

		struct FInitialCargo
		{
			int32 Slot;
			int32 Level;
		};

		// IDs 0..3 are imports in ship slots 0..3. IDs 4..6 are exports;
		// 7..12 are retained stock. Yard entries are listed by cargo ID.
		inline FInitialCargo InitialYardCargo(int32 CargoId)
		{
			check(CargoId >= ImportCount && CargoId < CargoCount);
			switch (CargoId)
			{
			case 4: return { 0, 1 };
			case 5: return { 1, 2 };
			case 6: return { 4, 2 };
			case 7: return { 0, 0 };
			case 8: return { 1, 0 };
			case 9: return { 1, 1 };
			case 10: return { 4, 0 };
			case 11: return { 4, 1 };
			default: return { 5, 0 };
			}
		}
		inline int32 ImportDestinationSlot(int32 ImportIndex)
		{
			check(ImportIndex >= 0 && ImportIndex < ImportCount);
			const int32 Slots[ImportCount] = { 2, 6, 3, 7 };
			return Slots[ImportIndex];
		}
		inline int32 ExportCargoId(int32 ExportIndex)
		{
			check(ExportIndex >= 0 && ExportIndex < ExportCount);
			return ImportCount + ExportIndex;
		}
		inline int32 ExportShipSlot(int32 ExportIndex)
		{
			check(ExportIndex >= 0 && ExportIndex < ExportCount);
			return ExportIndex;
		}
	}

	enum class EQuayCallPhase : uint8 { Arriving, Unloading, Loading, Departing, Complete };
	enum class EQuayShipState : uint8 { Arriving, Docked, Departing, Gone };
	enum class EQuayCargoLocation : uint8 { Ship, Crane, Truck, Stacker, Yard };
	enum class EQuayAction : uint8
	{
		Idle, Driving, Lifting, Carrying, Lowering, Waiting, Complete
	};

	struct FQuayCargoSnapshot
	{
		FPose Pose;
		EQuayCargoLocation Location = EQuayCargoLocation::Ship;
		// Ship slot or yard slot and level when applicable; otherwise INDEX_NONE.
		int32 Slot = INDEX_NONE;
		int32 Level = INDEX_NONE;
		bool bVisible = true;
	};

	struct FQuayTruckSnapshot
	{
		FPose Pose;
		int32 Cargo = INDEX_NONE;
		// Unwrapped forward distance, useful for following traffic and queue order.
		double RouteDistance = 0.0;
		bool bAtQuay = false;
		bool bAtHandoff = false;
	};

	struct FQuaySnapshot
	{
		FPose Ship;
		EQuayShipState ShipState = EQuayShipState::Arriving;
		FQuayTruckSnapshot Trucks[QuayLayout::TruckCount];
		FPose Stacker;
		// World-space bottom-center poses; cargo attached to a handler shares
		// its spreader pose. Crane gantry X and trolley Y are independently visible.
		FPose CraneSpreader;
		FPose StackerSpreader;
		float CraneGantryX = QuayLayout::TruckQuayX;
		int32 CraneCargo = INDEX_NONE;
		int32 StackerCargo = INDEX_NONE;
		FQuayCargoSnapshot Cargo[QuayLayout::CargoCount];
		EQuayCallPhase Phase = EQuayCallPhase::Arriving;
		EQuayAction Action = EQuayAction::Idle;
		int32 ImportsCompleted = 0;
		int32 ExportsCompleted = 0;
		int32 ActiveCargo = INDEX_NONE;
		bool bFaulted = false;
	};

	class CONTAINERJUGGLERSSIM_API FQuaySimulation
	{
	public:
		FQuaySimulation();
		~FQuaySimulation();
		FQuaySimulation(const FQuaySimulation&) = delete;
		FQuaySimulation& operator=(const FQuaySimulation&) = delete;

		void Reset();
		void Advance(float DeltaSeconds);
		const FQuaySnapshot& GetSnapshot() const { return Snapshot; }

	private:
		struct FState;
		TUniquePtr<FState> State;
		FQuaySnapshot Snapshot;
	};
}
