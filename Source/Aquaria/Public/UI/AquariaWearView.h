#pragma once

#include "CoreMinimal.h"
#include "AquariaWaterGuidance.h"
#include "UI/AquariaPriceView.h"

struct FAquariaAirPumpState;
struct FAquariaFeederState;
struct FAquariaFilterState;
struct FAquariaHeaterState;

/**
 * How worn a part of a tank's equipment is, for its card (M16): its condition, how long it has
 * left at its use, and the service that makes it new. The filtration panel's filter card and the
 * equipment panel's heater, air pump and feeder cards show one each.
 */
struct AQUARIA_API FAquariaWearView
{
	/** Whether it wears at all (it has a life): a light and an air-driven filter do not, and show no condition. */
	bool bWears = false;

	/** 1 when new .. 0 once failed. */
	double Condition = 1.0;

	bool bFailed = false;

	/** Safe; Caution below AquariaWear::ServiceSoonCondition; Danger once failed. */
	EAquariaWaterBand Band = EAquariaWaterBand::Safe;

	/** The condition, how long it has left as it is used now, and what failing does. */
	FText Text;

	/** The service button: what it is called, and what it does. */
	FText ServiceLabel;
	FText ServiceTip;

	/** False while it is as new (AquariaWearView::AsNewCondition): there is nothing to service yet. */
	bool bCanService = false;

	/** What the service costs and whether the funds cover it (M18; ApplyServicePrice). The panel offers it only when both are true. */
	FAquariaPriceView ServicePrice;
};

/** Builds FAquariaWearView for each kind that wears (M16). */
namespace AquariaWearView
{
	/** A part at least this good is as new: no service is offered (a gameplay rule). */
	inline constexpr double AsNewCondition = 0.99;

	/** A filter's own pump; an air-driven filter has none (bWears false). */
	AQUARIA_API FAquariaWearView ForFilterPump(const FAquariaFilterState& Filter);

	/** A heater, wearing while switched on. */
	AQUARIA_API FAquariaWearView ForHeater(const FAquariaHeaterState& Heater);

	/** An air pump, wearing while it runs: LitHoursPerDay sets how long it runs in the lights-off mode. */
	AQUARIA_API FAquariaWearView ForAirPump(const FAquariaAirPumpState& Pump, double LitHoursPerDay);

	/** A feeder's drum, wearing with each feeding. */
	AQUARIA_API FAquariaWearView ForFeeder(const FAquariaFeederState& Feeder);

	/** "about 12 days", "about a day" or "less than a day". */
	AQUARIA_API FText DaysLeftText(double Days);

	/** Puts the service's price (M18) on the wear view: in ServicePrice, the button's label and its tip. */
	AQUARIA_API void ApplyServicePrice(FAquariaWearView& Wear, double Coins, const FAquariaEconomyState* Economy);
}
