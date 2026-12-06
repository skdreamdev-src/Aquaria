#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.h"

struct FAquariaSimTuning;
struct FAquariaTankSpecies;
struct FAquariaTankState;

/**
 * What stresses one fish now, each 0 (not at all) .. 1 (as much as it can). The fish's stress
 * moves toward GetTotal() (Docs/SIMULATION_MODEL.md section 5, step 1). The fish panel shows these
 * same numbers, so what it says stresses a fish is what does.
 */
struct AQUARIASIM_API FAquariaFishStressors
{
	double Ammonia = 0.0;
	double Nitrite = 0.0;
	double Nitrate = 0.0;
	double Oxygen = 0.0;
	double Temperature = 0.0;
	double Ph = 0.0;
	double Hunger = 0.0;
	double Group = 0.0;
	double Tankmates = 0.0;

	/** Every stressor, in display order. */
	static const TArray<EAquariaStressor>& All();

	double Get(EAquariaStressor Stressor) const;

	/** 1 - product(1 - stressor): stressors add up, never past 1. */
	double GetTotal() const;

	/** The largest stressor, or None when every one is 0. Ties go to the first in All(). */
	EAquariaStressor GetMain() const;
};

/** Fish health rules (M9): pure functions on simulation state, used by Step() and the fish panel. */
struct AQUARIASIM_API FAquariaFishHealth
{
	/**
	 * pH and temperature at which GetAmmoniaToxicityFactor is 1 (the ammonia stress levels are given
	 * there): typical community-tank water. M10 moved the pH from 7.0 to 7.5 when the pH began to
	 * follow KH and CO2 and a well-aerated tank sits near 7.2-7.5 (a balancing choice; at 7.0 the
	 * same readings were about three times as harmful as the M3/M9 thresholds intend).
	 */
	static constexpr double ReferencePh = 7.5;
	static constexpr double ReferenceTemperatureC = 25.0;

	/**
	 * How toxic a given total ammonia is at this pH and temperature, relative to ReferencePh and
	 * ReferenceTemperatureC.
	 * Only free ammonia (NH3) is very toxic, and its share of total ammonia rises about tenfold per
	 * pH unit and with temperature (pKa = 0.09018 + 2729.92 / T(K), Emerson et al. 1975). pH is
	 * clamped to 4..10 and temperature to 0..40 degC; not-a-number gives 1.
	 */
	static double GetAmmoniaToxicityFactor(double Ph, double TemperatureC);

	/** The stressors acting on a fish of this tank now. */
	static FAquariaFishStressors EvaluateStressors(const FAquariaTankState& Tank, const FAquariaFishState& Fish, const FAquariaSimTuning& Tuning);

	/** Living fish of a species in the tank. */
	static int32 CountLiving(const FAquariaTankState& Tank, FName SpeciesId);

	/**
	 * How much a tankmate species harasses a fish of another species, 0..1 (before the tuning's
	 * FishTankmateStressMax): the tankmate's aggression, in full when it is at least the fish's
	 * size, falling to 0 for a tankmate half the fish's length or smaller.
	 */
	static double GetHarassment(const FAquariaTankSpecies& Fish, const FAquariaTankSpecies& Tankmate);

	/**
	 * Health change per day at this stress: negative above the harm threshold (divided by the
	 * fish's resilience), positive below the recovery threshold.
	 */
	static double GetHealthChangePerDay(double Stress, const FAquariaSimTuning& Tuning, double Resilience = 1.0);

	/**
	 * A fish's resilience, 1 +- FishResilienceSpread, fixed by its id (a CRC of its four parts, so
	 * it is the same on every machine and engine version): sturdier fish lose health more slowly,
	 * so under the same stress the weakest die first. 1 for an invalid id.
	 */
	static double GetResilience(const FGuid& FishId, const FAquariaSimTuning& Tuning);
};
