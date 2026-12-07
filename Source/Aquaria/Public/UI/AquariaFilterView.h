#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.h"
#include "Data/AquariaDataTypes.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaWearView.h"

class UAquariaEquipmentCatalog;
class UAquariaFilterMediaCatalog;
class UAquariaFilterModelDefinition;
class UAquariaObjectiveCatalog;
struct FAquariaProgressionState;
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
	/** What it costs (M18: a replacement is a fresh medium; rinsing is free) and whether the funds cover it. Label and Consequence include it. */
	FAquariaPriceView Price;
};

/** Another medium the player can put into a slot (same process, from the tank's media catalog). */
struct AQUARIA_API FAquariaMediaSwapView
{
	/** The medium to put in (found again in the tank's media catalog when the swap is done). */
	FName MediaId;
	/** "Swap for zeolite" / "Replace with fresh activated carbon" (for a medium that does nothing) */
	FText Label;
	/** What the new medium does and what leaves with the old one. */
	FText Consequence;
	/** Destructive (the old medium's bacteria are lost): the panel asks for a second click. */
	bool bNeedsConfirmation = false;
	/** What the new medium costs and whether the funds cover it (M18). Label and Consequence include it. */
	FAquariaPriceView Price;
	/** Locked (M20): the player has not unlocked it yet. Label says so and Consequence starts with what unlocks it; the panel shows it disabled. */
	bool bLocked = false;
};

/** Another filter model the player can put in the installed filter's place (M14, from the tank's equipment catalog). */
struct AQUARIA_API FAquariaFilterSwapView
{
	/** The model to put in (found again in the tank's equipment catalog when the swap is done). */
	FName ModelId;
	/** "Swap for: Hang-on-back filter" */
	FText Label;
	/** What it would do in this tank (flow, drive, the bacteria that move over), or why it cannot go in. */
	FText Consequence;
	/** False when it does not fit the tank (Consequence says why): the panel shows it disabled. */
	bool bFits = true;
	/** A swap replaces every medium: the panel asks for a second click. */
	bool bNeedsConfirmation = true;
	/** What it costs and whether the funds cover it (M18). Label and Consequence include it. */
	FAquariaPriceView Price;
	/** Locked (M20): the player has not unlocked it yet. Label says so and Consequence starts with what unlocks it; the panel shows it disabled. */
	bool bLocked = false;
};

/** One medium in the filter panel. */
struct AQUARIA_API FAquariaMediaView
{
	FGuid SlotId;
	/** "Coarse sponge" (the catalog's name, or one made from the id) */
	FText Name;
	EAquariaFilterProcess Process = EAquariaFilterProcess::Mechanical;
	/** "Mechanical", "Biological" or "Chemical" */
	FText ProcessLabel;
	/** "35% clogged" / "Bacteria: ammonia stage 80%, nitrite stage 60%" / "40% used · takes up dissolved organics" */
	FText Condition;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** For an active chemical medium: how full it is, 0..1 (otherwise 0). */
	double Used = 0.0;
	TArray<FAquariaMediaActionView> Actions;
	TArray<FAquariaMediaSwapView> Swaps;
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
	/** "10 W · 0.24 kWh used" / "None of its own: the air pump drives it" / "Off" */
	FText Power;
	/** An air-driven filter's drive (M14): "150 L/h of air from the air pump lifts 225 L/h (at most 300)"; empty for a filter with its own pump. */
	FText Drive;
	/** How its return stirs the surface (M14): "Stirs the surface strongly (a waterfall): more oxygen in, more of the plants' CO2 out." */
	FText Surface;
	/** How worn its own pump is, and servicing it (M16); an air-driven filter has none (bWears false). */
	FAquariaWearView Pump;
	/** Other filters to put in its place (the tank's first filter only, the one the tank draws). */
	TArray<FAquariaFilterSwapView> Swaps;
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
	/** The media the player can swap in, which also name the installed media (optional). */
	const UAquariaFilterMediaCatalog* MediaCatalog = nullptr;
	/** The filter models the player can swap in (M14), which also name an installed model not in Models (optional). */
	const UAquariaEquipmentCatalog* EquipmentCatalog = nullptr;
	/** Why a catalog filter does not fit the tank, by model id (from AAquariaTankActor::CanFitFilter); absent when it fits. */
	TMap<FName, FText> FilterFitProblems;
	FText TankName;
	/** The player's coins (M18), for what swaps, media and services cost them; null when not known (all affordable). */
	const FAquariaEconomyState* Economy = nullptr;
	/** The player's progression (M20), for what is unlocked; null when not known (all unlocked). */
	const FAquariaProgressionState* Progression = nullptr;
	/** The objectives, to name those an unlock needs (optional). */
	const UAquariaObjectiveCatalog* Objectives = nullptr;
};

