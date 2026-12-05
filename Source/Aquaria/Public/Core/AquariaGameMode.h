#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AquariaGameMode.generated.h"

/**
 * Game mode for the aquarium view.
 * M0 foundation: engine defaults only. The aquarium camera pawn, player controller and HUD
 * are added with the first vertical slice (M2/M3).
 */
UCLASS()
class AQUARIA_API AAquariaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAquariaGameMode();
};
