#pragma once

#include "CoreMinimal.h"
#include "Scape/AquariaConstruction.h"
#include "AquariaInputSet.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * The game's input actions and their default key mapping, built in code so there are no input
 * assets to keep in sync for the slice. Rebinding and gamepad support come with the settings UI.
 *
 * Mouse: right button + drag orbits, middle button + drag pans, wheel zooms.
 * Keys: WASD pan, Q/E orbit, F feed, P or Space pause, 1-4 simulation speed, Tab panels,
 * H hide UI, F5 save, F9 load (press twice), R reset view, F3 debug overlay, B construction mode,
 * Page Down / Page Up the next / previous aquarium of the room (M23), O the settings (M24),
 * C the next camera view and V the camera's drift (M25), F1 the help (M35). The Help panel's
 * controls (AquariaHelp::GetControls) list them all; a test checks them against this mapping.
 * In construction mode: [ and ] (or , and .) turn, - and = (or the keypad's) size, the arrow
 * keys nudge, M moves the selected item, Delete or Backspace removes it, G toggles snapping,
 * Ctrl+Z undoes, Ctrl+Y redoes, Esc cancels (in the editor's Play mode Esc stops play: use the
 * Cancel button there).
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

	/** Page Down: view the room's next aquarium (M23). */
	UPROPERTY()
	TObjectPtr<UInputAction> NextTank;

	/** Page Up: view the room's previous aquarium. */
	UPROPERTY()
	TObjectPtr<UInputAction> PreviousTank;

	/** O: open or close the settings (M24). */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleSettings;

	/** F1: open or close the help: getting started, the controls and the words the game uses (M35). */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleHelp;

	/** C: the next camera view: front, top, left, right (M25). */
	UPROPERTY()
	TObjectPtr<UInputAction> NextView;

	/** V: start or stop the camera's drift (M25). */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleDrift;

	/**
	 * Enter: give the keyboard to the HUD's buttons (M25). From then on the HUD widget takes Tab,
	 * the arrows, Enter, Space and Esc itself, before they reach these bindings; Esc gives the
	 * keyboard back.
	 */
	UPROPERTY()
	TObjectPtr<UInputAction> FocusHud;

	/** Keys 1-4, one action per entry of AAquariaPlayerController::TimeScalePresets. */
	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> TimeScalePresets;

	/** B: enter or leave construction mode. */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleBuild;

	/** Either Ctrl key held (bool): the chord of undo and redo. */
	UPROPERTY()
	TObjectPtr<UInputAction> CtrlHold;

	/** Construction mode's commands, one action per EAquariaBuildCommand (they act only in construction mode). */
	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> BuildCommands;

	/** Number of simulation speed keys (1..4). */
	static constexpr int32 NumTimeScalePresets = 4;

	static constexpr int32 NumBuildCommands = static_cast<int32>(EAquariaBuildCommand::Count);

	/** The action of a construction command, or null. */
	const UInputAction* GetBuildCommand(EAquariaBuildCommand Command) const
	{
		const int32 Index = static_cast<int32>(Command);
		return BuildCommands.IsValidIndex(Index) ? BuildCommands[Index].Get() : nullptr;
	}

	/** True when every action and the context exist. */
	bool IsComplete() const;

	/** Builds every action and the mapping context as transient objects owned by Outer. */
	static FAquariaInputSet Create(UObject* Outer);
};
