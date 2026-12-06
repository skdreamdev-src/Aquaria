#pragma once

#include "CoreMinimal.h"

struct FAquariaFilterState;
struct FAquariaSimTuning;

/** Read-only filtration formulas shared by the simulator, UI and tests. */
struct AQUARIASIM_API FAquariaFiltration
{
	/**
	 * Effective flow, L/h:
	 *   nominal x pump wear x (1 - MaxCloggingFlowLoss x load^CloggingFlowExponent) x media resistance,
	 * the pump wear being AquariaWear::GetWornPumpFactor(PumpCondition) (M16: 1 new, 0 broken).
	 * For an air-driven filter (M14) the nominal is the water its air lifts, AirLiftWaterPerAir x
	 * DrivingAirLph, up to NominalFlowLph: no air, no flow. Zero when unpowered; never negative.
	 */
	static double ComputeEffectiveFlowLph(const FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning);

	/**
	 * As ComputeEffectiveFlowLph, with an air-driven filter given AirLph of air instead of its
	 * DrivingAirLph: what another air supply would make it flow (the panels' figures). The same
	 * as ComputeEffectiveFlowLph for a filter with its own pump.
	 */
	static double ComputeEffectiveFlowLph(const FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning, double AirLph);

	/**
	 * The flow the filter's drive allows, L/h, before pump wear, clogging and media resistance:
	 * NominalFlowLph, or for an air-driven filter the water its DrivingAirLph lifts, up to
	 * NominalFlowLph. The explanations judge clogging against it, so an air-driven filter on little
	 * air does not read as clogged. Whether it is powered is not considered; never negative.
	 */
	static double GetDrivenFlowLph(const FAquariaFilterState& Filter);

	/** As GetDrivenFlowLph, with an air-driven filter given AirLph of air instead of its DrivingAirLph. */
	static double GetDrivenFlowLph(const FAquariaFilterState& Filter, double AirLph);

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
