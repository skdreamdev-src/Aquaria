#pragma once

#include "CoreMinimal.h"
#include "AquariaSimUnits.h"
#include "AquariaWaterState.generated.h"

/**
 * Chemical and physical state of one tank's water.
 * Masses are totals for the whole tank (see AquariaSimUnits.h); use the getters for mg/L.
 * Clarity (particulates) is tracked separately from dissolved chemistry on purpose.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaWaterState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	double VolumeL = 250.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	double TemperatureC = 25.0;

	/**
	 * Derived (M10): the pH the alkalinity and inorganic carbon give at this temperature
	 * (AquariaCarbonate::UpdatePh). The simulation recomputes it after every step and every action
	 * that changes either; set those, not this.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	double Ph = 7.2;

	/**
	 * Carbonate hardness (KH, total alkalinity) of the tank's water, mg as CaCO3 (1 dKH = 17.848
	 * mg/L). The water's buffer: the more it holds, the less the pH moves. Nitrification uses it
	 * up; water changes and buffer bring it back. Below 0 the water holds strong acid.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Carbonate")
	double AlkalinityMgCaCO3 = 0.0;

	/**
	 * Dissolved inorganic carbon (free CO2, bicarbonate and carbonate) in the tank, mg as CO2.
	 * Respiration and decomposition add it, photosynthesis takes it, and free CO2 moves toward
	 * equilibrium with the room's air at the surface.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Carbonate")
	double InorganicCarbonMgCO2 = 0.0;

	/** Total ammonia nitrogen (NH3-N + NH4+-N) in the tank, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Nitrogen")
	double AmmoniaMgN = 0.0;

	/** Nitrite nitrogen (NO2-N) in the tank, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Nitrogen")
	double NitriteMgN = 0.0;

	/** Nitrate nitrogen (NO3-N) in the tank, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Nitrogen")
	double NitrateMgN = 0.0;

	/** Dissolved oxygen in the tank, mg O2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	double DissolvedOxygenMg = 0.0;

	/** Suspended organic particulates that bacteria can decompose (dry mass), mg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Particulates")
	double SuspendedDegradableMg = 0.0;

	/** Suspended particulates that do not decompose (dry mass), mg. Removed only by filtration or water changes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Particulates")
	double SuspendedInertMg = 0.0;

	/** Organic nitrogen bound in the degradable particulates, mg N. Becomes ammonia as it decomposes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Particulates")
	double SuspendedOrganicNMgN = 0.0;

	/**
	 * Free-floating single-celled algae ("green water", dry mass), mg. Living: they grow in the
	 * light on the water's nitrogen and tint the water green (they lower clarity). Too fine for
	 * filter sponges, so mechanical media do not catch them; water changes dilute them. Dead cells
	 * become degradable particulates. Not counted in GetSuspendedSolidsMg.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Algae")
	double SuspendedAlgaeMg = 0.0;

	/** Nitrogen held in the floating algae, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Algae")
	double SuspendedAlgaeNMgN = 0.0;

	/**
	 * Dissolved organics (M11): tannins from driftwood and the yellowing compounds decaying waste
	 * leaves, mg. They tint the water amber (appearance, and a little less light for plants and
	 * algae), not harmful in themselves. Bacteria break them down slowly; activated carbon takes
	 * them up; water changes dilute them. Simplified: they hold no nitrogen, and breaking them down
	 * uses no oxygen.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Organics")
	double DissolvedOrganicsMg = 0.0;

	double ConcentrationPerL(double MassMg) const { return VolumeL > 0.0 ? MassMg / VolumeL : 0.0; }
	double GetAmmoniaMgNPerL() const { return ConcentrationPerL(AmmoniaMgN); }
	double GetNitriteMgNPerL() const { return ConcentrationPerL(NitriteMgN); }
	double GetNitrateMgNPerL() const { return ConcentrationPerL(NitrateMgN); }
	double GetDissolvedOxygenMgPerL() const { return ConcentrationPerL(DissolvedOxygenMg); }
	/** Suspended particulates (degradable and inert; filter media catch them), mg. Floating algae are not included. */
	double GetSuspendedSolidsMg() const { return SuspendedDegradableMg + SuspendedInertMg; }
	double GetSuspendedSolidsMgPerL() const { return ConcentrationPerL(GetSuspendedSolidsMg()); }
	double GetSuspendedAlgaeMgPerL() const { return ConcentrationPerL(SuspendedAlgaeMg); }
	double GetDissolvedOrganicsMgPerL() const { return ConcentrationPerL(DissolvedOrganicsMg); }
	double GetAlkalinityMgPerL() const { return ConcentrationPerL(AlkalinityMgCaCO3); }
	double GetInorganicCarbonMgPerL() const { return ConcentrationPerL(InorganicCarbonMgCO2); }
	/** Carbonate hardness, dKH (below 0 when the water holds strong acid). */
	double GetKhDkh() const { return GetAlkalinityMgPerL() / AquariaUnits::MgCaCO3PerLPerDkh; }

	/** All nitrogen held in the water (dissolved compounds, suspended organic N and floating algae), mg N. */
	double GetNitrogenMgN() const { return AmmoniaMgN + NitriteMgN + NitrateMgN + SuspendedOrganicNMgN + SuspendedAlgaeNMgN; }
};
