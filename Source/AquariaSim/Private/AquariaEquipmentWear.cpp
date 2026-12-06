#include "AquariaEquipmentWear.h"

#include "AquariaEquipmentState.h"
#include "AquariaFilterState.h"
#include "AquariaFiltration.h"
#include "AquariaTankState.h"
#include "AquariaSimUnits.h"

namespace AquariaEquipmentWearImpl
{
	/** 1 / life, or 0 for no life (or a broken one). */
	double PerUse(double Life)
	{
		return FMath::IsFinite(Life) && Life > 0.0 ? 1.0 / Life : 0.0;
	}

	/** Lowers Condition by Wear (never below 0) and reports a part passing the service point or failing. */
	void Wear(double& Condition, double Wear, const FGuid& Id, EAquariaEquipmentKind Kind, double SimSeconds, FAquariaStepReport& Report)
	{
		if (!(Wear > 0.0) || !FMath::IsFinite(Wear) || !(Condition > 0.0))
		{
			return;
		}
		const double Before = Condition;
		// What rounding leaves of a used-up life is none: a feeder whose life is 120 feedings jams
		// after the 120th, not after a 121st that 120 sums of 1/120 left room for.
		constexpr double Rounding = 1.0e-9;
		Condition = Condition - Wear > Rounding ? Condition - Wear : 0.0;
		const bool bFailed = !(Condition > 0.0);
		const bool bServiceSoon = Before >= AquariaWear::ServiceSoonCondition && Condition < AquariaWear::ServiceSoonCondition;
		if (bFailed || bServiceSoon)
		{
			FAquariaWearEvent& Event = Report.WearEvents.AddDefaulted_GetRef();
			Event.EquipmentId = Id;
			Event.Kind = Kind;
			Event.SimSeconds = SimSeconds;
			Event.bFailed = bFailed;
		}
	}
}

double AquariaEquipmentWear::GetFilterPumpWearPerHour(const FAquariaFilterState& Filter)
{
	if (!Filter.bPowered || Filter.IsAirDriven() || Filter.HasPumpFailed())
	{
		return 0.0;
	}
	const double Load = FAquariaFiltration::GetMechanicalLoadFraction(Filter);
	return AquariaEquipmentWearImpl::PerUse(Filter.PumpLifeHours) * (1.0 + AquariaWear::CloggedExtraWear * Load);
}

double AquariaEquipmentWear::GetFilterPumpWearPerDay(const FAquariaFilterState& Filter)
{
	return 24.0 * GetFilterPumpWearPerHour(Filter);
}

double AquariaEquipmentWear::GetHeaterWearPerDay(const FAquariaHeaterState& Heater)
{
	return Heater.bPowered && !Heater.HasFailed() ? 24.0 * AquariaEquipmentWearImpl::PerUse(Heater.LifeHours) : 0.0;
}

double AquariaEquipmentWear::GetAirPumpRunHoursPerDay(const FAquariaAirPumpState& Pump, double LitHoursPerDay)
{
	const double Lit = FMath::IsFinite(LitHoursPerDay) ? FMath::Clamp(LitHoursPerDay, 0.0, 24.0) : 0.0;
	switch (Pump.Mode)
	{
	case EAquariaAirPumpMode::Always:
		return 24.0;
	case EAquariaAirPumpMode::LightsOff:
		return 24.0 - Lit;
	default:
		return 0.0;
	}
}

double AquariaEquipmentWear::GetAirPumpWearPerDay(const FAquariaAirPumpState& Pump, double RunHoursPerDay)
{
	const double Hours = FMath::IsFinite(RunHoursPerDay) ? FMath::Clamp(RunHoursPerDay, 0.0, 24.0) : 0.0;
	return Pump.HasFailed() ? 0.0 : Hours * AquariaEquipmentWearImpl::PerUse(Pump.LifeHours);
}

double AquariaEquipmentWear::GetFeederWearPerDay(const FAquariaFeederState& Feeder)
{
	return Feeder.bPowered && !Feeder.HasFailed() ? Feeder.FeedingHours.Num() * AquariaEquipmentWearImpl::PerUse(Feeder.LifeFeedings) : 0.0;
}

double AquariaEquipmentWear::GetDaysLeft(double Condition, double WearPerDay)
{
	if (!(WearPerDay > 0.0) || !FMath::IsFinite(WearPerDay))
	{
		return -1.0;
	}
	return FMath::Max(FMath::IsFinite(Condition) ? Condition : 0.0, 0.0) / WearPerDay;
}

void AquariaEquipmentWear::ApplyWear(FAquariaTankState& Tank, double DtSeconds, FAquariaStepReport& Report)
{
	using AquariaEquipmentWearImpl::Wear;
	using AquariaEquipmentWearImpl::PerUse;
	if (!(DtSeconds > 0.0) || !FMath::IsFinite(DtSeconds))
	{
		return;
	}
	const double DtHours = DtSeconds / AquariaUnits::SecondsPerHour;
	const double When = Tank.SimTimeSeconds + DtSeconds;
	for (FAquariaFilterState& Filter : Tank.Filters)
	{
		Wear(Filter.PumpCondition, GetFilterPumpWearPerHour(Filter) * DtHours, Filter.FilterId, EAquariaEquipmentKind::Filter, When, Report);
	}
	for (FAquariaHeaterState& Heater : Tank.Heaters)
	{
		if (Heater.bPowered)
		{
			Wear(Heater.Condition, PerUse(Heater.LifeHours) * DtHours, Heater.HeaterId, EAquariaEquipmentKind::Heater, When, Report);
		}
	}
	for (FAquariaAirPumpState& Pump : Tank.AirPumps)
	{
		if (Pump.bRunning)
		{
			Wear(Pump.Condition, PerUse(Pump.LifeHours) * DtHours, Pump.AirPumpId, EAquariaEquipmentKind::AirPump, When, Report);
		}
	}
}

void AquariaEquipmentWear::WearFeeder(FAquariaFeederState& Feeder, double SimSeconds, FAquariaStepReport& Report)
{
	AquariaEquipmentWearImpl::Wear(Feeder.Condition, AquariaEquipmentWearImpl::PerUse(Feeder.LifeFeedings), Feeder.FeederId, EAquariaEquipmentKind::Feeder, SimSeconds, Report);
}
