#include "RailSimulation.h"

namespace ContainerJugglers
{
	namespace
	{
		constexpr double FixedStep = 0.02;
		constexpr float TrainSpeed = 350.f;
		constexpr float CraneSpeed = 300.f;
		constexpr float HoistSpeed = 120.f;

		enum class ECommandKind : uint8 { Train, Crane, PickWagon, PickYard, PutWagon, PutYard, Berth, Depart, Finish };
		struct FCommand
		{
			ECommandKind Kind;
			FVector Target = FVector::ZeroVector;
			int32 Cargo = INDEX_NONE;
			int32 Slot = INDEX_NONE;
		};
	}

	struct FRailSimulation::FState
	{
		TArray<FCommand> Commands;
		int32 Index = 0;
		int32 Stacks[RailLayout::SlotCount][RailLayout::StackLimit];
		int32 Sizes[RailLayout::SlotCount];
		double Remainder = 0.0;
		bool bStarted = false;
		FVector Start = FVector::ZeroVector;
		float Elapsed = 0.f;
		float Duration = 0.f;

		void Move(ECommandKind Kind, const FVector& Position)
		{
			FCommand C;
			C.Kind = Kind;
			C.Target = Position;
			Commands.Add(C);
		}
		void Event(ECommandKind Kind, int32 Cargo = INDEX_NONE, int32 Slot = INDEX_NONE)
		{
			FCommand C;
			C.Kind = Kind;
			C.Cargo = Cargo;
			C.Slot = Slot;
			Commands.Add(C);
		}
		void Transfer(int32 Cargo, bool bFromWagon, int32 Source, int32 SourceLevel,
			bool bToWagon, int32 Destination, int32 DestinationLevel)
		{
			using namespace RailLayout;
			const FVector From = bFromWagon ? WagonCargoPosition(Source, BerthX) : SlotPosition(Source, SourceLevel);
			const FVector To = bToWagon ? WagonCargoPosition(Destination, BerthX) : SlotPosition(Destination, DestinationLevel);
			Move(ECommandKind::Crane, FVector(From.X, From.Y, CraneClearHeight));
			Move(ECommandKind::Crane, From);
			Event(bFromWagon ? ECommandKind::PickWagon : ECommandKind::PickYard, Cargo, Source);
			Move(ECommandKind::Crane, FVector(From.X, From.Y, CraneClearHeight));
			Move(ECommandKind::Crane, FVector(To.X, To.Y, CraneClearHeight));
			Move(ECommandKind::Crane, To);
			Event(bToWagon ? ECommandKind::PutWagon : ECommandKind::PutYard, Cargo, Destination);
			Move(ECommandKind::Crane, FVector(To.X, To.Y, CraneClearHeight));
		}
		void Build()
		{
			using namespace RailLayout;
			Move(ECommandKind::Train, LocomotivePose(BerthX).Position);
			Event(ECommandKind::Berth);
			for (int32 I = 0; I < ImportCount; ++I)
				Transfer(I, true, I, 0, false, ImportDestinationSlot(I), ImportDestinationLevel(I));
			Transfer(BlockerCargoId, false, 0, 1, false, RailLayout::ReshuffleSlot, ReshuffleLevel);
			Transfer(ExportCargoId(0), false, 0, 0, true, ExportWagon(0), 0);
			Transfer(ExportCargoId(1), false, 1, 1, true, ExportWagon(1), 0);
			Transfer(ExportCargoId(2), false, 2, 1, true, ExportWagon(2), 0);
			Event(ECommandKind::Depart);
			Move(ECommandKind::Train, LocomotivePose(DepartureX).Position);
			Event(ECommandKind::Finish);
		}
		void Attached(FRailSnapshot& S) const
		{
			S.CraneGantryX = static_cast<float>(S.CraneSpreader.Position.X);
			for (int32 I = 0; I < RailLayout::WagonCount; ++I)
				S.Wagons[I].Pose = RailLayout::WagonPose(I, static_cast<float>(S.Locomotive.Position.X));
			for (int32 Id = 0; Id < RailLayout::CargoCount; ++Id)
			{
				FRailCargoSnapshot& Box = S.Cargo[Id];
				Box.bVisible = Box.Location != ERailCargoLocation::Wagon || S.TrainState != ERailTrainState::Gone;
				switch (Box.Location)
				{
				case ERailCargoLocation::Wagon:
					Box.Pose = { RailLayout::WagonCargoPosition(Box.Slot, static_cast<float>(S.Locomotive.Position.X)), 0.f };
					break;
				case ERailCargoLocation::Yard:
					Box.Pose = { RailLayout::SlotPosition(Box.Slot, Box.Level), 0.f };
					break;
				case ERailCargoLocation::Crane: Box.Pose = S.CraneSpreader; break;
				}
			}
		}
		bool TransferCargo(FRailSnapshot& S, const FCommand& C)
		{
			using namespace RailLayout;
			if (S.TrainState != ERailTrainState::Berthed || C.Cargo < 0 || C.Cargo >= CargoCount) return false;
			FRailCargoSnapshot& Box = S.Cargo[C.Cargo];
			const bool bPick = C.Kind == ECommandKind::PickWagon || C.Kind == ECommandKind::PickYard;
			const bool bWagon = C.Kind == ECommandKind::PickWagon || C.Kind == ECommandKind::PutWagon;
			if (bWagon)
			{
				if (C.Slot < 0 || C.Slot >= WagonCount) return false;
				FRailWagonSnapshot& Wagon = S.Wagons[C.Slot];
				if (bPick)
				{
					if (S.CraneCargo != INDEX_NONE || Wagon.Cargo != C.Cargo ||
						Box.Location != ERailCargoLocation::Wagon || Box.Slot != C.Slot ||
						!Box.Pose.Position.Equals(S.CraneSpreader.Position, 0.1f)) return false;
					Wagon.Cargo = INDEX_NONE;
				}
				else
				{
					if (S.CraneCargo != C.Cargo || Box.Location != ERailCargoLocation::Crane || Wagon.Cargo != INDEX_NONE ||
						!S.CraneSpreader.Position.Equals(WagonCargoPosition(C.Slot, static_cast<float>(S.Locomotive.Position.X)), 0.1f)) return false;
					Wagon.Cargo = C.Cargo;
				}
			}
			else
			{
				if (C.Slot < 0 || C.Slot >= RailLayout::SlotCount) return false;
				const int32 Size = Sizes[C.Slot];
				if (bPick)
				{
					if (S.CraneCargo != INDEX_NONE || Size <= 0 || Stacks[C.Slot][Size - 1] != C.Cargo ||
						Box.Location != ERailCargoLocation::Yard || Box.Slot != C.Slot || Box.Level != Size - 1 ||
						!Box.Pose.Position.Equals(S.CraneSpreader.Position, 0.1f)) return false;
					Stacks[C.Slot][--Sizes[C.Slot]] = INDEX_NONE;
				}
				else
				{
					if (S.CraneCargo != C.Cargo || Box.Location != ERailCargoLocation::Crane || Size >= RailLayout::StackLimit ||
						!S.CraneSpreader.Position.Equals(SlotPosition(C.Slot, Size), 0.1f)) return false;
					Stacks[C.Slot][Sizes[C.Slot]++] = C.Cargo;
				}
			}
			if (bPick)
			{
				S.CraneCargo = C.Cargo;
				S.ActiveCargo = C.Cargo;
				Box.Location = ERailCargoLocation::Crane;
				Box.Slot = Box.Level = INDEX_NONE;
			}
			else
			{
				S.CraneCargo = INDEX_NONE;
				Box.Location = bWagon ? ERailCargoLocation::Wagon : ERailCargoLocation::Yard;
				Box.Slot = C.Slot;
				Box.Level = bWagon ? INDEX_NONE : Sizes[C.Slot] - 1;
				if (C.Cargo < ImportCount)
				{
					++S.ImportsCompleted;
					if (S.ImportsCompleted == ImportCount) S.Phase = ERailCallPhase::Reshuffling;
				}
				else if (C.Cargo == BlockerCargoId)
				{
					++S.ReshufflesCompleted;
					S.Phase = ERailCallPhase::Loading;
				}
				else ++S.ExportsCompleted;
			}
			return true;
		}
		void Step(FRailSnapshot& S, float Dt)
		{
			if (Index >= Commands.Num()) return;
			const FCommand& C = Commands[Index];
			if (C.Kind == ECommandKind::Train || C.Kind == ECommandKind::Crane)
			{
				FPose& Pose = C.Kind == ECommandKind::Train ? S.Locomotive : S.CraneSpreader;
				if (!bStarted)
				{
					Start = Pose.Position;
					const FVector Delta = C.Target - Start;
					const float Horizontal = FVector(Delta.X, Delta.Y, 0.f).Size();
					const float Vertical = FMath::Abs(Delta.Z);
					// Horizontal moves never combine with hoisting, and always clear every possible stack.
					if ((Horizontal > 0.01f && Vertical > 0.01f) ||
						(C.Kind == ECommandKind::Crane && Horizontal > 0.01f && Start.Z < RailLayout::CraneClearHeight - 0.01f) ||
						(C.Kind == ECommandKind::Train && C.Target.X < Start.X))
					{
						UE_LOG(LogTemp, Error, TEXT("Rail movement failed: invalid crane path or train direction"));
						S.bFaulted = true;
						return;
					}
					Duration = C.Kind == ECommandKind::Train ? Horizontal / TrainSpeed :
						(Horizontal > 0.f ? Horizontal / CraneSpeed : Vertical / HoistSpeed);
					Elapsed = 0.f;
					bStarted = true;
				}
				Elapsed += Dt;
				const float Alpha = Duration > 0.f ? FMath::Min(Elapsed / Duration, 1.f) : 1.f;
				const float Smooth = Alpha * Alpha * (3.f - 2.f * Alpha);
				Pose.Position = FMath::Lerp(Start, C.Target, Smooth);
				S.Action = C.Kind == ECommandKind::Train ? ERailAction::Driving :
					(C.Target.Z > Start.Z ? ERailAction::Lifting : C.Target.Z < Start.Z ? ERailAction::Lowering : ERailAction::Carrying);
				if (Alpha >= 1.f) { Pose.Position = C.Target; bStarted = false; ++Index; }
			}
			else
			{
				switch (C.Kind)
				{
				case ECommandKind::PickWagon: case ECommandKind::PickYard:
				case ECommandKind::PutWagon: case ECommandKind::PutYard:
					if (!TransferCargo(S, C))
					{
						UE_LOG(LogTemp, Error, TEXT("Rail transfer failed: cargo %d, command %d, slot %d"), C.Cargo, static_cast<int32>(C.Kind), C.Slot);
						S.bFaulted = true;
					}
					break;
				case ECommandKind::Berth: S.TrainState = ERailTrainState::Berthed; S.Phase = ERailCallPhase::Unloading; break;
				case ECommandKind::Depart:
					if (S.ImportsCompleted != RailLayout::ImportCount || S.ReshufflesCompleted != 1 ||
						S.ExportsCompleted != RailLayout::ExportCount || S.CraneCargo != INDEX_NONE)
					{
						UE_LOG(LogTemp, Error, TEXT("Rail departure failed: incomplete transfers"));
						S.bFaulted = true;
						break;
					}
					S.TrainState = ERailTrainState::Departing; S.Phase = ERailCallPhase::Departing; S.ActiveCargo = INDEX_NONE; break;
				case ECommandKind::Finish: S.TrainState = ERailTrainState::Gone; S.Phase = ERailCallPhase::Complete; S.Action = ERailAction::Complete; break;
				default: break;
				}
				++Index;
			}
			Attached(S);
		}
	};

