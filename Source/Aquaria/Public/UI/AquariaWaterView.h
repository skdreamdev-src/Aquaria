#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaPriceView.h"
#include "UI/AquariaWaterHistory.h"

class UAquariaFilterMediaCatalog;
class UAquariaSpeciesDefinition;
struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** One reading on the water-quality panel. */
struct AQUARIA_API FAquariaWaterParameterView
{
	EAquariaWaterReading Reading = EAquariaWaterReading::Temperature;
	/** "Ammonia (NH3)" */
	FText Label;
	/** What the label means, for a tooltip: "Total ammonia, as an aquarium test kit reads it." */
	FText Help;
	/** "0.12 mg/L" */
	FText Value;
	/** The safe band: "Target 23-26 °C (suits every fish)". */
	FText Target;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	EAquariaTrend Trend = EAquariaTrend::Unknown;
	/** Cause and effect in one or two sentences. */
	FText Explanation;
	/** What to do next; empty when nothing is needed. */
	FText Action;
	/** Recent values, oldest first (may be empty). */
	TArray<double> History;
};

/** Everything the water-quality panel shows. */
struct AQUARIA_API FAquariaWaterView
{
	bool bHasTank = false;
	/** The worst chemical reading (clarity excluded; see FAquariaWaterAssessment::Chemistry). */
	EAquariaWaterBand Overall = EAquariaWaterBand::Unknown;
	/** "Water quality: Caution" */
	FText OverallLabel;
	/** Which readings need attention: "Nitrite needs attention." */
	FText Summary;
	/** The single most useful thing to do now; empty when nothing is needed. */
	FText NextAction;
	/** Temperature, pH, KH, ammonia, nitrite, nitrate, oxygen, in that order. */
	TArray<FAquariaWaterParameterView> Parameters;
	/** Clarity is appearance, shown apart from the chemistry. */
	FAquariaWaterParameterView Clarity;
	/** "Clear water can still hold ammonia or nitrite; cloudy water is not necessarily toxic." */
	FText ClarityNote;

	/** The Add buffer button (M18): "Add buffer (3 coins)", what a dose does and costs, and whether the funds cover it. */
	FText BufferLabel;
	FText BufferTip;
	FAquariaPriceView BufferPrice;

	const FAquariaWaterParameterView* Find(EAquariaWaterReading Reading) const;
};

/** What the water view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaWaterViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	const FAquariaWaterGuidance* Guidance = nullptr;
	/** The species living in the tank (null entries are skipped): their temperature and pH ranges set the targets. */
	TArray<const UAquariaSpeciesDefinition*> Species;
	const FAquariaWaterHistory* History = nullptr;
	/**
	 * The filter media the tank offers (optional): media are named from it, and the panel suggests
	 * putting in a medium (for the tint, or ammonia) only when the tank offers one.
	 */
	const UAquariaFilterMediaCatalog* MediaCatalog = nullptr;
	/** The player's coins (M18), for what a dose of buffer costs them; null when not known (all affordable). */
	const FAquariaEconomyState* Economy = nullptr;
	/** One dose of buffer, whole coins (the equipment catalog's BufferDoseCoins). */
	double BufferDoseCoins = 0.0;
};

/**
 * Builds the water-quality panel's content from simulation state, with no engine widgets, so it
 * is unit-tested. Explanations follow the simulation: biological filtration turns ammonia into
 * nitrite and nitrite into nitrate, using up KH, only water changes remove nitrate, and the pH
 * follows the KH and the dissolved CO2.
 */
namespace AquariaWaterView
{
	AQUARIA_API FAquariaWaterView Build(const FAquariaWaterViewInput& Input);
}
