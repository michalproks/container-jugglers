#include "PortSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace ContainerJugglers;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortScenarioTest, "ContainerJugglers.Simulation.Scenario",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FPortScenarioTest::RunTest(const FString& Parameters)
{
	FPortSimulation Sim;
	const FPortSnapshot Initial = Sim.GetSnapshot();
	bool bQueued[TruckCount] = {false, false, false};
	bool bAtBay[TruckCount] = {false, false, false};
	bool bOrdered = true;
	bool bSpacing = true;
	bool bWaitedForClearance = true;
	bool bDelivered = false;
	bool bReshuffled = false;
	bool bReshuffleBeforePickup = false;
	bool bDeliveredBeforePickup = false;
	bool bAttached = false;
	bool bCargoOnTruck1 = false;
	bool bCargoOnTruck2 = false;
	bool bStoredC03 = true;
	bool bReshufflePermanent = true;
	bool bHoistWithinFrame = true;
	bool bAttachedThroughoutCarry = true;
	bool bBoxesDoNotOverlap = true;
	bool bQueuedBeforeFirstDeparture = false;
	bool bCompletionMatchesDeparture = true;
	const FVector ReshufflePosition = SlotPosition(ReshuffleSlot);
	const FVector DeliveryPosition = SlotPosition(DeliverySlot);

	for (int32 Tick = 0; Tick < 6000 && Sim.GetSnapshot().Action != EAction::Complete; ++Tick)
	{
		Sim.Advance(0.1f);
		const FPortSnapshot& S = Sim.GetSnapshot();
		for (int32 Truck = 0; Truck < TruckCount; ++Truck)
		{
			bQueued[Truck] |= S.Trucks[Truck].State == ETruckState::Queued;
			if (S.Trucks[Truck].State == ETruckState::AtBay)
			{
				bAtBay[Truck] = true;
				if (Truck > 0 && !bAtBay[Truck - 1])
				{
					bOrdered = false;
				}
			}
			bCompletionMatchesDeparture &= (S.Job == EJob::Complete) ==
				(S.Trucks[TruckCount - 1].State == ETruckState::Gone);
			if (Truck > 0 && S.Trucks[Truck - 1].State != ETruckState::Gone)
			{
				bSpacing &= S.Trucks[Truck - 1].Pose.Position.X - S.Trucks[Truck].Pose.Position.X >= TruckSpacing - 1.f;
				if (S.Trucks[Truck - 1].State != ETruckState::Departing ||
					S.Trucks[Truck - 1].Pose.Position.X < BayX + TruckSpacing)
				{
					bWaitedForClearance &= S.Trucks[Truck].Pose.Position.X <= BayX - TruckSpacing * Truck + 0.1f;
				}
			}
		}
		bQueuedBeforeFirstDeparture |= bQueued[1] && bQueued[2] &&
			S.Trucks[0].State == ETruckState::AtBay;
		bDelivered |= S.Containers[3].Pose.Position.Equals(DeliveryPosition, 0.1f);
		bReshuffled |= S.Containers[1].Pose.Position.Equals(ReshufflePosition, 0.1f);
		if (S.HandlingContainer == 0)
		{
			bReshuffleBeforePickup |= bReshuffled;
		}
		if (S.Job == EJob::DeliveredPickup && S.HandlingContainer == 3)
		{
			bDeliveredBeforePickup |= bDelivered;
		}
		if (bReshuffled)
		{
			bReshufflePermanent &= S.Containers[1].Pose.Position.Equals(ReshufflePosition, 0.1f);
		}
		bStoredC03 &= S.Containers[2].bVisible &&
			S.Containers[2].Pose.Position.Equals(SlotPosition(SpareOccupiedSlot), 0.1f);
		bHoistWithinFrame &= S.SpreaderHeight >= 0.f && S.SpreaderHeight <= 490.f;
		for (int32 A = 0; A < ContainerCount; ++A)
		{
			for (int32 B = A + 1; B < ContainerCount; ++B)
			{
				const FVector Delta = S.Containers[A].Pose.Position - S.Containers[B].Pose.Position;
				if (S.Containers[A].bVisible && S.Containers[B].bVisible)
				{
					bBoxesDoNotOverlap &= FMath::Abs(Delta.X) >= ContainerLength - 0.1f ||
						FMath::Abs(Delta.Y) >= ContainerWidth - 0.1f ||
						FMath::Abs(Delta.Z) >= ContainerHeight - 0.1f;
				}
			}
		}
		if (S.HandlingContainer != INDEX_NONE)
		{
			const FVector Box = S.Containers[S.HandlingContainer].Pose.Position;
			const bool bFollowsSpreader = FMath::Abs(Box.X - S.Carrier.Position.X) < 0.1f &&
				FMath::Abs(Box.Y - S.Carrier.Position.Y) < 0.1f &&
				FMath::Abs(Box.Z + ContainerHeight - S.SpreaderHeight) < 0.1f;
			if (S.Action == EAction::Carrying)
			{
				bAttached |= bFollowsSpreader;
				bAttachedThroughoutCarry &= bFollowsSpreader;
			}
		}
		bCargoOnTruck1 |= S.Trucks[1].State == ETruckState::Departing &&
			S.Containers[0].Pose.Position.Equals(S.Trucks[1].Pose.Position + FVector(0.f, 0.f, TruckDeckHeight), 0.1f);
		bCargoOnTruck2 |= S.Trucks[2].State == ETruckState::Departing &&
			S.Containers[3].Pose.Position.Equals(S.Trucks[2].Pose.Position + FVector(0.f, 0.f, TruckDeckHeight), 0.1f);
	}

	const FPortSnapshot Finished = Sim.GetSnapshot();
	TestTrue(TEXT("Scenario completes"), Finished.Action == EAction::Complete && Finished.Job == EJob::Complete);
	TestTrue(TEXT("Completion is not announced before the last truck exits"), bCompletionMatchesDeparture);
	for (const FTruck& Truck : Initial.Trucks)
	{
		TestTrue(TEXT("Truck starts outside the terminal"), Truck.Pose.Position.X < -RoadEndX);
	}
	TestTrue(TEXT("First truck starts just west of the map edge"),
		FMath::IsNearlyEqual(Initial.Trucks[0].Pose.Position.X,
			SharedWorldLayout::TruckLocalMinX - TruckFrontExtent - TruckApproachMargin, 0.1f));
	TestTrue(TEXT("First truck footprint stays west of the map edge on reset"),
		Initial.Trucks[0].Pose.Position.X + TruckFrontExtent + TruckApproachMargin <=
			SharedWorldLayout::TruckLocalMinX + 0.1f);
	TestTrue(TEXT("Queue extends west from the map-edge approach"),
		FMath::IsNearlyEqual(Initial.Trucks[TruckCount - 1].Pose.Position.X,
			Initial.Trucks[0].Pose.Position.X - TruckSpacing * (TruckCount - 1), 0.1f));
	TestTrue(TEXT("Last departing truck exits beyond the east map edge"),
		Finished.Trucks[TruckCount - 1].Pose.Position.X >= SharedWorldLayout::TruckLocalMaxX + TruckSpacing - 0.1f);
	TestTrue(TEXT("Trucks queue visibly before first service ends"), bQueuedBeforeFirstDeparture);
	TestTrue(TEXT("FIFO service"), bOrdered && bAtBay[0] && bAtBay[1] && bAtBay[2]);
	TestTrue(TEXT("Following trucks maintain spacing and wait for bay clearance"), bSpacing && bWaitedForClearance);
	TestTrue(TEXT("C04 delivered before pickup"), bDeliveredBeforePickup);
	TestTrue(TEXT("C02 reshuffled before C01 pickup and remains there"), bReshuffleBeforePickup && bReshufflePermanent);
	TestTrue(TEXT("C03 remains stored"), bStoredC03);
	TestTrue(TEXT("Spreader carries a box at its top within the frame"),
		bAttached && bAttachedThroughoutCarry && bHoistWithinFrame);
	TestTrue(TEXT("Containers do not interpenetrate"), bBoxesDoNotOverlap);
	TestTrue(TEXT("Pickup cargo follows its departing truck"), bCargoOnTruck1 && bCargoOnTruck2);
	TestTrue(TEXT("All trucks and their outgoing cargo exit"),
		!Finished.Trucks[0].bVisible && !Finished.Trucks[1].bVisible && !Finished.Trucks[2].bVisible &&
		!Finished.Containers[0].bVisible && !Finished.Containers[3].bVisible);
	Sim.Advance(100.f);
	TestTrue(TEXT("Completed simulation holds"), Sim.GetSnapshot().Action == EAction::Complete &&
		Sim.GetSnapshot().Trucks[2].Pose.Position.Equals(Finished.Trucks[2].Pose.Position) &&
		Sim.GetSnapshot().Containers[1].Pose.Position.Equals(Finished.Containers[1].Pose.Position));

	Sim.Reset();
	const FPortSnapshot& Reset = Sim.GetSnapshot();
	TestTrue(TEXT("Reset restores initial state"), Reset.Job == Initial.Job && Reset.Action == Initial.Action &&
		Reset.ServiceTruck == Initial.ServiceTruck && Reset.SpreaderHeight == Initial.SpreaderHeight &&
		Reset.Containers[0].Pose.Position.Equals(Initial.Containers[0].Pose.Position) &&
		Reset.Containers[1].Pose.Position.Equals(Initial.Containers[1].Pose.Position) &&
		Reset.Containers[3].bVisible && Reset.Trucks[0].Pose.Position.Equals(Initial.Trucks[0].Pose.Position));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortFramePartitionTest, "ContainerJugglers.Simulation.FramePartition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FPortFramePartitionTest::RunTest(const FString& Parameters)
{
	FPortSimulation Large;
	FPortSimulation Small;
	Large.Advance(33.25f);
	for (int32 Frame = 0; Frame < 3325; ++Frame)
	{
		Small.Advance(0.01f);
	}
	const FPortSnapshot& A = Large.GetSnapshot();
	const FPortSnapshot B = Small.GetSnapshot();
	bool bSame = A.Job == B.Job && A.Action == B.Action && A.ServiceTruck == B.ServiceTruck &&
		A.HandlingContainer == B.HandlingContainer && A.Carrier.Position.Equals(B.Carrier.Position, 0.1f) &&
		FMath::Abs(A.SpreaderHeight - B.SpreaderHeight) < 0.1f;
	for (int32 Index = 0; Index < TruckCount; ++Index)
	{
		bSame &= A.Trucks[Index].State == B.Trucks[Index].State &&
			A.Trucks[Index].Pose.Position.Equals(B.Trucks[Index].Pose.Position, 0.1f);
	}
	for (int32 Index = 0; Index < ContainerCount; ++Index)
	{
		bSame &= A.Containers[Index].Pose.Position.Equals(B.Containers[Index].Pose.Position, 0.1f);
	}
	TestTrue(TEXT("Equivalent elapsed time gives equivalent snapshots"), bSame);
	Small.Advance(0.f);
	Small.Advance(-1.f);
	TestTrue(TEXT("Nonpositive time does not advance"), Small.GetSnapshot().Carrier.Position.Equals(B.Carrier.Position));
	return true;
}
#endif
