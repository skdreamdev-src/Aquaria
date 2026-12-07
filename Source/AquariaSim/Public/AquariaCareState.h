#pragma once

#include "CoreMinimal.h"
#include "AquariaCareState.generated.h"

/**
 * How well a tank is being kept over the game day in progress (M17): the time-weighted sums of
 * its step scores, from which the day's care and income are worked out when the day ends
 * (AquariaEconomy). Saved with the tank, so a save in the middle of a day keeps its tally.
 *
 * Only the time the tank holds living fish is scored (M23, StockedSeconds): an empty tank, such
 * as a new one cycling, neither earns nor moves the reputation. A day on which fish died is scored
 * to its end, the empty tank at 0, so losing every fish costs that day's care.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaCareTally
{
	GENERATED_BODY()

	/** The game day it tallies, 1 on the first (AquariaUnits::DayNumber). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	int32 Day = 1;

	/** Game time sampled so far this day, s (at most a day). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double SampledSeconds = 0.0;

	/** Of SampledSeconds, the game time scored, s (M23): while the tank held living fish, and after a death that day. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double StockedSeconds = 0.0;

	/** Sum of the water score (0..1) times each stocked step's length, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double WaterScoreSeconds = 0.0;

	/** Sum of the fish score (0..1) times each stocked step's length, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double FishScoreSeconds = 0.0;

	/** Fish that died this day. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	int32 Deaths = 0;

	/** The day's average water score so far over its stocked time, 0..1 (0 before any). */
	double GetWaterScore() const { return StockedSeconds > 0.0 ? FMath::Clamp(WaterScoreSeconds / StockedSeconds, 0.0, 1.0) : 0.0; }

	/** The day's average fish score so far over its stocked time, 0..1 (0 before any). */
	double GetFishScore() const { return StockedSeconds > 0.0 ? FMath::Clamp(FishScoreSeconds / StockedSeconds, 0.0, 1.0) : 0.0; }

	/** Whether the tank has held living fish this day (M23). */
	bool IsStocked() const { return StockedSeconds > 0.0; }
};

/** One tank's finished game day (M17): how it was kept, and what it paid. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaCareDay
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	FGuid TankId;

	/** The game day, 1 on the first. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	int32 Day = 1;

	/** Game time the day was kept for, s: less than a day for the first, which starts in the morning. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double SampledSeconds = 0.0;

	/** Of SampledSeconds, the time the tank held living fish, s (M23). Only that time paid and moved the reputation. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double StockedSeconds = 0.0;

	/** The day's average water score over its stocked time, 0..1. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double WaterScore = 0.0;

	/** The day's average fish score over its stocked time, 0..1. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double FishScore = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	int32 Deaths = 0;

	/** Water score x fish score, less AquariaEconomy::DeathPenaltyShare a death, 0..1. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double Care = 0.0;

	/** The reputation's multiplier on the day's income (AquariaEconomy::GetReputationFactor). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double ReputationFactor = 1.0;

	/** Coins the day paid. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double Income = 0.0;
};
