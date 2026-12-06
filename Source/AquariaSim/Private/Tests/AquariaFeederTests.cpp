// Automatic feeders (M15): the feeding schedule, feedings inside the fixed step at the hours the
// clock reaches, the hopper running out, the feeder's actions, validation and the host.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include <limits>

namespace AquariaFeederTest
{
	using namespace AquariaSimTest;

	/** A feeder for tests, independent of the content data (Data/equipment.json). Placeholder values. */
	FAquariaFeederSpec MakeFeederSpec(double HopperMg = 10000.0, int32 MaxFeedings = 4)
	{
		FAquariaFeederSpec Spec;
		Spec.ModelId = TEXT("feeder.example.drum");
		Spec.HopperCapacityMg = HopperMg;
		Spec.MinPortionMg = 50.0;
		Spec.MaxPortionMg = 600.0;
		Spec.MaxFeedingsPerDay = MaxFeedings;
		return Spec;
	}

	/** Whether every feeding of Feedings happened at a time the step it came from covered. */
	bool AreFeedingsTimed(const TArray<FAquariaFeederFeeding>& Feedings, FString& OutProblem)
	{
		for (const FAquariaFeederFeeding& Feeding : Feedings)
		{
			const double ClockHour = AquariaUnits::HourOfDay(Feeding.SimSeconds);
			if (!FMath::IsNearlyEqual(ClockHour, Feeding.Hour, 1.0e-6) && !FMath::IsNearlyEqual(FMath::Abs(ClockHour - Feeding.Hour), 24.0, 1.0e-6))
			{
				OutProblem = FString::Printf(TEXT("a feeding at %g h is on the clock at %g h"), Feeding.Hour, ClockHour);
				return false;
			}
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeedingScheduleTest, "Aquaria.Sim.Feeder.Schedule", AquariaSimTest::Flags)

bool FAquariaFeedingScheduleTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("Hours are sorted, those off the clock dropped"), FAquariaTankSimulator::MakeFeedingSchedule({ 18.0, 24.0, -1.0, NaN, 8.0 }, 4), TArray<double>{ 8.0, 18.0 });
	TestEqual(TEXT("Hours closer than the gap are dropped"), FAquariaTankSimulator::MakeFeedingSchedule({ 8.0, 8.5, 9.0 }, 4), TArray<double>{ 8.0, 9.0 });
	TestEqual(TEXT("Around midnight too"), FAquariaTankSimulator::MakeFeedingSchedule({ 0.5, 12.0, 23.8 }, 4), TArray<double>{ 0.5, 12.0 });
	TestEqual(TEXT("At most MaxFeedings, the earliest first"), FAquariaTankSimulator::MakeFeedingSchedule({ 20.0, 8.0, 12.0, 16.0 }, 2), TArray<double>{ 8.0, 12.0 });
	TestEqual(TEXT("No feedings allowed, none kept"), FAquariaTankSimulator::MakeFeedingSchedule({ 8.0 }, 0).Num(), 0);

	TArray<FString> Errors;
	TestTrue(TEXT("An empty schedule is usable (the feeder idles)"), FAquariaTankSimulator::IsValidFeedingSchedule({}, 4, TEXT("T"), Errors));
	TestTrue(TEXT("Rising hours an hour apart are usable"), FAquariaTankSimulator::IsValidFeedingSchedule({ 0.0, 1.0, 23.0 }, 4, TEXT("T"), Errors));
	TestEqual(TEXT("...with no errors"), Errors.Num(), 0);
	TestFalse(TEXT("Too many feedings"), FAquariaTankSimulator::IsValidFeedingSchedule({ 8.0, 12.0, 16.0 }, 2, TEXT("T"), Errors));
	TestFalse(TEXT("Falling hours"), FAquariaTankSimulator::IsValidFeedingSchedule({ 12.0, 8.0 }, 4, TEXT("T"), Errors));
	TestFalse(TEXT("Hours too close"), FAquariaTankSimulator::IsValidFeedingSchedule({ 8.0, 8.5 }, 4, TEXT("T"), Errors));
	TestFalse(TEXT("Too close around midnight"), FAquariaTankSimulator::IsValidFeedingSchedule({ 0.2, 23.5 }, 4, TEXT("T"), Errors));
	TestFalse(TEXT("24:00 is not on the clock (it is 00:00)"), FAquariaTankSimulator::IsValidFeedingSchedule({ 24.0 }, 4, TEXT("T"), Errors));
	TestFalse(TEXT("NaN is not on the clock"), FAquariaTankSimulator::IsValidFeedingSchedule({ NaN }, 4, TEXT("T"), Errors));
	TestTrue(TEXT("Each problem names where it is"), !Errors.IsEmpty() && Errors.ContainsByPredicate([](const FString& Error) { return !Error.StartsWith(TEXT("T: ")); }) == false);

