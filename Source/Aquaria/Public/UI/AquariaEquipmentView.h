#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaWearView.h"

class UAquariaAirPumpDefinition;
class UAquariaEquipmentCatalog;
class UAquariaFeederDefinition;
class UAquariaHeaterDefinition;
class UAquariaLightDefinition;
class UAquariaObjectiveCatalog;
class UAquariaSpeciesDefinition;
struct FAquariaProgressionState;
struct FAquariaAirPumpState;
struct FAquariaFeederState;
struct FAquariaHeaterState;
struct FAquariaLightState;
enum class EAquariaAirPumpMode : uint8;
struct FAquariaSimTuning;
struct FAquariaTankState;

/** Another piece of equipment the player can put in an installed one's place (from the tank's equipment catalog). */
struct AQUARIA_API FAquariaEquipmentSwapView
{
	/** The model to put in (found again in the tank's equipment catalog when the swap is done). */
	FName ModelId;
	/** "Swap for: Compact heater, 300 W" */
	FText Label;
	/** What it would do in this tank and room, or why it cannot go in. */
	FText Consequence;
	/** False when it does not fit the tank (Consequence says why): the panel shows it disabled. */
	bool bFits = true;
	/** What it costs and whether the funds cover it (M18): the panel shows it disabled when they do not. Label and Consequence include it. */
	FAquariaPriceView Price;
	/** Locked (M20): the player has not unlocked it yet. Label says so and Consequence starts with what unlocks it; the panel shows it disabled. */
	bool bLocked = false;
};

using FAquariaHeaterSwapView = FAquariaEquipmentSwapView;

/** One heater on the equipment panel. */
struct AQUARIA_API FAquariaHeaterView
{
	FGuid HeaterId;
	FName ModelId;
	/** "Compact heater, 200 W" (the definition's name, or one made from the id) */
	FText Title;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Heating until the water reaches 25.3 °C." / "Resting: it heats again when the water falls below 24.8 °C." / "Off: ..." */
	FText Status;
	/** "Set to 25 °C (dial 18 to 32 °C)." */
	FText Setpoint;
	double SetpointC = 0.0;
	/** Whether one click (AquariaEquipmentView::SetpointStepC) up or down stays on the dial. */
	bool bCanRaise = false;
	bool bCanLower = false;
	bool bPowered = false;
	/** "200 W · 1.42 kWh used" ("Off · ..." while switched off) */
	FText Power;
	/** How worn its thermostat is, and replacing it (M16). */
	FAquariaWearView Wear;
	/** The definition's care notes (may be empty). */
	FText Notes;
	TArray<FAquariaHeaterSwapView> Swaps;
	/** The Remove button's tip (M22): what taking it out does. Removing asks for confirmation and refunds nothing. */
	FText RemoveTip;
};

/** One light on the equipment panel (M13). */
struct AQUARIA_API FAquariaLightView
{
	FGuid LightId;
	FName ModelId;
	/** "Planted LED bar" (the definition's name, or one made from the id) */
	FText Title;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Lit until 20:00." / "Dark until 10:00 (its timer)." / "Switched off: ..." */
	FText Status;
	/** "Timer: on at 10:00, off at 20:00 (10 hours a day)." */
	FText Timer;
	double OnHour = 0.0;
	double OffHour = 0.0;
	bool bPowered = false;
	/** "Brightness 1.0: most plants grow well under it." */
	FText Brightness;
	/** "20 W · 0.40 kWh used" ("Off · ..." while switched off) */
	FText Power;
	FText Notes;
	TArray<FAquariaEquipmentSwapView> Swaps;
	/** The Remove button's tip (M22), as FAquariaHeaterView::RemoveTip. */
	FText RemoveTip;
};

/** One air pump on the equipment panel (M13). */
struct AQUARIA_API FAquariaAirPumpView
{
	FGuid AirPumpId;
	FName ModelId;
	FText Title;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Running: bubbles stir the surface." / "Resting until the lights go off." / "Off." */
	FText Status;
	EAquariaAirPumpMode Mode;
	/** What its mode means: "Runs at night, while the lights are off: ..." */
	FText ModeText;
	/** "While it runs the surface trades gas about 75% faster: more oxygen, less CO2." */
	FText Effect;
	/** "4 W · 0.05 kWh used" */
	FText Power;
	/** How worn its diaphragm is, and fitting a new one (M16). */
	FAquariaWearView Wear;
	FText Notes;
	TArray<FAquariaEquipmentSwapView> Swaps;
	/** It drives the tank's sponge filter (M14): the mode buttons then say what each mode does to the filter. */
	bool bDrivesFilter = false;
	/** The Remove button's tip (M22), as FAquariaHeaterView::RemoveTip. */
	FText RemoveTip;

