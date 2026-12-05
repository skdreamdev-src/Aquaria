#include "AquariaSimUnits.h"

double AquariaUnits::OxygenSaturationMgPerL(double TemperatureC)
{
	const double T = FMath::Clamp(FMath::IsFinite(TemperatureC) ? TemperatureC : 25.0, 0.0, 40.0);
	return 14.652 - 0.41022 * T + 0.007991 * T * T - 0.000077774 * T * T * T;
}
