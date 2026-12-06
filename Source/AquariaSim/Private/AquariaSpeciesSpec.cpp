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

bool FAquariaTankSpecies::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (SpeciesId.IsNone())
	{
		OutErrors.Add(TEXT("SpeciesId must be set."));
	}
	Sim.Validate(OutErrors);
	if (SocialGroupMinimum < 1 || SocialGroupMinimum > MaxSocialGroupMinimum)
	{
		OutErrors.Add(FString::Printf(TEXT("SocialGroupMinimum must be within 1..%d (is %d)."), MaxSocialGroupMinimum, SocialGroupMinimum));
	}
	if (!FMath::IsFinite(AdultLengthCm) || AdultLengthCm < 0.5 || AdultLengthCm > 200.0)
	{
		OutErrors.Add(FString::Printf(TEXT("AdultLengthCm must be within 0.5..200 cm (is %g)."), AdultLengthCm));
	}
	if (!FMath::IsFinite(Aggression) || Aggression < 0.0 || Aggression > 1.0)
	{
		OutErrors.Add(FString::Printf(TEXT("Aggression must be within 0..1 (is %g)."), Aggression));
	}
	return OutErrors.Num() == ErrorsBefore;
}
