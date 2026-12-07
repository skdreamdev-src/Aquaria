#pragma once

#include "CoreMinimal.h"
#include "AquariaFilterState.h"
#include "AquariaTankState.h"

struct FAquariaSimTuning;

/** What limits a plant's growth now, each 0 (stops it) .. 1 (no limit). Growth rate = MaxGrowthPerDay x the product. */
struct AQUARIASIM_API FAquariaPlantGrowthFactors
{
	/** 0 while the light is off. */
	double Light = 0.0;
	double Temperature = 0.0;
	/** From the ammonia and nitrate in the water. */
	double Nitrogen = 0.0;
	/** From the free CO2 in the water (M10). */
	double Carbon = 0.0;
	/** Room to grow: falls to 0 as the plant nears FAquariaSimTuning::PlantMaxFullness. */
	double Space = 0.0;

	double GetProduct() const { return Light * Temperature * Nitrogen * Carbon * Space; }
};

/**
 * What drives algae growth now, each 0 (stops it) .. 1 (no limit). Growth rate = the algae's
 * maximum growth per day x Light x their nitrogen factor x Plants (x the room left on the glass or
 * in the water).
 */
struct AQUARIASIM_API FAquariaAlgaeGrowthFactors
{
	/** From the light level; 0 while the light is off. */
	double Light = 0.0;
	/** From the water's ammonia and nitrate, for the film on the glass. */
	double FilmNitrogen = 0.0;
	/** The same for floating algae, which need nitrogen-richer water. */
	double GreenNitrogen = 0.0;
	/** Competition from plants: 1 without plants, lower the more plant mass per litre. */
	double Plants = 1.0;
};

/**
 * What swapping a filter for a model would do with its bacteria (M14,
 * FAquariaTankSimulator::PreviewFilterSwap): they move with the biological media, spread evenly
 * over the new media that host bacteria, up to full maturity.
 */
