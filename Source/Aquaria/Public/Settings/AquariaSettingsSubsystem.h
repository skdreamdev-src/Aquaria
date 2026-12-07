#pragma once

#include "CoreMinimal.h"
#include "Settings/AquariaGraphics.h"
#include "Settings/AquariaSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AquariaSettingsSubsystem.generated.h"

/** Broadcast when the player's settings change, with the new settings. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnSettingsChanged, const FAquariaSettings&);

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
 */
UCLASS()
class AQUARIA_API UAquariaSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** The settings subsystem of WorldContext's game instance, or null (no game instance). */
	static UAquariaSettingsSubsystem* Find(const UObject* WorldContext);

	const FAquariaSettings& GetSettings() const { return Settings; }

	/**
	 * Takes New, brought within its ranges (AquariaSettings::Sanitize), writes it to the file and
	 * broadcasts OnSettingsChanged. Returns false, changing nothing, when it equals the settings.
	 */
	bool SetSettings(const FAquariaSettings& New);

	/** Moves one setting a step (AquariaSettings::Step) and applies it as SetSettings does. */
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

private:
	/** Sets the renderer to the graphics settings (AquariaGraphics::Apply), when AppliesGraphics and they changed. */
	void ApplyGraphics();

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
};
