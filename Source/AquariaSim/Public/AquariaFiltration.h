#pragma once

#include "CoreMinimal.h"

struct FAquariaFilterState;
struct FAquariaSimTuning;

/** Read-only filtration formulas shared by the simulator, UI and tests. */
struct AQUARIASIM_API FAquariaFiltration
{
	/**
	 * Effective flow, L/h:
	 *   nominal x pump condition x (1 - MaxCloggingFlowLoss x load^CloggingFlowExponent) x media resistance.
	 * Zero when unpowered; never negative.
	 */
	static double ComputeEffectiveFlowLph(const FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning);

	/** Debris load across all mechanical capacity, 0 (clean) .. 1 (full). 0 if there is no mechanical media. */
	static double GetMechanicalLoadFraction(const FAquariaFilterState& Filter);

	/** Nitrification capacity at full maturity, summed over all media, mg N per day. */
	static double GetBioCapacityMgNPerDay(const FAquariaFilterState& Filter);

	/** Capacity-weighted bacterial maturity for display, 0..1 (the weaker of the two bacteria groups). */
	static double GetBiologicalMaturity(const FAquariaFilterState& Filter);

	/**
	 * Capacity-weighted maturity of each bacteria group for display, 0..1: ammonia oxidizers
	 * (ammonia -> nitrite) and nitrite oxidizers (nitrite -> nitrate). Both 0 without bio capacity.
	 */
	static void GetBacterialMaturity(const FAquariaFilterState& Filter, double& OutAob, double& OutNob);

	/** Nitrification rate multiplier for water temperature. */
	static double TemperatureFactor(double TemperatureC, const FAquariaSimTuning& Tuning);

	/**
	 * Nitrification rate multiplier for pH: 1 at or above NitrificationOptimalPhMin, falling to
	 * NitrificationLowPhFactor at NitrificationInhibitedPh and on to 0 at NitrificationStoppedPh.
	 */
	static double PhFactor(double Ph, const FAquariaSimTuning& Tuning);

	/** Monod / Michaelis-Menten saturation term C / (C + K), 0..1. */
	static double Saturation(double Concentration, double HalfSaturation);
};