	FAquariaAirPumpView();
};

/** One feeding time on a feeder's card (M15). */
struct AQUARIA_API FAquariaFeedingTimeView
{
	/** Hour of the day, 0..24 (24 excluded). */
	double Hour = 0.0;
	/** "11:00" */
	FText Time;
	/** Whether moving it one step (AquariaEquipmentView::FeedingStepHours) earlier or later keeps a usable schedule. */
	bool bCanMoveEarlier = false;
	bool bCanMoveLater = false;
};

/** One automatic feeder on the equipment panel (M15). */
struct AQUARIA_API FAquariaFeederView
{
	FGuid FeederId;
	FName ModelId;
	FText Title;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Next feeding at 18:00: 300 mg." / "Switched off: it does not feed." / "Hopper empty: it misses its feedings until you refill it." */
	FText Status;
	bool bPowered = false;
	/** Its feeding times, earliest first. */
	TArray<FAquariaFeedingTimeView> Times;
	/** "Feeds at 11:00 and 18:00: 2 of at most 4 feedings a day." / "No feeding times set: it does not feed." */
	FText Schedule;
	/** Whether a feeding can be added (fewer than the model allows, and a free hour on the clock); at AddHour. */
	bool bCanAddFeeding = false;
	double AddHour = 0.0;
	/** "300 mg a feeding, 600 mg a day: about 75% of what the fish eat in a day (800 mg)." */
	FText Portion;
	double PortionMg = 0.0;
	/** The portion one click up or down sets (AquariaEquipmentView::StepPortion), and whether it differs from this one. */
	double RaisedPortionMg = 0.0;
	double LoweredPortionMg = 0.0;
	bool bCanRaisePortion = false;
	bool bCanLowerPortion = false;
	/** "Hopper: 8.4 g of 10 g, about 14 days at this schedule." */
	FText Hopper;
	/** Food in the hopper as a share of what it holds, 0..1. */
	double HopperFill = 0.0;
	/** False when the hopper is full. */
	bool bCanRefill = false;
	/** The Refill button (M18): "Refill (4 coins)", what it adds and costs, and the price of the food it adds. */
	FText RefillLabel;
	FText RefillTip;
	FAquariaPriceView RefillPrice;
	/** "Given 12 feedings (3.6 g); missed 2." */
	FText Record;
	/** How worn its drum is, and cleaning it (M16). */
	FAquariaWearView Wear;
	FText Notes;
	TArray<FAquariaEquipmentSwapView> Swaps;
	/** The Remove button's tip (M22), as FAquariaHeaterView::RemoveTip. */
	FText RemoveTip;
};

/** The equipment panel (M12, M13, M15): the room, what keeping the water warm takes, the tank's heaters, lights, air pumps and feeders. */
struct AQUARIA_API FAquariaEquipmentView
{
	bool bHasTank = false;
	/** Danger while a part has failed, Caution while another warning stands, otherwise Safe. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Room: 20.5 °C now, 19 °C to 23 °C over the day (coldest around 04:00)." */
	FText Room;
	/** "Water: 25.0 °C. It follows the heater and the room slowly: about 18 h to close most of a gap." */
	FText Water;
	/**
	 * What holding the setpoint takes in this room, from the tank's heat loss: "Holding 25 °C takes
	 * about 54 W on average and 83 W when the room is coldest: the heater runs about 27% of the
	 * time and uses about 1.3 kWh a day." Empty without a heater, or for a tank whose temperature
	 * is fixed.
	 */
	FText Need;
	TArray<FAquariaHeaterView> Heaters;
	/** Shown instead of heater cards when there are none. */
	FText Empty;
	/** The light's day: "Lights: on 10 hours a day (10:00 to 20:00)." */
	FText LightDay;
	TArray<FAquariaLightView> Lights;
	/** Shown instead of light cards when there are none. */
	FText NoLights;
	TArray<FAquariaAirPumpView> AirPumps;
	/** Shown instead of air pump cards when there are none (M22). */
	FText NoAirPumps;
	TArray<FAquariaFeederView> Feeders;
	/** Shown instead of feeder cards when there are none (M22). */
	FText NoFeeders;
	/**
	 * What the player can buy for a kind the tank has none of (M22; AquariaEquipmentView::GetHeaterInstalls
	 * and the like): every catalog model of the kind, "Install: Compact heater (40 coins)", with what
	 * it would do here and how it comes set, its price and lock, or why it does not fit. Empty for a
	 * kind the tank has (its part is swapped instead) and without a catalog. A filter is always
	 * swapped, never installed.
	 */
	TArray<FAquariaEquipmentSwapView> HeaterInstalls;
	TArray<FAquariaEquipmentSwapView> LightInstalls;
	TArray<FAquariaEquipmentSwapView> AirPumpInstalls;
	TArray<FAquariaEquipmentSwapView> FeederInstalls;
	/** What needs attention, most serious first. */
	TArray<FText> Warnings;

