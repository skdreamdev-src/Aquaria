#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimClock.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSimClockFrameRateIndependenceTest, "Aquaria.Sim.Clock.FrameRateIndependence", AquariaSimTest::Flags)

bool FAquariaSimClockFrameRateIndependenceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;

	FAquariaTankState Initial = MakeTankWithFilter();
	AddFishSchool(Initial, 10, 2.0, 1.0);
	FAquariaTankSimulator::Feed(Initial, Tuning, 400.0);

	// 10.5 s of real time at the default 60 game s per real s = 630 game s = 10 steps + 30 s left over.
	// The leftover keeps the total away from a step boundary, so rounding cannot change the step count.
	constexpr double TotalRealSeconds = 10.5;
	TArray<TPair<FString, TArray<double>>> FrameSchedules;

	auto Uniform = [](double FramesPerSecond, int32 Frames)
	{
		TArray<double> Deltas;
		Deltas.Init(1.0 / FramesPerSecond, Frames);
		return Deltas;
	};
	FrameSchedules.Emplace(TEXT("60 FPS"), Uniform(60.0, 630));
	FrameSchedules.Emplace(TEXT("20 FPS"), Uniform(20.0, 210));
	FrameSchedules.Emplace(TEXT("144 FPS"), Uniform(144.0, 1512));

	TArray<double> Irregular;
	const double Pattern[] = { 0.004, 0.1, 0.033, 0.2, 0.0167, 0.07, 0.12 };
	double Sum = 0.0;
	for (int32 Index = 0; ; ++Index)
	{
		const double Delta = Pattern[Index % UE_ARRAY_COUNT(Pattern)];
		if (Sum + Delta > TotalRealSeconds)
		{
			break;
		}
		Irregular.Add(Delta);
		Sum += Delta;
	}
	Irregular.Add(TotalRealSeconds - Sum);
	FrameSchedules.Emplace(TEXT("irregular frame times"), Irregular);

	FAquariaTankState Reference;
	for (int32 RunIndex = 0; RunIndex < FrameSchedules.Num(); ++RunIndex)
	{
		FAquariaSimClock Clock;
		FAquariaTankState Tank = Initial;
		int32 TotalSteps = 0;
		for (const double Delta : FrameSchedules[RunIndex].Value)
		{
			const int32 Steps = Clock.Advance(Delta);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				FAquariaTankSimulator::Step(Tank, Tuning, Clock.StepSeconds);
			}
			TotalSteps += Steps;
		}

		const FString& Name = FrameSchedules[RunIndex].Key;
		TestEqual(FString::Printf(TEXT("%s: fixed steps simulated"), *Name), TotalSteps, 10);
		if (RunIndex == 0)
		{
			Reference = Tank;
			continue;
		}
		FString Difference;
		const bool bIdentical = AreTanksIdentical(Reference, Tank, Difference);
		TestTrue(FString::Printf(TEXT("%s gives a state identical to 60 FPS %s"), *Name, *Difference), bIdentical);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSimClockBoundedCatchUpTest, "Aquaria.Sim.Clock.BoundedCatchUp", AquariaSimTest::Flags)

bool FAquariaSimClockBoundedCatchUpTest::RunTest(const FString& Parameters)
{
	{
		FAquariaSimClock Clock;
		Clock.TimeScale = 3600.0;
		Clock.StepSeconds = 60.0;
		Clock.MaxRealDeltaSeconds = 0.25;
		Clock.MaxStepsPerAdvance = 240;
		TestEqual(TEXT("A 1-hour hitch is clamped to 0.25 s real (900 game s = 15 steps)"), Clock.Advance(3600.0), 15);
		TestTrue(TEXT("Accumulator keeps less than one step"), Clock.AccumulatedSeconds < Clock.StepSeconds);
	}
	{
		FAquariaSimClock Clock;
		Clock.TimeScale = 3600.0;
		Clock.StepSeconds = 60.0;
		Clock.MaxRealDeltaSeconds = 10.0;
		Clock.MaxStepsPerAdvance = 240;
		TestEqual(TEXT("Catch-up is capped at MaxStepsPerAdvance"), Clock.Advance(10.0), 240);
		TestEqual(TEXT("Game time over the cap is dropped (600 - 240 steps)"), Clock.DroppedSeconds, 360.0 * 60.0, 1e-9);
		TestTrue(TEXT("Accumulator keeps less than one step after dropping"), Clock.AccumulatedSeconds < Clock.StepSeconds);
	}
	{
		FAquariaSimClock Clock;
		Clock.bPaused = true;
		TestEqual(TEXT("Paused clock runs no steps"), Clock.Advance(0.2), 0);
		TestEqual(TEXT("Paused clock accumulates nothing"), Clock.AccumulatedSeconds, 0.0, 0.0);
	}
	{
		FAquariaSimClock Clock;
		TestEqual(TEXT("Zero delta"), Clock.Advance(0.0), 0);
		TestEqual(TEXT("Negative delta"), Clock.Advance(-1.0), 0);
		TestEqual(TEXT("NaN delta"), Clock.Advance(std::numeric_limits<double>::quiet_NaN()), 0);
		TestEqual(TEXT("Invalid deltas accumulate nothing"), Clock.AccumulatedSeconds, 0.0, 0.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
