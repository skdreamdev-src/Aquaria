#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/Function.h"
#include "AquariaSimulation.h"
#include "Save/AquariaSaveData.h"
#include "AquariaSimulationSubsystem.generated.h"

class UAquariaObjectiveCatalog;

/** A tank was fed: (TankId, what the simulation decided). Every feeding path broadcasts this. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FAquariaOnTankFed, const FGuid& /*TankId*/, const FAquariaFeedResult& /*Result*/);

/** Simulation steps ran for a tank this frame: (TankId, what happened during them). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FAquariaOnTankStepped, const FGuid& /*TankId*/, const FAquariaStepReport& /*Report*/);

/** A tank was added, removed or changed outside the regular steps (feeding, water changes, media cleaning). */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnTankChanged, const FGuid& /*TankId*/);

/** The clock's pause state or time scale changed. */
DECLARE_MULTICAST_DELEGATE(FAquariaOnClockChanged);

/** A tank's whole state was replaced (a save was loaded): views rebuild what they show from it. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnTankReplaced, const FGuid& /*TankId*/);

/**
 * A tank's aquascape was edited (an item put, moved or removed, or the whole aquascape set).
 * A load broadcasts OnTankReplaced instead; a tank loaded from a version 1 save then also gets
 * this when its actor gives it the setup's aquascape.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnScapeChanged, const FGuid& /*TankId*/);

/**
 * Runs the AQUARIA simulation for one game world: owns every tank's live state (an
 * FAquariaSimulation) and advances it with the world's frame time. Exists in game and PIE
 * worlds only, not in the editor world.
 *
 * Tank actors are views: in BeginPlay they acquire their tank's state by id (supplying the
 * starting state in case none exists yet), and in EndPlay they release it. Presentation reads
 * state through FindTank() and reacts to the delegates instead of polling every frame.
 * Pause and speed belong to the simulation clock, so presentation keeps running while paused.
 */
