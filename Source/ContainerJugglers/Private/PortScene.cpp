#include "PortScene.h"
#include "PortTruckMesh.h"
#include "SharedWorldLayout.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	using namespace ContainerJugglers;

	const FLinearColor Asphalt(0.055f, 0.073f, 0.090f);
	const FLinearColor Concrete(0.17f, 0.23f, 0.28f);
	const FLinearColor Ink(0.025f, 0.039f, 0.054f);
	const FLinearColor White(0.86f, 0.91f, 0.90f);
	const FLinearColor Yellow(0.97f, 0.52f, 0.035f);
	const FLinearColor Mint(0.11f, 0.69f, 0.60f);
	const FLinearColor Steel(0.32f, 0.44f, 0.50f);
	const FLinearColor Rubber(0.026f, 0.028f, 0.033f);
	const FLinearColor Glass(0.055f, 0.14f, 0.20f);
	const FLinearColor CargoColors[] = {
		FLinearColor(0.78f, 0.10f, 0.064f),
		FLinearColor(0.075f, 0.31f, 0.77f),
		FLinearColor(0.035f, 0.51f, 0.30f),
		FLinearColor(0.76f, 0.24f, 0.035f)
	};
	static_assert(UE_ARRAY_COUNT(CargoColors) == ContainerCount);

	constexpr float LiftGuideTop = 500.f;
	constexpr float SpreaderThickness = 20.f;
	constexpr float PlatformStart = -4830.f;
	constexpr float PlatformEnd = 3990.f;
	constexpr float PlatformCenter = (PlatformStart + PlatformEnd) * 0.5f;
	constexpr float PlatformHalfLength = (PlatformEnd - PlatformStart) * 0.5f;
	constexpr float RoadCenterX = (SharedWorldLayout::TruckLocalMinX + SharedWorldLayout::TruckLocalMaxX) * 0.5f;
	constexpr float RoadHalfLength = (SharedWorldLayout::TruckLocalMaxX - SharedWorldLayout::TruckLocalMinX) * 0.5f;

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

		void Triangle(const FVector& A, const FVector& B, const FVector& C, const FLinearColor& Color)
		{
			const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			const FProcMeshTangent Tangent((B - A).GetSafeNormal(), false);
			const int32 Start = Vertices.Num();
			Vertex(A, Normal, Tangent, Color);
			Vertex(B, Normal, Tangent, Color);
			Vertex(C, Normal, Tangent, Color);
			Indices.Append({Start, Start + 2, Start + 1});
		}

		void Quad(const FVector& Center, const FVector& U, const FVector& V, const FLinearColor& Color)
		{
			const FVector Normal = FVector::CrossProduct(U, V).GetSafeNormal();
			const FProcMeshTangent Tangent(U.GetSafeNormal(), false);
			const int32 Start = Vertices.Num();
			Vertex(Center - U - V, Normal, Tangent, Color);
			Vertex(Center + U - V, Normal, Tangent, Color);
			Vertex(Center + U + V, Normal, Tangent, Color);
			Vertex(Center - U + V, Normal, Tangent, Color);
			Indices.Append({Start, Start + 2, Start + 1, Start, Start + 3, Start + 2});
		}

		void Box(const FVector& Center, const FVector& Size, const FLinearColor& Color)
		{
			const FVector X(Size.X * 0.5, 0, 0);
			const FVector Y(0, Size.Y * 0.5, 0);
			const FVector Z(0, 0, Size.Z * 0.5);
			Quad(Center + X, Y, Z, Color);
			Quad(Center - X, -Y, Z, Color);
			Quad(Center + Y, -X, Z, Color);
			Quad(Center - Y, X, Z, Color);
			Quad(Center + Z, X, Y, Color);
			Quad(Center - Z, -X, Y, Color);
		}

		void WheelCylinder(const FVector& Center, float Radius, float Width, const FLinearColor& Color)
		{
			constexpr int32 Sides = 12;
			const FVector HalfAxle(0, Width * 0.5f, 0);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const float A = 2.f * PI * Side / Sides;
				const float B = 2.f * PI * (Side + 1) / Sides;
				const FVector P(Radius * FMath::Cos(A), 0, Radius * FMath::Sin(A));
				const FVector Q(Radius * FMath::Cos(B), 0, Radius * FMath::Sin(B));
				Quad(Center + (P + Q) * 0.5, HalfAxle, (Q - P) * 0.5, Color);
				Triangle(Center + HalfAxle, Center + HalfAxle + Q, Center + HalfAxle + P, Color);
				Triangle(Center - HalfAxle, Center - HalfAxle + P, Center - HalfAxle + Q, Color);
			}
		}

		// Five-by-seven painted glyphs share the same mesh section as the surface.
		void Label(const FString& Text, const FVector& Center, const FVector& Right, const FVector& Up,
			float Pixel, const FLinearColor& Color)
		{
			static constexpr uint8 Digits[][7] = {
				{14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},
				{14, 17, 1, 2, 4, 8, 31}, {30, 1, 1, 14, 1, 1, 30},
				{2, 6, 10, 18, 31, 2, 2}, {31, 16, 16, 30, 1, 1, 30},
				{14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},
				{14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14}
			};
			static constexpr uint8 A[] = {14, 17, 17, 31, 17, 17, 17};
			static constexpr uint8 B[] = {30, 17, 17, 30, 17, 17, 30};
			static constexpr uint8 C[] = {14, 17, 16, 16, 16, 17, 14};
			static constexpr uint8 Q[] = {14, 17, 17, 17, 21, 18, 13};
			static constexpr uint8 Y[] = {17, 17, 10, 4, 4, 4, 4};
			for (int32 I = 0; I < Text.Len(); ++I)
			{
				const TCHAR Character = Text[I];
				const uint8* Rows = nullptr;
				if (Character >= '0' && Character <= '9')
				{
					Rows = Digits[Character - '0'];
				}
				else
				{
					switch (Character)
					{
					case 'A': Rows = A; break;
					case 'B': Rows = B; break;
					case 'C': Rows = C; break;
					case 'Q': Rows = Q; break;
					case 'Y': Rows = Y; break;
					default: continue;
					}
				}
				const float GlyphX = (I - (Text.Len() - 1) * 0.5f) * 6.f;
				for (int32 Row = 0; Row < 7; ++Row)
				{
					// Merge adjacent lit pixels into horizontal strokes.
					for (int32 Col = 0; Col < 5;)
					{
						if (!(Rows[Row] & (16 >> Col)))
						{
							++Col;
							continue;
						}
						const int32 Start = Col++;
						while (Col < 5 && (Rows[Row] & (16 >> Col)))
						{
							++Col;
						}
						const FVector Offset = Right * ((GlyphX + (Start + Col - 1) * 0.5f - 2.f) * Pixel)
							+ Up * ((3 - Row) * Pixel);
						Quad(Center + Offset, -Right * (Pixel * (Col - Start) * 0.5f), Up * (Pixel * 0.5f), Color);
					}
				}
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

	void GroundLabel(FGeometry& G, const FString& Text, float X, float Y, float Pixel, const FLinearColor& Color)
	{
		G.Label(Text, FVector(X, Y, 3), -FVector::ForwardVector, FVector::RightVector, Pixel, Color);
	}

	void RoadArrow(FGeometry& G, float X)
	{
		const float Y = RoadY - 134.f;
		Stripe(G, X - 21.f, Y, 42, 8, White);
		G.Triangle(FVector(X + 20, Y - 24, 2), FVector(X + 68, Y, 2), FVector(X + 20, Y + 24, 2), White);
	}

	FGeometry BuildYard()
	{
		FGeometry G;
		G.Box(FVector(PlatformCenter, 10, -31), FVector(2 * PlatformHalfLength, 2200, 60), Concrete);
		Stripe(G, RoadCenterX, RoadY, RoadHalfLength, RoadHalfWidth, Asphalt, 0);
		for (float Side : {-1.f, 1.f})
		{
			Stripe(G, RoadCenterX, RoadY + Side * (RoadHalfWidth - 8), RoadHalfLength, 3, Steel);
		}
		for (float X = SharedWorldLayout::TruckLocalMinX + 250.f;
			X <= SharedWorldLayout::TruckLocalMaxX - 250.f; X += 1500.f)
		{
			RoadArrow(G, X);
		}
		for (float Y : {YardLaneY, MiddleLaneY})
		{
			for (int32 Dash = -7; Dash <= 7; ++Dash)
			{
				Stripe(G, Dash * 180.f, Y, 32, 3, Steel);
			}
		}
		for (int32 Slot = 0; Slot < SlotCount; ++Slot)
		{
			const FVector Pos = SlotPosition(Slot);
			Stripe(G, Pos.X, Pos.Y, 328, 117, Asphalt, 0);
			for (float Side : {-1.f, 1.f})
			{
				Stripe(G, Pos.X, Pos.Y + Side * 117, 328, 3, Steel);
				Stripe(G, Pos.X + Side * 328, Pos.Y, 3, 117, Steel);
				for (float End : {-1.f, 1.f})
				{
					Stripe(G, Pos.X + Side * 295, Pos.Y + End * 117, 33, 5, White);
					Stripe(G, Pos.X + Side * 328, Pos.Y + End * 92, 5, 25, White);
				}
			}
			Stripe(G, Pos.X, Pos.Y - 150, 43, 26, Ink, 1);
			GroundLabel(G, FString::Printf(TEXT("%02d"), Slot + 1), Pos.X, Pos.Y - 150, 6, White);
		}
		// Mark the full truck footprint around the simulation's cargo-centered stop.
		for (int32 Stop = 0; Stop < TruckCount; ++Stop)
		{
			const float X = BayX - TruckSpacing * Stop;
			const float Center = X + 64.f;
			const FLinearColor& Color = Stop == 0 ? Yellow : Steel;
			Stripe(G, Center, RoadY, 388, 121, Ink, 1);
			for (float Side : {-1.f, 1.f})
			{
				Stripe(G, Center, RoadY + Side * 121, 388, 4, Color);
				Stripe(G, Center + Side * 388, RoadY, 4, 121, Color);
			}
			Stripe(G, Center, RoadY - 241.f, 76, 31, Ink, 1);
			GroundLabel(G, Stop == 0 ? FString(TEXT("BAY")) : FString::Printf(TEXT("Q%d"), Stop),
				Center, RoadY - 241.f, 7, Stop == 0 ? Yellow : White);
		}
		for (float Y : {RoadY - 100.f, RoadY + 100.f})
		{
			Stripe(G, BayX, Y, 3, 16, Yellow);
		}
		for (int32 I = 0; I < 7; ++I)
		{
			const float X = BayX + (I - 3) * 38.f;
			Stripe(G, X, RoadY + 160.f, 9, 18, Yellow);
		}
		for (float Y : {-1040.f, 970.f})
		{
			G.Box(FVector(PlatformCenter, Y, 7), FVector(2 * PlatformHalfLength - 10.f, 18, 16), Ink);
			for (int32 I = -4; I <= 4; ++I)
			{
				Stripe(G, I * 900.f, Y, 57, 8, Steel, 16);
			}
		}
		return G;
	}

	FGeometry BuildCarrier()
	{
		FGeometry G;
		for (float X : {-242.f, 242.f})
		{
			G.Box(FVector(X, 0, 501), FVector(49, 350, 42), Yellow);
			for (float Side : {-1.f, 1.f})
			{
				const float Y = Side * 150.f;
				G.Box(FVector(X, Y, 277), FVector(41, 39, 421), Yellow);
				G.Box(FVector(X, Y, 89), FVector(68, 51, 84), Ink);
				G.WheelCylinder(FVector(X, Y, 40), 40, 42, Rubber);
				G.WheelCylinder(FVector(X, Y + Side * 23.f, 40), 19, 8, Steel);
				for (int32 Mark = 0; Mark < 3; ++Mark)
				{
					G.Box(FVector(X, Y + Side * 20.f, 102.f + 24.f * Mark), FVector(42, 2, 9), Ink);
				}
			}
		}
		for (float Y : {-150.f, 150.f})
		{
			G.Box(FVector(0, Y, 500), FVector(480, 38, 38), Yellow);
			G.Box(FVector(0, Y, 520), FVector(258, 27, 8), Ink);
		}
		G.Box(FVector(0, 0, 503), FVector(478, 66, 29), Steel);
		G.Box(FVector(166, -140, 423), FVector(114, 75, 110), Ink);
		G.Box(FVector(168, -179, 441), FVector(86, 5, 54), Glass);
		G.Box(FVector(224, -140, 441), FVector(4, 49, 54), Glass);
		G.Box(FVector(166, -140, 482), FVector(119, 80, 14), Yellow);
		G.Box(FVector(-189, -150, 535), FVector(26, 26, 23), Yellow);
		return G;
	}

	FGeometry BuildSpreader()
	{
		FGeometry G;
		G.Box(FVector(0, 0, 10), FVector(536, 44, SpreaderThickness), Mint);
		for (float X : {-253.f, 253.f})
		{
			G.Box(FVector(X, 0, 10), FVector(35, 136, SpreaderThickness), Mint);
			for (float Y : {-59.f, 59.f})
			{
				G.Box(FVector(X, Y, 5), FVector(31, 23, 10), Yellow);
			}
		}
		return G;
	}

	FGeometry BuildLiftGuides()
	{
		FGeometry G;
		for (float X : {-186.f, 186.f})
		{
			G.Box(FVector(X, 0, 0.5), FVector(12, 16, 1), Ink);
		}
		return G;
	}

	FGeometry BuildTruck(int32 Index)
	{
		const FLinearColor Cabs[] = {
			FLinearColor(0.07f, 0.44f, 0.49f), FLinearColor(0.40f, 0.16f, 0.48f), FLinearColor(0.52f, 0.26f, 0.08f)
		};
		static_assert(UE_ARRAY_COUNT(Cabs) == TruckCount);
		const FLinearColor& CabColor = Cabs[Index];
		FGeometry G;
		G.Box(FVector(42, 0, 57), FVector(684, 93, 34), Ink);
		G.Box(FVector(0, 0, TruckDeckHeight - 8), FVector(576, 152, 16), Steel);
		for (float Side : {-1.f, 1.f})
		{
			G.Box(FVector(0, Side * 74.f, 84), FVector(574, 7, 9), White);
			for (float X : {-224.f, -151.f, 348.f})
			{
				G.WheelCylinder(FVector(X, Side * 70.f, 35), 35, 30, Rubber);
				G.WheelCylinder(FVector(X, Side * 87.f, 35), 15, 7, Steel);
			}
			G.Box(FVector(350, Side * 72.f, 151), FVector(58, 4, 42), Glass);
			G.Box(FVector(403, Side * 49.f, 90), FVector(4, 23, 15), White);
			G.Box(FVector(-294, Side * 57.f, 75), FVector(6, 22, 13), CargoColors[0]);
		}
		G.Box(FVector(344, 0, 100), FVector(116, 140, 81), CabColor);
		G.Box(FVector(350, 0, 146), FVector(87, 140, 68), CabColor);
		G.Box(FVector(396, 0, 151), FVector(4, 115, 42), Glass);
		G.Box(FVector(405, 0, 113), FVector(5, 61, 13), Ink);
		G.Box(FVector(400, 0, 71), FVector(16, 147, 13), Ink);
		G.Box(FVector(349, 0, 181), FVector(94, 143, 9), CabColor);
		G.Label(FString::Printf(TEXT("%d"), Index + 1), FVector(349, 0, 186.5), -FVector::ForwardVector,
			FVector::RightVector, 7, White);
		return G;
	}

	FGeometry BuildContainer(int32 Index)
	{
		const FLinearColor& Main = CargoColors[Index];
		const FLinearColor Trim = FMath::Lerp(Main, Ink, 0.43f);
		const FLinearColor Rib = FMath::Lerp(Main, White, 0.17f);
		const float HalfX = ContainerLength * 0.5f;
		const float HalfY = ContainerWidth * 0.5f;
		const FString Label = FString::Printf(TEXT("C%02d"), Index + 1);
		FGeometry G;
		G.Box(FVector(0, 0, ContainerHeight * 0.5f), FVector(ContainerLength - 8, ContainerWidth - 8,
			ContainerHeight - 8), Main);
		for (float Side : {-1.f, 1.f})
		{
			for (float Z : {4.f, ContainerHeight - 4.f})
			{
				G.Box(FVector(0, Side * (HalfY - 4), Z), FVector(ContainerLength, 8, 8), Trim);
			}
			for (float End : {-1.f, 1.f})
			{
				G.Box(FVector(End * (HalfX - 4), Side * (HalfY - 4), ContainerHeight * 0.5f),
					FVector(8, 8, ContainerHeight), Trim);
			}
			for (int32 RibIndex = -10; RibIndex <= 10; ++RibIndex)
			{
				if (FMath::Abs(RibIndex) >= 4)
				{
					G.Box(FVector(RibIndex * 25.f, Side * (HalfY - 3), ContainerHeight * 0.5f),
						FVector(6, 5, ContainerHeight - 20), Rib);
				}
			}
			G.Box(FVector(0, Side * (HalfY - 1), ContainerHeight * 0.53f), FVector(191, 6, 87), Ink);
			G.Label(Label,
				FVector(0, Side * (HalfY + 3), ContainerHeight * 0.53f), FVector(Side, 0, 0),
				FVector::UpVector, 10, White);
			G.Box(FVector(Side * (HalfX - 2), 0, ContainerHeight * 0.53f), FVector(6, 108, 61), Ink);
			G.Label(Label, FVector(Side * (HalfX + 2), 0, ContainerHeight * 0.53f), FVector(0, -Side, 0),
				FVector::UpVector, 6, White);
		}
		G.Box(FVector(0, 0, ContainerHeight - 3), FVector(186, 88, 6), Ink);
		G.Label(Label, FVector(0, 0, ContainerHeight + 1),
			-FVector::ForwardVector, FVector::RightVector, 10, White);
		return G;
	}

	void ApplyPose(USceneComponent& Component, const FPose& Pose)
	{
		Component.SetRelativeLocationAndRotation(Pose.Position, FRotator(0.f, Pose.Yaw, 0.f));
	}
}

UProceduralMeshComponent* ContainerJugglers::MakePortTruckMesh(AActor& Owner, USceneComponent& Parent,
	FName Name, int32 Index, UMaterialInterface* Material)
{
	return MakeMesh(Owner, Parent, Name, BuildTruck(Index), Material);
}

APortScene::APortScene()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PortOrigin")));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> VertexColorMaterial(
		TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
	SurfaceMaterial = VertexColorMaterial.Object;
}

