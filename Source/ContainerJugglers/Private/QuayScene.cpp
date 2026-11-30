#include "QuayScene.h"
#include "PortTruckMesh.h"

#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	using namespace ContainerJugglers;
	using namespace QuayLayout;

	const FLinearColor Asphalt(0.055f, 0.073f, 0.090f);
	const FLinearColor Concrete(0.18f, 0.24f, 0.28f);
	const FLinearColor Water(0.025f, 0.16f, 0.24f);
	const FLinearColor Ink(0.02f, 0.03f, 0.04f);
	const FLinearColor White(0.88f, 0.92f, 0.9f);
	const FLinearColor Yellow(0.98f, 0.58f, 0.05f);
	const FLinearColor Mint(0.1f, 0.75f, 0.63f);
	const FLinearColor Steel(0.35f, 0.47f, 0.53f);
	const FLinearColor Rubber(0.025f, 0.027f, 0.03f);
	const FLinearColor Glass(0.06f, 0.18f, 0.24f);
	const FLinearColor CargoColors[] = {
		FLinearColor(0.78f, 0.10f, 0.064f), FLinearColor(0.075f, 0.31f, 0.77f),
		FLinearColor(0.035f, 0.51f, 0.30f), FLinearColor(0.76f, 0.24f, 0.035f),
		FLinearColor(0.55f, 0.12f, 0.58f), FLinearColor(0.06f, 0.47f, 0.68f),
		FLinearColor(0.78f, 0.39f, 0.05f), FLinearColor(0.16f, 0.48f, 0.23f),
		FLinearColor(0.67f, 0.17f, 0.12f), FLinearColor(0.16f, 0.26f, 0.65f),
		FLinearColor(0.74f, 0.48f, 0.07f), FLinearColor(0.19f, 0.52f, 0.48f),
		FLinearColor(0.47f, 0.23f, 0.08f)
	};
	static_assert(UE_ARRAY_COUNT(CargoColors) == CargoCount);

	struct FGeometry
	{
		TArray<FVector> Vertices;
		TArray<int32> Indices;
		TArray<FVector> Normals;
		TArray<FLinearColor> Colors;
		TArray<FProcMeshTangent> Tangents;

		void Vertex(const FVector& Position, const FVector& Normal, const FProcMeshTangent& Tangent,
			const FLinearColor& Color)
		{
			Vertices.Add(Position);
			Normals.Add(Normal);
			Colors.Add(Color);
			Tangents.Add(Tangent);
		}

		void Face(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
			const FVector& Normal, const FProcMeshTangent& Tangent, const FLinearColor& Color)
		{
			const int32 Start = Vertices.Num();
			Vertex(A, Normal, Tangent, Color);
			Vertex(B, Normal, Tangent, Color);
			Vertex(C, Normal, Tangent, Color);
			Vertex(D, Normal, Tangent, Color);
			Indices.Append({Start, Start + 2, Start + 1, Start, Start + 3, Start + 2});
		}

		void Quad(const FVector& Center, const FVector& U, const FVector& V, const FLinearColor& Color)
		{
			Face(Center - U - V, Center + U - V, Center + U + V, Center - U + V,
				FVector::CrossProduct(U, V).GetSafeNormal(), FProcMeshTangent(U.GetSafeNormal(), false), Color);
		}

		void Box(const FVector& Center, const FVector& Size, const FLinearColor& Color)
		{
			const FVector X(Size.X * 0.5f, 0, 0), Y(0, Size.Y * 0.5f, 0), Z(0, 0, Size.Z * 0.5f);
			Quad(Center + X, Y, Z, Color);
			Quad(Center - X, -Y, Z, Color);
			Quad(Center + Y, -X, Z, Color);
			Quad(Center - Y, X, Z, Color);
			Quad(Center + Z, X, Y, Color);
			Quad(Center - Z, -X, Y, Color);
		}

		void Wheel(const FVector& Center, float Radius, float Width)
		{
			constexpr int32 Sides = 12;
			for (int32 I = 0; I < Sides; ++I)
			{
				const float A = 2.f * PI * I / Sides;
				const float B = 2.f * PI * (I + 1) / Sides;
				const FVector P(Radius * FMath::Cos(A), 0, Radius * FMath::Sin(A));
				const FVector Q(Radius * FMath::Cos(B), 0, Radius * FMath::Sin(B));
				Quad(Center + (P + Q) * 0.5f, FVector(0, Width * 0.5f, 0), (Q - P) * 0.5f, Rubber);
			}
		}
	};

	UProceduralMeshComponent* MakeMesh(AActor& Owner, USceneComponent& Parent, FName Name,
		const FGeometry& Geometry, UMaterialInterface* Material, bool bCastShadow = true)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Owner, Name);
		Mesh->SetupAttachment(&Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(bCastShadow);
		Mesh->CreateMeshSection_LinearColor(0, Geometry.Vertices, Geometry.Indices, Geometry.Normals, {},
			Geometry.Colors, Geometry.Tangents, false);
		if (Material)
		{
			Mesh->SetMaterial(0, Material);
		}
		Owner.AddInstanceComponent(Mesh);
		Mesh->RegisterComponent();
		return Mesh;
	}

	void Stripe(FGeometry& G, float X, float Y, float HalfX, float HalfY, const FLinearColor& Color, float Z = 2.f)
	{
		G.Quad(FVector(X, Y, Z), FVector(HalfX, 0, 0), FVector(0, HalfY, 0), Color);
	}

	void Arrow(FGeometry& G, const FVector& Center, const FVector& Direction)
	{
		const FVector Side(-Direction.Y, Direction.X, 0);
		G.Quad(Center - Direction * 24.f, Direction * 60.f, Side * 8.f, White);
		for (float Wing : {-1.f, 1.f})
		{
			const FVector Arm = Direction * 24.f - Side * (Wing * 23.f);
			const FVector Normal(-Arm.Y, Arm.X, 0);
			G.Quad(Center + Direction * 36.f - Arm, Arm, Normal.GetSafeNormal() * 8.f, White);
		}
	}

	FVector RoadDirection(const FPose& Pose)
	{
		return FRotator(0.f, Pose.Yaw, 0.f).Vector();
	}

	void AddTruckLoop(FGeometry& G)
	{
		const int32 SegmentCount = FMath::CeilToInt(TruckLoopLength / 75.f);
		const auto RoadEdge = [](const FPose& Pose)
		{
			const FVector Tangent = RoadDirection(Pose);
			return FVector(-Tangent.Y, Tangent.X, 0.f) * (TruckRoadWidth * 0.5f);
		};
		FPose Start = TruckLoopPose(0.f);
		for (int32 Segment = 1; Segment <= SegmentCount; ++Segment)
		{
			const FPose End = TruckLoopPose(Segment < SegmentCount ? TruckLoopLength * Segment / SegmentCount : 0.f);
			const FVector StartCenter = Start.Position + FVector(0, 0, 1);
			const FVector EndCenter = End.Position + FVector(0, 0, 1);
			const FVector StartEdge = RoadEdge(Start);
			const FVector EndEdge = RoadEdge(End);
			G.Face(StartCenter - StartEdge, EndCenter - EndEdge, EndCenter + EndEdge, StartCenter + StartEdge,
				FVector::UpVector, FProcMeshTangent(RoadDirection(Start), false), Asphalt);
			Start = End;
		}
		for (float Distance = 900.f; Distance < TruckLoopLength; Distance += 1400.f)
		{
			const FPose Pose = TruckLoopPose(Distance);
			Arrow(G, Pose.Position + FVector(0, 0, 5), RoadDirection(Pose));
		}
		for (float Stop : {0.f, TruckHandoffDistance})
		{
			for (int32 Index = 0; Index < QuayLayout::TruckCount; ++Index)
			{
				const FPose Pose = TruckLoopPose(Stop - Index * QuayLayout::TruckSpacing);
				const FVector Forward = RoadDirection(Pose);
				const FVector Side(-Forward.Y, Forward.X, 0.f);
				for (float Edge : {-1.f, 1.f})
				{
					G.Quad(Pose.Position + Side * (Edge * 180.f) + FVector(0, 0, 6),
						Forward * (Index == 0 ? TruckLength * 0.5f : 90.f), Side * 9.f, Index == 0 ? Yellow : Steel);
				}
			}
		}
	}

	FGeometry BuildSurface()
	{
		FGeometry G;
		G.Box(FVector((MinX + MaxX) * 0.5f, (WaterEdgeY + MaxY) * 0.5f, -35),
			FVector(MaxX - MinX, MaxY - WaterEdgeY, 70), Concrete);
		G.Box(FVector((MinX + MaxX) * 0.5f, (MinY + WaterEdgeY) * 0.5f, 3),
			FVector(MaxX - MinX, WaterEdgeY - MinY, 12), Water);
		AddTruckLoop(G);
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const float Y = Row == 0 ? SouthRowY : NorthRowY;
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const FVector Slot = QuayLayout::SlotPosition(Row * Columns + Column);
				Stripe(G, Slot.X, Y, ContainerLength * 0.5f + 18, ContainerWidth * 0.5f + 18, Asphalt, 1);
				Stripe(G, Slot.X, Y - (Row == 0 ? 1 : -1) * (ContainerWidth * 0.5f + 18),
					ContainerLength * 0.5f + 18, 4, White);
				Stripe(G, Slot.X - ContainerLength * 0.5f - 18, Y, 4, ContainerWidth * 0.5f + 18, White);
				Stripe(G, Slot.X + ContainerLength * 0.5f + 18, Y, 4, ContainerWidth * 0.5f + 18, White);
			}
		}
		constexpr float AisleHalfWidth = 800.f;
		for (float Y : {SouthLaneY, NorthLaneY})
		{
			Stripe(G, (FirstColumnX + CrossoverX) * 0.5f, Y,
				(CrossoverX - FirstColumnX) * 0.5f + AisleHalfWidth, AisleHalfWidth, Steel, 1.f);
		}
		Stripe(G, CrossoverX, (SouthLaneY + NorthLaneY) * 0.5f, AisleHalfWidth,
			(NorthLaneY - SouthLaneY) * 0.5f + AisleHalfWidth, Steel, 1.1f);
		return G;
	}

	FGeometry BuildShip()
	{
		FGeometry G;
		G.Box(FVector(0, 0, 90), FVector(ShipLength, ShipBeam, 180), FLinearColor(0.08f, 0.12f, 0.16f));
		G.Box(FVector(0, 0, ShipDeckHeight - 22), FVector(ShipLength - 180, ShipBeam - 80, 44), Steel);
		G.Box(FVector(1400, 0, 430), FVector(500, 700, 480), FLinearColor(0.78f, 0.81f, 0.78f));
		G.Box(FVector(1400, -355, 485), FVector(340, 10, 170), Glass);
		G.Box(FVector(-1250, 0, 370), FVector(32, 32, 520), Yellow);
		G.Box(FVector(-1250, 0, 640), FVector(260, 16, 16), Yellow);
		for (int32 I = 0; I < ShipSlotCount; ++I)
		{
			Stripe(G, (I - 1.5f) * 600.f, 0, 284, 74, Ink, ShipDeckHeight + 1.f);
		}
		return G;
	}

	FGeometry BuildCrane()
	{
		FGeometry G;
		G.Box(FVector(0, CraneWaterRailY, 80), FVector(180, 90, 100), Yellow);
		G.Box(FVector(0, CraneLandRailY, 80), FVector(180, 90, 100), Yellow);
		for (float Y : {CraneWaterRailY, CraneLandRailY})
		{
			G.Box(FVector(0, Y, 625), FVector(120, 62, 1200), Yellow);
			G.Box(FVector(0, Y, 1210), FVector(120, 62, 80), Steel);
		}
		const float BeamY = (ShipY + CraneLandRailY) * 0.5f;
		const float BeamLength = CraneLandRailY - ShipY;
		const float BeamZ = CraneClearHeight + ContainerHeight + 100.f;
		G.Box(FVector(0, BeamY, BeamZ), FVector(120, BeamLength, 85), Yellow);
		G.Box(FVector(0, BeamY, BeamZ + 55), FVector(120, BeamLength, 25), Ink);
		G.Box(FVector(0, ShipY, BeamZ - 95), FVector(90, 100, 140), Glass);
		return G;
	}

	FGeometry BuildCraneCables()
	{
		FGeometry G;
		for (float X : {-ContainerLength * 0.36f, ContainerLength * 0.36f})
		{
			G.Box(FVector(X, 0, 0), FVector(8, 8, 1), Ink);
		}
		return G;
	}

	FGeometry BuildCraneTrolley()
	{
		FGeometry G;
		G.Box(FVector::ZeroVector, FVector(ContainerLength * 0.8f, 85, 40), Steel);
		return G;
	}

	FGeometry BuildStacker()
	{
		FGeometry G;
		G.Box(FVector(-40, 0, 70), FVector(StackerLength, StackerWidth, 45), Yellow);
		G.Box(FVector(150, 0, 280), FVector(80, StackerWidth - 20, 470), Yellow);
		G.Box(FVector(200, 0, 420), FVector(120, StackerWidth - 30, 35), Steel);
		G.Box(FVector(80, -70, 190), FVector(120, 8, 100), Glass);
		for (float Side : {-1.f, 1.f})
		{
			for (float X : {-210.f, 180.f})
			{
				G.Wheel(FVector(X, Side * 105.f, 40), 40, 32);
			}
		}
		return G;
	}

	FGeometry BuildSpreader()
	{
		FGeometry G;
		G.Box(FVector(0, 0, 10), FVector(ContainerLength - 20, ContainerWidth + 18, 20), Mint);
		for (float X : {-ContainerLength * 0.5f + 22, ContainerLength * 0.5f - 22})
		{
			G.Box(FVector(X, 0, 5), FVector(30, ContainerWidth + 38, 10), Yellow);
		}
		return G;
	}

	FGeometry BuildStackerBoom()
	{
		FGeometry G;
		G.Box(FVector::ZeroVector, FVector(1, 60, 46), Yellow);
		return G;
	}

	FGeometry BuildCargo(int32 Index)
	{
		FGeometry G;
		const FLinearColor Main = CargoColors[Index];
		G.Box(FVector(0, 0, ContainerHeight * 0.5f), FVector(ContainerLength - 8, ContainerWidth - 8, ContainerHeight - 8), Main);
		for (float Side : {-1.f, 1.f})
		{
			G.Box(FVector(0, Side * (ContainerWidth * 0.5f - 3), ContainerHeight * 0.5f),
				FVector(ContainerLength - 30, 7, ContainerHeight - 18), FMath::Lerp(Main, White, 0.18f));
		}
		return G;
	}

	void ApplyPose(USceneComponent& Component, const FPose& Pose)
	{
		Component.SetRelativeLocationAndRotation(Pose.Position, FRotator(0.f, Pose.Yaw, 0.f));
	}
}

