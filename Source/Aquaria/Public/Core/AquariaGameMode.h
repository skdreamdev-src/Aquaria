#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AquariaGameMode.generated.h"

/**
 * Game mode for the aquarium view: the orbit camera pawn (which frames the nearest tank), the
 * player controller with the game's input, and the debug overlay HUD (replaced by the UI panels
 * in M3).
 */
UCLASS()
class AQUARIA_API AAquariaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAquariaGameMode();
};
