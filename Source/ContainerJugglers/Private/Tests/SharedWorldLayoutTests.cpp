#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "PortGameMode.h"
#include "PortScene.h"
#include "ProceduralMeshComponent.h"
#include "QuayScene.h"
#include "RailScene.h"
#include "SharedWorldLayout.h"

namespace
{
	UProceduralMeshComponent* FindMesh(const AActor& Actor, FName Name)
	{
		TInlineComponentArray<UProceduralMeshComponent*> Meshes;
		Actor.GetComponents(Meshes);
		for (UProceduralMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetFName() == Name)
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	int32 CountTerrain(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			Count += FindMesh(**It, TEXT("SharedTerrain")) != nullptr ? 1 : 0;
		}
		return Count;
	}

	FBox MeshBounds(UProceduralMeshComponent& Mesh)
	{
		const FProcMeshSection* Section = Mesh.GetProcMeshSection(0);
		return Section ? Section->SectionLocalBox.TransformBy(Mesh.GetComponentTransform()) : FBox(ForceInit);
	}

	const FProcMeshVertex* FindVertex(UProceduralMeshComponent& Mesh, const FVector& Position)
	{
		const FProcMeshSection* Section = Mesh.GetProcMeshSection(0);
		if (Section)
		{
			for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
			{
				if (Mesh.GetComponentTransform().TransformPosition(Vertex.Position).Equals(Position, 0.1f))
				{
					return &Vertex;
				}
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedWorldLayoutTest, "ContainerJugglers.World.SharedLayoutAndReset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FSharedWorldLayoutTest::RunTest(const FString& Parameters)
{
	using namespace ContainerJugglers::SharedWorldLayout;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient game world"), World))
	{
		return false;
	}
	APortGameMode* GameMode = World->SpawnActor<APortGameMode>();
	if (!TestNotNull(TEXT("Game mode"), GameMode))
	{
		World->DestroyWorld(false);
		return false;
	}
	GameMode->DispatchBeginPlay();

	APortScene* Truck = nullptr;
	AQuayScene* Quay = nullptr;
	ARailScene* Rail = nullptr;
	int32 TruckCount = 0;
	int32 QuayCount = 0;
	int32 RailCount = 0;
	for (TActorIterator<APortScene> It(World); It; ++It) { Truck = *It; ++TruckCount; }
	for (TActorIterator<AQuayScene> It(World); It; ++It) { Quay = *It; ++QuayCount; }
	for (TActorIterator<ARailScene> It(World); It; ++It) { Rail = *It; ++RailCount; }
	TestEqual(TEXT("One truck scene"), TruckCount, 1);
	TestEqual(TEXT("One quay scene"), QuayCount, 1);
	TestEqual(TEXT("One rail scene"), RailCount, 1);
	TestEqual(TEXT("One shared terrain"), CountTerrain(*World), 1);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UProceduralMeshComponent* Terrain = FindMesh(**It, TEXT("SharedTerrain")))
		{
			const FProcMeshVertex* Water = FindVertex(*Terrain, FVector(MinX, MinY, 9.f));
			const FProcMeshVertex* Land = FindVertex(*Terrain, FVector(MinX, WaterEdgeY, -2.f));
			TestTrue(TEXT("Water spans to shoreline and map edges"),
				Water && FindVertex(*Terrain, FVector(MaxX, MinY, 9.f))
				&& FindVertex(*Terrain, FVector(MinX, WaterEdgeY, 9.f))
				&& FindVertex(*Terrain, FVector(MaxX, WaterEdgeY, 9.f)));
			TestTrue(TEXT("Land spans from shoreline to southern edge"),
				Land && FindVertex(*Terrain, FVector(MaxX, WaterEdgeY, -2.f))
				&& FindVertex(*Terrain, FVector(MinX, MaxY, -2.f))
				&& FindVertex(*Terrain, FVector(MaxX, MaxY, -2.f)));
			if (Water && Land)
			{
				TestTrue(TEXT("Water and land have distinct vertex colors"), Water->Color != Land->Color);
			}
		}
	}

	if (Truck && Quay && Rail)
	{
		TestTrue(TEXT("Truck scene placement"), Truck->GetActorLocation().Equals(TruckOffset(), 0.1f));
		TestTrue(TEXT("Quay scene placement"), Quay->GetActorLocation().Equals(QuayOffset(), 0.1f));
		TestTrue(TEXT("Rail scene placement"), Rail->GetActorLocation().Equals(RailOffset(), 0.1f));

		UProceduralMeshComponent* TruckYard = FindMesh(*Truck, TEXT("Yard"));
		UProceduralMeshComponent* QuaySurface = FindMesh(*Quay, TEXT("QuaySurface"));
		UProceduralMeshComponent* RailYard = FindMesh(*Rail, TEXT("RailYard"));
		UProceduralMeshComponent* Carrier = FindMesh(*Truck, TEXT("Carrier"));
		UProceduralMeshComponent* Ship = FindMesh(*Quay, TEXT("Ship"));
		UProceduralMeshComponent* Locomotive = FindMesh(*Rail, TEXT("Locomotive"));
		if (TestNotNull(TEXT("Carrier initialized"), Carrier)
			& TestNotNull(TEXT("Ship initialized"), Ship)
			& TestNotNull(TEXT("Locomotive initialized"), Locomotive))
		{
			TestTrue(TEXT("Carrier snapshot presented at truck offset"),
				Carrier->GetComponentLocation().Equals(GameMode->GetSnapshot().Carrier.Position + TruckOffset(), 0.1f));
			TestTrue(TEXT("Ship snapshot presented at quay offset"),
				Ship->GetComponentLocation().Equals(GameMode->GetQuaySnapshot().Ship.Position + QuayOffset(), 0.1f));
			TestTrue(TEXT("Locomotive snapshot presented at rail offset"),
				Locomotive->GetComponentLocation().Equals(GameMode->GetRailSnapshot().Locomotive.Position + RailOffset(), 0.1f));
			TestFalse(TEXT("Locomotive is hidden before entering the map"), Locomotive->IsVisible());
		}
		UProceduralMeshComponent* FirstTruck = FindMesh(*Truck, TEXT("Truck1"));
		if (TestNotNull(TEXT("First truck initialized"), FirstTruck))
		{
			TestFalse(TEXT("Truck is hidden before entering the map"), FirstTruck->IsVisible());
			ContainerJugglers::FPortSimulation TruckSimulation;
			TruckSimulation.Advance(10.f);
			Truck->Present(TruckSimulation.GetSnapshot());
			TestTrue(TEXT("Truck becomes visible after entering the map"), FirstTruck->IsVisible());
			if (Locomotive)
			{
				ContainerJugglers::FRailSimulation RailSimulation;
				RailSimulation.Advance(10.f);
				Rail->Present(RailSimulation.GetSnapshot());
				TestTrue(TEXT("Locomotive becomes visible after entering the map"), Locomotive->IsVisible());
			}
		}
		if (TestNotNull(TEXT("Truck yard initialized"), TruckYard)
			& TestNotNull(TEXT("Quay surface initialized"), QuaySurface)
			& TestNotNull(TEXT("Rail yard initialized"), RailYard))
		{
			const FBox TruckBounds = MeshBounds(*TruckYard);
			const FBox QuayBounds = MeshBounds(*QuaySurface);
			const FBox RailBounds = MeshBounds(*RailYard);
			if (TestTrue(TEXT("All district meshes have geometry"),
				TruckBounds.IsValid && QuayBounds.IsValid && RailBounds.IsValid))
			{
				TestTrue(TEXT("Road reaches both map edges"),
					FindVertex(*TruckYard, FVector(TruckLocalMinX, ContainerJugglers::RoadY - ContainerJugglers::RoadHalfWidth, 0.f) + TruckOffset())
					&& FindVertex(*TruckYard, FVector(TruckLocalMaxX, ContainerJugglers::RoadY + ContainerJugglers::RoadHalfWidth, 0.f) + TruckOffset()));
				constexpr float RailGaugeHalf = 72.f;
				TestTrue(TEXT("Rails reach both map edges"),
					FindVertex(*RailYard, FVector(RailLocalMinX, ContainerJugglers::RailLayout::TrackY
						+ RailGaugeHalf - 5.f, 8.f) + RailOffset())
					&& FindVertex(*RailYard, FVector(RailLocalMaxX, ContainerJugglers::RailLayout::TrackY
						+ RailGaugeHalf + 5.f, 8.f) + RailOffset()));
				const auto WithinMap = [](const FBox& Bounds)
				{
					return Bounds.Min.X >= MinX - 1.f && Bounds.Max.X <= MaxX + 1.f
						&& Bounds.Min.Y >= MinY - 1.f && Bounds.Max.Y <= MaxY + 1.f;
				};
				TestTrue(TEXT("Truck footprint stays in map"), WithinMap(TruckBounds));
				TestTrue(TEXT("Quay footprint stays in map"), WithinMap(QuayBounds));
				TestTrue(TEXT("Rail footprint stays in map"), WithinMap(RailBounds));
				TestTrue(TEXT("Quay is north of reserved north district"),
					QuayBounds.Max.Y <= -1.5f * DistrictDepth + 1.f);
				TestTrue(TEXT("Truck yard stays in central district"),
					TruckBounds.Min.Y >= -0.5f * DistrictDepth - 1.f
					&& TruckBounds.Max.Y <= 0.5f * DistrictDepth + 1.f);
				TestTrue(TEXT("Rail is south of reserved south district"),
					RailBounds.Min.Y >= 1.5f * DistrictDepth - 1.f);
			}
		}

		const int32 TruckComponents = Truck->GetComponents().Num();
		const int32 QuayComponents = Quay->GetComponents().Num();
		const int32 RailComponents = Rail->GetComponents().Num();
		GameMode->SetSimulationSpeed(2);
		GameMode->ToggleSimulationPaused();
		GameMode->RestartSimulation();
		GameMode->RestartSimulation();
		TestEqual(TEXT("Restart restores speed"), GameMode->GetSimulationSpeed(), 1);
		TestFalse(TEXT("Restart resumes playback"), GameMode->IsSimulationPaused());
		TestEqual(TEXT("Restart does not duplicate terrain"), CountTerrain(*World), 1);
		TestEqual(TEXT("Restart does not add truck components"), Truck->GetComponents().Num(), TruckComponents);
		TestEqual(TEXT("Restart does not add quay components"), Quay->GetComponents().Num(), QuayComponents);
		TestEqual(TEXT("Restart does not add rail components"), Rail->GetComponents().Num(), RailComponents);
	}

	World->DestroyWorld(false);
	return true;
}

#endif
