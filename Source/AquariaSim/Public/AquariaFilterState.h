#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.generated.h"

/** What a filter medium does. */
UENUM(BlueprintType)
enum class EAquariaFilterProcess : uint8
{
	/** Captures particulates (clarity). Does not remove dissolved compounds. */
	Mechanical,
	/** Hosts nitrifying bacteria: ammonia -> nitrite -> nitrate. */
	Biological,
	/** Selective adsorption of target compounds. Reserved: no effect until Phase 4. */
	Chemical
};

/** How the player maintains a medium. Each method has different consequences. */
UENUM(BlueprintType)
enum class EAquariaMediaCleaning : uint8
{
	/** Rinse in old tank water: removes most debris, spares most bacteria. */
	GentleRinseInTankWater,
	/** Rinse under tap water: removes nearly all debris, kills many bacteria. */
	RinseInTapWater,
	/** Replace with new media: no debris, no bacteria. */
	Replace
};

/** Definition of one media slot in a filter model (content data, not runtime state). */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaMediaSlotSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	FName MediaId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	EAquariaFilterProcess Process = EAquariaFilterProcess::Mechanical;

	/** Debris dry mass at which this medium is fully loaded, mg (mechanical media). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double DebrisCapacityMg = 0.0;

	/** Nitrification capacity at full maturity and ideal conditions, mg N per day. Sponges host some too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double BioCapacityMgNPerDay = 0.0;

	/** Reserved for chemical media (Phase 4). Stored, not simulated yet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double ChemicalCapacity = 0.0;
};

/** Definition of a filter model (content data, not runtime state). */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFilterModelSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	FName ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double NominalFlowLph = 700.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double PowerW = 10.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double RatedTankVolumeL = 250.0;

	/** Flow multiplier from clean media resistance (1 = none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double MediaResistanceFactor = 1.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	TArray<FAquariaMediaSlotSpec> MediaSlots;
};

/** Runtime state of one installed medium. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaMediaSlotState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	FGuid SlotId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	FName MediaId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	EAquariaFilterProcess Process = EAquariaFilterProcess::Mechanical;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double DebrisCapacityMg = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double BioCapacityMgNPerDay = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double ChemicalCapacity = 0.0;

	/** Trapped debris that still decomposes (and releases ammonia) until cleaned out, mg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Debris")
	double DebrisDegradableMg = 0.0;

	/** Trapped debris that does not decompose; this is what clogs media over time, mg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Debris")
	double DebrisInertMg = 0.0;

	/** Organic nitrogen in the trapped degradable debris, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Debris")
	double DebrisOrganicNMgN = 0.0;

	/** Ammonia-oxidizing bacteria population, 0 (none) .. 1 (fully mature). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Bacteria")
	double AobMaturity = 0.0;

	/** Nitrite-oxidizing bacteria population, 0 (none) .. 1 (fully mature). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Bacteria")
	double NobMaturity = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double InstalledAtSimSeconds = 0.0;

	double GetDebrisMg() const { return DebrisDegradableMg + DebrisInertMg; }
};

/** Runtime state of one installed filter. Model values are copied at installation. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFilterState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	FGuid FilterId;

	/** Tank this filter is installed in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	FGuid TankId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	FName ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double NominalFlowLph = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double PowerW = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double RatedTankVolumeL = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double MediaResistanceFactor = 1.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bPowered = true;

	/** Pump health, 0 (failed) .. 1 (new). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double PumpCondition = 1.0;

	/** Effective flow computed on the last simulation step, L/h. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Filter")
	double CurrentFlowLph = 0.0;

	/** Electrical energy used while powered, Wh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Filter")
	double EnergyUsedWh = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	TArray<FAquariaMediaSlotState> MediaSlots;
};