UCLASS()
class AQUARIA_API UAquariaSimulationSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The world types this subsystem is created for (game and PIE). */
	static bool SupportsWorldType(EWorldType::Type WorldType);

	// UTickableWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;

	/**
	 * Returns the live state of a tank for Owner. If no state exists for TankId, registers the
	 * state MakeInitial builds. Returns null, changing nothing, if TankId is invalid, Owner is
	 * null, or another live object already owns this id (two actors with the same id).
	 * With bSaved false the tank is left out of saves (a tank running under a temporary id).
	 * The pointer is valid only until a tank is added or removed; do not keep it.
	 */
	const FAquariaTankState* AcquireTank(const FGuid& TankId, const UObject* Owner, TFunctionRef<FAquariaTankState()> MakeInitial, bool bSaved = true);

	/** Whether a registered tank goes into saves (false for tanks under a temporary id). */
	bool IsTankSaved(const FGuid& TankId) const;

	/**
	 * Everything a save holds for this world: every registered tank that is saved (sorted by id),
	 * the clock settings, the time, the game version and the map.
	 */
	FAquariaSaveData CaptureSaveData() const;

	/**
	 * Loads Data into the simulation: replaces the state of each saved tank that is registered,
	 * registers saved tanks this world does not have yet (kept for when a tank uses them), and
	 * leaves tanks the save does not hold as they are; then sets the clock. Every tank is
	 * validated first: if any is invalid, nothing changes and false is returned with the reasons
	 * in OutReport.Errors. Broadcasts OnTankReplaced and OnTankChanged for every loaded tank, and
	 * OnClockChanged.
	 */
	bool ApplySaveData(const FAquariaSaveData& Data, FAquariaLoadReport& OutReport);

	/**
	 * Ends Owner's use of a tank. With bRemoveState the tank's state is deleted (the tank was
	 * destroyed); otherwise it stays registered and keeps simulating (e.g. its level streamed
	 * out). Returns false if Owner does not own the tank.
	 */
	bool ReleaseTank(const FGuid& TankId, const UObject* Owner, bool bRemoveState);

	/**
	 * Deletes the state of a registered tank no live object owns (M23: a bought tank the room takes
	 * away whose actor never ran it). Returns false, changing nothing, for an unknown tank or one an
	 * object owns. Broadcasts OnTankChanged when it deletes one.
	 */
	bool RemoveUnownedTank(const FGuid& TankId);

	/** Current state of a tank, or null. Valid until a tank is added or removed. */
	const FAquariaTankState* FindTank(const FGuid& TankId) const;

	/** What happened to the tank during the most recent frame that ran steps, or null. */
	const FAquariaStepReport* FindLastReport(const FGuid& TankId) const;

	/** The object that currently owns a tank, or null. */
	const UObject* FindTankOwner(const FGuid& TankId) const;

	int32 GetTankCount() const;
	TArray<FGuid> GetTankIds() const;

	/**
	 * Feeds a tank now and broadcasts OnTankFed and OnTankChanged. Returns false, with an empty
	 * result, if the tank is not registered or FoodMg is not a positive amount.
	 */
	bool FeedTank(const FGuid& TankId, double FoodMg, FAquariaFeedResult& OutResult);

	/** What a tank's fish eat in a game day, mg dry mass (0 for an unknown tank). */
	double GetDailyRationMg(const FGuid& TankId) const;

	/**
	 * Replaces Fraction (0..1] of a tank's water now and broadcasts OnTankChanged. Returns false,
	 * changing nothing, if the tank is not registered or Fraction is out of range.
	 */
	bool ChangeWater(const FGuid& TankId, double Fraction);

	/**
	 * Doses a tank's water with buffer (see FAquariaSimulation::AddTankBuffer) and, if any was
	 * added, broadcasts OnTankChanged. Returns the KH added, dKH: 0 when the KH is already at the
	 * limit, INDEX_NONE for an unknown tank.
	 */
	double AddBuffer(const FGuid& TankId);

	/**
	 * Cleans or replaces one filter medium now and broadcasts OnTankChanged. Returns false,
	 * changing nothing, if the tank, filter or medium is not found.
	 */
	bool CleanFilterMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/**
	 * Puts a medium of another kind (of the slot's process) into one filter slot now and broadcasts
	 * OnTankChanged. Returns false, changing nothing, if the tank, filter or slot is not found or the
	 * medium does not fit (see FAquariaTankSimulator::ReplaceMedia).
	 */
	bool ReplaceFilterMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium);

	/**
	 * Adds an aquascape item, or replaces the one with its id, and broadcasts OnScapeChanged and
	 * OnTankChanged. Plant is the item's plant spec when it is a plant, otherwise null (see
	 * FAquariaSimulation::PutScapeItem). Returns false, changing nothing, when the simulation
	 * refuses. Where items may stand is the caller's check (AquariaScapePlacement).
	 */
	bool PutScapeItem(const FGuid& TankId, const FAquariaScapeItemState& Item, const FAquariaPlantSpec* Plant);

	/** Removes an aquascape item (and its plant) and broadcasts OnScapeChanged and OnTankChanged. Returns false if there is no such tank or item. */
	bool RemoveScapeItem(const FGuid& TankId, const FGuid& ItemId);

	/** Replaces a tank's whole aquascape (see FAquariaSimulation::SetScape) and broadcasts OnScapeChanged and OnTankChanged. */
	bool SetScape(const FGuid& TankId, const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness);

	/**
	 * Brings a tank's plants in line with the content (see FAquariaSimulation::SyncPlants) and, if
	 * any plant changed, broadcasts OnTankChanged. Returns the number of plants changed (planted in
	 * OutAdded), or INDEX_NONE if refused.
	 */
	int32 SyncPlants(const FGuid& TankId, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness,
		const TSet<FName>& NotPlants = TSet<FName>(), int32* OutAdded = nullptr);

	/**
	 * Trims one plant (see FAquariaSimulation::TrimPlant) and, if anything was cut, broadcasts
	 * OnTankChanged. Returns the dry mass cut, mg: 0 when the plant is not overgrown, INDEX_NONE
	 * when the tank or plant is not there.
	 */
	double TrimPlant(const FGuid& TankId, const FGuid& ItemId);

	/** Trims every plant of a tank that can be trimmed and, if any was, broadcasts OnTankChanged. Returns how many were (INDEX_NONE for an unknown tank). */
	int32 TrimAllPlants(const FGuid& TankId);

	/**
	 * Scrubs a tank's glass (see FAquariaSimulation::ScrubGlass) and, if any algae came loose,
	 * broadcasts OnTankChanged. Returns the algae knocked loose, mg (0 on clean glass, INDEX_NONE
	 * for an unknown tank).
	 */
	double ScrubGlass(const FGuid& TankId);

	/**
	 * Takes a tank's dead fish out (see FAquariaSimulation::RemoveDeadFish) and, if there were
	 * any, broadcasts OnTankChanged. Returns how many (INDEX_NONE for an unknown tank).
	 */
	int32 RemoveDeadFish(const FGuid& TankId);

	/**
	 * Adds bought fish to a tank (see FAquariaSimulation::AddTankFish) and, if it took them,
	 * broadcasts OnTankChanged. Returns the new fish's ids, empty when refused.
	 */
	TArray<FGuid> AddTankFish(const FGuid& TankId, FName SpeciesId, int32 Count);

	/** Takes a living fish out of a tank (see FAquariaSimulation::RemoveTankFish) and, if it did, broadcasts OnTankChanged. */
	bool RemoveTankFish(const FGuid& TankId, const FGuid& FishId);

	/**
	 * Gives a tank the content's species values (see FAquariaSimulation::SetSpecies) and, if any
	 * entry changed, broadcasts OnTankChanged. Returns how many entries changed, or INDEX_NONE
	 * when refused (the log says why).
	 */
	int32 SetSpecies(const FGuid& TankId, const TArray<FAquariaTankSpecies>& Entries);

	/**
	 * Gives a tank its setup's room and heat loss (see FAquariaSimulation::SetClimate) and, if
	 * anything changed, broadcasts OnTankChanged. Returns true if anything changed.
	 */
	bool SetClimate(const FGuid& TankId, const FAquariaRoomClimate& Room, double HeatLossWPerK);

	/**
	 * Gives a tank marked to take its heaters from its setup those heaters (see
	 * FAquariaSimulation::SetHeaters) and broadcasts OnTankChanged. Returns false if refused.
	 */
	bool SetHeaters(const FGuid& TankId, const TArray<FAquariaHeaterState>& Heaters);

	/** Sets one heater's thermostat (clamped to its dial) and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or heater. */
	bool SetHeaterSetpoint(const FGuid& TankId, const FGuid& HeaterId, double SetpointC);

	/** Switches one heater on or off and broadcasts OnTankChanged. False for an unknown tank or heater. */
	bool SetHeaterPowered(const FGuid& TankId, const FGuid& HeaterId, bool bPowered);

	/**
	 * Puts a heater of another model in one heater's place (see FAquariaTankSimulator::ReplaceHeater)
	 * and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or heater or an
	 * unusable model.
	 */
	bool ReplaceHeater(const FGuid& TankId, const FGuid& HeaterId, const FAquariaHeaterSpec& Model);

	/** Gives a tank marked to take its lights from its setup those lights (FAquariaSimulation::SetLights) and broadcasts OnTankChanged. False if refused. */
	bool SetLights(const FGuid& TankId, const TArray<FAquariaLightState>& Lights);

	/** Gives a tank marked to take its air pumps from its setup those pumps (FAquariaSimulation::SetAirPumps) and broadcasts OnTankChanged. False if refused. */
	bool SetAirPumps(const FGuid& TankId, const TArray<FAquariaAirPumpState>& AirPumps);

	/** Sets one light's timer and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or light or an hour off the clock. */
	bool SetLightSchedule(const FGuid& TankId, const FGuid& LightId, double OnHour, double OffHour);

	/** Switches one light on or off and broadcasts OnTankChanged. False for an unknown tank or light. */
	bool SetLightPowered(const FGuid& TankId, const FGuid& LightId, bool bPowered);

	/** Puts a light of another model in one light's place (FAquariaTankSimulator::ReplaceLight) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool ReplaceLight(const FGuid& TankId, const FGuid& LightId, const FAquariaLightSpec& Model);

	/** Sets when one air pump runs and broadcasts OnTankChanged. False for an unknown tank or pump. */
	bool SetAirPumpMode(const FGuid& TankId, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** Puts an air pump of another model in one pump's place (FAquariaTankSimulator::ReplaceAirPump) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool ReplaceAirPump(const FGuid& TankId, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model);

	/** Gives a tank marked to take its feeders from its setup those feeders (FAquariaSimulation::SetFeeders, M15) and broadcasts OnTankChanged. False if refused. */
	bool SetFeeders(const FGuid& TankId, const TArray<FAquariaFeederState>& Feeders);

	/** Sets when one feeder feeds and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or feeder or an unusable schedule. */
	bool SetFeederSchedule(const FGuid& TankId, const FGuid& FeederId, const TArray<double>& Hours);

	/** Sets one feeder's portion (mg) and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or feeder or a portion outside its range. */
	bool SetFeederPortion(const FGuid& TankId, const FGuid& FeederId, double PortionMg);

	/** Switches one feeder on or off and broadcasts OnTankChanged. False for an unknown tank or feeder. */
	bool SetFeederPowered(const FGuid& TankId, const FGuid& FeederId, bool bPowered);

	/** Fills one feeder's hopper and broadcasts OnTankChanged. Returns the food added (mg), negative for an unknown tank or feeder. */
	double RefillFeeder(const FGuid& TankId, const FGuid& FeederId);

	/** Puts a feeder of another model in one feeder's place (FAquariaTankSimulator::ReplaceFeeder) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool ReplaceFeeder(const FGuid& TankId, const FGuid& FeederId, const FAquariaFeederSpec& Model);

	/** Installs a new heater in a tank (FAquariaSimulation::InstallTankHeater, M22) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool InstallHeater(const FGuid& TankId, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC);

	/** Installs a new light (FAquariaSimulation::InstallTankLight, M22) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool InstallLight(const FGuid& TankId, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour);

	/** Installs a new air pump (FAquariaSimulation::InstallTankAirPump, M22) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool InstallAirPump(const FGuid& TankId, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** Installs a new automatic feeder (FAquariaSimulation::InstallTankFeeder, M22) and broadcasts OnTankChanged. False, changing nothing, if refused. */
	bool InstallFeeder(const FGuid& TankId, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered);

	/**
	 * Takes a heater, light, air pump or feeder out of a tank (FAquariaSimulation::RemoveTankEquipment, M22)
	 * and broadcasts OnTankChanged. False, changing nothing, for an unknown tank or id or a filter.
	 */
	bool RemoveEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/**
	 * Services one piece of a tank's equipment (FAquariaTankSimulator::ServiceEquipment, M16: its
	 * condition back to new) and broadcasts OnTankChanged. False, changing nothing, for an unknown
	 * tank or id, or equipment that does not wear (a light, an air-driven filter).
	 */
	bool ServiceEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/** Gives a tank loaded from a save made before wear its equipment's lives (FAquariaSimulation::TakeEquipmentLives) and broadcasts OnTankChanged. */
	bool TakeEquipmentLives(const FGuid& TankId, TFunctionRef<double(EAquariaEquipmentKind, FName)> LifeOf);

	/**
	 * Puts a filter of another model in one filter's place (FAquariaTankSimulator::ReplaceFilter:
	 * same id and switch, new media, the bacteria moved over) and broadcasts OnTankChanged (M14).
	 * False, changing nothing, if refused.
	 */
	bool ReplaceFilter(const FGuid& TankId, const FGuid& FilterId, const FAquariaFilterModelSpec& Model);

	/** Advances the simulation by a real-time delta (what Tick does). Returns the steps run. */
	int32 AdvanceRealTime(double RealDeltaSeconds);

	/** Runs Steps fixed steps now, even while paused (debug fast-forward, tests). */
	void RunSteps(int32 Steps);

	void SetPaused(bool bPaused);
	bool IsPaused() const;

	/** Game seconds per real second. Values that are not finite and positive are ignored. */
	void SetTimeScale(double TimeScale);
	double GetTimeScale() const;

	const FAquariaSimClock& GetClock() const;
	const FAquariaSimTuning& GetTuning() const;
	const FAquariaWaterGuidance& GetWaterGuidance() const;

	/** The player's coins and reputation (M17): paid as each tank's game day ends, saved with the game. */
	const FAquariaEconomyState& GetEconomy() const;

	/** The objectives the player completed (M19): saved with the game. Completions are in the step reports (OnTankStepped). */
	const FAquariaProgressionState& GetProgression() const;

	/**
	 * Sets the objectives the steps check (M19, FAquariaSimulation::SetObjectives) as bare specs,
	 * with no catalog for their words. Invalid specs are refused (logged), keeping the current ones.
	 */
	bool SetObjectives(TArray<FAquariaObjectiveSpec> Specs);

	/**
	 * Sets the objectives from a catalog (M19): its specs go to the simulation (SetObjectives) and
	 * the panels take the objectives' words from it (GetObjectiveCatalog). The tanks send their
	 * setup's catalog when they start. Returns false, changing nothing, if the specs are refused.
	 */
	bool SetObjectiveCatalog(const UAquariaObjectiveCatalog& Catalog);

	const TArray<FAquariaObjectiveSpec>& GetObjectives() const;

	/** The catalog the objectives the steps check came from (null when they were set as bare specs, none were set, or it is gone). */
	const UAquariaObjectiveCatalog* GetObjectiveCatalog() const;

	/**
	 * Pays for a player's action (M18, FAquariaSimulation::Buy): runs Action, normally one of this
	 * subsystem's own calls (which broadcast their events), only if the funds cover Charge, and takes
	 * the coins only if it succeeds. A paid purchase broadcasts OnTankChanged again, so what shows
	 * the funds refreshes after the coins are gone.
	 */
	EAquariaPurchaseResult Buy(const FAquariaCharge& Charge, TFunctionRef<bool()> Action);

	/**
	 * Buys a new tank (M23, FAquariaSimulation::BuyTank): registers NewTank, with no owner yet (the
	 * tank actor spawned for it acquires it), and takes Charge. Broadcasts OnTankChanged for the new
	 * tank when bought.
	 */
	EAquariaPurchaseResult BuyTank(const FAquariaCharge& Charge, FAquariaTankState&& NewTank);

	FAquariaOnTankFed OnTankFed;
	FAquariaOnTankStepped OnTankStepped;
	FAquariaOnTankChanged OnTankChanged;
	FAquariaOnClockChanged OnClockChanged;
	FAquariaOnTankReplaced OnTankReplaced;
	FAquariaOnScapeChanged OnScapeChanged;

protected:
	// UWorldSubsystem
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void BroadcastSteppedTanks();

	UPROPERTY()
	FAquariaSimulation Simulation;

	/** Which object uses each registered tank. A stale entry no longer blocks a new owner. */
	TMap<FGuid, TWeakObjectPtr<const UObject>> Owners;

	/** Registered tanks left out of saves (running under a temporary id). */
	TSet<FGuid> UnsavedTanks;

	/** Where the objectives' words come from (a content asset the tank setups hold). */
	TWeakObjectPtr<const UAquariaObjectiveCatalog> ObjectiveCatalog;
};
