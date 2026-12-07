// M17 economy core: the care tally, closing and paying game days, reputation, the records and
// their validation, and the simulation host paying each day as it ends.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaWaterGuidance.h"
#include <limits>

namespace AquariaEconomyTest
{
	using namespace AquariaSimTest;

	/** Game time at which the first day ends: the game starts at 09:00, so 15 h in. */
	inline constexpr double FirstMidnight = 15.0 * Hour;

	/** A tally of a whole day with these average scores, with fish throughout. */
	FAquariaCareTally MakeTally(double Water, double Fish, int32 Deaths = 0, double Seconds = Day, int32 DayNumber = 1)
	{
		FAquariaCareTally Tally;
		Tally.Day = DayNumber;
		Tally.SampledSeconds = Seconds;
		Tally.StockedSeconds = Seconds;
		Tally.WaterScoreSeconds = Water * Seconds;
		Tally.FishScoreSeconds = Fish * Seconds;
		Tally.Deaths = Deaths;
		return Tally;
	}

	/** A finished day for PayDay. */
	FAquariaCareDay MakeDay(int32 DayNumber, double Care, double Income, double Seconds = Day)
	{
		FAquariaCareDay Result;
		Result.TankId = FGuid::NewGuid();
		Result.Day = DayNumber;
		Result.SampledSeconds = Seconds;
		Result.StockedSeconds = Seconds;
		Result.WaterScore = 1.0;
		Result.FishScore = Care;
		Result.Care = Care;
		Result.ReputationFactor = 1.0;
		Result.Income = Income;
		return Result;
	}

	/** Moves the tank's clock by Dt (as a step would) and tallies it. */
	void Tally(FAquariaTankState& Tank, double Dt, TArray<FAquariaCareDay>& OutClosed, int32 Deaths = 0, double Reputation = AquariaEconomy::StartingReputation)
	{
		Tank.SimTimeSeconds += Dt;
		AquariaEconomy::TallyStep(Tank, FAquariaSimTuning(), FAquariaWaterGuidance(), Dt, Deaths, Reputation, OutClosed);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyScoresTest, "Aquaria.Sim.Economy.Scores", AquariaSimTest::Flags)

bool FAquariaEconomyScoresTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("No reputation: factor 0.5"), AquariaEconomy::GetReputationFactor(0.0), 0.5, 1e-12);
	TestEqual(TEXT("Full reputation: factor 1.5"), AquariaEconomy::GetReputationFactor(100.0), 1.5, 1e-12);
	TestEqual(TEXT("Starting reputation: factor 0.7"), AquariaEconomy::GetReputationFactor(AquariaEconomy::StartingReputation), 0.7, 1e-12);
	TestEqual(TEXT("Reputation above the top counts as the top"), AquariaEconomy::GetReputationFactor(250.0), 1.5, 1e-12);
	TestEqual(TEXT("Negative reputation counts as none"), AquariaEconomy::GetReputationFactor(-5.0), 0.5, 1e-12);
	TestEqual(TEXT("A broken reputation counts as the starting one"), AquariaEconomy::GetReputationFactor(NaN), 0.7, 1e-12);

	FAquariaTankState Tank = MakeTank();
	TestEqual(TEXT("No fish: fish score 0"), AquariaEconomy::GetFishScore(Tank), 0.0, 0.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("species.example.community_fish"), 2.0, 0.5);
	Tank.Fish[0].Health = 1.0;
	Tank.Fish[0].Stress = 0.0;
	TestEqual(TEXT("A healthy, calm fish scores 1"), AquariaEconomy::GetFishScore(Tank), 1.0, 1e-12);
	Tank.Fish[0].Health = 0.8;
	Tank.Fish[0].Stress = 0.5;
	TestEqual(TEXT("Health x (1 - 0.5 x stress)"), AquariaEconomy::GetFishScore(Tank), 0.8 * 0.75, 1e-12);
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("species.example.community_fish"), 2.0, 0.5);
	Tank.Fish[1].Health = 1.0;
	Tank.Fish[1].Stress = 0.0;
	TestEqual(TEXT("The average of the fish"), AquariaEconomy::GetFishScore(Tank), (0.6 + 1.0) / 2.0, 1e-12);
	Tank.Fish[1].Health = NaN;
	TestEqual(TEXT("A fish with broken health scores 0"), AquariaEconomy::GetFishScore(Tank), 0.3, 1e-12);

	// The water score follows the chemistry band the water panel shows.
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaTankState Fresh = MakeTank();
	const EAquariaWaterBand FreshBand = FAquariaWaterAssessment::Assess(Fresh.Water, Tuning, Guidance, {}).Chemistry;
	TestEqual(TEXT("Fresh test water is safe"), FreshBand, EAquariaWaterBand::Safe);
	TestEqual(TEXT("Safe water scores 1"), AquariaEconomy::GetWaterScore(Fresh, Tuning, Guidance), 1.0, 0.0);
	// Only species with living fish set the temperature and pH targets, as on the water panel: the
	// species table keeps species whose fish have all died.
	FAquariaTankSpecies Warm;
	Warm.SpeciesId = TEXT("species.example.warm");
	Warm.Sim.AdultBodyMassG = 1.0;
	Warm.Sim.TemperatureC = FAquariaToleranceRange(30.0, 32.0, 31.0);
	Warm.Sim.Ph = FAquariaToleranceRange(6.0, 8.0, 7.0);
	FAquariaTankSimulator::SetSpecies(Fresh, { Warm });
	TestEqual(TEXT("A species with no living fish does not judge the water"), AquariaEconomy::GetWaterScore(Fresh, Tuning, Guidance), 1.0, 0.0);
	FAquariaTankSimulator::AddFish(Fresh, FGuid::NewGuid(), Warm.SpeciesId, 1.0, 0.5);
	TestEqual(TEXT("With one of its fish in the tank, 25 degC is far too cold for it"), AquariaEconomy::GetWaterScore(Fresh, Tuning, Guidance), 0.0, 0.0);
	Fresh.Fish.Reset();
	// Ammonia (as NH3) between the caution and danger marks, then above the danger mark.
	Fresh.Water.AmmoniaMgN = 0.5 * Fresh.Water.VolumeL / AquariaUnits::NitrogenToAmmoniaNH3;
	TestEqual(TEXT("Caution water scores 0.5"), AquariaEconomy::GetWaterScore(Fresh, Tuning, Guidance), AquariaEconomy::CautionWaterScore, 0.0);
	Fresh.Water.AmmoniaMgN = 3.0 * Fresh.Water.VolumeL / AquariaUnits::NitrogenToAmmoniaNH3;
	TestEqual(TEXT("Danger water scores 0"), AquariaEconomy::GetWaterScore(Fresh, Tuning, Guidance), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyCareIncomeTest, "Aquaria.Sim.Economy.CareAndIncome", AquariaSimTest::Flags)

bool FAquariaEconomyCareIncomeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	const FAquariaCareTally Good = MakeTally(1.0, 0.8);
	TestEqual(TEXT("Care = water x fish"), AquariaEconomy::GetCare(Good), 0.8, 1e-12);
	TestEqual(TEXT("Income = 60 x care x day share x reputation factor"), AquariaEconomy::GetIncome(Good, 20.0), 60.0 * 0.8 * 0.7, 1e-9);
	TestEqual(TEXT("A better reputation pays more"), AquariaEconomy::GetIncome(Good, 100.0), 60.0 * 0.8 * 1.5, 1e-9);
	TestEqual(TEXT("Caution water halves the care"), AquariaEconomy::GetCare(MakeTally(0.5, 0.8)), 0.4, 1e-12);
	TestEqual(TEXT("A death costs a quarter of the care"), AquariaEconomy::GetCare(MakeTally(1.0, 0.8, 1)), 0.6, 1e-12);
	TestEqual(TEXT("Two deaths halve it"), AquariaEconomy::GetCare(MakeTally(1.0, 0.8, 2)), 0.4, 1e-12);
	TestEqual(TEXT("Four or more deaths take it all"), AquariaEconomy::GetCare(MakeTally(1.0, 0.8, 5)), 0.0, 0.0);
	TestEqual(TEXT("Half a day pays half"), AquariaEconomy::GetIncome(MakeTally(1.0, 0.8, 0, 0.5 * Day), 20.0), 0.5 * 60.0 * 0.8 * 0.7, 1e-9);
	TestEqual(TEXT("An empty tally pays nothing"), AquariaEconomy::GetIncome(FAquariaCareTally(), 100.0), 0.0, 0.0);
	TestEqual(TEXT("An empty tally's scores are 0"), FAquariaCareTally().GetWaterScore() + FAquariaCareTally().GetFishScore(), 0.0, 0.0);
	TestEqual(TEXT("No fish (fish score 0): no income"), AquariaEconomy::GetIncome(MakeTally(1.0, 0.0), 100.0), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyDayClosesTest, "Aquaria.Sim.Economy.DayClosesAtMidnight", AquariaSimTest::Flags)

bool FAquariaEconomyDayClosesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	AddFishSchool(Tank, 4, 1.0, 0.5);
	TestEqual(TEXT("A new tank tallies day 1"), Tank.Care.Day, 1);

	// Step the tank as the host does, to just before midnight on the first day.
	TArray<FAquariaCareDay> Closed;
	const int32 StepsToMidnight = FMath::RoundToInt32(FirstMidnight / StepSeconds);
	double ExpectedWater = 0.0;
	double ExpectedFish = 0.0;
	for (int32 Index = 0; Index < StepsToMidnight; ++Index)
	{
		const FAquariaStepReport Report = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
		ExpectedWater += AquariaEconomy::GetWaterScore(Tank, Tuning, Guidance) * StepSeconds;
		ExpectedFish += AquariaEconomy::GetFishScore(Tank) * StepSeconds;
		AquariaEconomy::TallyStep(Tank, Tuning, Guidance, StepSeconds, Report.Deaths.Num(), 20.0, Closed);
		if (Index < StepsToMidnight - 1 && !TestEqual(TEXT("No day closes before midnight"), Closed.Num(), 0))
		{
			return false;
		}
	}
	if (!TestEqual(TEXT("The step that ends at midnight closes the day"), Closed.Num(), 1))
	{
		return false;
	}
	const FAquariaCareDay& First = Closed[0];
	TestEqual(TEXT("It is day 1"), First.Day, 1);
	TestEqual(TEXT("Of this tank"), First.TankId, Tank.TankId);
	TestEqual(TEXT("The first day is 15 h long (09:00 to midnight)"), First.SampledSeconds, FirstMidnight, 1e-6);
	TestEqual(TEXT("Its water score is the time average"), First.WaterScore, ExpectedWater / FirstMidnight, 1e-9);
	TestEqual(TEXT("Its fish score is the time average"), First.FishScore, ExpectedFish / FirstMidnight, 1e-9);
	TestTrue(TEXT("A cycled, stocked tank is kept well"), First.Care > 0.5);
	TestEqual(TEXT("Care = water x fish"), First.Care, First.WaterScore * First.FishScore, 1e-9);
	TestEqual(TEXT("Paid for 0.625 of a day at factor 0.7, in whole coins"), First.Income, FMath::RoundHalfFromZero(60.0 * First.Care * 0.625 * 0.7), 0.0);
	TestEqual(TEXT("The factor is recorded"), First.ReputationFactor, 0.7, 1e-12);
	TestEqual(TEXT("The new tally is day 2"), Tank.Care.Day, 2);
	TestEqual(TEXT("And empty"), Tank.Care.SampledSeconds, 0.0, 0.0);

	// A whole second day.
	Closed.Reset();
	for (int32 Index = 0; Index < FMath::RoundToInt32(Day / StepSeconds); ++Index)
	{
		const FAquariaStepReport Report = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
		AquariaEconomy::TallyStep(Tank, Tuning, Guidance, StepSeconds, Report.Deaths.Num(), 20.0, Closed);
	}
	if (TestEqual(TEXT("The second midnight closes day 2"), Closed.Num(), 1))
	{
		TestEqual(TEXT("It is day 2"), Closed[0].Day, 2);
		TestEqual(TEXT("A whole day"), Closed[0].SampledSeconds, Day, 1e-6);
	}
	TestEqual(TEXT("Day 3 is open"), Tank.Care.Day, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyTallyEdgesTest, "Aquaria.Sim.Economy.TallyEdges", AquariaSimTest::Flags)

bool FAquariaEconomyTallyEdgesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	FAquariaTankState Tank = MakeTank();
	AddFishSchool(Tank, 2, 1.0, 0.5);
	TArray<FAquariaCareDay> Closed;

	// Steps that are not steps change nothing.
	const FAquariaCareTally Before = Tank.Care;
	for (const double Dt : { 0.0, -60.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
	{
		AquariaEconomy::TallyStep(Tank, FAquariaSimTuning(), FAquariaWaterGuidance(), Dt, 1, 20.0, Closed);
	}
	TestTrue(TEXT("Invalid steps leave the tally"), Tank.Care.SampledSeconds == Before.SampledSeconds && Tank.Care.Deaths == Before.Deaths);
	TestEqual(TEXT("And close nothing"), Closed.Num(), 0);

	// Deaths add up through the day.
	Tally(Tank, StepSeconds, Closed, 1);
	Tally(Tank, StepSeconds, Closed, 2);
	TestEqual(TEXT("Deaths add up"), Tank.Care.Deaths, 3);
	TestEqual(TEXT("Two steps sampled"), Tank.Care.SampledSeconds, 2.0 * StepSeconds, 1e-9);
	Tank.Care.Deaths = AquariaEconomy::MaxDeathsPerDay;
	Tally(Tank, StepSeconds, Closed, 5);
	TestEqual(TEXT("The count of deaths stops at its bound"), Tank.Care.Deaths, AquariaEconomy::MaxDeathsPerDay);

	// A long step (catching up) samples only the rest of its own day; the days it skips are not tallied.
	Tank.Care = FAquariaCareTally();
	Tank.SimTimeSeconds = 0.0;
	Tally(Tank, 50000.0, Closed);
	TestEqual(TEXT("No day closes within the day"), Closed.Num(), 0);
	Tally(Tank, 2.0 * Day, Closed);
	if (TestEqual(TEXT("A step past two midnights closes its own day once"), Closed.Num(), 1))
	{
		TestEqual(TEXT("Day 1"), Closed[0].Day, 1);
		TestEqual(TEXT("Sampled only up to its midnight"), Closed[0].SampledSeconds, FirstMidnight, 1e-6);
	}
	TestEqual(TEXT("The tally opens on the day the step ended in"), Tank.Care.Day, AquariaUnits::DayNumber(Tank.SimTimeSeconds));
	TestEqual(TEXT("That is day 3"), Tank.Care.Day, 3);
	TestEqual(TEXT("Empty"), Tank.Care.SampledSeconds, 0.0, 0.0);

	// A stale tally (another day's, say from a broken state) is closed with what it holds.
	Closed.Reset();
	Tank.Care = MakeTally(1.0, 1.0, 0, 1000.0, 1);
	Tank.SimTimeSeconds = 3.0 * Day;
	Tally(Tank, StepSeconds, Closed);
	if (TestEqual(TEXT("A stale tally is closed"), Closed.Num(), 1))
	{
		TestEqual(TEXT("As its own day"), Closed[0].Day, 1);
		TestEqual(TEXT("With what it held"), Closed[0].SampledSeconds, 1000.0, 1e-9);
	}
	TestEqual(TEXT("The step is tallied in its own day"), Tank.Care.Day, AquariaUnits::DayNumber(Tank.SimTimeSeconds - StepSeconds));
	TestEqual(TEXT("One step sampled"), Tank.Care.SampledSeconds, StepSeconds, 1e-9);

	// An empty stale tally closes nothing.
	Closed.Reset();
	Tank.Care = FAquariaCareTally();
	Tank.Care.Day = 1;
	Tally(Tank, StepSeconds, Closed);
	TestEqual(TEXT("An empty stale tally is not paid"), Closed.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyPayDayTest, "Aquaria.Sim.Economy.PayDay", AquariaSimTest::Flags)

bool FAquariaEconomyPayDayTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	FAquariaEconomyState Economy;
	TestEqual(TEXT("A new game starts with 500 coins"), Economy.Funds, 500.0, 0.0);
	TestEqual(TEXT("And reputation 20"), Economy.Reputation, 20.0, 0.0);

	const FAquariaCareDay Perfect = MakeDay(1, 1.0, 90.0);
	AquariaEconomy::PayDay(Economy, Perfect, FirstMidnight);
	TestEqual(TEXT("The income is paid"), Economy.Funds, 590.0, 1e-9);
	TestEqual(TEXT("Reputation closes 15% of the gap to the care"), Economy.Reputation, 20.0 + 80.0 * 0.15, 1e-9);
	if (TestEqual(TEXT("The day is in the history"), Economy.History.Num(), 1))
	{
		TestEqual(TEXT("As paid"), Economy.History[0].Income, 90.0, 0.0);
	}
	if (TestEqual(TEXT("And in the transactions"), Economy.Transactions.Num(), 1))
	{
		const FAquariaTransaction& Paid = Economy.Transactions[0];
		TestEqual(TEXT("As income"), Paid.Kind, EAquariaTransactionKind::Income);
		TestEqual(TEXT("Of the income"), Paid.Amount, 90.0, 0.0);
		TestEqual(TEXT("For the tank"), Paid.TankId, Perfect.TankId);
		TestEqual(TEXT("Labelled by its day"), Paid.Label, FString(TEXT("Day 1's care")));
		TestEqual(TEXT("When it was paid"), Paid.SimSeconds, FirstMidnight, 0.0);
		TestEqual(TEXT("Paid on day 2 (at midnight)"), Paid.Day, 2);
	}

	// A partial day moves the reputation by its share; poor care pulls it down.
	FAquariaEconomyState Partial;
	AquariaEconomy::PayDay(Partial, MakeDay(1, 0.0, 0.0, 0.5 * Day), FirstMidnight);
	TestEqual(TEXT("Half a day of no care: half the pull"), Partial.Reputation, 20.0 - 20.0 * 0.15 * 0.5, 1e-9);
	TestEqual(TEXT("Nothing paid"), Partial.Funds, 500.0, 0.0);

	// Broken values pay nothing and keep the reputation sound.
	FAquariaEconomyState Broken;
	FAquariaCareDay Bad = MakeDay(1, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN());
	AquariaEconomy::PayDay(Broken, Bad, FirstMidnight);
	TestEqual(TEXT("A broken income pays nothing"), Broken.Funds, 500.0, 0.0);
	TestTrue(TEXT("The reputation stays a number"), FMath::IsFinite(Broken.Reputation) && Broken.Reputation >= 0.0 && Broken.Reputation <= 100.0);

	// The wallet holds at most MaxFunds.
	FAquariaEconomyState Rich;
	Rich.Funds = AquariaEconomy::MaxFunds - 10.0;
	AquariaEconomy::PayDay(Rich, MakeDay(1, 1.0, 90.0), FirstMidnight);
	TestEqual(TEXT("Funds stop at MaxFunds"), Rich.Funds, AquariaEconomy::MaxFunds, 0.0);

	// The records keep the latest.
	FAquariaEconomyState Long;
	for (int32 DayNumber = 1; DayNumber <= 40; ++DayNumber)
	{
		AquariaEconomy::PayDay(Long, MakeDay(DayNumber, 1.0, 1.0), FirstMidnight + (DayNumber - 1) * Day);
	}
	if (TestEqual(TEXT("History keeps 14 days"), Long.History.Num(), AquariaEconomy::HistoryDays))
	{
		TestEqual(TEXT("The oldest kept is day 27"), Long.History[0].Day, 27);
		TestEqual(TEXT("The newest last"), Long.History.Last().Day, 40);
	}
	if (TestEqual(TEXT("Transactions keep 30"), Long.Transactions.Num(), AquariaEconomy::MaxTransactions))
	{
		TestEqual(TEXT("The newest last"), Long.Transactions.Last().Label, FString(TEXT("Day 40's care")));
	}
	TestEqual(TEXT("Every day was paid"), Long.Funds, 540.0, 1e-9);

	// A tank's day moves the reputation by its weight (the host gives each of N tanks 1/N).
	FAquariaEconomyState Shared;
	AquariaEconomy::PayDay(Shared, MakeDay(1, 1.0, 0.0), FirstMidnight, 0.5);
	TestEqual(TEXT("Half the weight: half the move"), Shared.Reputation, 20.0 + 80.0 * 0.15 * 0.5, 1e-9);
	FAquariaEconomyState Unweighted;
	AquariaEconomy::PayDay(Unweighted, MakeDay(1, 1.0, 0.0), FirstMidnight, std::numeric_limits<double>::quiet_NaN());
	TestEqual(TEXT("A broken weight counts as 1"), Unweighted.Reputation, 32.0, 1e-9);

	// Days closed in the same step are paid together: the reputation moves from where it stood, so
	// the tanks' order does not matter, and the records are in tank id order.
	FAquariaCareDay Neglected = MakeDay(2, 0.0, 0.0);
	Neglected.TankId = FGuid(2, 0, 0, 0);
	FAquariaCareDay Kept = MakeDay(2, 1.0, 75.0);
	Kept.TankId = FGuid(1, 0, 0, 0);
	FAquariaEconomyState Forward;
	Forward.Reputation = 50.0;
	AquariaEconomy::PayDays(Forward, { { Neglected, Day }, { Kept, Day } }, 0.5);
	FAquariaEconomyState Backward;
	Backward.Reputation = 50.0;
	AquariaEconomy::PayDays(Backward, { { Kept, Day }, { Neglected, Day } }, 0.5);
	TestEqual(TEXT("A day at 0% and one at 100%, half a day's move each: the reputation holds at 50"), Forward.Reputation, 50.0, 1e-12);
	TestEqual(TEXT("...in either order"), Backward.Reputation, Forward.Reputation, 0.0);
	TestEqual(TEXT("Both are paid"), Forward.Funds, 575.0, 0.0);
	TestTrue(TEXT("The records are in tank id order, whatever order the days came in"), Forward.History.Num() == 2 && Backward.History.Num() == 2
		&& Forward.History[0].TankId == Kept.TankId && Backward.History[0].TankId == Kept.TankId
		&& Forward.Transactions[0].TankId == Kept.TankId && Backward.Transactions[1].TankId == Neglected.TankId);
	TestTrue(TEXT("Steady perfect care raises the reputation toward 100"), Long.Reputation > 99.0 && Long.Reputation <= 100.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyValidationTest, "Aquaria.Sim.Economy.Validation", AquariaSimTest::Flags)

bool FAquariaEconomyValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	TArray<FString> Errors;
	TestTrue(TEXT("A new economy is valid"), AquariaEconomy::Validate(FAquariaEconomyState(), Errors));
	TestEqual(TEXT("With no errors"), Errors.Num(), 0);

	auto Refuses = [this](const TCHAR* What, TFunctionRef<void(FAquariaEconomyState&)> Break)
	{
		FAquariaEconomyState Economy;
		AquariaEconomy::PayDay(Economy, MakeDay(1, 0.8, 30.0), FirstMidnight);
		Break(Economy);
		TArray<FString> Found;
		TestFalse(What, AquariaEconomy::Validate(Economy, Found));
		TestTrue(*FString::Printf(TEXT("%s: says why"), What), Found.Num() > 0);
	};
	Refuses(TEXT("Negative funds"), [](FAquariaEconomyState& E) { E.Funds = -1.0; });
	Refuses(TEXT("Funds over the bound"), [](FAquariaEconomyState& E) { E.Funds = AquariaEconomy::MaxFunds * 2.0; });
	Refuses(TEXT("Broken funds"), [NaN](FAquariaEconomyState& E) { E.Funds = NaN; });
	Refuses(TEXT("Reputation over 100"), [](FAquariaEconomyState& E) { E.Reputation = 101.0; });
	Refuses(TEXT("Negative reputation"), [](FAquariaEconomyState& E) { E.Reputation = -0.5; });
	Refuses(TEXT("Too much history"), [](FAquariaEconomyState& E) { E.History.SetNum(AquariaEconomy::HistoryDays + 1); });
	Refuses(TEXT("Too many transactions"), [](FAquariaEconomyState& E) { E.Transactions.SetNum(AquariaEconomy::MaxTransactions + 1); });
	Refuses(TEXT("A day's care over 1"), [](FAquariaEconomyState& E) { E.History[0].Care = 2.0; });
	Refuses(TEXT("A day before day 1"), [](FAquariaEconomyState& E) { E.History[0].Day = 0; });
	Refuses(TEXT("A day of negative income"), [](FAquariaEconomyState& E) { E.History[0].Income = -3.0; });
	Refuses(TEXT("A transaction before day 1"), [](FAquariaEconomyState& E) { E.Transactions[0].Day = 0; });
	Refuses(TEXT("A transaction of a broken amount"), [NaN](FAquariaEconomyState& E) { E.Transactions[0].Amount = NaN; });

	// A tally is checked against its tank's game time: here noon on day 3.
	const double Noon3 = AquariaUnits::DayEndSeconds(2) + 12.0 * Hour;
	auto Valid = [&Errors](const FAquariaCareTally& Tally, double SimTime) { return AquariaEconomy::ValidateTally(Tally, SimTime, TEXT("Tank"), Errors); };
	Errors.Reset();
	TestTrue(TEXT("A new game's tally is valid"), Valid(FAquariaCareTally(), 0.0));
	TestTrue(TEXT("Today's tally up to now is valid"), Valid(MakeTally(1.0, 1.0, 2, 12.0 * Hour, 3), Noon3));
	TestTrue(TEXT("A stale whole day's tally is valid (it is closed at the next step)"), Valid(MakeTally(1.0, 1.0, 2, Day, 2), Noon3));
	TestTrue(TEXT("A stale first day of 15 h is valid"), Valid(MakeTally(1.0, 1.0, 0, FirstMidnight, 1), Noon3));
	TestEqual(TEXT("With no errors"), Errors.Num(), 0);
	TestFalse(TEXT("Day 0"), Valid(MakeTally(1.0, 1.0, 0, 0.0, 0), Noon3));
	TestFalse(TEXT("A day after the tank's"), Valid(MakeTally(1.0, 1.0, 0, 0.0, 9), Noon3));
	TestFalse(TEXT("More of today than has passed"), Valid(MakeTally(1.0, 1.0, 0, 13.0 * Hour, 3), Noon3));
	TestFalse(TEXT("A whole day at 10:00 on day 1"), Valid(MakeTally(1.0, 1.0, 0, Day, 1), Hour));
	TestFalse(TEXT("More than 15 h on day 1"), Valid(MakeTally(1.0, 1.0, 0, Day, 1), Noon3));
	TestFalse(TEXT("More than a day sampled"), Valid(MakeTally(1.0, 1.0, 0, Day + 1.0, 2), Noon3));
	TestFalse(TEXT("Scores over 1 a second"), Valid(MakeTally(1.5, 1.0, 0, 100.0, 3), Noon3));
	{
		FAquariaCareTally Overstocked = MakeTally(1.0, 1.0, 0, 2.0 * Hour, 3);
		Overstocked.StockedSeconds = 3.0 * Hour;
		TestFalse(TEXT("More stocked time than sampled (M23)"), Valid(Overstocked, Noon3));
		FAquariaCareTally Unstocked = MakeTally(1.0, 1.0, 0, 2.0 * Hour, 3);
		Unstocked.StockedSeconds = Hour;
		TestFalse(TEXT("Scores summed over more than the stocked time"), Valid(Unstocked, Noon3));
		FAquariaCareTally Empty = MakeTally(0.0, 0.0, 0, 2.0 * Hour, 3);
		Empty.StockedSeconds = 0.0;
		Errors.Reset();
		TestTrue(TEXT("A day so far without fish is valid"), Valid(Empty, Noon3) && Errors.IsEmpty());
	}
	Refuses(TEXT("A day with more stocked time than it had"), [](FAquariaEconomyState& E) { E.History[0].StockedSeconds = E.History[0].SampledSeconds + 1.0; });
	TestFalse(TEXT("Negative deaths"), Valid(MakeTally(1.0, 1.0, -1, Day, 2), Noon3));
	TestFalse(TEXT("Deaths past the bound"), Valid(MakeTally(1.0, 1.0, AquariaEconomy::MaxDeathsPerDay + 1, Day, 2), Noon3));
	TestFalse(TEXT("Broken seconds"), Valid(MakeTally(1.0, 1.0, 0, NaN, 2), Noon3));

	// The tank's validation checks its tally against its own time.
	FAquariaTankState Tank = MakeTank();
	Errors.Reset();
	TestTrue(TEXT("A new tank is valid"), AquariaStateValidation::ValidateTank(Tank, Errors));
	Tank.Care.Deaths = -2;
	TestFalse(TEXT("A tank with a broken tally is refused"), AquariaStateValidation::ValidateTank(Tank, Errors));
	Tank.Care = MakeTally(1.0, 1.0, 0, 2.0 * Hour, 1);
	Tank.SimTimeSeconds = Hour;
	TestFalse(TEXT("A tank whose tally sampled more than its time is refused"), AquariaStateValidation::ValidateTank(Tank, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyHostTest, "Aquaria.Sim.Economy.HostPaysEachDay", AquariaSimTest::Flags)

bool FAquariaEconomyHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	FAquariaSimulation Simulation;
	FAquariaTankState Kept = MakeTankWithFilter();
	SetMaturity(Kept, 1.0, 1.0);
	AddFishSchool(Kept, 4, 1.0, 0.5);
	const FGuid KeptId = Kept.TankId;
	FAquariaTankState Empty = MakeTank();
	const FGuid EmptyId = Empty.TankId;
	TestTrue(TEXT("Kept tank added"), Simulation.AddTank(MoveTemp(Kept)));
	TestTrue(TEXT("Empty tank added"), Simulation.AddTank(MoveTemp(Empty)));

	const int32 StepsToMidnight = FMath::RoundToInt32(FirstMidnight / Simulation.Clock.StepSeconds);
	Simulation.RunSteps(StepsToMidnight - 1);
	TestEqual(TEXT("Nothing paid before midnight"), Simulation.Economy.Funds, AquariaEconomy::StartingFunds, 0.0);
	TestEqual(TEXT("No days yet"), Simulation.Economy.History.Num(), 0);

	Simulation.RunSteps(1);
	if (!TestEqual(TEXT("Each tank's day closed at midnight"), Simulation.Economy.History.Num(), 2))
	{
		return false;
	}
	const FAquariaCareDay* KeptDay = Simulation.Economy.History.FindByPredicate([&KeptId](const FAquariaCareDay& D) { return D.TankId == KeptId; });
	const FAquariaCareDay* EmptyDay = Simulation.Economy.History.FindByPredicate([&EmptyId](const FAquariaCareDay& D) { return D.TankId == EmptyId; });
	if (!TestNotNull(TEXT("The kept tank's day"), KeptDay) || !TestNotNull(TEXT("The empty tank's day"), EmptyDay))
	{
		return false;
	}
	TestTrue(TEXT("The kept tank earned"), KeptDay->Income > 0.0);
	TestEqual(TEXT("The empty tank (no fish) earned nothing"), EmptyDay->Income, 0.0, 0.0);
	TestEqual(TEXT("The funds hold the income"), Simulation.Economy.Funds, AquariaEconomy::StartingFunds + KeptDay->Income, 1e-9);
	TestEqual(TEXT("Both days are recorded as transactions"), Simulation.Economy.Transactions.Num(), 2);
	// Both days are paid together, each at the reputation before either. The empty tank held no fish
	// all day, so it was not scored and takes no share of the move (M23): the kept tank's day moves
	// the reputation by a whole day's move (of the 15 h it had) from where it stood.
	TestTrue(TEXT("The kept tank's day had fish throughout"), KeptDay->StockedSeconds == KeptDay->SampledSeconds && KeptDay->StockedSeconds > 0.0);
	TestTrue(TEXT("The empty tank's day had none, and was not scored"), EmptyDay->StockedSeconds == 0.0 && EmptyDay->Care == 0.0 && EmptyDay->WaterScore == 0.0);
	const double ExpectedReputation = AquariaEconomy::StartingReputation + (KeptDay->Care * 100.0 - AquariaEconomy::StartingReputation) * 0.15 * 0.625;
	TestEqual(TEXT("The reputation follows the stocked tank's care alone"), Simulation.Economy.Reputation, ExpectedReputation, 1e-9);
	TestTrue(TEXT("Both days were paid at the starting reputation, whichever tank came first"),
		KeptDay->ReputationFactor == 0.7 && EmptyDay->ReputationFactor == 0.7);
	TestEqual(TEXT("The kept tank's pay is its care at that reputation"), KeptDay->Income, FMath::RoundHalfFromZero(60.0 * KeptDay->Care * 0.625 * 0.7), 0.0);
	TestEqual(TEXT("Income is in whole coins"), KeptDay->Income, FMath::RoundToDouble(KeptDay->Income), 0.0);
	const FAquariaStepReport* Report = Simulation.FindLastReport(KeptId);
	if (TestNotNull(TEXT("The kept tank has a report"), Report))
	{
		if (TestEqual(TEXT("The report lists the closed day"), Report->CareDays.Num(), 1))
		{
			TestEqual(TEXT("Day 1"), Report->CareDays[0].Day, 1);
			TestEqual(TEXT("As paid"), Report->CareDays[0].Income, KeptDay->Income, 0.0);
		}
	}
	const FAquariaTankState* Tank = Simulation.FindTank(KeptId);
	if (TestNotNull(TEXT("The kept tank"), Tank))
	{
		TestEqual(TEXT("Its tally is on day 2"), Tank->Care.Day, 2);
	}

	// The next call's report lists no day.
	Simulation.RunSteps(1);
	Report = Simulation.FindLastReport(KeptId);
	if (TestNotNull(TEXT("A report"), Report))
	{
		TestEqual(TEXT("No day closed in the next step"), Report->CareDays.Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomySpendTest, "Aquaria.Sim.Economy.Spend", AquariaSimTest::Flags)

bool FAquariaEconomySpendTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	const FGuid TankId = FGuid::NewGuid();
	FAquariaCharge Heater;
	Heater.Coins = 40.0;
	Heater.Kind = EAquariaTransactionKind::Purchase;
	Heater.Label = TEXT("Compact heater, 200 W");
	Heater.TankId = TankId;

	// Valid charges: whole coins within bounds, of a spending kind.
	TestTrue(TEXT("A purchase of whole coins is valid"), AquariaEconomy::IsValidCharge(Heater));
	FAquariaCharge Bad = Heater;
	Bad.Coins = 2.5;
	TestFalse(TEXT("Fractions of a coin are not"), AquariaEconomy::IsValidCharge(Bad));
	Bad.Coins = -5.0;
	TestFalse(TEXT("Nor are negative prices"), AquariaEconomy::IsValidCharge(Bad));
	Bad.Coins = AquariaEconomy::MaxPriceCoins + 1.0;
	TestFalse(TEXT("Nor prices above the bound"), AquariaEconomy::IsValidCharge(Bad));
	Bad.Coins = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("Nor NaN"), AquariaEconomy::IsValidCharge(Bad));
	Bad = Heater;
	Bad.Kind = EAquariaTransactionKind::Income;
	TestFalse(TEXT("Income is not something to pay"), AquariaEconomy::IsValidCharge(Bad));
	Bad.Kind = EAquariaTransactionKind::Reward;
	TestFalse(TEXT("Nor a reward"), AquariaEconomy::IsValidCharge(Bad));

	FAquariaEconomyState Economy;
	Economy.Funds = 100.0;
	TestTrue(TEXT("100 coins cover 40"), AquariaEconomy::CanAfford(Economy, 40.0));
	TestTrue(TEXT("...and exactly 100"), AquariaEconomy::CanAfford(Economy, 100.0));
	TestFalse(TEXT("...but not 101"), AquariaEconomy::CanAfford(Economy, 101.0));
	TestTrue(TEXT("Free is always affordable"), AquariaEconomy::CanAfford(Economy, 0.0));

	// Spending takes the coins and records them as a negative amount on the tank's game day.
	const double SimSeconds = FirstMidnight + 3600.0; // day 2, 01:00
	TestTrue(TEXT("The heater is paid"), AquariaEconomy::Spend(Economy, Heater, SimSeconds));
	TestEqual(TEXT("40 coins are taken"), Economy.Funds, 60.0, 0.0);
	if (TestEqual(TEXT("One transaction is recorded"), Economy.Transactions.Num(), 1))
	{
		const FAquariaTransaction& Record = Economy.Transactions[0];
		TestEqual(TEXT("...of -40"), Record.Amount, -40.0, 0.0);
		TestTrue(TEXT("...as a purchase"), Record.Kind == EAquariaTransactionKind::Purchase);
		TestEqual(TEXT("...on day 2"), Record.Day, 2);
		TestEqual(TEXT("...at the tank's time"), Record.SimSeconds, SimSeconds, 0.0);
		TestEqual(TEXT("...named"), Record.Label, Heater.Label);
		TestEqual(TEXT("...for the tank"), Record.TankId, TankId);
	}

	// What the funds do not cover, an invalid charge or a broken wallet: nothing changes.
	FAquariaCharge Canister = Heater;
	Canister.Coins = 120.0;
	TestFalse(TEXT("120 coins are refused with 60"), AquariaEconomy::Spend(Economy, Canister, SimSeconds));
	Bad = Heater;
	Bad.Coins = 2.5;
	TestFalse(TEXT("An invalid charge is refused"), AquariaEconomy::Spend(Economy, Bad, SimSeconds));
	TestEqual(TEXT("...and the funds stay"), Economy.Funds, 60.0, 0.0);
	TestEqual(TEXT("...with nothing recorded"), Economy.Transactions.Num(), 1);
	FAquariaEconomyState Broken;
	Broken.Funds = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("A broken wallet affords nothing"), AquariaEconomy::Spend(Broken, Heater, SimSeconds));

	// Free things take and record nothing.
	FAquariaCharge Free = Heater;
	Free.Coins = 0.0;
	TestTrue(TEXT("A free charge succeeds"), AquariaEconomy::Spend(Economy, Free, SimSeconds));
	TestEqual(TEXT("...taking nothing"), Economy.Funds, 60.0, 0.0);
	TestEqual(TEXT("...and recording nothing"), Economy.Transactions.Num(), 1);

	// Spending all of it leaves exactly 0; the record keeps its bound.
	FAquariaCharge Rest = Heater;
	Rest.Coins = 60.0;
	Rest.Kind = EAquariaTransactionKind::Supplies;
	TestTrue(TEXT("The last 60 coins can be spent"), AquariaEconomy::Spend(Economy, Rest, SimSeconds));
	TestEqual(TEXT("...leaving 0"), Economy.Funds, 0.0, 0.0);
	FAquariaEconomyState Busy;
	Busy.Funds = 1000.0;
	FAquariaCharge Coin = Heater;
	Coin.Coins = 1.0;
	for (int32 Index = 0; Index < AquariaEconomy::MaxTransactions + 5; ++Index)
	{
		AquariaEconomy::Spend(Busy, Coin, SimSeconds);
	}
	TestEqual(TEXT("The record keeps the last MaxTransactions"), Busy.Transactions.Num(), AquariaEconomy::MaxTransactions);
	TestEqual(TEXT("...while every coin was taken"), Busy.Funds, 1000.0 - (AquariaEconomy::MaxTransactions + 5), 0.0);
	TArray<FString> Errors;
	TestTrue(TEXT("The economy after spending is valid"), AquariaEconomy::Validate(Economy, Errors) && AquariaEconomy::Validate(Busy, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyBuyTest, "Aquaria.Sim.Economy.Buy", AquariaSimTest::Flags)

bool FAquariaEconomyBuyTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	FAquariaSimulation Simulation;
	FAquariaTankState Tank = MakeTank();
	const FGuid TankId = Tank.TankId;
	TestTrue(TEXT("Tank added"), Simulation.AddTank(MoveTemp(Tank)));
	Simulation.RunSteps(10);
	Simulation.Economy.Funds = 50.0;
	FAquariaCharge Charge;
	Charge.Coins = 30.0;
	Charge.Kind = EAquariaTransactionKind::Service;
	Charge.Label = TEXT("Pump service");
	Charge.TankId = TankId;

	int32 Runs = 0;
	TestTrue(TEXT("An affordable action is done"), Simulation.Buy(Charge, [&Runs]() { ++Runs; return true; }) == EAquariaPurchaseResult::Done);
	TestEqual(TEXT("...once"), Runs, 1);
	TestEqual(TEXT("...and paid"), Simulation.Economy.Funds, 20.0, 0.0);
	if (TestEqual(TEXT("...with its record"), Simulation.Economy.Transactions.Num(), 1))
	{
		TestEqual(TEXT("...at the tank's game time"), Simulation.Economy.Transactions[0].SimSeconds, Simulation.FindTank(TankId)->SimTimeSeconds, 0.0);
	}

	TestTrue(TEXT("One the funds do not cover is refused"), Simulation.Buy(Charge, [&Runs]() { ++Runs; return true; }) == EAquariaPurchaseResult::CannotAfford);
	TestEqual(TEXT("...without running it"), Runs, 1);

	Simulation.Economy.Funds = 50.0;
	TestTrue(TEXT("An action that fails is not paid"), Simulation.Buy(Charge, [&Runs]() { ++Runs; return false; }) == EAquariaPurchaseResult::Failed);
	TestEqual(TEXT("...though it ran"), Runs, 2);
	TestEqual(TEXT("...the funds stay"), Simulation.Economy.Funds, 50.0, 0.0);

	AddExpectedMessagePlain(TEXT("is not registered."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("has an invalid charge"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaCharge Elsewhere = Charge;
	Elsewhere.TankId = FGuid::NewGuid();
	TestTrue(TEXT("A charge for no registered tank is refused"), Simulation.Buy(Elsewhere, [&Runs]() { ++Runs; return true; }) == EAquariaPurchaseResult::Failed);
	FAquariaCharge Fraction = Charge;
	Fraction.Coins = 0.5;
	TestTrue(TEXT("...as is an invalid charge"), Simulation.Buy(Fraction, [&Runs]() { ++Runs; return true; }) == EAquariaPurchaseResult::Failed);
	TestEqual(TEXT("...neither runs"), Runs, 2);

	FAquariaCharge Free = Charge;
	Free.Coins = 0.0;
	Simulation.Economy.Funds = 0.0;
	TestTrue(TEXT("A free action is done with no coins"), Simulation.Buy(Free, [&Runs]() { ++Runs; return true; }) == EAquariaPurchaseResult::Done);
	TestEqual(TEXT("...and runs"), Runs, 3);
	TestTrue(TEXT("...and records nothing"), Simulation.Economy.Transactions.Num() == 1 && Simulation.Economy.Funds == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyStockedTimeTest, "Aquaria.Sim.Economy.StockedTime", AquariaSimTest::Flags)

bool FAquariaEconomyStockedTimeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	// A new tank cycling empty (M23): its hours are sampled, not scored.
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	TArray<FAquariaCareDay> Closed;
	Tally(Tank, 6.0 * Hour, Closed); // 09:00 to 15:00
	TestEqual(TEXT("An empty tank's hours are sampled"), Tank.Care.SampledSeconds, 6.0 * Hour, 1e-9);
	TestTrue(TEXT("...but not scored"), Tank.Care.StockedSeconds == 0.0 && Tank.Care.WaterScoreSeconds == 0.0 && Tank.Care.FishScoreSeconds == 0.0 && !Tank.Care.IsStocked());
	TestFalse(TEXT("...so it takes no share of the reputation"), AquariaEconomy::SharesReputation(Tank));
	TestEqual(TEXT("...and would pay nothing"), AquariaEconomy::GetIncome(Tank.Care, 50.0), 0.0, 0.0);

	// Stocked at 15:00: the rest of the day is scored.
	AddFishSchool(Tank, 4, 1.0, 0.5);
	TestTrue(TEXT("A tank with fish shares the reputation"), AquariaEconomy::SharesReputation(Tank));
	Tally(Tank, 3.0 * Hour, Closed); // to 18:00
	TestEqual(TEXT("The hours with fish are scored"), Tank.Care.StockedSeconds, 3.0 * Hour, 1e-9);
	TestEqual(TEXT("...and the water's score is theirs alone (Good water, the filter mature)"), Tank.Care.GetWaterScore(), 1.0, 1e-9);
	Tally(Tank, 6.0 * Hour, Closed); // to midnight, which closes day 1
	if (TestEqual(TEXT("The day closes at midnight"), Closed.Num(), 1))
	{
		const FAquariaCareDay& Closed1 = Closed[0];
		TestEqual(TEXT("...sampled from 09:00"), Closed1.SampledSeconds, FirstMidnight, 1e-6);
		TestEqual(TEXT("...stocked from 15:00"), Closed1.StockedSeconds, 9.0 * Hour, 1e-6);
		TestTrue(TEXT("...scored as kept"), Closed1.Care > 0.0);
		TestEqual(TEXT("...paid for the stocked share of the day"), Closed1.Income,
			FMath::RoundHalfFromZero(60.0 * Closed1.Care * (9.0 / 24.0) * AquariaEconomy::GetReputationFactor(AquariaEconomy::StartingReputation)), 0.0);
		TestEqual(TEXT("...and moving the reputation by that share"), AquariaEconomy::GetReputationChange(20.0, Closed1), (Closed1.Care * 100.0 - 20.0) * 0.15 * (9.0 / 24.0), 1e-9);
	}
	FAquariaCareDay Unstocked = MakeDay(2, 0.0, 0.0);
	Unstocked.StockedSeconds = 0.0;
	TestEqual(TEXT("A day without fish leaves the reputation alone"), AquariaEconomy::GetReputationChange(60.0, Unstocked), 0.0, 0.0);

	// The fish gone during a day: the tank shares the reputation until that day closes, and not after.
	Closed.Reset();
	Tally(Tank, Hour, Closed);
	Tank.Fish.Reset();
	TestTrue(TEXT("A tank emptied during a day it held fish still shares that day"), AquariaEconomy::SharesReputation(Tank));
	Tally(Tank, 2.0 * Hour, Closed);
	TestEqual(TEXT("...its empty hours unscored"), Tank.Care.StockedSeconds, Hour, 1e-9);
	Tally(Tank, Day, Closed);
	TestTrue(TEXT("Once that day closes, it shares no more"), Closed.Num() == 1 && !AquariaEconomy::SharesReputation(Tank));

	// The fish all dead during a day (now 03:00 on day 3): that day is scored to its end, at 0, and the next is not.
	Closed.Reset();
	AddFishSchool(Tank, 4, 1.0, 0.5);
	Tally(Tank, Hour, Closed); // to 04:00, kept
	Tank.Fish.Reset();
	Tally(Tank, Hour, Closed, 4); // all four die by 05:00
	TestEqual(TEXT("The step the fish die in is scored"), Tank.Care.StockedSeconds, 2.0 * Hour, 1e-9);
	Tally(Tank, Hour, Closed);
	TestTrue(TEXT("...and so is the empty tank's time after it that day"), FMath::IsNearlyEqual(Tank.Care.StockedSeconds, 3.0 * Hour, 1e-9) && AquariaEconomy::SharesReputation(Tank));
	Tally(Tank, 18.0 * Hour, Closed); // to midnight
	if (TestEqual(TEXT("The day closes"), Closed.Num(), 1))
	{
		TestEqual(TEXT("...scored from 03:00, when the fish went in, to midnight"), Closed[0].StockedSeconds, 21.0 * Hour, 1e-6);
		TestEqual(TEXT("...at no care: losing every fish is not cheaper than keeping them badly"), Closed[0].Care, 0.0, 0.0);
		TestEqual(TEXT("...so the reputation falls by most of a day's move"), AquariaEconomy::GetReputationChange(60.0, Closed[0]), -60.0 * 0.15 * (21.0 / 24.0), 1e-9);
	}
	Tally(Tank, Hour, Closed);
	TestTrue(TEXT("The next day, still empty, is not scored"), !Tank.Care.IsStocked() && !AquariaEconomy::SharesReputation(Tank));

	// The days closing together share one day's move by their stocked time.
	auto ClosedDay = [](double StockedHours)
	{
		AquariaEconomy::FClosedDay Closing;
		Closing.Day.StockedSeconds = StockedHours * Hour;
		return Closing;
	};
	TestEqual(TEXT("One tank moves the reputation by its own share"), AquariaEconomy::GetReputationWeight({ ClosedDay(15.0) }, 0), 1.0, 1e-12);
	TestEqual(TEXT("Two kept all day share it equally"), AquariaEconomy::GetReputationWeight({ ClosedDay(24.0), ClosedDay(24.0) }, 0), 0.5, 1e-12);
	TestEqual(TEXT("...as do two with the same first day"), AquariaEconomy::GetReputationWeight({ ClosedDay(15.0), ClosedDay(15.0) }, 0), 0.5, 1e-12);
	TestEqual(TEXT("A tank stocked for two minutes barely counts"), AquariaEconomy::GetReputationWeight({ ClosedDay(24.0), ClosedDay(2.0 / 60.0) }, 0), 24.0 / (24.0 + 2.0 / 60.0), 1e-12);
	TestEqual(TEXT("...one kept half the day counts by half"), AquariaEconomy::GetReputationWeight({ ClosedDay(24.0), ClosedDay(12.0) }, 0), 24.0 / 36.0, 1e-12);
	TestEqual(TEXT("An empty tank's day counts for nothing"), AquariaEconomy::GetReputationWeight({ ClosedDay(24.0), ClosedDay(0.0) }, 0), 1.0, 1e-12);
	TestEqual(TEXT("A stocked tank whose day closes in another step counts as a whole day"), AquariaEconomy::GetReputationWeight({ ClosedDay(24.0) }, 1), 0.5, 1e-12);
	TestEqual(TEXT("No stocked day: nothing to share"), AquariaEconomy::GetReputationWeight({ ClosedDay(0.0) }, 0), 1.0, 0.0);

	// The host: a stocked tank and an empty one; then both stocked.
	FAquariaSimulation Simulation;
	FAquariaTankState Kept = MakeTankWithFilter();
	SetMaturity(Kept, 1.0, 1.0);
	AddFishSchool(Kept, 4, 1.0, 0.5);
	FAquariaTankState Second = Kept;
	Second.TankId = FGuid::NewGuid();
	for (FAquariaFishState& Fish : Second.Fish)
	{
		Fish.FishId = FGuid::NewGuid();
	}
	for (FAquariaFilterState& Filter : Second.Filters)
	{
		Filter.FilterId = FGuid::NewGuid();
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Slot.SlotId = FGuid::NewGuid();
		}
	}
	for (FAquariaLightState& Light : Second.Lights)
	{
		Light.LightId = FGuid::NewGuid();
	}
	Simulation.AddTank(MoveTemp(Kept));
	Simulation.AddTank(MoveTemp(Second));
	const int32 StepsToMidnight = FMath::RoundToInt32(FirstMidnight / Simulation.Clock.StepSeconds);
	Simulation.RunSteps(StepsToMidnight);
	if (TestEqual(TEXT("Two stocked tanks close a day each"), Simulation.Economy.History.Num(), 2))
	{
		double Expected = AquariaEconomy::StartingReputation;
		for (const FAquariaCareDay& Paid : Simulation.Economy.History)
		{
			Expected += (Paid.Care * 100.0 - AquariaEconomy::StartingReputation) * 0.15 * 0.625 * 0.5;
		}
		TestEqual(TEXT("...each moving the reputation by half a day's move"), Simulation.Economy.Reputation, Expected, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyBuyTankTest, "Aquaria.Sim.Economy.BuyTank", AquariaSimTest::Flags)

bool FAquariaEconomyBuyTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEconomyTest;
	AddExpectedMessagePlain(TEXT("StartAt:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("BuyTank: the charge is for tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is already registered."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is not a valid state; nothing was bought."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("BuyTank:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);

	// The room's tank has run into its second day: 26 h from 09:00 is 11:00 on day 2.
	FAquariaSimulation Simulation;
	FAquariaTankState Room = MakeTankWithFilter();
	const FGuid RoomId = Room.TankId;
	TestTrue(TEXT("The room's tank is added"), Simulation.AddTank(MoveTemp(Room)));
	Simulation.RunSteps(FMath::RoundToInt32(26.0 * Hour / StepSeconds));
	const double Now = Simulation.FindTank(RoomId)->SimTimeSeconds;
	TestEqual(TEXT("The room's tank is at 26 h"), Now, 26.0 * Hour, 1e-6);

	// A tank built from scratch starts at the room's time, with everything it holds.
	FAquariaTankState New = MakeTankWithFilter();
	TestFalse(TEXT("A negative time is refused"), FAquariaTankSimulator::StartAt(New, -1.0));
	TestFalse(TEXT("...as is one that is not finite"), FAquariaTankSimulator::StartAt(New, std::numeric_limits<double>::quiet_NaN()));
	TestEqual(TEXT("...changing nothing"), New.SimTimeSeconds, 0.0, 0.0);
	TestTrue(TEXT("StartAt moves the tank to the room's time"), FAquariaTankSimulator::StartAt(New, Now));
	TestEqual(TEXT("...its clock"), New.SimTimeSeconds, Now, 0.0);
	TestTrue(TEXT("...its media, installed then"), !New.Filters.IsEmpty() && !New.Filters[0].MediaSlots.IsEmpty()
		&& New.Filters[0].MediaSlots.ContainsByPredicate([Now](const FAquariaMediaSlotState& Slot) { return Slot.InstalledAtSimSeconds == Now; }));
	TestTrue(TEXT("...its light, installed then"), New.Lights.Num() == 1 && New.Lights[0].InstalledAtSimSeconds == Now);
	TestEqual(TEXT("...and its care tally opened on day 2"), New.Care.Day, 2);
	TestTrue(TEXT("...with nothing tallied"), New.Care.SampledSeconds == 0.0 && New.Care.StockedSeconds == 0.0);
	TArray<FString> Errors;
	TestTrue(TEXT("...a valid state"), AquariaStateValidation::ValidateTank(New, Errors));
	const FGuid NewId = New.TankId;

	FAquariaCharge Charge;
	Charge.Coins = 150.0;
	Charge.Kind = EAquariaTransactionKind::Purchase;
	Charge.Label = TEXT("Cube 60");
	Charge.TankId = NewId;
	Simulation.Economy.Funds = 100.0;
	// The room tank's first midnight (15 h) paid its day, which is recorded too.
	const int32 Recorded = Simulation.Economy.Transactions.Num();
	TestTrue(TEXT("A tank the funds do not cover is refused"), Simulation.BuyTank(Charge, CopyTemp(New)) == EAquariaPurchaseResult::CannotAfford);
	TestFalse(TEXT("...and not registered"), Simulation.ContainsTank(NewId));
	FAquariaCharge Mismatched = Charge;
	Mismatched.TankId = FGuid::NewGuid();
	Simulation.Economy.Funds = 200.0;
	TestTrue(TEXT("A charge for another tank is refused"), Simulation.BuyTank(Mismatched, CopyTemp(New)) == EAquariaPurchaseResult::Failed);
	FAquariaCharge ForRoom = Charge;
	ForRoom.TankId = RoomId;
	FAquariaTankState Again = *Simulation.FindTank(RoomId);
	TestTrue(TEXT("A tank already registered cannot be bought again"), Simulation.BuyTank(ForRoom, MoveTemp(Again)) == EAquariaPurchaseResult::Failed);
	FAquariaTankState Broken = New;
	Broken.Water.VolumeL = -1.0;
	TestTrue(TEXT("An invalid state is refused"), Simulation.BuyTank(Charge, MoveTemp(Broken)) == EAquariaPurchaseResult::Failed);
	TestTrue(TEXT("...all without paying"), Simulation.Economy.Funds == 200.0 && Simulation.Economy.Transactions.Num() == Recorded && Simulation.GetTankCount() == 1);

	TestTrue(TEXT("An affordable tank is bought"), Simulation.BuyTank(Charge, MoveTemp(New)) == EAquariaPurchaseResult::Done);
	TestTrue(TEXT("...registered"), Simulation.ContainsTank(NewId) && Simulation.GetTankCount() == 2);
	TestEqual(TEXT("...and paid"), Simulation.Economy.Funds, 50.0, 0.0);
	if (TestEqual(TEXT("...with its record"), Simulation.Economy.Transactions.Num(), Recorded + 1))
	{
		const FAquariaTransaction& Paid = Simulation.Economy.Transactions.Last();
		TestTrue(TEXT("...for the new tank, at the room's time, on day 2"), Paid.TankId == NewId && Paid.SimSeconds == Now && Paid.Day == 2 && Paid.Label == TEXT("Cube 60"));
	}

	// Both run in step; the new tank's first day holds only the hours since it was bought, unstocked.
	Simulation.RunSteps(FMath::RoundToInt32(13.0 * Hour / StepSeconds) + 1);
	const FAquariaTankState* RoomAfter = Simulation.FindTank(RoomId);
	const FAquariaTankState* NewAfter = Simulation.FindTank(NewId);
	if (TestTrue(TEXT("Both tanks run"), RoomAfter && NewAfter))
	{
		TestEqual(TEXT("...in step"), NewAfter->SimTimeSeconds, RoomAfter->SimTimeSeconds, 1e-6);
		const FAquariaCareDay* First = Simulation.Economy.History.FindByPredicate([NewId](const FAquariaCareDay& Closed) { return Closed.TankId == NewId; });
		if (TestNotNull(TEXT("The new tank's first day closed at midnight"), First))
		{
			TestEqual(TEXT("...day 2"), First->Day, 2);
			TestEqual(TEXT("...holding the 13 h from its purchase to midnight"), First->SampledSeconds, 13.0 * Hour, 1e-6);
			TestEqual(TEXT("...none of them stocked, so it earned nothing"), First->StockedSeconds, 0.0, 0.0);
			TestEqual(TEXT("...and was paid nothing"), First->Income, 0.0, 0.0);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
