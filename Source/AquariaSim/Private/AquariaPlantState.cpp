#include "AquariaPlantState.h"

namespace AquariaPlantStateImpl
{
	void CheckWithin(const FString& Where, const TCHAR* Name, double Value, double Min, double Max, bool bMinExclusive, TArray<FString>& OutErrors)
	{
		const bool bAboveMin = bMinExclusive ? Value > Min : Value >= Min;
		if (!FMath::IsFinite(Value) || !bAboveMin || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s must be %s %g and at most %g (is %g)."), *Where, Name, bMinExclusive ? TEXT("greater than") : TEXT("at least"), Min, Max, Value));
		}
	}
}

bool FAquariaPlantSpec::Validate(const FString& Where, TArray<FString>& OutErrors) const
{
	using namespace AquariaPlantStateImpl;
	const int32 ErrorsBefore = OutErrors.Num();
	CheckWithin(Where, TEXT("FullDryMassMg"), FullDryMassMg, 0.0, 1.0e6, true, OutErrors);
	CheckWithin(Where, TEXT("MaxGrowthPerDay"), MaxGrowthPerDay, 0.0, 5.0, false, OutErrors);
	CheckWithin(Where, TEXT("LightHalfSaturation"), LightHalfSaturation, 0.0, 10.0, true, OutErrors);
	CheckWithin(Where, TEXT("NitrogenFraction"), NitrogenFraction, 0.0, 0.2, true, OutErrors);
	CheckWithin(Where, TEXT("MinTemperatureC"), MinTemperatureC, 0.0, 40.0, false, OutErrors);
	CheckWithin(Where, TEXT("MaxTemperatureC"), MaxTemperatureC, 0.0, 40.0, false, OutErrors);
	if (FMath::IsFinite(MinTemperatureC) && FMath::IsFinite(MaxTemperatureC) && MinTemperatureC > MaxTemperatureC)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: MinTemperatureC (%g) must not be above MaxTemperatureC (%g)."), *Where, MinTemperatureC, MaxTemperatureC));
	}
	return OutErrors.Num() == ErrorsBefore;
}
