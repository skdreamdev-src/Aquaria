#pragma once

#include "CoreMinimal.h"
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	double Ph = 7.2;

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

	double ConcentrationPerL(double MassMg) const { return VolumeL > 0.0 ? MassMg / VolumeL : 0.0; }
	double GetAmmoniaMgNPerL() const { return ConcentrationPerL(AmmoniaMgN); }
	double GetNitriteMgNPerL() const { return ConcentrationPerL(NitriteMgN); }
	double GetNitrateMgNPerL() const { return ConcentrationPerL(NitrateMgN); }
	double GetDissolvedOxygenMgPerL() const { return ConcentrationPerL(DissolvedOxygenMg); }
	/** Suspended particulates (degradable and inert; filter media catch them), mg. Floating algae are not included. */
	double GetSuspendedSolidsMg() const { return SuspendedDegradableMg + SuspendedInertMg; }
	double GetSuspendedSolidsMgPerL() const { return ConcentrationPerL(GetSuspendedSolidsMg()); }
	double GetSuspendedAlgaeMgPerL() const { return ConcentrationPerL(SuspendedAlgaeMg); }

	/** All nitrogen held in the water (dissolved compounds, suspended organic N and floating algae), mg N. */
	double GetNitrogenMgN() const { return AmmoniaMgN + NitriteMgN + NitrateMgN + SuspendedOrganicNMgN + SuspendedAlgaeNMgN; }
};
