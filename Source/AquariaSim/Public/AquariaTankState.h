#pragma once

#include "CoreMinimal.h"
#include "AquariaCareState.h"
#include "AquariaEquipmentState.h"
#include "AquariaFilterState.h"
#include "AquariaFishState.h"
#include "AquariaObjectiveState.h"
#include "AquariaPlantState.h"
#include "AquariaScapeState.h"
#include "AquariaSpeciesSpec.h"
#include "AquariaWaterState.h"
#include "AquariaTankState.generated.h"

/**
 * Running record of nitrogen entering and leaving a tank's system (water, filter debris, fish
 * pending excretion, plants, plant litter, algae and dead fish). Makes mass balance checkable: the change in system nitrogen
 * always equals GetNetAddedMgN() over the same period.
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

	/** Source: nitrogen in plants put into the tank (new plants, and plants made larger in construction). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double AddedWithPlantsMgN = 0.0;

	/** Sink: nitrogen in plants taken out of the tank (removed, or made smaller in construction). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RemovedWithPlantsMgN = 0.0;

	/** Sink: nitrogen in plant trimmings thrown away. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RemovedByTrimmingMgN = 0.0;

	/**
	 * Source: nitrogen in the bodies of fish that died (M9). A living fish's tissue is outside the
	 * system (eaten nitrogen it keeps is a sink, RetainedByFishMgN); a dead body enters it and rots.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double AddedByDeadFishMgN = 0.0;

	/** Sink: nitrogen in dead fish the player took out (M9). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double RemovedWithDeadFishMgN = 0.0;

	/** Diagnostics: nitrogen created by clamping invalid (negative) values. Should stay 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Nitrogen")
	double SanitizeCorrectionMgN = 0.0;

	double GetNetAddedMgN() const
	{
		return AddedAsFoodMgN + BasalExcretionMgN + AddedBySourceWaterMgN + AddedWithPlantsMgN + AddedByDeadFishMgN + SanitizeCorrectionMgN
			- RetainedByFishMgN - RemovedByWaterChangeMgN - RemovedByMaintenanceMgN - RemovedWithPlantsMgN - RemovedByTrimmingMgN - RemovedWithDeadFishMgN;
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

	/**
	 * The species kept here, one entry per species id (M9): water ranges, group needs and
	 * temperament for fish health. A fish whose species has no entry is judged on water quality
	 * and hunger only. The tank's actor refreshes these from content (FAquariaSimulation::SetSpecies).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaTankSpecies> Species;

	/** Fish that died and are still in the tank, rotting (M9). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaDeadFish> DeadFish;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaFilterState> Filters;

	/** The aquascape: placed rocks, driftwood, plants and decorations (where they stand; plants' growth is in Plants). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaScapeItemState> ScapeItems;

	/**
	 * The living plants: one for each plant item of the aquascape, keyed by its ItemId. The
	 * simulation does not know which content is a plant; the tank's actor supplies the plant specs
	 * when items are put (FAquariaSimulation::PutScapeItem, SetScape, SyncPlants).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	TArray<FAquariaPlantState> Plants;

	/**
	 * Leaves plants shed, and dead algae film, rotting on the substrate (dry mass), mg. Not suspended: litter does not
	 * cloud the water, is not caught by filters and is not removed by water changes. It decomposes
	 * into ammonia (FAquariaSimTuning::PlantLitterDecayPerDay).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	double PlantLitterMg = 0.0;

	/** Organic nitrogen in the plant litter, mg N. Becomes ammonia as the litter decomposes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	double PlantLitterNMgN = 0.0;

	/**
	 * Algae film growing on the glass (dry mass), mg: it grows in the light on the water's
	 * nitrogen, up to FAquariaSimTuning::AlgaeFilmCapacityMgPerL of tank volume, and dead film
	 * settles as litter. Scrubbing the glass knocks it loose into the water as particulates.
	 * Floating algae (green water) are in the water state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	double AlgaeFilmMg = 0.0;

	/** Nitrogen held in the algae film, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank")
	double AlgaeFilmNMgN = 0.0;

	/**
	 * True while the aquascape has not been set for this state: a save made before aquascapes were
	 * saved (layout version 1) loads with this set and no items. The tank that takes the state
	 * fills the aquascape from its setup, which is what such a tank showed then.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	bool bScapeFromSetup = false;

	/**
	 * The room the tank stands in (M12): the water loses heat to it. The tank's actor refreshes it
	 * from its setup (FAquariaSimulation::SetClimate).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Heat")
	FAquariaRoomClimate Room;

	/**
	 * Heat the tank loses for each degC its water is warmer than the room, W/K, through its glass,
	 * floor and water surface (FAquariaTankSimulator::GetHeatLossWPerK; the actor sets it from the
	 * tank's size). 0 holds the temperature fixed: heaters and the room do nothing (tanks built
	 * without a size, such as most tests, and tanks from saves made before M12 until a tank takes
	 * them).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Heat")
	double HeatLossWPerK = 0.0;

	/** The tank's heaters (M12). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Heat")
	TArray<FAquariaHeaterState> Heaters;

	/**
	 * True while the heaters have not been set for this state: a save made before heaters were
	 * saved (layout version 7 or older) loads with this set and no heaters. The tank that takes
	 * the state installs its setup's heaters (FAquariaSimulation::SetHeaters).
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Heat")
	bool bHeatersFromSetup = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	FAquariaNitrogenLedger Ledger;

	/** Game time simulated for this tank, seconds. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	double SimTimeSeconds = 0.0;

	/** Diagnostics: number of invalid values corrected by validation. Should stay 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank")
	int32 InvalidValueCorrections = 0;

	/** Nitrogen in the tank system: water (with floating algae) + trapped filter debris + ammonia held in chemical media + fish pending excretion + plants + plant litter + algae film + dead fish, mg N. */
	double GetSystemNitrogenMgN() const;

	/** The living fish with this id, or null. */
	const FAquariaFishState* FindFish(const FGuid& FishId) const
	{
		return Fish.FindByPredicate([&FishId](const FAquariaFishState& One) { return One.FishId == FishId; });
	}

	const FAquariaDeadFish* FindDeadFish(const FGuid& FishId) const
	{
		return DeadFish.FindByPredicate([&FishId](const FAquariaDeadFish& One) { return One.FishId == FishId; });
	}

	const FAquariaTankSpecies* FindSpecies(FName SpeciesId) const
	{
		return Species.FindByPredicate([SpeciesId](const FAquariaTankSpecies& Entry) { return Entry.SpeciesId == SpeciesId; });
	}

	FAquariaFilterState* FindFilter(const FGuid& FilterId);
	const FAquariaFilterState* FindFilter(const FGuid& FilterId) const;

	/** The tank's lights (M13). Together they set the light plants and algae get. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Light")
	TArray<FAquariaLightState> Lights;

	/**
	 * True while the lights have not been set for this state: a save made before lights were saved
	 * (layout version 8 or older) loads with this set and no lights. The tank that takes the state
	 * installs its setup's light (FAquariaSimulation::SetLights).
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Light")
	bool bLightsFromSetup = false;

	/** The tank's air pumps (M13). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Air")
	TArray<FAquariaAirPumpState> AirPumps;

	/** As bLightsFromSetup, for the air pumps (FAquariaSimulation::SetAirPumps). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Air")
	bool bAirPumpsFromSetup = false;

	/** The tank's automatic feeders (M15). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tank|Feeding")
	TArray<FAquariaFeederState> Feeders;

	/** As bLightsFromSetup, for the feeders (FAquariaSimulation::SetFeeders; saves of layout version 10 or older). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Feeding")
	bool bFeedersFromSetup = false;

	/**
	 * True for a state loaded from a save made before equipment wore (layout version 11 or older,
	 * M16): its equipment holds no life, so the game gives each piece its model's
	 * (FAquariaSimulation::TakeEquipmentLives), which clears this.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Equipment")
	bool bLivesFromModels = false;

	/** How well the tank is kept this game day, for the day's income (M17, AquariaEconomy). Tallied by the host's steps. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Care")
	FAquariaCareTally Care;

	/** This tank's progress toward the objectives that are open and not complete (M19, AquariaObjectives). Moved by the host's steps. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tank|Objectives")
	TArray<FAquariaObjectiveStreak> ObjectiveStreaks;

	FAquariaFeederState* FindFeeder(const FGuid& FeederId)
	{
		return Feeders.FindByPredicate([&FeederId](const FAquariaFeederState& Feeder) { return Feeder.FeederId == FeederId; });
	}
	const FAquariaFeederState* FindFeeder(const FGuid& FeederId) const
	{
		return Feeders.FindByPredicate([&FeederId](const FAquariaFeederState& Feeder) { return Feeder.FeederId == FeederId; });
	}

	FAquariaLightState* FindLight(const FGuid& LightId)
	{
		return Lights.FindByPredicate([&LightId](const FAquariaLightState& Light) { return Light.LightId == LightId; });
	}
	const FAquariaLightState* FindLight(const FGuid& LightId) const
	{
		return Lights.FindByPredicate([&LightId](const FAquariaLightState& Light) { return Light.LightId == LightId; });
	}
	FAquariaAirPumpState* FindAirPump(const FGuid& AirPumpId)
	{
		return AirPumps.FindByPredicate([&AirPumpId](const FAquariaAirPumpState& Pump) { return Pump.AirPumpId == AirPumpId; });
	}
	const FAquariaAirPumpState* FindAirPump(const FGuid& AirPumpId) const
	{
		return AirPumps.FindByPredicate([&AirPumpId](const FAquariaAirPumpState& Pump) { return Pump.AirPumpId == AirPumpId; });
	}

	FAquariaHeaterState* FindHeater(const FGuid& HeaterId)
	{
		return Heaters.FindByPredicate([&HeaterId](const FAquariaHeaterState& Heater) { return Heater.HeaterId == HeaterId; });
	}
	const FAquariaHeaterState* FindHeater(const FGuid& HeaterId) const
	{
		return Heaters.FindByPredicate([&HeaterId](const FAquariaHeaterState& Heater) { return Heater.HeaterId == HeaterId; });
	}

	const FAquariaScapeItemState* FindScapeItem(const FGuid& ItemId) const
	{
		return ScapeItems.FindByPredicate([&ItemId](const FAquariaScapeItemState& Item) { return Item.ItemId == ItemId; });
	}

	/** The plant of an aquascape item, or null. */
	FAquariaPlantState* FindPlant(const FGuid& ItemId)
	{
		return Plants.FindByPredicate([&ItemId](const FAquariaPlantState& Plant) { return Plant.ItemId == ItemId; });
	}
	const FAquariaPlantState* FindPlant(const FGuid& ItemId) const
	{
		return Plants.FindByPredicate([&ItemId](const FAquariaPlantState& Plant) { return Plant.ItemId == ItemId; });
	}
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

