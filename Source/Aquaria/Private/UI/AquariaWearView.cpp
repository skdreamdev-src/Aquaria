#include "UI/AquariaWearView.h"

#include "AquariaEquipmentState.h"
#include "AquariaEquipmentWear.h"
#include "AquariaFilterState.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaWearView"

namespace AquariaWearViewImpl
{
	using namespace AquariaUIFormat;

	/** The parts common to every kind: condition, band, whether a service is offered. */
	FAquariaWearView Make(double Condition)
	{
		FAquariaWearView View;
		View.bWears = true;
		View.Condition = FMath::IsFinite(Condition) ? FMath::Clamp(Condition, 0.0, 1.0) : 1.0;
		View.bFailed = !(View.Condition > 0.0);
		View.Band = View.bFailed ? EAquariaWaterBand::Danger
			: View.Condition < AquariaWear::ServiceSoonCondition ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		View.bCanService = View.Condition < AquariaWearView::AsNewCondition;
		return View;
	}

	/**
	 * The text of a part still working: its condition, how long it has left at WearPerDay (or that
	 * it wears only in use), what wear costs it now (Effect, may be empty) and, when it is low, a
	 * nudge to service it.
	 */
	FText WorkingText(const FAquariaWearView& View, double WearPerDay, const FText& Lasting, const FText& Idle, const FText& Effect)
	{
		const double Days = AquariaEquipmentWear::GetDaysLeft(View.Condition, WearPerDay);
		FText Text = Days >= 0.0
			? FText::Format(Lasting, Percent(View.Condition), AquariaWearView::DaysLeftText(Days))
			: FText::Format(Idle, Percent(View.Condition));
		if (!Effect.IsEmpty())
		{
			Text = FText::Format(LOCTEXT("WithEffect", "{0} {1}"), Text, Effect);
		}
		if (View.Band == EAquariaWaterBand::Caution)
		{
			Text = FText::Format(LOCTEXT("ServiceSoon", "{0} Service it soon."), Text);
		}
		return Text;
	}

	/** "It gives 91% of its flow (worn)." once the pump's wear costs at least half a percent. */
	FText PumpEffect(double Condition, const FText& Format)
	{
		const double Factor = AquariaWear::GetWornPumpFactor(Condition);
		return Factor < 0.995 ? FText::Format(Format, Percent(Factor)) : FText::GetEmpty();
	}
}

FText AquariaWearView::DaysLeftText(double Days)
{
	// A little rounding is not a day less: 1 / (24 / 2160) is 90 days, not 89.
	constexpr double Rounding = 1.0e-6;
	if (!(Days + Rounding >= 1.0))
	{
		return LOCTEXT("LessThanADay", "less than a day");
	}
	const int32 Whole = FMath::FloorToInt32(Days + Rounding);
	return Whole == 1 ? LOCTEXT("AboutADay", "about a day") : FText::Format(LOCTEXT("AboutDays", "about {0} days"), Whole);
}

void AquariaWearView::ApplyServicePrice(FAquariaWearView& Wear, double Coins, const FAquariaEconomyState* Economy)
{
	Wear.ServicePrice = AquariaPriceView::Make(Coins, Economy);
	if (Wear.bWears)
	{
		Wear.ServiceLabel = AquariaPriceView::WithPrice(Wear.ServiceLabel, Wear.ServicePrice);
		Wear.ServiceTip = AquariaPriceView::TipWithPrice(Wear.ServiceTip, Wear.ServicePrice, Economy);
	}
}

FAquariaWearView AquariaWearView::ForFilterPump(const FAquariaFilterState& Filter)
{
	using namespace AquariaWearViewImpl;
	if (Filter.IsAirDriven() || !(Filter.PumpLifeHours > 0.0))
	{
		return FAquariaWearView();
	}
	FAquariaWearView View = Make(Filter.PumpCondition);
	View.ServiceLabel = LOCTEXT("ServicePump", "Service pump");
	View.ServiceTip = LOCTEXT("ServicePumpTip", "Clean the pump and fit a new impeller: it is as new, at full flow.");
	View.Text = View.bFailed
		? LOCTEXT("PumpFailed", "Pump broken: its impeller wore out, so the filter does not flow. Service the pump.")
		: WorkingText(View, AquariaEquipmentWear::GetFilterPumpWearPerDay(Filter),
			LOCTEXT("PumpLasting", "Pump: {0} condition, {1} before its impeller wears out (sooner while the media are clogged)."),
			LOCTEXT("PumpIdle", "Pump: {0} condition (it wears only while the filter runs)."),
			PumpEffect(View.Condition, LOCTEXT("PumpEffect", "Worn, it gives {0} of its flow.")));
	return View;
}

