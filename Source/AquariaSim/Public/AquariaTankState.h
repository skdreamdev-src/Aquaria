#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.h"
#include "AquariaFishState.h"
#include "AquariaScapeState.h"
#include "AquariaWaterState.h"
#include "AquariaTankState.generated.h"

/**
 * Running record of nitrogen entering and leaving a tank's system (water, filter debris and
 * fish pending excretion). Makes mass balance checkable: the change in system nitrogen always
 * equals GetNetAddedMgN() over the same period.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaNitrogenLedger
{
	GENERATED_BODY()

	/** Source: nitrogen in all food added. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double AddedAsFoodMgN = 0.0;

	/** Source: basal ammonia excretion from fish body turnover. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double BasalExcretionMgN = 0.0;

	/** Source: nitrogen in replacement water used for water changes. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double AddedBySourceWaterMgN = 0.0;

	/** Sink: eaten nitrogen retained in fish tissue. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RetainedByFishMgN = 0.0;

	/** Sink: nitrogen removed with old water during water changes. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RemovedByWaterChangeMgN = 0.0;

	/** Sink: nitrogen in debris discarded while cleaning or replacing media. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RemovedByMaintenanceMgN = 0.0;

	/** Diagnostics: nitrogen created by clamping invalid (negative) values. Should stay 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double SanitizeCorrectionMgN = 0.0;

	double GetNetAddedMgN() const
	{
		return AddedAsFoodMgN + BasalExcretionMgN + AddedBySourceWaterMgN + SanitizeCorrectionMgN
			- RetainedByFishMgN - RemovedByWaterChangeMgN - RemovedByMaintenanceMgN;
	}
};

/** Complete simulation state of one aquarium. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaTankState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tank")
	FGuid TankId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	FAquariaWaterState Water;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaFishState> Fish;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaFilterState> Filters;

	/** The aquascape: placed rocks, driftwood, plants and decorations. Not simulated yet (plants: Phase 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaScapeItemState> ScapeItems;

	/**
	 * True while the aquascape has not been set for this state: a save made before aquascapes were
	 * saved (layout version 1) loads with this set and no items. The tank that takes the state
	 * fills the aquascape from its setup, which is what such a tank showed then.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	bool bScapeFromSetup = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	FAquariaNitrogenLedger Ledger;

	/** Game time simulated for this tank, seconds. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	double SimTimeSeconds = 0.0;

	/** Diagnostics: number of invalid values corrected by validation. Should stay 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	int32 InvalidValueCorrections = 0;

	/** Nitrogen in the tank system: water + trapped filter debris + fish pending excretion, mg N. */
	double GetSystemNitrogenMgN() const;

	FAquariaFilterState* FindFilter(const FGuid& FilterId);
	const FAquariaFilterState* FindFilter(const FGuid& FilterId) const;

	const FAquariaScapeItemState* FindScapeItem(const FGuid& ItemId) const
	{
		return ScapeItems.FindByPredicate([&ItemId](const FAquariaScapeItemState& Item) { return Item.ItemId == ItemId; });
	}
};

/**
 * What happened during one or more simulation steps, for player-facing explanations
 * ("ammonia rose because...") and for tests. Amounts are totals over the period.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaStepReport
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AmmoniaExcretedMgN = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AmmoniaFromDecayMgN = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AmmoniaOxidizedMgN = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double NitriteOxidizedMgN = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double SolidsCapturedMg = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double DegradableDecayedMg = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double OxygenConsumedMg = 0.0;

	/** Net oxygen gained from surface gas exchange (negative if the water was supersaturated). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double OxygenExchangedMg = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	int32 Steps = 0;

	void Accumulate(const FAquariaStepReport& Other);
};

/** What one fish ate in a feeding. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFishMeal
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	FGuid FishId;

	/** Dry mass eaten, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double EatenMg = 0.0;
};

/**
 * Outcome of one feeding, decided by the simulation: who ate how much, and how much food was
 * left over (which became suspended particulates). Presentation shows this outcome (in whole
 * pellets, see Docs/SIMULATION_MODEL.md section 6.1) and never changes it.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFeedResult
{
	GENERATED_BODY()

	/** Food added, mg dry mass. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double FoodMg = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double EatenMg = 0.0;

	/** Food nobody ate; it is now suspended waste in the water, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double UneatenMg = 0.0;

	/** One entry for each fish that ate, in tank order. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	TArray<FAquariaFishMeal> Meals;
};