void APortScene::InitializeScene()
{
	if (Yard)
	{
		return;
	}

	USceneComponent& Origin = *GetRootComponent();
	Yard = MakeMesh(*this, Origin, TEXT("Yard"), BuildYard(), SurfaceMaterial, false);
	Carrier = MakeMesh(*this, Origin, TEXT("Carrier"), BuildCarrier(), SurfaceMaterial);
	Spreader = MakeMesh(*this, *Carrier, TEXT("Spreader"), BuildSpreader(), SurfaceMaterial);
	LiftGuides = MakeMesh(*this, *Carrier, TEXT("LiftGuides"), BuildLiftGuides(), SurfaceMaterial, false);
	for (int32 Index = 0; Index < TruckCount; ++Index)
	{
		Trucks.Add(MakePortTruckMesh(*this, Origin, FName(*FString::Printf(TEXT("Truck%d"), Index + 1)),
			Index, SurfaceMaterial));
	}
	for (int32 Index = 0; Index < ContainerCount; ++Index)
	{
		Containers.Add(MakeMesh(*this, Origin, FName(*FString::Printf(TEXT("Container%d"), Index + 1)),
			BuildContainer(Index), SurfaceMaterial));
	}

	const auto AddLight = [this, &Origin](FName Name, const FRotator& Rotation, const FColor& Color,
		float Intensity, bool bCastShadow)
	{
		UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(this, Name);
		Light->SetupAttachment(&Origin);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeRotation(Rotation);
		Light->SetLightColor(FLinearColor(Color));
		Light->SetIntensity(Intensity);
		Light->SetCastShadows(bCastShadow);
		if (bCastShadow)
		{
			Light->SetForwardShadingPriority(1);
			Light->SetDynamicShadowDistanceMovableLight(16000.f);
			Light->SetDynamicShadowCascades(1);
		}
		AddInstanceComponent(Light);
		Light->RegisterComponent();
	};
	AddLight(TEXT("KeyLight"), FRotator(-57, 31, 0), FColor(255, 246, 232), 3.2f, true);
	AddLight(TEXT("FillLight"), FRotator(-33, 210, 0), FColor(215, 231, 255), 1.15f, false);
}

