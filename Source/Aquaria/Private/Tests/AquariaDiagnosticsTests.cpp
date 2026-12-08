// M28-M29 tests: the capture and profiling run's own logic. The frame statistics (AquariaFrameStats),
// the options a run reads from its command line (FAquariaCaptureOptions), and that no capture
// starts without being asked. The run itself is checked by running it (Scripts/Capture.ps1).
// M32: the soak run's options, its count of what is logged (FAquariaLogTally), how it judges a run
// (AquariaSoak::Evaluate), and that no soak starts without being asked. Its keeper is tested in a
// world (Aquaria.World.SoakKeeper); the run itself by running it (Scripts/Soak.ps1).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Diagnostics/AquariaCaptureSubsystem.h"
#include "Diagnostics/AquariaFrameStats.h"
#include "Diagnostics/AquariaSoak.h"
#include "Diagnostics/AquariaSoakSubsystem.h"
#include "Async/ParallelFor.h"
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
	TestTrue(TEXT("The air pumps keep their modes unless asked to run (-AquariaCaptureAir=1)"), !Defaults.bAirOn
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAir=1"), Errors).bAirOn
		&& !FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureAir=0"), Errors).bAirOn && Errors.IsEmpty());
	TestTrue(TEXT("No video unless asked (-AquariaCaptureVideo=<seconds>, clamped to 0..120)"), Defaults.VideoSeconds == 0.0
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureVideo=30"), Errors).VideoSeconds == 30.0
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureVideo=500"), Errors).VideoSeconds == 120.0
		&& FAquariaCaptureOptions::Parse(TEXT("-AquariaCapture=X -AquariaCaptureVideo=-1"), Errors).VideoSeconds == 0.0 && Errors.IsEmpty());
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
	TestNull(TEXT("...and without -AquariaSoak no soak run: nothing is looked after, saved or quit"), World.Get()->GetSubsystem<UAquariaSoakSubsystem>());
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsSoakOptionsTest, "Aquaria.Diagnostics.SoakOptions", AquariaTest::Flags)

