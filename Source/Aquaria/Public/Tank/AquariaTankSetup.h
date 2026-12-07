#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.h"
#include "AquariaSimTuning.h"
#include "AquariaTankState.h"
#include "Tank/AquariaTankGeometry.h"
#include "AquariaTankSetup.generated.h"

class UAquariaEquipmentCatalog;
class UAquariaFilterMediaCatalog;
class UAquariaAirPumpDefinition;
class UAquariaFeederDefinition;
class UAquariaHeaterDefinition;
class UAquariaLightDefinition;
class UAquariaObjectiveCatalog;
class UAquariaFilterModelDefinition;
class UAquariaScapeCatalog;
class UAquariaScapeItemDefinition;
class UAquariaSpeciesCatalog;
class UAquariaSpeciesDefinition;
class UAquariaTankFormatCatalog;
class UAquariaTankFormatDefinition;

/** How many fish of one species the tank starts with. */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaStockingEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stocking")
	TObjectPtr<UAquariaSpeciesDefinition> Species;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stocking", meta = (ClampMin = "0", ClampMax = "64"))
	int32 Count = 0;
};

/**
 * One item of a tank's starting aquascape. It rests on the substrate (see AquariaScapePlacement),
 * so only its place on the floor plan is given. Tank-local cm.
 */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaScapePlacement
{
	GENERATED_BODY()

	/** Must be in the setup's ScapeCatalog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	TObjectPtr<UAquariaScapeItemDefinition> Item;

	/** Where the item's pivot (the centre of its base) stands: X depth (front glass at -X), Y width. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	FVector2D PositionCm = FVector2D::ZeroVector;

	/** Turn about the vertical, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	double YawDeg = 0.0;

	/** Within the item's MinScale..MaxScale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape", meta = (ClampMin = "0.1", ClampMax = "10"))
	double Scale = 1.0;
};

/**
 * Everything needed to build a tank's starting state: dimensions, water, starting conditions,
 * stocking and aquascape. Edited on the tank actor; written by Scripts/Editor/ImportContent.py
 * from Data/tank_setup.json.
 */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaTankSetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	FAquariaTankGeometry Geometry;

	/** Starting water temperature, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Water", meta = (ClampMin = "0", ClampMax = "40"))
	double TemperatureC = 25.0;

	/**
	 * The room the tank stands in: its temperature through the day (M12). The water drifts towards
	 * it; a heater holds it warmer. Applied to the tank's state every time the tank starts, so a
	 * change here reaches saved games too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Heat")
	FAquariaRoomClimate Room;

	/**
	 * The heater the tank starts with (M12). Without one the water follows the room. A new game, and
	 * a save made before heaters (version 7 or older), gets it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Heat")
	TObjectPtr<UAquariaHeaterDefinition> HeaterModel;

	/** The heater's starting setpoint, degC; must be on its dial. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Heat", meta = (ClampMin = "0", ClampMax = "40"))
	double HeaterSetpointC = 25.0;

	/** The equipment the player can swap in (heaters, lights, air pumps). Without a catalog nothing can be swapped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Heat")
	TObjectPtr<UAquariaEquipmentCatalog> EquipmentCatalog;

	/**
	 * The objectives the game offers (M19). They are the player's, not the tank's: the tank sends
	 * them to the simulation when it starts (with several tanks, give them all the same catalog).
	 * Without one there are no objectives.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Objectives")
	TObjectPtr<UAquariaObjectiveCatalog> ObjectiveCatalog;

	/**
	 * Every species the game knows (M20): the encyclopedia lists them, unlocked or not, and judges
	 * each against this tank. Without one it lists the species the tank is stocked with.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Fish")
	TObjectPtr<UAquariaSpeciesCatalog> SpeciesCatalog;

	/**
	 * The light the tank starts with (M13). Without one the tank is dark: plants and algae cannot
	 * grow. A new game, and a save made before lights were equipment (version 8 or older), gets it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Light")
	TObjectPtr<UAquariaLightDefinition> LightModel;

	/** The hours of the day the light's timer starts set to switch it on and off, 0..24 (over midnight when off is earlier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Light", meta = (ClampMin = "0", ClampMax = "24"))
	double LightOnHour = 10.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Light", meta = (ClampMin = "0", ClampMax = "24"))
	double LightOffHour = 20.0;

	/** The air pump the tank starts with (M13), or none. A new game, and a save made before air pumps (version 8 or older), gets it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Air")
	TObjectPtr<UAquariaAirPumpDefinition> AirPumpModel;

	/** When the air pump starts set to run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Air")
	EAquariaAirPumpMode AirPumpMode = EAquariaAirPumpMode::Off;

	/**
	 * The automatic feeder the tank starts with (M15), or none: full, at its model's default hours
	 * and portion. A new game, and a save made before feeders (version 10 or older), gets it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Feeding")
	TObjectPtr<UAquariaFeederDefinition> FeederModel;

	/** Whether the feeder starts switched on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Feeding")
	bool bFeederPowered = false;

	/** Starting pH; with KhDkh it sets the water's starting inorganic carbon (afterwards the pH follows the simulation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Water", meta = (ClampMin = "0", ClampMax = "14"))
	double Ph = 6.8;

	/** Starting carbonate hardness (KH), dKH: the water's buffer against pH swings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Water", meta = (ClampMin = "0", ClampMax = "20"))
	double KhDkh = 1.0;

	/**
	 * Starting maturity of the filter's ammonia-oxidizing bacteria, 0 (new filter: the tank must
	 * cycle first) to 1 (established). The slice starts established.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Filter", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialAobMaturity = 1.0;

	/** Starting maturity of the filter's nitrite-oxidizing bacteria, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Filter", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialNobMaturity = 1.0;

	/** Starting hunger of every fish, 0 (full) .. 1 (fully hungry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Fish", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialHunger = 0.5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Fish")
	TArray<FAquariaStockingEntry> Stocking;

	/**
	 * Starting size of the plants of the starting aquascape, as a share of full-grown (1 =
	 * full-grown). Also used for plants a save made before plants grew (version 2 or older) holds.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Aquascape", meta = (ClampMin = "0.05", ClampMax = "2"))
	double InitialPlantFullness = 1.0;

	/**
	 * Share of their tannins the starting aquascape's items still hold, 0..1: they were soaked before
	 * going in (1 = new). Items the player places later start with all of theirs.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Aquascape", meta = (ClampMin = "0", ClampMax = "1"))
	double InitialTanninFraction = 0.05;

	/**
	 * The filter media the player can swap into this tank's filter (a slot takes media of its own
	 * process). Without a catalog the filter keeps the media it came with.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Filter")
	TObjectPtr<UAquariaFilterMediaCatalog> MediaCatalog;

	/** The aquascape items this tank offers in construction mode. Saves refer to them by id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Aquascape")
	TObjectPtr<UAquariaScapeCatalog> ScapeCatalog;

	/**
	 * The starting aquascape, for a new game and for a save made before aquascapes were saved
	 * (version 1). Once the player edits it, the aquascape lives in the tank's state and saves.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Aquascape")
	TArray<FAquariaScapePlacement> Scape;

	/**
	 * The format this tank is (M23): Geometry is its geometry (Scripts/Editor/ImportContent.py
	 * copies it). Null for a tank of no catalogued format.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Room")
	TObjectPtr<UAquariaTankFormatDefinition> TankFormat;

	/**
	 * The tank formats the room sells beside this tank (M23): the startup tank's catalog is the
	 * Tanks panel's. Null: the room sells none.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup|Room")
	TObjectPtr<UAquariaTankFormatCatalog> TankFormatCatalog;
};

namespace AquariaTankSetup
{
	/** Most fish one tank shows (presentation budget). */
	inline constexpr int32 MaxFishPerTank = AquariaFishLimits::MaxFishPerTank;

	/**
	 * Checks the setup and its content. Errors make the setup unusable; warnings are shown but
	 * do not stop the tank (e.g. a species outside its preferred water range). Tuning (default
	 * values when null) sizes the heat a heater must give.
	 */
	AQUARIA_API bool Validate(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, TArray<FString>& OutErrors, TArray<FString>& OutWarnings, const FAquariaSimTuning* Tuning = nullptr);

	/** Stable filter id of a tank's (single) filter. */
	AQUARIA_API FGuid MakeFilterId(const FGuid& TankId);

	/** Stable id of a tank's (single) heater. */
	AQUARIA_API FGuid MakeHeaterId(const FGuid& TankId);

	/** Stable id of a tank's (single) light. */
	AQUARIA_API FGuid MakeLightId(const FGuid& TankId);

	/** Stable id of a tank's (single) air pump. */
	AQUARIA_API FGuid MakeAirPumpId(const FGuid& TankId);

	/** Stable id of a tank's (single) automatic feeder. */
	AQUARIA_API FGuid MakeFeederId(const FGuid& TankId);

	/**
	 * Heat the tank loses per degC its water is warmer than the room, W/K, from the geometry: the
	 * glass up to the water level, the surface and the floor (FAquariaTankSimulator::GetHeatLossWPerK).
	 */
	AQUARIA_API double GetHeatLossWPerK(const FAquariaTankGeometry& Geometry, const FAquariaSimTuning& Tuning);

	/**
	 * Heat a heater must give to hold the water at SetpointC when the room is coldest, W: what the
	 * tank loses then, less what the filter's pump gives while it runs (never below 0).
	 */
	AQUARIA_API double GetHeatNeededAtColdestW(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, double SetpointC, const FAquariaSimTuning& Tuning);

	/** The setup's heater as the tank starts with it (HeaterModel at HeaterSetpointC), or an invalid id without a model. */
	AQUARIA_API FAquariaHeaterState BuildHeater(const FGuid& TankId, const FAquariaTankSetup& Setup);

	/** The setup's lights as the tank starts with them (LightModel on its timer), empty without a model. */
	AQUARIA_API TArray<FAquariaLightState> BuildLights(const FGuid& TankId, const FAquariaTankSetup& Setup);

	/** The setup's air pumps as the tank starts with them (AirPumpModel in AirPumpMode), empty without a model. */
	AQUARIA_API TArray<FAquariaAirPumpState> BuildAirPumps(const FGuid& TankId, const FAquariaTankSetup& Setup);

	/** The setup's feeders as the tank starts with them (FeederModel, full, at its defaults, switched as bFeederPowered), empty without a model. */
	AQUARIA_API TArray<FAquariaFeederState> BuildFeeders(const FGuid& TankId, const FAquariaTankSetup& Setup);

	/** Stable id of the Ordinal-th starting fish of a species in a tank. */
	AQUARIA_API FGuid MakeFishId(const FGuid& TankId, FName SpeciesId, int32 Ordinal);

	/** Stable id of the Ordinal-th item of a definition in a tank's starting aquascape. */
	AQUARIA_API FGuid MakeScapeItemId(const FGuid& TankId, FName DefinitionId, int32 Ordinal);

	/**
	 * The setup's starting aquascape as item states, resting on the substrate, holding
	 * InitialTanninFraction of their tannins. Placements without an item are skipped. Ids derive
	 * from TankId, so building twice gives identical items.
	 */
	AQUARIA_API TArray<FAquariaScapeItemState> BuildScapeItems(const FGuid& TankId, const FAquariaTankSetup& Setup);

	/**
	 * Builds the tank's starting simulation state, with the starting aquascape's plants at
	 * InitialPlantFullness, the room and the heater. Every id derives from TankId, so building twice
	 * gives identical states. Tuning (default values when null) sizes the tank's heat loss. Call
	 * only with a setup that passed Validate().
	 */
	AQUARIA_API FAquariaTankState BuildInitialState(const FGuid& TankId, const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition& FilterModel, const FAquariaSimTuning* Tuning = nullptr);
}
