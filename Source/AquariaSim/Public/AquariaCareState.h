#pragma once

#include "CoreMinimal.h"
#include "AquariaCareState.generated.h"

/**
 * How well a tank is being kept over the game day in progress (M17): the time-weighted sums of
 * its step scores, from which the day's care and income are worked out when the day ends
 * (AquariaEconomy). Saved with the tank, so a save in the middle of a day keeps its tally.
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

	/** Sum of the water score (0..1) times each step's length, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double WaterScoreSeconds = 0.0;

	/** Sum of the fish score (0..1) times each step's length, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double FishScoreSeconds = 0.0;

	/** Fish that died this day. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	int32 Deaths = 0;

	/** The day's average water score so far, 0..1 (0 before any sample). */
	double GetWaterScore() const { return SampledSeconds > 0.0 ? FMath::Clamp(WaterScoreSeconds / SampledSeconds, 0.0, 1.0) : 0.0; }

	/** The day's average fish score so far, 0..1 (0 before any sample). */
	double GetFishScore() const { return SampledSeconds > 0.0 ? FMath::Clamp(FishScoreSeconds / SampledSeconds, 0.0, 1.0) : 0.0; }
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

	/** The day's average water score, 0..1. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Care")
	double WaterScore = 0.0;

	/** The day's average fish score, 0..1. */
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