AQuayScene::AQuayScene()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("QuayOrigin")));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> VertexColorMaterial(
		TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
	SurfaceMaterial = VertexColorMaterial.Object;
}

void AQuayScene::InitializeScene()
{
	if (Surface)
	{
		return;
	}

	USceneComponent& Origin = *GetRootComponent();
	Surface = MakeMesh(*this, Origin, TEXT("QuaySurface"), BuildSurface(), SurfaceMaterial, false);
	Ship = MakeMesh(*this, Origin, TEXT("Ship"), BuildShip(), SurfaceMaterial);
	Crane = MakeMesh(*this, Origin, TEXT("QuayCrane"), BuildCrane(), SurfaceMaterial);
	for (int32 Index = 0; Index < QuayLayout::TruckCount; ++Index)
	{
		Trucks.Add(MakePortTruckMesh(*this, Origin, FName(*FString::Printf(TEXT("QuayTruck%d"), Index + 1)),
			Index, SurfaceMaterial));
	}
	Stacker = MakeMesh(*this, Origin, TEXT("ReachStacker"), BuildStacker(), SurfaceMaterial);
	CraneSpreader = MakeMesh(*this, Origin, TEXT("CraneSpreader"), BuildSpreader(), SurfaceMaterial);
	CraneTrolley = MakeMesh(*this, Origin, TEXT("CraneTrolley"), BuildCraneTrolley(), SurfaceMaterial);
	CraneCables = MakeMesh(*this, Origin, TEXT("CraneCables"), BuildCraneCables(), SurfaceMaterial, false);
	StackerBoom = MakeMesh(*this, Origin, TEXT("StackerBoom"), BuildStackerBoom(), SurfaceMaterial);
	StackerSpreader = MakeMesh(*this, Origin, TEXT("StackerSpreader"), BuildSpreader(), SurfaceMaterial);
	for (int32 Index = 0; Index < CargoCount; ++Index)
	{
		Cargo.Add(MakeMesh(*this, Origin, FName(*FString::Printf(TEXT("QuayCargo%d"), Index)),
			BuildCargo(Index), SurfaceMaterial));
	}
}

