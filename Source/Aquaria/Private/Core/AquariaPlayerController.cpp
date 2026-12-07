#include "Core/AquariaPlayerController.h"

#include "Aquaria.h"
#include "Camera/AquariaCameraPawn.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputActionValue.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Scape/AquariaConstructionComponent.h"
#include "Settings/AquariaSettingsSubsystem.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "UI/AquariaHUD.h"

const double AAquariaPlayerController::TimeScalePresets[FAquariaInputSet::NumTimeScalePresets] = { 60.0, 600.0, 3600.0, 21600.0 };

AAquariaPlayerController::AAquariaPlayerController()
{
	bShowMouseCursor = true;
	// Fish are picked by a ray against the swimming simulation (SelectFishUnderCursor), not by
	// engine click events, so those stay off.
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;

	Construction = CreateDefaultSubobject<UAquariaConstructionComponent>(TEXT("Construction"));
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
	Input->BindAction(InputSet.Select, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleSelect);
	Input->BindAction(InputSet.CyclePanel, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleCyclePanel);
	Input->BindAction(InputSet.ToggleUI, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleUI);
	Input->BindAction(InputSet.QuickSave, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleQuickSave);
	Input->BindAction(InputSet.QuickLoad, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleQuickLoad);
	Input->BindAction(InputSet.NextTank, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleNextTank);
	Input->BindAction(InputSet.PreviousTank, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandlePreviousTank);
	Input->BindAction(InputSet.ToggleSettings, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleSettings);
	Input->BindAction(InputSet.ToggleHelp, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleHelp);
	Input->BindAction(InputSet.NextView, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleNextView);
	Input->BindAction(InputSet.ToggleDrift, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleDrift);
	Input->BindAction(InputSet.FocusHud, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleFocusHud);
	for (int32 Index = 0; Index < InputSet.TimeScalePresets.Num(); ++Index)
	{
		Input->BindAction(InputSet.TimeScalePresets[Index], ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleTimeScalePreset, Index);
	}
	Input->BindAction(InputSet.ToggleBuild, ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleToggleBuild);
	for (int32 Index = 0; Index < InputSet.BuildCommands.Num(); ++Index)
	{
		Input->BindAction(InputSet.BuildCommands[Index], ETriggerEvent::Triggered, this, &AAquariaPlayerController::HandleBuildCommand, Index);
	}
}

void AAquariaPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// Bound for every controller (in UE 5.8 one without a local player is not "local"): a load that
	// takes the tank in view away turns the camera to the room's own.
	if (UAquariaRoomSubsystem* Room = GetWorld()->GetSubsystem<UAquariaRoomSubsystem>())
	{
		RoomChangedHandle = Room->OnRoomChanged.AddUObject(this, &AAquariaPlayerController::HandleRoomChanged);
	}
	// The player's settings outlive the world (they belong to the game instance); the camera follows them.
	if (UAquariaSettingsSubsystem* Settings = UAquariaSettingsSubsystem::Find(this))
	{
		BoundSettings = Settings;
		SettingsChangedHandle = Settings->OnSettingsChanged.AddUObject(this, &AAquariaPlayerController::ApplySettings);
		ApplySettings(Settings->GetSettings());
	}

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

void AAquariaPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr)
	{
		Room->OnRoomChanged.Remove(RoomChangedHandle);
	}
	RoomChangedHandle.Reset();
	if (UAquariaSettingsSubsystem* Settings = BoundSettings.Get())
	{
		Settings->OnSettingsChanged.Remove(SettingsChangedHandle);
	}
	BoundSettings.Reset();
	SettingsChangedHandle.Reset();
	if (AAquariaCameraPawn* CameraPawn = BoundCameraPawn.Get())
	{
		CameraPawn->OnCameraModeChanged.Remove(CameraModeHandle);
	}
	BoundCameraPawn.Reset();
	CameraModeHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void AAquariaPlayerController::SetPawn(APawn* InPawn)
{
	Super::SetPawn(InPawn);
	AAquariaCameraPawn* CameraPawn = GetCameraPawn();
	if (BoundCameraPawn.Get() != CameraPawn)
	{
		if (AAquariaCameraPawn* Previous = BoundCameraPawn.Get())
		{
			Previous->OnCameraModeChanged.Remove(CameraModeHandle);
		}
		CameraModeHandle.Reset();
		BoundCameraPawn = CameraPawn;
		if (CameraPawn)
		{
			CameraModeHandle = CameraPawn->OnCameraModeChanged.AddUObject(this, &AAquariaPlayerController::HandleCameraModeChanged);
		}
	}
	if (CameraPawn)
	{
		CameraPawn->SetReducedMotion(bReducedMotion);
	}
}

