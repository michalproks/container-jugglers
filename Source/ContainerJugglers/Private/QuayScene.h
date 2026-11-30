#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "QuaySimulation.h"
#include "QuayScene.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

UCLASS()
class AQuayScene : public AActor
{
	GENERATED_BODY()

public:
	AQuayScene();

	void InitializeScene();
	void Present(const ContainerJugglers::FQuaySnapshot& Snapshot);

private:
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SurfaceMaterial;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Surface;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Ship;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Crane;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Trucks;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Stacker;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CraneSpreader;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CraneTrolley;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CraneCables;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> StackerBoom;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> StackerSpreader;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Cargo;
};