	const FAquariaHeaterView* FindHeater(const FGuid& HeaterId) const;
	const FAquariaLightView* FindLight(const FGuid& LightId) const;
	const FAquariaAirPumpView* FindAirPump(const FGuid& AirPumpId) const;
	const FAquariaFeederView* FindFeeder(const FGuid& FeederId) const;
};

/** What the equipment view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaEquipmentViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	/** Definitions of the installed heaters, matched by model id (null entries skipped): they name them and give their care notes. */
	TArray<const UAquariaHeaterDefinition*> HeaterModels;
	/** The equipment the player can swap in, or install for a kind the tank has none of (optional). */
	const UAquariaEquipmentCatalog* Catalog = nullptr;
	/** The species living in the tank (null entries skipped): the setpoint is checked against their temperature ranges. */
	TArray<const UAquariaSpeciesDefinition*> Species;
	/** Why a catalog heater cannot go into this tank (in the installed one's place, or new), by model id (AAquariaTankActor::CanFitHeater); absent when it fits. */
	TMap<FName, FText> HeaterFitProblems;
	/** Aquascape items standing against the installed heater (AAquariaTankActor::GetItemsCrowdingHeater): each gets a warning. */
	TArray<FText> ItemsCrowdingHeater;
	/** Definitions of the installed lights and air pumps, matched by model id (null entries skipped). */
	TArray<const UAquariaLightDefinition*> LightModels;
	TArray<const UAquariaAirPumpDefinition*> AirPumpModels;
	/** Why a catalog light or air pump cannot go into this tank, by model id (AAquariaTankActor::CanFitLight, CanFitAirPump). */
	TMap<FName, FText> LightFitProblems;
	TMap<FName, FText> AirPumpFitProblems;
	/** Aquascape items standing against the installed air stone (AAquariaTankActor::GetItemsCrowdingAirStone). */
	TArray<FText> ItemsCrowdingAirStone;
	/** Definitions of the installed feeders, matched by model id (null entries skipped), and why a catalog feeder cannot go in (AAquariaTankActor::CanFitFeeder). */
	TArray<const UAquariaFeederDefinition*> FeederModels;
	TMap<FName, FText> FeederFitProblems;
	/** The player's coins (M18), for what swaps, services and refills cost them; null when not known (all affordable). */
	const FAquariaEconomyState* Economy = nullptr;
	/** The player's progression (M20), for what is unlocked; null when not known (all unlocked). */
	const FAquariaProgressionState* Progression = nullptr;
	/** The objectives, to name those an unlock needs (optional). */
	const UAquariaObjectiveCatalog* Objectives = nullptr;
};

/** What keeping the water at a setpoint takes over one day in the tank's room (from the heat model). */
struct AQUARIA_API FAquariaHeatNeed
{
	/** Heat the heaters must give, averaged over the day and at the room's coldest hour, W. */
	double AverageW = 0.0;
	double ColdestW = 0.0;
	/** The room's coldest temperature, degC. */
	double ColdestRoomC = 0.0;
	/** What heaters of the given power can give, averaged over the day (never more than their power), W. */
	double DeliveredW = 0.0;
	/** Share of the day they heat, 0..1 (0 without power). */
	double Duty = 0.0;
	/**
	 * True when the heaters cannot hold the setpoint even with the room at its mean temperature:
	 * the water never reaches the setpoint and settles below it, so they count as running all day.
	 * (Heaters that hold it at the mean but not at the coldest hour let it cool at night.)
	 */
	bool bTooWeak = false;
	/** Electrical energy they use a day, kWh (all of it heats the water). */
	double KWhPerDay = 0.0;
};

