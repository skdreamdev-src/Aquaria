#pragma once

#include "CoreMinimal.h"
#include "AquariaWaterGuidance.h"

struct FAquariaFishState;
struct FAquariaSimTuning;
struct FAquariaTankState;

/**
 * How fully a tank is stocked (M21), by a rule of thumb: the adult lengths of its living fish
 * against what its water carries (FAquariaSimTuning::StockingCapacityCmPerL x its volume).
 * Guidance for the player only, a labelled simplification: it ignores body mass, filtration and
 * plants. The simulation judges a tank by its water, which more fish load on their own.
 */
namespace AquariaStocking
{
	/** Up to this share of the capacity a tank is comfortably stocked; above it, crowded; above 1, overstocked. */
	inline constexpr double ComfortableLoad = 0.8;

	/**
	 * The adult lengths of the tank's living fish, cm. A fish counts at its species' adult length
	 * (FAquariaTankSpecies::AdultLengthCm); one of a species the tank has no values for counts nothing.
	 */
	AQUARIASIM_API double GetAdultLengthCm(const FAquariaTankState& Tank);

	/** The adult length the tank's water carries by the rule, cm; 0 without water or a capacity. */
	AQUARIASIM_API double GetCapacityCm(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * The share of the capacity its fish, and ExtraCm more (fish about to be bought), would take:
	 * 1 is full. 0 when the tank has no capacity (see GetCapacityCm) or the lengths are not numbers.
	 */
	AQUARIASIM_API double GetLoad(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double ExtraCm = 0.0);

	/** A load judged: Safe up to ComfortableLoad, Caution up to 1, Danger above; Unknown if it is not a number. */
	AQUARIASIM_API EAquariaWaterBand GetBand(double Load);

	/**
	 * How many more fish the tank takes: AquariaFishLimits::MaxFishPerTank, less its living fish and
	 * the dead ones not yet taken out; 0 when it is full. A hard limit, unlike the load.
	 */
	AQUARIASIM_API int32 GetRoomForFish(const FAquariaTankState& Tank);

	/** Whether a living fish is healthy enough to be rehomed: health at least FAquariaSimTuning::FishRehomeMinHealth. */
	AQUARIASIM_API bool CanRehome(const FAquariaFishState& Fish, const FAquariaSimTuning& Tuning);
}
