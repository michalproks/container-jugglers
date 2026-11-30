#pragma once

#include "CoreMinimal.h"
#include "SharedWorldLayout.h"

namespace ContainerJugglers
{
	inline constexpr int32 TruckCount = 3;
	inline constexpr int32 ContainerCount = 4;
	inline constexpr int32 SlotCount = 6;
	inline constexpr int32 StackLimit = 2;
	inline constexpr float ContainerLength = 560.f;
	inline constexpr float ContainerWidth = 140.f;
	inline constexpr float ContainerHeight = 150.f;
	inline constexpr float TruckDeckHeight = 95.f;
	inline constexpr float RoadY = -650.f;
	inline constexpr float RoadHalfWidth = 200.f;
	inline constexpr float RoadEndX = SharedWorldLayout::TruckLocalMaxX;
	inline constexpr float TruckFrontExtent = 408.f;
	inline constexpr float TruckApproachMargin = 40.f;
	inline constexpr float RoadApproachX =
		SharedWorldLayout::TruckLocalMinX - TruckFrontExtent - TruckApproachMargin;
	inline constexpr float TruckSpacing = 800.f;
	inline constexpr float BayX = 700.f;
	inline constexpr float YardLaneY = -190.f;
	inline constexpr float MiddleLaneY = 350.f;
	inline constexpr int32 BuriedSlot = 0;
	inline constexpr int32 DeliverySlot = 1;
	inline constexpr int32 ReshuffleSlot = 2;
	inline constexpr int32 SpareOccupiedSlot = 4;

	inline FVector SlotPosition(int32 Index)
	{
		return FVector((Index % 3 - 1) * 780.f, Index < 3 ? 110.f : 590.f, 0.f);
	}

	enum class EJob : uint8 { Delivery, BuriedPickup, DeliveredPickup, Complete };
	enum class EAction : uint8 { AwaitingTruck, Driving, Lifting, Carrying, Lowering, TruckDeparting, Complete };
	enum class ETruckState : uint8 { Incoming, Queued, Advancing, AtBay, Departing, Gone };

	struct FPose
	{
		// Vehicles use a ground-level origin; containers use their bottom center.
		FVector Position = FVector::ZeroVector;
		float Yaw = 0.f;
	};

	struct FTruck
	{
		FPose Pose;
		ETruckState State = ETruckState::Incoming;
		bool bVisible = false;
	};

	struct FContainer
	{
		FPose Pose;
		bool bVisible = true;
	};

	struct FPortSnapshot
	{
		FPose Carrier;
		float SpreaderHeight = TruckDeckHeight;
		FTruck Trucks[TruckCount];
		// IDs by index: C01 buried target, C02 blocker, C03 pre-stored, C04 delivery.
		FContainer Containers[ContainerCount];
		EJob Job = EJob::Delivery;
		EAction Action = EAction::AwaitingTruck;
		int32 ServiceTruck = INDEX_NONE;
		int32 HandlingContainer = INDEX_NONE;
	};

	class CONTAINERJUGGLERSSIM_API FPortSimulation
	{
	public:
		FPortSimulation();

		void Reset();
		void Advance(float DeltaSeconds);
		const FPortSnapshot& GetSnapshot() const { return Snapshot; }

	private:
		enum class ECustody : uint8 { Slot, Truck, Carrier };
		enum class EPhase : uint8
		{
			Idle, ToSource, LowerToSource, Lift, ToDestination, LowerToDestination, Raise
		};
		struct FLocation
		{
			ECustody Kind = ECustody::Slot;
			int32 Index = INDEX_NONE;
		};

		void Step(float DeltaSeconds);
		void UpdateTrucks(float DeltaSeconds);
		void BeginService(int32 TruckIndex);
		void BeginTransfer(int32 ContainerIndex, FLocation Source, FLocation Destination);
		void BeginRoute(const FVector& Destination, EPhase RoutePhase);
		void BeginHoist(float Target, EPhase HoistPhase);
		void UpdateCarrier(float DeltaSeconds);
		bool TransferToCarrier();
		bool TransferFromCarrier();
		FVector LocationPosition(FLocation Location, bool bForPlacement) const;
		void UpdateAttachedPoses();
		void FinishTransfer();

		FPortSnapshot Snapshot;
		int32 Stacks[SlotCount][StackLimit];
		int32 StackSizes[SlotCount];
		int32 TruckCargo[TruckCount];
		ECustody Custody[ContainerCount];
		int32 CarrierCargo = INDEX_NONE;
		int32 CompletedJobs = 0;
		int32 TransferIndex = 0;
		int32 TransferContainer = INDEX_NONE;
		FLocation TransferSource;
		FLocation TransferDestination;
		EPhase Phase = EPhase::Idle;
		FVector Route[3];
		int32 RouteCount = 0;
		int32 RouteIndex = 0;
		FVector SegmentStart = FVector::ZeroVector;
		float SegmentElapsed = 0.f;
		float SegmentDuration = 0.f;
		float HoistStart = 0.f;
		float HoistTarget = 0.f;
		double TimeRemainder = 0.0;
		bool bFaulted = false;
	};
}
