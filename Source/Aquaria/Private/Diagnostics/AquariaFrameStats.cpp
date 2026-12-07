#include "Diagnostics/AquariaFrameStats.h"

double AquariaFrameStats::Percentile(TArrayView<const double> Sorted, double Percent)
{
	if (Sorted.IsEmpty())
	{
		return 0.0;
	}
	// Nearest rank: the smallest value with at least Percent of the samples at or below it.
	const double Clamped = FMath::Clamp(FMath::IsFinite(Percent) ? Percent : 100.0, 0.0, 100.0);
	const int32 Rank = FMath::Clamp(FMath::CeilToInt32(Clamped / 100.0 * Sorted.Num()), 1, Sorted.Num());
	return Sorted[Rank - 1];
}

const TCHAR* AquariaFrameStats::LimitName(double GameMs, double RenderMs, double GpuMs)
{
	if (GpuMs >= GameMs && GpuMs >= RenderMs)
	{
		return TEXT("GPU");
	}
	return RenderMs >= GameMs ? TEXT("render thread") : TEXT("game thread");
}

FAquariaFrameStats AquariaFrameStats::Summarize(TArrayView<const double> Samples)
{
	TArray<double> Sorted;
	Sorted.Reserve(Samples.Num());
	for (const double Sample : Samples)
	{
		if (FMath::IsFinite(Sample) && Sample >= 0.0)
		{
			Sorted.Add(Sample);
		}
	}
	FAquariaFrameStats Stats;
	if (Sorted.IsEmpty())
	{
		return Stats;
	}
	Sorted.Sort();
	double Sum = 0.0;
	for (const double Sample : Sorted)
	{
		Sum += Sample;
	}
	Stats.Count = Sorted.Num();
	Stats.Mean = Sum / Sorted.Num();
	Stats.Median = Sorted.Num() % 2 == 1 ? Sorted[Sorted.Num() / 2] : 0.5 * (Sorted[Sorted.Num() / 2 - 1] + Sorted[Sorted.Num() / 2]);
	Stats.P95 = Percentile(Sorted, 95.0);
	Stats.P99 = Percentile(Sorted, 99.0);
	Stats.Max = Sorted.Last();
	return Stats;
}
