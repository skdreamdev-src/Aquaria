#pragma once

#include "CoreMinimal.h"

/**
 * Units, physical constants and conversions for the AQUARIA simulation, kept in one place.
 *
 * Internal basis (details in Docs/SIMULATION_MODEL.md):
 *  - Time: seconds of game time. Rates carry their time unit in their name (..._PerDay, ..._PerHour).
 *  - Volume: litres (L). Flow: litres per hour (L/h).
 *  - Nitrogen compounds: milligrams of NITROGEN (mg N), stored as total masses in the tank.
 *    Ammonia, nitrite and nitrate are compared internally as mg N/L and converted to compound
 *    units (NH3, NO2-, NO3-) only for display. Conversion is 1:1 in nitrogen, which keeps the
 *    nitrogen cycle mass-balanced by construction.
 *  - Dissolved oxygen and particulate solids: milligrams (mg).
 *  - Carbonate hardness (alkalinity): milligrams as CaCO3, shown in dKH. Dissolved inorganic
 *    carbon (free CO2, bicarbonate and carbonate): milligrams as CO2. pH is derived from the two
 *    (AquariaCarbonate.h).
 */
namespace AquariaUnits
{
	inline constexpr double SecondsPerHour = 3600.0;
	inline constexpr double SecondsPerDay = 86400.0;

	/** Hour of the day at a tank's game time 0: a new game starts in the morning, on day 1. */
	inline constexpr double StartHourOfDay = 9.0;

	/** Hour of the day (0 <= hour < 24) at a tank's game time, seconds. Invalid or negative times give StartHourOfDay. */
	AQUARIASIM_API double HourOfDay(double SimSeconds);

	/** The game day at a tank's game time, 1 on the first; days turn at midnight (M17). Invalid or negative times give 1. */
	AQUARIASIM_API int32 DayNumber(double SimSeconds);

	/** A tank's game time at which game day Day ends (its midnight), seconds: 15 h for day 1, which starts at StartHourOfDay. */
	inline constexpr double DayEndSeconds(int32 Day) { return Day * SecondsPerDay - StartHourOfDay * SecondsPerHour; }

	/** A tank's game time at which game day Day starts, seconds: 0 for day 1 (the game starts in the morning), the previous midnight for later days. */
	inline double DayStartSeconds(int32 Day) { return FMath::Max(DayEndSeconds(Day - 1), 0.0); }
	inline constexpr double MilligramsPerGram = 1000.0;
	inline constexpr double CubicCentimetresPerLitre = 1000.0;

	// Molar masses in g/mol. Factual.
	inline constexpr double MolarMassN = 14.007;
	inline constexpr double MolarMassNH3 = 17.031;
	inline constexpr double MolarMassNO2 = 46.006;
	inline constexpr double MolarMassNO3 = 62.004;

	// Display conversions from mg N/L to mg/L of the compound. Factual ratios of molar masses.
	// Display basis for total ammonia (NH3 + NH4+): expressed as NH3. Change here only.
	inline constexpr double NitrogenToAmmoniaNH3 = MolarMassNH3 / MolarMassN;
	inline constexpr double NitrogenToNitriteNO2 = MolarMassNO2 / MolarMassN;
	inline constexpr double NitrogenToNitrateNO3 = MolarMassNO3 / MolarMassN;

	// Carbonate chemistry (M10). Factual.
	inline constexpr double MolarMassCaCO3 = 100.087;
	inline constexpr double MolarMassCO2 = 44.009;
	inline constexpr double MolarMassO2 = 31.998;

	/**
	 * Carbonate hardness (KH, alkalinity) is stored as mg of CaCO3 and shown in degrees: one
	 * degree (dKH) is 17.848 mg/L of CaCO3 (10 mg/L of CaO). Factual.
	 */
	inline constexpr double MgCaCO3PerLPerDkh = 17.848;

	/** Alkalinity, mg as CaCO3, in one milliequivalent: half the molar mass of CaCO3. Factual. */
	inline constexpr double MgCaCO3PerMilliequivalent = MolarMassCaCO3 / 2.0;

	/**
	 * Alkalinity gained when 1 mg N becomes ammonium, mg as CaCO3: one equivalent per mole of
	 * nitrogen (~3.57). Nitrification (ammonium -> nitrite) uses twice this; plants and algae
	 * taking up ammonium use it once, taking up nitrate gives it back. Standard stoichiometry.
	 */
	inline constexpr double AlkalinityPerNitrogen = MgCaCO3PerMilliequivalent / MolarMassN;

	/** CO2 (mg) per mg O2 for the same number of molecules (respiration and photosynthesis, scaled by a respiratory quotient). */
	inline constexpr double CarbonDioxidePerOxygen = MolarMassCO2 / MolarMassO2;

	/** Inorganic carbon (mg as CO2) that comes with each mg (as CaCO3) of alkalinity added as sodium bicarbonate: one mole per equivalent. */
	inline constexpr double CarbonPerBicarbonateAlkalinity = MolarMassCO2 / MgCaCO3PerMilliequivalent;

	// Oxygen consumed by nitrification, mg O2 per mg N oxidized. Standard textbook stoichiometry.
	inline constexpr double OxygenPerAmmoniaNitrogen = 3.43; // NH4+ -> NO2-
	inline constexpr double OxygenPerNitriteNitrogen = 1.14; // NO2- -> NO3-

	/**
	 * Approximate dissolved-oxygen saturation (mg/L) of fresh water at sea-level pressure.
	 * Cubic fit to standard tables, clamped to 0..40 degC (about 8.2 mg/L at 25 degC).
	 */
	AQUARIASIM_API double OxygenSaturationMgPerL(double TemperatureC);
}
