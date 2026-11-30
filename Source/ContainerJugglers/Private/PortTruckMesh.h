#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;
class UProceduralMeshComponent;
class USceneComponent;

namespace ContainerJugglers
{
	UProceduralMeshComponent* MakePortTruckMesh(AActor& Owner, USceneComponent& Parent, FName Name,
		int32 Index, UMaterialInterface* Material);
}