/**
 * Builds the equipment panel's content from simulation state, with no engine widgets, so it is
 * unit-tested. The heater adds heat while its thermostat calls for it; the water loses heat to
 * the room through the glass and the surface, and follows changes slowly because of its mass.
 * A heater can only warm: in a room warmer than the setpoint the water ends up warmer too.
 */
namespace AquariaEquipmentView
{
	AQUARIA_API FAquariaEquipmentView Build(const FAquariaEquipmentViewInput& Input);

	/** How far one click turns a heater's thermostat, degC. */
	inline constexpr double SetpointStepC = 0.5;

	/** How far one click moves a light's timer, hours. */
	inline constexpr double TimerStepHours = 1.0;

	/**
	 * A day lit longer than this, hours, feeds algae more than plants need (the panels warn; a
	 * gameplay rule of thumb, as aquarists keep planted tanks lit 8 to 10 hours).
	 */
	inline constexpr double LongPhotoperiodHours = 10.0;

	/** A timer hour moved by Hours, wrapped onto the clock (0 <= result < 24). */
	AQUARIA_API double MoveTimerHour(double Hour, double Hours);

	/**
	 * Hours a day a timer set to these hours lights the tank (FAquariaLightState::GetTimerHoursPerDay):
	 * 0 for equal hours, and for 24 and 0, which are the same hour.
	 */
	AQUARIA_API double GetTimerHours(double OnHour, double OffHour);

	/** The lights the panel offers in a light's place (the catalog's other lights), as GetHeaterSwaps. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetLightSwaps(const FAquariaLightState& Light, const FAquariaTankState& Tank,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** The air pumps the panel offers in an air pump's place (the catalog's other air pumps), as GetHeaterSwaps. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetAirPumpSwaps(const FAquariaAirPumpState& Pump, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/**
	 * How much faster the surface trades gas with this airflow running than without it, as a share
	 * (0.75 = 75% faster). An air-driven filter (M14) counts as flowing what this air lifts while it
	 * runs and standing still without it (FAquariaTankSimulator::GetGasExchangePerHourAtAirflow), so
	 * the figure is the same whether the pump runs now or not.
	 */
	AQUARIA_API double GetAirExchangeGain(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph);

	/** Water the tank's air-driven filters (M14) would lift with this much air shared among them, L/h, in all; 0 without any. */
	AQUARIA_API double GetAirDrivenFlowLph(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph);

	/** How far one click moves a feeding time, hours (M15). */
	inline constexpr double FeedingStepHours = 1.0;

	/** How much one click changes a feeder's portion, mg. */
	inline constexpr double PortionStepMg = 50.0;

	/**
	 * A feeder's food a day above this share of the fish's daily ration counts as overfeeding (a
	 * warning): the fish cannot eat it all, and what they leave rots in the water. A gameplay rule.
	 */
	inline constexpr double OverfeedingShare = 1.25;

	/** A switched-on feeder whose hopper holds fewer days of food than this is low (its card says so; under a day it is a warning). */
	inline constexpr double LowHopperDays = 3.0;

	/**
	 * Feeding hours with the one at Index moved by Hours (wrapped onto the clock) and sorted again,
	 * or empty if that is not a usable schedule for MaxFeedings a day (FAquariaTankSimulator::IsValidFeedingSchedule).
	 */
	AQUARIA_API TArray<double> MoveFeedingHour(const TArray<double>& Hours, int32 Index, double DeltaHours, int32 MaxFeedings);

	/**
	 * The portion Steps clicks of PortionStepMg from PortionMg (negative: down), on whole steps (a
	 * portion between them goes to the next one first), within MinMg..MaxMg.
	 */
	AQUARIA_API double StepPortion(double PortionMg, int32 Steps, double MinMg, double MaxMg);

