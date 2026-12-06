#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.generated.h"

/** Limits on a tank's fish (M21). */
namespace AquariaFishLimits
{
	/**
	 * The most fish, living and dead, a tank holds: as many as its fish school draws
	 * (the fish school's MaxFish). Buying fish stops here.
	 */
	inline constexpr int32 MaxFishPerTank = 64;
}

/** What stresses a fish (FAquariaFishHealth::EvaluateStressors). */
UENUM(BlueprintType)
enum class EAquariaStressor : uint8
{
	None,
	Ammonia,
	Nitrite,
	Nitrate,
	Oxygen,
	Temperature,
	Ph,
	Hunger,
	/** Fewer of its kind than the species needs. */
	Group,
	/** Aggressive tankmates. */
	Tankmates
};

/**
 * Simulation state of one individual fish: needs, waste, stress and health (movement is
 * presentation). Species values come from the tank's species table (FAquariaTankState::Species).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFishState
{
	GENERATED_BODY()

	/** Stable identity for saves and UI. Never use the array index as identity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FGuid FishId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FName SpeciesId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double BodyMassG = 2.0;

	/** 0 = full, 1 = fully hungry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double Hunger = 0.5;

	/** Nitrogen from recent meals not yet excreted as ammonia, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double PendingExcretionMgN = 0.0;

	/** 0 = calm .. 1 = extreme stress. Moves toward what its stressors add up to (M9). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double Stress = 0.0;

	/** 1 = healthy .. 0 = dead. Falls under high stress, recovers under low stress (M9). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double Health = 1.0;

	/**
	 * What is harming it (M9): the main stressor at the last step whose stressors alone added up to
	 * harmful stress (FishStressHarmThreshold), kept while its stress eases from there and still
	 * harms, None once its stress is below the threshold. Stress lags its stressors, so a fish can
	 * die after its water is fixed: this, not the stressors of that moment, is its cause of death.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	EAquariaStressor HarmCause = EAquariaStressor::None;
};

/**
 * A fish that died and is still in the tank: its body rots on the substrate, releasing its
 * nitrogen as ammonia, until the player removes it or it has rotted away (M9).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaDeadFish
{
	GENERATED_BODY()

	/** The fish's id while it lived (presentation keeps showing it where it died). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FGuid FishId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FName SpeciesId;

	/** Its body mass when it died, g. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	double BodyMassG = 0.0;

	/** Organic dry mass still to rot, mg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double RemainingMg = 0.0;

	/** Nitrogen still in the body, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double NitrogenMgN = 0.0;

	/** When it died, game seconds of the tank's simulated time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	double DiedAtSimSeconds = 0.0;

	/** What stressed it most when it died. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	EAquariaStressor Cause = EAquariaStressor::None;
};
