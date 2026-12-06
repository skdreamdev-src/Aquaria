#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

class UAquariaAirPumpDefinition;
class UAquariaEquipmentCatalog;
class UAquariaHeaterDefinition;
class UAquariaLightDefinition;
class UAquariaSpeciesDefinition;
struct FAquariaAirPumpState;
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
	/** The definition's care notes (may be empty). */
	FText Notes;
	TArray<FAquariaHeaterSwapView> Swaps;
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
	FText Notes;
	TArray<FAquariaEquipmentSwapView> Swaps;
	/** It drives the tank's sponge filter (M14): the mode buttons then say what each mode does to the filter. */
	bool bDrivesFilter = false;

	FAquariaAirPumpView();
};

/** The equipment panel (M12, M13): the room, what keeping the water warm takes, the tank's heaters, lights and air pumps. */
struct AQUARIA_API FAquariaEquipmentView
{
	bool bHasTank = false;
	/** Caution while a warning stands, otherwise Safe. */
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
	/** What needs attention, most serious first. */
	TArray<FText> Warnings;

	const FAquariaHeaterView* FindHeater(const FGuid& HeaterId) const;
	const FAquariaLightView* FindLight(const FGuid& LightId) const;
	const FAquariaAirPumpView* FindAirPump(const FGuid& AirPumpId) const;
};

/** What the equipment view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaEquipmentViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	/** Definitions of the installed heaters, matched by model id (null entries skipped): they name them and give their care notes. */
	TArray<const UAquariaHeaterDefinition*> HeaterModels;
	/** The heaters the player can swap in (optional). */
	const UAquariaEquipmentCatalog* Catalog = nullptr;
	/** The species living in the tank (null entries skipped): the setpoint is checked against their temperature ranges. */
	TArray<const UAquariaSpeciesDefinition*> Species;
	/** Why a catalog heater cannot go into this tank, by model id (AAquariaTankActor::CanFitHeater); absent when it fits. */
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

	/** "Off", "Always" or "At night" (the mode button's label). */
	AQUARIA_API FText AirPumpModeLabel(EAquariaAirPumpMode Mode);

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
