#pragma once

#include "CoreMinimal.h"
#include "AquariaSimTuning.generated.h"

/**
 * Every tunable simulation value, in one place.
 *
 * Unless a comment says "factual" or "approximate", values are BALANCING PLACEHOLDERS chosen
 * for readable, teachable gameplay, not husbandry guidance. Units are in the property names.
 * See Docs/SIMULATION_MODEL.md for how each value is used.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaSimTuning
{
	GENERATED_BODY()

	// ---------------------------------------------------------------- Food and fish
	/** Nitrogen in dry fish food, mg N per mg (approximate: ~45% protein x 16% N). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FoodNitrogenFraction = 0.07;

	/** Share of uneaten food dry mass that does not decompose (stays as inert particulates). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FoodInertFraction = 0.15;

	/** Feces dry mass as a share of eaten food dry mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FecesDryMassFraction = 0.25;

	/** Share of feces dry mass that does not decompose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FecesInertFraction = 0.4;

	/** Share of eaten nitrogen retained in fish tissue (leaves the water system). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double AssimilatedNitrogenFraction = 0.30;

	/** Share of eaten nitrogen egested in feces. The rest is excreted as ammonia. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double FecalNitrogenFraction = 0.15;

	/** Time constant for releasing excreted nitrogen after a meal, hours. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double ExcretionTimeConstantHours = 6.0;

	/** Ammonia excreted even without food (body turnover), mg N per gram of fish per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double BasalExcretionMgNPerGramPerDay = 0.05;

	/** Dry food a fully hungry fish eats per day, as a share of its body mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double DailyRationFractionOfBodyMass = 0.02;

	/** Hunger gained per day without food (0 = full, 1 = fully hungry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double HungerRisePerDay = 1.0;

	/** Fish respiration, mg O2 per gram of fish per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double FishOxygenUseMgPerGramPerHour = 0.3;

	// ---------------------------------------------------------------- Decomposition
	/** Decomposition rate of degradable particulates (in water and trapped in filters), per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Decomposition")
	double OrganicDecayPerDay = 0.2;

	/** Oxygen used by decomposition, mg O2 per mg of degradable dry mass decomposed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Decomposition")
	double DecayOxygenUseMgPerMg = 1.0;

	// ---------------------------------------------------------------- Mechanical filtration
	/** Share of particulates passing through a clean mechanical medium that it captures. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double MechanicalCaptureEfficiency = 0.6;

	/** Capture efficiency lost at full debris load (0.5 = a full medium captures half as well). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double CloggedCaptureEfficiencyLoss = 0.5;

	/** Flow lost at full mechanical debris load (0.9 = 90% of flow lost). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double MaxCloggingFlowLoss = 0.9;

	/** Shape of the clogging curve: flow loss = MaxCloggingFlowLoss x load^exponent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double CloggingFlowExponent = 1.5;

	// ---------------------------------------------------------------- Biological filtration
	/** Ammonia concentration giving half the maximum nitrification rate, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double AmmoniaHalfSaturationMgNPerL = 0.15;

	/** Nitrite concentration giving half the maximum nitrite-oxidation rate, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitriteHalfSaturationMgNPerL = 0.15;

	/** Dissolved oxygen giving half the maximum nitrification rate, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double OxygenHalfSaturationMgPerL = 0.5;

	/** Growth rate of ammonia-oxidizing bacteria at ideal conditions, per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double AobGrowthPerDay = 0.25;

	/** Growth rate of nitrite-oxidizing bacteria at ideal conditions, per day (slower: nitrite peaks later). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NobGrowthPerDay = 0.18;

	/** Background seed population that lets brand-new media start maturing (maturity units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double MaturitySeed = 0.02;

	/** Maturity lost per day when bacteria lack food or flow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double StarvationDecayPerDay = 0.01;

	/** Temperature at which the temperature factor is 1, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationReferenceTemperatureC = 25.0;

	/** Rate multiplier per degC away from the reference (1.07 ~ doubling per 10 degC). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationTemperatureCoefficient = 1.07;

	/** pH at and above which nitrification is not pH-limited. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationOptimalPhMin = 7.0;

	/** pH at and below which nitrification runs at NitrificationLowPhFactor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationInhibitedPh = 6.0;

	/** Rate multiplier at or below NitrificationInhibitedPh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationLowPhFactor = 0.1;

	// ---------------------------------------------------------------- Maintenance
	/** Debris removed by rinsing a medium in old tank water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double GentleRinseDebrisRemoved = 0.8;

	/** Bacterial maturity lost by rinsing a medium in old tank water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double GentleRinseBacteriaLoss = 0.1;

	/** Debris removed by rinsing a medium under tap water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double TapWaterRinseDebrisRemoved = 0.95;

	/** Bacterial maturity lost by rinsing a medium under (chlorinated) tap water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double TapWaterRinseBacteriaLoss = 0.6;

	/** Nitrate in replacement water used for water changes, mg N/L (scenario-dependent; tap water can contain nitrate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double SourceWaterNitrateMgNPerL = 0.0;

	// ---------------------------------------------------------------- Oxygen and clarity
	/** Surface gas exchange with still water, per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double BaseReaerationPerHour = 0.05;

	/** Extra gas exchange per tank turnover per hour of filter flow (surface agitation), per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double FlowReaerationPerTurnover = 0.1;

	/** Suspended-solids concentration that lowers clarity to ~37%, mg/L: clarity = 100 x exp(-solids / scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clarity")
	double ClaritySolidsScaleMgPerL = 5.0;

	/** Returns true when every value is usable; otherwise appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;
};