	// The check and the builder allow the same rounding on the gap, so a schedule the check accepts
	// is kept whole when a swap rebuilds it.
	const double Near = FAquariaFeederSpec::MinFeedingGapHours - 0.5 * FAquariaFeederSpec::FeedingGapToleranceHours;
	const double Short = FAquariaFeederSpec::MinFeedingGapHours - 2.0 * FAquariaFeederSpec::FeedingGapToleranceHours;
	TArray<FString> GapErrors;
	TestTrue(TEXT("A gap short by less than the rounding is usable"), FAquariaTankSimulator::IsValidFeedingSchedule({ 8.0, 8.0 + Near }, 4, TEXT("T"), GapErrors));
	TestEqual(TEXT("...and kept whole by the builder"), FAquariaTankSimulator::MakeFeedingSchedule({ 8.0, 8.0 + Near }, 4), TArray<double>{ 8.0, 8.0 + Near });
	TestEqual(TEXT("...also around midnight"), FAquariaTankSimulator::MakeFeedingSchedule({ 0.5, 23.5 + 0.5 * FAquariaFeederSpec::FeedingGapToleranceHours }, 4).Num(), 2);
	TestFalse(TEXT("A gap short by more is not"), FAquariaTankSimulator::IsValidFeedingSchedule({ 8.0, 8.0 + Short }, 4, TEXT("T"), GapErrors));
	TestEqual(TEXT("...and the builder drops it"), FAquariaTankSimulator::MakeFeedingSchedule({ 8.0, 8.0 + Short }, 4), TArray<double>{ 8.0 });

