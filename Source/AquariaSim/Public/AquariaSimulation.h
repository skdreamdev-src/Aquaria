#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "AquariaSimClock.h"
#include "AquariaSimTuning.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "AquariaSimulation.generated.h"

/**
 * Runs every registered tank from one fixed-step clock: the whole simulation of a game world,
 * with no engine world involved. The game's world subsystem owns one and feeds it real frame
 * time; tests drive it directly.
 *
 * Tanks are keyed by their stable TankId and simulated independently of each other.
 * Pointers returned by the Find functions stay valid only until a tank is added or removed;
 * do not keep them.
 */
USTRUCT()
struct AQUARIASIM_API FAquariaSimulation
{
	GENERATED_BODY()

	/** Fixed-step clock shared by all tanks (time scale, pause, catch-up limits). */
	UPROPERTY()
	FAquariaSimClock Clock;

	/** Balancing values used for every step and player action. */
	UPROPERTY()
	FAquariaSimTuning Tuning;

	/** Where water readings become a concern (the water-quality bands). Not used by the steps yet. */
	UPROPERTY()
	FAquariaWaterGuidance Guidance;

	/** Registers a tank. Returns false, and changes nothing, if its id is invalid or already registered. */
	bool AddTank(FAquariaTankState&& Tank);

	/**
	 * Returns the registered tank with this id. If there is none, registers the state MakeInitial
	 * builds (its TankId must equal TankId) and sets bOutAdded. Returns nullptr if TankId is
	 * invalid or the built state has another id.
	 */
	const FAquariaTankState* FindOrAddTank(const FGuid& TankId, TFunctionRef<FAquariaTankState()> MakeInitial, bool& bOutAdded);

	/** Removes a tank. Returns false if it was not registered. */
	bool RemoveTank(const FGuid& TankId);

	/**
	 * Replaces the whole state of a registered tank (loading a save), and forgets its last step
	 * report, which described the old state. Returns false, changing nothing, if the id is
	 * invalid or not registered.
	 */
	bool ReplaceTank(FAquariaTankState&& Tank);

	const FAquariaTankState* FindTank(const FGuid& TankId) const;
	bool ContainsTank(const FGuid& TankId) const;
	int32 GetTankCount() const;

	/** Ids of all registered tanks, sorted (a stable order for display and iteration). */
	TArray<FGuid> GetTankIds() const;

	/**
	 * Converts a real frame delta into fixed steps (see FAquariaSimClock::Advance) and simulates
	 * them for every tank. Returns the number of steps run: 0 while paused.
	 */
	int32 AdvanceRealTime(double RealDeltaSeconds);

	/** Simulates exactly Steps fixed steps for every tank, even while paused (tests, fast-forward). */
	void RunSteps(int32 Steps);

	/**
	 * Feeds one tank (see FAquariaTankSimulator::Feed); OutResult receives the outcome.
	 * Returns false, with an empty result, if the tank is not registered.
	 */
	bool FeedTank(const FGuid& TankId, double FoodMg, FAquariaFeedResult& OutResult);

	/**
	 * Replaces Fraction (0..1) of one tank's water (see FAquariaTankSimulator::ApplyWaterChange).
	 * Returns false, changing nothing, if the tank is not registered or Fraction is not within
	 * (0, 1].
	 */
	bool ChangeTankWater(const FGuid& TankId, double Fraction);

	/**
	 * Cleans or replaces one filter medium of a tank (see FAquariaTankSimulator::CleanMedia).
	 * Returns false, changing nothing, if the tank, filter or slot is not found.
	 */
	bool CleanTankMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/** What happened to a tank during the most recent AdvanceRealTime or RunSteps call that ran steps. */
	const FAquariaStepReport* FindLastReport(const FGuid& TankId) const;

private:
	UPROPERTY()
	TMap<FGuid, FAquariaTankState> Tanks;

	/** Diagnostics only: rebuilt by every call that runs steps, never saved. */
	TMap<FGuid, FAquariaStepReport> LastReports;
};
