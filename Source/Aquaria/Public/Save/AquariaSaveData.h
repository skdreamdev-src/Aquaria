#pragma once

#include "CoreMinimal.h"
#include "AquariaEconomy.h"
#include "AquariaObjectiveState.h"
#include "AquariaTankState.h"

/**
 * A tank the player bought for the room (M23): which format it is and where it stands. Its state
 * is saved with the other tanks'; its geometry and setup come from the format and the room's own
 * tank, so a load spawns it again from these.
 */
struct AQUARIA_API FAquariaBoughtTank
{
	FGuid TankId;

	/** Its format's id (a tank format catalog's, "tank.cube_60"). */
	FName FormatId;

	/** Its place in the room, 1..AquariaRoom::MaxBoughtTanks (the room's own tank stands at 0). */
	int32 Slot = 0;

	bool operator==(const FAquariaBoughtTank& Other) const
	{
		return TankId == Other.TankId && FormatId == Other.FormatId && Slot == Other.Slot;
	}
};

/**
 * Everything a save holds: the persistent state of every tank in a world, keyed by stable ids,
 * and the clock settings. Built from the simulation by UAquariaSimulationSubsystem::CaptureSaveData
 * and written as JSON by AquariaSaveCodec; see Docs/TECHNICAL_ARCHITECTURE.md section 11 (Save).
 *
 * Not saved: presentation (fish positions, food in the water, the camera, the UI and its water
 * history) and diagnostics (the last step report). The tank's geometry, filter model and
 * aquascape catalog come from the map and its data assets, not from the save; the aquascape
 * itself is saved (version 2 on), and so are its plants' growth (version 3 on). A bought tank's
 * (version 16 on) come from its format, named in BoughtTanks.
 */
struct AQUARIA_API FAquariaSaveData
{
	/** The layout version this data follows (AquariaSave::CurrentSchemaVersion when built by the game). */
	int32 SchemaVersion = 0;

	/** When the save was written, UTC. */
	FDateTime SavedAtUtc;

	/** The game's version when the save was written (project settings), for diagnostics. */
	FString GameVersion;

	/** The map the save was made in (its package name), for diagnostics and load warnings. */
	FString MapName;

	/** Game seconds per real second. */
	double TimeScale = 60.0;

	bool bPaused = false;

	/** Game time received but not yet simulated, seconds (less than one step). */
	double AccumulatedSeconds = 0.0;

	/** Every saved tank, in a stable order (by TankId). */
	TArray<FAquariaTankState> Tanks;

	/** The player's coins, reputation and their records (version 13 on, M17). */
	FAquariaEconomyState Economy;

	/** The objectives the player completed (version 14 on, M19). */
	FAquariaProgressionState Progression;

	/** The tanks the player bought for the room, by slot (version 16 on, M23). Each one's state is in Tanks. */
	TArray<FAquariaBoughtTank> BoughtTanks;

	const FAquariaTankState* FindTank(const FGuid& TankId) const
	{
		return Tanks.FindByPredicate([&TankId](const FAquariaTankState& Tank) { return Tank.TankId == TankId; });
	}
};

/** What a save file on disk is to this game. */
enum class EAquariaSaveFileState : uint8
{
	/** It reads, upgrades and passes every check: it can be loaded. */
	Usable,
	/** It cannot be read or is invalid. */
	Damaged,
	/** It was made by a newer version of the game, which this one cannot read. */
	FromNewerGame
};

/** What loading a save did to the simulation of a world. */
struct AQUARIA_API FAquariaLoadReport
{
	/** Tanks of this world whose state the save replaced. */
	TArray<FGuid> ReplacedTanks;
	/** Tanks in the save with no tank in this world: registered and kept (and simulated) for when one uses them. */
	TArray<FGuid> AddedTanks;
	/** Tanks of this world the save does not hold: left as they were. */
	TArray<FGuid> KeptTanks;
	/**
	 * Things worth telling the player or the log. The tanks added and kept are not repeated here:
	 * UAquariaSaveSubsystem tells of those, once the room has set up or taken away its bought tanks (M23).
	 */
	TArray<FString> Notes;
	/** Why nothing was loaded (empty when the load worked). */
	TArray<FString> Errors;
};

/** What a save slot holds, for showing it before loading. */
struct AQUARIA_API FAquariaSaveSummary
{
	FString Slot;
	int32 SchemaVersion = 0;
	FDateTime SavedAtUtc;
	FString MapName;
	int32 TankCount = 0;
	/** Game time of the first tank, seconds (0 without tanks). */
	double SimTimeSeconds = 0.0;
	/** True when the summary comes from the backup because the latest save could not be used. */
	bool bFromBackup = false;
	/** With bFromBackup: why the latest save could not be used (Damaged or FromNewerGame). */
	EAquariaSaveFileState LatestState = EAquariaSaveFileState::Usable;
};
