#pragma once

#include "CoreMinimal.h"

/** A summary of times measured frame by frame (M28), milliseconds. */
struct AQUARIA_API FAquariaFrameStats
{
	int32 Count = 0;
	double Mean = 0.0;
	double Median = 0.0;
	/** The 95th and 99th percentiles (nearest rank): one frame in 20, one in 100 took this long or longer. */
	double P95 = 0.0;
	double P99 = 0.0;
	double Max = 0.0;
};

namespace AquariaFrameStats
{
	/**
	 * Summarises Samples (ms). Samples that are not finite or are negative are left out; none left
	 * gives a Count of 0 and zeros.
	 */
	AQUARIA_API FAquariaFrameStats Summarize(TArrayView<const double> Samples);

	/** The nearest-rank percentile (0..100) of Sorted, ascending and not empty. */
	AQUARIA_API double Percentile(TArrayView<const double> Sorted, double Percent);

	/** Which of the three took longest, the frame's limit: "game thread", "render thread" or "GPU" (the GPU on a tie). */
	AQUARIA_API const TCHAR* LimitName(double GameMs, double RenderMs, double GpuMs);
}