void AAquariaPlayerController::ApplySettings(const FAquariaSettings& Settings)
{
	CameraSpeedScale = Settings.CameraSpeed;
	bInvertOrbitPitch = Settings.bInvertCameraY;
	bReducedMotion = Settings.bReducedMotion;
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->SetReducedMotion(bReducedMotion);
	}
}

void AAquariaPlayerController::ToggleSettings()
{
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->ToggleSettingsPanel();
	}
}

void AAquariaPlayerController::ToggleHelp()
{
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->ToggleHelpPanel();
	}
}

bool AAquariaPlayerController::CycleCameraView()
{
	AAquariaCameraPawn* CameraPawn = GetCameraPawn();
	if (!CameraPawn)
	{
		return false;
	}
	const EAquariaCameraView View = CameraPawn->CycleView();
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->ShowCameraView(View);
	}
	return true;
}

bool AAquariaPlayerController::ToggleCameraDrift()
{
	AAquariaCameraPawn* CameraPawn = GetCameraPawn();
	if (!CameraPawn)
	{
		return false;
	}
	CameraPawn->SetDrifting(!CameraPawn->IsDrifting());
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->ShowCameraDrift(CameraPawn->IsDrifting());
	}
	return true;
}

bool AAquariaPlayerController::FocusHudButtons()
{
	AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD());
	return Hud && Hud->BeginKeyboardNavigation();
}

void AAquariaPlayerController::HandleCameraModeChanged()
{
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->NotifyCameraChanged();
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

bool AAquariaPlayerController::FocusTank(AAquariaTankActor* Tank)
{
	AAquariaCameraPawn* CameraPawn = GetCameraPawn();
	if (!CameraPawn || !IsValid(Tank))
	{
		return false;
	}
	if (CameraPawn->GetFocusedTank() == Tank)
	{
		return true;
	}
	// Construction mode works in one tank: leave it before the view moves to another.
	if (Construction && Construction->IsActive() && Construction->GetTank() != Tank)
	{
		Construction->End();
	}
	CameraPawn->FocusOnTank(Tank);
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->RefreshNow();
	}
	return true;
}

bool AAquariaPlayerController::CycleTank(int32 Direction)
{
	const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
	const TArray<AAquariaTankActor*> Tanks = Room ? Room->GetTanks() : TArray<AAquariaTankActor*>();
	if (Tanks.Num() < 2)
	{
		return false;
	}
	const int32 Current = Tanks.IndexOfByKey(GetFocusedTank());
	const int32 Next = Current == INDEX_NONE ? 0 : (Current + (Direction >= 0 ? 1 : Tanks.Num() - 1)) % Tanks.Num();
	return FocusTank(Tanks[Next]);
}

void AAquariaPlayerController::HandleRoomChanged()
{
	if (GetFocusedTank())
	{
		return;
	}
	if (const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr)
	{
		FocusTank(Room->GetRoomTank());
	}
}

void AAquariaPlayerController::HandleNextTank()
{
	CycleTank(1);
}

void AAquariaPlayerController::HandlePreviousTank()
{
	CycleTank(-1);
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

bool AAquariaPlayerController::SelectFishUnderCursor()
{
	FVector Origin;
	FVector Direction;
	return DeprojectMousePositionToWorld(Origin, Direction) && SelectFishAlongRay(Origin, Direction);
}

bool AAquariaPlayerController::SelectFishAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection)
{
	const AAquariaTankActor* Tank = GetFocusedTank();
	const UAquariaFishSchoolComponent* School = Tank ? Tank->GetFishSchool() : nullptr;
	AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD());
	if (!School || !Hud)
	{
		return false;
	}
	const FGuid FishId = School->FindFishAlongWorldRay(WorldOrigin, WorldDirection, MaxPickDistanceCm);
	if (!FishId.IsValid())
	{
		return false;
	}
	Hud->SelectFish(FishId);
	return true;
}

