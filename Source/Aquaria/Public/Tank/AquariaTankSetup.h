#pragma once

#include "CoreMinimal.h"
#include "AquariaTankState.h"
#include "Tank/AquariaTankGeometry.h"
#include "AquariaTankSetup.generated.h"

class UAquariaFilterModelDefinition;
class UAquariaSpeciesDefinition;

/** How many fish of one species the tank starts with. */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaStockingEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stocking")
	TObjectPtr<UAquariaSpeciesDefinition> Species;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stocking", meta = (ClampMin = "0", ClampMax = "64"))
	int32 Count = 0;
};

/** A placeholder rock: a sphere that fish swim around and food can settle on. Tank-local cm. */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaRockPlacement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rock")
	FVector CenterCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rock", meta = (ClampMin = "1", ClampMax = "50"))
	double RadiusCm = 8.0;
};

/**
 * Everything needed to build a tank's starting state: dimensions, water, starting conditions,
 * stocking and aquascape. Edited on the tank actor; written by Scripts/Editor/ImportContent.py
 * from Data/tank_setup.json.
 */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaTankSetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	FAquariaTankGeometry Geometry;

	/** Starting water temperature, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Water", meta = (ClampMin = "0", ClampMax = "40"))
	double TemperatureC = 25.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Water", meta = (ClampMin = "0", ClampMax = "14"))
	double Ph = 6.8;

	/**
	 * Starting maturity of the filter's ammonia-oxidizing bacteria, 0 (new filter: the tank must
	 * cycle first) to 1 (established). The slice starts established.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Filter", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialAobMaturity = 1.0;

	/** Starting maturity of the filter's nitrite-oxidizing bacteria, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Filter", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialNobMaturity = 1.0;

	/** Starting hunger of every fish, 0 (full) .. 1 (fully hungry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Fish", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialHunger = 0.5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Fish")
	TArray<FAquariaStockingEntry> Stocking;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Aquascape")
	TArray<FAquariaRockPlacement> Rocks;
};

namespace AquariaTankSetup
{
	/** Most fish one tank shows (presentation budget). */
	inline constexpr int32 MaxFishPerTank = 64;

	/**
	 * Checks the setup and its content. Errors make the setup unusable; warnings are shown but
	 * do not stop the tank (e.g. a species outside its preferred water range).
	 */
	AQUARIA_API bool Validate(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, TArray<FString>& OutErrors, TArray<FString>& OutWarnings);

	/** Stable filter id of a tank's (single) filter. */
	AQUARIA_API FGuid MakeFilterId(const FGuid& TankId);

	/** Stable id of the Ordinal-th starting fish of a species in a tank. */
	AQUARIA_API FGuid MakeFishId(const FGuid& TankId, FName SpeciesId, int32 Ordinal);

	/**
	 * Builds the tank's starting simulation state. Every id derives from TankId, so building
	 * twice gives identical states. Call only with a setup that passed Validate().
	 */
	AQUARIA_API FAquariaTankState BuildInitialState(const FGuid& TankId, const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition& FilterModel);
}
