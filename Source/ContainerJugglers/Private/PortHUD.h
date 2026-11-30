#pragma once

#include "GameFramework/HUD.h"
#include "PortHUD.generated.h"

UCLASS()
class APortHUD : public AHUD
{
	GENERATED_BODY()

public:
	void DrawHUD() override;
};
