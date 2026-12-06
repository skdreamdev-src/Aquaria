#pragma once

#include "CoreMinimal.h"
#include "AquariaSpeciesSpec.h"
#include "AquariaWaterGuidance.generated.h"

struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterState;

/**
 * How a water reading compares with what the fish need. A higher value is worse, so the worst of
 * several bands is their maximum. Unknown means the reading could not be judged (not a number).
 */
UENUM(BlueprintType)
enum class EAquariaWaterBand : uint8
{
	Unknown,
	/** Within the safe band. */
	Safe,
	/** Outside the target, not yet harmful: worth acting on soon. */
	Caution,
	/** Harmful to fish: act now. */
	Danger
};

/**
 * Where water readings become a concern: the thresholds behind the water-quality panel's
 * Safe/Caution/Danger bands (and, later, fish stress). Simplified gameplay assumptions loosely
 * based on common freshwater husbandry guidance, not veterinary limits; see
 * Docs/SIMULATION_MODEL.md section 8.
 *
 * Dissolved compounds are compared in the units aquarium test kits show: total ammonia as NH3,
 * nitrite as NO2 and nitrate as NO3, in mg/L. The simulation stores nitrogen masses; convert with
 * AquariaUnits (GetAmmoniaMgPerL below does it).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaWaterGuidance
{
	GENERATED_BODY()

	/** Total ammonia (as NH3) at which the band becomes Caution, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double AmmoniaCautionMgPerL = 0.25;

	/** Total ammonia (as NH3) at which the band becomes Danger, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double AmmoniaDangerMgPerL = 1.0;

	/** Nitrite (as NO2) at which the band becomes Caution, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double NitriteCautionMgPerL = 0.25;

	/** Nitrite (as NO2) at which the band becomes Danger, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double NitriteDangerMgPerL = 1.0;

	/** Nitrate (as NO3) at which the band becomes Caution, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double NitrateCautionMgPerL = 40.0;

	/** Nitrate (as NO3) at which the band becomes Danger, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nitrogen")
	double NitrateDangerMgPerL = 80.0;

	/** Dissolved oxygen below which the band becomes Caution, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double OxygenCautionMgPerL = 5.0;

	/** Dissolved oxygen below which the band becomes Danger, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double OxygenDangerMgPerL = 3.0;

	/**
	 * Carbonate hardness below which the band becomes Caution, dKH: little buffer is left, so acid
	 * from the filter's bacteria starts to pull the pH down (M10). KH does not harm fish itself.
	 * Set for the soft-water slice tank, which starts at 1 dKH and is topped up by water changes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buffering")
	double KhCautionDkh = 0.5;

	/** Carbonate hardness below which the band becomes Danger, dKH: the buffer is nearly gone and the pH can crash within days. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buffering")
	double KhDangerDkh = 0.25;

	/** How far outside a species' tolerated temperature range the band is Caution before it becomes Danger, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ranges")
	double TemperatureMarginC = 2.0;

	/** How far outside a species' tolerated pH range the band is Caution before it becomes Danger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ranges")
	double PhMargin = 0.5;

	/** Temperature range used when the tank holds no fish, degC (a general tropical community range). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ranges")
	FAquariaToleranceRange DefaultTemperatureC = FAquariaToleranceRange(22.0, 28.0, 25.0);

	/** pH range used when the tank holds no fish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ranges")
	FAquariaToleranceRange DefaultPh = FAquariaToleranceRange(6.5, 8.0, 7.2);

	/** Clarity below which the water looks hazy (Caution), percent. Clarity is appearance, never Danger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clarity")
	double ClarityHazyPercent = 85.0;

	/** Returns true when every value is usable; otherwise appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

	/** Higher is worse: Safe below Caution, Caution below Danger, Danger from Danger up. */
	static EAquariaWaterBand RateAbove(double Value, double Caution, double Danger);

	/** Lower is worse: Safe at or above Caution, Caution at or above Danger, Danger below Danger. */
	static EAquariaWaterBand RateBelow(double Value, double Caution, double Danger);

	/** Safe within Range (inclusive), Caution up to Margin outside it, Danger beyond. */
	static EAquariaWaterBand RateInRange(double Value, const FAquariaToleranceRange& Range, double Margin);

	/** The worse of two bands. */
	static EAquariaWaterBand Worst(EAquariaWaterBand A, EAquariaWaterBand B);

	/** Total ammonia, nitrite and nitrate in test-kit units (as NH3, NO2, NO3), mg/L. */
	static double GetAmmoniaMgPerL(const FAquariaWaterState& Water);
	static double GetNitriteMgPerL(const FAquariaWaterState& Water);
	static double GetNitrateMgPerL(const FAquariaWaterState& Water);

	/**
	 * KH as a test kit reads it, dKH: acid water can hold a slightly negative alkalinity (more
	 * strong acid than buffer), which reads 0. Not-a-number stays not-a-number.
	 */
	static double GetTestKitKhDkh(const FAquariaWaterState& Water);
};

/** Every water reading of a tank judged against the guidance and the species it holds. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaWaterAssessment
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Temperature = EAquariaWaterBand::Unknown;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Ph = EAquariaWaterBand::Unknown;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Ammonia = EAquariaWaterBand::Unknown;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Nitrite = EAquariaWaterBand::Unknown;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Nitrate = EAquariaWaterBand::Unknown;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Oxygen = EAquariaWaterBand::Unknown;

	/** Carbonate hardness: how much buffer is left against the pH falling (M10). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Kh = EAquariaWaterBand::Unknown;

	/** Appearance only (Safe or Caution); not part of Chemistry. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Clarity = EAquariaWaterBand::Unknown;

	/**
	 * The worst of the chemical readings and temperature: what the water means for the fish.
	 * KH counts although it harms no fish itself: once it runs out, the pH crashes.
	 * Clarity is left out on purpose: clear water can still be toxic, and cloudy water need not be.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Assessment")
	EAquariaWaterBand Chemistry = EAquariaWaterBand::Unknown;

	/**
	 * Judges Water. Temperature and pH are rated against every species in Species (the worst
	 * species decides), or against the guidance's default ranges when Species is empty; null
	 * entries are skipped.
	 */
	static FAquariaWaterAssessment Assess(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning,
		const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species);

	/**
	 * Judges a tank's water as the water panel does: temperature and pH against the species with
	 * living fish in the tank (the species table keeps species whose fish have all died), or the
	 * default ranges when it has none. The economy (M17) and objectives (M19) score it so.
	 */
	static FAquariaWaterAssessment AssessTank(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance);

	/** A temperature rated as Assess rates it: against every species (the worst decides), or the default range without species. */
	static EAquariaWaterBand RateTemperature(double TemperatureC, const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species);

	/** A pH rated as Assess rates it. */
	static EAquariaWaterBand RatePh(double Ph, const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species);

	/** A clarity percentage rated as Assess rates it: Caution below the hazy threshold, never Danger. */
	static EAquariaWaterBand RateClarity(double ClarityPercent, const FAquariaWaterGuidance& Guidance);
};
