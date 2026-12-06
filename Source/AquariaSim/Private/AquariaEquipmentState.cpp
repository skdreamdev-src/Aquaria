#include "AquariaEquipmentState.h"

double AquariaWear::GetWornPumpFactor(double Condition)
{
	if (!FMath::IsFinite(Condition))
	{
		return 1.0;
	}
	if (!(Condition > 0.0))
	{
		return 0.0;
	}
	const double Worn = 1.0 - FMath::Min(Condition, 1.0);
	return 1.0 - WornFlowLoss * FMath::Pow(Worn, WornFlowExponent);
}

double FAquariaRoomClimate::GetTemperatureC(double HourOfDay) const
{
	const double Hour = FMath::IsFinite(HourOfDay) ? HourOfDay : WarmestHour;
	return MeanTemperatureC + DailySwingC * FMath::Cos(UE_DOUBLE_TWO_PI * (Hour - WarmestHour) / 24.0);
}

double FAquariaRoomClimate::GetColdestHour() const
{
	return FMath::Fmod(FMath::Fmod(WarmestHour + 12.0, 24.0) + 24.0, 24.0);
}

bool FAquariaRoomClimate::Validate(const FString& Where, TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Within = [&](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s must be within %g..%g (is %g)."), *Where, Name, Min, Max, Value));
		}
	};
	Within(TEXT("MeanTemperatureC"), MeanTemperatureC, MinTemperatureC, MaxTemperatureC);
	Within(TEXT("DailySwingC"), DailySwingC, 0.0, MaxDailySwingC);
	Within(TEXT("WarmestHour"), WarmestHour, 0.0, 24.0);
	if (OutErrors.Num() == ErrorsBefore && (GetColdestC() < MinTemperatureC || GetWarmestC() > MaxTemperatureC))
	{
		OutErrors.Add(FString::Printf(TEXT("%s: the room would range %g..%g degC, outside %g..%g."), *Where, GetColdestC(), GetWarmestC(), MinTemperatureC, MaxTemperatureC));
	}
	return OutErrors.Num() == ErrorsBefore;
}

FAquariaFeederSpec FAquariaFeederState::GetSpec() const
{
	FAquariaFeederSpec Spec;
	Spec.ModelId = ModelId;
	Spec.HopperCapacityMg = HopperCapacityMg;
	Spec.MinPortionMg = MinPortionMg;
	Spec.MaxPortionMg = MaxPortionMg;
	Spec.MaxFeedingsPerDay = MaxFeedingsPerDay;
	Spec.LifeFeedings = LifeFeedings;
	return Spec;
}

double FAquariaFeederState::GetNextFeedingHour(double HourOfDay) const
{
	if (FeedingHours.IsEmpty())
	{
		return -1.0;
	}
	const double Now = FMath::IsFinite(HourOfDay) ? HourOfDay : 0.0;
	for (const double Hour : FeedingHours)
	{
		if (Hour >= Now)
		{
			return Hour;
		}
	}
	return FeedingHours[0];
}

bool FAquariaLightState::IsTimerOnAt(double HourOfDay) const
{
	if (!FMath::IsFinite(HourOfDay) || !FMath::IsFinite(OnHour) || !FMath::IsFinite(OffHour))
	{
		return false;
	}
	return OnHour <= OffHour ? HourOfDay >= OnHour && HourOfDay < OffHour : HourOfDay >= OnHour || HourOfDay < OffHour;
}

double FAquariaLightState::GetTimerHoursPerDay() const
{
	if (!FMath::IsFinite(OnHour) || !FMath::IsFinite(OffHour))
	{
		return 0.0;
	}
	// The same rule as IsTimerOnAt: on from OnHour until OffHour, over midnight when OffHour is earlier.
	return FMath::Clamp(OnHour <= OffHour ? OffHour - OnHour : 24.0 - OnHour + OffHour, 0.0, 24.0);
}
