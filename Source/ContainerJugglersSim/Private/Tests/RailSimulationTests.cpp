#include "RailSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace ContainerJugglers;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRailScenarioTest, "ContainerJugglers.Rail.Scenario",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FRailScenarioTest::RunTest(const FString& Parameters)
{
	FRailSimulation Sim;
	const FRailSnapshot Initial = Sim.GetSnapshot();
	FRailSnapshot Previous = Initial;
	int32 Pickups[RailLayout::CargoCount] = {};
	int32 Placements[RailLayout::CargoCount] = {};
	bool bCustody = true, bStacks = true, bContinuous = true, bClearance = true;
	bool bSequence = true, bForward = true, bGeometry = true, bVisibility = true;
	bool bStayedAtBerth = true;
	bool bArrivingAtWestEdge = false, bDepartingAtEastEdge = false, bGoneOnlyAfterEastEdge = true;
	const float RailOffsetX = static_cast<float>(SharedWorldLayout::RailOffset().X);
	TestTrue(TEXT("Inbound locomotive starts fully west of the shared map"),
		Initial.TrainState == ERailTrainState::Arriving &&
		Initial.Locomotive.Position.X + RailLayout::LocomotiveLength * 0.5f + RailOffsetX < SharedWorldLayout::MinX);
	TestTrue(TEXT("Inbound rear wagon starts fully west of the shared map"),
		Initial.Wagons[RailLayout::WagonCount - 1].Pose.Position.X + RailLayout::WagonLength * 0.5f + RailOffsetX < SharedWorldLayout::MinX);
	bool InitialSlots[RailLayout::SlotCount] = {};
	for (const FRailCargoSnapshot& Box : Initial.Cargo)
		if (Box.Location == ERailCargoLocation::Yard && Box.Slot >= 0 && Box.Slot < RailLayout::SlotCount)
			InitialSlots[Box.Slot] = true;
	for (int32 Wagon = 0; Wagon < RailLayout::WagonCount; ++Wagon)
		TestTrue(TEXT("Inbound wagon starts loaded"), Initial.Wagons[Wagon].Cargo == Wagon &&
			Initial.Cargo[Wagon].Location == ERailCargoLocation::Wagon && Initial.Cargo[Wagon].Slot == Wagon);
	bool bDense = true;
	for (bool bOccupied : InitialSlots) bDense &= bOccupied;
	TestTrue(TEXT("All yard footprints initially contain stock"), bDense);
	TestTrue(TEXT("The first export is buried under the sole blocker"),
		Initial.Cargo[RailLayout::ExportCargoId(0)].Location == ERailCargoLocation::Yard &&
		Initial.Cargo[RailLayout::BlockerCargoId].Location == ERailCargoLocation::Yard &&
		Initial.Cargo[RailLayout::ExportCargoId(0)].Slot == Initial.Cargo[RailLayout::BlockerCargoId].Slot &&
		Initial.Cargo[RailLayout::ExportCargoId(0)].Level + 1 == Initial.Cargo[RailLayout::BlockerCargoId].Level);
	int32 Tick = 0;
	for (; Tick < 50000 && !Sim.GetSnapshot().bFaulted && Sim.GetSnapshot().Phase != ERailCallPhase::Complete; ++Tick)
	{
		Sim.Advance(0.02f);
		const FRailSnapshot& S = Sim.GetSnapshot();
		const float RearX = static_cast<float>(S.Wagons[RailLayout::WagonCount - 1].Pose.Position.X) -
			RailLayout::WagonLength * 0.5f + RailOffsetX;
		const float FrontX = static_cast<float>(S.Locomotive.Position.X) + RailLayout::LocomotiveLength * 0.5f + RailOffsetX;
		bArrivingAtWestEdge |= S.TrainState == ERailTrainState::Arriving &&
			FrontX > SharedWorldLayout::MinX && RearX <= SharedWorldLayout::MinX;
		bDepartingAtEastEdge |= S.TrainState == ERailTrainState::Departing &&
			FrontX > SharedWorldLayout::MaxX && RearX <= SharedWorldLayout::MaxX;
		bGoneOnlyAfterEastEdge &= S.TrainState != ERailTrainState::Gone || RearX > SharedWorldLayout::MaxX;
		bForward &= S.Locomotive.Position.X >= Previous.Locomotive.Position.X &&
			S.Locomotive.Position.Y == RailLayout::TrackY && S.Locomotive.Yaw == 0.f;
		bStayedAtBerth &= S.TrainState != ERailTrainState::Berthed || S.Locomotive.Position.X == RailLayout::BerthX;
		bSequence &= S.ImportsCompleted >= Previous.ImportsCompleted && S.ImportsCompleted <= Previous.ImportsCompleted + 1 &&
			S.ReshufflesCompleted >= Previous.ReshufflesCompleted && S.ReshufflesCompleted <= 1 &&
			S.ExportsCompleted >= Previous.ExportsCompleted && S.ExportsCompleted <= Previous.ExportsCompleted + 1 &&
			(S.ReshufflesCompleted == 0 || S.ImportsCompleted == RailLayout::ImportCount) &&
			(S.ExportsCompleted == 0 || S.ReshufflesCompleted == 1);
		const FVector CraneDelta = S.CraneSpreader.Position - Previous.CraneSpreader.Position;
		bContinuous &= CraneDelta.Size() < 15.f && FVector::Dist(S.Locomotive.Position, Previous.Locomotive.Position) < 15.f;
		if (FMath::Abs(CraneDelta.X) > 0.001f || FMath::Abs(CraneDelta.Y) > 0.001f)
			bClearance &= S.CraneSpreader.Position.Z >= RailLayout::CraneClearHeight - 0.1f &&
				Previous.CraneSpreader.Position.Z >= RailLayout::CraneClearHeight - 0.1f;
		bGeometry &= FMath::Abs(S.CraneGantryX - S.CraneSpreader.Position.X) < 0.01f &&
			S.CraneSpreader.Yaw == 0.f && S.CraneGantryX >= RailLayout::CraneMinX && S.CraneGantryX <= RailLayout::CraneMaxX;
		int32 Occupied[RailLayout::SlotCount][RailLayout::StackLimit] = {};
		int32 CraneCount = 0, WagonCounts[RailLayout::WagonCount] = {};
		for (int32 Id = 0; Id < RailLayout::CargoCount; ++Id)
		{
			const FRailCargoSnapshot& Box = S.Cargo[Id];
			const FRailCargoSnapshot& Before = Previous.Cargo[Id];
			bVisibility &= Box.bVisible == (Box.Location != ERailCargoLocation::Wagon || S.TrainState != ERailTrainState::Gone);
			bContinuous &= FVector::Dist(Box.Pose.Position, Before.Pose.Position) < 15.f && Box.Pose.Yaw == 0.f;
			if (Box.Location == ERailCargoLocation::Wagon)
			{
				if (Box.Slot < 0 || Box.Slot >= RailLayout::WagonCount) bCustody = false;
				else
				{
					++WagonCounts[Box.Slot];
					bCustody &= S.Wagons[Box.Slot].Cargo == Id && Box.Level == INDEX_NONE &&
						Box.Pose.Position.Equals(RailLayout::WagonCargoPosition(Box.Slot, static_cast<float>(S.Locomotive.Position.X)), 0.1f);
				}
			}
			else if (Box.Location == ERailCargoLocation::Crane)
			{
				++CraneCount;
				bCustody &= S.CraneCargo == Id && Box.Slot == INDEX_NONE && Box.Level == INDEX_NONE &&
					Box.Pose.Position.Equals(S.CraneSpreader.Position, 0.1f);
				// A carried box must not intersect stationary boxes, even during hoisting.
				for (int32 Other = 0; Other < RailLayout::CargoCount; ++Other)
				{
					const FRailCargoSnapshot& OtherBox = S.Cargo[Other];
					if (OtherBox.Location == ERailCargoLocation::Crane) continue;
					const FVector D = Box.Pose.Position - OtherBox.Pose.Position;
					bClearance &= FMath::Abs(D.X) >= ContainerLength - 0.01f ||
						FMath::Abs(D.Y) >= ContainerWidth - 0.01f || FMath::Abs(D.Z) >= ContainerHeight - 0.01f;
				}
			}
			else if (Box.Location == ERailCargoLocation::Yard)
			{
				if (Box.Slot < 0 || Box.Slot >= RailLayout::SlotCount || Box.Level < 0 || Box.Level >= RailLayout::StackLimit) bStacks = false;
				else
				{
					++Occupied[Box.Slot][Box.Level];
					bStacks &= Box.Pose.Position.Equals(RailLayout::SlotPosition(Box.Slot, Box.Level), 0.1f);
				}
			}
			if (Box.Location != Before.Location)
			{
				bContinuous &= Box.Pose.Position.Equals(Before.Pose.Position, 0.1f);
				bSequence &= S.TrainState == ERailTrainState::Berthed;
				if (Box.Location == ERailCargoLocation::Crane)
				{
					++Pickups[Id];
					if (Before.Location == ERailCargoLocation::Yard)
						for (int32 Other = 0; Other < RailLayout::CargoCount; ++Other)
						{
							const FRailCargoSnapshot& Prior = Previous.Cargo[Other];
							bStacks &= Prior.Location != ERailCargoLocation::Yard || Prior.Slot != Before.Slot || Prior.Level <= Before.Level;
						}
				}
				else { ++Placements[Id]; bCustody &= Before.Location == ERailCargoLocation::Crane; }
			}
		}
		bCustody &= CraneCount <= 1 && (CraneCount == 0) == (S.CraneCargo == INDEX_NONE);
		for (int32 I = 0; I < RailLayout::WagonCount; ++I)
		{
			bCustody &= WagonCounts[I] <= 1 && (WagonCounts[I] == 0) == (S.Wagons[I].Cargo == INDEX_NONE);
			bGeometry &= S.Wagons[I].Pose.Position.Equals(RailLayout::WagonPose(I, static_cast<float>(S.Locomotive.Position.X)).Position, 0.1f);
		}
		for (int32 Slot = 0; Slot < RailLayout::SlotCount; ++Slot)
			for (int32 Level = 0; Level < RailLayout::StackLimit; ++Level)
				bStacks &= Occupied[Slot][Level] <= 1 && (Level == 0 || Occupied[Slot][Level] == 0 || Occupied[Slot][Level - 1] == 1);
		Previous = S;
	}
	const FRailSnapshot Finished = Sim.GetSnapshot();
	TestTrue(TEXT("Rail call completes without fault"), Finished.Phase == ERailCallPhase::Complete && !Finished.bFaulted);
	TestTrue(TEXT("Train enters across the west edge while arriving"), bArrivingAtWestEdge);
	TestTrue(TEXT("Train holds at the berth throughout service"), bStayedAtBerth);
	TestTrue(TEXT("Imports precede exactly one reshuffle and exports"), bSequence && Finished.ImportsCompleted == 3 && Finished.ReshufflesCompleted == 1 && Finished.ExportsCompleted == 3);
	TestTrue(TEXT("Train remains active while crossing the east edge and is gone only after clearing it"),
		bForward && bDepartingAtEastEdge && bGoneOnlyAfterEastEdge && Finished.TrainState == ERailTrainState::Gone &&
		Finished.Wagons[RailLayout::WagonCount - 1].Pose.Position.X - RailLayout::WagonLength * 0.5f + RailOffsetX > SharedWorldLayout::MaxX);
	TestTrue(TEXT("Cargo custody, visibility and capacity remain valid"), bCustody && bStacks && bVisibility);
	TestTrue(TEXT("Crane and cargo travel continuously without clipping"), bContinuous && bClearance && bGeometry);
	for (int32 Id = 0; Id < RailLayout::CargoCount; ++Id)
	{
		if (Id < RailLayout::ImportCount)
			TestTrue(TEXT("Import unloaded once into its predetermined slot"), Pickups[Id] == 1 && Placements[Id] == 1 &&
				Finished.Cargo[Id].Location == ERailCargoLocation::Yard && Finished.Cargo[Id].Slot == RailLayout::ImportDestinationSlot(Id) &&
				Finished.Cargo[Id].Level == RailLayout::ImportDestinationLevel(Id));
		else if (Id < RailLayout::ImportCount + RailLayout::ExportCount)
			TestTrue(TEXT("Distinct export loaded once into its predetermined wagon"), Pickups[Id] == 1 && Placements[Id] == 1 &&
				Finished.Cargo[Id].Location == ERailCargoLocation::Wagon && Finished.Cargo[Id].Slot == RailLayout::ExportWagon(Id - RailLayout::ImportCount));
		else if (Id == RailLayout::BlockerCargoId)
			TestTrue(TEXT("Only blocker is reshuffled"), Pickups[Id] == 1 && Placements[Id] == 1 &&
				Finished.Cargo[Id].Location == ERailCargoLocation::Yard && Finished.Cargo[Id].Slot == RailLayout::ReshuffleSlot &&
				Finished.Cargo[Id].Level == RailLayout::ReshuffleLevel);
		else TestTrue(TEXT("Other retained stock remains untouched"), Pickups[Id] == 0 && Placements[Id] == 0 &&
			Finished.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position, 0.1f));
	}
	Sim.Advance(100.f);
	TestTrue(TEXT("Completed train remains stopped"), Sim.GetSnapshot().Locomotive.Position.Equals(Finished.Locomotive.Position));
	Sim.Reset();
	const FRailSnapshot& Reset = Sim.GetSnapshot();
	bool bReset = Reset.Phase == Initial.Phase && Reset.TrainState == Initial.TrainState && !Reset.bFaulted &&
		Reset.Locomotive.Position.Equals(Initial.Locomotive.Position) && Reset.CraneSpreader.Position.Equals(Initial.CraneSpreader.Position);
	for (int32 I = 0; I < RailLayout::WagonCount; ++I) bReset &= Reset.Wagons[I].Cargo == Initial.Wagons[I].Cargo && Reset.Wagons[I].Pose.Position.Equals(Initial.Wagons[I].Pose.Position);
	for (int32 Id = 0; Id < RailLayout::CargoCount; ++Id) bReset &= Reset.Cargo[Id].Location == Initial.Cargo[Id].Location &&
		Reset.Cargo[Id].Slot == Initial.Cargo[Id].Slot && Reset.Cargo[Id].Level == Initial.Cargo[Id].Level &&
		Reset.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position) && Reset.Cargo[Id].bVisible == Initial.Cargo[Id].bVisible;
	TestTrue(TEXT("Reset restores train, crane and cargo"), bReset);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRailPartitionTest, "ContainerJugglers.Rail.FramePartition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FRailPartitionTest::RunTest(const FString& Parameters)
{
	FRailSimulation Large, Small;
	bool bSame = true;
	for (int32 Checkpoint = 0; Checkpoint < 12; ++Checkpoint)
	{
		Large.Advance(50.f);
		for (int32 Frame = 0; Frame < 500; ++Frame) Small.Advance(0.1f);
		const FRailSnapshot& A = Large.GetSnapshot();
		const FRailSnapshot& B = Small.GetSnapshot();
		bSame &= A.Phase == B.Phase && A.TrainState == B.TrainState && A.ImportsCompleted == B.ImportsCompleted &&
			A.ReshufflesCompleted == B.ReshufflesCompleted && A.ExportsCompleted == B.ExportsCompleted && A.CraneCargo == B.CraneCargo &&
			A.Locomotive.Position.Equals(B.Locomotive.Position, 0.1f) && A.CraneSpreader.Position.Equals(B.CraneSpreader.Position, 0.1f);
		for (int32 I = 0; I < RailLayout::WagonCount; ++I) bSame &= A.Wagons[I].Cargo == B.Wagons[I].Cargo && A.Wagons[I].Pose.Position.Equals(B.Wagons[I].Pose.Position, 0.1f);
		for (int32 Id = 0; Id < RailLayout::CargoCount; ++Id) bSame &= A.Cargo[Id].Location == B.Cargo[Id].Location &&
			A.Cargo[Id].Slot == B.Cargo[Id].Slot && A.Cargo[Id].Level == B.Cargo[Id].Level && A.Cargo[Id].Pose.Position.Equals(B.Cargo[Id].Pose.Position, 0.1f);
	}
	TestTrue(TEXT("Frame partitioning produces equivalent states"), bSame);
	const FRailSnapshot Before = Small.GetSnapshot();
	Small.Advance(0.f); Small.Advance(-1.f);
	TestTrue(TEXT("Nonpositive time does not advance"), Small.GetSnapshot().Locomotive.Position.Equals(Before.Locomotive.Position));
	return true;
}
#endif
