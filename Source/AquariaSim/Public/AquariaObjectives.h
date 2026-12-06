#pragma once

#include "CoreMinimal.h"
#include "AquariaObjectiveState.h"
#include "AquariaWaterGuidance.h"

struct FAquariaCareDay;
struct FAquariaEconomyState;
struct FAquariaFilterState;
struct FAquariaSimTuning;
struct FAquariaTankState;

/** The objectives' bounds (M19). Rewards are gameplay PLACEHOLDERS, set in content. */
namespace AquariaObjectives
{
	/** Longest a condition may be asked to hold, game hours (a year). */
	inline constexpr double MaxHoldHours = 24.0 * 365.0;

	/** Most plants or species an objective may ask for. */
	inline constexpr int32 MaxCount = 1000;

	/** Most objectives the progression records (a bound for damaged files). */
	inline constexpr int32 MaxCompleted = 10000;

	/** Most objectives a tank tracks at once (a bound for damaged files). */
	inline constexpr int32 MaxStreaks = 10000;

	/** Most days in a row an objective may ask for (a year). */
	inline constexpr int32 MaxDays = 365;
}

/** One thing an objective's condition looks at, for the panel to explain (M19). */
enum class EAquariaObjectiveFactor : uint8
{
	/** The water's chemistry band (Band); met when Safe. */
	WaterChemistry,
	/** Ammonia's band (Band); met when Safe. */
	Ammonia,
	/** Nitrite's band (Band); met when Safe. */
	Nitrite,
	/** The tank has no filter: nothing to hold bacteria. Never met. */
	NoFilter,
	/** The weakest filter's biological maturity (Value, 0..1) against Target. */
	BioMaturity,
	/** Living fish of the schooling species Subject (Value) against its group (Target). No Subject: the tank has no living fish of a species that needs a group. */
	SchoolGroup,
	/** The least health of Subject's fish (Value, 0..1) against Target. */
	SchoolHealth,
	/** Plants grown to the spec's fullness (Value) against Target. */
	Plants,
	/** Species of living fish (Value) against Target. */
	Species,
	/** Clarity, percent (Value), against the hazy threshold (Target); Band as rated. */
	Clarity,
	/** ClearedClog, before a clog: the most loaded filter's mechanical load (Value, 0..1) against the clogged load (Target); met once it is clogged. */
	ClogWaiting,
	/** ClearedClog, a filter clogged: its mechanical load (Value) against the cleaned load (Target); met at or below it. */
	CleanedLoad,
	/**
	 * ClearedClog, a filter clogged: the least biological maturity among its media that hold
	 * bacteria (Value, 0..1) against Target, so harsh cleaning of any one medium (a tap-water rinse
	 * or new media) counts even where other media hold most of the filter's bacteria.
	 */
	MediaBacteria,
	/** Finished days in a row with enough care since the objective opened (Value) against Target. */
	CareDays,
	/** The reputation (Value) against Target. */
	Reputation
};

/** One part of an objective's condition as it stands now. */
struct AQUARIASIM_API FAquariaObjectiveCondition
{
	EAquariaObjectiveFactor Factor = EAquariaObjectiveFactor::WaterChemistry;
	bool bMet = false;
	double Value = 0.0;
	double Target = 0.0;
	/** The band, for the band factors and clarity. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** A species id (SchoolGroup, SchoolHealth). */
	FName Subject;
};

/** An objective's condition checked against a tank now (AquariaObjectives::Check). */
struct AQUARIASIM_API FAquariaObjectiveCheck
{
	/** Every part is met now. For ClearedClog: a clogged filter has been cleaned with its bacteria kept. */
	bool bMet = false;
	/** ClearedClog with no clog seen yet: the filter clogged now, to watch (invalid when none is). */
	FGuid CloggedFilterId;
	/** ClearedClog: the clog being watched can no longer count (its filter is gone, or it was cleaned and its bacteria lost). */
	bool bClogLost = false;
	TArray<FAquariaObjectiveCondition> Conditions;
};

/**
 * Objectives (M19): checking each kind's condition against a tank, the tank's streaks toward
 * them, and completing them once for the player, with their rewards. The host (FAquariaSimulation)
 * steps them after each step and pays the day; content supplies the specs.
 */
namespace AquariaObjectives
{
	/** Whether Kind's condition must hold for HoldHours (the others count at once). */
	AQUARIASIM_API bool IsHeld(EAquariaObjectiveKind Kind);

	/** Not completed, and every objective it requires is. */
	AQUARIASIM_API bool IsAvailable(const FAquariaObjectiveSpec& Spec, const FAquariaProgressionState& Progression);

	/**
	 * Whether Spec counts in an objectives pass that began when Progression held its first
	 * CompletedBefore completions: not completed, and every objective it requires completed before
	 * the pass. An objective that opens during a pass counts from the next step, so neither the
	 * catalog's order nor the tanks' order changes what completes when.
	 */
	AQUARIASIM_API bool IsOpenInPass(const FAquariaObjectiveSpec& Spec, const FAquariaProgressionState& Progression, int32 CompletedBefore);

