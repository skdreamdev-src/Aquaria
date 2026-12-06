#include "Core/AquariaGameMode.h"

#include "Camera/AquariaCameraPawn.h"
#include "Core/AquariaPlayerController.h"
#include "UI/AquariaDebugHUD.h"

AAquariaGameMode::AAquariaGameMode()
{
	DefaultPawnClass = AAquariaCameraPawn::StaticClass();
	PlayerControllerClass = AAquariaPlayerController::StaticClass();
	HUDClass = AAquariaDebugHUD::StaticClass();
}
