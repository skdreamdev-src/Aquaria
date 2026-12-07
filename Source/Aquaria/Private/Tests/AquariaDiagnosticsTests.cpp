// M28-M29 tests: the capture and profiling run's own logic. The frame statistics (AquariaFrameStats),
// the options a run reads from its command line (FAquariaCaptureOptions), and that no capture
// starts without being asked. The run itself is checked by running it (Scripts/Capture.ps1).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Diagnostics/AquariaCaptureSubsystem.h"
#include "Diagnostics/AquariaFrameStats.h"
#include "Engine/World.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsFrameStatsTest, "Aquaria.Diagnostics.FrameStats", AquariaTest::Flags)

bool FAquariaDiagnosticsFrameStatsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFrameStats;
	const FAquariaFrameStats None = Summarize(TArray<double>());
	TestTrue(TEXT("No samples: a count of 0 and zeros"), None.Count == 0 && None.Mean == 0.0 && None.Max == 0.0 && None.P99 == 0.0);

	// 1..100 ms, shuffled.
	TArray<double> Hundred;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		Hundred.Add(static_cast<double>((Index * 37) % 100 + 1));
	}
	const FAquariaFrameStats Stats = Summarize(Hundred);
	TestTrue(FString::Printf(TEXT("1..100 ms in any order: mean 50.5, median 50.5, p95 95, p99 99, max 100 (got %.1f, %.1f, %.0f, %.0f, %.0f)"), Stats.Mean, Stats.Median, Stats.P95, Stats.P99, Stats.Max),
		Stats.Count == 100 && FMath::IsNearlyEqual(Stats.Mean, 50.5) && FMath::IsNearlyEqual(Stats.Median, 50.5) && Stats.P95 == 95.0 && Stats.P99 == 99.0 && Stats.Max == 100.0);

	const FAquariaFrameStats Odd = Summarize(TArray<double>({ 3.0, 1.0, 2.0 }));
	TestTrue(TEXT("An odd count's median is its middle sample"), Odd.Median == 2.0 && Odd.P95 == 3.0 && Odd.Count == 3);

	// One hitch among steady frames: the mean moves a little, the 99th percentile shows it.
	TArray<double> Hitch;
	Hitch.Init(16.0, 99);
	Hitch.Add(200.0);
	const FAquariaFrameStats WithHitch = Summarize(Hitch);
	TestTrue(TEXT("One hitch in 100 frames: the max shows it, the 99th percentile and the median do not"), WithHitch.Max == 200.0 && WithHitch.P99 == 16.0 && WithHitch.Median == 16.0
		&& FMath::IsNearlyEqual(WithHitch.Mean, 17.84));

	const FAquariaFrameStats Bad = Summarize(TArray<double>({ 10.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), 20.0 }));
	TestTrue(TEXT("Samples that are negative or not finite are left out"), Bad.Count == 2 && Bad.Mean == 15.0 && Bad.Max == 20.0);

	const TArray<double> Sorted = { 1.0, 2.0, 3.0, 4.0 };
	TestTrue(TEXT("Percentiles by nearest rank, clamped to 0..100"), Percentile(Sorted, 25.0) == 1.0 && Percentile(Sorted, 26.0) == 2.0 && Percentile(Sorted, 0.0) == 1.0
		&& Percentile(Sorted, 150.0) == 4.0 && Percentile(Sorted, std::numeric_limits<double>::quiet_NaN()) == 4.0 && Percentile(TArray<double>(), 50.0) == 0.0);

	TestEqual(TEXT("The GPU taking longest limits the frame"), FString(LimitName(5.0, 8.0, 40.0)), FString(TEXT("GPU")));
	TestEqual(TEXT("...the render thread"), FString(LimitName(5.0, 20.0, 12.0)), FString(TEXT("render thread")));
	TestEqual(TEXT("...the game thread"), FString(LimitName(25.0, 20.0, 12.0)), FString(TEXT("game thread")));
	TestEqual(TEXT("...the GPU on a tie"), FString(LimitName(10.0, 10.0, 10.0)), FString(TEXT("GPU")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsCaptureOptionsTest, "Aquaria.Diagnostics.CaptureOptions", AquariaTest::Flags)

bool FAquariaDiagnosticsCaptureOptionsTest::RunTest(const FString& Parameters)
{
	TArray<FString> Errors;
	const FAquariaCaptureOptions None = FAquariaCaptureOptions::Parse(TEXT("Aquaria.uproject -game -nosound"), Errors);
	TestTrue(TEXT("Without -AquariaCapture there is no capture"), !None.IsActive() && Errors.IsEmpty());
	TestTrue(TEXT("...and a missing command line is none"), !FAquariaCaptureOptions::Parse(nullptr, Errors).IsActive());

	const FAquariaCaptureOptions Defaults = FAquariaCaptureOptions::Parse(TEXT("-game -AquariaCapture=D:/Out/run1"), Errors);
	TestTrue(TEXT("With it: one aquarium, levels 0,1,2,3, 10 s each, the views"), Defaults.IsActive() && Defaults.OutDir == TEXT("D:/Out/run1") && Defaults.Tanks == 1
		&& Defaults.Qualities == TArray<int32>({ 0, 1, 2, 3 }) && Defaults.MeasureSeconds == 10.0 && Defaults.bViews && Errors.IsEmpty());

	const FAquariaCaptureOptions Quoted = FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=\"D:/Some Path (For me)/Out\" -AquariaCaptureTanks=4 -AquariaCaptureQuality=1,3 -AquariaCaptureSeconds=20 -AquariaCaptureViews=0"), Errors);
	TestTrue(TEXT("A quoted folder with spaces, 4 aquariums, levels 1 and 3, 20 s, no views"), Quoted.OutDir == TEXT("D:/Some Path (For me)/Out") && Quoted.Tanks == 4
		&& Quoted.Qualities == TArray<int32>({ 1, 3 }) && Quoted.MeasureSeconds == 20.0 && !Quoted.bViews && Errors.IsEmpty());

	const FAquariaCaptureOptions Unquoted = FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=D:/Captures(1),b/run -AquariaCaptureTanks=2"), Errors);
	TestTrue(TEXT("An unquoted folder keeps its ',' and ')' (it ends at a space)"), Unquoted.OutDir == TEXT("D:/Captures(1),b/run") && Unquoted.Tanks == 2 && Errors.IsEmpty());

	const FAquariaCaptureOptions Clamped = FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureTanks=9 -AquariaCaptureSeconds=1000 -AquariaCaptureSettle=0 -AquariaCaptureTimeout=5 -AquariaCaptureSpeed=99999"), Errors);
	TestTrue(TEXT("Values out of range are clamped: 4 aquariums, 120 s, 1 s settling, a 60 s timeout, the game's fastest speed"), Clamped.Tanks == 4 && Clamped.MeasureSeconds == 120.0 && Clamped.SettleSeconds == 1.0
		&& Clamped.TimeoutSeconds == 60.0 && Clamped.SimSpeed == 21600.0 && Errors.IsEmpty());
	TestTrue(TEXT("The simulation is paused unless a speed is asked for; a negative one pauses it"), Defaults.SimSpeed == 0.0
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureSpeed=3600"), Errors).SimSpeed == 3600.0
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureSpeed=-5"), Errors).SimSpeed == 0.0 && Errors.IsEmpty());
	for (const TCHAR* NotANumber : { TEXT("-AquariaCapture=X -AquariaCaptureSpeed=nan"), TEXT("-AquariaCapture=X -AquariaCaptureSpeed=fast"), TEXT("-AquariaCapture=X -AquariaCaptureSpeed=1e9") })
	{
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("A speed that is not a plain number keeps the simulation paused, and says so (%s)"), NotANumber),
			FAquariaCaptureOptions::Parse(NotANumber, Errors).SimSpeed == 0.0 && Errors.Num() == 1 && Errors[0].Contains(TEXT("AquariaCaptureSpeed")));
	}
	Errors.Reset();
	const FAquariaCaptureOptions Words = FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureTanks=two -AquariaCaptureSeconds=long -AquariaCaptureTimeout=inf"), Errors);
	TestTrue(TEXT("...as does any number option: each keeps its default, with a note each"), Words.Tanks == 1 && Words.MeasureSeconds == 10.0 && Words.TimeoutSeconds == 2400.0 && Errors.Num() == 3);
	Errors.Reset();
	TestTrue(TEXT("Aquariums are whole: 2.9 is 2"), FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureTanks=2.9"), Errors).Tanks == 2 && Errors.IsEmpty());

	for (const TCHAR* BadList : { TEXT("-AquariaCapture=X -AquariaCaptureQuality=1,5"), TEXT("-AquariaCapture=X -AquariaCaptureQuality=high"), TEXT("-AquariaCapture=X -AquariaCaptureQuality=1.5") })
	{
		Errors.Reset();
		const FAquariaCaptureOptions Bad = FAquariaCaptureOptions::Parse(BadList, Errors);
		TestTrue(FString::Printf(TEXT("A quality list that is not of levels 0..3 keeps the default, and says so (%s)"), BadList), Bad.Qualities == TArray<int32>({ 0, 1, 2, 3 }) && Errors.Num() == 1);
	}

	Errors.Reset();
	TestTrue(TEXT("Without -AquariaCaptureAA the game's Auto is measured"), FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X"), Errors).AntiAliasing == EAquariaAntiAliasing::Auto);
	TestTrue(TEXT("-AquariaCaptureAA names a method, in any case"), FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAA=tsr"), Errors).AntiAliasing == EAquariaAntiAliasing::Tsr
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAA=FXAA"), Errors).AntiAliasing == EAquariaAntiAliasing::Fxaa
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAA=off"), Errors).AntiAliasing == EAquariaAntiAliasing::Off && Errors.IsEmpty());
	TestTrue(TEXT("...an unknown one keeps Auto, and says so"), FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAA=msaa"), Errors).AntiAliasing == EAquariaAntiAliasing::Auto
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("msaa")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsNoCaptureTest, "Aquaria.Diagnostics.NoCaptureUnlessAsked", AquariaTest::Flags)

bool FAquariaDiagnosticsNoCaptureTest::RunTest(const FString& Parameters)
{
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	TestNull(TEXT("A game started without -AquariaCapture has no capture run: nothing measures, shoots or quits"), World.Get()->GetSubsystem<UAquariaCaptureSubsystem>());
	World.End(*this);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
