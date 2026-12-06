#pragma once

#include "CoreMinimal.h"

struct FAquariaAirPumpState;
struct FAquariaFeederState;
struct FAquariaFilterState;
struct FAquariaHeaterState;
struct FAquariaStepReport;
struct FAquariaTankState;

/**
 * Equipment wear (M16): how fast each part wears in use, how long it has left, and the step's
 * wear. A part's condition falls from 1 to 0 over its model's life, counted in its use:
 * - a filter's own pump, hours running (faster while its mechanical media are clogged);
 * - an air pump, hours running;
 * - a heater, hours switched on;
 * - a feeder's drum, feedings given.
 * The shared values (ServiceSoonCondition, the worn pump's flow) are in AquariaWear
 * (AquariaEquipmentState.h). Wear is deterministic: a part fails when its life is used up, never
 * at random, so the panels can say how long it has left.
 */
namespace AquariaEquipmentWear
{
	/**
	 * Condition a filter's own pump loses per hour it runs as it is now, 1/h: 1 / PumpLifeHours,
	 * times (1 + AquariaWear::CloggedExtraWear x its mechanical load). 0 when it does not wear: no
	 * life, air-driven, switched off or already failed.
	 */
	AQUARIASIM_API double GetFilterPumpWearPerHour(const FAquariaFilterState& Filter);

	/** Condition a filter's pump loses a day as it runs now (24 h at its current clogging). */
	AQUARIASIM_API double GetFilterPumpWearPerDay(const FAquariaFilterState& Filter);

	/** Condition a heater loses a day switched on all day; 0 when switched off, failed or without a life. */
	AQUARIASIM_API double GetHeaterWearPerDay(const FAquariaHeaterState& Heater);

	/** Hours a day an air pump runs in its mode, with the tank's lights lit LitHoursPerDay hours a day. */
	AQUARIASIM_API double GetAirPumpRunHoursPerDay(const FAquariaAirPumpState& Pump, double LitHoursPerDay);

	/** Condition an air pump loses a day running RunHoursPerDay hours; 0 when failed or without a life. */
	AQUARIASIM_API double GetAirPumpWearPerDay(const FAquariaAirPumpState& Pump, double RunHoursPerDay);

	/** Condition a feeder's drum loses a day at its feedings while switched on; 0 when off, idle, jammed or without a life. */
	AQUARIASIM_API double GetFeederWearPerDay(const FAquariaFeederState& Feeder);

	/** Days until a part in Condition fails at WearPerDay a day; negative when it does not wear (WearPerDay 0). */
	AQUARIASIM_API double GetDaysLeft(double Condition, double WearPerDay);

	/**
	 * The step's wear, before the clock advances: each filter running on its own pump, each heater
	 * switched on and each air pump that ran during the step wears for DtSeconds. A part that passes
	 * AquariaWear::ServiceSoonCondition or fails is listed in Report.WearEvents (at the step's end).
	 * Feeders wear per feeding instead (WearFeeder).
	 */
	AQUARIASIM_API void ApplyWear(FAquariaTankState& Tank, double DtSeconds, FAquariaStepReport& Report);

	/** One feeding's wear on a feeder's drum, given at SimSeconds, reported as ApplyWear reports. */
	AQUARIASIM_API void WearFeeder(FAquariaFeederState& Feeder, double SimSeconds, FAquariaStepReport& Report);
}
