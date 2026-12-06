#include "AquariaSpeciesSpec.h"

bool FAquariaToleranceRange::IsValid() const
{
	return FMath::IsFinite(Min) && FMath::IsFinite(Max) && FMath::IsFinite(Preferred)
		&& Min < Max && Preferred >= Min && Preferred <= Max;
}

bool FAquariaToleranceRange::Contains(double Value) const
{
	return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
}

bool FAquariaSpeciesSimSpec::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	// Wide enough for a 60 cm fish of any build; catches unit slips (kg, mg).
	if (!FMath::IsFinite(AdultBodyMassG) || AdultBodyMassG < 0.001 || AdultBodyMassG > 10000.0)
	{
		OutErrors.Add(FString::Printf(TEXT("AdultBodyMassG must be within 0.001..10000 g (is %g)."), AdultBodyMassG));
	}
	if (!TemperatureC.IsValid())
	{
		OutErrors.Add(FString::Printf(TEXT("TemperatureC range is invalid (min %g, preferred %g, max %g)."), TemperatureC.Min, TemperatureC.Preferred, TemperatureC.Max));
	}
	else if (TemperatureC.Min < 0.0 || TemperatureC.Max > 40.0)
	{
		OutErrors.Add(FString::Printf(TEXT("TemperatureC range %g..%g is outside the simulated 0..40 degC."), TemperatureC.Min, TemperatureC.Max));
	}
	if (!Ph.IsValid())
	{
		OutErrors.Add(FString::Printf(TEXT("Ph range is invalid (min %g, preferred %g, max %g)."), Ph.Min, Ph.Preferred, Ph.Max));
	}
	else if (Ph.Min < 0.0 || Ph.Max > 14.0)
	{
		OutErrors.Add(FString::Printf(TEXT("Ph range %g..%g is outside 0..14."), Ph.Min, Ph.Max));
	}
	return OutErrors.Num() == ErrorsBefore;
}
