#include "Core/AquariaGameMode.h"

#include "Camera/AquariaCameraPawn.h"
#include "Core/AquariaPlayerController.h"
#include "UI/AquariaHUD.h"

AAquariaGameMode::AAquariaGameMode()
{
	DefaultPawnClass = AAquariaCameraPawn::StaticClass();
	PlayerControllerClass = AAquariaPlayerController::StaticClass();
	HUDClass = AAquariaHUD::StaticClass();
}