	FRailSimulation::FRailSimulation() { Reset(); }
	FRailSimulation::~FRailSimulation() = default;

	void FRailSimulation::Reset()
	{
		State = MakeUnique<FState>();
		Snapshot = FRailSnapshot();
		Snapshot.Locomotive = RailLayout::LocomotivePose(RailLayout::ApproachX);
		Snapshot.CraneSpreader = { FVector(RailLayout::FirstColumnX, RailLayout::TrackY, RailLayout::CraneClearHeight), 0.f };
		for (int32 Slot = 0; Slot < RailLayout::SlotCount; ++Slot)
		{
			State->Sizes[Slot] = 0;
			for (int32 Level = 0; Level < RailLayout::StackLimit; ++Level) State->Stacks[Slot][Level] = INDEX_NONE;
		}
		for (int32 Id = 0; Id < RailLayout::ImportCount; ++Id)
		{
			Snapshot.Wagons[Id].Cargo = Id;
			Snapshot.Cargo[Id].Location = ERailCargoLocation::Wagon;
			Snapshot.Cargo[Id].Slot = Id;
		}
		for (int32 Id = RailLayout::ImportCount; Id < RailLayout::CargoCount; ++Id)
		{
			const RailLayout::FInitialCargo Initial = RailLayout::InitialYardCargo(Id);
			Snapshot.Cargo[Id].Location = ERailCargoLocation::Yard;
			Snapshot.Cargo[Id].Slot = Initial.Slot;
			Snapshot.Cargo[Id].Level = Initial.Level;
			State->Stacks[Initial.Slot][Initial.Level] = Id;
			++State->Sizes[Initial.Slot];
		}
		State->Attached(Snapshot);
		State->Build();
	}

	void FRailSimulation::Advance(float DeltaSeconds)
	{
		if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f || Snapshot.bFaulted || Snapshot.Phase == ERailCallPhase::Complete) return;
		State->Remainder += static_cast<double>(DeltaSeconds);
		while (State->Remainder + 1.e-9 >= FixedStep && !Snapshot.bFaulted && Snapshot.Phase != ERailCallPhase::Complete)
		{
			State->Remainder -= FixedStep;
			State->Step(Snapshot, static_cast<float>(FixedStep));
		}
	}
}