struct AQUARIASIM_API FAquariaFilterSwapPreview
{
	/** Nitrification capacity at full maturity of the old and the new filter, mg N per day. */
	double OldBioCapacityMgNPerDay = 0.0;
	double NewBioCapacityMgNPerDay = 0.0;
	/** Maturity of each bacteria group in the new filter's media, 0..1. */
	double AobMaturity = 0.0;
	double NobMaturity = 0.0;
	/** Share of the old filter's bacteria (both groups, by capacity) the new one keeps, 0..1; 1 when it had none. */
	double KeptShare = 1.0;
	/** What the new filter can nitrify now, mg N per day (capacity x the weaker group's maturity). */
	double NewWorkingCapacityMgNPerDay = 0.0;
};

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
	/**
	 * A new tank with clean, oxygen-saturated water of carbonate hardness KhDkh at pH Ph (its
	 * inorganic carbon is what gives that pH; see AquariaCarbonate::SetKhAndPh).
	 */
	static FAquariaTankState MakeTank(const FGuid& TankId, double VolumeL, double TemperatureC, double Ph, double KhDkh);

	/**
	 * Moves a tank built from scratch (its clock at 0) to the game time the other tanks have reached,
	 * SimSeconds, as if it had been built then (M23, a tank bought for the room): its clock, every
	 * time it holds (equipment and media installed, plants planted, fish died) by the same amount,
	 * and its care tally opened on that day. Returns false, changing nothing, for a time that is
	 * negative or not finite.
	 */
	static bool StartAt(FAquariaTankState& Tank, double SimSeconds);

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

	/**
	 * Replaces Fraction (0..1) of the water with oxygen-saturated source water at tank temperature,
	 * holding the tuning's source-water nitrate, KH and pH (it brings back carbonate hardness).
	 */
	static void ApplyWaterChange(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Fraction);

	/**
	 * Doses buffer (sodium bicarbonate), raising the carbonate hardness by Tuning.BufferDoseDkh, or
	 * less so that it stays at most AquariaCarbonate::MaxBufferedKhDkh (M10). The pH steadies and
	 * rises a little. Returns the KH added, dKH (0 when the water is already at that limit).
	 */
	static double AddBuffer(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * Cleans or replaces one medium. Rinsing does nothing for what a chemical medium has taken up;
	 * replacing empties it (the ammonia a zeolite held leaves the tank with it). Returns false if
	 * the filter or slot does not exist.
	 */
	static bool CleanMedia(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/**
	 * Puts a new medium of another kind into a slot (M11), such as zeolite in place of activated
	 * carbon: the old medium leaves with its debris, bacteria and load (their nitrogen recorded as
	 * removed by maintenance), and the slot keeps its id. A slot takes media of its own process
	 * only. Returns false, changing nothing, if the filter or slot does not exist, Medium's process
	 * differs from the slot's, or Medium is not usable (IsUsableMedium).
	 */
	static bool ReplaceMedia(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium);

	/**
	 * True when Medium is usable: a media id, a filtration process, every amount finite and not
	 * negative, efficiencies within 0..1, and a chemical target only on a chemical medium.
	 * Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableMedium(const FAquariaMediaSlotSpec& Medium, const FString& Where, TArray<FString>& OutErrors);

	// ---------------------------------------------------------------- Lights and air pumps (M13)

	/**
	 * Installs a light of a model on a timer (OnHour..OffHour, each kept within 0..24). An invalid
	 * LightId gets a new random id. The returned reference is valid until Lights changes.
	 */
	static FAquariaLightState& InstallLight(FAquariaTankState& Tank, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour);

	/**
	 * Sets a light's timer. Returns false, changing nothing, if the light does not exist or an hour
	 * is not within 0..24.
	 */
	static bool SetLightSchedule(FAquariaTankState& Tank, const FGuid& LightId, double OnHour, double OffHour);

	/** Switches a light on or off (its timer still decides when a switched-on light is lit). Returns false if the light does not exist. */
	static bool SetLightPowered(FAquariaTankState& Tank, const FGuid& LightId, bool bPowered);

	/**
	 * Puts a light of another model in a light's place: it keeps the id, the timer and the switch;
	 * its energy meter starts at 0. Returns false, changing nothing, if the light does not exist or
	 * Model is not usable (IsUsableLight).
	 */
	static bool ReplaceLight(FAquariaTankState& Tank, const FGuid& LightId, const FAquariaLightSpec& Model);

	/**
	 * True when Model is usable: a model id, power within 0..MaxPowerW and intensity within
	 * 0..MaxIntensity. Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableLight(const FAquariaLightSpec& Model, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * Installs an air pump of a model, running in Mode (Off if Mode is not one of the modes). An
	 * invalid AirPumpId gets a new random id. The returned reference is valid until AirPumps changes.
	 */
	static FAquariaAirPumpState& InstallAirPump(FAquariaTankState& Tank, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** Sets when an air pump runs. Returns false if the pump does not exist or Mode is not one of the modes. */
	static bool SetAirPumpMode(FAquariaTankState& Tank, const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/**
	 * Puts an air pump of another model in a pump's place: it keeps the id and the mode; its energy
	 * meter starts at 0. Returns false, changing nothing, if the pump does not exist or Model is not
	 * usable (IsUsableAirPump).
	 */
	static bool ReplaceAirPump(FAquariaTankState& Tank, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model);

	/**
	 * True when Model is usable: a model id, power within 0..MaxPowerW and airflow within
	 * 0..MaxAirflowLph. Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableAirPump(const FAquariaAirPumpSpec& Model, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * Installs an automatic feeder of a model (M15), its hopper full, feeding PortionMg (clamped to
	 * the model's range) at the hours of Hours that make a usable schedule (MakeFeedingSchedule).
	 * An invalid FeederId gets a new random id. The returned reference is valid until Feeders changes.
	 */
	static FAquariaFeederState& InstallFeeder(FAquariaTankState& Tank, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered);

	/**
	 * Sets the hours a feeder feeds (in any order; kept ascending). Returns false, changing nothing,
	 * if the feeder does not exist or the hours are not a usable schedule for it (IsValidFeedingSchedule).
	 */
	static bool SetFeederSchedule(FAquariaTankState& Tank, const FGuid& FeederId, const TArray<double>& Hours);

	/** Sets the food each feeding drops, mg. Returns false, changing nothing, if the feeder does not exist or the portion is outside its range. */
	static bool SetFeederPortion(FAquariaTankState& Tank, const FGuid& FeederId, double PortionMg);

	/** Switches a feeder on or off. Returns false if it does not exist. */
	static bool SetFeederPowered(FAquariaTankState& Tank, const FGuid& FeederId, bool bPowered);

	/**
	 * Fills a feeder's hopper. Returns the food added, mg (0 when it was full), or a negative value if
	 * the feeder does not exist. The food is outside the tank until it is dropped.
	 */
	static double RefillFeeder(FAquariaTankState& Tank, const FGuid& FeederId);

	/**
	 * Puts a feeder of another model in a feeder's place, filled: it keeps the id, the switch, the
	 * schedule (its first MaxFeedingsPerDay hours, if the new model gives fewer) and the portion
	 * (brought into the new model's range); its counters start at 0. Returns false, changing nothing,
	 * if the feeder does not exist or Model is not usable (IsUsableFeeder).
	 */
	static bool ReplaceFeeder(FAquariaTankState& Tank, const FGuid& FeederId, const FAquariaFeederSpec& Model);

	/**
	 * Services a piece of the tank's equipment (M16): its condition goes back to 1 (new), so it
	 * works again if it had failed. A filter's own pump gets its impeller cleaned and replaced (its
	 * flow is updated at once), an air pump a new diaphragm (its air-driven filters take the air at
	 * once), a heater is replaced by a new one of its model (keeping its setpoint and switch) and a
	 * feeder's drum is cleaned, clearing a jam. (The game charges for it around this call, M18.) Returns false,
	 * changing nothing, for an id the tank does not have, a light or an air-driven filter (neither
	 * wears). OutKind, when given, gets what the id is (also when refused).
	 */
	static bool ServiceEquipment(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/** What kind the tank's equipment with this id is; false when the tank has none with it. */
	static bool FindEquipmentKind(const FAquariaTankState& Tank, const FGuid& EquipmentId, EAquariaEquipmentKind& OutKind);

	/**
	 * Takes a heater, light, air pump or feeder out of the tank (M22: the player removed it). Its
	 * energy and feeding tallies go with it. A feeder's hopper food goes too: dry food outside the
	 * water, never part of the system's nitrogen. The air-driven filters take the air and light
	 * left at once (default tuning; the host refreshes them with its own). Returns false, changing
	 * nothing, for an id the tank does not have and for a filter: a tank keeps its filter, which is
	 * swapped (ReplaceFilter), not removed. OutKind, when given, gets what the id is (also when refused).
	 */
	static bool RemoveEquipment(FAquariaTankState& Tank, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind = nullptr);

	/**
	 * True when Model is usable: a model id, a hopper within (0, MaxHopperCapacityMg], portions
	 * with 0 < MinPortionMg <= MaxPortionMg <= MaxPortionLimitMg and 1..MaxFeedingsLimit feedings a
	 * day. Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableFeeder(const FAquariaFeederSpec& Model, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * True when Hours (ascending) is a usable schedule for a feeder giving at most MaxFeedings a day:
	 * each hour within 0..24 (24 excluded), at least MinFeedingGapHours apart, also from the last to
	 * the first around midnight. No hours at all is a usable (idle) schedule. Otherwise appends one
	 * message per problem, each starting with Where.
	 */
	static bool IsValidFeedingSchedule(const TArray<double>& Hours, int32 MaxFeedings, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * A usable schedule from any hours: sorted, those off the clock dropped, then each kept only if it
	 * stands MinFeedingGapHours from those kept before it (and around midnight from the first), at
	 * most MaxFeedings.
	 */
	static TArray<double> MakeFeedingSchedule(const TArray<double>& Hours, int32 MaxFeedings);

	/**
	 * The tank's light level at an hour of the day (0..24): the intensities of its lit lights added
	 * up, at most FAquariaLightSpec::MaxIntensity; 0 in the dark.
	 */
	static double GetLightLevelAt(const FAquariaTankState& Tank, double HourOfDay);

	/** The tank's light level now (GetLightLevelAt the tank's hour of the day). */
	static double GetLightLevel(const FAquariaTankState& Tank);

	/** Hours a day some light of the tank is lit, 0..24 (to the minute). */
	static double GetLightHoursPerDay(const FAquariaTankState& Tank);

	/**
	 * How fast the water exchanges gases with the room, per hour: the still surface, the filters'
	 * flow (as it is now) and AirflowLph of air through air stones (step 5 uses the air pumps that
	 * run). Oxygen moves toward saturation at this rate, CO2 toward the air's a little slower.
	 */
	static double GetGasExchangePerHour(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph);

	/**
	 * As GetGasExchangePerHour, if the air pumps pushed AirflowLph in all: the air-driven filters
	 * (M14) take equal shares of it and flow as much as it lifts, the other filters keep their flow
	 * now. With no air-driven filter it equals GetGasExchangePerHour. For the panels' "while it
	 * runs" figures, so a pump that drives a sponge filter is credited with the flow it drives.
	 */
	static double GetGasExchangePerHourAtAirflow(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph);

	/** Air the tank's air pumps would push at this light level (0 = dark), L/h: those whose mode has them running. */
	static double GetRunningAirflowLph(const FAquariaTankState& Tank, double LightLevel);

	// ---------------------------------------------------------------- Filter types and swaps (M14)

	/**
	 * Gives the tank's air-driven filters the air its pumps push at this light level, shared
	 * equally (DrivingAirLph), and updates their flow. Step 0 does this every step; the light and
	 * air pump actions do it at once, so the panels show the new flow.
	 */
	static void UpdateAirDrivenFilters(FAquariaTankState& Tank, double LightLevel, const FAquariaSimTuning& Tuning);

	/**
	 * Puts a filter of another model in a filter's place. It keeps the filter's id, tank and
	 * switch; its pump is new and its energy meter starts at 0. Its media are the model's, new;
	 * what the old media held (debris, a chemical medium's load) leaves the tank, recorded as
	 * removed by maintenance. The bacteria move with the biological media: each group's population
	 * (capacity x maturity, summed) is spread evenly over the new media that host bacteria, up to
	 * full maturity, and what does not fit is lost (PreviewFilterSwap). Returns false, changing
	 * nothing, if the filter does not exist or Model is not usable (IsUsableFilterModel).
	 */
	static bool ReplaceFilter(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FAquariaFilterModelSpec& Model);

	/** What ReplaceFilter would do with this filter's bacteria if it swapped it for Model. */
	static FAquariaFilterSwapPreview PreviewFilterSwap(const FAquariaFilterState& Filter, const FAquariaFilterModelSpec& Model);

	/**
	 * True when Model is usable: a model id; flow, power and rated volume finite and at least 0;
	 * media resistance 0..1; surface agitation and air lift within their bounds; every medium
	 * usable (IsUsableMedium). Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableFilterModel(const FAquariaFilterModelSpec& Model, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * Surface gas exchange the filters' flow gives now, as filter turnovers per hour: each filter's
	 * flow x its SurfaceAgitation, over the volume. GetGasExchangePerHour uses it.
	 */
	static double GetAgitatingTurnoversPerHour(const FAquariaTankState& Tank);

	// ---------------------------------------------------------------- Heat and heaters (M12)

	/**
	 * Installs a heater of a model, its thermostat set to SetpointC (kept within the model's dial).
	 * An invalid HeaterId gets a new random id. The returned reference is valid until Heaters changes.
	 */
	static FAquariaHeaterState& InstallHeater(FAquariaTankState& Tank, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC);

	/**
	 * Sets a heater's thermostat, kept within its dial (MinSetpointC..MaxSetpointC). Returns false,
	 * changing nothing, if the heater does not exist or SetpointC is not a number.
	 */
	static bool SetHeaterSetpoint(FAquariaTankState& Tank, const FGuid& HeaterId, double SetpointC);

	/** Switches a heater on or off. Returns false if the heater does not exist. */
	static bool SetHeaterPowered(FAquariaTankState& Tank, const FGuid& HeaterId, bool bPowered);

	/**
	 * Puts a heater of another model in a heater's place: it keeps the id, the switch and the
	 * setpoint (kept within the new model's dial); its energy meter starts at 0. Returns false,
	 * changing nothing, if the heater does not exist or Model is not usable (IsUsableHeater).
	 */
	static bool ReplaceHeater(FAquariaTankState& Tank, const FGuid& HeaterId, const FAquariaHeaterSpec& Model);

	/**
	 * True when Model is usable: a model id, power within 0..MaxPowerW, a dial within 0..50 degC
	 * whose low end is not above its high end, and a switching band within 0..MaxThermostatBandC.
	 * Otherwise appends one message per problem, each starting with Where.
	 */
	static bool IsUsableHeater(const FAquariaHeaterSpec& Model, const FString& Where, TArray<FString>& OutErrors);

	/**
	 * Heat a tank of these inside dimensions loses per degC its water is warmer than the room,
	 * W/K: the wetted glass walls (water height x perimeter), the water surface and the floor,
	 * each at its tuning coefficient. Not a number or negative sizes give 0.
	 */
	static double GetHeatLossWPerK(double WidthCm, double DepthCm, double WaterHeightCm, const FAquariaSimTuning& Tuning);

	/** Heat to warm the tank's water by 1 degC, J/K. */
	static double GetHeatCapacityJPerK(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/** The room's temperature now (at the tank's game time), degC. */
	static double GetRoomTemperatureC(const FAquariaTankState& Tank);

	/** Heat the running filter pumps give the water, W. */
	static double GetPumpHeatW(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * Heat the heaters must give to hold the water at TemperatureC in a room at RoomC, W: what the
	 * tank loses there, less the pumps' heat. 0 when the room and the pumps keep it that warm, and
	 * for a tank whose temperature is fixed (HeatLossWPerK 0).
	 */
	static double GetHeatNeededW(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double TemperatureC, double RoomC);

	/**
	 * Where the water settles in a room held at RoomC with HeaterW of heaters running without
	 * pause (and the pumps), degC. A tank whose temperature is fixed stays where it is.
	 */
	static double GetSettlingTemperatureC(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double RoomC, double HeaterW);

	/**
	 * Hours the water takes to close 63% of the gap to where it settles (heat capacity / heat
	 * loss). 0 for a tank whose temperature is fixed.
	 */
	static double GetThermalTimeConstantHours(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * The thermostat's decision at a water temperature: a heater switched on and with power heats
	 * below its switch-on point, rests above its switch-off point, and in between keeps doing what
	 * it did (bHeating).
	 */
	static bool IsHeaterCalling(const FAquariaHeaterState& Heater, double WaterTemperatureC);

	/**
	 * Water clarity for display, 0..100 %, from suspended particulates, floating algae and the tint
	 * of dissolved organics (not dissolved chemistry otherwise). Equals GetParticleClarityPercent x
	 * GetAlgaeClarityPercent / 100 x GetTintTransmission.
	 */
	static double GetClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);

	/** Clarity the water would have with its particulates only (cloudiness), 0..100 %. */
	static double GetParticleClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);

	/** Clarity the water would have with its floating algae only (green water), 0..100 %. */
	static double GetAlgaeClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);

	/**
	 * Share of light the water's dissolved organics let through (its amber tint), 0..1 (M11):
	 * exp(-organics per L / TintScaleMgPerL). It also scales the light plants and algae get.
	 */
	static double GetTintTransmission(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);

	/** What drives algae growth in this tank at a light level (0..MaxIntensity); Step uses the same factors at the light level of the moment. */
	static FAquariaAlgaeGrowthFactors GetAlgaeGrowthFactors(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double LightLevel);

	/**
	 * How fast a thin algae film on the glass grows under this tank's lights (their levels and
	 * timers, through the water's tint), water and plants, averaged over a day: growth minus
	 * die-off, per day (below 0 it fades).
	 */
	static double GetAlgaeFilmNetGrowthPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/** The same for floating algae (green water). */
	static double GetAlgaeGreenNetGrowthPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/** Algae film that fully coats this tank's glass, mg. */
	static double GetAlgaeFilmCapacityMg(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning);

	/** How much of the glass the algae film covers, 0..1. */
	static double GetAlgaeFilmCoverage(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * Scrubs the glass: AlgaeScrubRemovedFraction of the film comes loose and drifts in the water as
	 * degradable particulates (with its nitrogen) until the filter catches it, a water change takes
	 * it out or it decomposes. Returns the dry mass knocked loose, mg (0 on clean glass).
	 */
	static double ScrubGlass(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * Takes every dead fish out of the tank (M9): the nitrogen still in their bodies leaves the
	 * system (RemovedWithDeadFishMgN). Returns how many were removed.
	 */
	static int32 RemoveDeadFish(FAquariaTankState& Tank);

	/**
	 * Takes a living fish out of the tank (M21: rehomed). Its tissue was never in the system; the
	 * nitrogen of its last meals not yet excreted (PendingExcretionMgN) is left in the water as
	 * ammonia, with the alkalinity excretion adds (a labelled simplification), so the system's
	 * nitrogen is unchanged and the ledger needs no entry. Returns false for an unknown fish.
	 */
	static bool RemoveFish(FAquariaTankState& Tank, const FGuid& FishId);

	/**
	 * Adds or replaces species table entries by SpeciesId (M9). Entries for other species are
	 * kept. Returns how many entries were added or changed. Entries are not validated here
	 * (FAquariaSimulation::SetSpecies refuses invalid ones).
	 */
	static int32 SetSpecies(FAquariaTankState& Tank, const TArray<FAquariaTankSpecies>& Entries);

	/** The light plants and algae get now: GetLightLevel x GetTintTransmission (tinted water dims it, M11). */
	static double GetLightInWater(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/** A plant's light factor at a light level (0..MaxIntensity): Level / (Level + its LightHalfSaturation), 0 in the dark. */
	static double GetPlantLightFactor(double LightLevel, const FAquariaPlantSpec& Spec);

	/** Whether TrimPlant would cut this plant: it is larger than FAquariaSimTuning::TrimTargetFullness. */
	static bool CanTrimPlant(const FAquariaPlantState& Plant, const FAquariaSimTuning& Tuning);

	/** What limits a plant's growth in this tank now (for explanations; Step uses the same factors). */
	static FAquariaPlantGrowthFactors GetPlantGrowthFactors(const FAquariaTankState& Tank, const FAquariaPlantState& Plant, const FAquariaSimTuning& Tuning);

	/**
	 * Plants an aquascape item: adds its plant at Fullness (share of full-grown) of
	 * Spec.FullDryMassMg x Scale^2, holding Spec.NitrogenFraction of that as nitrogen, which the
	 * ledger records as added with plants. The caller makes sure the item has no plant yet. The
	 * returned reference is valid until Plants changes.
	 */
	static FAquariaPlantState& AddPlant(FAquariaTankState& Tank, const FGuid& ItemId, const FAquariaPlantSpec& Spec, double Scale, double Fullness);

	/**
	 * Gives a plant a new spec and item scale, keeping its fullness: its dry mass and nitrogen
	 * change with its full-grown size, and the ledger records the nitrogen as added or removed
	 * with plants.
	 */
	static void UpdatePlant(FAquariaTankState& Tank, FAquariaPlantState& Plant, const FAquariaPlantSpec& Spec, double Scale);

	/** Removes an item's plant; the ledger records its nitrogen as removed with plants. Returns false if the item has none. */
	static bool RemovePlant(FAquariaTankState& Tank, const FGuid& ItemId);

	/**
	 * Cuts a plant back to TrimTargetFullness of full-grown. The trimmings are thrown away, so
	 * their nitrogen leaves the tank (recorded as removed by trimming). Returns the dry mass cut,
	 * mg: 0 if the plant is no larger than that or the item has no plant.
	 */
	static double TrimPlant(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& ItemId);
};
