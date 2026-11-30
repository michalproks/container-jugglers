#include "PortSimulation.h"

namespace ContainerJugglers
{
	namespace
	{
		constexpr double FixedStep = 0.02;
		constexpr float TruckSpeed = 340.f;
		constexpr float CarrierSpeed = 260.f;
		constexpr float HoistSpeed = 90.f;
		// The underside of a carried container clears a two-high stack by 10 cm.
		constexpr float TravelHeight = 460.f;

		float SmoothStep(float Alpha)
		{
			Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
			return Alpha * Alpha * (3.f - 2.f * Alpha);
		}
	}

	FPortSimulation::FPortSimulation()
	{
		Reset();
	}

	void FPortSimulation::Reset()
	{
		Snapshot = FPortSnapshot();
		for (int32 Slot = 0; Slot < SlotCount; ++Slot)
		{
			StackSizes[Slot] = 0;
			for (int32 Level = 0; Level < StackLimit; ++Level)
			{
				Stacks[Slot][Level] = INDEX_NONE;
			}
		}
		for (int32 Truck = 0; Truck < TruckCount; ++Truck)
		{
			TruckCargo[Truck] = INDEX_NONE;
			Snapshot.Trucks[Truck].Pose.Position = FVector(RoadApproachX - TruckSpacing * Truck, RoadY, 0.f);
			Snapshot.Trucks[Truck].State = ETruckState::Incoming;
			Snapshot.Trucks[Truck].bVisible = true;
		}
		Stacks[BuriedSlot][0] = 0;
		Stacks[BuriedSlot][1] = 1;
		StackSizes[BuriedSlot] = 2;
		Stacks[SpareOccupiedSlot][0] = 2;
		StackSizes[SpareOccupiedSlot] = 1;
		TruckCargo[0] = 3;
		Custody[0] = Custody[1] = Custody[2] = ECustody::Slot;
		Custody[3] = ECustody::Truck;
		Snapshot.Containers[0].Pose.Position = SlotPosition(BuriedSlot);
		Snapshot.Containers[1].Pose.Position = SlotPosition(BuriedSlot) + FVector(0.f, 0.f, ContainerHeight);
		Snapshot.Containers[2].Pose.Position = SlotPosition(SpareOccupiedSlot);
		Snapshot.Carrier.Position = FVector(BayX, YardLaneY, 0.f);
		Snapshot.SpreaderHeight = TravelHeight;
		CarrierCargo = INDEX_NONE;
		CompletedJobs = 0;
		TransferIndex = 0;
		TransferContainer = INDEX_NONE;
		Phase = EPhase::Idle;
		RouteCount = RouteIndex = 0;
		SegmentElapsed = SegmentDuration = 0.f;
		TimeRemainder = 0.0;
		bFaulted = false;
		UpdateAttachedPoses();
	}

