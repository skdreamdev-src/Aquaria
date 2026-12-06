#pragma once

#include "CoreMinimal.h"
#include "AquariaEconomy.h"
#include "AquariaObjectiveState.generated.h"

/**
 * What an objective asks of a tank (M19). Each kind is a generic condition on the simulation's
 * state, set by its spec's values; content (Data/objectives.json) names, words and parameterizes
 * them. AquariaObjectives checks them.
 */
UENUM(BlueprintType)
enum class EAquariaObjectiveKind : uint8
{
	/** The water's chemistry band Safe for HoldHours without a break. */
	SteadyWater,
	/** Every filter's bacteria at MinBioMaturity or more, with ammonia and nitrite Safe, for HoldHours. */
	NitrogenCycle,
	/** A species that needs a group (SocialGroupMinimum 2 or more) kept with at least its group, each of its fish at MinHealth or more, for HoldHours. */
	SchoolKept,
	/** MinPlants plants at MinPlantFullness or more and MinSpecies species of living fish, with the water Safe, for HoldHours. */
	PlantedCommunity,
	/** Clear water (clarity Safe) with every filter's bacteria at MinBioMaturity or more, for HoldHours. */
	ClearWater,
	/**
	 * A filter's mechanical media clogged to ClogLoadFraction or more, then cleaned to
	 * CleanLoadFraction or less with that filter's bacteria still at MinBioMaturity or more.
	 */
	ClearedClog,
	/** Days finished days in a row of this tank, each with care at MinCare or more (counted from when the objective opens). */
	CareDays,
	/** The reputation at MinReputation or more. */
	Reputation
};

/**
 * One objective's condition and reward, as the simulation needs it (M19): copied from content
 * (UAquariaObjectiveDefinition) by the game. Only the values its Kind uses matter; the others
 * stay at their defaults. Validated by AquariaObjectives::ValidateSpec.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaObjectiveSpec
{
	GENERATED_BODY()

	/** Stable id, "objective.<name>". Saves refer to objectives by it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	EAquariaObjectiveKind Kind = EAquariaObjectiveKind::SteadyWater;

	/** Objectives that must be complete before this one counts (ids). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	TArray<FName> Requires;

	/** How long the condition must hold without a break, game hours (the held kinds; 0 = at once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double HoldHours = 0.0;

	/** The least biological maturity of the filters' bacteria, 0..1 (NitrogenCycle, ClearWater, ClearedClog). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double MinBioMaturity = 0.0;

	/** The least health of each fish of the group, 0..1 (SchoolKept). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double MinHealth = 0.0;

	/** Plants needed (PlantedCommunity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	int32 MinPlants = 0;

	/** How grown each of those plants must be, 0..1 of full-grown (PlantedCommunity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double MinPlantFullness = 0.0;

	/** Species of living fish needed (PlantedCommunity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	int32 MinSpecies = 0;

	/** Mechanical load that counts as clogged, 0..1 (ClearedClog). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double ClogLoadFraction = 0.0;

	/** Mechanical load that counts as cleaned, 0..1, below ClogLoadFraction (ClearedClog). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double CleanLoadFraction = 0.0;

	/** Finished days in a row needed (CareDays), 1..AquariaObjectives::MaxDays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	int32 Days = 0;

	/** The least care of each of those days, 0..1 (CareDays). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double MinCare = 0.0;

	/** The reputation needed, 0..100 (Reputation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double MinReputation = 0.0;

	/** Coins paid when it is completed, whole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	int32 RewardCoins = 0;

	/** Reputation added when it is completed (clamped to the reputation's range). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	double RewardReputation = 0.0;

	/** The reward's record in the finance panel ("Objective: ..."). Shown as written. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Objective")
	FString RewardLabel;
};

/**
 * A tank's progress toward one objective that is not complete yet (M19), saved with the tank:
 * how long its condition has held without a break, and for ClearedClog the clogged filter it
 * waits to see cleaned.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaObjectiveStreak
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	FName ObjectiveId;

	/** Game time the condition has held without a break, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	double HeldSeconds = 0.0;

	/** ClearedClog: the filter seen clogged, waiting to be cleaned (invalid while none is). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	FGuid ClogFilterId;

	/** CareDays: the tank's finished days in a row with enough care, counted since the objective opened. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	int32 DaysInRow = 0;
};

/** One objective completed (M19): when, in which tank, and what it paid. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaObjectiveCompletion
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	FName ObjectiveId;

	/** The tank that completed it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	FGuid TankId;

	/** That tank's game time when it was completed, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	double SimSeconds = 0.0;

	/** The game day it was completed on, 1 on the first. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	int32 Day = 1;

	/** Coins it paid. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	double RewardCoins = 0.0;

	/** Reputation it added (after clamping). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	double RewardReputation = 0.0;
};

/**
 * The player's progression (M19): the objectives completed, in the order they were, and the
 * highest reputation reached (M20). Unlocks follow both (AquariaUnlocks). Saved at the save's root.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaProgressionState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	TArray<FAquariaObjectiveCompletion> Completed;

	/**
	 * The highest reputation the player has reached, 0..MaxReputation (M20): the host raises it after
	 * every step (AquariaUnlocks::NoteReputation). It never falls, so unlocks it gave stay.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Objective")
	double PeakReputation = AquariaEconomy::StartingReputation;

	const FAquariaObjectiveCompletion* FindCompleted(FName ObjectiveId) const
	{
		return Completed.FindByPredicate([ObjectiveId](const FAquariaObjectiveCompletion& Entry) { return Entry.ObjectiveId == ObjectiveId; });
	}

	bool IsCompleted(FName ObjectiveId) const { return FindCompleted(ObjectiveId) != nullptr; }
};
