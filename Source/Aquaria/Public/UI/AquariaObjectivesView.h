#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

class UAquariaObjectiveCatalog;
class UAquariaSpeciesDefinition;
struct FAquariaEconomyState;
struct FAquariaProgressionState;
struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** Where an objective stands for the player (M19). */
enum class EAquariaObjectiveStatus : uint8
{
	/** It counts now. */
	Open,
	/** An objective it requires is not complete yet. */
	Locked,
	Completed
};

/** One part of an open objective's condition in the Goals panel. */
struct AQUARIA_API FAquariaObjectiveConditionView
{
	/** "Filter bacteria" */
	FText Label;
	/** "64% (needs 80%)" */
	FText Value;
	bool bMet = false;
	/** Safe when met; the reading's own band for a band condition, else Caution. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
};

/** One objective in the Goals panel. */
struct AQUARIA_API FAquariaObjectiveView
{
	FName ObjectiveId;
	EAquariaObjectiveStatus Status = EAquariaObjectiveStatus::Open;
	/** "A cycled filter" */
	FText Name;
	/** What it asks. */
	FText Description;
	/** How to get there (open objectives). */
	FText Hint;
	/** "Reward: 60 coins and 2 reputation" */
	FText Reward;

	/** Open: each part of its condition, now, in the aquarium in view. */
	TArray<FAquariaObjectiveConditionView> Conditions;
	/** Open: how far it has come ("Held 6 h of 24 h", "2 of 7 days in a row"). */
	FText Progress;
	/** Open: Progress as 0..1 (for a bar). */
	double ProgressFraction = 0.0;
	/** Open: every condition is met now. */
	bool bMetNow = false;

	/** Locked: "Opens after: A cycled filter" */
	FText LockedBy;

	/** Completed: "Day 3: +60 coins, +2 reputation" */
	FText CompletedDetail;
};

/** Everything the Goals panel and its chip show (M19). */
struct AQUARIA_API FAquariaObjectivesView
{
	/** False without a simulation or an objective catalog: only Summary is set. */
	bool bHasObjectives = false;
	/** False without a tank in view: open objectives show no conditions. */
	bool bHasTank = false;

	int32 CompletedCount = 0;
	int32 TotalCount = 0;
	/** "3 of 9 goals done" */
	FText Summary;
	/** The status strip's chip: "Goals 3/9" */
	FText Chip;
	FText ChipTooltip;

	/** Open objectives, in the catalog's order. */
	TArray<FAquariaObjectiveView> Open;
	/** Objectives waiting for another, in the catalog's order. */
	TArray<FAquariaObjectiveView> Locked;
	/** Completed objectives, newest first (those no longer in the catalog by their id). */
	TArray<FAquariaObjectiveView> Completed;
	/** How objectives work, one sentence each. */
	TArray<FText> Notes;
};

/** What the objectives view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaObjectivesViewInput
{
	/** The objectives offered: their words, conditions and rewards. */
	const UAquariaObjectiveCatalog* Catalog = nullptr;
	/** What the player completed (the simulation's). */
	const FAquariaProgressionState* Progression = nullptr;
	/** The player's reputation, for a reputation objective. */
	const FAquariaEconomyState* Economy = nullptr;
	/** The tank in view: its state and its streaks toward the open objectives. */
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	const FAquariaWaterGuidance* Guidance = nullptr;
	/** The tank's species, for their names (others are named from their ids). */
	TArray<const UAquariaSpeciesDefinition*> Species;
};

/**
 * Builds the Goals panel's content from the catalog, the progression and the tank in view, with no
 * engine widgets, so it is unit-tested (Aquaria.UI.Panels.Objectives). Each open objective's
 * conditions come from the simulation's own check (AquariaObjectives::Check), so what the panel
 * says is met is what completes it.
 */
namespace AquariaObjectivesView
{
	AQUARIA_API FAquariaObjectivesView Build(const FAquariaObjectivesViewInput& Input);

	/** "Reward: 60 coins and 2 reputation", "Reward: 60 coins", "Reward: 2 reputation" or "No reward". */
	AQUARIA_API FText Reward(double Coins, double Reputation);

	/** The feedback when Count objectives complete, Names joined: "Goal done: A cycled filter. You earned 60 coins and 2 reputation (Goals panel)." */
	AQUARIA_API FText Completed(const FText& Names, int32 Count, double Coins, double Reputation);
}
