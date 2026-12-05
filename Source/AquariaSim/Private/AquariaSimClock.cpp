#include "AquariaSimClock.h"

int32 FAquariaSimClock::Advance(double RealDeltaSeconds)
{
	if (bPaused || !(StepSeconds > 0.0) || !FMath::IsFinite(RealDeltaSeconds) || RealDeltaSeconds <= 0.0
		|| !FMath::IsFinite(TimeScale) || TimeScale <= 0.0)
	{
		return 0;
	}

	const double ClampedDelta = FMath::Min(RealDeltaSeconds, FMath::Max(MaxRealDeltaSeconds, 0.0));
	AccumulatedSeconds += ClampedDelta * TimeScale;

	const double StepsAvailable = FMath::FloorToDouble(AccumulatedSeconds / StepSeconds);
	const int32 MaxSteps = FMath::Max(MaxStepsPerAdvance, 0);
	const int32 Steps = static_cast<int32>(FMath::Min(StepsAvailable, static_cast<double>(MaxSteps)));

	AccumulatedSeconds -= Steps * StepSeconds;
	if (AccumulatedSeconds >= StepSeconds)
	{
		// Over the catch-up cap: drop whole steps, keep the fractional remainder.
		const double Excess = FMath::FloorToDouble(AccumulatedSeconds / StepSeconds) * StepSeconds;
		DroppedSeconds += Excess;
		AccumulatedSeconds -= Excess;
	}
	return Steps;
}
