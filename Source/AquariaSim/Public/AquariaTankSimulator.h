#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.h"
#include "AquariaTankState.h"

struct FAquariaSimTuning;

/**
 * Deterministic tank simulation: pure functions over FAquariaTankState.
 *
 * Step() advances one fixed step; the same state, tuning and step size always give the same
 * result, regardless of frame rate (drive it from FAquariaSimClock). Player actions (feeding,
 * water changes, media cleaning) are applied immediately through the action functions.
 * Model, equations and simplifications: Docs/SIMULATION_MODEL.md.
 */
struct AQUARIASIM_API FAquariaTankSimulator
{
	/** A new tank with clean, oxygen-saturated water. */
	static FAquariaTankState MakeTank(const FGuid& TankId, double VolumeL, double TemperatureC, double Ph);

	/**
	 * Installs a filter built from a model definition. An invalid FilterId gets a new random id.
	 * Media slot ids are derived from the filter id (see AquariaIds::Derive).
	 * The returned reference is valid until Filters changes.
	 */
	static FAquariaFilterState& InstallFilter(FAquariaTankState& Tank, const FAquariaFilterModelSpec& Model, const FGuid& FilterId);

	/** Adds a fish. The returned reference is valid until Fish changes. */
	static FAquariaFishState& AddFish(FAquariaTankState& Tank, const FGuid& FishId, FName SpeciesId, double BodyMassG, double Hunger);

	/** Advances the tank by one fixed step of DtSeconds game time and reports what happened. */
	static FAquariaStepReport Step(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double DtSeconds);

	/**
	 * Sets the bacterial maturity (0..1) of every medium that can host bacteria
	 * (BioCapacityMgNPerDay > 0). Used for starting conditions such as an established filter.
	 */
	static void SetBacterialMaturity(FAquariaFilterState& Filter, double AobMaturity, double NobMaturity);

	/**
	 * Adds food. Hungry fish eat in proportion to their appetite; uneaten food becomes suspended
	 * particulates that decompose into ammonia. Returns the dry mass eaten, mg. OutResult, when
	 * given, receives the full outcome (what each fish ate and what was left over).
	 */
	static double Feed(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double FoodMg, FAquariaFeedResult* OutResult = nullptr);

	/** Food the tank's fish eat in a day when fully hungry (sum of their daily rations), mg. */
	static double GetDailyRationMg(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/** Replaces Fraction (0..1) of the water with nitrogen-poor, oxygen-saturated source water at tank temperature. */
	static void ApplyWaterChange(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Fraction);

	/** Cleans or replaces one medium. Returns false if the filter or slot does not exist. */
	static bool CleanMedia(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/** Water clarity for display, 0..100 %, from suspended solids only (not dissolved chemistry). */
	static double GetClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);
};
