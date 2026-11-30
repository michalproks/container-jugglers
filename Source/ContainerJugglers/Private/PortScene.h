#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PortSimulation.h"
#include "PortScene.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

UCLASS()
class APortScene : public AActor
{
	GENERATED_BODY()

public:
	APortScene();

	void InitializeScene();
	void Present(const ContainerJugglers::FPortSnapshot& Snapshot);

private:
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SurfaceMaterial;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Yard;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Carrier;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Spreader;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> LiftGuides;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Trucks;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Containers;
};