void AQuayScene::Present(const FQuaySnapshot& Snapshot)
{
	if (!Surface)
	{
		return;
	}

	ApplyPose(*Ship, Snapshot.Ship);
	Ship->SetVisibility(Snapshot.ShipState != EQuayShipState::Gone);
	for (int32 Index = 0; Index < QuayLayout::TruckCount; ++Index)
	{
		ApplyPose(*Trucks[Index], Snapshot.Trucks[Index].Pose);
	}
	ApplyPose(*Stacker, Snapshot.Stacker);
	Crane->SetRelativeLocation(FVector(Snapshot.CraneGantryX, 0, 0));
	FPose CraneSpreaderPose = Snapshot.CraneSpreader;
	FPose StackerSpreaderPose = Snapshot.StackerSpreader;
	CraneSpreaderPose.Position.Z += ContainerHeight;
	StackerSpreaderPose.Position.Z += ContainerHeight;
	ApplyPose(*CraneSpreader, CraneSpreaderPose);
	ApplyPose(*StackerSpreader, StackerSpreaderPose);
	const float BeamZ = CraneClearHeight + ContainerHeight + 100.f;
	CraneTrolley->SetRelativeLocation(FVector(CraneSpreaderPose.Position.X, CraneSpreaderPose.Position.Y, BeamZ));
	const float SpreaderTop = CraneSpreaderPose.Position.Z + 20.f;
	const float CableLength = FMath::Max(20.f, BeamZ - SpreaderTop);
	CraneCables->SetRelativeLocation(FVector(CraneSpreaderPose.Position.X, CraneSpreaderPose.Position.Y,
		SpreaderTop + CableLength * 0.5f));
	CraneCables->SetRelativeRotation(FRotator(0.f, CraneSpreaderPose.Yaw, 0.f));
	CraneCables->SetRelativeScale3D(FVector(1.f, 1.f, CableLength));

	const FRotator StackerRotation(0.f, Snapshot.Stacker.Yaw, 0.f);
	const FVector BoomStart = Snapshot.Stacker.Position + StackerRotation.RotateVector(FVector(150, 0, 450));
	const FVector BoomEnd = StackerSpreaderPose.Position + FVector(0, 0, 20);
	const FVector BoomAxis = BoomEnd - BoomStart;
	StackerBoom->SetRelativeLocationAndRotation((BoomStart + BoomEnd) * 0.5f, BoomAxis.Rotation());
	StackerBoom->SetRelativeScale3D(FVector(BoomAxis.Size(), 1, 1));

	for (int32 Index = 0; Index < CargoCount; ++Index)
	{
		const FQuayCargoSnapshot& Item = Snapshot.Cargo[Index];
		Cargo[Index]->SetVisibility(Item.bVisible);
		ApplyPose(*Cargo[Index], Item.Pose);
	}
}