	/** An amount of food as the panels show it: "300 mg", "8.4 g". */
	AQUARIA_API FText FoodText(double Mg);

	/** Feeding times joined for a sentence: "11:00", "11:00 and 18:00", "08:00, 12:00 and 18:00". */
	AQUARIA_API FText FeedingTimesText(const TArray<double>& Hours);

	/** Feeding hours without the one at Index (unchanged for an index out of range). */
	AQUARIA_API TArray<double> RemoveFeedingHour(const TArray<double>& Hours, int32 Index);

	/**
	 * Where the panel adds a feeding: the whole hour from 08:00 to 21:00 farthest from the
	 * feedings set (the earliest of equals; 11:00 when none is set), if one keeps a usable
	 * schedule. False when the feeder gives no more or no such hour is free.
	 */
	AQUARIA_API bool FindFeedingToAdd(const TArray<double>& Hours, int32 MaxFeedings, double& OutHour);

	/** The feeders the panel offers in a feeder's place (the catalog's other feeders), as GetHeaterSwaps. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetFeederSwaps(const FAquariaFeederState& Feeder, const FAquariaTankState& Tank,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** "Off", "Always" or "At night" (the mode button's label). */
	AQUARIA_API FText AirPumpModeLabel(EAquariaAirPumpMode Mode);

	/**
	 * The heaters the panel offers to install in a tank with none (M22): every catalog heater,
	 * "Install: X", with what it would do here set to its DefaultSetpointC (within its dial), or why
	 * it does not fit (FitProblems). Empty without a catalog and for a tank with a heater. Build puts
	 * prices and locks on them; the HUD installs only those that fit.
	 */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetHeaterInstalls(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** The lights the panel offers to install in a tank with none (M22), on their DefaultOnHour..DefaultOffHour timer; as GetHeaterInstalls. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetLightInstalls(const FAquariaTankState& Tank, const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** The air pumps the panel offers to install in a tank with none (M22), in the mode GetNewAirPumpMode gives; as GetHeaterInstalls. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetAirPumpInstalls(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/** The feeders the panel offers to install in a tank with none (M22): full, switched off, at their default times and portion; as GetHeaterInstalls. */
	AQUARIA_API TArray<FAquariaEquipmentSwapView> GetFeederInstalls(const FAquariaTankState& Tank, const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/**
	 * The mode a newly installed air pump comes set to (M22): its model's DefaultMode, except in a
	 * tank with an air-driven filter, which flows only on the pump's air: there it runs all the time.
	 */
	AQUARIA_API EAquariaAirPumpMode GetNewAirPumpMode(const UAquariaAirPumpDefinition& Model, const FAquariaTankState& Tank);

	/**
	 * The heaters the panel offers in a heater's place: the catalog's other heaters, each with what
	 * it would do here (enough for the coldest hour or not, the tank volume it suits) or why it does
	 * not fit (FitProblems). Empty without a catalog. The HUD swaps only to these, and only to those
	 * that fit; Build offers them on the tank's first heater only (the one the tank draws and swaps).
	 */
	AQUARIA_API TArray<FAquariaHeaterSwapView> GetHeaterSwaps(const FAquariaHeaterState& Heater, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems);

	/**
	 * What holding SetpointC takes over one day in the tank's room, with HeaterW of heaters
	 * (sampled every 15 game minutes, as if the water stayed at the setpoint; a simplification
	 * that ignores how slowly the water follows). Heaters too weak to hold it with the room at its
	 * mean temperature (bTooWeak) never bring the water up to the setpoint, so they count as
	 * running all day. All 0 for a tank whose temperature is fixed.
	 */
	AQUARIA_API FAquariaHeatNeed GetHeatNeed(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double SetpointC, double HeaterW);

	/**
	 * The water panel's temperature explanation and advice: where the water's warmth comes from
	 * (heater, room) and, when the temperature is a concern (Band Caution or Danger), what to do
	 * about it: switch the heater on, turn its setpoint into SafeMinC..SafeMaxC (the range every
	 * fish tolerates), swap a heater too weak for the room, or wait while the water follows.
	 */
	AQUARIA_API void ExplainTemperature(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double SafeMinC, double SafeMaxC, EAquariaWaterBand Band,
		FText& OutExplanation, FText& OutAction);
}