	void FPortSimulation::Advance(float DeltaSeconds)
	{
		if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f || bFaulted ||
			Snapshot.Action == EAction::Complete)
		{
			return;
		}
		TimeRemainder += static_cast<double>(DeltaSeconds);
		while (TimeRemainder + 1.e-9 >= FixedStep && !bFaulted && Snapshot.Action != EAction::Complete)
		{
			TimeRemainder -= FixedStep;
			Step(static_cast<float>(FixedStep));
		}
	}

	void FPortSimulation::Step(float DeltaSeconds)
	{
		UpdateTrucks(DeltaSeconds);
		UpdateCarrier(DeltaSeconds);
		UpdateAttachedPoses();
	}

	void FPortSimulation::UpdateTrucks(float DeltaSeconds)
	{
		for (int32 Index = 0; Index < TruckCount; ++Index)
		{
			FTruck& Truck = Snapshot.Trucks[Index];
			if (Truck.State == ETruckState::Gone || Truck.State == ETruckState::AtBay)
			{
				continue;
			}
			const float X = static_cast<float>(Truck.Pose.Position.X);
			if (Truck.State == ETruckState::Departing)
			{
				Truck.Pose.Position.X = FMath::Min(X + TruckSpeed * DeltaSeconds, RoadEndX + TruckSpacing);
				if (Truck.Pose.Position.X >= RoadEndX + TruckSpacing)
				{
					Truck.State = ETruckState::Gone;
					Truck.bVisible = false;
				}
				continue;
			}

			const bool bPreviousCleared = Index == 0 ||
				(Snapshot.Trucks[Index - 1].State == ETruckState::Gone ||
				 (Snapshot.Trucks[Index - 1].State == ETruckState::Departing &&
				  Snapshot.Trucks[Index - 1].Pose.Position.X >= BayX + TruckSpacing));
			const float QueueX = BayX - TruckSpacing * Index;
			float TargetX = bPreviousCleared ? BayX : QueueX;
			if (Index > 0 && Snapshot.Trucks[Index - 1].State != ETruckState::Gone)
			{
				TargetX = FMath::Min(TargetX, static_cast<float>(Snapshot.Trucks[Index - 1].Pose.Position.X) - TruckSpacing);
			}
			Truck.Pose.Position.X = FMath::Min(X + TruckSpeed * DeltaSeconds, FMath::Max(X, TargetX));
			if (bPreviousCleared && Truck.Pose.Position.X >= BayX)
			{
				Truck.State = ETruckState::AtBay;
				BeginService(Index);
			}
			else if (!bPreviousCleared && Truck.Pose.Position.X >= QueueX)
			{
				Truck.State = ETruckState::Queued;
			}
			else if (bPreviousCleared && Index > 0)
			{
				Truck.State = ETruckState::Advancing;
			}
		}
		if (CompletedJobs == TruckCount && Snapshot.Trucks[TruckCount - 1].State == ETruckState::Gone)
		{
			Snapshot.Job = EJob::Complete;
			Snapshot.Action = EAction::Complete;
			Snapshot.ServiceTruck = INDEX_NONE;
		}
	}

	void FPortSimulation::BeginService(int32 TruckIndex)
	{
		if (!ensure(Phase == EPhase::Idle && TruckIndex == CompletedJobs))
		{
			bFaulted = true;
			return;
		}
		Snapshot.ServiceTruck = TruckIndex;
		TransferIndex = 0;
		if (TruckIndex == 0)
		{
			Snapshot.Job = EJob::Delivery;
			BeginTransfer(3, {ECustody::Truck, 0}, {ECustody::Slot, DeliverySlot});
		}
		else if (TruckIndex == 1)
		{
			Snapshot.Job = EJob::BuriedPickup;
			BeginTransfer(1, {ECustody::Slot, BuriedSlot}, {ECustody::Slot, ReshuffleSlot});
		}
		else
		{
			Snapshot.Job = EJob::DeliveredPickup;
			BeginTransfer(3, {ECustody::Slot, DeliverySlot}, {ECustody::Truck, 2});
		}
	}

	void FPortSimulation::BeginTransfer(int32 ContainerIndex, FLocation Source, FLocation Destination)
	{
		if (!ensure(CarrierCargo == INDEX_NONE && ContainerIndex >= 0 && ContainerIndex < ContainerCount &&
			Custody[ContainerIndex] == Source.Kind))
		{
			bFaulted = true;
			return;
		}
		TransferContainer = ContainerIndex;
		TransferSource = Source;
		TransferDestination = Destination;
		Snapshot.HandlingContainer = ContainerIndex;
		BeginRoute(LocationPosition(Source, false), EPhase::ToSource);
	}

	FVector FPortSimulation::LocationPosition(FLocation Location, bool bForPlacement) const
	{
		if (Location.Kind == ECustody::Truck)
		{
			return Snapshot.Trucks[Location.Index].Pose.Position + FVector(0.f, 0.f, TruckDeckHeight);
		}
		const int32 Level = bForPlacement ? StackSizes[Location.Index] : StackSizes[Location.Index] - 1;
		return SlotPosition(Location.Index) + FVector(0.f, 0.f, ContainerHeight * Level);
	}

	void FPortSimulation::BeginRoute(const FVector& Destination, EPhase RoutePhase)
	{
		Phase = RoutePhase;
		Snapshot.Action = RoutePhase == EPhase::ToSource ? EAction::Driving : EAction::Carrying;
		const FVector Current = Snapshot.Carrier.Position;
		Route[0] = FVector(Current.X, YardLaneY, 0.f);
		Route[1] = FVector(Destination.X, YardLaneY, 0.f);
		Route[2] = FVector(Destination.X, Destination.Y, 0.f);
		RouteCount = 3;
		RouteIndex = 0;
		SegmentStart = Current;
		SegmentElapsed = 0.f;
		SegmentDuration = FVector::Dist2D(SegmentStart, Route[0]) / CarrierSpeed;
	}

	void FPortSimulation::BeginHoist(float Target, EPhase HoistPhase)
	{
		Phase = HoistPhase;
		Snapshot.Action = (HoistPhase == EPhase::Lift || HoistPhase == EPhase::Raise) ?
			EAction::Lifting : EAction::Lowering;
		HoistStart = Snapshot.SpreaderHeight;
		HoistTarget = Target;
		SegmentElapsed = 0.f;
		SegmentDuration = FMath::Abs(HoistTarget - HoistStart) / HoistSpeed;
	}

	void FPortSimulation::UpdateCarrier(float DeltaSeconds)
	{
		if (Phase == EPhase::Idle || bFaulted)
		{
			return;
		}
		SegmentElapsed += DeltaSeconds;
		const float Alpha = SegmentDuration > 0.f ? SmoothStep(SegmentElapsed / SegmentDuration) : 1.f;
		if (Phase == EPhase::ToSource || Phase == EPhase::ToDestination)
		{
			Snapshot.Carrier.Position = FMath::Lerp(SegmentStart, Route[RouteIndex], Alpha);
			if (Alpha >= 1.f)
			{
				++RouteIndex;
				if (RouteIndex < RouteCount)
				{
					SegmentStart = Snapshot.Carrier.Position;
					SegmentElapsed = 0.f;
					SegmentDuration = FVector::Dist2D(SegmentStart, Route[RouteIndex]) / CarrierSpeed;
				}
				else if (Phase == EPhase::ToSource)
				{
					BeginHoist(LocationPosition(TransferSource, false).Z + ContainerHeight, EPhase::LowerToSource);
				}
				else
				{
					BeginHoist(LocationPosition(TransferDestination, true).Z + ContainerHeight, EPhase::LowerToDestination);
				}
			}
			return;
		}
		Snapshot.SpreaderHeight = FMath::Lerp(HoistStart, HoistTarget, Alpha);
		if (Alpha < 1.f)
		{
			return;
		}
		switch (Phase)
		{
		case EPhase::LowerToSource:
			if (TransferToCarrier())
			{
				BeginHoist(TravelHeight, EPhase::Lift);
			}
			break;
		case EPhase::Lift:
			BeginRoute(LocationPosition(TransferDestination, true), EPhase::ToDestination);
			break;
		case EPhase::LowerToDestination:
			if (TransferFromCarrier())
			{
				BeginHoist(TravelHeight, EPhase::Raise);
			}
			break;
		case EPhase::Raise:
			FinishTransfer();
			break;
		default:
			break;
		}
	}

	bool FPortSimulation::TransferToCarrier()
	{
		const int32 Index = TransferContainer;
		bool bValid = CarrierCargo == INDEX_NONE && Custody[Index] == TransferSource.Kind;
		if (TransferSource.Kind == ECustody::Slot)
		{
			const int32 Slot = TransferSource.Index;
			bValid = bValid && Slot >= 0 && Slot < SlotCount && StackSizes[Slot] > 0 &&
				Stacks[Slot][StackSizes[Slot] - 1] == Index;
			if (bValid)
			{
				Stacks[Slot][--StackSizes[Slot]] = INDEX_NONE;
			}
		}
		else if (TransferSource.Kind == ECustody::Truck)
		{
			const int32 Truck = TransferSource.Index;
			bValid = bValid && Truck >= 0 && Truck < TruckCount &&
				Snapshot.Trucks[Truck].State == ETruckState::AtBay && TruckCargo[Truck] == Index;
			if (bValid)
			{
				TruckCargo[Truck] = INDEX_NONE;
			}
		}
		else
		{
			bValid = false;
		}
		if (!ensure(bValid))
		{
			bFaulted = true;
			return false;
		}
		CarrierCargo = Index;
		Custody[Index] = ECustody::Carrier;
		return true;
	}

	bool FPortSimulation::TransferFromCarrier()
	{
		const int32 Index = TransferContainer;
		const FVector Placement = LocationPosition(TransferDestination, true);
		bool bValid = CarrierCargo == Index && Custody[Index] == ECustody::Carrier;
		if (TransferDestination.Kind == ECustody::Slot)
		{
			const int32 Slot = TransferDestination.Index;
			bValid = bValid && Slot >= 0 && Slot < SlotCount && StackSizes[Slot] < StackLimit;
			if (bValid)
			{
				Stacks[Slot][StackSizes[Slot]++] = Index;
			}
		}
		else if (TransferDestination.Kind == ECustody::Truck)
		{
			const int32 Truck = TransferDestination.Index;
			bValid = bValid && Truck >= 0 && Truck < TruckCount &&
				Snapshot.Trucks[Truck].State == ETruckState::AtBay && TruckCargo[Truck] == INDEX_NONE;
			if (bValid)
			{
				TruckCargo[Truck] = Index;
			}
		}
		else
		{
			bValid = false;
		}
		if (!ensure(bValid))
		{
			bFaulted = true;
			return false;
		}
		CarrierCargo = INDEX_NONE;
		Custody[Index] = TransferDestination.Kind;
		Snapshot.Containers[Index].Pose.Position = Placement;
		return true;
	}

	void FPortSimulation::UpdateAttachedPoses()
	{
		for (int32 Truck = 0; Truck < TruckCount; ++Truck)
		{
			if (TruckCargo[Truck] != INDEX_NONE)
			{
				FContainer& Cargo = Snapshot.Containers[TruckCargo[Truck]];
				Cargo.Pose.Position = Snapshot.Trucks[Truck].Pose.Position + FVector(0.f, 0.f, TruckDeckHeight);
				Cargo.bVisible = Snapshot.Trucks[Truck].bVisible;
			}
		}
		if (CarrierCargo != INDEX_NONE)
		{
			Snapshot.Containers[CarrierCargo].Pose.Position =
				Snapshot.Carrier.Position + FVector(0.f, 0.f, Snapshot.SpreaderHeight - ContainerHeight);
		}
	}

	void FPortSimulation::FinishTransfer()
	{
		if (CompletedJobs == 1 && TransferIndex == 0)
		{
			++TransferIndex;
			BeginTransfer(0, {ECustody::Slot, BuriedSlot}, {ECustody::Truck, 1});
			return;
		}
		Snapshot.Trucks[CompletedJobs].State = ETruckState::Departing;
		++CompletedJobs;
		if (CompletedJobs < TruckCount)
		{
			Snapshot.Job = static_cast<EJob>(CompletedJobs);
		}
		Snapshot.Action = EAction::TruckDeparting;
		Snapshot.ServiceTruck = INDEX_NONE;
		Snapshot.HandlingContainer = INDEX_NONE;
		TransferContainer = INDEX_NONE;
		Phase = EPhase::Idle;
	}
}
