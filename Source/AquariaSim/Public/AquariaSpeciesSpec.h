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
 * Body mass sets feeding and waste; the water ranges set how a fish's water stresses it
 * (FAquariaFishHealth), through the tank's species table (FAquariaTankSpecies).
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

/**
 * What the simulation knows about a species kept in a tank (M9): its water ranges, the group it
 * needs and how it behaves to tankmates. One entry per species in FAquariaTankState::Species,
 * saved with the tank and refreshed from content when the tank starts or loads
 * (FAquariaSimulation::SetSpecies), so Step() needs no content lookups.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaTankSpecies
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	FName SpeciesId;

	/** Body mass and the tolerated temperature and pH ranges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	FAquariaSpeciesSimSpec Sim;

	/** A fish with fewer of its kind than this (itself included) is stressed; 1 = needs no group. 1..MaxSocialGroupMinimum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	int32 SocialGroupMinimum = 1;

	/** The largest group a species may need (content validates against it too). */
	static constexpr int32 MaxSocialGroupMinimum = 100;

	/** Typical adult length, cm (0.5..200): a tankmate's size sets how much its aggression threatens. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	double AdultLengthCm = 4.0;

	/** 0 = peaceful .. 1 = aggressive: how much it harasses tankmates of its size or smaller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species")
	double Aggression = 0.0;

	/** Appends a readable message for every invalid value. Returns true if the entry is valid. */
	bool Validate(TArray<FString>& OutErrors) const;
};
