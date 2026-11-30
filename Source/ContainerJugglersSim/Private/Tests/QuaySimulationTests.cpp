#include "QuaySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace ContainerJugglers;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuayScenarioTest, "ContainerJugglers.Quay.Scenario",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FQuayScenarioTest::RunTest(const FString& Parameters)
{
	FQuaySimulation Sim;
	const FQuaySnapshot Initial = Sim.GetSnapshot();
	FQuaySnapshot Previous = Initial;
	int32 TransferStage[QuayLayout::CargoCount] = {};
	bool bCustody = true;
	bool bContinuous = true;
	bool bStacks = true;
	bool bGated = true;
	bool bDirected = true;
	bool bStackerForward = true;
	bool bDockedBeforeCargo = true;
	bool bImportFaces[2] = {};
	bool bExportFaces[2] = {};
	bool bLoadedEdges[4] = {};
	bool bEmptyEdges[4] = {};
	bool bCrossedRows = false;
	bool bShipArrived = false;
	bool bShipDeparted = false;
	int32 LastImports = 0;
	int32 LastExports = 0;
	bool bProgress = true;

	for (int32 Tick = 0; Tick < 150000 && !Sim.GetSnapshot().bFaulted &&
		Sim.GetSnapshot().Phase != EQuayCallPhase::Complete; ++Tick)
	{
		Sim.Advance(0.02f);
		const FQuaySnapshot& S = Sim.GetSnapshot();
		bShipArrived |= S.ShipState == EQuayShipState::Docked;
		bShipDeparted |= S.ShipState == EQuayShipState::Departing &&
			S.Ship.Position.X > QuayLayout::ShipBerthX;
		bProgress &= S.ImportsCompleted >= LastImports && S.ImportsCompleted <= LastImports + 1 &&
			S.ExportsCompleted >= LastExports && S.ExportsCompleted <= LastExports + 1 &&
			(S.ExportsCompleted == 0 || S.ImportsCompleted == QuayLayout::ImportCount);
		LastImports = S.ImportsCompleted;
		LastExports = S.ExportsCompleted;
		bCrossedRows |= S.Stacker.Position.X > QuayLayout::CrossoverX - 1.f &&
			S.Stacker.Position.Y > QuayLayout::SouthLaneY + 100.f &&
			S.Stacker.Position.Y < QuayLayout::NorthLaneY - 100.f;
		const FVector StackerDelta = S.Stacker.Position - Previous.Stacker.Position;
		const bool bOnLane = FMath::Abs(S.Stacker.Position.Y - QuayLayout::SouthLaneY) < 0.1f ||
			FMath::Abs(S.Stacker.Position.Y - QuayLayout::NorthLaneY) < 0.1f;
		if (!StackerDelta.IsNearlyZero(0.01f) &&
			((bOnLane && FMath::Abs(StackerDelta.X) > 0.01f) ||
			 (FMath::Abs(S.Stacker.Position.X - QuayLayout::CrossoverX) < 0.1f && FMath::Abs(StackerDelta.Y) > 0.01f)))
		{
			const float Radians = FMath::DegreesToRadians(S.Stacker.Yaw);
			bStackerForward &= FVector::DotProduct(StackerDelta, FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0.f)) > 0.f;
		}

		const FVector TruckDelta = S.Truck.Position - Previous.Truck.Position;
		if (!TruckDelta.IsNearlyZero(0.01f))
		{
			int32 Edge = INDEX_NONE;
			if (FMath::Abs(S.Truck.Position.Y - QuayLayout::TruckQuayY) < 0.1f && TruckDelta.X > 0.f) Edge = 0;
			if (FMath::Abs(S.Truck.Position.X - QuayLayout::TruckEastX) < 0.1f && TruckDelta.Y > 0.f) Edge = 1;
			if (FMath::Abs(S.Truck.Position.Y - QuayLayout::TruckYardY) < 0.1f && TruckDelta.X < 0.f) Edge = 2;
			if (FMath::Abs(S.Truck.Position.X - QuayLayout::TruckWestX) < 0.1f && TruckDelta.Y < 0.f) Edge = 3;
			bDirected &= Edge != INDEX_NONE;
			if (Edge != INDEX_NONE)
			{
				(S.TruckCargo == INDEX_NONE ? bEmptyEdges : bLoadedEdges)[Edge] = true;
			}
		}

		int32 Occupied[QuayLayout::SlotCount][QuayLayout::StackLimit] = {};
		int32 TruckCargoCount = 0;
		int32 CraneCount = 0;
		int32 StackerCount = 0;
		for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
		{
			const FQuayCargoSnapshot& Box = S.Cargo[Id];
			const FQuayCargoSnapshot& Before = Previous.Cargo[Id];
			bContinuous &= FVector::Dist(Box.Pose.Position, Before.Pose.Position) < 25.f;
			bContinuous &= FMath::Abs(FMath::FindDeltaAngleDegrees(Before.Pose.Yaw, Box.Pose.Yaw)) < 3.f;
			if (Box.Location == EQuayCargoLocation::Truck)
			{
				++TruckCargoCount;
				bCustody &= S.TruckCargo == Id && Box.Pose.Position.Equals(QuayLayout::TruckCargoPosition(S.Truck), 0.1f);
			}
			if (Box.Location == EQuayCargoLocation::Crane)
			{
				++CraneCount;
				bCustody &= S.CraneCargo == Id && Box.Pose.Position.Equals(S.CraneSpreader.Position, 0.1f);
			}
			if (Box.Location == EQuayCargoLocation::Stacker)
			{
				++StackerCount;
				bCustody &= S.StackerCargo == Id && Box.Pose.Position.Equals(S.StackerSpreader.Position, 0.1f);
			}
			if (Box.Location == EQuayCargoLocation::Yard)
			{
				if (Box.Slot < 0 || Box.Slot >= QuayLayout::SlotCount ||
					Box.Level < 0 || Box.Level >= QuayLayout::StackLimit)
				{
					bStacks = false;
				}
				else
				{
					++Occupied[Box.Slot][Box.Level];
					bStacks &= Box.Pose.Position.Equals(QuayLayout::SlotPosition(Box.Slot, Box.Level), 0.1f);
				}
			}
			if (Box.Location != Before.Location)
			{
				const bool bImport = Id < QuayLayout::ImportCount;
				const EQuayCargoLocation ImportChain[] = { EQuayCargoLocation::Ship, EQuayCargoLocation::Crane,
					EQuayCargoLocation::Truck, EQuayCargoLocation::Stacker, EQuayCargoLocation::Yard };
				const EQuayCargoLocation ExportChain[] = { EQuayCargoLocation::Yard, EQuayCargoLocation::Stacker,
					EQuayCargoLocation::Truck, EQuayCargoLocation::Crane, EQuayCargoLocation::Ship };
				const EQuayCargoLocation* Chain = bImport ? ImportChain : ExportChain;
				const int32 Stage = TransferStage[Id]++;
				bCustody &= (bImport || Id < QuayLayout::ImportCount + QuayLayout::ExportCount) &&
					Stage < 4 && Before.Location == Chain[Stage] && Box.Location == Chain[Stage + 1];
				bContinuous &= Box.Pose.Position.Equals(Before.Pose.Position, 0.1f) &&
					FMath::Abs(FMath::FindDeltaAngleDegrees(Before.Pose.Yaw, Box.Pose.Yaw)) < 0.1f;
				if (Before.Location == EQuayCargoLocation::Ship || Box.Location == EQuayCargoLocation::Ship)
					bDockedBeforeCargo &= S.ShipState == EQuayShipState::Docked;
				if (bImport && Before.Location == EQuayCargoLocation::Ship)
					bProgress &= Id == S.ImportsCompleted && S.Phase == EQuayCallPhase::Unloading;
				if (!bImport && Before.Location == EQuayCargoLocation::Yard)
					bProgress &= Id == QuayLayout::ImportCount + S.ExportsCompleted && S.Phase == EQuayCallPhase::Loading;
				if (Before.Location == EQuayCargoLocation::Truck || Box.Location == EQuayCargoLocation::Truck)
				{
					const bool bCrane = Before.Location == EQuayCargoLocation::Crane || Box.Location == EQuayCargoLocation::Crane;
					bGated &= bCrane ? S.bTruckAtQuay : S.bTruckAtHandoff;
				}
				if (Before.Location == EQuayCargoLocation::Yard)
				{
					if (Before.Slot >= 0 && Before.Slot < QuayLayout::SlotCount)
						bExportFaces[Before.Slot / QuayLayout::Columns] = true;
					else bStacks = false;
					for (int32 Other = 0; Other < QuayLayout::CargoCount; ++Other)
					{
						const FQuayCargoSnapshot& Prior = Previous.Cargo[Other];
						bStacks &= Prior.Location != EQuayCargoLocation::Yard || Prior.Slot != Before.Slot || Prior.Level <= Before.Level;
					}
				}
				if (Box.Location == EQuayCargoLocation::Yard && Box.Slot >= 0 && Box.Slot < QuayLayout::SlotCount)
					bImportFaces[Box.Slot / QuayLayout::Columns] = true;
			}
		}
		bCustody &= TruckCargoCount <= 1 && CraneCount <= 1 && StackerCount <= 1 &&
			(TruckCargoCount == 0) == (S.TruckCargo == INDEX_NONE) &&
			(CraneCount == 0) == (S.CraneCargo == INDEX_NONE) &&
			(StackerCount == 0) == (S.StackerCargo == INDEX_NONE);
		for (int32 Slot = 0; Slot < QuayLayout::SlotCount; ++Slot)
		{
			for (int32 Level = 0; Level < QuayLayout::StackLimit; ++Level)
			{
				bStacks &= Occupied[Slot][Level] <= 1 &&
					(Level == 0 || Occupied[Slot][Level] == 0 || Occupied[Slot][Level - 1] == 1);
			}
		}
		Previous = S;
	}

	const FQuaySnapshot Finished = Sim.GetSnapshot();
	TestTrue(TEXT("Call completes without faults"), Finished.Phase == EQuayCallPhase::Complete && !Finished.bFaulted);
	TestTrue(TEXT("Four imports and three exports complete in order"), bProgress &&
		Finished.ImportsCompleted == QuayLayout::ImportCount && Finished.ExportsCompleted == QuayLayout::ExportCount);
	TestTrue(TEXT("Ship docks before transfers and departs"), bShipArrived && bDockedBeforeCargo && bShipDeparted &&
		Finished.ShipState == EQuayShipState::Gone);
	TestTrue(TEXT("Cargo has a single, ordered custody chain"), bCustody);
	TestTrue(TEXT("Transfers and movement preserve continuous cargo poses"), bContinuous);
	TestTrue(TEXT("Yard stacks are contiguous, bounded, and retrieved from the top"), bStacks);
	TestTrue(TEXT("Truck handoffs occur at the correct stop"), bGated);
	TestTrue(TEXT("Stacker drives around to serve both faces during both phases"),
		bCrossedRows && bStackerForward && bImportFaces[0] && bImportFaces[1] && bExportFaces[0] && bExportFaces[1]);
	bool bAllEdges = bDirected;
	for (int32 Edge = 0; Edge < 4; ++Edge) bAllEdges &= bLoadedEdges[Edge] && bEmptyEdges[Edge];
	TestTrue(TEXT("Loaded and empty truck legs follow the directed loop"), bAllEdges);
	for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
	{
		if (Id < QuayLayout::ImportCount)
		{
			TestTrue(TEXT("Each import reaches its planned yard slot"), TransferStage[Id] == 4 &&
				Finished.Cargo[Id].Location == EQuayCargoLocation::Yard &&
				Finished.Cargo[Id].Slot == QuayLayout::ImportDestinationSlot(Id) && Finished.Cargo[Id].bVisible);
		}
		else if (Id < QuayLayout::ImportCount + QuayLayout::ExportCount)
		{
			TestTrue(TEXT("Each export leaves on the ship"), TransferStage[Id] == 4 &&
				Finished.Cargo[Id].Location == EQuayCargoLocation::Ship && !Finished.Cargo[Id].bVisible);
		}
		else
		{
			TestTrue(TEXT("Retained stock stays in place"), TransferStage[Id] == 0 &&
				Finished.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position, 0.1f));
		}
	}
	TestTrue(TEXT("Empty truck remains parked at quay"), Finished.bTruckAtQuay && Finished.TruckCargo == INDEX_NONE);
	Sim.Advance(100.f);
	TestTrue(TEXT("Completed call remains stable"), Sim.GetSnapshot().Ship.Position.Equals(Finished.Ship.Position) &&
		Sim.GetSnapshot().Cargo[0].Pose.Position.Equals(Finished.Cargo[0].Pose.Position));
	Sim.Reset();
	const FQuaySnapshot& Reset = Sim.GetSnapshot();
	bool bReset = Reset.Phase == Initial.Phase && Reset.ShipState == Initial.ShipState &&
		Reset.Ship.Position.Equals(Initial.Ship.Position) && Reset.Truck.Position.Equals(Initial.Truck.Position) &&
		Reset.ImportsCompleted == 0 && Reset.ExportsCompleted == 0 && !Reset.bFaulted;
	for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
	{
		bReset &= Reset.Cargo[Id].Location == Initial.Cargo[Id].Location &&
			Reset.Cargo[Id].Slot == Initial.Cargo[Id].Slot && Reset.Cargo[Id].Level == Initial.Cargo[Id].Level &&
			Reset.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position) && Reset.Cargo[Id].bVisible;
	}
	TestTrue(TEXT("Reset restores the whole call"), bReset);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuayPartitionTest, "ContainerJugglers.Quay.FramePartition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FQuayPartitionTest::RunTest(const FString& Parameters)
{
	FQuaySimulation Large;
	FQuaySimulation Small;
	bool bSame = true;
	for (int32 Checkpoint = 0; Checkpoint < 10; ++Checkpoint)
	{
		Large.Advance(50.f);
		for (int32 Frame = 0; Frame < 500; ++Frame) Small.Advance(0.1f);
		const FQuaySnapshot& A = Large.GetSnapshot();
		const FQuaySnapshot& B = Small.GetSnapshot();
		bSame &= A.Phase == B.Phase && A.ShipState == B.ShipState && A.ImportsCompleted == B.ImportsCompleted &&
			A.ExportsCompleted == B.ExportsCompleted && A.TruckCargo == B.TruckCargo &&
			A.CraneCargo == B.CraneCargo && A.StackerCargo == B.StackerCargo &&
			A.Ship.Position.Equals(B.Ship.Position, 0.1f) && A.Truck.Position.Equals(B.Truck.Position, 0.1f) &&
			A.Stacker.Position.Equals(B.Stacker.Position, 0.1f) &&
			A.CraneSpreader.Position.Equals(B.CraneSpreader.Position, 0.1f) &&
			A.StackerSpreader.Position.Equals(B.StackerSpreader.Position, 0.1f);
		for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
		{
			bSame &= A.Cargo[Id].Location == B.Cargo[Id].Location &&
				A.Cargo[Id].Slot == B.Cargo[Id].Slot && A.Cargo[Id].Level == B.Cargo[Id].Level &&
				A.Cargo[Id].Pose.Position.Equals(B.Cargo[Id].Pose.Position, 0.1f);
		}
	}
	TestTrue(TEXT("Frame partitioning produces equivalent states"), bSame);
	const FQuaySnapshot Before = Small.GetSnapshot();
	Small.Advance(0.f);
	Small.Advance(-1.f);
	TestTrue(TEXT("Nonpositive time does not advance"), Small.GetSnapshot().Ship.Position.Equals(Before.Ship.Position) &&
		Small.GetSnapshot().Truck.Position.Equals(Before.Truck.Position));
	return true;
}
#endif
