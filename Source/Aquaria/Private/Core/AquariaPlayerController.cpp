#include "Core/AquariaPlayerController.h"

#include "Aquaria.h"
#include "Camera/AquariaCameraPawn.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputActionValue.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaDebugHUD.h"

const double AAquariaPlayerController::TimeScalePresets[FAquariaInputSet::NumTimeScalePresets] = { 60.0, 600.0, 3600.0, 21600.0 };

AAquariaPlayerController::AAquariaPlayerController()
{
	bShowMouseCursor = true;
	// No click or hover events yet: fish selection arrives with the UI panels (M3).
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
}

void AAquariaPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!InputSet.IsComplete())
	{
		InputSet = FAquariaInputSet::Create(this);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	Input->BindAction(InputSet.OrbitDrag, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleOrbitDrag);
	Input->BindAction(InputSet.PanDrag, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandlePanDrag);
	Input->BindAction(InputSet.Zoom, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleZoom);
	Input->BindAction(InputSet.PanKeys, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandlePanKeys);
	Input->BindAction(InputSet.OrbitKeys, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleOrbitKeys);
	Input->BindAction(InputSet.Feed, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleFeed);
	Input->BindAction(InputSet.TogglePause, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleTogglePause);
	Input->BindAction(InputSet.ResetView, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleResetView);
	Input->BindAction(InputSet.ToggleOverlay, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleOverlay);
	for (int32 Index = 0; Index < InputSet.TimeScalePresets.Num(); ++Index)
	{
		Input->BindAction(InputSet.TimeScalePresets[Index], ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleTimeScalePreset, Index);
	}
}

void AAquariaPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	SetInputMode(FInputModeGameAndUI().SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock).SetHideCursorDuringCapture(true));

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer) : nullptr;
	if (InputSubsystem && InputSet.Context)
	{
		InputSubsystem->AddMappingContext(InputSet.Context, 0);
	}
	else
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: Enhanced Input is unavailable; camera and game keys will not work."), *GetName());
	}
}

AAquariaCameraPawn* AAquariaPlayerController::GetCameraPawn() const
{
	return Cast<AAquariaCameraPawn>(GetPawn());
}

AAquariaTankActor* AAquariaPlayerController::GetFocusedTank() const
{
	const AAquariaCameraPawn* CameraPawn = GetCameraPawn();
	return CameraPawn ? CameraPawn->GetFocusedTank() : nullptr;
}

UAquariaSimulationSubsystem* AAquariaPlayerController::GetSimulationSubsystem() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

bool AAquariaPlayerController::FeedFocusedTank()
{
	AAquariaTankActor* Tank = GetFocusedTank();
	return Tank && Tank->Feed();
}

void AAquariaPlayerController::TogglePause()
{
	if (UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem())
	{
		Simulation->SetPaused(!Simulation->IsPaused());
	}
}

bool AAquariaPlayerController::SetTimeScalePreset(int32 Index)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || Index < 0 || Index >= FAquariaInputSet::NumTimeScalePresets)
	{
		return false;
	}
	Simulation->SetTimeScale(TimeScalePresets[Index]);
	return true;
}

void AAquariaPlayerController::ToggleDebugOverlay()
{
	if (AAquariaDebugHUD* DebugHud = Cast<AAquariaDebugHUD>(GetHUD()))
	{
		DebugHud->SetOverlayVisible(!DebugHud->IsOverlayVisible());
	}
}

double AAquariaPlayerController::GetRealDeltaSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Clamp(static_cast<double>(World->GetDeltaSeconds()), 0.0, 0.25) : 0.0;
}

void AAquariaPlayerController::HandleOrbitDrag(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		const FVector2D Delta = Value.Get<FVector2D>();
		const double PitchSign = bInvertOrbitPitch ? -1.0 : 1.0;
		CameraPawn->Orbit(Delta.X * OrbitDegreesPerPixel, PitchSign * Delta.Y * OrbitDegreesPerPixel);
	}
}

void AAquariaPlayerController::HandlePanDrag(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->PanByPixels(Value.Get<FVector2D>(), CameraPawn->GetViewportWidthPixels());
	}
}

void AAquariaPlayerController::HandleZoom(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->Zoom(Value.Get<float>() * ZoomStepsPerNotch);
	}
}

void AAquariaPlayerController::HandlePanKeys(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		const FVector2D Direction = Value.Get<FVector2D>().GetClampedToMaxSize(1.0);
		const double Step = KeyPanViewWidthsPerSec * GetRealDeltaSeconds();
		CameraPawn->PanByViewFraction(Direction.X * Step, Direction.Y * Step);
	}
}

void AAquariaPlayerController::HandleOrbitKeys(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->Orbit(Value.Get<float>() * KeyOrbitDegreesPerSec * GetRealDeltaSeconds(), 0.0);
	}
}

void AAquariaPlayerController::HandleFeed()
{
	if (!FeedFocusedTank())
	{
		UE_LOG(LogAquaria, Log, TEXT("Feed ignored: no running aquarium in view."));
	}
}

void AAquariaPlayerController::HandleTogglePause()
{
	TogglePause();
}

void AAquariaPlayerController::HandleResetView()
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->ResetView();
	}
}

void AAquariaPlayerController::HandleToggleOverlay()
{
	ToggleDebugOverlay();
}

void AAquariaPlayerController::HandleTimeScalePreset(int32 Index)
{
	SetTimeScalePreset(Index);
}