	FAquariaFeederState Feeder;
	TestEqual(TEXT("No feedings: no next feeding"), Feeder.GetNextFeedingHour(10.0), -1.0);
	Feeder.FeedingHours = { 8.0, 18.0 };
	TestEqual(TEXT("The next feeding is the first at or after now"), Feeder.GetNextFeedingHour(10.0), 18.0);
	TestEqual(TEXT("...a feeding now is next"), Feeder.GetNextFeedingHour(8.0), 8.0);
	TestEqual(TEXT("...after the last, tomorrow's first"), Feeder.GetNextFeedingHour(19.0), 8.0);
	Feeder.PortionMg = 250.0;
	TestEqual(TEXT("The daily food is the portion times the feedings"), Feeder.GetDailyFoodMg(), 500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederFeedsOnScheduleTest, "Aquaria.Sim.Feeder.FeedsOnceAtEachHour", AquariaSimTest::Flags)

bool FAquariaFeederFeedsOnScheduleTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	// Steps of many sizes, some not dividing an hour, cross each feeding hour once: three days (less
	// a minute, so no step reaches the fourth morning) of two feedings, the first at the very start
	// (09:00 is game time 0) and one just before midnight.
	for (const double Step : { 60.0, 7.0, 600.0, 1000.0, 3600.0 })
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		AddFishSchool(Tank, 10, 2.0, 0.5);
		const FGuid FeederId = FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(), FGuid::NewGuid(), { 9.0, 23.75 }, 200.0, true).FeederId;
		const FAquariaStepReport Report = RunFor(Tank, Tuning, 3.0 * Day - 60.0, Step);
		const FAquariaFeederState& Feeder = *Tank.FindFeeder(FeederId);
		const FString Where = FString::Printf(TEXT("steps of %g s"), Step);
		TestEqual(FString::Printf(TEXT("%s: six feedings in three days"), *Where), Report.FeederFeedings.Num(), 6);
		TestEqual(FString::Printf(TEXT("%s: ...all given"), *Where), Feeder.FeedingsGiven, 6);
		TestEqual(FString::Printf(TEXT("%s: ...none missed"), *Where), Feeder.FeedingsMissed, 0);
		TestEqual(FString::Printf(TEXT("%s: the hopper gave six portions"), *Where), Feeder.FoodInHopperMg, 10000.0 - 6.0 * 200.0, 1.0e-9);
		TestEqual(FString::Printf(TEXT("%s: ...and counted them"), *Where), Feeder.FoodDispensedMg, 1200.0, 1.0e-9);
		FString Problem;
		const bool bTimed = AreFeedingsTimed(Report.FeederFeedings, Problem);
		TestTrue(FString::Printf(TEXT("%s: each feeding is reported at its hour (%s)"), *Where, *Problem), bTimed);
		if (Report.FeederFeedings.Num() == 6)
		{
			TestEqual(FString::Printf(TEXT("%s: the first feeds at the start"), *Where), Report.FeederFeedings[0].SimSeconds, 0.0, 1.0e-6);
			TestEqual(FString::Printf(TEXT("%s: the second at 23:45"), *Where), Report.FeederFeedings[1].SimSeconds, 14.75 * Hour, 1.0e-6);
			TestEqual(FString::Printf(TEXT("%s: ...which fed the fish"), *Where), Report.FeederFeedings[1].Result.FoodMg, 200.0, 1.0e-9);
			TestEqual(FString::Printf(TEXT("%s: the last on the third evening"), *Where), Report.FeederFeedings[5].SimSeconds, 2.0 * Day + 14.75 * Hour, 1.0e-6);
		}
	}

	// A step covers [start, end): the step ending at 09:30 does not give the 09:30 feeding; the one
	// starting then does.
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(), FGuid::NewGuid(), { 9.5 }, 100.0, true);
		TestEqual(TEXT("Not in the steps up to 09:30"), RunFor(Tank, Tuning, 30.0 * 60.0).FeederFeedings.Num(), 0);
		TestEqual(TEXT("In the step from 09:30"), RunFor(Tank, Tuning, 60.0).FeederFeedings.Num(), 1);
		TestEqual(TEXT("...and not again that day"), RunFor(Tank, Tuning, 23.0 * Hour).FeederFeedings.Num(), 0);
	}

	// A switched-off feeder feeds nothing; its hopper keeps.
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		const FGuid FeederId = FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(), FGuid::NewGuid(), { 10.0, 18.0 }, 300.0, false).FeederId;
		TestEqual(TEXT("A switched-off feeder feeds nothing"), RunFor(Tank, Tuning, 2.0 * Day).FeederFeedings.Num(), 0);
		TestEqual(TEXT("...and keeps its food"), Tank.FindFeeder(FeederId)->FoodInHopperMg, 10000.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederHopperTest, "Aquaria.Sim.Feeder.HopperRunsOut", AquariaSimTest::Flags)

