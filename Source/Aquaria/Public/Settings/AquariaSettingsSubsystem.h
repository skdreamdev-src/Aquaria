#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Settings/AquariaDisplay.h"
#include "Settings/AquariaGraphics.h"
#include "Settings/AquariaSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AquariaSettingsSubsystem.generated.h"

/** Broadcast when the player's settings change, with the new settings. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnSettingsChanged, const FAquariaSettings&);

/** Broadcast when a display change went back by itself, not kept in time (M31), with the display it went back to. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnDisplayReverted, const FAquariaDisplayPlan&);

/**
 * Tests (M31): the display applied through Apply in place of the engine, on Screen, at the real
 * time Now gives. With these set, the display settings apply even while tests run.
 */
struct FAquariaDisplayTestHooks
{
	TFunction<void(const FAquariaDisplayPlan&, AquariaDisplay::EApply)> Apply;
	TFunction<double()> Now;
	FAquariaScreen Screen;
};

/**
 * The player's settings (M24), for the game instance: read from the settings file when the game
 * starts, written to it whenever they change. The file is <Saved>/Settings/settings.json, apart
 * from the saved games: settings belong to the player on this computer, and a load never changes
 * them. A missing file means the defaults; an unreadable one is logged and left alone until the
 * player changes a setting.
 *
 * A change is written to settings.json.tmp beside the file, then moved over it. Unreal's move
 * deletes the old file first, so if the move fails after that, the .tmp is kept and read at the
 * next start in its place.
 *
 * While automation tests run, the player's file is neither read nor written, even by a game
 * instance that started before them: the settings stay in memory unless a test points the
 * subsystem at its own directory (SetDirectoryOverride).
 *
 * The display (M31): the window mode and resolution are applied once the game's window exists
 * (the engine opens it from its own user settings, which are kept in step), then whenever the
 * player changes them. A change waits to be kept (KeepDisplay) and goes back by itself after
 * AquariaDisplay::ConfirmSeconds of real time; until it is kept, the file and the engine's user
 * settings hold the display kept before, so a game closed meanwhile starts with that one. When the
 * command line sets the window (-windowed, -ResX...), it is left so at start. The engine's Alt+Enter
 * and F11 switch the window mode too: the settings follow, kept at once (Fullscreen at the screen's
 * own resolution).
 */
UCLASS()
class AQUARIA_API UAquariaSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** The settings subsystem of WorldContext's game instance, or null (no game instance). */
	static UAquariaSettingsSubsystem* Find(const UObject* WorldContext);

	const FAquariaSettings& GetSettings() const { return Settings; }

	/**
	 * Takes New, brought within its ranges (AquariaSettings::Sanitize), writes it to the file and
	 * broadcasts OnSettingsChanged. Returns false, changing nothing, when it equals the settings.
	 */
	bool SetSettings(const FAquariaSettings& New);

	/** Moves one setting a step (AquariaSettings::Step, on GetScreen) and applies it as SetSettings does. */
	bool StepSetting(EAquariaSetting Setting, int32 Direction);

	/** Back to the default settings. Returns false when they already are. */
	bool ResetToDefaults();

	/** The settings file's path. */
	FString GetFilePath() const;

	/** Whether the settings are read from and written to a file (false while tests run, unless overridden). */
	bool UsesFile() const;

	/** What the last read of the file said: values brought into range, or why it could not be used. Cleared once a change is written. */
	const TArray<FString>& GetLoadNotes() const { return LoadNotes; }

	/** Whether the last write failed: the settings then apply for this session only. */
	bool DidLastWriteFail() const { return bLastWriteFailed; }

	/**
	 * Uses Directory for the settings file (tests) and reads it there: the defaults if it holds
	 * none. Broadcasts OnSettingsChanged when that changes the settings. Empty goes back to the
	 * player's directory (read only outside automation tests).
	 */
	void SetDirectoryOverride(const FString& Directory);

	FAquariaOnSettingsChanged OnSettingsChanged;

	/**
	 * Whether the graphics settings are applied to the renderer (M28): in a game, not in the editor
	 * (whose viewports they would change), a commandlet, while automation tests run or in a capture
	 * run (which sets its own, level by level).
	 */
	static bool AppliesGraphics();

	/** Whether the display settings reach the window: where the graphics settings do, or in a test with display hooks. */
	bool AppliesDisplay() const;

	/** The screen the resolution is chosen from: this computer's, read when the game's window opens (the default screen before, and in the editor). */
	const FAquariaScreen& GetScreen() const;

	/** Whether a display change waits to be kept (M31). */
	bool IsDisplayPending() const { return DisplayConfirm.IsPending(); }

	/** Whole seconds until a waiting display change goes back; 0 when none waits. */
	int32 GetDisplaySecondsLeft() const;

	/** The display a waiting change goes back to (the one last kept), as it applies on GetScreen. */
	FAquariaDisplayPlan GetKeptDisplay() const;

	/** Keeps a waiting display change: written to the file and to the engine's settings. False when none waits. */
	bool KeepDisplay();

	/** Goes back to the display last kept at once. False when no change waits. */
	bool RevertDisplay();

	/** Goes back if a waiting display change's time is up (the subsystem's ticker calls it; tests may too). Returns whether it went back. */
	bool CheckDisplayConfirm();

	FAquariaOnDisplayReverted OnDisplayReverted;

	/** Tests: display hooks (FAquariaDisplayTestHooks), or none to go back to the engine. Ends any waiting change without applying it. */
	void SetDisplayTestHooks(const TOptional<FAquariaDisplayTestHooks>& Hooks);

private:
	/** Sets the renderer to the graphics settings (AquariaGraphics::Apply), when AppliesGraphics and they changed. */
	void ApplyGraphics();

	/** Sets the window to the display settings, when AppliesDisplay and they come to a plan other than the one applied. */
	void ApplyDisplay(AquariaDisplay::EApply How);

	/** The game's window exists: read the screen, apply the display, follow Alt+Enter and F11. */
	void HandleViewportCreated();

	/** The engine switched the window mode (Alt+Enter, F11): the settings take its mode (Fullscreen at the largest resolution), kept. */
	void HandleToggleFullscreen(bool bFullscreen);

	bool TickDisplayConfirm(float DeltaSeconds);
	double GetNowSeconds() const;
	/** Stops the ticker of a waiting display change. */
	void StopDisplayTicker();

	/** Reads the file into Settings (the defaults when there is none or it cannot be used). */
	void Load();
	bool Write();
	FString GetDirectory() const;
	FString GetTemporaryPath() const;

	FAquariaSettings Settings;
	TArray<FString> LoadNotes;
	FString DirectoryOverride;
	bool bLastWriteFailed = false;
	/** What ApplyGraphics last set, so other settings' changes leave the renderer alone. */
	TOptional<FAquariaGraphicsPlan> AppliedGraphics;

	FAquariaScreen Screen;
	/** The game's window exists, so the display can be applied (HandleViewportCreated). */
	bool bWindowReady = false;
	/** What ApplyDisplay last set. */
	TOptional<FAquariaDisplayPlan> AppliedDisplay;
	FAquariaDisplayConfirm DisplayConfirm;
	FTSTicker::FDelegateHandle DisplayTicker;
	TOptional<FAquariaDisplayTestHooks> DisplayHooks;
	FDelegateHandle ViewportCreatedHandle;
	FDelegateHandle ToggleFullscreenHandle;
	TWeakObjectPtr<class UGameViewportClient> BoundViewport;
};
