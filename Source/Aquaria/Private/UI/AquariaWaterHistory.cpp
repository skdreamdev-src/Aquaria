#include "UI/AquariaWaterHistory.h"

#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"

FAquariaWaterSample FAquariaWaterSample::FromTank(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	const FAquariaWaterState& Water = Tank.Water;
	FAquariaWaterSample Sample;
	Sample.SimSeconds = Tank.SimTimeSeconds;
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Temperature)] = Water.TemperatureC;
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Ph)] = Water.Ph;
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Ammonia)] = FAquariaWaterGuidance::GetAmmoniaMgPerL(Water);
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Nitrite)] = FAquariaWaterGuidance::GetNitriteMgPerL(Water);
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Nitrate)] = FAquariaWaterGuidance::GetNitrateMgPerL(Water);
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Oxygen)] = Water.GetDissolvedOxygenMgPerL();
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Kh)] = FAquariaWaterGuidance::GetTestKitKhDkh(Water);
	Sample.Values[static_cast<int32>(EAquariaWaterReading::Clarity)] = FAquariaTankSimulator::GetClarityPercent(Water, Tuning);
	return Sample;
}

bool FAquariaWaterHistory::Record(const FAquariaWaterSample& Sample)
{
	if (!FMath::IsFinite(Sample.SimSeconds))
	{
		return false;
	}
	if (!Samples.IsEmpty())
	{
		const double Last = Samples.Last().SimSeconds;
		if (Sample.SimSeconds < Last)
		{
			Samples.Reset();
		}
		else if (Sample.SimSeconds - Last < Settings.SampleIntervalSeconds)
		{
			return false;
		}
	}
	Samples.Add(Sample);
	const int32 Excess = Samples.Num() - FMath::Max(Settings.MaxSamples, 2);
	if (Excess > 0)
	{
		Samples.RemoveAt(0, Excess, EAllowShrinking::No);
	}
	return true;
}

TArray<double> FAquariaWaterHistory::GetSeries(EAquariaWaterReading Reading) const
{
	TArray<double> Series;
	Series.Reserve(Samples.Num());
	for (const FAquariaWaterSample& Sample : Samples)
	{
		Series.Add(Sample.Get(Reading));
	}
	return Series;
}

EAquariaTrend FAquariaWaterHistory::GetTrend(EAquariaWaterReading Reading) const
{
	if (Samples.Num() < 2)
	{
		return EAquariaTrend::Unknown;
	}
	const FTrendRule Rule = GetTrendRule(Reading);
	const FAquariaWaterSample& Newest = Samples.Last();
	for (int32 Index = Samples.Num() - 2; Index >= 0; --Index)
	{
		if (Newest.SimSeconds - Samples[Index].SimSeconds >= Rule.WindowSeconds)
		{
			const double Change = Newest.Get(Reading) - Samples[Index].Get(Reading);
			if (!FMath::IsFinite(Change))
			{
				return EAquariaTrend::Unknown;
			}
			return FMath::Abs(Change) < Rule.Tolerance ? EAquariaTrend::Steady : Change > 0.0 ? EAquariaTrend::Rising : EAquariaTrend::Falling;
		}
	}
	return EAquariaTrend::Unknown;
}

FAquariaWaterHistory::FTrendRule FAquariaWaterHistory::GetTrendRule(EAquariaWaterReading Reading)
{
	constexpr double Hour = 3600.0;
	switch (Reading)
	{
	case EAquariaWaterReading::Temperature: return { 2.0 * Hour, 0.1 };
	case EAquariaWaterReading::Ph:          return { 2.0 * Hour, 0.05 };
	case EAquariaWaterReading::Ammonia:     return { 2.0 * Hour, 0.02 };
	case EAquariaWaterReading::Nitrite:     return { 2.0 * Hour, 0.02 };
	case EAquariaWaterReading::Nitrate:     return { 12.0 * Hour, 0.1 };
	case EAquariaWaterReading::Oxygen:      return { 2.0 * Hour, 0.1 };
	// KH falls by a few hundredths a day in a kept tank; over most of a day, so the light hours'
	// nitrate uptake (which adds a little) does not hide it, and within the 24 h of history.
	case EAquariaWaterReading::Kh:          return { 20.0 * Hour, 0.01 };
	case EAquariaWaterReading::Clarity:     return { 2.0 * Hour, 1.0 };
	default:                                return { 2.0 * Hour, 0.0 };
	}
}
