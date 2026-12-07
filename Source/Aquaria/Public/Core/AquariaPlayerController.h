#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Core/AquariaInputSet.h"
#include "AquariaPlayerController.generated.h"

class AAquariaCameraPawn;
class AAquariaTankActor;
class UAquariaConstructionComponent;
class UAquariaSettingsSubsystem;
class UAquariaSimulationSubsystem;
struct FAquariaSettings;
struct FInputActionValue;

/**
 * Turns player input into camera moves and game commands: feeding the focused tank, pausing,
 * the simulation speed, inspecting fish, the UI panels and construction mode (B, which turns left
 * clicks from picking fish to placing and selecting aquascape items). The mouse cursor stays visible; drags
 * capture it while a button is held. Key bindings are listed on FAquariaInputSet.
 */
UCLASS(Config = Game)
class AQUARIA_API AAquariaPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AAquariaPlayerController();

	/** Degrees of orbit per pixel of mouse drag. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.01", ClampMax = "2"))
	double OrbitDegreesPerPixel = 0.2;

	/**
	 * Inverts the vertical direction of mouse orbiting. Set from the player's "Invert up and down"
	 * setting (M24), so it is not read from the ini.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	bool bInvertOrbitPitch = false;

	/** Orbit speed of the Q/E keys, degrees per second. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "5", ClampMax = "360"))
	double KeyOrbitDegreesPerSec = 60.0;

	/** Pan speed of the WASD keys, in visible widths per second. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.05", ClampMax = "5"))
	double KeyPanViewWidthsPerSec = 0.5;

	/** Zoom steps per mouse-wheel notch. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.1", ClampMax = "5"))
	double ZoomStepsPerNotch = 1.0;

	/**
	 * Applies the player's camera settings (M24): the camera speed scales orbiting (mouse and
	 * Q/E), key panning and zooming (a middle-button drag still follows the mouse), the vertical
	 * orbit follows "Invert up and down", and reduced motion makes the camera jump instead of
	 * glide. Called at BeginPlay and whenever the settings change.
	 */
	void ApplySettings(const FAquariaSettings& Settings);

	/** The player's camera speed, 1 = the speeds above. */
	double GetCameraSpeedScale() const { return CameraSpeedScale; }
	bool IsReducedMotion() const { return bReducedMotion; }

	/** Opens or closes the Settings panel (O, M24). */
	void ToggleSettings();

	/** Opens or closes the Help panel (F1, M35). */
	void ToggleHelp();

	/** Turns the camera to its next view (C, M25) and says which. Returns false without a camera. */
	bool CycleCameraView();

	/** Starts or stops the camera's drift (V, M25) and says so. Returns false without a camera. */
	bool ToggleCameraDrift();

	/** Gives the keyboard to the HUD's buttons (Enter, M25). Returns false when there is no HUD or its UI is hidden (which it says). */
	bool FocusHudButtons();

	/** Simulation speeds for keys 1-4, game seconds per real second. */
	static const double TimeScalePresets[FAquariaInputSet::NumTimeScalePresets];

	AAquariaCameraPawn* GetCameraPawn() const;

	/** The tank the camera looks at, or null. */
	AAquariaTankActor* GetFocusedTank() const;

	/**
	 * Turns the camera to Tank (M23: the room's aquariums), leaving construction mode first if it
	 * runs in another tank, and refreshes the UI, which shows the tank in view. Returns false if
	 * there is no camera or Tank is not valid.
	 */
	bool FocusTank(AAquariaTankActor* Tank);

	/**
	 * Views the room's next aquarium (Direction > 0, Page Down) or its previous one (Page Up), in
	 * the room's order (its own, then the bought ones by place), wrapping around. Returns false if
	 * the room has fewer than two.
	 */
	bool CycleTank(int32 Direction);

	/** Feeds the focused tank one portion. Returns false if there is no running tank. */
	bool FeedFocusedTank();

	/** Pauses or resumes the simulation (the camera and fish keep moving). */
	void TogglePause();

	/** Sets the simulation speed to TimeScalePresets[Index]. Returns false for an invalid index. */
	bool SetTimeScalePreset(int32 Index);

	/** Shows or hides the debug overlay. */
	void ToggleDebugOverlay();

	/** How far a click reaches into the scene to find a fish, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI", meta = (ClampMin = "100"))
	double MaxPickDistanceCm = 5000.0;

	/** Inspects the fish under the mouse cursor in the fish panel. Returns false if there is none. */
	bool SelectFishUnderCursor();

	/** Inspects the first fish of the focused tank along a world-space ray. Returns false if there is none. */
	bool SelectFishAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection);

	/** Opens the next detail panel (water, filtration, fish, none). */
	void CyclePanel();

	/** Hides or shows the whole UI. */
	void ToggleUI();

	/** Construction mode for the tank in view. */
	UAquariaConstructionComponent* GetConstruction() const { return Construction; }

	/**
	 * Enters construction mode in the focused tank (showing the UI if it was hidden and closing an
	 * open detail panel, so the construction panels show), or leaves it. Returns true if
	 * construction mode is on afterwards.
	 */
	bool ToggleConstruction();

	/** Clicks into the scene at the mouse cursor: construction mode's click, or picking a fish. */
	bool ClickAtCursor();

	/** Saves the aquarium (F5). Returns false if nothing was saved. */
	bool QuickSave();

	/** The load key (F9): the first press asks, a second press loads. Returns true if this press loaded. */
	bool QuickLoad();

	const FAquariaInputSet& GetInputSet() const { return InputSet; }

protected:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** Every pawn change, on server and client alike: the new camera takes the reduced motion setting. */
	virtual void SetPawn(APawn* InPawn) override;

private:
	UAquariaSimulationSubsystem* GetSimulationSubsystem() const;
	/** A load can take the tank in view away (M23): the camera then turns to the room's own. */
	void HandleRoomChanged();
	void HandleNextTank();
	void HandlePreviousTank();

	void HandleOrbitDrag(const FInputActionValue& Value);
	void HandlePanDrag(const FInputActionValue& Value);
	void HandleZoom(const FInputActionValue& Value);
	void HandlePanKeys(const FInputActionValue& Value);
	void HandleOrbitKeys(const FInputActionValue& Value);
	void HandleFeed();
	void HandleTogglePause();
	void HandleResetView();
	void HandleToggleOverlay();
	void HandleSelect();
	void HandleCyclePanel();
	void HandleToggleUI();
	void HandleQuickSave();
	void HandleQuickLoad();
	void HandleTimeScalePreset(int32 Index);
	void HandleToggleBuild();
	void HandleBuildCommand(int32 Index);
	void HandleToggleSettings();
	void HandleToggleHelp();
	void HandleNextView();
	void HandleToggleDrift();
	void HandleFocusHud();
	/** The camera's view or drift changed (also when a camera command stopped the drift): the HUD shows both. */
	void HandleCameraModeChanged();

	/** Real seconds since the last frame, for key-held camera moves (independent of simulation speed). */
	double GetRealDeltaSeconds() const;

	UPROPERTY(Transient)
	FAquariaInputSet InputSet;

	UPROPERTY(VisibleAnywhere, Category = "Construction")
	TObjectPtr<UAquariaConstructionComponent> Construction;

	FDelegateHandle RoomChangedHandle;

	double CameraSpeedScale = 1.0;
	bool bReducedMotion = false;
	TWeakObjectPtr<UAquariaSettingsSubsystem> BoundSettings;
	FDelegateHandle SettingsChangedHandle;
	TWeakObjectPtr<AAquariaCameraPawn> BoundCameraPawn;
	FDelegateHandle CameraModeHandle;
};
