#pragma once

#include "CoreMinimal.h"

struct FAquariaWaterState;

/**
 * Carbonate chemistry of fresh water (M10): how the carbonate hardness (KH, alkalinity) and the
 * dissolved inorganic carbon (free CO2, bicarbonate and carbonate) set the water's pH and its free
 * CO2.
 *
 * The pH solves the charge balance Alk = [HCO3-] + 2 [CO3--] + [OH-] - [H+] at the water's
 * inorganic carbon; the equilibrium constants follow the temperature (standard fits, valid for
 * 0..40 degC). Simplifications: activity corrections are ignored (fresh water holds little salt),
 * and ammonia, phosphate and organic acids are not counted in the alkalinity. Details:
 * Docs/SIMULATION_MODEL.md.
 */
namespace AquariaCarbonate
{
	/** Equilibrium constants at one temperature, on a mol/L basis. */
	struct AQUARIASIM_API FConstants
	{
		/** First and second dissociation constants of carbonic acid. */
		double K1 = 0.0;
		double K2 = 0.0;
		/** Ion product of water. */
		double Kw = 0.0;
		/** Henry's law constant of CO2, mol/(L atm). */
		double Henry = 0.0;
	};

	/** Highest KH a buffer dose may bring the water to, dKH (far inside the bound saved states are checked against). */
	inline constexpr double MaxBufferedKhDkh = 20.0;

	/**
	 * More free CO2 than this, mg/L, is not believable for tap or aquarium water (tap and well water
	 * rarely hold more than a few tens of mg/L; water saturated with pure CO2 at 1 atm holds about
	 * 1,450 at 25 degC). Tuning and tank setups whose KH and pH would need more are refused or warned
	 * about.
	 */
	inline constexpr double MaxPlausibleFreeCarbonDioxideMgPerL = 100.0;

	/** The constants at a water temperature (clamped to 0..40 degC; not-a-number counts as 25 degC). */
	AQUARIASIM_API FConstants GetConstants(double TemperatureC);

	/**
	 * pH of water with this alkalinity (mg/L as CaCO3; below 0 the water holds strong acid) and
	 * dissolved inorganic carbon (mg/L as CO2, below 0 counts as 0), within 0..14. Not-a-number
	 * inputs count as 0. Deterministic (a fixed number of bisection steps).
	 */
	AQUARIASIM_API double SolvePh(double AlkalinityMgPerL, double InorganicCarbonMgPerL, double TemperatureC);

	/** Share of the inorganic carbon that is free CO2 (dissolved gas) at this pH, 0..1. */
	AQUARIASIM_API double FreeCarbonDioxideShare(double Ph, double TemperatureC);

	/**
	 * Inorganic carbon (mg/L as CO2) that gives this pH at this alkalinity; 0 when no amount can
	 * (the alkalinity is too low for that pH: the water is more acid even without carbon).
	 */
	AQUARIASIM_API double InorganicCarbonForPh(double AlkalinityMgPerL, double Ph, double TemperatureC);

	/**
	 * Free CO2 (mg/L) that water of this KH holds at this pH; 0 when no amount of carbon gives that
	 * pH (the water is too soft for it).
	 */
	AQUARIASIM_API double FreeCarbonDioxideForKhAndPh(double KhDkh, double Ph, double TemperatureC);

	/** Free CO2 of water at equilibrium with air holding AirCarbonDioxidePpm, mg/L (Henry's law). */
	AQUARIASIM_API double AirEquilibriumMgPerL(double TemperatureC, double AirCarbonDioxidePpm);

	/** The water's free CO2 at its pH, mg/L. */
	AQUARIASIM_API double GetFreeCarbonDioxideMgPerL(const FAquariaWaterState& Water);

	/** The pH the water's alkalinity, inorganic carbon and temperature give (what UpdatePh stores). */
	AQUARIASIM_API double GetEquilibriumPh(const FAquariaWaterState& Water);

	/** Recomputes Water.Ph from its alkalinity, inorganic carbon and temperature. */
	AQUARIASIM_API void UpdatePh(FAquariaWaterState& Water);

	/**
	 * Sets the water's alkalinity to KhDkh and its inorganic carbon to what gives Ph, then
	 * recomputes Water.Ph (which differs from Ph only when the KH is too low to reach it). For
	 * filling a tank and for tests.
	 */
	AQUARIASIM_API void SetKhAndPh(FAquariaWaterState& Water, double KhDkh, double Ph);
}