	/** The least biological maturity (the lower of its two stages) among Filter's media that hold bacteria, 0..1; 0 when none does. */
	AQUARIASIM_API double GetWeakestMediaMaturity(const FAquariaFilterState& Filter);

	/**
	 * Checks Spec's condition against Tank now. Streak is the tank's progress toward it (null when
	 * there is none): ClearedClog watches the filter it names and CareDays counts its days in a
	 * row. Economy gives the reputation.
	 */
	AQUARIASIM_API FAquariaObjectiveCheck Check(const FAquariaObjectiveSpec& Spec, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const FAquariaWaterGuidance& Guidance, const FAquariaEconomyState& Economy, const FAquariaObjectiveStreak* Streak);

	/**
	 * CareDays: counts the tank's days that closed in a step (in order) into Streak's days in a
	 * row: one with care at MinCare or more adds one, any other starts again from 0. Other kinds
	 * are left alone.
	 */
	AQUARIASIM_API void CountCareDays(const FAquariaObjectiveSpec& Spec, TConstArrayView<FAquariaCareDay> ClosedDays, FAquariaObjectiveStreak& Streak);

	/**
	 * Moves Streak by a step of DtSeconds that ended with Check: a held condition adds the step
	 * while it is met and starts again from 0 when it is not; ClearedClog starts watching a clogged
	 * filter and stops when the clog can no longer count.
	 */
	AQUARIASIM_API void UpdateStreak(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveCheck& Check, double DtSeconds, FAquariaObjectiveStreak& Streak);

	/** Whether the objective is achieved: its condition is met now and, for a held kind, has held HoldHours. */
	AQUARIASIM_API bool IsAchieved(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveCheck& Check, const FAquariaObjectiveStreak& Streak);

	/** How much of the hold a streak has done, 0..1 (1 for a held kind asked to hold 0 h; 0 for a kind that is not held). */
	AQUARIASIM_API double GetHeldFraction(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveStreak* Streak);

	/**
	 * Completes Spec for TankId at its game time SimSeconds: pays its reward (coins up to the
	 * wallet's bound, reputation within its range, a Reward transaction when it paid coins) and
	 * records the completion. Returns the record; changes nothing if it was already complete.
	 */
	AQUARIASIM_API FAquariaObjectiveCompletion Complete(const FAquariaObjectiveSpec& Spec, const FGuid& TankId, double SimSeconds, FAquariaEconomyState& Economy,
		FAquariaProgressionState& Progression);

	/**
	 * Steps Tank's objectives after its step of DtSeconds, in which ClosedDays (its own) closed:
	 * for each spec open in the pass (IsOpenInPass), in order, counts the days, checks it, moves the
	 * tank's streak and completes it when achieved (adding the record to OutCompleted). The pass
	 * began when Progression held CompletedBefore completions (INDEX_NONE: when this call began);
	 * the host passes the count from before its first tank. A streak starts at the first step its
	 * objective is open; streaks of objectives that are complete, or not among Specs, are dropped.
	 * With no Specs nothing changes: the streaks wait for objectives to be set.
	 */
	AQUARIASIM_API void StepTank(TConstArrayView<FAquariaObjectiveSpec> Specs, FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance,
		double DtSeconds, TConstArrayView<FAquariaCareDay> ClosedDays, FAquariaEconomyState& Economy, FAquariaProgressionState& Progression,
		TArray<FAquariaObjectiveCompletion>& OutCompleted, int32 CompletedBefore = INDEX_NONE);

	/** Checks one spec: its id, its kind's values within their ranges (and set where the kind needs them), its reward and requirements. */
	AQUARIASIM_API bool ValidateSpec(const FAquariaObjectiveSpec& Spec, TArray<FString>& OutErrors);

	/** Checks a set of specs: each valid (ValidateSpec) and the set sound (ValidateSet). */
	AQUARIASIM_API bool ValidateSpecs(TConstArrayView<FAquariaObjectiveSpec> Specs, TArray<FString>& OutErrors);

	/** Checks only how specs fit together: ids unique, every requirement among them, and no requirement leading back to itself. */
	AQUARIASIM_API bool ValidateSet(TConstArrayView<FAquariaObjectiveSpec> Specs, TArray<FString>& OutErrors);

	/** Checks a loaded progression: bounded, ids set and unique, times, days and rewards sound. */
	AQUARIASIM_API bool ValidateProgression(const FAquariaProgressionState& Progression, TArray<FString>& OutErrors);

	/** Checks a tank's loaded streaks against its game time SimTimeSeconds: ids set and unique, held time and days within what has passed, bounded. */
	AQUARIASIM_API bool ValidateStreaks(TConstArrayView<FAquariaObjectiveStreak> Streaks, double SimTimeSeconds, const FString& Where, TArray<FString>& OutErrors);
}
