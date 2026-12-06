#pragma once

#include "CoreMinimal.h"
#include "AquariaPlantState.generated.h"

/**
 * What a plant species is like, for the simulation. Copied from the plant's content definition
 * into each plant's state when it is planted (and refreshed from the content when a tank starts
 * or loads), so Step() needs no content lookups. Values are BALANCING PLACEHOLDERS for readable
 * gameplay, not botany; see Docs/SIMULATION_MODEL.md section 5 (Plants).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaPlantSpec
{
	GENERATED_BODY()

	/** Dry mass of a full-grown plant at scale 1, mg. A plant's full size scales with the square of its item's scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double FullDryMassMg = 1000.0;

	/** Relative growth per day of light at saturating light, ideal temperature, plenty of nitrogen and a small plant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double MaxGrowthPerDay = 0.2;

	/** Light level (1 = the slice's light; up to 3 with brighter lights) at which the plant grows at half its saturating-light rate. Low for undemanding plants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double LightHalfSaturation = 0.25;

	/** Nitrogen in the plant's dry mass, mg N per mg (approximate: aquatic plants hold about 2-4%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double NitrogenFraction = 0.03;

	/** The plant grows at full rate from MinTemperatureC to MaxTemperatureC, degC; slower outside (see FAquariaSimTuning::PlantTemperatureFalloffC). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double MinTemperatureC = 20.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant")
	double MaxTemperatureC = 28.0;

	/** Appends one message per unusable value, each starting with Where. Returns true if the spec is usable. */
	bool Validate(const FString& Where, TArray<FString>& OutErrors) const;

	bool operator==(const FAquariaPlantSpec& Other) const
	{
		return FullDryMassMg == Other.FullDryMassMg && MaxGrowthPerDay == Other.MaxGrowthPerDay && LightHalfSaturation == Other.LightHalfSaturation
			&& NitrogenFraction == Other.NitrogenFraction && MinTemperatureC == Other.MinTemperatureC && MaxTemperatureC == Other.MaxTemperatureC;
	}
	bool operator!=(const FAquariaPlantSpec& Other) const { return !(*this == Other); }
};

/**
 * The living part of one planted aquascape item: how much of it has grown and the nitrogen it
 * holds. Keyed by the aquascape item's id (one plant per plant item), and kept apart from the
 * item's placement (FAquariaScapeItemState) so growth never changes what construction placed.
 * Persistent: saved with the tank.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaPlantState
{
	GENERATED_BODY()

	/** The aquascape item this plant is (FAquariaScapeItemState::ItemId). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	FGuid ItemId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	FAquariaPlantSpec Spec;

	/**
	 * Dry mass of this plant full-grown at the size it was placed: Spec.FullDryMassMg x scale^2,
	 * mg. Kept in step with the item's scale by the simulation's aquascape functions.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	double FullDryMassMg = 1000.0;

	/** Current dry mass, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	double DryMassMg = 0.0;

	/** Nitrogen held in the plant, mg N. Counts in the tank's system nitrogen. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	double NitrogenMgN = 0.0;

	/** The tank's game time when it was planted, seconds. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Plant")
	double PlantedAtSimSeconds = 0.0;

	/** Current size as a share of full-grown: below 1 still growing in, above 1 overgrown. */
	double GetFullness() const { return FullDryMassMg > 0.0 ? DryMassMg / FullDryMassMg : 0.0; }
};
