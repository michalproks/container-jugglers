#include "QuaySimulation.h"

namespace ContainerJugglers
{
	namespace
	{
		constexpr double FixedStep = 0.02;
		constexpr float TruckSpeed = 400.f;
		constexpr float StackerSpeed = 300.f;
		constexpr float CraneSpeed = 300.f;
		constexpr float HoistSpeed = 120.f;
		constexpr float RotationSpeed = 90.f;
		constexpr float ShipSpeed = 350.f;
		constexpr float TravelHeight = QuayLayout::StackerTravelSpreaderHeight;

		enum class ECommand : uint8
		{
			Ship, Stacker, Crane, StackerSpreader, Transfer, Docked, ImportDone, ExportDone, Depart, Finish,
			WaitQuayImport, WaitYardImport, WaitYardExport, WaitQuayExport, WaitLoading, WaitExports, Release
		};

		struct FCommand
		{
			ECommand Kind;
			FPose Target;
			EQuayCargoLocation From = EQuayCargoLocation::Ship;
			EQuayCargoLocation To = EQuayCargoLocation::Ship;
			int32 Cargo = INDEX_NONE;
			int32 Slot = INDEX_NONE;
		};

		FVector Forward(float Yaw)
		{
			const float Radians = FMath::DegreesToRadians(Yaw);
			return FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0.f);
		}

