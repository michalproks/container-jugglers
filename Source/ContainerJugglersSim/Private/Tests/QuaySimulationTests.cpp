#include "QuaySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace ContainerJugglers;

namespace
{
	bool TruckFootprintsOverlap(const FPose& A, const FPose& B)
	{
		const float RA = FMath::DegreesToRadians(A.Yaw), RB = FMath::DegreesToRadians(B.Yaw);
		const FVector Ax(FMath::Cos(RA), FMath::Sin(RA), 0.f), Ay(-Ax.Y, Ax.X, 0.f);
		const FVector Bx(FMath::Cos(RB), FMath::Sin(RB), 0.f), By(-Bx.Y, Bx.X, 0.f);
		const FVector Axes[] = { Ax, Ay, Bx, By };
		for (const FVector& Axis : Axes)
		{
			const float Radius = QuayLayout::TruckLength * 0.5f * (FMath::Abs(FVector::DotProduct(Ax, Axis)) + FMath::Abs(FVector::DotProduct(Bx, Axis))) +
				QuayLayout::TruckWidth * 0.5f * (FMath::Abs(FVector::DotProduct(Ay, Axis)) + FMath::Abs(FVector::DotProduct(By, Axis)));
			if (FMath::Abs(FVector::DotProduct(B.Position - A.Position, Axis)) >= Radius) return false;
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuayScenarioTest, "ContainerJugglers.Quay.Scenario",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FQuayScenarioTest::RunTest(const FString& Parameters)
{
	FQuaySimulation Sim;
	const FQuaySnapshot Initial = Sim.GetSnapshot();
	FQuaySnapshot Previous = Initial;
	int32 TransferStage[QuayLayout::CargoCount] = {};
	int32 LastArrival[2] = { 0, INDEX_NONE };
	bool bSpacing = true, bFifo = true, bCustody = true, bContinuous = true, bStacks = true;
	bool bGated = true, bProgress = true, bTurn = false, bNoPivot = true;
	bool bMoving[QuayLayout::TruckCount] = {}, bQueued[2] = {};
	bool bCraneTruckOverlap = false, bStackerTruckOverlap = false, bHandlerOverlap = false;
	bool bImportFaces[2] = {}, bExportFaces[2] = {}, bCrossedRows = false, bStackerForward = true;
	int32 Tick = 0;
	for (; Tick < 32500 && !Sim.GetSnapshot().bFaulted && Sim.GetSnapshot().Phase != EQuayCallPhase::Complete; ++Tick)
	{
		Sim.Advance(0.02f);
		const FQuaySnapshot& S = Sim.GetSnapshot();
		bProgress &= S.ImportsCompleted >= Previous.ImportsCompleted && S.ImportsCompleted <= Previous.ImportsCompleted + 1 &&
			S.ExportsCompleted >= Previous.ExportsCompleted && S.ExportsCompleted <= Previous.ExportsCompleted + 1 &&
			(S.ExportsCompleted == 0 || S.ImportsCompleted == QuayLayout::ImportCount);
		bool bAnyTruckMoving = false;
		for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
		{
			const FQuayTruckSnapshot& T = S.Trucks[I];
			const FQuayTruckSnapshot& P = Previous.Trucks[I];
			const float Distance = FVector::Dist(T.Pose.Position, P.Pose.Position);
			const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(P.Pose.Yaw, T.Pose.Yaw));
			bMoving[I] |= Distance > 0.1f;
			bAnyTruckMoving |= Distance > 0.1f;
			bNoPivot &= Angle < 0.001f || Distance > 0.1f;
			bTurn |= Angle > 0.1f && Distance > 0.1f;
			bContinuous &= Distance < 9.f && Angle < 2.f && T.RouteDistance >= P.RouteDistance;
			for (int32 J = I + 1; J < QuayLayout::TruckCount; ++J)
			{
				double Gap = FMath::Fmod(FMath::Abs(T.RouteDistance - S.Trucks[J].RouteDistance), static_cast<double>(QuayLayout::TruckLoopLength));
				Gap = FMath::Min(Gap, static_cast<double>(QuayLayout::TruckLoopLength) - Gap);
				bSpacing &= Gap >= QuayLayout::TruckSpacing - 0.1 && !TruckFootprintsOverlap(T.Pose, S.Trucks[J].Pose);
			}
			for (int32 Station = 0; Station < 2; ++Station)
			{
				const bool bAt = Station == 0 ? T.bAtQuay : T.bAtHandoff;
				const bool bWasAt = Station == 0 ? P.bAtQuay : P.bAtHandoff;
				if (bAt && !bWasAt)
				{
					if (LastArrival[Station] != INDEX_NONE) bFifo &= I == (LastArrival[Station] + 1) % QuayLayout::TruckCount;
					LastArrival[Station] = I;
				}
				if (bAt)
				{
					for (int32 J = 0; J < QuayLayout::TruckCount; ++J)
					{
						if (I == J) continue;
						double Behind = FMath::Fmod(T.RouteDistance - S.Trucks[J].RouteDistance, static_cast<double>(QuayLayout::TruckLoopLength));
						if (Behind < 0) Behind += QuayLayout::TruckLoopLength;
						bQueued[Station] |= Behind >= QuayLayout::TruckSpacing - 0.1 && Behind < QuayLayout::TruckSpacing + 10 &&
							FMath::Abs(S.Trucks[J].RouteDistance - Previous.Trucks[J].RouteDistance) < 0.01;
					}
				}
			}
		}
		const bool bCraneMoving = !S.CraneSpreader.Position.Equals(Previous.CraneSpreader.Position, 0.01f);
		const bool bStackerMoving = !S.Stacker.Position.Equals(Previous.Stacker.Position, 0.01f) ||
			!S.StackerSpreader.Position.Equals(Previous.StackerSpreader.Position, 0.01f);
		bCraneTruckOverlap |= bCraneMoving && bAnyTruckMoving;
		bStackerTruckOverlap |= bStackerMoving && bAnyTruckMoving;
		bHandlerOverlap |= bCraneMoving && bStackerMoving;
		bCrossedRows |= S.Stacker.Position.X > QuayLayout::CrossoverX - 1.f &&
			S.Stacker.Position.Y > QuayLayout::SouthLaneY + 100.f && S.Stacker.Position.Y < QuayLayout::NorthLaneY - 100.f;
		const FVector Delta = S.Stacker.Position - Previous.Stacker.Position;
		const bool bLane = FMath::Abs(S.Stacker.Position.Y - QuayLayout::SouthLaneY) < 0.1f ||
			FMath::Abs(S.Stacker.Position.Y - QuayLayout::NorthLaneY) < 0.1f;
		if (!Delta.IsNearlyZero(0.01f) && ((bLane && FMath::Abs(Delta.X) > 0.01f) ||
			(FMath::Abs(S.Stacker.Position.X - QuayLayout::CrossoverX) < 0.1f && FMath::Abs(Delta.Y) > 0.01f)))
		{
			const float R = FMath::DegreesToRadians(S.Stacker.Yaw);
			bStackerForward &= FVector::DotProduct(Delta, FVector(FMath::Cos(R), FMath::Sin(R), 0.f)) > 0.f;
		}
		int32 Occupied[QuayLayout::SlotCount][QuayLayout::StackLimit] = {};
		int32 CraneCount = 0, StackerCount = 0, TruckCargoCounts[QuayLayout::TruckCount] = {};
		for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
		{
			const FQuayCargoSnapshot& Box = S.Cargo[Id];
			const FQuayCargoSnapshot& Before = Previous.Cargo[Id];
			bContinuous &= FVector::Dist(Box.Pose.Position, Before.Pose.Position) < 25.f &&
				FMath::Abs(FMath::FindDeltaAngleDegrees(Before.Pose.Yaw, Box.Pose.Yaw)) < 3.f;
			if (Box.Location == EQuayCargoLocation::Truck)
			{
				int32 Owner = INDEX_NONE;
				for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
					if (S.Trucks[I].Cargo == Id) { bCustody &= Owner == INDEX_NONE; Owner = I; ++TruckCargoCounts[I]; }
				bCustody &= Owner != INDEX_NONE;
				if (Owner != INDEX_NONE) bCustody &= Box.Pose.Position.Equals(QuayLayout::TruckCargoPosition(S.Trucks[Owner].Pose), 0.1f);
			}
			if (Box.Location == EQuayCargoLocation::Crane) { ++CraneCount; bCustody &= S.CraneCargo == Id && Box.Pose.Position.Equals(S.CraneSpreader.Position, 0.1f); }
			if (Box.Location == EQuayCargoLocation::Stacker) { ++StackerCount; bCustody &= S.StackerCargo == Id && Box.Pose.Position.Equals(S.StackerSpreader.Position, 0.1f); }
			if (Box.Location == EQuayCargoLocation::Yard)
			{
				if (Box.Slot < 0 || Box.Slot >= QuayLayout::SlotCount || Box.Level < 0 || Box.Level >= QuayLayout::StackLimit) bStacks = false;
				else { ++Occupied[Box.Slot][Box.Level]; bStacks &= Box.Pose.Position.Equals(QuayLayout::SlotPosition(Box.Slot, Box.Level), 0.1f); }
			}
			if (Box.Location != Before.Location)
			{
				const bool bImport = Id < QuayLayout::ImportCount;
				const EQuayCargoLocation Imports[] = { EQuayCargoLocation::Ship, EQuayCargoLocation::Crane, EQuayCargoLocation::Truck, EQuayCargoLocation::Stacker, EQuayCargoLocation::Yard };
				const EQuayCargoLocation Exports[] = { EQuayCargoLocation::Yard, EQuayCargoLocation::Stacker, EQuayCargoLocation::Truck, EQuayCargoLocation::Crane, EQuayCargoLocation::Ship };
				const EQuayCargoLocation* Chain = bImport ? Imports : Exports;
				const int32 Stage = TransferStage[Id]++;
				bCustody &= Id < QuayLayout::ImportCount + QuayLayout::ExportCount && Stage < 4;
				if (Stage < 4) bCustody &= Before.Location == Chain[Stage] && Box.Location == Chain[Stage + 1];
				bContinuous &= Box.Pose.Position.Equals(Before.Pose.Position, 0.1f) && FMath::Abs(FMath::FindDeltaAngleDegrees(Before.Pose.Yaw, Box.Pose.Yaw)) < 0.1f;
				if (Before.Location == EQuayCargoLocation::Ship || Box.Location == EQuayCargoLocation::Ship) bGated &= S.ShipState == EQuayShipState::Docked;
				if (Before.Location == EQuayCargoLocation::Truck || Box.Location == EQuayCargoLocation::Truck)
				{
					const bool bCrane = Before.Location == EQuayCargoLocation::Crane || Box.Location == EQuayCargoLocation::Crane;
					bool bFound = false;
					for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
						if (Previous.Trucks[I].Cargo == Id || S.Trucks[I].Cargo == Id) bFound |= bCrane ? S.Trucks[I].bAtQuay : S.Trucks[I].bAtHandoff;
					bGated &= bFound;
				}
				if (Before.Location == EQuayCargoLocation::Yard && Before.Slot >= 0 && Before.Slot < QuayLayout::SlotCount)
				{
					bExportFaces[Before.Slot / QuayLayout::Columns] = true;
					for (int32 Other = 0; Other < QuayLayout::CargoCount; ++Other)
					{
						const FQuayCargoSnapshot& Prior = Previous.Cargo[Other];
						bStacks &= Prior.Location != EQuayCargoLocation::Yard || Prior.Slot != Before.Slot || Prior.Level <= Before.Level;
					}
				}
				if (Box.Location == EQuayCargoLocation::Yard && Box.Slot >= 0 && Box.Slot < QuayLayout::SlotCount) bImportFaces[Box.Slot / QuayLayout::Columns] = true;
				if (!bImport) bProgress &= S.ImportsCompleted == QuayLayout::ImportCount;
			}
		}
		bCustody &= CraneCount <= 1 && StackerCount <= 1 && (CraneCount == 0) == (S.CraneCargo == INDEX_NONE) && (StackerCount == 0) == (S.StackerCargo == INDEX_NONE);
		for (int32 I = 0; I < QuayLayout::TruckCount; ++I) bCustody &= TruckCargoCounts[I] <= 1 &&
			(TruckCargoCounts[I] == 0) == (S.Trucks[I].Cargo == INDEX_NONE);
		for (int32 Slot = 0; Slot < QuayLayout::SlotCount; ++Slot)
			for (int32 Level = 0; Level < QuayLayout::StackLimit; ++Level)
				bStacks &= Occupied[Slot][Level] <= 1 && (Level == 0 || Occupied[Slot][Level] == 0 || Occupied[Slot][Level - 1] == 1);
		Previous = S;
	}
	const FQuaySnapshot Finished = Sim.GetSnapshot();
	TestTrue(TEXT("Call completes within 650 simulated seconds"), Finished.Phase == EQuayCallPhase::Complete && !Finished.bFaulted);
	TestTrue(TEXT("Four imports precede three exports"), bProgress && Finished.ImportsCompleted == 4 && Finished.ExportsCompleted == 3);
	TestTrue(TEXT("Both stations queue in FIFO order with safe following distances"), bSpacing && bFifo && bQueued[0] && bQueued[1]);
	TestTrue(TEXT("All three trucks drive"), bMoving[0] && bMoving[1] && bMoving[2]);
	TestTrue(TEXT("Turns are continuous and never pivot in place"), bContinuous && bTurn && bNoPivot);
	TestTrue(TEXT("Truck travel overlaps crane and stacker work, and both handlers overlap"), bCraneTruckOverlap && bStackerTruckOverlap && bHandlerOverlap);
	TestTrue(TEXT("Cargo has single custody and station-gated transfers"), bCustody && bGated);
	TestTrue(TEXT("Stacks are contiguous and retrieved from the top"), bStacks);
	TestTrue(TEXT("Stacker serves both faces via crossover"), bCrossedRows && bStackerForward && bImportFaces[0] && bImportFaces[1] && bExportFaces[0] && bExportFaces[1]);
	for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
	{
		if (Id < QuayLayout::ImportCount) TestTrue(TEXT("Import reaches its yard slot"), TransferStage[Id] == 4 && Finished.Cargo[Id].Location == EQuayCargoLocation::Yard && Finished.Cargo[Id].Slot == QuayLayout::ImportDestinationSlot(Id));
		else if (Id < QuayLayout::ImportCount + QuayLayout::ExportCount) TestTrue(TEXT("Export leaves on ship"), TransferStage[Id] == 4 && Finished.Cargo[Id].Location == EQuayCargoLocation::Ship && !Finished.Cargo[Id].bVisible);
		else TestTrue(TEXT("Retained stock stays put"), TransferStage[Id] == 0 && Finished.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position, 0.1f));
	}
	bool bParked[QuayLayout::TruckCount] = {};
	for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
	{
		TestTrue(TEXT("Truck parked empty on loop"), Finished.Trucks[I].Cargo == INDEX_NONE && Finished.Trucks[I].Pose.Position.Equals(QuayLayout::TruckLoopPose(static_cast<float>(Finished.Trucks[I].RouteDistance)).Position, 0.1f));
		for (int32 J = 0; J < QuayLayout::TruckCount; ++J)
			if (Finished.Trucks[I].Pose.Position.Equals(QuayLayout::TruckLoopPose(-J * QuayLayout::TruckSpacing).Position, 0.1f)) bParked[J] = true;
	}
	TestTrue(TEXT("Fleet parks in the quay queue"), bParked[0] && bParked[1] && bParked[2]);
	Sim.Advance(100.f);
	for (int32 I = 0; I < QuayLayout::TruckCount; ++I) TestTrue(TEXT("Parked truck remains stable"), Sim.GetSnapshot().Trucks[I].Pose.Position.Equals(Finished.Trucks[I].Pose.Position, 0.1f));
	Sim.Reset();
	const FQuaySnapshot& Reset = Sim.GetSnapshot();
	bool bReset = Reset.Phase == Initial.Phase && Reset.ShipState == Initial.ShipState && Reset.Ship.Position.Equals(Initial.Ship.Position) && !Reset.bFaulted;
	for (int32 I = 0; I < QuayLayout::TruckCount; ++I) bReset &= Reset.Trucks[I].RouteDistance == Initial.Trucks[I].RouteDistance && Reset.Trucks[I].Cargo == INDEX_NONE && Reset.Trucks[I].Pose.Position.Equals(Initial.Trucks[I].Pose.Position);
	for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id) bReset &= Reset.Cargo[Id].Location == Initial.Cargo[Id].Location && Reset.Cargo[Id].Slot == Initial.Cargo[Id].Slot && Reset.Cargo[Id].Level == Initial.Cargo[Id].Level && Reset.Cargo[Id].Pose.Position.Equals(Initial.Cargo[Id].Pose.Position);
	TestTrue(TEXT("Reset restores fleet and cargo"), bReset);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuayPartitionTest, "ContainerJugglers.Quay.FramePartition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FQuayPartitionTest::RunTest(const FString& Parameters)
{
	FQuaySimulation Large, Small;
	bool bSame = true;
	for (int32 Checkpoint = 0; Checkpoint < 12; ++Checkpoint)
	{
		Large.Advance(50.f);
		for (int32 Frame = 0; Frame < 500; ++Frame) Small.Advance(0.1f);
		const FQuaySnapshot& A = Large.GetSnapshot();
		const FQuaySnapshot& B = Small.GetSnapshot();
		bSame &= A.Phase == B.Phase && A.ShipState == B.ShipState && A.ImportsCompleted == B.ImportsCompleted && A.ExportsCompleted == B.ExportsCompleted &&
			A.CraneCargo == B.CraneCargo && A.StackerCargo == B.StackerCargo && A.Ship.Position.Equals(B.Ship.Position, 0.1f) &&
			A.Stacker.Position.Equals(B.Stacker.Position, 0.1f) && A.CraneSpreader.Position.Equals(B.CraneSpreader.Position, 0.1f) && A.StackerSpreader.Position.Equals(B.StackerSpreader.Position, 0.1f);
		for (int32 I = 0; I < QuayLayout::TruckCount; ++I) bSame &= A.Trucks[I].Cargo == B.Trucks[I].Cargo && A.Trucks[I].Pose.Position.Equals(B.Trucks[I].Pose.Position, 0.1f);
		for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id) bSame &= A.Cargo[Id].Location == B.Cargo[Id].Location && A.Cargo[Id].Slot == B.Cargo[Id].Slot && A.Cargo[Id].Level == B.Cargo[Id].Level && A.Cargo[Id].Pose.Position.Equals(B.Cargo[Id].Pose.Position, 0.1f);
	}
	TestTrue(TEXT("Frame partitioning produces equivalent states"), bSame);
	const FQuaySnapshot Before = Small.GetSnapshot();
	Small.Advance(0.f); Small.Advance(-1.f);
	TestTrue(TEXT("Nonpositive time does not advance"), Small.GetSnapshot().Trucks[0].RouteDistance == Before.Trucks[0].RouteDistance);
	return true;
}
#endif
