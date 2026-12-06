#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** One line of the algae panel: what it is, how it stands, and why. */
struct AQUARIA_API FAquariaAlgaeReadingView
{
	/** "Glass" */
	FText Label;
	/** "35% coated" */
	FText Value;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** Cause and effect in one or two sentences. */
	FText Detail;
};

/** Everything the algae panel shows. */
struct AQUARIA_API FAquariaAlgaeView
{
	bool bHasTank = false;
	/** The worst of the glass, the water and the growth rate (algae are appearance: never Danger). */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Clean glass and clear water" / "Algae are growing fast" / "Algae building up on the glass" / "Green water" */
	FText Summary;
	/** The film on the glass. */
	FAquariaAlgaeReadingView Glass;
	/** Floating algae (green water). */
	FAquariaAlgaeReadingView Water;
	/** How fast the film grows now and what drives it. */
	FAquariaAlgaeReadingView Growth;
	/** What feeds the algae and what holds them back, one sentence each: nitrogen, light, plants. */
	TArray<FText> Drivers;
	/** The glass holds enough film for a scrub to clean it. */
	bool bCanScrub = false;
	/** What to do next; empty when nothing is needed. */
	FText Advice;
	/** How the player's tools act on algae, one sentence each. */
	TArray<FText> Notes;
	/** How much of the glass the film covers, 0..1 (the Glass reading's figure, unrounded). */
	double GlassCoverage = 0.0;
};

/** What the algae view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaAlgaeViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	/** The clarity threshold for green water (ClarityHazyPercent); defaults are used without it. */
	const FAquariaWaterGuidance* Guidance = nullptr;
};

/**
 * Builds the algae panel's content from simulation state, with no engine widgets, so it is
 * unit-tested (Aquaria.UI.Panels.AlgaeView). Growth and its drivers come from the simulation's own
 * functions (FAquariaTankSimulator::GetAlgaeGrowthFactors and the net growth rates), so what the
 * panel says feeds the algae is what does.
 */
namespace AquariaAlgaeView
{
	AQUARIA_API FAquariaAlgaeView Build(const FAquariaAlgaeViewInput& Input);

	/** From this coverage the glass shows a light film. */
	inline constexpr double VisibleFilmCoverage = 0.05;
	/** From this coverage the film is worth scrubbing off (Caution). */
	inline constexpr double ScrubFilmCoverage = 0.25;
	/** From this coverage the glass is heavily coated. */
	inline constexpr double HeavyFilmCoverage = 0.6;
	/** Scrub is offered from this coverage (below it there is next to nothing to scrub). */
	inline constexpr double MinScrubCoverage = 0.01;
	/** Below this clarity left by floating algae alone, the water shows a green tint (Caution starts at the guidance's hazy threshold). */
	inline constexpr double GreenTintClarityPercent = 97.0;
	/** Net film growth per day below which growth counts as slow. */
	inline constexpr double SlowGrowthPerDay = 0.05;
	/** Net film growth per day from which growth counts as fast (Caution). */
	inline constexpr double FastGrowthPerDay = 0.15;
	/** The mechanical media's load from which the advice says to rinse before scrubbing (a full sponge cannot catch the loose algae). */
	inline constexpr double CloggedSpongeLoad = 0.5;
	/** Beyond this doubling time the panel says the film takes more than a year to double. */
	inline constexpr double MaxDoublingDaysShown = 365.0;
}