		bool SamePose(const FPose& A, const FPose& B)
		{
			return A.Position.Equals(B.Position, 0.1f) &&
				FMath::Abs(FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw)) < 0.1f;
		}

		const TCHAR* LocationName(EQuayCargoLocation Location)
		{
			switch (Location)
			{
			case EQuayCargoLocation::Ship: return TEXT("Ship");
			case EQuayCargoLocation::Crane: return TEXT("Crane");
			case EQuayCargoLocation::Truck: return TEXT("Truck");
			case EQuayCargoLocation::Stacker: return TEXT("Stacker");
			case EQuayCargoLocation::Yard: return TEXT("Yard");
			default: return TEXT("Unknown");
			}
		}
	}

	struct FQuaySimulation::FState
	{
		struct FWorker
		{
			TArray<FCommand> Commands;
			int32 Index = 0;
			float Elapsed = 0.f;
			float Duration = 0.f;
			FPose Start;
			bool bStarted = false;
			int32 Truck = INDEX_NONE;
		};
		FWorker ShipWorker, CraneWorker, StackerWorker;
		FWorker* Building = nullptr;
		struct FTruck
		{
			double Distance = 0.0;
			bool bStopped = false;
			bool bServiced = false;
			bool bHeld = false;
			bool bQuay = false;
		};
		FTruck Fleet[QuayLayout::TruckCount];
		int32 ImportsLoaded = 0;
		int32 ExportsAssigned = 0;
		bool bParking = false;
		double Remainder = 0.0;
		int32 Stacks[QuayLayout::SlotCount][QuayLayout::StackLimit];
		int32 Sizes[QuayLayout::SlotCount];
		FPose PlannedStacker;
		int32 PlannedRow = 0;

		void Move(ECommand Kind, const FPose& Pose)
		{
			FCommand Command;
			Command.Kind = Kind;
			Command.Target = Pose;
			Building->Commands.Add(Command);
		}

		void Event(ECommand Kind)
		{
			FCommand Command;
			Command.Kind = Kind;
			Building->Commands.Add(Command);
		}

		void Transfer(int32 Cargo, EQuayCargoLocation From, EQuayCargoLocation To, int32 Slot = INDEX_NONE)
		{
			FCommand Command;
			Command.Kind = ECommand::Transfer;
			Command.Cargo = Cargo;
			Command.From = From;
			Command.To = To;
			Command.Slot = Slot;
			Building->Commands.Add(Command);
		}

		void CraneTo(const FVector& Position, float Yaw = 0.f)
		{
			Move(ECommand::Crane, { Position, Yaw });
		}

		void StackerSpreaderTo(const FVector& Position, float Yaw)
		{
			Move(ECommand::StackerSpreader, { Position, Yaw });
		}

		void StackerTo(const FVector& Position, float Yaw)
		{
			// Turn in place before moving; a separate command makes every turn visible.
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(PlannedStacker.Yaw, Yaw)) > 0.01f)
			{
				PlannedStacker.Yaw = Yaw;
				Move(ECommand::Stacker, PlannedStacker);
			}
			PlannedStacker.Position = Position;
			Move(ECommand::Stacker, PlannedStacker);
		}

		void AlongLane(int32 Row, float X)
		{
			const float DeltaX = X - PlannedStacker.Position.X;
			if (FMath::Abs(DeltaX) > 0.01f)
			{
				StackerTo(QuayLayout::StackerLanePosition(Row, X), DeltaX > 0.f ? 0.f : 180.f);
			}
		}

		void LaneToRow(int32 Row)
		{
			if (PlannedRow != Row)
			{
				AlongLane(PlannedRow, QuayLayout::CrossoverX);
				StackerTo(QuayLayout::StackerCrossoverPosition(Row), Row == 1 ? 90.f : -90.f);
				PlannedRow = Row;
			}
		}

		void ToHandoff()
		{
			LaneToRow(0);
			AlongLane(0, QuayLayout::TruckHandoffX);
			// Drive forward from the lane to the handoff while facing the truck.
			StackerTo(QuayLayout::StackerHandoffPose().Position, -90.f);
		}

		void FromHandoff()
		{
			StackerTo(QuayLayout::StackerLanePosition(0, QuayLayout::TruckHandoffX), -90.f);
		}

		void ToSlot(int32 Slot)
		{
			const int32 Row = Slot / QuayLayout::Columns;
			LaneToRow(Row);
			const FPose Service = QuayLayout::StackerSlotPose(Slot);
			AlongLane(Row, Service.Position.X);
			StackerTo(Service.Position, Service.Yaw);
		}

		void FromSlot(int32 Slot)
		{
			const int32 Row = Slot / QuayLayout::Columns;
			const FPose Service = QuayLayout::StackerSlotPose(Slot);
			StackerTo(QuayLayout::StackerLanePosition(Row, Service.Position.X), Service.Yaw);
		}

		void Build()
		{
			using namespace QuayLayout;
			PlannedStacker = StackerInitialPose();
			Building = &ShipWorker;
			Move(ECommand::Ship, { ShipPosition(ShipBerthX), 0.f });
			Event(ECommand::Docked);
			Event(ECommand::WaitExports);
			Event(ECommand::Depart);
			Move(ECommand::Ship, { ShipPosition(ShipDepartureX), 0.f });
			Event(ECommand::Finish);
			Building = &CraneWorker;
			for (int32 I = 0; I < ImportCount; ++I)
			{
				const FVector ShipBox = ShipSlotPosition(I, ShipBerthX);
				const FVector TruckBox = TruckCargoPosition(TruckQuayPose());
				Event(ECommand::WaitQuayImport);
				CraneTo(FVector(ShipBox.X, ShipBox.Y, CraneClearHeight));
				CraneTo(ShipBox);
				Transfer(I, EQuayCargoLocation::Ship, EQuayCargoLocation::Crane);
				CraneTo(FVector(ShipBox.X, ShipBox.Y, CraneClearHeight));
				CraneTo(FVector(TruckBox.X, TruckBox.Y, CraneClearHeight));
				CraneTo(TruckBox);
				Transfer(I, EQuayCargoLocation::Crane, EQuayCargoLocation::Truck);
				CraneTo(FVector(TruckBox.X, TruckBox.Y, CraneClearHeight));
				Event(ECommand::Release);
			}
			Event(ECommand::WaitLoading);
			for (int32 I = 0; I < ExportCount; ++I)
			{
				const int32 Cargo = ExportCargoId(I);
				const FVector TruckBox = TruckCargoPosition(TruckQuayPose());
				const int32 ShipSlot = ExportShipSlot(I);
				const FVector ShipBox = ShipSlotPosition(ShipSlot, ShipBerthX);
				Event(ECommand::WaitQuayExport);
				CraneTo(FVector(TruckBox.X, TruckBox.Y, CraneClearHeight));
				CraneTo(TruckBox);
				Transfer(Cargo, EQuayCargoLocation::Truck, EQuayCargoLocation::Crane);
				CraneTo(FVector(TruckBox.X, TruckBox.Y, CraneClearHeight));
				Event(ECommand::Release);
				CraneTo(FVector(ShipBox.X, ShipBox.Y, CraneClearHeight));
				CraneTo(ShipBox);
				Transfer(Cargo, EQuayCargoLocation::Crane, EQuayCargoLocation::Ship, ShipSlot);
				CraneTo(FVector(ShipBox.X, ShipBox.Y, CraneClearHeight));
				Event(ECommand::ExportDone);
			}
			Building = &StackerWorker;
			for (int32 I = 0; I < ImportCount; ++I)
			{
				const int32 Slot = ImportDestinationSlot(I);
				Event(ECommand::WaitYardImport);
				ToHandoff();
				const FVector Handoff = TruckCargoPosition(TruckHandoffPose());
				StackerSpreaderTo(Handoff, 180.f);
				Transfer(I, EQuayCargoLocation::Truck, EQuayCargoLocation::Stacker);
				StackerSpreaderTo(FVector(Handoff.X, Handoff.Y, TravelHeight), 0.f);
				Event(ECommand::Release);
				FromHandoff();
				ToSlot(Slot);
				const FVector Yard = QuayLayout::SlotPosition(Slot);
				StackerSpreaderTo(Yard, 0.f);
				Transfer(I, EQuayCargoLocation::Stacker, EQuayCargoLocation::Yard, Slot);
				StackerSpreaderTo(FVector(Yard.X, Yard.Y, TravelHeight), 0.f);
				FromSlot(Slot);
				Event(ECommand::ImportDone);
			}
			Event(ECommand::WaitLoading);
			for (int32 I = 0; I < ExportCount; ++I)
			{
				const int32 Cargo = ExportCargoId(I);
				const FInitialCargo Initial = InitialYardCargo(Cargo);
				const FVector Yard = SlotPosition(Initial.Slot, Initial.Level);
				ToSlot(Initial.Slot);
				StackerSpreaderTo(Yard, 0.f);
				Transfer(Cargo, EQuayCargoLocation::Yard, EQuayCargoLocation::Stacker);
				StackerSpreaderTo(FVector(Yard.X, Yard.Y, TravelHeight), 0.f);
				FromSlot(Initial.Slot);
				ToHandoff();
				const FVector Handoff = TruckCargoPosition(TruckHandoffPose());
				StackerSpreaderTo(FVector(Handoff.X, Handoff.Y, TravelHeight), 180.f);
				StackerSpreaderTo(Handoff, 180.f);
				Event(ECommand::WaitYardExport);
				Transfer(Cargo, EQuayCargoLocation::Stacker, EQuayCargoLocation::Truck);
				StackerSpreaderTo(FVector(Handoff.X, Handoff.Y, TravelHeight), 0.f);
				Event(ECommand::Release);
				FromHandoff();
			}
		}

		void Attached(FQuaySnapshot& S)
		{
			for (int32 Id = 0; Id < QuayLayout::CargoCount; ++Id)
			{
				FQuayCargoSnapshot& C = S.Cargo[Id];
				switch (C.Location)
				{
				case EQuayCargoLocation::Ship:
					C.Pose = { QuayLayout::ShipSlotPosition(C.Slot, S.Ship.Position.X), 0.f };
					C.bVisible = S.ShipState != EQuayShipState::Gone;
					break;
				case EQuayCargoLocation::Truck:
					for (const FQuayTruckSnapshot& Truck : S.Trucks)
						if (Truck.Cargo == Id) C.Pose = { QuayLayout::TruckCargoPosition(Truck.Pose), Truck.Pose.Yaw };
					break;
				case EQuayCargoLocation::Crane: C.Pose = S.CraneSpreader; break;
				case EQuayCargoLocation::Stacker: C.Pose = S.StackerSpreader; break;
				case EQuayCargoLocation::Yard: C.Pose = { QuayLayout::SlotPosition(C.Slot, C.Level), 0.f }; break;
				}
			}
			S.CraneGantryX = S.CraneSpreader.Position.X;
		}

		bool DoTransfer(FQuaySnapshot& S, const FCommand& C, int32 TruckIndex)
		{
			FQuayCargoSnapshot& Box = S.Cargo[C.Cargo];
			const bool bUsesTruck = C.From == EQuayCargoLocation::Truck || C.To == EQuayCargoLocation::Truck;
			if (bUsesTruck && (TruckIndex < 0 || TruckIndex >= QuayLayout::TruckCount)) return false;
			FQuayTruckSnapshot* Truck = bUsesTruck ? &S.Trucks[TruckIndex] : nullptr;
			if (Box.Location != C.From ||
				((C.From == EQuayCargoLocation::Ship || C.To == EQuayCargoLocation::Ship) && S.ShipState != EQuayShipState::Docked) ||
				(bUsesTruck && !Truck->bAtQuay && !Truck->bAtHandoff) ||
				(C.From == EQuayCargoLocation::Truck && Truck->Cargo != C.Cargo))
			{
				return false;
			}
			FPose Destination;
			int32 NewLevel = INDEX_NONE;
			switch (C.To)
			{
			case EQuayCargoLocation::Crane:
				if (S.CraneCargo != INDEX_NONE || (C.From == EQuayCargoLocation::Truck && !Truck->bAtQuay)) return false;
				Destination = S.CraneSpreader;
				break;
			case EQuayCargoLocation::Stacker:
				if (S.StackerCargo != INDEX_NONE || (C.From == EQuayCargoLocation::Truck && !Truck->bAtHandoff)) return false;
				Destination = S.StackerSpreader;
				break;
			case EQuayCargoLocation::Truck:
				if (Truck->Cargo != INDEX_NONE ||
					(C.From == EQuayCargoLocation::Crane && !Truck->bAtQuay) ||
					(C.From == EQuayCargoLocation::Stacker && !Truck->bAtHandoff)) return false;
				Destination = { QuayLayout::TruckCargoPosition(Truck->Pose), Truck->Pose.Yaw };
				break;
			case EQuayCargoLocation::Yard:
				if (C.Slot < 0 || C.Slot >= QuayLayout::SlotCount || Sizes[C.Slot] >= QuayLayout::StackLimit) return false;
				NewLevel = Sizes[C.Slot];
				Destination = { QuayLayout::SlotPosition(C.Slot, NewLevel), 0.f };
				break;
			case EQuayCargoLocation::Ship:
				if (C.Slot < 0 || C.Slot >= QuayLayout::ShipSlotCount) return false;
				for (const FQuayCargoSnapshot& Other : S.Cargo)
				{
					if (Other.Location == EQuayCargoLocation::Ship && Other.Slot == C.Slot) return false;
				}
				Destination = { QuayLayout::ShipSlotPosition(C.Slot, S.Ship.Position.X), 0.f };
				break;
			}
			if (!SamePose(Box.Pose, Destination)) return false;
			if (C.From == EQuayCargoLocation::Yard &&
				(Sizes[Box.Slot] == 0 || Stacks[Box.Slot][Sizes[Box.Slot] - 1] != C.Cargo)) return false;

			if (C.From == EQuayCargoLocation::Yard) Stacks[Box.Slot][--Sizes[Box.Slot]] = INDEX_NONE;
			if (C.From == EQuayCargoLocation::Truck) Truck->Cargo = INDEX_NONE;
			if (C.From == EQuayCargoLocation::Crane) S.CraneCargo = INDEX_NONE;
			if (C.From == EQuayCargoLocation::Stacker) S.StackerCargo = INDEX_NONE;
			if (C.To == EQuayCargoLocation::Yard) Stacks[C.Slot][Sizes[C.Slot]++] = C.Cargo;
			if (C.To == EQuayCargoLocation::Truck)
			{
				Truck->Cargo = C.Cargo;
				if (C.From == EQuayCargoLocation::Crane) ++ImportsLoaded;
				else ++ExportsAssigned;
			}
			if (C.To == EQuayCargoLocation::Crane) S.CraneCargo = C.Cargo;
			if (C.To == EQuayCargoLocation::Stacker) S.StackerCargo = C.Cargo;
			Box.Location = C.To;
			Box.Slot = C.To == EQuayCargoLocation::Ship || C.To == EQuayCargoLocation::Yard ? C.Slot : INDEX_NONE;
			Box.Level = NewLevel;
			S.ActiveCargo = C.Cargo;
			return true;
		}

		void UpdateFleet(FQuaySnapshot& S, float Dt)
		{
			using namespace QuayLayout;
			if (S.Phase == EQuayCallPhase::Departing || S.Phase == EQuayCallPhase::Complete) return;
			double Before[QuayLayout::TruckCount];
			for (int32 I = 0; I < QuayLayout::TruckCount; ++I) Before[I] = Fleet[I].Distance;
			for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
			{
				FTruck& T = Fleet[I];
				if (T.bStopped)
				{
					const int32 Cargo = S.Trucks[I].Cargo;
					bool bNeedsService = false;
					if (T.bQuay)
						bNeedsService = bParking || S.Phase == EQuayCallPhase::Arriving ||
							(S.Phase == EQuayCallPhase::Unloading && ImportsLoaded < ImportCount) ||
							(S.Phase == EQuayCallPhase::Loading && Cargo != INDEX_NONE);
					else
						bNeedsService = (S.Phase == EQuayCallPhase::Unloading && Cargo != INDEX_NONE) ||
							(S.Phase == EQuayCallPhase::Loading && Cargo == INDEX_NONE && ExportsAssigned < ExportCount);
					if (T.bHeld || (!T.bServiced && bNeedsService)) continue;
					T.bStopped = false;
					T.bServiced = false;
				}
				double Gap = TruckLoopLength;
				for (int32 J = 0; J < QuayLayout::TruckCount; ++J)
				{
					if (J == I) continue;
					double Ahead = FMath::Fmod(Before[J] - Before[I], static_cast<double>(TruckLoopLength));
					if (Ahead < 0.0) Ahead += TruckLoopLength;
					Gap = FMath::Min(Gap, Ahead);
				}
				double MoveDistance = FMath::Min(static_cast<double>(TruckSpeed * Dt), FMath::Max(0.0, Gap - QuayLayout::TruckSpacing));
				for (int32 Station = 0; Station < 2; ++Station)
				{
					const double Offset = Station == 0 ? 0.0 : TruckHandoffDistance;
					const double Next = Offset + (FMath::FloorToDouble((T.Distance - Offset) / TruckLoopLength) + 1.0) * TruckLoopLength;
					const double ToStop = Next - T.Distance;
					if (ToStop > 0.001 && ToStop <= MoveDistance + 1.e-6)
					{
						MoveDistance = ToStop;
						T.bStopped = true;
						T.bQuay = Station == 0;
					}
				}
				T.Distance += MoveDistance;
			}
			for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
			{
				FQuayTruckSnapshot& Truck = S.Trucks[I];
				Truck.RouteDistance = Fleet[I].Distance;
				Truck.Pose = TruckLoopPose(static_cast<float>(Fleet[I].Distance));
				Truck.bAtQuay = Fleet[I].bStopped && Fleet[I].bQuay;
				Truck.bAtHandoff = Fleet[I].bStopped && !Fleet[I].bQuay;
			}
		}

		bool FleetParked() const
		{
			using namespace QuayLayout;
			bool Occupied[QuayLayout::TruckCount] = {};
			for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
			{
				double D = FMath::Fmod(Fleet[I].Distance, static_cast<double>(TruckLoopLength));
				if (D > 0.1) D -= TruckLoopLength;
				bool bFound = false;
				for (int32 J = 0; J < QuayLayout::TruckCount; ++J)
				{
					if (FMath::Abs(D + J * QuayLayout::TruckSpacing) < 0.1)
					{
						if (Occupied[J]) return false;
						Occupied[J] = true;
						bFound = true;
						break;
					}
				}
				if (!bFound) return false;
			}
			return true;
		}

		void StepWorker(FQuaySnapshot& S, FWorker& W, float Dt)
		{
			if (W.Index >= W.Commands.Num()) return;
			const FCommand& C = W.Commands[W.Index];
			if (C.Kind == ECommand::WaitLoading)
			{
				if (S.Phase == EQuayCallPhase::Loading) ++W.Index;
				return;
			}
			if (C.Kind == ECommand::WaitExports)
			{
				if (S.ExportsCompleted == QuayLayout::ExportCount && bParking && FleetParked()) ++W.Index;
				return;
			}
			if (C.Kind == ECommand::WaitQuayImport || C.Kind == ECommand::WaitYardImport ||
				C.Kind == ECommand::WaitYardExport || C.Kind == ECommand::WaitQuayExport)
			{
				if (S.ShipState != EQuayShipState::Docked) return;
				int32 Expected = INDEX_NONE;
				for (int32 K = W.Index + 1; K < W.Commands.Num(); ++K)
				{
					const FCommand& Next = W.Commands[K];
					if (Next.Kind == ECommand::Transfer && (Next.From == EQuayCargoLocation::Truck || Next.To == EQuayCargoLocation::Truck))
					{
						Expected = Next.Cargo;
						break;
					}
				}
				const bool bQuay = C.Kind == ECommand::WaitQuayImport || C.Kind == ECommand::WaitQuayExport;
				const bool bEmpty = C.Kind == ECommand::WaitQuayImport || C.Kind == ECommand::WaitYardExport;
				for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
				{
					const FQuayTruckSnapshot& T = S.Trucks[I];
					if ((bQuay ? T.bAtQuay : T.bAtHandoff) && !Fleet[I].bHeld &&
						T.Cargo == (bEmpty ? INDEX_NONE : Expected))
					{
						W.Truck = I;
						Fleet[I].bHeld = true;
						++W.Index;
						break;
					}
				}
				return;
			}
			if (C.Kind == ECommand::Release)
			{
				if (W.Truck != INDEX_NONE)
				{
					Fleet[W.Truck].bHeld = false;
					Fleet[W.Truck].bServiced = true;
					if (&W == &CraneWorker && S.CraneCargo == QuayLayout::ExportCargoId(QuayLayout::ExportCount - 1))
					{
						bParking = true;
						Fleet[W.Truck].bServiced = false;
					}
					W.Truck = INDEX_NONE;
				}
				++W.Index;
				return;
			}
			FPose* Moving = nullptr;
			float Speed = 1.f;
			switch (C.Kind)
			{
			case ECommand::Ship: Moving = &S.Ship; Speed = ShipSpeed; break;
			case ECommand::Stacker: Moving = &S.Stacker; Speed = StackerSpeed; break;
			case ECommand::Crane: Moving = &S.CraneSpreader; Speed = CraneSpeed; break;
			case ECommand::StackerSpreader: Moving = &S.StackerSpreader; Speed = HoistSpeed; break;
			default: break;
			}
			if (Moving)
			{
				if (!W.bStarted)
				{
					W.Start = *Moving;
					const FVector Delta = C.Target.Position - W.Start.Position;
					const float Horizontal = FVector(Delta.X, Delta.Y, 0.f).Size() / Speed;
					const float Vertical = FMath::Abs(Delta.Z) / HoistSpeed;
					const float Rotation = FMath::Abs(FMath::FindDeltaAngleDegrees(W.Start.Yaw, C.Target.Yaw)) / RotationSpeed;
					W.Duration = FMath::Max3(Horizontal, Vertical, Rotation);
					W.Elapsed = 0.f;
					W.bStarted = true;
				}
				W.Elapsed += Dt;
				const float Alpha = W.Duration > 0.f ? FMath::Min(W.Elapsed / W.Duration, 1.f) : 1.f;
				Moving->Position = FMath::Lerp(W.Start.Position, C.Target.Position, Alpha);
				Moving->Yaw = W.Start.Yaw + FMath::FindDeltaAngleDegrees(W.Start.Yaw, C.Target.Yaw) * Alpha;
				if (C.Kind == ECommand::Stacker)
				{
					const FVector Offset = Forward(S.Stacker.Yaw) * QuayLayout::StackerServiceReach;
					S.StackerSpreader.Position.X = S.Stacker.Position.X + Offset.X;
					S.StackerSpreader.Position.Y = S.Stacker.Position.Y + Offset.Y;
				}
				S.Action = (C.Kind == ECommand::Ship || C.Kind == ECommand::Stacker)
					? EQuayAction::Driving : (C.Target.Position.Z < W.Start.Position.Z ? EQuayAction::Lowering :
						(C.Target.Position.Z > W.Start.Position.Z ? EQuayAction::Lifting : EQuayAction::Carrying));
				if (Alpha >= 1.f)
				{
					*Moving = C.Target;
					W.bStarted = false;
					++W.Index;
				}
			}
			else
			{
				switch (C.Kind)
				{
				case ECommand::Transfer:
					if (!DoTransfer(S, C, W.Truck))
					{
						UE_LOG(LogTemp, Error, TEXT("Quay transfer failed: cargo %d, %s -> %s"), C.Cargo, LocationName(C.From), LocationName(C.To));
						S.bFaulted = true;
					}
					break;
				case ECommand::Docked: S.ShipState = EQuayShipState::Docked; S.Phase = EQuayCallPhase::Unloading; break;
				case ECommand::ImportDone:
					++S.ImportsCompleted;
					if (S.ImportsCompleted == QuayLayout::ImportCount) S.Phase = EQuayCallPhase::Loading;
					break;
				case ECommand::ExportDone: ++S.ExportsCompleted; break;
				case ECommand::Depart: S.ShipState = EQuayShipState::Departing; S.Phase = EQuayCallPhase::Departing; S.ActiveCargo = INDEX_NONE; break;
				case ECommand::Finish: S.ShipState = EQuayShipState::Gone; S.Phase = EQuayCallPhase::Complete; S.Action = EQuayAction::Complete; break;
				default: break;
				}
				++W.Index;
			}
			Attached(S);
		}

		void Step(FQuaySnapshot& S, float Dt)
		{
			UpdateFleet(S, Dt);
			Attached(S);
			StepWorker(S, ShipWorker, Dt);
			StepWorker(S, CraneWorker, Dt);
			StepWorker(S, StackerWorker, Dt);
		}

	};

	FQuaySimulation::FQuaySimulation() { Reset(); }
	FQuaySimulation::~FQuaySimulation() = default;

	void FQuaySimulation::Reset()
	{
		State = MakeUnique<FState>();
		Snapshot = FQuaySnapshot();
		Snapshot.Ship = { QuayLayout::ShipPosition(QuayLayout::ShipApproachX), 0.f };
		for (int32 I = 0; I < QuayLayout::TruckCount; ++I)
		{
			State->Fleet[I].Distance = -static_cast<double>(I * QuayLayout::TruckSpacing);
			Snapshot.Trucks[I].Pose = QuayLayout::TruckLoopPose(static_cast<float>(State->Fleet[I].Distance));
			Snapshot.Trucks[I].RouteDistance = State->Fleet[I].Distance;
		}
		State->Fleet[0].bStopped = true;
		State->Fleet[0].bQuay = true;
		Snapshot.Trucks[0].bAtQuay = true;
		Snapshot.Stacker = QuayLayout::StackerInitialPose();
		Snapshot.CraneSpreader = QuayLayout::CraneInitialSpreaderPose();
		Snapshot.StackerSpreader = { Snapshot.Stacker.Position + Forward(Snapshot.Stacker.Yaw) *
			QuayLayout::StackerServiceReach + FVector(0.f, 0.f, TravelHeight), 0.f };
		for (int32 Slot = 0; Slot < QuayLayout::SlotCount; ++Slot)
		{
			State->Sizes[Slot] = 0;
			for (int32 Level = 0; Level < QuayLayout::StackLimit; ++Level) State->Stacks[Slot][Level] = INDEX_NONE;
		}
		for (int32 Id = 0; Id < QuayLayout::ImportCount; ++Id)
		{
			Snapshot.Cargo[Id].Location = EQuayCargoLocation::Ship;
			Snapshot.Cargo[Id].Slot = Id;
		}
		for (int32 Id = QuayLayout::ImportCount; Id < QuayLayout::CargoCount; ++Id)
		{
			const QuayLayout::FInitialCargo Initial = QuayLayout::InitialYardCargo(Id);
			Snapshot.Cargo[Id].Location = EQuayCargoLocation::Yard;
			Snapshot.Cargo[Id].Slot = Initial.Slot;
			Snapshot.Cargo[Id].Level = Initial.Level;
			State->Stacks[Initial.Slot][Initial.Level] = Id;
			++State->Sizes[Initial.Slot];
		}
		State->Attached(Snapshot);
		State->Build();
	}

	void FQuaySimulation::Advance(float DeltaSeconds)
	{
		if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f || Snapshot.bFaulted || Snapshot.Phase == EQuayCallPhase::Complete) return;
		State->Remainder += static_cast<double>(DeltaSeconds);
		while (State->Remainder + 1.e-9 >= FixedStep && !Snapshot.bFaulted && Snapshot.Phase != EQuayCallPhase::Complete)
		{
			State->Remainder -= FixedStep;
			State->Step(Snapshot, static_cast<float>(FixedStep));
		}
	}
}
