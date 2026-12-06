#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

class UAquariaScapeCatalog;
struct FAquariaSimTuning;
struct FAquariaTankState;

/** One plant in the plants panel. */
struct AQUARIA_API FAquariaPlantEntryView
{
	/** The aquascape item the plant is. */
	FGuid ItemId;
	/** "Vallisneria 2" */
	FText Name;
	/** "85% grown" or "130% of full size" */
	FText Size;
	/** Its most pressing state: "Growing", "Overgrown: shedding leaves", "Short of nitrogen", ... */
	FText Status;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** How fast it grows now and what holds it back, one sentence. */
	FText Detail;
	/** Large enough for trimming to cut a useful amount. */
	bool bCanTrim = false;
};

/** Everything the plants panel shows. */
struct AQUARIA_API FAquariaPlantsView
{
	bool bHasTank = false;
	/** "Light on until 20:00" / "Light off until 10:00" */
	FText Light;
	bool bLightOn = false;
	/** The worst band among the plants (Unknown without plants). */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "12 plants, all doing well" / "12 plants · 2 overgrown" / "No plants in this tank." */
	FText Summary;
	/** In the aquascape's order. */
	TArray<FAquariaPlantEntryView> Plants;
	/** At least one plant can be trimmed. */
	bool bCanTrimAny = false;
	/** How plants change the water, one sentence each. */
	TArray<FText> Effects;
};

/** What the plants view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaPlantViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	/** Names plants by their item's definition (without it, names come from definition ids). */
	const UAquariaScapeCatalog* Catalog = nullptr;
};

/**
 * Builds the plants panel's content from simulation state, with no engine widgets, so it is
 * unit-tested (Aquaria.UI.PlantView). A plant's status and detail come from the same growth
 * factors the simulation uses (FAquariaTankSimulator::GetPlantGrowthFactors), so what the panel
 * says holds a plant back is what does.
 */
namespace AquariaPlantView
{
	AQUARIA_API FAquariaPlantsView Build(const FAquariaPlantViewInput& Input);

	/**
	 * From the tank's lights (M13), at the tank's time: "Light on until 20:00", "Light off until
	 * 10:00", "Light on all day" or "Light off all day" (also with no light, or all switched off).
	 * With several lights, "on" means any is lit, and the hour is when the tank next turns dark or lit.
	 */
	AQUARIA_API FText LightSchedule(const FAquariaTankState& Tank);

	/** "09:30" for 9.5 (hours past midnight, wrapped into a day). */
	AQUARIA_API FText HourText(double HourOfDay);

	/**
	 * A plant counts as overgrown, and is told to be trimmed, above this share of full-grown. It
	 * sheds extra leaves from full size on (the panel says so), but that is slight at first.
	 * Trim itself is offered whenever trimming would cut something (FAquariaTankSimulator::CanTrimPlant).
	 */
	inline constexpr double OvergrownFullness = 1.1;
	/** It counts as full-grown from this share. */
	inline constexpr double FullGrownFullness = 0.95;
	/** For its first day a plant is "newly planted". */
	inline constexpr double NewPlantDays = 1.0;
	/** Below this nitrogen factor a plant is short of nitrogen. */
	inline constexpr double ShortOfNitrogenFactor = 0.5;
	/** Below this light factor (while the light is on) a plant wants a brighter light than the tank has. */
	inline constexpr double LowLightFactor = 0.5;
}
