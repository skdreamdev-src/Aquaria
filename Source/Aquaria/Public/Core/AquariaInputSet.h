#pragma once

#include "CoreMinimal.h"
#include "AquariaInputSet.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * The game's input actions and their default key mapping, built in code so there are no input
 * assets to keep in sync for the slice. Rebinding and gamepad support come with the settings UI.
 *
 * Mouse: right button + drag orbits, middle button + drag pans, wheel zooms.
 * Keys: WASD pan, Q/E orbit, F feed, P or Space pause, 1-4 simulation speed, Tab panels,
 * H hide UI, F5 save, F9 load (press twice), R reset view, F3 debug overlay.
 */
USTRUCT()
struct AQUARIA_API FAquariaInputSet
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UInputMappingContext> Context;

	/** Right mouse button held (bool): enables OrbitDrag. */
	UPROPERTY()
	TObjectPtr<UInputAction> OrbitHold;

	/** Middle mouse button held (bool): enables PanDrag. */
	UPROPERTY()
	TObjectPtr<UInputAction> PanHold;

	/** Mouse movement while OrbitHold is active (Axis2D, pixels; +Y is up). */
	UPROPERTY()
	TObjectPtr<UInputAction> OrbitDrag;

	/** Mouse movement while PanHold is active (Axis2D, pixels; +Y is up). */
	UPROPERTY()
	TObjectPtr<UInputAction> PanDrag;

	/** Mouse wheel (Axis1D, notches; positive zooms in). */
	UPROPERTY()
	TObjectPtr<UInputAction> Zoom;

	/** WASD (Axis2D: D = +X, W = +Y). */
	UPROPERTY()
	TObjectPtr<UInputAction> PanKeys;

	/** Q/E (Axis1D: E = +1). */
	UPROPERTY()
	TObjectPtr<UInputAction> OrbitKeys;

	UPROPERTY()
	TObjectPtr<UInputAction> Feed;

	UPROPERTY()
	TObjectPtr<UInputAction> TogglePause;

	UPROPERTY()
	TObjectPtr<UInputAction> ResetView;

	UPROPERTY()
	TObjectPtr<UInputAction> ToggleOverlay;

	/** Left mouse button press: inspect the fish under the cursor. */
	UPROPERTY()
	TObjectPtr<UInputAction> Select;

	/** Tab: open the next detail panel (water, filtration, fish, none). */
	UPROPERTY()
	TObjectPtr<UInputAction> CyclePanel;

	/** H: hide or show the whole UI (showcase mode). */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleUI;

	/** F5: save the aquarium. */
	UPROPERTY()
	TObjectPtr<UInputAction> QuickSave;

	/** F9: load the last save (a second press confirms). */
	UPROPERTY()
	TObjectPtr<UInputAction> QuickLoad;

	/** Keys 1-4, one action per entry of AAquariaPlayerController::TimeScalePresets. */
	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> TimeScalePresets;

	/** Number of simulation speed keys (1..4). */
	static constexpr int32 NumTimeScalePresets = 4;

	/** True when every action and the context exist. */
	bool IsComplete() const;

	/** Builds every action and the mapping context as transient objects owned by Outer. */
	static FAquariaInputSet Create(UObject* Outer);
};