bool FAquariaFeederHopperTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();
	FAquariaTankState Tank = MakeTankWithFilter();
	AddFishSchool(Tank, 10, 2.0, 0.5);
	// 1000 mg at 400 mg a feeding: two full portions, a last one of 200 mg, then nothing.
	const FGuid FeederId = FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(1000.0), FGuid::NewGuid(), { 10.0, 18.0 }, 400.0, true).FeederId;
	const double FoodNBefore = Tank.Ledger.AddedAsFoodMgN;
	const FAquariaStepReport Report = RunFor(Tank, Tuning, 3.0 * Day);
	const FAquariaFeederState& Feeder = *Tank.FindFeeder(FeederId);
	TestEqual(TEXT("Six feeding times in three days"), Report.FeederFeedings.Num(), 6);
	TestEqual(TEXT("Three given"), Feeder.FeedingsGiven, 3);
	TestEqual(TEXT("Three missed"), Feeder.FeedingsMissed, 3);
	TestEqual(TEXT("The hopper is empty"), Feeder.FoodInHopperMg, 0.0);
	TestEqual(TEXT("All its food went into the tank"), Feeder.FoodDispensedMg, 1000.0, 1.0e-9);
	if (Report.FeederFeedings.Num() == 6)
	{
		TestEqual(TEXT("The third feeding is what was left"), Report.FeederFeedings[2].Result.FoodMg, 200.0, 1.0e-9);
		TestTrue(TEXT("The fourth is missed"), Report.FeederFeedings[3].bMissed && Report.FeederFeedings[3].Result.FoodMg == 0.0);
		TestFalse(TEXT("...the third was not"), Report.FeederFeedings[2].bMissed);
	}
	TestEqual(TEXT("The ledger counts the feeder's food as food"), Tank.Ledger.AddedAsFoodMgN - FoodNBefore, 1000.0 * Tuning.FoodNitrogenFraction, 1.0e-9);
	FString Problem;
	const bool bValid = IsTankValid(Tank, Problem);
	TestTrue(FString::Printf(TEXT("The tank stays valid (%s)"), *Problem), bValid);

	TestEqual(TEXT("A refill adds what the hopper lacks"), FAquariaTankSimulator::RefillFeeder(Tank, FeederId), 1000.0);
	TestEqual(TEXT("...a full hopper takes nothing"), FAquariaTankSimulator::RefillFeeder(Tank, FeederId), 0.0);
	TestTrue(TEXT("...an unknown feeder is refused"), FAquariaTankSimulator::RefillFeeder(Tank, FGuid::NewGuid()) < 0.0);
	TestEqual(TEXT("A refilled feeder feeds again"), RunFor(Tank, Tuning, Day).FeederFeedings.FilterByPredicate([](const FAquariaFeederFeeding& Feeding) { return !Feeding.bMissed; }).Num(), 2);

	// One step of two days from 09:00 holds four feedings: they are given in time order, so the
	// hopper (two portions) runs out on the second day's, not on each day's 18:00.
	FAquariaTankState Long = MakeTankWithFilter();
	AddFishSchool(Long, 10, 2.0, 0.5);
	const FGuid LongId = FAquariaTankSimulator::InstallFeeder(Long, MakeFeederSpec(400.0), FGuid::NewGuid(), { 11.0, 18.0 }, 200.0, true).FeederId;
	const FAquariaStepReport LongReport = FAquariaTankSimulator::Step(Long, Tuning, 2.0 * Day);
	if (TestEqual(TEXT("A two-day step holds four feedings"), LongReport.FeederFeedings.Num(), 4))
	{
		bool bInOrder = true;
		for (int32 Index = 1; Index < LongReport.FeederFeedings.Num(); ++Index)
		{
			bInOrder &= LongReport.FeederFeedings[Index].SimSeconds > LongReport.FeederFeedings[Index - 1].SimSeconds;
		}
		TestTrue(TEXT("...listed in time order"), bInOrder);
		TestTrue(TEXT("...the first day's 11:00 and 18:00 given"), !LongReport.FeederFeedings[0].bMissed && LongReport.FeederFeedings[0].Hour == 11.0
			&& !LongReport.FeederFeedings[1].bMissed && LongReport.FeederFeedings[1].Hour == 18.0);
		TestTrue(TEXT("...the second day's missed"), LongReport.FeederFeedings[2].bMissed && LongReport.FeederFeedings[3].bMissed);
	}
	TestTrue(TEXT("...and counted so"), Long.FindFeeder(LongId) && Long.FindFeeder(LongId)->FeedingsGiven == 2 && Long.FindFeeder(LongId)->FeedingsMissed == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederIsPlayerFeedingTest, "Aquaria.Sim.Feeder.FeedsAsThePlayerDoes", AquariaSimTest::Flags)

bool FAquariaFeederIsPlayerFeedingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();
	// Two identical tanks at 10:00, a feeding's time: one feeder on, the other's off and its owner
	// feeding the same portion by hand at the start of the step from 10:00.
	FAquariaTankState Fed = MakeTankWithFilter();
	SetMaturity(Fed, 0.5, 0.5);
	AddFishSchool(Fed, 12, 3.0, 0.6);
	FAquariaTankSimulator::InstallFeeder(Fed, MakeFeederSpec(), FGuid::NewGuid(), { 10.0 }, 350.0, true);
	RunFor(Fed, Tuning, Hour);
	FAquariaTankState ByHand = Fed;
	ByHand.Feeders[0].bPowered = false;

	const FAquariaStepReport FeederStep = FAquariaTankSimulator::Step(Fed, Tuning, StepSeconds);
	FAquariaFeedResult HandResult;
	FAquariaTankSimulator::Feed(ByHand, Tuning, 350.0, &HandResult);
	FAquariaTankSimulator::Step(ByHand, Tuning, StepSeconds);

	TestEqual(TEXT("The feeder fed in that step"), FeederStep.FeederFeedings.Num(), 1);
	if (FeederStep.FeederFeedings.Num() == 1)
	{
		const FAquariaFeedResult& FeederResult = FeederStep.FeederFeedings[0].Result;
		TestEqual(TEXT("The fish ate as much"), FeederResult.EatenMg, HandResult.EatenMg);
		TestEqual(TEXT("...as many of them"), FeederResult.Meals.Num(), HandResult.Meals.Num());
	}
	FString Difference;
	const bool bSame = AreTanksIdentical(Fed, ByHand, Difference);
	TestTrue(FString::Printf(TEXT("The tanks are the same after the step (%s)"), *Difference), bSame);
	TestEqual(TEXT("...the same food in the ledger"), Fed.Ledger.AddedAsFoodMgN, ByHand.Ledger.AddedAsFoodMgN);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederActionsTest, "Aquaria.Sim.Feeder.Actions", AquariaSimTest::Flags)