void APortScene::Present(const FPortSnapshot& Snapshot)
{
	if (!Yard)
	{
		return;
	}
	ApplyPose(*Carrier, Snapshot.Carrier);
	Spreader->SetRelativeLocation(FVector(0, 0, Snapshot.SpreaderHeight));
	const float GuideBottom = Snapshot.SpreaderHeight + SpreaderThickness;
	LiftGuides->SetRelativeLocation(FVector(0, 0, GuideBottom));
	LiftGuides->SetRelativeScale3D(FVector(1, 1, FMath::Max(1.f, LiftGuideTop - GuideBottom)));

	for (int32 Index = 0; Index < TruckCount; ++Index)
	{
		const FTruck& Truck = Snapshot.Trucks[Index];
		ApplyPose(*Trucks[Index], Truck.Pose);
		Trucks[Index]->SetVisibility(Truck.bVisible && SharedWorldLayout::OverlapsMapX(Trucks[Index]->Bounds.GetBox()));
	}
	for (int32 Index = 0; Index < ContainerCount; ++Index)
	{
		const FContainer& Container = Snapshot.Containers[Index];
		ApplyPose(*Containers[Index], Container.Pose);
		Containers[Index]->SetVisibility(Container.bVisible
			&& SharedWorldLayout::OverlapsMapX(Containers[Index]->Bounds.GetBox()));
	}
}
