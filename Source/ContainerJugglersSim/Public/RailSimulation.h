#pragma once

#include "PortSimulation.h"
#include "SharedWorldLayout.h"

namespace ContainerJugglers
{
	// Positions are in the rail district's original coordinates, in centimeters.
	// Vehicles use ground-level centers; cargo and spreader use box bottom centers.
	namespace RailLayout
	{
		inline constexpr int32 WagonCount = 3;
		inline constexpr int32 ImportCount = 3;
		inline constexpr int32 ExportCount = 3;
		inline constexpr int32 CargoCount = 19;
		inline constexpr int32 Rows = 3;
		inline constexpr int32 Columns = 4;
		inline constexpr int32 SlotCount = Rows * Columns;
		inline constexpr int32 StackLimit = 3;

		inline constexpr float MinX = 21000.f;
		inline constexpr float MaxX = 34000.f;
		inline constexpr float MinY = -2600.f;
		inline constexpr float MaxY = 500.f;
		inline constexpr float TrackY = -1800.f;
		inline constexpr float TrackMinX = SharedWorldLayout::RailLocalMinX;
		inline constexpr float TrackMaxX = SharedWorldLayout::RailLocalMaxX;
		inline constexpr float LocomotiveLength = 620.f;
		inline constexpr float LocomotiveWidth = 280.f;
		inline constexpr float WagonLength = 620.f;
		inline constexpr float WagonWidth = 250.f;
		inline constexpr float WagonPitch = 650.f;
		inline constexpr float WagonDeckHeight = 100.f;
		inline constexpr float ApproachX = TrackMinX - LocomotiveLength * 0.5f - 1.f;
		inline constexpr float BerthX = 27300.f;
		// The shed remains local to the yard; departure continues to the map edge.
		inline constexpr float ExitPortalX = 30500.f;
		inline constexpr float DepartureX = TrackMaxX + WagonCount * WagonPitch + WagonLength * 0.5f + 1.f;

		inline constexpr float FirstColumnX = 25350.f;
		inline constexpr float ColumnPitch = 570.f;
		inline constexpr float FirstRowY = -700.f;
		inline constexpr float RowPitch = 150.f;
		inline constexpr float CraneSouthRailY = -2300.f;
		inline constexpr float CraneNorthRailY = 100.f;
		inline constexpr float CraneMinX = 25050.f;
		inline constexpr float CraneMaxX = 27300.f;
		// Bottom of a carried container clears the highest allowed stack by 50 cm.
		inline constexpr float CraneClearHeight = 500.f;

		inline FPose LocomotivePose(float X) { return { FVector(X, TrackY, 0.f), 0.f }; }
		inline FPose WagonPose(int32 Wagon, float LocomotiveX)
		{
			check(Wagon >= 0 && Wagon < WagonCount);
			return { FVector(LocomotiveX - (Wagon + 1) * WagonPitch, TrackY, 0.f), 0.f };
		}
		inline FVector WagonCargoPosition(int32 Wagon, float LocomotiveX)
		{
			return WagonPose(Wagon, LocomotiveX).Position + FVector(0.f, 0.f, WagonDeckHeight);
		}
		// Row-major: slot = row * Columns + column; level zero is ground.
		inline FVector SlotPosition(int32 Slot, int32 Level = 0)
		{
			check(Slot >= 0 && Slot < SlotCount && Level >= 0 && Level < StackLimit);
			return FVector(FirstColumnX + (Slot % Columns) * ColumnPitch,
				FirstRowY + (Slot / Columns) * RowPitch, Level * ContainerHeight);
		}
		struct FInitialCargo { int32 Slot; int32 Level; };
		// IDs 0..2 are wagon imports, IDs 3..5 are exports, ID 6 blocks ID 3.
		// IDs 7..18 are retained stock. All twelve footprints start occupied.
		inline FInitialCargo InitialYardCargo(int32 CargoId)
		{
			check(CargoId >= ImportCount && CargoId < CargoCount);
			switch (CargoId)
			{
			case 3: return { 0, 0 };
			case 4: return { 1, 1 };
			case 5: return { 2, 1 };
			case 6: return { 0, 1 };
			case 7: return { 1, 0 };
			case 8: return { 2, 0 };
			case 9: return { 3, 0 };
			case 10: return { 4, 0 };
			case 11: return { 5, 0 };
			case 18: return { 6, 1 };
			default: return { CargoId - 6, 0 };
			}
		}
		inline int32 ImportDestinationSlot(int32 Index) { check(Index >= 0 && Index < ImportCount); return 6 + Index; }
		inline int32 ImportDestinationLevel(int32 Index) { check(Index >= 0 && Index < ImportCount); return Index == 0 ? 2 : 1; }
		inline int32 ExportCargoId(int32 Index) { check(Index >= 0 && Index < ExportCount); return 3 + Index; }
		inline int32 ExportWagon(int32 Index) { check(Index >= 0 && Index < ExportCount); return Index; }
		inline constexpr int32 BlockerCargoId = 6;
		inline constexpr int32 ReshuffleSlot = 9;
		inline constexpr int32 ReshuffleLevel = 1;
	}

	enum class ERailCallPhase : uint8 { Arriving, Unloading, Reshuffling, Loading, Departing, Complete };
	// Gone means the complete train passed the eastern map edge; wagon cargo is hidden.
	enum class ERailTrainState : uint8 { Arriving, Berthed, Departing, Gone };
	enum class ERailCargoLocation : uint8 { Wagon, Crane, Yard };
	enum class ERailAction : uint8 { Idle, Driving, Lifting, Carrying, Lowering, Complete };

	struct FRailCargoSnapshot
	{
		FPose Pose;
		ERailCargoLocation Location = ERailCargoLocation::Wagon;
		// Wagon index or yard slot; Level applies only in the yard.
		int32 Slot = INDEX_NONE;
		int32 Level = INDEX_NONE;
		bool bVisible = true;
	};
	struct FRailWagonSnapshot
	{
		FPose Pose;
		int32 Cargo = INDEX_NONE;
	};
	struct FRailSnapshot
	{
		FPose Locomotive;
		FRailWagonSnapshot Wagons[RailLayout::WagonCount];
		FPose CraneSpreader;
		float CraneGantryX = RailLayout::FirstColumnX;
		int32 CraneCargo = INDEX_NONE;
		FRailCargoSnapshot Cargo[RailLayout::CargoCount];
		ERailCallPhase Phase = ERailCallPhase::Arriving;
		ERailTrainState TrainState = ERailTrainState::Arriving;
		ERailAction Action = ERailAction::Idle;
		int32 ImportsCompleted = 0;
		int32 ReshufflesCompleted = 0;
		int32 ExportsCompleted = 0;
		int32 ActiveCargo = INDEX_NONE;
		bool bFaulted = false;
	};

	class CONTAINERJUGGLERSSIM_API FRailSimulation
	{
	public:
		FRailSimulation();
		~FRailSimulation();
		FRailSimulation(const FRailSimulation&) = delete;
		FRailSimulation& operator=(const FRailSimulation&) = delete;
		void Reset();
		void Advance(float DeltaSeconds);
		const FRailSnapshot& GetSnapshot() const { return Snapshot; }
	private:
		struct FState;
		TUniquePtr<FState> State;
		FRailSnapshot Snapshot;
	};
}
