#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "AquariaEconomy.h"
#include "AquariaObjectiveState.h"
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

	/** Where water readings become a concern (the water-quality bands). The steps use it to score each tank's care (M17). */
	UPROPERTY()
	FAquariaWaterGuidance Guidance;

	/**
	 * The player's coins and reputation (M17), shared by all tanks. RunSteps tallies each tank's
	 * care and pays each game day as it ends (AquariaEconomy); the day is in the step report.
	 */
	UPROPERTY()
	FAquariaEconomyState Economy;

	/**
	 * The player's progression (M19): the objectives completed, shared by all tanks. RunSteps
	 * steps the objectives after paying the day (AquariaObjectives); completions are in the step
	 * report.
	 */
	UPROPERTY()
	FAquariaProgressionState Progression;

	/**
	 * Sets the objectives the steps check, in order (from content; not saved). Refuses, keeping
	 * the current ones and logging why, specs that are not valid together
	 * (AquariaObjectives::ValidateSpecs).
	 */
	bool SetObjectives(TArray<FAquariaObjectiveSpec> Specs);

	const TArray<FAquariaObjectiveSpec>& GetObjectives() const { return Objectives; }

	/**
	 * Pays for an action (M18): runs Action only if the funds cover Charge, and takes the coins
	 * (AquariaEconomy::Spend, at the charge's tank's game time) only if Action returns true. An
	 * invalid charge, or one for a tank that is not registered, runs nothing.
	 */
	EAquariaPurchaseResult Buy(const FAquariaCharge& Charge, TFunctionRef<bool()> Action);

	/**
	 * Buys a new tank (M23): registers NewTank and takes Charge (at the new tank's game time) only
	 * if the funds cover it. The charge must be for the new tank (Charge.TankId == NewTank.TankId),
	 * which must not be registered yet and must be a valid state. Refused tanks change nothing.
	 */
	EAquariaPurchaseResult BuyTank(const FAquariaCharge& Charge, FAquariaTankState&& NewTank);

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
	 * Doses one tank's water with buffer (FAquariaTankSimulator::AddBuffer). Returns the KH added,
	 * dKH: 0 when its KH is already at the limit, INDEX_NONE for an unknown tank.
	 */
	double AddTankBuffer(const FGuid& TankId);

	/**
	 * Cleans or replaces one filter medium of a tank (see FAquariaTankSimulator::CleanMedia).
	 * Returns false, changing nothing, if the tank, filter or slot is not found.
	 */
	bool CleanTankMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/**
	 * Puts a medium of another kind into one slot of a tank's filter (see
	 * FAquariaTankSimulator::ReplaceMedia). Returns false, changing nothing, if the tank, filter or
	 * slot is not found or the medium does not fit the slot.
	 */
	bool ReplaceTankMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium);

	/**
	 * Puts a filter of another model in one filter's place (FAquariaTankSimulator::ReplaceFilter,
	 * M14: same id, new media, the bacteria moved with the biological media). Returns false,
	 * changing nothing, if the tank or filter is not found or the model is not usable; each logs a
	 * warning.
	 */
	bool ReplaceTankFilter(const FGuid& TankId, const FGuid& FilterId, const FAquariaFilterModelSpec& Model);

	/**
	 * Adds an aquascape item, or replaces the item with its id (an item put again keeps the tannins
	 * it has left, scaled with its size: they are simulation state). Plant is the item's plant spec when
	 * its definition is a plant, otherwise null: a new plant item is planted at
	 * Tuning.NewPlantFullness, a replaced one keeps its fullness (its size follows the item's
	 * scale, see FAquariaTankSimulator::UpdatePlant), and an item put without a spec loses any
	 * plant it had. Returns false, changing nothing, if the tank is not registered, its aquascape
	 * still comes from its setup (bScapeFromSetup), the item is not a usable state
	 * (AquariaStateValidation::ValidateScapeItem), Plant is not a usable spec, or a new item's id is
	 * already used by any tank (as a tank, fish, filter, media slot or aquascape item id): a save
	 * needs every id to be unique. Where items may stand is the caller's check (AquariaScapePlacement).
	 */
	bool PutScapeItem(const FGuid& TankId, const FAquariaScapeItemState& Item, const FAquariaPlantSpec* Plant);

	/** Removes an aquascape item, and its plant if it has one. Returns false if the tank or the item is not there. */
	bool RemoveScapeItem(const FGuid& TankId, const FGuid& ItemId);

	/**
	 * Replaces a tank's whole aquascape and clears bScapeFromSetup. PlantSpecs holds the plant
	 * spec of every plant definition, by definition id: items of those definitions keep the plant
	 * they had (with the spec and their scale applied) or are planted at NewPlantFullness; every
	 * other plant is removed. Returns false, changing nothing, if the tank is not registered, an
	 * item is not a usable state, two items share an id, an item's id is used by anything else in
	 * the simulation (its tank's current aquascape excepted, since it is replaced), a spec used is
	 * not usable, or NewPlantFullness is not a positive number.
	 */
	bool SetScape(const FGuid& TankId, const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness);

	/**
	 * Brings a tank's plants in line with the content (when a tank starts or loads a save): every
	 * aquascape item whose definition is in PlantSpecs gets that spec (keeping its fullness, so a
	 * new full-grown mass rescales the plant, recorded in the ledger), and one without a plant is
	 * planted at NewPlantFullness (a save made before plants grew). The plant of an item whose
	 * definition is in NotPlants (content that is known and is no longer a plant) is removed.
	 * Plants of items whose definitions are in neither are kept as they are (their content may be
	 * missing). Returns the number of plants changed (planted, given a new spec or size, or
	 * removed), and the number planted in OutAdded; or INDEX_NONE, changing nothing, if the tank is
	 * not registered, a spec used is not usable, or NewPlantFullness is not a positive number.
	 */
	int32 SyncPlants(const FGuid& TankId, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness,
		const TSet<FName>& NotPlants = TSet<FName>(), int32* OutAdded = nullptr);

	/**
	 * Trims one plant back to Tuning.TrimTargetFullness (see FAquariaTankSimulator::TrimPlant).
	 * Returns the dry mass cut, mg: 0 if the plant is not larger than that, and INDEX_NONE if the
	 * tank or the plant is not there.
	 */
	double TrimPlant(const FGuid& TankId, const FGuid& ItemId);

	/** Trims every plant of a tank larger than Tuning.TrimTargetFullness. Returns how many were trimmed (INDEX_NONE for an unknown tank). */
	int32 TrimAllPlants(const FGuid& TankId);

	/**
	 * Scrubs a tank's glass (see FAquariaTankSimulator::ScrubGlass). Returns the algae knocked
	 * loose, mg: 0 on clean glass, INDEX_NONE for an unknown tank.
	 */
	double ScrubGlass(const FGuid& TankId);

	/** Takes a tank's dead fish out (FAquariaTankSimulator::RemoveDeadFish). Returns how many; INDEX_NONE for an unknown tank. */
	int32 RemoveDeadFish(const FGuid& TankId);

	/**
	 * Adds Count new fish of a species the tank has values for (SetSpecies) (M21: bought fish):
	 * adults at the species' body mass, healthy, calm and half hungry, each with a new id. Refused,
	 * changing nothing, for an unknown tank or species, a count below 1, or a tank that would then
	 * hold more than AquariaFishLimits::MaxFishPerTank fish, living and dead. Returns the new fish's
	 * ids, empty when refused.
	 */
	TArray<FGuid> AddTankFish(const FGuid& TankId, FName SpeciesId, int32 Count);

	/**
	 * Takes a living fish out of a tank (M21: rehomed; see FAquariaTankSimulator::RemoveFish). False,
	 * changing nothing, for an unknown tank or fish, and for a fish too weak to be rehomed
	 * (AquariaStocking::CanRehome), with a warning.
	 */
	bool RemoveTankFish(const FGuid& TankId, const FGuid& FishId);

	/**
	 * Adds or replaces a tank's species table entries (FAquariaTankSimulator::SetSpecies). Refuses,
	 * changing nothing, an unknown tank or any invalid or repeated entry, with a warning. Returns
	 * how many entries were added or changed, or INDEX_NONE when refused.
	 */
	int32 SetSpecies(const FGuid& TankId, const TArray<FAquariaTankSpecies>& Entries);

	/**
	 * Sets a tank's room and heat loss (M12), from its setup and size. Refuses, changing nothing,
	 * an unknown tank, a room that fails FAquariaRoomClimate::Validate or a heat loss outside
	 * 0..AquariaStateValidation::MaxHeatLossWPerK, with a warning. Returns true if anything changed.
	 */
	bool SetClimate(const FGuid& TankId, const FAquariaRoomClimate& Room, double HeatLossWPerK);

	/**
	 * Gives a tank marked to take its heaters from its setup (FAquariaTankState::bHeatersFromSetup)
	 * those heaters, and clears the mark. Refuses, changing nothing, an unknown tank, a tank not so
	 * marked, a heater whose model is not usable or whose setpoint is off its dial, and an id
	 * already in use, with a warning.
	 */
	bool SetHeaters(const FGuid& TankId, const TArray<FAquariaHeaterState>& Heaters);

	/** Sets one heater's thermostat (FAquariaTankSimulator::SetHeaterSetpoint). False for an unknown tank or heater, or a setpoint that is not a number. */
	bool SetTankHeaterSetpoint(const FGuid& TankId, const FGuid& HeaterId, double SetpointC);

	/** Switches one heater on or off. False for an unknown tank or heater. */
	bool SetTankHeaterPowered(const FGuid& TankId, const FGuid& HeaterId, bool bPowered);

	/** Puts a heater of another model in one heater's place (FAquariaTankSimulator::ReplaceHeater). False, changing nothing, for an unknown tank or heater or an unusable model. */
	bool ReplaceTankHeater(const FGuid& TankId, const FGuid& HeaterId, const FAquariaHeaterSpec& Model);

	/**
	 * Gives a tank marked to take its lights from its setup (FAquariaTankState::bLightsFromSetup)
	 * those lights, and clears the mark (M13). Refuses, changing nothing, an unknown tank, a tank
	 * not so marked, a light whose model is not usable or whose timer is off the clock, and an id
	 * already in use, with a warning.
	 */
	bool SetLights(const FGuid& TankId, const TArray<FAquariaLightState>& Lights);

	/** As SetLights, for the air pumps (FAquariaTankState::bAirPumpsFromSetup). */
	bool SetAirPumps(const FGuid& TankId, const TArray<FAquariaAirPumpState>& AirPumps);

	/** As SetLights, for the automatic feeders (FAquariaTankState::bFeedersFromSetup, M15). */
	bool SetFeeders(const FGuid& TankId, const TArray<FAquariaFeederState>& Feeders);

	/** Sets one light's timer (FAquariaTankSimulator::SetLightSchedule). False for an unknown tank or light, or an hour off the clock. */
	bool SetTankLightSchedule(const FGuid& TankId, const FGuid& LightId, double OnHour, double OffHour);

	/** Switches one light on or off. False for an unknown tank or light. */
	bool SetTankLightPowered(const FGuid& TankId, const FGuid& LightId, bool bPowered);

	/** Puts a light of another model in one light's place (FAquariaTankSimulator::ReplaceLight). False, changing nothing, for an unknown tank or light or an unusable model. */
	bool ReplaceTankLight(const FGuid& TankId, const FGuid& LightId, const FAquariaLightSpec& Model);

	/** Sets when one air pump runs. False for an unknown tank or pump. */
	bool SetTankAirPumpMode(const FGuid& TankId, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** Puts an air pump of another model in one pump's place (FAquariaTankSimulator::ReplaceAirPump). False, changing nothing, for an unknown tank or pump or an unusable model. */
	bool ReplaceTankAirPump(const FGuid& TankId, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model);

	/** Sets when one feeder feeds (FAquariaTankSimulator::SetFeederSchedule). False, changing nothing, for an unknown tank or feeder or an unusable schedule. */
	bool SetTankFeederSchedule(const FGuid& TankId, const FGuid& FeederId, const TArray<double>& Hours);

	/** Sets how much one feeder gives a feeding, in mg. False, changing nothing, for an unknown tank or feeder or a portion outside its range. */
	bool SetTankFeederPortion(const FGuid& TankId, const FGuid& FeederId, double PortionMg);

	/** Switches one feeder on or off. False for an unknown tank or feeder. */
	bool SetTankFeederPowered(const FGuid& TankId, const FGuid& FeederId, bool bPowered);

	/** Fills one feeder's hopper; returns the food added (mg), negative for an unknown tank or feeder. */
	double RefillTankFeeder(const FGuid& TankId, const FGuid& FeederId);

	/** Puts a feeder of another model in one feeder's place (FAquariaTankSimulator::ReplaceFeeder). False, changing nothing, for an unknown tank or feeder or an unusable model. */
	bool ReplaceTankFeeder(const FGuid& TankId, const FGuid& FeederId, const FAquariaFeederSpec& Model);

	/**
	 * Installs a new heater in a tank (M22: bought; FAquariaTankSimulator::InstallHeater), its
	 * setpoint clamped to its dial. Refused, changing nothing, with a warning, for an unknown tank,
	 * an unusable model (FAquariaTankSimulator::IsUsableHeater, as a swap checks it: never clamped
	 * into use), an id that is not valid or is already used in this simulation, and a tank that
	 * would then fail validation. The player's part replaces any the tank was still to take from
	 * its setup, so it clears bHeatersFromSetup.
	 */
	bool InstallTankHeater(const FGuid& TankId, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC);

	/** As InstallTankHeater, for a light on a timer (FAquariaTankSimulator::InstallLight; IsUsableLight; bLightsFromSetup). */
	bool InstallTankLight(const FGuid& TankId, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour);

	/** As InstallTankHeater, for an air pump in a mode (FAquariaTankSimulator::InstallAirPump; IsUsableAirPump; bAirPumpsFromSetup): the air-driven filters take its air at once. */
	bool InstallTankAirPump(const FGuid& TankId, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** As InstallTankHeater, for an automatic feeder with a full hopper (FAquariaTankSimulator::InstallFeeder; IsUsableFeeder; bFeedersFromSetup). */
	bool InstallTankFeeder(const FGuid& TankId, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered);

	/**
	 * Takes a heater, light, air pump or feeder out of a tank (M22; FAquariaTankSimulator::RemoveEquipment),
	 * the air-driven filters' flow redone with the host's tuning. False, changing nothing, with a
	 * warning, for an unknown tank or id and for a filter. OutKind as ServiceTankEquipment's.
	 */
	bool RemoveTankEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/**
	 * Services one piece of a tank's equipment with the host's tuning (FAquariaTankSimulator::ServiceEquipment,
	 * M16). False, changing nothing, for an unknown tank or id, or equipment that does not wear.
	 */
	bool ServiceTankEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/**
	 * Gives each piece of equipment of a tank marked bLivesFromModels its model's life, and clears
	 * the mark (M16; for states loaded from saves made before equipment wore). LifeOf(kind, model
	 * id) returns the life: hours (a filter's pump, a heater, an air pump) or a feeder's feedings;
	 * 0 for a model it does not know, which then does not wear. False for an unknown tank or one
	 * not marked.
	 */
	bool TakeEquipmentLives(const FGuid& TankId, TFunctionRef<double(EAquariaEquipmentKind, FName)> LifeOf);

	/** What happened to a tank during the most recent AdvanceRealTime or RunSteps call that ran steps. */
	const FAquariaStepReport* FindLastReport(const FGuid& TankId) const;

private:
	/**
	 * True if any registered tank uses Id: as its own id, or a fish, filter, media slot, heater,
	 * light, air pump, feeder or aquascape item id. The aquascape items of IgnoreScapeOfTank are not counted.
	 */
	bool IsIdInUse(const FGuid& Id, const FGuid& IgnoreScapeOfTank = FGuid()) const;

	/**
	 * The InstallTank* calls' common part: Install adds the new part to a copy of the tank, which
	 * is kept only if ModelErrors (the model's own problems) is empty, PartId is valid and new to
	 * the whole simulation and the copy passes validation as a whole; then the air-driven filters'
	 * flow is redone with the host's tuning. Logs each refusal under Caller.
	 */
	bool InstallTankPart(const FGuid& TankId, const FGuid& PartId, TArray<FString> ModelErrors, TFunctionRef<void(FAquariaTankState&)> Install, const TCHAR* Caller);

	/** Every spec PlantSpecs gives an item of Items is usable, and NewPlantFullness is positive. Logs the problems under Caller. */
	static bool CheckPlantSpecs(const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness, const TCHAR* Caller);

	UPROPERTY()
	TMap<FGuid, FAquariaTankState> Tanks;

	/** Diagnostics only: rebuilt by every call that runs steps, never saved. */
	TMap<FGuid, FAquariaStepReport> LastReports;

	/** The objectives (SetObjectives). */
	TArray<FAquariaObjectiveSpec> Objectives;
};
