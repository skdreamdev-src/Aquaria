#pragma once

#include "CoreMinimal.h"
#include "AquariaSpeciesSpec.generated.h"

/**
 * A tolerated range of a water parameter, with the preferred value inside it. Units are given by
 * the field that holds the range (for example TemperatureC is in degC).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaToleranceRange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range")
	double Min = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range")
	double Max = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range")
	double Preferred = 0.0;

	FAquariaToleranceRange() = default;
	FAquariaToleranceRange(double InMin, double InMax, double InPreferred)
		: Min(InMin), Max(InMax), Preferred(InPreferred)
	{
	}

	/** True if the bounds are finite, Min <= Preferred <= Max and Min < Max. */
	bool IsValid() const;

	/** True if Value lies within Min..Max (inclusive). */
	bool Contains(double Value) const;
};

/**
 * What the simulation needs to know about a species. Kept in the simulation core so it never
 * depends on content assets; the species data asset embeds one of these.
 * Current use: body mass (feeding and waste). Water ranges are validated now and drive fish
 * health once health is simulated (later milestone).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaSpeciesSimSpec
{
	GENERATED_BODY()

	/** Typical adult body mass, g (0.001..10000). Sets the daily ration and waste output. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	double AdultBodyMassG = 1.0;

	/** Tolerated and preferred water temperature, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	FAquariaToleranceRange TemperatureC = FAquariaToleranceRange(23.0, 27.0, 25.0);

	/** Tolerated and preferred pH. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	FAquariaToleranceRange Ph = FAquariaToleranceRange(6.5, 7.5, 7.0);

	/** Appends a readable message for every invalid value. Returns true if the spec is valid. */
	bool Validate(TArray<FString>& OutErrors) const;
};