/** What kind a piece of a tank's equipment is (M16: wear and service address equipment by id). */
UENUM(BlueprintType)
enum class EAquariaEquipmentKind : uint8
{
	Filter,
	Heater,
	Light,
	AirPump,
	Feeder
};

/**
 * A part that wore past a point during a step (M16): below AquariaWear::ServiceSoonCondition
 * (service it soon), or to 0 (it failed: a filter's impeller broke, an air pump's diaphragm tore,
 * a heater's thermostat failed, a feeder's drum jammed).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaWearEvent
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wear")
	FGuid EquipmentId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wear")
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;

	/** When, simulation seconds (the end of the step; a feeder's, its feeding). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wear")
	double SimSeconds = 0.0;

	/** True when it failed; false when it passed AquariaWear::ServiceSoonCondition. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wear")
	bool bFailed = false;
};

/** One feeding an automatic feeder gave, or missed, during a step (M15). */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFeederFeeding
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	FGuid FeederId;

	/** When it was due, simulation seconds (the step feeds at its start: at most a step early). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double SimSeconds = 0.0;

	/** The feeding's hour of the day on the feeder's schedule (0..24). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	double Hour = 0.0;

	/** True when nothing fell in: the hopper was empty, or the drum jammed (bJammed). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	bool bMissed = false;

	/** True when it was missed because the feeder's drum has jammed (worn out, M16). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	bool bJammed = false;

	/** What the fish ate (empty when missed). Presentation shows it as a player's feeding is shown. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Feeding")
	FAquariaFeedResult Result;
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

	/** Ammonia nitrogen taken up by growing plants. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PlantAmmoniaUptakeMgN = 0.0;

	/** Nitrate nitrogen taken up by growing plants. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PlantNitrateUptakeMgN = 0.0;

	/** Dry mass plants grew. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PlantGrowthMg = 0.0;

	/** Oxygen released by plants growing in the light. (Their respiration counts in OxygenConsumedMg.) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PlantOxygenProducedMg = 0.0;

	/** Dry mass of old and overgrown leaves plants shed (they settle on the substrate as litter). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PlantLitterShedMg = 0.0;

	/** Dry mass algae grew (film on the glass and floating algae). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeGrowthMg = 0.0;

	/** Nitrogen (ammonia and nitrate) taken up by growing algae: AlgaeAmmoniaUptakeMgN + AlgaeNitrateUptakeMgN. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeNitrogenUptakeMgN = 0.0;

	/** Ammonia nitrogen taken up by growing algae (it costs the water alkalinity, as plants' does). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeAmmoniaUptakeMgN = 0.0;

	/** Nitrate nitrogen taken up by growing algae (it gives the water alkalinity, as plants' does). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeNitrateUptakeMgN = 0.0;

	/** Oxygen released by algae growing in the light. (Their respiration counts in OxygenConsumedMg.) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeOxygenProducedMg = 0.0;

	/** Dry mass of algae that died: dead film settles as litter, dead floating algae become particulates. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlgaeDiedMg = 0.0;

	/** Ammonia nitrogen released by dead fish rotting (also counted in AmmoniaFromDecayMgN). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AmmoniaFromDeadFishMgN = 0.0;

	/**
	 * Net change of the water's alkalinity (KH) from the nitrogen cycle, mg as CaCO3 (M10):
	 * ammonium formed (excretion, decomposition) raises it, nitrification lowers it twice as much,
	 * plants and algae taking up ammonium lower it and taking up nitrate raise it. Below 0 while
	 * the buffer is being used up.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AlkalinityChangeMg = 0.0;

	/** CO2 released by respiration and decomposition, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double CarbonDioxideRespiredMg = 0.0;

	/** CO2 taken up by plants and algae growing in the light, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double CarbonDioxideFixedMg = 0.0;

	/** Net CO2 gained from surface exchange with the room's air (negative when CO2 leaves the water), mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double CarbonDioxideExchangedMg = 0.0;

	/** Tannins aquascape items (driftwood) released into the water as dissolved organics, mg (M11). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double TanninReleasedMg = 0.0;

	/** Dissolved organics left in the water by decomposing waste, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double DissolvedOrganicsFromDecayMg = 0.0;

	/** Dissolved organics bacteria broke down, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double DissolvedOrganicsBrokenDownMg = 0.0;

	/** Dissolved organics chemical media (activated carbon) took up, mg. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double DissolvedOrganicsAdsorbedMg = 0.0;

	/** Ammonia nitrogen chemical media (zeolite) took up, mg N: it stays in the tank, held in the medium, until the medium is replaced. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AmmoniaAdsorbedMgN = 0.0;

	/** Electrical energy the heaters used, Wh: all of it heated the water (M12). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double HeaterEnergyWh = 0.0;

	/** Heat the filter pumps gave the water, Wh (FAquariaSimTuning::PumpHeatToWaterFraction of their power). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double PumpHeatWh = 0.0;

	/**
	 * Heat the water lost to the room, Wh (negative when the room warmed it). Heat in (heaters and
	 * pumps) minus heat lost equals the heat stored: the water's heat capacity x its temperature change.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double HeatLostWh = 0.0;

	/** Game time some heater heated, s (with several heaters, the sum of each one's). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double HeaterOnSeconds = 0.0;

	/** Electrical energy the lights used, Wh (M13). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double LightEnergyWh = 0.0;

	/** Electrical energy the air pumps used, Wh (M13). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AirPumpEnergyWh = 0.0;

	/** Game time some air pump ran, s (with several, the sum of each one's). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	double AirPumpOnSeconds = 0.0;

	/** Feedings the automatic feeders gave or missed during the period, in time order (M15). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FAquariaFeederFeeding> FeederFeedings;

	/** Parts that wore past a point during the period, in order (M16). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FAquariaWearEvent> WearEvents;

	/** Fish that died during the period, in order (each is now in FAquariaTankState::DeadFish). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FAquariaDeadFish> Deaths;

	/** Game days that ended during the period and were paid (M17; the host's steps only, FAquariaSimulation::RunSteps). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FAquariaCareDay> CareDays;

	/** Objectives this tank completed during the period, in order (M19; the host's steps only). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FAquariaObjectiveCompletion> CompletedObjectives;

	/** Dead fish that rotted away during the period (their ids). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	TArray<FGuid> RottedAway;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Report")
	int32 Steps = 0;

	void Accumulate(const FAquariaStepReport& Other);
};