bool FAquariaFeederActionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	AddExpectedMessagePlain(TEXT("ReplaceFeeder: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState Tank = MakeTankWithFilter();
	Tank.SimTimeSeconds = 2.0 * Hour;

	// Installing clamps the portion into the model's range and keeps a usable schedule.
	const FAquariaFeederState Installed = FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(10000.0, 2), FGuid(), { 20.0, 8.0, 8.2, 14.0 }, 5000.0, true);
	const FGuid FeederId = Installed.FeederId;
	TestTrue(TEXT("An invalid id gets a new one"), FeederId.IsValid());
	TestEqual(TEXT("The hopper starts full"), Installed.FoodInHopperMg, 10000.0);
	TestEqual(TEXT("The portion is brought into range"), Installed.PortionMg, 600.0);
	TestEqual(TEXT("The schedule keeps the model's two, sorted and apart"), Installed.FeedingHours, TArray<double>{ 8.0, 14.0 });
	TestEqual(TEXT("It records when it was installed"), Installed.InstalledAtSimSeconds, 2.0 * Hour);
	TArray<FString> Errors;
	TestTrue(TEXT("The tank with it is valid"), AquariaStateValidation::ValidateTank(Tank, Errors));

	TestTrue(TEXT("Hours in any order are kept ascending"), FAquariaTankSimulator::SetFeederSchedule(Tank, FeederId, { 19.0, 7.0 }) && Tank.Feeders[0].FeedingHours == TArray<double>{ 7.0, 19.0 });
	TestFalse(TEXT("More hours than the model gives are refused"), FAquariaTankSimulator::SetFeederSchedule(Tank, FeederId, { 7.0, 12.0, 19.0 }));
	TestFalse(TEXT("Hours too close are refused"), FAquariaTankSimulator::SetFeederSchedule(Tank, FeederId, { 7.0, 7.5 }));
	TestTrue(TEXT("...changing nothing"), Tank.Feeders[0].FeedingHours == TArray<double>{ 7.0, 19.0 });
	TestTrue(TEXT("No hours at all idles the feeder"), FAquariaTankSimulator::SetFeederSchedule(Tank, FeederId, {}) && Tank.Feeders[0].FeedingHours.IsEmpty());
	TestTrue(TEXT("...and hours bring it back"), FAquariaTankSimulator::SetFeederSchedule(Tank, FeederId, { 11.0, 18.0 }));

	TestTrue(TEXT("A portion in range is set"), FAquariaTankSimulator::SetFeederPortion(Tank, FeederId, 250.0) && Tank.Feeders[0].PortionMg == 250.0);
	TestFalse(TEXT("Too small a portion is refused"), FAquariaTankSimulator::SetFeederPortion(Tank, FeederId, 10.0));
	TestFalse(TEXT("Too big a portion is refused"), FAquariaTankSimulator::SetFeederPortion(Tank, FeederId, 700.0));
	TestFalse(TEXT("NaN is refused"), FAquariaTankSimulator::SetFeederPortion(Tank, FeederId, std::numeric_limits<double>::quiet_NaN()));
	TestEqual(TEXT("...changing nothing"), Tank.Feeders[0].PortionMg, 250.0);
	TestTrue(TEXT("The feeder switches off"), FAquariaTankSimulator::SetFeederPowered(Tank, FeederId, false) && !Tank.Feeders[0].bPowered);
	const FGuid Unknown = FGuid::NewGuid();
	TestFalse(TEXT("Unknown feeders are refused: schedule"), FAquariaTankSimulator::SetFeederSchedule(Tank, Unknown, { 8.0 }));
	TestFalse(TEXT("...portion"), FAquariaTankSimulator::SetFeederPortion(Tank, Unknown, 100.0));
	TestFalse(TEXT("...switch"), FAquariaTankSimulator::SetFeederPowered(Tank, Unknown, true));

	// A swap keeps the id, the switch, the schedule (cut to the model) and the portion (brought into range).
	Tank.Feeders[0].FoodInHopperMg = 100.0;
	Tank.Feeders[0].FeedingsGiven = 9;
	FAquariaFeederSpec Small = MakeFeederSpec(3000.0, 1);
	Small.ModelId = TEXT("feeder.example.small");
	Small.MaxPortionMg = 200.0;
	TestTrue(TEXT("The feeder is replaced"), FAquariaTankSimulator::ReplaceFeeder(Tank, FeederId, Small));
	const FAquariaFeederState& Swapped = Tank.Feeders[0];
	TestTrue(TEXT("...keeping its id and its switch"), Swapped.FeederId == FeederId && !Swapped.bPowered);
	TestEqual(TEXT("...the new model"), Swapped.ModelId, FName(TEXT("feeder.example.small")));
	TestEqual(TEXT("...the first feeding the model gives"), Swapped.FeedingHours, TArray<double>{ 11.0 });
	TestEqual(TEXT("...the portion brought into its range"), Swapped.PortionMg, 200.0);
	TestEqual(TEXT("...full"), Swapped.FoodInHopperMg, 3000.0);
	TestEqual(TEXT("...counting from 0"), Swapped.FeedingsGiven, 0);
	FAquariaFeederSpec Broken = Small;
	Broken.MaxFeedingsPerDay = 0;
	TestFalse(TEXT("An unusable model is refused"), FAquariaTankSimulator::ReplaceFeeder(Tank, FeederId, Broken));
	TestEqual(TEXT("...changing nothing"), Tank.Feeders[0].ModelId, FName(TEXT("feeder.example.small")));
	TestFalse(TEXT("An unknown feeder is not replaced"), FAquariaTankSimulator::ReplaceFeeder(Tank, Unknown, Small));
	Errors.Reset();
	TestTrue(TEXT("The tank stays valid"), AquariaStateValidation::ValidateTank(Tank, Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederValidationTest, "Aquaria.Sim.Feeder.Validation", AquariaSimTest::Flags)

bool FAquariaFeederValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	AddExpectedMessagePlain(TEXT("corrected 1 invalid simulation value"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState Tank = MakeTankWithFilter();
	FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(), FGuid::NewGuid(), { 11.0, 18.0 }, 300.0, true);
	TArray<FString> Errors;
	TestTrue(TEXT("A tank with a feeder is valid"), AquariaStateValidation::ValidateTank(Tank, Errors));

	auto Refused = [this, &Tank](const TCHAR* What, TFunctionRef<void(FAquariaTankState&)> Break)
	{
		FAquariaTankState Broken = Tank;
		Break(Broken);
		TArray<FString> BrokenErrors;
		TestFalse(What, AquariaStateValidation::ValidateTank(Broken, BrokenErrors));
	};
	Refused(TEXT("More food than the hopper holds"), [](FAquariaTankState& T) { T.Feeders[0].FoodInHopperMg = 20000.0; });
	Refused(TEXT("A portion outside the model's range"), [](FAquariaTankState& T) { T.Feeders[0].PortionMg = 10.0; });
	Refused(TEXT("Falling feeding hours"), [](FAquariaTankState& T) { T.Feeders[0].FeedingHours = { 18.0, 11.0 }; });
	Refused(TEXT("More feedings than the model gives"), [](FAquariaTankState& T) { T.Feeders[0].FeedingHours = { 1.0, 5.0, 9.0, 13.0, 17.0 }; });
	Refused(TEXT("An unusable model"), [](FAquariaTankState& T) { T.Feeders[0].HopperCapacityMg = 0.0; });
	Refused(TEXT("Negative counts"), [](FAquariaTankState& T) { T.Feeders[0].FeedingsMissed = -1; });
	Refused(TEXT("No id"), [](FAquariaTankState& T) { T.Feeders[0].FeederId.Invalidate(); });
	Refused(TEXT("The filter's id"), [](FAquariaTankState& T) { T.Feeders[0].FeederId = T.Filters[0].FilterId; });
	Refused(TEXT("Feeders while it waits for its setup's"), [](FAquariaTankState& T) { T.bFeedersFromSetup = true; });

	// A non-finite hopper is corrected at the next step; the water gets no nitrogen from it.
	Tank.Feeders[0].FoodInHopperMg = std::numeric_limits<double>::quiet_NaN();
	const double CorrectionBefore = Tank.Ledger.SanitizeCorrectionMgN;
	FAquariaTankSimulator::Step(Tank, WithoutFishHarm(), StepSeconds);
	TestEqual(TEXT("The hopper is corrected to empty"), Tank.Feeders[0].FoodInHopperMg, 0.0);
	TestEqual(TEXT("...adding no nitrogen"), Tank.Ledger.SanitizeCorrectionMgN, CorrectionBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederHostTest, "Aquaria.Sim.Host.Feeders", AquariaSimTest::Flags)

bool FAquariaFeederHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFeederTest;
	AddExpectedMessagePlain(TEXT("SetFeeders: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);
	AddExpectedMessagePlain(TEXT("SetTankFeederSchedule: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SetTankFeederPortion: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SetTankFeederPowered: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("RefillTankFeeder: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceTankFeeder: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeTankWithFilter();
	const FGuid TankId = Initial.TankId;
	Initial.bFeedersFromSetup = true;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));
	FAquariaTankState Other = MakeDarkTank();
	const FGuid OtherPumpId = FAquariaTankSimulator::InstallAirPump(Other, MakeAirPumpSpec(), FGuid::NewGuid(), EAquariaAirPumpMode::Always).AirPumpId;
	TestTrue(TEXT("Another tank registers"), Simulation.AddTank(MoveTemp(Other)));

	FAquariaTankState Scratch = MakeDarkTank();
	const FAquariaFeederState Feeder = FAquariaTankSimulator::InstallFeeder(Scratch, MakeFeederSpec(), FGuid::NewGuid(), { 11.0, 18.0 }, 300.0, false);
	TestFalse(TEXT("An unknown tank's feeders are refused"), Simulation.SetFeeders(FGuid::NewGuid(), { Feeder }));
	FAquariaFeederState SharedId = Feeder;
	SharedId.FeederId = OtherPumpId;
	TestFalse(TEXT("A feeder whose id another tank's air pump has is refused"), Simulation.SetFeeders(TankId, { SharedId }));
	TestTrue(TEXT("The setup's feeder is given"), Simulation.SetFeeders(TankId, { Feeder }));
	TestTrue(TEXT("...and the tank no longer waits for it"), !Simulation.FindTank(TankId)->bFeedersFromSetup && Simulation.FindTank(TankId)->Feeders.Num() == 1);
	TestFalse(TEXT("A tank that has its feeders takes no more from its setup"), Simulation.SetFeeders(TankId, { Feeder }));

	TestTrue(TEXT("The schedule is set through the host"), Simulation.SetTankFeederSchedule(TankId, Feeder.FeederId, { 9.0, 21.0 }) && Simulation.FindTank(TankId)->Feeders[0].FeedingHours.Last() == 21.0);
	TestTrue(TEXT("The portion is set through the host"), Simulation.SetTankFeederPortion(TankId, Feeder.FeederId, 120.0) && Simulation.FindTank(TankId)->Feeders[0].PortionMg == 120.0);
	TestTrue(TEXT("The feeder is switched on through the host"), Simulation.SetTankFeederPowered(TankId, Feeder.FeederId, true) && Simulation.FindTank(TankId)->Feeders[0].bPowered);
	Simulation.RunSteps(60); // 09:00-10:00: the 09:00 feeding.
	TestEqual(TEXT("It fed through the host's steps"), Simulation.FindTank(TankId)->Feeders[0].FeedingsGiven, 1);
	const FAquariaStepReport* Report = Simulation.FindLastReport(TankId);
	TestTrue(TEXT("...and the host's report has the feeding"), Report && Report->FeederFeedings.Num() == 1);
	TestEqual(TEXT("A refill through the host adds what was fed"), Simulation.RefillTankFeeder(TankId, Feeder.FeederId), 120.0);
	FAquariaFeederSpec Large = MakeFeederSpec(30000.0, 6);
	Large.ModelId = TEXT("feeder.example.large");
	TestTrue(TEXT("The feeder is replaced through the host"), Simulation.ReplaceTankFeeder(TankId, Feeder.FeederId, Large) && Simulation.FindTank(TankId)->Feeders[0].HopperCapacityMg == 30000.0);
	const FGuid Unknown = FGuid::NewGuid();
	TestFalse(TEXT("Unknown tanks are refused: schedule"), Simulation.SetTankFeederSchedule(Unknown, Feeder.FeederId, { 9.0 }));
	TestFalse(TEXT("...portion"), Simulation.SetTankFeederPortion(Unknown, Feeder.FeederId, 100.0));
	TestFalse(TEXT("...switch"), Simulation.SetTankFeederPowered(Unknown, Feeder.FeederId, false));
	TestTrue(TEXT("...refill"), Simulation.RefillTankFeeder(Unknown, Feeder.FeederId) < 0.0);
	TestFalse(TEXT("...swap"), Simulation.ReplaceTankFeeder(Unknown, Feeder.FeederId, Large));

	TArray<FString> Errors;
	TestTrue(TEXT("The tank's state stays valid"), AquariaStateValidation::ValidateTank(*Simulation.FindTank(TankId), Errors));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
