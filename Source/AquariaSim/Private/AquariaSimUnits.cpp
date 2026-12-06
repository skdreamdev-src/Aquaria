#include "AquariaSimUnits.h"

double AquariaUnits::OxygenSaturationMgPerL(double TemperatureC)
{
	const double T = FMath::Clamp(FMath::IsFinite(TemperatureC) ? TemperatureC : 25.0, 0.0, 40.0);
	return 14.652 - 0.41022 * T + 0.007991 * T * T - 0.000077774 * T * T * T;
}

double AquariaUnits::HourOfDay(double SimSeconds)
{
	const double Seconds = FMath::IsFinite(SimSeconds) ? FMath::Max(SimSeconds, 0.0) : 0.0;
	const double Hour = FMath::Fmod(Seconds / SecondsPerHour + StartHourOfDay, 24.0);
	return Hour >= 0.0 && Hour < 24.0 ? Hour : 0.0;
}

int32 AquariaUnits::DayNumber(double SimSeconds)
{
	const double Seconds = FMath::IsFinite(SimSeconds) ? FMath::Max(SimSeconds, 0.0) : 0.0;
	const double Days = FMath::FloorToDouble((Seconds + StartHourOfDay * SecondsPerHour) / SecondsPerDay);
	return static_cast<int32>(FMath::Clamp(Days, 0.0, static_cast<double>(MAX_int32 - 1))) + 1;
}
