#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.h"
#include "UI/AquariaUIFormat.h"

class UAquariaFilterModelDefinition;
struct FAquariaSimTuning;
struct FAquariaStepReport;
struct FAquariaTankState;

/** One maintenance action offered for a filter medium. */
struct AQUARIA_API FAquariaMediaActionView
{
	EAquariaMediaCleaning Method = EAquariaMediaCleaning::GentleRinseInTankWater;
	/** "Rinse in tank water" */
	FText Label;
	/** What it does, with the tuning's numbers: "Removes about 80% of the debris; about 10% of the bacteria are lost." */
	FText Consequence;
	/** Destructive: the panel asks for a second click before doing it. */
	bool bNeedsConfirmation = false;
};

/** One medium in the filter panel. */
struct AQUARIA_API FAquariaMediaView
{
	FGuid SlotId;
	/** "Coarse sponge" */
	FText Name;
	EAquariaFilterProcess Process = EAquariaFilterProcess::Mechanical;
	/** "Mechanical", "Biological" or "Chemical" */
	FText ProcessLabel;
	/** "35% clogged" / "Bacteria: ammonia stage 80%, nitrite stage 60%" / "Not simulated yet" */
	FText Condition;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	TArray<FAquariaMediaActionView> Actions;
};

/** Everything the filtration panel shows for one filter. */
struct AQUARIA_API FAquariaFilterView
{
	FGuid FilterId;
	/** "Compact canister filter" */
	FText Title;
	/** "Canister filter · Aquarium" */
	FText Subtitle;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Running normally" / "Flow reduced: mechanical media 70% clogged" / "Off" */
	FText Status;
	/** "640 of 700 L/h (91%)" */
	FText Flow;
	/** "Moves the tank's water 2.6 times per hour" */
	FText Turnover;
	/** "10 W · 0.24 kWh used" / "Off" */
	FText Power;
	TArray<FAquariaMediaView> Media;
	/** The maintenance it needs now (or that none is needed). */
	FText Maintenance;
	/** The model's care notes (may be empty). */
	FText Notes;
};

/** The filtration panel: every filter of the tank. */
struct AQUARIA_API FAquariaFiltrationView
{
	bool bHasTank = false;
	TArray<FAquariaFilterView> Filters;
	/** Shown instead of filter cards when there are none: "No filter installed: ..." */
	FText Empty;
	/** What filtration is doing to the water now (all filters together), one line per process. */
	TArray<FText> Effects;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;

	const FAquariaFilterView* FindFilter(const FGuid& FilterId) const;
};

/** What the filtration view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaFiltrationViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	/** The simulation's most recent step report for the tank, for process rates (optional). */
	const FAquariaStepReport* LastReport = nullptr;
	/** Fixed step length, s (the report covers LastReport->Steps of these). */
	double StepSeconds = 60.0;
	/** Content definitions of the installed models, matched by model id (null entries skipped). */
	TArray<const UAquariaFilterModelDefinition*> Models;
	FText TankName;
};

/**
 * Builds the filtration panel's content from simulation state, with no engine widgets, so it is
 * unit-tested. Mechanical media capture particles (clarity); biological media host bacteria that
 * turn ammonia into nitrite and nitrite into nitrate (never removing nitrate); chemical media are
 * not simulated yet and say so.
 */
namespace AquariaFilterView
{
	AQUARIA_API FAquariaFiltrationView Build(const FAquariaFiltrationViewInput& Input);

	/** The maintenance actions offered for a medium of this process, worded with Tuning's values. */
	AQUARIA_API TArray<FAquariaMediaActionView> GetActions(EAquariaFilterProcess Process, const FAquariaSimTuning& Tuning);

	/** A media slot's debris load, 0..1 (0 without debris capacity). */
	AQUARIA_API double GetSlotLoad(const FAquariaMediaSlotState& Slot);

	/** "Mechanical", "Biological" or "Chemical". */
	AQUARIA_API FText ProcessLabel(EAquariaFilterProcess Process);
}
