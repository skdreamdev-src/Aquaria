#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Save/AquariaSaveData.h"

class FJsonObject;

namespace AquariaSave
{
	/**
	 * The save layout the game writes. Raise it whenever the layout changes, and add the
	 * migration from the previous version to FAquariaSaveMigrator::MakeDefault.
	 */
	inline constexpr int32 CurrentSchemaVersion = 12;

	/** Carbonate hardness the 5 -> 6 migration gives every tank's water, dKH (soft tap water). */
	inline constexpr double MigratedKhDkh = 1.0;

	/**
	 * Capture efficiency the 6 -> 7 migration gives every medium: the single mechanical capture
	 * efficiency version 6 tanks were simulated with (media now carry their own).
	 */
	inline constexpr double MigratedCaptureEfficiency = 0.6;

	/** The hour the 7 -> 8 migration gives every tank's room as its warmest (the room does not swing, so it changes nothing). */
	inline constexpr double MigratedWarmestHour = 16.0;

	/** The value of every save's "format" field, so other JSON files are not mistaken for saves. */
	inline constexpr const TCHAR* FormatTag = TEXT("aquaria.save");
}

/** Upgrades a save's JSON from FromVersion to FromVersion + 1. */
struct AQUARIA_API FAquariaSaveMigrationStep
{
	int32 FromVersion = 0;
	/** What the step changes, for the load report. */
	FString Description;
	/** Changes Root in place (schema_version is updated by the migrator). Returns false, with a message, if the save cannot be upgraded. */
	TFunction<bool(FJsonObject& Root, TArray<FString>& OutErrors)> Apply;
};

/**
 * Brings an older save up to the current layout, one version at a time, before it is read.
 * A save from a newer game version is refused, never guessed at.
 */
class AQUARIA_API FAquariaSaveMigrator
{
public:
	/**
	 * The game's migrations, one per layout change:
	 * - 1 to 2: tanks gain their aquascape ("scape"). A version 1 save held none (the tank's
	 *   rocks came from the level), so each tank gets "scape_from_setup": true and no items, and
	 *   its tank fills the aquascape from its setup when it takes the state.
	 * - 2 to 3: plants grow. Each tank gains "plants": [], no plant litter, and three ledger
	 *   entries at 0 (nitrogen added and removed with plants, removed by trimming); its tank
	 *   plants every plant item again when it takes the state, at its setup's InitialPlantFullness.
	 */
	static FAquariaSaveMigrator MakeDefault();

	FAquariaSaveMigrator(int32 InCurrentVersion, TArray<FAquariaSaveMigrationStep> InSteps);

	int32 GetCurrentVersion() const { return CurrentVersion; }

	/** True when there is exactly one step for each version from 1 up to the current one, each with a function. */
	bool Validate(TArray<FString>& OutErrors) const;

	/**
	 * Upgrades Root to the current version. OutApplied receives one line per step run. Returns
	 * false, with messages, if the version is missing or invalid, newer than the current one, a
	 * step is missing, or a step fails.
	 */
	bool Migrate(FJsonObject& Root, TArray<FString>& OutApplied, TArray<FString>& OutErrors) const;

private:
	int32 CurrentVersion = 0;
	TArray<FAquariaSaveMigrationStep> Steps;
};

/**
 * Writes and reads saves as JSON, field by field: renaming a C++ member never silently changes
 * the file. Ids are written as lowercase hyphenated GUIDs and numbers with 17 significant digits,
 * so a save read back gives the exact same state.
 */
namespace AquariaSaveCodec
{
	AQUARIA_API TSharedRef<FJsonObject> ToJson(const FAquariaSaveData& Data);

	/** The save as indented JSON text. */
	AQUARIA_API FString ToJsonString(const FAquariaSaveData& Data);

	/**
	 * Reads a save in the current layout. Strict: every field the layout defines must be present
	 * with the right type, ids must parse, and every tank must pass AquariaStateValidation, with
	 * every id unique across the whole save. Unknown fields are ignored. Returns false, with one
	 * message per problem (each naming its place in the file), and leaves OutData unspecified.
	 */
	AQUARIA_API bool FromJson(const FJsonObject& Root, FAquariaSaveData& OutData, TArray<FString>& OutErrors);

	/** Parses Text, upgrades it with Migrator and reads it. OutNotes receives the migrations run. */
	AQUARIA_API bool FromJsonString(const FString& Text, const FAquariaSaveMigrator& Migrator, FAquariaSaveData& OutData, TArray<FString>& OutNotes, TArray<FString>& OutErrors);

	/**
	 * What Text is to this game: Usable if it reads, upgrades and passes every check; FromNewerGame
	 * if it is an AQUARIA save whose version is newer than Migrator's; Damaged otherwise.
	 */
	AQUARIA_API EAquariaSaveFileState Classify(const FString& Text, const FAquariaSaveMigrator& Migrator);

	/** Reads schema_version. Returns false if it is missing or not a whole number. */
	AQUARIA_API bool ReadSchemaVersion(const FJsonObject& Root, int32& OutVersion);

	/** A short summary of a save for display. LatestState says why the backup was used (with bFromBackup). */
	AQUARIA_API FAquariaSaveSummary Summarize(const FAquariaSaveData& Data, const FString& Slot, bool bFromBackup, EAquariaSaveFileState LatestState = EAquariaSaveFileState::Usable);
}
