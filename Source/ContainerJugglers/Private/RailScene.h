#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RailSimulation.h"
#include "RailScene.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

UCLASS()
class ARailScene : public AActor
{
	GENERATED_BODY()

public:
	ARailScene();

	void InitializeScene();
	void Present(const ContainerJugglers::FRailSnapshot& Snapshot);

private:
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SurfaceMaterial;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Yard;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Locomotive;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Wagons;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Gantry;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Trolley;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Spreader;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Hoist;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Cargo;
};
