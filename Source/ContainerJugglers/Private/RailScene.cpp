#include "RailScene.h"

#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	using namespace ContainerJugglers;
	using namespace ContainerJugglers::RailLayout;

	const FLinearColor Concrete(0.17f, 0.23f, 0.28f);
	const FLinearColor Asphalt(0.055f, 0.073f, 0.090f);
	const FLinearColor Ballast(0.19f, 0.22f, 0.23f);
	const FLinearColor Ink(0.025f, 0.039f, 0.054f);
	const FLinearColor White(0.86f, 0.91f, 0.90f);
	const FLinearColor Yellow(0.97f, 0.52f, 0.035f);
	const FLinearColor Mint(0.11f, 0.69f, 0.60f);
	const FLinearColor Steel(0.32f, 0.44f, 0.50f);
	const FLinearColor Rubber(0.026f, 0.028f, 0.033f);
	const FLinearColor Glass(0.055f, 0.14f, 0.20f);
	const FLinearColor CargoColors[] = {
		FLinearColor(0.78f, 0.10f, 0.064f), FLinearColor(0.075f, 0.31f, 0.77f),
		FLinearColor(0.035f, 0.51f, 0.30f), FLinearColor(0.76f, 0.24f, 0.035f),
		FLinearColor(0.55f, 0.12f, 0.58f), FLinearColor(0.06f, 0.47f, 0.68f),
		FLinearColor(0.78f, 0.39f, 0.05f), FLinearColor(0.16f, 0.48f, 0.23f),
		FLinearColor(0.67f, 0.17f, 0.12f), FLinearColor(0.16f, 0.26f, 0.65f),
		FLinearColor(0.74f, 0.48f, 0.07f), FLinearColor(0.19f, 0.52f, 0.48f)
	};

	constexpr float TrackGaugeHalf = 72.f;
	constexpr float RailTop = 8.f;
	constexpr float BeamZ = CraneClearHeight + ContainerHeight + 140.f;
	constexpr float TrolleyBottom = BeamZ - 60.f;
	constexpr float SpreaderThickness = 20.f;

	struct FGeometry
	{
		TArray<FVector> Vertices;
		TArray<int32> Indices;
		TArray<FVector> Normals;
		TArray<FLinearColor> Colors;
		TArray<FProcMeshTangent> Tangents;

		void Quad(const FVector& Center, const FVector& U, const FVector& V, const FLinearColor& Color)
		{
			const FVector Normal = FVector::CrossProduct(U, V).GetSafeNormal();
			const FProcMeshTangent Tangent(U.GetSafeNormal(), false);
			const int32 Start = Vertices.Num();
			for (const FVector& Point : {Center - U - V, Center + U - V, Center + U + V, Center - U + V})
			{
				Vertices.Add(Point);
				Normals.Add(Normal);
				Colors.Add(Color);
				Tangents.Add(Tangent);
			}
			Indices.Append({Start, Start + 2, Start + 1, Start, Start + 3, Start + 2});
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

		void Triangle(const FVector& A, const FVector& B, const FVector& C, const FLinearColor& Color)
		{
			const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			const FProcMeshTangent Tangent((B - A).GetSafeNormal(), false);
			const int32 Start = Vertices.Num();
			for (const FVector& Point : {A, B, C})
			{
				Vertices.Add(Point);
				Normals.Add(Normal);
				Colors.Add(Color);
				Tangents.Add(Tangent);
			}
			Indices.Append({Start, Start + 2, Start + 1});
		}

		void Wheel(const FVector& Center, float Radius, float Width, const FLinearColor& Color)
		{
			constexpr int32 Sides = 12;
			const FVector Axle(0, Width * 0.5f, 0);
			for (int32 I = 0; I < Sides; ++I)
			{
				const float A = 2.f * PI * I / Sides;
				const float B = 2.f * PI * (I + 1) / Sides;
				const FVector P(Radius * FMath::Cos(A), 0, Radius * FMath::Sin(A));
				const FVector Q(Radius * FMath::Cos(B), 0, Radius * FMath::Sin(B));
				Quad(Center + (P + Q) * 0.5f, Axle, (Q - P) * 0.5f, Color);
				Triangle(Center + Axle, Center + Axle + Q, Center + Axle + P, Color);
				Triangle(Center - Axle, Center - Axle + P, Center - Axle + Q, Color);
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

	void Stripe(FGeometry& G, float X, float Y, float HalfX, float HalfY, const FLinearColor& Color, float Z)
	{
		G.Quad(FVector(X, Y, Z), FVector(HalfX, 0, 0), FVector(0, HalfY, 0), Color);
	}

	FGeometry BuildYard()
	{
		FGeometry G;
		const float CenterX = (MinX + MaxX) * 0.5f;
		const float CenterY = (MinY + MaxY) * 0.5f;
		G.Box(FVector(CenterX, CenterY, -32), FVector(MaxX - MinX, MaxY - MinY, 64), Concrete);
		const float TrackCenterX = (TrackMinX + TrackMaxX) * 0.5f;
		Stripe(G, TrackCenterX, TrackY, (TrackMaxX - TrackMinX) * 0.5f, 235, Ballast, 0.1f);
		for (float X = TrackMinX + 15.f; X <= TrackMaxX - 15.f; X += 85.f)
		{
			G.Box(FVector(X, TrackY, 1.5f), FVector(30, 240, 3), Ink);
		}
		for (float Y : {TrackY - TrackGaugeHalf, TrackY + TrackGaugeHalf})
		{
			G.Box(FVector(TrackCenterX, Y, 5.5f), FVector(TrackMaxX - TrackMinX, 10, 5), Steel);
		}
		for (float X = MinX + 750.f; X < MaxX - 300.f; X += 1800.f)
		{
			const float Y = TrackY - 190.f;
			Stripe(G, X, Y, 53, 5, White, 0.3f);
			G.Quad(FVector(X + 48, Y - 12, 0.3f), FVector(16, 0, 0), FVector(12, 12, 0), White);
			G.Quad(FVector(X + 48, Y + 12, 0.3f), FVector(16, 0, 0), FVector(-12, 12, 0), White);
		}
		// The three wagon centers at the service stop are the only berth.
		for (int32 Wagon = 0; Wagon < WagonCount; ++Wagon)
		{
			const float X = WagonPose(Wagon, BerthX).Position.X;
			for (float Side : {-1.f, 1.f})
			{
				Stripe(G, X, TrackY + Side * 250.f, 290, 5, Yellow, 0.3f);
				Stripe(G, X + Side * 290.f, TrackY + 270.f, 5, 20, Yellow, 0.3f);
			}
		}
		for (int32 Slot = 0; Slot < RailLayout::SlotCount; ++Slot)
		{
			const FVector P = RailLayout::SlotPosition(Slot);
			Stripe(G, P.X, P.Y, ContainerLength * 0.5f + 3.f, ContainerWidth * 0.5f + 3.f, Asphalt, 0.1f);
			for (float Side : {-1.f, 1.f})
			{
				Stripe(G, P.X + Side * (ContainerLength * 0.5f + 3.f), P.Y, 2, ContainerWidth * 0.5f + 3.f, Steel, 0.2f);
				Stripe(G, P.X, P.Y + Side * (ContainerWidth * 0.5f + 3.f), ContainerLength * 0.5f + 3.f, 2, Steel, 0.2f);
			}
		}
		for (float Y : {CraneSouthRailY, CraneNorthRailY})
		{
			G.Box(FVector((CraneMinX + CraneMaxX) * 0.5f, Y, 3), FVector(CraneMaxX - CraneMinX + 760, 24, 6), Ink);
			G.Box(FVector((CraneMinX + CraneMaxX) * 0.5f, Y, 7), FVector(CraneMaxX - CraneMinX + 760, 8, 2), Steel);
		}
		// The shed is yard-local; it is not the train's departure boundary.
		const float ShedLength = MaxX - ExitPortalX;
		const float ShedX = (ExitPortalX + MaxX) * 0.5f;
		for (float Side : {-1.f, 1.f})
		{
			G.Box(FVector(ShedX, TrackY + Side * 238.f, 200), FVector(ShedLength, 16, 400), Asphalt);
			G.Box(FVector(ExitPortalX, TrackY + Side * 238.f, 205), FVector(30, 30, 410), Yellow);
		}
		G.Box(FVector(ShedX, TrackY, 410), FVector(ShedLength, 492, 20), Steel);
		G.Box(FVector(ExitPortalX, TrackY, 410), FVector(30, 492, 24), Yellow);
		return G;
	}

	void AddRailWheels(FGeometry& G)
	{
		for (float X : {-220.f, -155.f, 155.f, 220.f})
		{
			for (float Side : {-1.f, 1.f})
			{
				const float Y = Side * TrackGaugeHalf;
				G.Wheel(FVector(X, Y, RailTop + 32.f), 32, 18, Rubber);
				G.Wheel(FVector(X, Y + Side * 10.f, RailTop + 32.f), 13, 2, Steel);
			}
		}
	}

	FGeometry BuildLocomotive()
	{
		FGeometry G;
		AddRailWheels(G);
		G.Box(FVector(0, 0, 79), FVector(LocomotiveLength - 20, LocomotiveWidth - 35, 18), Ink);
		G.Box(FVector(-65, 0, 160), FVector(420, LocomotiveWidth - 45, 145), FLinearColor(0.08f, 0.35f, 0.41f));
		G.Box(FVector(185, 0, 188), FVector(170, LocomotiveWidth - 45, 200), FLinearColor(0.08f, 0.35f, 0.41f));
		G.Box(FVector(185, 0, 292), FVector(180, LocomotiveWidth - 35, 12), Ink);
		for (float Side : {-1.f, 1.f})
		{
			G.Box(FVector(185, Side * (LocomotiveWidth - 43) * 0.5f, 226), FVector(120, 4, 55), Glass);
			G.Box(FVector(-68, Side * (LocomotiveWidth - 43) * 0.5f, 150), FVector(380, 4, 12), Yellow);
			for (float X : {-210.f, -175.f, -140.f, -105.f})
			{
				G.Box(FVector(X, Side * (LocomotiveWidth - 41) * 0.5f, 203), FVector(13, 3, 35), Ink);
			}
		}
		G.Box(FVector(272, 0, 226), FVector(4, 170, 55), Glass);
		G.Box(FVector(301, 0, 91), FVector(16, LocomotiveWidth - 10, 18), Yellow);
		return G;
	}

	FGeometry BuildWagon()
	{
		FGeometry G;
		AddRailWheels(G);
		G.Box(FVector(0, 0, 83), FVector(WagonLength - 20, WagonWidth - 20, 22), Ink);
		G.Box(FVector(0, 0, 97), FVector(WagonLength - 35, WagonWidth - 25, 6), Steel);
		for (float Side : {-1.f, 1.f})
		{
			G.Box(FVector(0, Side * (WagonWidth * 0.5f - 4), 89), FVector(WagonLength - 20, 8, 18), Yellow);
			for (float X : {-275.f, 275.f})
			{
				G.Box(FVector(X, Side * 90.f, 98), FVector(24, 28, 4), White);
			}
		}
		return G;
	}

	FGeometry BuildGantry()
	{
		FGeometry G;
		for (float Y : {CraneSouthRailY, CraneNorthRailY})
		{
			for (float X : {-350.f, 350.f})
			{
				G.Box(FVector(X, Y, 32), FVector(100, 74, 48), Ink);
				G.Box(FVector(X, Y, (BeamZ + 10.f) * 0.5f), FVector(55, 55, BeamZ - 10.f), Yellow);
			}
			G.Box(FVector(0, Y, BeamZ), FVector(755, 65, 60), Yellow);
		}
		for (float X : {-350.f, 350.f})
		{
			G.Box(FVector(X, (CraneSouthRailY + CraneNorthRailY) * 0.5f, BeamZ),
				FVector(55, CraneNorthRailY - CraneSouthRailY, 60), Yellow);
			G.Box(FVector(X, (CraneSouthRailY + CraneNorthRailY) * 0.5f, BeamZ + 34),
				FVector(25, CraneNorthRailY - CraneSouthRailY, 8), Ink);
		}
		G.Box(FVector(-350, CraneNorthRailY - 100, BeamZ - 100), FVector(52, 140, 105), Glass);
		return G;
	}

	FGeometry BuildTrolley()
	{
		FGeometry G;
		G.Box(FVector(0, 0, BeamZ - 45), FVector(650, 90, 30), Steel);
		return G;
	}

	FGeometry BuildSpreader()
	{
		FGeometry G;
		G.Box(FVector(0, 0, SpreaderThickness * 0.5f), FVector(ContainerLength - 20, 40, SpreaderThickness), Mint);
		for (float X : {-ContainerLength * 0.5f + 22, ContainerLength * 0.5f - 22})
		{
			G.Box(FVector(X, 0, SpreaderThickness * 0.5f), FVector(32, ContainerWidth - 8, SpreaderThickness), Yellow);
		}
		return G;
	}

	FGeometry BuildHoist()
	{
		FGeometry G;
		for (float X : {-ContainerLength * 0.4f, ContainerLength * 0.4f})
		{
			for (float Y : {-35.f, 35.f})
			{
				G.Box(FVector(X, Y, 0.5f), FVector(7, 7, 1), Ink);
			}
		}
		return G;
	}

	FGeometry BuildCargo(int32 Index)
	{
		FGeometry G;
		const FLinearColor Main = CargoColors[Index % UE_ARRAY_COUNT(CargoColors)];
		const FLinearColor Trim = FMath::Lerp(Main, Ink, 0.43f);
		const FLinearColor Rib = FMath::Lerp(Main, White, 0.17f);
		G.Box(FVector(0, 0, ContainerHeight * 0.5f),
			FVector(ContainerLength - 8, ContainerWidth - 8, ContainerHeight - 8), Main);
		for (float Side : {-1.f, 1.f})
		{
			for (float Z : {4.f, ContainerHeight - 4.f})
			{
				G.Box(FVector(0, Side * (ContainerWidth * 0.5f - 4), Z), FVector(ContainerLength, 8, 8), Trim);
			}
			for (float X : {-ContainerLength * 0.5f + 4, ContainerLength * 0.5f - 4})
			{
				G.Box(FVector(X, Side * (ContainerWidth * 0.5f - 4), ContainerHeight * 0.5f),
					FVector(8, 8, ContainerHeight), Trim);
			}
			for (int32 RibIndex = -10; RibIndex <= 10; ++RibIndex)
			{
				G.Box(FVector(RibIndex * 25.f, Side * (ContainerWidth * 0.5f - 3), ContainerHeight * 0.5f),
					FVector(5, 5, ContainerHeight - 20), Rib);
			}
		}
		return G;
	}

	void ApplyPose(USceneComponent& Component, const FPose& Pose)
	{
		Component.SetRelativeLocationAndRotation(Pose.Position, FRotator(0.f, Pose.Yaw, 0.f));
	}
}

ARailScene::ARailScene()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RailOrigin")));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> VertexColorMaterial(
		TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
	SurfaceMaterial = VertexColorMaterial.Object;
}

void ARailScene::InitializeScene()
{
	if (Yard)
	{
		return;
	}
	USceneComponent& Origin = *GetRootComponent();
	Yard = MakeMesh(*this, Origin, TEXT("RailYard"), BuildYard(), SurfaceMaterial, false);
	Yard->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	Locomotive = MakeMesh(*this, Origin, TEXT("Locomotive"), BuildLocomotive(), SurfaceMaterial);
	for (int32 Index = 0; Index < WagonCount; ++Index)
	{
		Wagons.Add(MakeMesh(*this, Origin, FName(*FString::Printf(TEXT("RailWagon%d"), Index)),
			BuildWagon(), SurfaceMaterial));
	}
	Gantry = MakeMesh(*this, Origin, TEXT("RailGantry"), BuildGantry(), SurfaceMaterial);
	Trolley = MakeMesh(*this, Origin, TEXT("RailTrolley"), BuildTrolley(), SurfaceMaterial);
	Spreader = MakeMesh(*this, Origin, TEXT("RailSpreader"), BuildSpreader(), SurfaceMaterial);
	Hoist = MakeMesh(*this, Origin, TEXT("RailHoist"), BuildHoist(), SurfaceMaterial, false);
	for (int32 Index = 0; Index < RailLayout::CargoCount; ++Index)
	{
		Cargo.Add(MakeMesh(*this, Origin, FName(*FString::Printf(TEXT("RailCargo%d"), Index)),
			BuildCargo(Index), SurfaceMaterial));
	}
}

void ARailScene::Present(const FRailSnapshot& Snapshot)
{
	if (!Yard)
	{
		return;
	}
	const bool bTrainVisible = Snapshot.TrainState != ERailTrainState::Gone;
	ApplyPose(*Locomotive, Snapshot.Locomotive);
	Locomotive->SetVisibility(bTrainVisible && SharedWorldLayout::OverlapsMapX(Locomotive->Bounds.GetBox()));
	for (int32 Index = 0; Index < WagonCount; ++Index)
	{
		ApplyPose(*Wagons[Index], Snapshot.Wagons[Index].Pose);
		Wagons[Index]->SetVisibility(bTrainVisible && SharedWorldLayout::OverlapsMapX(Wagons[Index]->Bounds.GetBox()));
	}
	Gantry->SetRelativeLocationAndRotation(FVector(Snapshot.CraneGantryX, 0, 0), FRotator::ZeroRotator);
	Trolley->SetRelativeLocationAndRotation(FVector(Snapshot.CraneGantryX, Snapshot.CraneSpreader.Position.Y, 0),
		FRotator::ZeroRotator);
	FPose SpreaderPose = Snapshot.CraneSpreader;
	SpreaderPose.Position.Z += ContainerHeight;
	ApplyPose(*Spreader, SpreaderPose);
	const float HoistBottom = SpreaderPose.Position.Z + SpreaderThickness;
	const float HoistLength = FMath::Max(0.f, TrolleyBottom - HoistBottom);
	Hoist->SetRelativeLocationAndRotation(FVector(SpreaderPose.Position.X, SpreaderPose.Position.Y, HoistBottom),
		FRotator(0.f, SpreaderPose.Yaw, 0.f));
	Hoist->SetRelativeScale3D(FVector(1, 1, HoistLength));
	for (int32 Index = 0; Index < RailLayout::CargoCount; ++Index)
	{
		const FRailCargoSnapshot& Item = Snapshot.Cargo[Index];
		ApplyPose(*Cargo[Index], Item.Pose);
		Cargo[Index]->SetVisibility(Item.bVisible && (Item.Location != ERailCargoLocation::Wagon
			|| (bTrainVisible && SharedWorldLayout::OverlapsMapX(Cargo[Index]->Bounds.GetBox()))));
	}
}
