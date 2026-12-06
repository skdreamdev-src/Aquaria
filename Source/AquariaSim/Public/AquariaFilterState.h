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
	/** Selective adsorption of one target compound (EAquariaChemicalTarget) until the medium is full (M11). */
	Chemical
};

/** What a chemical medium takes out of the water (M11). Each medium has one target; it removes nothing else. */
UENUM(BlueprintType)
enum class EAquariaChemicalTarget : uint8
{
	/** Takes up nothing (not a chemical medium, or one from a save made before chemical media acted). */
	None,
	/** Dissolved organics: the tannins and yellowing compounds that tint the water (activated carbon). */
	DissolvedOrganics,
	/** Ammonium, by ion exchange (zeolite). Its load is ammonia nitrogen, mg N. */
	Ammonia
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

	/**
	 * Share of the particulates flowing through that a clean mechanical medium catches (M11; was one
	 * tuning value for every medium). Finer media catch more and clog sooner.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double CaptureEfficiency = DefaultCaptureEfficiency;

	/** Nitrification capacity at full maturity and ideal conditions, mg N per day. Sponges host some too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double BioCapacityMgNPerDay = 0.0;

	/** What a chemical medium takes up (M11). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	EAquariaChemicalTarget ChemicalTarget = EAquariaChemicalTarget::None;

	/** How much of its target a chemical medium holds when full, mg (mg N for ammonia). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double ChemicalCapacity = 0.0;

	/** Share of the target flowing through that a fresh chemical medium takes up; it falls as the medium fills (M11). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media")
	double ChemicalEfficiency = 0.0;

	/** The capture efficiency of mechanical media in saves and code from before M11 (it was FAquariaSimTuning::MechanicalCaptureEfficiency). */
	static constexpr double DefaultCaptureEfficiency = 0.6;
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

	/**
	 * How much the filter's return stirs the surface for each litre it moves (M14; a gameplay
	 * figure): 1 is a return just under the surface, as a canister's nozzle. A hang-on-back's
	 * waterfall stirs it more, a sponge filter's lift tube less. More stirring trades gas faster:
	 * more oxygen in, and more of the plants' CO2 out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double SurfaceAgitation = 1.0;

	/**
	 * Litres of water an air-driven filter (a sponge filter) lifts for each litre of air (M14);
	 * 0 for a filter with its own pump. An air-driven filter flows only while the tank's air pumps
	 * run, up to NominalFlowLph, and its PowerW is 0: the air pump drives it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double AirLiftWaterPerAir = 0.0;

	/**
	 * Hours its own pump runs before its impeller wears out (M16): the pump's condition falls from
	 * 1 to 0 over them (faster while the mechanical media are clogged), its flow falls a little
	 * towards the end, and at 0 the impeller breaks and it stops. 0: it does not wear (an
	 * air-driven filter has no pump of its own).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double PumpLifeHours = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	TArray<FAquariaMediaSlotSpec> MediaSlots;

	/** Bounds for a filter model's values (sanity bounds for content and saves). */
	static constexpr double MaxSurfaceAgitation = 5.0;
	static constexpr double MaxAirLiftWaterPerAir = 10.0;

	bool IsAirDriven() const { return AirLiftWaterPerAir > 0.0; }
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
	double CaptureEfficiency = FAquariaMediaSlotSpec::DefaultCaptureEfficiency;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double BioCapacityMgNPerDay = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	EAquariaChemicalTarget ChemicalTarget = EAquariaChemicalTarget::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double ChemicalCapacity = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Media")
	double ChemicalEfficiency = 0.0;

	/**
	 * What a chemical medium has taken up, mg (mg N for ammonia): it stays in the medium until the
	 * medium is replaced (simplified: a full medium does not release it again).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Media|Chemical")
	double ChemicalLoad = 0.0;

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

	/** True for a chemical medium that takes something up. */
	bool IsActiveChemical() const { return Process == EAquariaFilterProcess::Chemical && ChemicalTarget != EAquariaChemicalTarget::None && ChemicalCapacity > 0.0; }

	/** How full a chemical medium is, 0 (fresh) .. 1 (used up); 0 for other media. */
	double GetChemicalSaturation() const { return IsActiveChemical() ? FMath::Clamp(ChemicalLoad / ChemicalCapacity, 0.0, 1.0) : 0.0; }

	/** Ammonia nitrogen held in the medium (a zeolite's load), mg N. */
	double GetHeldAmmoniaMgN() const { return Process == EAquariaFilterProcess::Chemical && ChemicalTarget == EAquariaChemicalTarget::Ammonia ? ChemicalLoad : 0.0; }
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

	/** See FAquariaFilterModelSpec::SurfaceAgitation (M14). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double SurfaceAgitation = 1.0;

	/** See FAquariaFilterModelSpec::AirLiftWaterPerAir (M14). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double AirLiftWaterPerAir = 0.0;

	/**
	 * The air an air-driven filter got on the last step, L/h (M14): the tank's running air pumps'
	 * airflow, shared equally among its air-driven filters. 0 for a filter with its own pump.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Filter")
	double DrivingAirLph = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bPowered = true;

	/** See FAquariaFilterModelSpec::PumpLifeHours (M16). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	double PumpLifeHours = 0.0;

	/**
	 * Pump health, 0 (failed: the impeller broke) .. 1 (new). The flow falls with it
	 * (AquariaWear::GetWornPumpFactor); it wears while the filter runs on its own pump (M16).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	double PumpCondition = 1.0;

	/** At 0. A condition that is not a number counts as new, as the step's correction makes it (M16). */
	bool HasPumpFailed() const { return FMath::IsFinite(PumpCondition) && PumpCondition <= 0.0; }

	/** Effective flow computed on the last simulation step, L/h. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Filter")
	double CurrentFlowLph = 0.0;

	/** Electrical energy used while powered, Wh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Filter")
	double EnergyUsedWh = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	TArray<FAquariaMediaSlotState> MediaSlots;

	bool IsAirDriven() const { return AirLiftWaterPerAir > 0.0; }
};