/**
 * Builds the filtration panel's content from simulation state, with no engine widgets, so it is
 * unit-tested. Mechanical media capture particles (clarity); biological media host bacteria that
 * turn ammonia into nitrite and nitrite into nitrate (never removing nitrate); chemical media take
 * up one target (dissolved organics, which tint the water, or ammonia) until they are used up.
 */
namespace AquariaFilterView
{
	/** Bacterial maturity below which a filter's media count as still establishing (the tank is cycling). */
	inline constexpr double EstablishedMaturity = 0.5;

	AQUARIA_API FAquariaFiltrationView Build(const FAquariaFiltrationViewInput& Input);

	/**
	 * The maintenance actions offered for a mechanical or biological medium, worded with Tuning's
	 * values. Chemical media are not rinsed (see GetChemicalActions).
	 */
	AQUARIA_API TArray<FAquariaMediaActionView> GetActions(EAquariaFilterProcess Process, const FAquariaSimTuning& Tuning);

	/**
	 * The maintenance actions offered for a chemical medium: replacing an active one with a fresh one
	 * of its kind (what it held leaves with it). None for a medium that does nothing: swap it instead.
	 */
	AQUARIA_API TArray<FAquariaMediaActionView> GetChemicalActions(const FAquariaMediaSlotState& Slot);

	/**
	 * The media the panel offers for a slot: the catalog's other media of the slot's process, and
	 * for a chemical medium that does nothing also a fresh one of its own kind. Empty without a
	 * catalog. The HUD swaps only to these.
	 */
	AQUARIA_API TArray<FAquariaMediaSwapView> GetSwaps(const FAquariaMediaSlotState& Slot, const UAquariaFilterMediaCatalog* Catalog);

	/** A chemical medium's share used from which it should be replaced soon (Caution). */
	inline constexpr double NearlyUsedUp = 0.8;

	/** A chemical medium's share used from which it counts as used up: it takes up next to nothing. */
	inline constexpr double UsedUp = 0.99;

	/**
	 * The filters the panel offers in a filter's place (M14): the catalog's other models, each with
	 * what it would do here (flow and drive, the bacteria that move over with the media, the tank
	 * volume it suits) or why it does not fit (FitProblems). Empty without a catalog. The HUD swaps
	 * only to these, and only to those that fit.
	 */
	AQUARIA_API TArray<FAquariaFilterSwapView> GetFilterSwaps(const FAquariaFilterState& Filter, const FAquariaTankState& Tank,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** How the filter's return stirs the surface, for its card (M14). */
	AQUARIA_API FText SurfaceText(double SurfaceAgitation);

	/** "Canister filter", "Hang-on-back filter", "Internal filter" or "Air-driven sponge filter". */
	AQUARIA_API FText FilterTypeLabel(EAquariaFilterType Type);

	/** A media slot's debris load, 0..1 (0 without debris capacity). */
	AQUARIA_API double GetSlotLoad(const FAquariaMediaSlotState& Slot);

	/** "Mechanical", "Biological" or "Chemical". */
	AQUARIA_API FText ProcessLabel(EAquariaFilterProcess Process);
}