FAquariaWearView AquariaWearView::ForHeater(const FAquariaHeaterState& Heater)
{
	using namespace AquariaWearViewImpl;
	if (!(Heater.LifeHours > 0.0))
	{
		return FAquariaWearView();
	}
	FAquariaWearView View = Make(Heater.Condition);
	View.ServiceLabel = LOCTEXT("ReplaceHeater", "Replace heater");
	View.ServiceTip = LOCTEXT("ReplaceHeaterTip", "Put in a new heater of this model, set the same: it is as new.");
	View.Text = View.bFailed
		? LOCTEXT("HeaterFailed", "Failed: its thermostat wore out, so it does not heat. Replace it.")
		: WorkingText(View, AquariaEquipmentWear::GetHeaterWearPerDay(Heater),
			LOCTEXT("HeaterLasting", "Condition {0}, {1} switched on before its thermostat fails."),
			LOCTEXT("HeaterIdle", "Condition {0} (it wears only while switched on)."),
			FText::GetEmpty());
	return View;
}

FAquariaWearView AquariaWearView::ForAirPump(const FAquariaAirPumpState& Pump, double LitHoursPerDay)
{
	using namespace AquariaWearViewImpl;
	if (!(Pump.LifeHours > 0.0))
	{
		return FAquariaWearView();
	}
	FAquariaWearView View = Make(Pump.Condition);
	View.ServiceLabel = LOCTEXT("NewDiaphragm", "New diaphragm");
	View.ServiceTip = LOCTEXT("NewDiaphragmTip", "Fit a new diaphragm: it is as new, at full air.");
	const double RunHours = AquariaEquipmentWear::GetAirPumpRunHoursPerDay(Pump, LitHoursPerDay);
	View.Text = View.bFailed
		? LOCTEXT("AirFailed", "Diaphragm worn through: it pushes no air. Fit a new one.")
		: WorkingText(View, AquariaEquipmentWear::GetAirPumpWearPerDay(Pump, RunHours),
			LOCTEXT("AirLasting", "Diaphragm: {0} condition, {1} before it wears through at this mode."),
			LOCTEXT("AirIdle", "Diaphragm: {0} condition (it wears only while the pump runs)."),
			PumpEffect(View.Condition, LOCTEXT("AirEffect", "Worn, it pushes {0} of its air.")));
	return View;
}

FAquariaWearView AquariaWearView::ForFeeder(const FAquariaFeederState& Feeder)
{
	using namespace AquariaWearViewImpl;
	if (Feeder.LifeFeedings <= 0)
	{
		return FAquariaWearView();
	}
	FAquariaWearView View = Make(Feeder.Condition);
	View.ServiceLabel = LOCTEXT("CleanDrum", "Clean drum");
	View.ServiceTip = LOCTEXT("CleanDrumTip", "Clear and clean the drum: it is as new.");
	if (View.bFailed)
	{
		View.Text = LOCTEXT("FeederFailed", "Drum jammed: it misses its feedings until you clean it.");
		return View;
	}
	// Feedings left: the condition's share of its life (a little rounding is not a feeding).
	const int32 FeedingsLeft = FMath::Max(FMath::CeilToInt32(View.Condition * Feeder.LifeFeedings - 1.0e-6), 0);
	const double WearPerDay = AquariaEquipmentWear::GetFeederWearPerDay(Feeder);
	View.Text = WearPerDay > 0.0
		? FText::Format(LOCTEXT("FeederLasting", "Drum: {0} condition, {1} ({2} {2}|plural(one=feeding,other=feedings)) before it jams."),
			Percent(View.Condition), AquariaWearView::DaysLeftText(AquariaEquipmentWear::GetDaysLeft(View.Condition, WearPerDay)), FeedingsLeft)
		: FText::Format(LOCTEXT("FeederIdle", "Drum: {0} condition, {1} {1}|plural(one=feeding,other=feedings) before it jams (it wears only as it feeds)."),
			Percent(View.Condition), FeedingsLeft);
	if (View.Band == EAquariaWaterBand::Caution)
	{
		View.Text = FText::Format(LOCTEXT("FeederServiceSoon", "{0} Clean it soon."), View.Text);
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