void AAquariaPlayerController::CyclePanel()
{
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->CyclePanel();
	}
}

void AAquariaPlayerController::ToggleUI()
{
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD()))
	{
		Hud->ToggleUIHidden();
	}
}

bool AAquariaPlayerController::ToggleConstruction()
{
	if (!Construction)
	{
		return false;
	}
	if (Construction->IsActive())
	{
		Construction->End();
		return false;
	}
	AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD());
	if (Hud && Hud->IsUIHidden())
	{
		Hud->SetUIHidden(false);
	}
	if (!Construction->Begin(GetFocusedTank()))
	{
		return false;
	}
	// The right side now shows the item in hand or selected, in place of a detail panel.
	if (Hud && Hud->GetPanel() != EAquariaHudPanel::None)
	{
		Hud->OpenPanel(EAquariaHudPanel::None);
	}
	return true;
}

bool AAquariaPlayerController::ClickAtCursor()
{
	if (Construction && Construction->IsActive())
	{
		FVector Origin;
		FVector Direction;
		return DeprojectMousePositionToWorld(Origin, Direction) && Construction->ClickAlongRay(Origin, Direction);
	}
	return SelectFishUnderCursor();
}

bool AAquariaPlayerController::QuickSave()
{
	AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD());
	return Hud && Hud->SaveGame();
}

bool AAquariaPlayerController::QuickLoad()
{
	AAquariaHUD* Hud = Cast<AAquariaHUD>(GetHUD());
	return Hud && Hud->RequestLoadByKey();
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
		const double DegreesPerPixel = OrbitDegreesPerPixel * CameraSpeedScale;
		CameraPawn->Orbit(Delta.X * DegreesPerPixel, PitchSign * Delta.Y * DegreesPerPixel);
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
		CameraPawn->Zoom(Value.Get<float>() * ZoomStepsPerNotch * CameraSpeedScale);
	}
}

void AAquariaPlayerController::HandlePanKeys(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		const FVector2D Direction = Value.Get<FVector2D>().GetClampedToMaxSize(1.0);
		const double Step = KeyPanViewWidthsPerSec * CameraSpeedScale * GetRealDeltaSeconds();
		CameraPawn->PanByViewFraction(Direction.X * Step, Direction.Y * Step);
	}
}

void AAquariaPlayerController::HandleOrbitKeys(const FInputActionValue& Value)
{
	if (AAquariaCameraPawn* CameraPawn = GetCameraPawn())
	{
		CameraPawn->Orbit(Value.Get<float>() * KeyOrbitDegreesPerSec * CameraSpeedScale * GetRealDeltaSeconds(), 0.0);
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

void AAquariaPlayerController::HandleSelect()
{
	ClickAtCursor();
}

void AAquariaPlayerController::HandleCyclePanel()
{
	CyclePanel();
}

void AAquariaPlayerController::HandleToggleUI()
{
	ToggleUI();
}

void AAquariaPlayerController::HandleQuickSave()
{
	QuickSave();
}

void AAquariaPlayerController::HandleQuickLoad()
{
	QuickLoad();
}

void AAquariaPlayerController::HandleTimeScalePreset(int32 Index)
{
	SetTimeScalePreset(Index);
}

void AAquariaPlayerController::HandleToggleBuild()
{
	ToggleConstruction();
}

void AAquariaPlayerController::HandleToggleSettings()
{
	ToggleSettings();
}

void AAquariaPlayerController::HandleToggleHelp()
{
	ToggleHelp();
}

void AAquariaPlayerController::HandleNextView()
{
	CycleCameraView();
}

void AAquariaPlayerController::HandleToggleDrift()
{
	ToggleCameraDrift();
}

void AAquariaPlayerController::HandleFocusHud()
{
	FocusHudButtons();
}

void AAquariaPlayerController::HandleBuildCommand(int32 Index)
{
	if (Construction && Construction->IsActive() && Index >= 0 && Index < FAquariaInputSet::NumBuildCommands)
	{
		Construction->Execute(static_cast<EAquariaBuildCommand>(Index));
	}
}