bool FAquariaDiagnosticsSoakOptionsTest::RunTest(const FString& Parameters)
{
	TArray<FString> Errors;
	const FAquariaSoakOptions None = FAquariaSoakOptions::Parse(TEXT("-game -windowed"), Errors);
	TestFalse(TEXT("Without -AquariaSoak there is no soak"), None.IsActive());
	TestTrue(TEXT("...and the defaults: 60 min, 4 aquariums, 21600x, a sample every 15 s, a save every 30 days, looked after"),
		None.Minutes == 60.0 && None.Tanks == 4 && None.SimSpeed == 21600.0 && None.SampleSeconds == 15.0 && None.SaveDays == 30 && None.bCare && Errors.IsEmpty());
	TestTrue(TEXT("No command line: the defaults"), !FAquariaSoakOptions::Parse(nullptr, Errors).IsActive() && Errors.IsEmpty());

	const FAquariaSoakOptions Asked = FAquariaSoakOptions::Parse(TEXT("-AquariaSoak=\"D:\\A folder (1)\\soak, run\" -AquariaSoakMinutes=5 -AquariaSoakTanks=2 -AquariaSoakSpeed=3600 -AquariaSoakSampleSeconds=10 -AquariaSoakSaveDays=7 -AquariaSoakCare=0"), Errors);
	TestEqual(TEXT("A quoted folder is read whole, spaces, commas and brackets too"), Asked.OutDir, FString(TEXT("D:\\A folder (1)\\soak, run")));
	TestTrue(TEXT("...and every option as asked"), Asked.Minutes == 5.0 && Asked.Tanks == 2 && Asked.SimSpeed == 3600.0 && Asked.SampleSeconds == 10.0 && Asked.SaveDays == 7 && !Asked.bCare && Errors.IsEmpty());

	const FAquariaSoakOptions Clamped = FAquariaSoakOptions::Parse(TEXT("-AquariaSoak=X -AquariaSoakMinutes=0 -AquariaSoakTanks=9 -AquariaSoakSpeed=50000 -AquariaSoakSampleSeconds=1 -AquariaSoakSaveDays=-3"), Errors);
	TestTrue(TEXT("Values out of range are clamped: 1 min, 4 aquariums, 21600x, 5 s, 0 days"),
		Clamped.Minutes == 1.0 && Clamped.Tanks == 4 && Clamped.SimSpeed == 21600.0 && Clamped.SampleSeconds == 5.0 && Clamped.SaveDays == 0 && Errors.IsEmpty());
	const FAquariaSoakOptions High = FAquariaSoakOptions::Parse(TEXT("-AquariaSoak=X -AquariaSoakMinutes=99999 -AquariaSoakSpeed=0 -AquariaSoakSampleSeconds=9999 -AquariaSoakSaveDays=9999"), Errors);
	TestTrue(TEXT("...at both ends: 1440 min, 1x, 300 s, 365 days"), High.Minutes == 1440.0 && High.SimSpeed == 1.0 && High.SampleSeconds == 300.0 && High.SaveDays == 365 && Errors.IsEmpty());

	const FAquariaSoakOptions Bad = FAquariaSoakOptions::Parse(TEXT("-AquariaSoak=X -AquariaSoakMinutes=long -AquariaSoakTanks=many"), Errors);
	TestTrue(TEXT("A value that is not a number keeps the default, and says so"), Bad.Minutes == 60.0 && Bad.Tanks == 4 && Errors.Num() == 2
		&& Errors[0].Contains(TEXT("long")) && Errors[1].Contains(TEXT("many")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsSoakLogTallyTest, "Aquaria.Diagnostics.SoakLogTally", AquariaTest::Flags)

bool FAquariaDiagnosticsSoakLogTallyTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("A key has each run of digits as one #"), FAquariaLogTally::MakeKey(TEXT("took 44.55ms to execute 5 commands")), FString(TEXT("took #.#ms to execute # commands")));
	TestEqual(TEXT("...and no message, an empty key"), FAquariaLogTally::MakeKey(nullptr), FString());

	FAquariaLogTally Tally;
	const FName Engine(TEXT("LogEngine"));
	const FName Game(TEXT("LogAquaria"));
	Tally.Serialize(TEXT("Took 44 ms"), ELogVerbosity::Warning, Engine);
	Tally.Serialize(TEXT("Took 51 ms"), ELogVerbosity::Warning, Engine);
	Tally.Serialize(TEXT("Took 51 ms"), ELogVerbosity::Error, Engine);
	Tally.Serialize(TEXT("Took 51 ms"), ELogVerbosity::Warning, Game);
	Tally.Serialize(TEXT("Something else"), ELogVerbosity::Warning, Engine);
	Tally.Serialize(TEXT("Only said"), ELogVerbosity::Display, Engine);
	Tally.Serialize(TEXT("Only logged"), ELogVerbosity::Log, Engine);
	Tally.Serialize(TEXT("Detail"), ELogVerbosity::Verbose, Engine);
	Tally.Serialize(TEXT("Warned with a flag"), static_cast<ELogVerbosity::Type>(ELogVerbosity::Warning | ELogVerbosity::BreakOnLog), Engine);
	const TArray<FAquariaLogTally::FKind> Kinds = Tally.GetKinds();
	if (TestEqual(TEXT("Five kinds: numbers aside, by message, category and severity; display, log and verbose lines are not counted"), Kinds.Num(), 5))
	{
		TestTrue(TEXT("Two warnings that differ only in their numbers are one kind, counted twice, with the first as its example"),
			Kinds[0].Count == 2 && Kinds[0].Example == TEXT("Took 44 ms") && Kinds[0].Category == Engine && Kinds[0].Verbosity == ELogVerbosity::Warning);
		TestTrue(TEXT("The same message as an error is another kind"), Kinds[1].Count == 1 && Kinds[1].Verbosity == ELogVerbosity::Error);
		TestTrue(TEXT("...and in another category"), Kinds[2].Count == 1 && Kinds[2].Category == Game);
		TestTrue(TEXT("A severity with a flag is still a warning"), Kinds[4].Example == TEXT("Warned with a flag") && Kinds[4].Verbosity == ELogVerbosity::Warning);
	}

	// Many threads at once, as the engine logs: none lost.
	FAquariaLogTally Busy;
	ParallelFor(1000, [&Busy](int32 Index)
	{
		Busy.Serialize(*FString::Printf(TEXT("Busy %d"), Index), ELogVerbosity::Warning, FName(TEXT("LogTest")));
	});
	const TArray<FAquariaLogTally::FKind> BusyKinds = Busy.GetKinds();
	TestTrue(TEXT("1000 warnings from many threads are counted, all of one kind"), BusyKinds.Num() == 1 && BusyKinds[0].Count == 1000);

	// Past MaxKinds kinds, messages are only counted.
	FAquariaLogTally Many;
	for (int32 Index = 0; Index < FAquariaLogTally::MaxKinds + 5; ++Index)
	{
		Many.Serialize(*FString::Printf(TEXT("Kind %s"), *FString::ChrN(Index % 26 + 1, TEXT('a') + Index / 26)), ELogVerbosity::Warning, Engine);
	}
	TestTrue(FString::Printf(TEXT("%d kinds are kept apart; the 5 more are counted together"), FAquariaLogTally::MaxKinds), Many.GetKinds().Num() == FAquariaLogTally::MaxKinds && Many.GetOtherCount() == 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDiagnosticsSoakEvaluateTest, "Aquaria.Diagnostics.SoakEvaluate", AquariaTest::Flags)

bool FAquariaDiagnosticsSoakEvaluateTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSoak;
	double From = 0.0;
	double To = 0.0;
	TestFalse(TEXT("Growth needs 8 values"), MeasureGrowth(TArray<double>({ 1, 2, 3, 4, 5, 6, 7 }), From, To));
	TestTrue(TEXT("...and compares the medians of the second quarter and the last (the first, the start, left out)"),
		MeasureGrowth(TArray<double>({ 100, 100, 10, 12, 0, 0, 20, 30 }), From, To) && From == 11.0 && To == 25.0);

	// A steady run: 40 samples, 4 saves of about the same size, nothing logged.
	FAquariaSoakFindings Steady;
	for (int32 Index = 0; Index < 40; ++Index)
	{
		FAquariaSoakSample& Sample = Steady.Samples.AddDefaulted_GetRef();
		Sample.RealSeconds = 15.0 * (Index + 1);
		Sample.CommittedMb = (Index < 5 ? 1500.0 : 2000.0) + (Index % 3) * 10.0;
		Sample.PhysicalMb = 1200.0 + (Index % 2) * 50.0;
		Sample.Objects = 40000 + (Index % 4) * 100;
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FAquariaSoakSave& Save = Steady.Saves.AddDefaulted_GetRef();
		Save.bSaved = true;
		Save.bLoaded = true;
		Save.Bytes = 500000 + Index * 1000;
	}
	const FAquariaSoakVerdict Passed = Evaluate(Steady, GetAllowedWarnings());
	TestTrue(FString::Printf(TEXT("A steady run passes, its start's growth aside (%s)"), *FString::Join(Passed.Failures, TEXT("; "))), Passed.bPassed && Passed.Failures.IsEmpty());
	TestTrue(TEXT("...with notes of its memory and objects, and that 4 saves are too few to measure their growth"),
		Passed.Notes.ContainsByPredicate([](const FString& Note) { return Note.StartsWith(TEXT("committed memory: 20")); })
		&& Passed.Notes.ContainsByPredicate([](const FString& Note) { return Note.StartsWith(TEXT("objects alive: 40")); })
		&& Passed.Notes.ContainsByPredicate([](const FString& Note) { return Note.StartsWith(TEXT("save size: too few values (4)")); }));

	auto FailsWith = [this](const TCHAR* What, const FAquariaSoakFindings& Findings, const TCHAR* Fragment, TConstArrayView<FAquariaSoakAllowance> Allowed = GetAllowedWarnings())
	{
		const FAquariaSoakVerdict Verdict = Evaluate(Findings, Allowed);
		TestTrue(FString::Printf(TEXT("%s fails it, saying \"%s\" (%s)"), What, Fragment, *FString::Join(Verdict.Failures, TEXT("; "))),
			!Verdict.bPassed && Verdict.Failures.ContainsByPredicate([Fragment](const FString& Failure) { return Failure.Contains(Fragment); }));
	};
	FAquariaSoakFindings Empty;
	FailsWith(TEXT("No sample"), Empty, TEXT("no sample"));
	FailsWith(TEXT("...nor save"), Empty, TEXT("nothing was saved"));

	// The log.
	auto Logged = [](FName Category, ELogVerbosity::Type Verbosity, const TCHAR* Example, int32 Count)
	{
		FAquariaLogTally::FKind Kind;
		Kind.Category = Category;
		Kind.Verbosity = Verbosity;
		Kind.Example = Example;
		Kind.Key = FAquariaLogTally::MakeKey(Example);
		Kind.Count = Count;
		return Kind;
	};
	FAquariaSoakFindings Warned = Steady;
	Warned.Logged.Add(Logged(TEXT("LogAquaria"), ELogVerbosity::Warning, TEXT("Load of slot soak failed"), 1));
	FailsWith(TEXT("A warning of the game's own"), Warned, TEXT("1 warning(s) logged: LogAquaria: Load of slot soak failed"));
	FAquariaSoakFindings Errored = Steady;
	Errored.Logged.Add(Logged(TEXT("LogTemp"), ELogVerbosity::Error, TEXT("Broken"), 3));
	FailsWith(TEXT("An error"), Errored, TEXT("3 error(s) logged: LogTemp: Broken"));

	const FAquariaSoakAllowance Allowances[] = { { TEXT("LogEngine"), TEXT("took"), 2, TEXT("a test's reason") } };
	FAquariaSoakFindings Allowed = Steady;
	Allowed.Logged.Add(Logged(TEXT("LogEngine"), ELogVerbosity::Warning, TEXT("It took 5 ms"), 1));
	Allowed.Logged.Add(Logged(TEXT("LogEngine"), ELogVerbosity::Warning, TEXT("It took 5 ms, again"), 1));
	const FAquariaSoakVerdict AllowedVerdict = Evaluate(Allowed, Allowances);
	TestTrue(TEXT("Allowed warnings, as often as allowed, pass, with a note giving the reason"), AllowedVerdict.bPassed
		&& AllowedVerdict.Notes.ContainsByPredicate([](const FString& Note) { return Note.Contains(TEXT("allowed: 2 warning(s) LogEngine \"took\" (a test's reason)")); }));
	TestNull(TEXT("An error is never allowed"), FindAllowance(Logged(TEXT("LogEngine"), ELogVerbosity::Error, TEXT("It took 5 ms"), 1), Allowances));
	TestNull(TEXT("...nor a warning of another category"), FindAllowance(Logged(TEXT("LogRHI"), ELogVerbosity::Warning, TEXT("It took 5 ms"), 1), Allowances));
	Allowed.Logged.Add(Logged(TEXT("LogEngine"), ELogVerbosity::Warning, TEXT("It took 6 ms, a third"), 1));
	FailsWith(TEXT("An allowed warning logged more often than allowed"), Allowed, TEXT("was logged 3 times, more than the 2 allowed"), Allowances);
	FAquariaSoakFindings Overflow = Steady;
	Overflow.OtherLogged = 7;
	FailsWith(TEXT("Messages past the kinds kept"), Overflow, TEXT("7 more warning(s) or error(s)"));

	// Growth.
	FAquariaSoakFindings Leaking = Steady;
	for (int32 Index = 0; Index < Leaking.Samples.Num(); ++Index)
	{
		Leaking.Samples[Index].CommittedMb = 2000.0 + 10.0 * Index;
	}
	// 200 MB from the second quarter's median to the last's, over the limit of 5% (107 MB).
	FailsWith(TEXT("Committed memory growing 10 MB a sample"), Leaking, TEXT("committed memory grew"));
	FAquariaSoakFindings Trimmed = Steady;
	for (int32 Index = 0; Index < Trimmed.Samples.Num(); ++Index)
	{
		Trimmed.Samples[Index].PhysicalMb = 1000.0 + 10.0 * Index;
	}
	const FAquariaSoakVerdict TrimmedVerdict = Evaluate(Trimmed, GetAllowedWarnings());
	TestTrue(TEXT("Memory in RAM growing is noted, not failed: the system trims and grows it"), TrimmedVerdict.bPassed
		&& TrimmedVerdict.Notes.ContainsByPredicate([](const FString& Note) { return Note.StartsWith(TEXT("memory in RAM grew (not a failure)")); }));
	FAquariaSoakFindings Objects = Steady;
	for (int32 Index = 0; Index < Objects.Samples.Num(); ++Index)
	{
		Objects.Samples[Index].Objects = 40000 + 200 * Index;
	}
	FailsWith(TEXT("Objects alive growing 200 a sample"), Objects, TEXT("objects alive grew"));

	// Saves.
	FAquariaSoakFindings Unsaved = Steady;
	Unsaved.Saves[2].bLoaded = false;
	Unsaved.Saves[2].GameDays = 60.0;
	Unsaved.Saves[2].Problems.Add(TEXT("the file is damaged"));
	FailsWith(TEXT("A load failing"), Unsaved, TEXT("loading after 60.0 game days failed: the file is damaged"));
	FAquariaSoakFindings Growing = Steady;
	Growing.Saves.Reset();
	for (int32 Index = 0; Index < 12; ++Index)
	{
		FAquariaSoakSave& Save = Growing.Saves.AddDefaulted_GetRef();
		Save.bSaved = true;
		Save.bLoaded = true;
		Save.Bytes = 500000 + Index * 50000;
	}
	FailsWith(TEXT("Saves growing 50 kB each"), Growing, TEXT("save size grew"));

	// The aquariums' state.
	FAquariaSoakFindings Broken = Steady;
	Broken.StateProblemCount = 3;
	Broken.StateProblems.Add(TEXT("aquarium X after 4.0 game days: nitrogen does not balance"));
	FailsWith(TEXT("A problem in an aquarium's state"), Broken, TEXT("3 problem(s) in the aquariums' state, the first: aquarium X after 4.0 game days: nitrogen does not balance"));

	// The run itself (M32 review): the room asked for, a clock that ran, and nothing that paused it.
	FAquariaSoakFindings Asked = Steady;
	Asked.TanksAsked = 4;
	Asked.TanksInRoom = 4;
	Asked.ExpectedGameDays = 900.0;
	Asked.GameDaysRun = 880.0;
	const FAquariaSoakVerdict AsAsked = Evaluate(Asked, GetAllowedWarnings());
	TestTrue(FString::Printf(TEXT("A run as asked passes (%s)"), *FString::Join(AsAsked.Failures, TEXT("; "))), AsAsked.bPassed);
	TestFalse(TEXT("...with no note of its clock, 98% of the days run"), AsAsked.Notes.ContainsByPredicate([](const FString& Note) { return Note.Contains(TEXT("game clock")); }));
	FAquariaSoakFindings FewerTanks = Asked;
	FewerTanks.TanksInRoom = 1;
	FailsWith(TEXT("A room with fewer aquariums than asked"), FewerTanks, TEXT("the room held 1 aquarium(s) of the 4 asked for"));
	FAquariaSoakFindings SlowClock = Asked;
	SlowClock.GameDaysRun = 450.0;
	const FAquariaSoakVerdict Slow = Evaluate(SlowClock, GetAllowedWarnings());
	TestTrue(TEXT("A clock at half speed passes, with a note"), Slow.bPassed
		&& Slow.Notes.Contains(TEXT("the game clock ran 450.0 of the 900.0 game days the run's time asks for: slow frames lose game time")));
	FAquariaSoakFindings StoppedClock = Asked;
	StoppedClock.GameDaysRun = 0.0;
	FailsWith(TEXT("A clock that never ran"), StoppedClock, TEXT("the game clock ran 0.0 of the 900.0 game days the run's time asks for (at least 25% must run)"));
	StoppedClock.GameDaysRun = 200.0;
	FailsWith(TEXT("...or ran under a quarter of the days"), StoppedClock, TEXT("at least 25% must run"));
	FAquariaSoakFindings Paused = Asked;
	Paused.TimesFoundPaused = 2;
	FailsWith(TEXT("A simulation found paused"), Paused, TEXT("the simulation was found paused 2 time(s), and run again"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
