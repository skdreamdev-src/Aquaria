// Algae (M8): what makes the film on the glass and the floating algae grow (light, nitrogen,
// competition from plants), their limits and die-off, nitrogen balance, scrubbing the glass,
// water changes, filters and clarity.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include <limits>

namespace AquariaAlgaeTest
{
	using namespace AquariaSimTest;

	/** A bare tank (no filter, no fish) whose water holds NitrateMgNPerL, at game time SimSeconds. */
	FAquariaTankState MakeBareTank(double NitrateMgNPerL, double SimSeconds)
	{
		FAquariaTankState Tank = MakeTank();
		Tank.Water.NitrateMgN = NitrateMgNPerL * Tank.Water.VolumeL;
		Tank.SimTimeSeconds = SimSeconds;
		return Tank;
	}

	/** The tank with its lights taken out, so only die-off acts. */
	FAquariaTankState Darkened(FAquariaTankState Tank)
	{
		Tank.Lights.Reset();
		return Tank;
	}

	/** Tests that the tank is valid, reporting the first problem. */
	bool ExpectTankValid(FAutomationTestBase& Test, const TCHAR* What, const FAquariaTankState& Tank)
	{
		FString Problem;
		const bool bValid = IsTankValid(Tank, Problem);
		Test.TestTrue(FString::Printf(TEXT("%s (%s)"), What, Problem.IsEmpty() ? TEXT("valid") : *Problem), bValid);
		return bValid;
	}

	/** Change in system nitrogen minus the ledger's net change since the given starting values. */
	double Imbalance(const FAquariaTankState& Tank, double SystemStart, double NetStart)
	{
		return (Tank.GetSystemNitrogenMgN() - SystemStart) - (Tank.Ledger.GetNetAddedMgN() - NetStart);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeGrowthTest, "Aquaria.Sim.Algae.LightAndNitrogen", AquariaSimTest::Flags)

bool FAquariaAlgaeGrowthTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;

	// In the dark nothing grows, however rich the water.
	{
		FAquariaTankState Tank = MakeBareTank(10.0, LightsOffTime());
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Hour);
		TestEqual(TEXT("No algae grow while the light is off"), Report.AlgaeGrowthMg, 0.0);
		TestEqual(TEXT("...so the glass stays clean"), Tank.AlgaeFilmMg, 0.0);
	}

	// In the light they grow from the spores always present, on the water's nitrogen.
	{
		FAquariaTankState Tank = MakeBareTank(5.0, LightsOnTime());
		const double SystemStart = Tank.GetSystemNitrogenMgN();
		const double NitrateStart = Tank.Water.NitrateMgN;
		// One step from clean glass and water: nothing has died yet, so all uptake is nitrate.
		const FAquariaStepReport First = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
		TestEqual(TEXT("Growing algae take the nitrogen they hold from the water"), NitrateStart - Tank.Water.NitrateMgN, First.AlgaeNitrogenUptakeMgN, 1e-12);
		TestEqual(TEXT("...the film's and the floating algae's"), Tank.AlgaeFilmNMgN + Tank.Water.SuspendedAlgaeNMgN, First.AlgaeNitrogenUptakeMgN, 1e-12);
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Hour);
		TestTrue(TEXT("Algae grow on clean glass in the light"), Tank.AlgaeFilmMg > 0.0 && Report.AlgaeGrowthMg > 0.0);
		TestTrue(TEXT("...and in the water"), Tank.Water.SuspendedAlgaeMg > 0.0);
		TestEqual(TEXT("...at AlgaeNitrogenFraction of what they grew"), Report.AlgaeNitrogenUptakeMgN, Report.AlgaeGrowthMg * Tuning.AlgaeNitrogenFraction, 1e-9);
		TestEqual(TEXT("...without losing or making nitrogen"), Tank.GetSystemNitrogenMgN(), SystemStart, 1e-9);
		TestTrue(TEXT("...releasing oxygen as they grow"), Report.AlgaeOxygenProducedMg > 0.0);
	}

	// Without nitrogen in the water they cannot grow.
	{
		FAquariaTankState Tank = MakeBareTank(0.0, LightsOnTime());
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Hour);
		TestEqual(TEXT("No algae grow in water without nitrogen"), Report.AlgaeGrowthMg, 0.0);
	}

	// Richer water and a brighter light grow them faster.
	{
		FAquariaTankState Lean = MakeBareTank(1.0, LightsOnTime());
		FAquariaTankState Rich = MakeBareTank(10.0, LightsOnTime());
		RunFor(Lean, Tuning, Hour);
		RunFor(Rich, Tuning, Hour);
		TestTrue(TEXT("The film grows faster in nitrogen-rich water"), Rich.AlgaeFilmMg > Lean.AlgaeFilmMg);
		TestTrue(TEXT("...and floating algae even more so (they need rich water)"),
			Rich.Water.SuspendedAlgaeMg / Lean.Water.SuspendedAlgaeMg > Rich.AlgaeFilmMg / Lean.AlgaeFilmMg);

		FAquariaTankState Dimmed = MakeBareTank(10.0, LightsOnTime());
		Dimmed.Lights[0].Intensity = 0.3;
		RunFor(Dimmed, Tuning, Hour);
		TestTrue(TEXT("A dimmer light grows them slower"), Dimmed.AlgaeFilmMg < Rich.AlgaeFilmMg);
	}

	// Ammonia is taken first, then nitrate.
	{
		FAquariaTankState Tank = MakeBareTank(50.0, LightsOnTime());
		Tank.Water.AmmoniaMgN = 0.5 * Tank.Water.VolumeL;
		const double NitrateStart = Tank.Water.NitrateMgN;
		const double AmmoniaStart = Tank.Water.AmmoniaMgN;
		const FAquariaStepReport Report = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
		TestEqual(TEXT("Growing algae take ammonia first"), AmmoniaStart - Tank.Water.AmmoniaMgN, Report.AlgaeNitrogenUptakeMgN, 1e-12);
		TestEqual(TEXT("...leaving nitrate while ammonia lasts"), Tank.Water.NitrateMgN, NitrateStart);
	}

	// The factors the explanations show are the ones that drive growth.
	{
		const FAquariaTankState Tank = MakeBareTank(3.0, LightsOnTime());
		const FAquariaAlgaeGrowthFactors Off = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, 0.0);
		const FAquariaAlgaeGrowthFactors Full = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, 1.0);
		TestEqual(TEXT("No light, no light factor"), Off.Light, 0.0);
		TestEqual(TEXT("Full light: 1 / (1 + AlgaeLightHalfSaturation)"), Full.Light, 1.0 / (1.0 + Tuning.AlgaeLightHalfSaturation), 1e-12);
		TestEqual(TEXT("The film's nitrogen factor at its half-saturation is one half"), Full.FilmNitrogen, 0.5, 1e-12);
		TestEqual(TEXT("Floating algae need more: 3 / (3 + 5)"), Full.GreenNitrogen, 3.0 / 8.0, 1e-12);
		TestEqual(TEXT("Without plants nothing holds them back"), Full.Plants, 1.0);
		const FAquariaAlgaeGrowthFactors Bad = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, std::numeric_limits<double>::quiet_NaN());
		TestEqual(TEXT("A NaN light level counts as dark"), Bad.Light, 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaePlantsTest, "Aquaria.Sim.Algae.PlantsCompete", AquariaSimTest::Flags)

bool FAquariaAlgaePlantsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Bare = MakeBareTank(5.0, LightsOnTime());
	FAquariaTankState Planted = MakeBareTank(5.0, LightsOnTime());
	for (int32 Index = 0; Index < 7; ++Index)
	{
		AddPlantItem(Planted, MakePlantSpec(5000.0), 1.0);
	}
	const double PlantMgPerL = 7.0 * 5000.0 / Planted.Water.VolumeL;
	const FAquariaAlgaeGrowthFactors Factors = FAquariaTankSimulator::GetAlgaeGrowthFactors(Planted, Tuning, 1.0);
	TestEqual(TEXT("Plants hold algae back by 1 / (1 + plant mass per L / AlgaePlantHalfSuppressionMgPerL)"), Factors.Plants,
		1.0 / (1.0 + PlantMgPerL / Tuning.AlgaePlantHalfSuppressionMgPerL), 1e-12);
	TestTrue(TEXT("A planted tank's film grows slower, averaged over a day"),
		FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Planted, Tuning) < FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Bare, Tuning));

	RunFor(Bare, Tuning, Hour);
	RunFor(Planted, Tuning, Hour);
	TestTrue(TEXT("...and in an hour of light it grows less"), Planted.AlgaeFilmMg < Bare.AlgaeFilmMg);
	TestTrue(TEXT("...as do floating algae"), Planted.Water.SuspendedAlgaeMg < Bare.Water.SuspendedAlgaeMg);

	// The daily rate: the light's hours and strength, nitrogen and plants, minus die-off.
	const FAquariaAlgaeGrowthFactors BareFactors = FAquariaTankSimulator::GetAlgaeGrowthFactors(Bare, Tuning, Bare.Lights[0].Intensity);
	TestEqual(TEXT("The film's daily net growth follows the light's timer"), FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Bare, Tuning),
		Tuning.AlgaeFilmMaxGrowthPerDay * (10.0 / 24.0) * BareFactors.Light * BareFactors.FilmNitrogen - Tuning.AlgaeFilmLossPerDay, 1e-12);
	const FAquariaTankState Lean = MakeBareTank(0.0, LightsOnTime());
	TestTrue(TEXT("In water without nitrogen both fade"), FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Lean, Tuning) < 0.0
		&& FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(Lean, Tuning) < 0.0);
	TestTrue(TEXT("In the dark both fade"), FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Darkened(Bare), Tuning) == -Tuning.AlgaeFilmLossPerDay
		&& FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(Darkened(Bare), Tuning) == -Tuning.AlgaeGreenLossPerDay);
	FAquariaTankState LongDays = Bare;
	LongDays.Lights[0].OffHour = 24.0;
	TestEqual(TEXT("Lit 4 more hours (10:00-24:00), the film grows 4/24 of a lit day's growth faster (the timer is the strong lever)"),
		FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(LongDays, Tuning) - FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Bare, Tuning),
		Tuning.AlgaeFilmMaxGrowthPerDay * (4.0 / 24.0) * BareFactors.Light * BareFactors.FilmNitrogen, 1e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeLimitsTest, "Aquaria.Sim.Algae.LimitsAndDieOff", AquariaSimTest::Flags)

bool FAquariaAlgaeLimitsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;

	// Rich water and long days: the film fills the glass but never more than its capacity.
	{
		const FAquariaSimTuning& AllDay = Tuning;
		FAquariaTankState Tank = MakeBareTank(40.0, 0.0);
		Tank.Lights[0].OnHour = 0.0;
		Tank.Lights[0].OffHour = 24.0;
		const double Capacity = FAquariaTankSimulator::GetAlgaeFilmCapacityMg(Tank.Water, AllDay);
		TestEqual(TEXT("The glass holds AlgaeFilmCapacityMgPerL per litre of water"), Capacity, Tuning.AlgaeFilmCapacityMgPerL * Tank.Water.VolumeL, 1e-9);
		RunFor(Tank, AllDay, 30.0 * Day, Hour);
		TestTrue(TEXT("A month of rich water and light coats the glass"), FAquariaTankSimulator::GetAlgaeFilmCoverage(Tank, AllDay) > 0.8);
		TestTrue(TEXT("...but never beyond a full coat"), Tank.AlgaeFilmMg <= Capacity);
		TestTrue(TEXT("...and floating algae stay within what the water can hold"), Tank.Water.SuspendedAlgaeMg <= Tuning.AlgaeGreenCapacityMgPerL * Tank.Water.VolumeL);

		// One huge step cannot overshoot either.
		FAquariaTankState Jump = MakeBareTank(40.0, 0.0);
		Jump.Lights[0].OnHour = 0.0;
		Jump.Lights[0].OffHour = 24.0;
		Jump.AlgaeFilmMg = 0.99 * Capacity;
		FAquariaTankSimulator::Step(Jump, AllDay, 10.0 * Day);
		TestTrue(TEXT("A ten-day step stays within a full coat"), Jump.AlgaeFilmMg <= Capacity);
		ExpectTankValid(*this, TEXT("...and keeps the state valid"), Jump);
	}

	// In the dark they die back: the film settles as litter, floating algae become particulates.
	{
		FAquariaTankState Tank = Darkened(MakeBareTank(5.0, 0.0));
		Tank.AlgaeFilmMg = 600.0;
		Tank.AlgaeFilmNMgN = 42.0;
		Tank.Water.SuspendedAlgaeMg = 1000.0;
		Tank.Water.SuspendedAlgaeNMgN = 70.0;
		const double SystemStart = Tank.GetSystemNitrogenMgN();
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
		const double FilmKept = FMath::Exp(-Tuning.AlgaeFilmLossPerDay);
		const double GreenKept = FMath::Exp(-Tuning.AlgaeGreenLossPerDay);
		TestEqual(TEXT("A dark day leaves exp(-AlgaeFilmLossPerDay) of the film"), Tank.AlgaeFilmMg, 600.0 * FilmKept, 1e-6);
		TestEqual(TEXT("...and of its nitrogen"), Tank.AlgaeFilmNMgN, 42.0 * FilmKept, 1e-7);
		TestEqual(TEXT("...and exp(-AlgaeGreenLossPerDay) of the floating algae"), Tank.Water.SuspendedAlgaeMg, 1000.0 * GreenKept, 1e-6);
		TestEqual(TEXT("The report counts the dead algae"), Report.AlgaeDiedMg, 600.0 * (1.0 - FilmKept) + 1000.0 * (1.0 - GreenKept), 1e-6);
		TestTrue(TEXT("Dead film settles as litter"), Tank.PlantLitterMg > 0.0 && Tank.PlantLitterNMgN > 0.0);
		TestTrue(TEXT("Dead floating algae cloud the water as particulates"), Tank.Water.SuspendedDegradableMg > 0.0);
		TestTrue(TEXT("...and rot into ammonia"), Tank.Water.AmmoniaMgN > 0.0);
		TestEqual(TEXT("...without losing or making nitrogen"), Tank.GetSystemNitrogenMgN(), SystemStart, 1e-9);
		TestTrue(TEXT("Algae use oxygen day and night"), Report.OxygenConsumedMg > 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeBalanceTest, "Aquaria.Sim.Algae.NitrogenBalance", AquariaSimTest::Flags)

bool FAquariaAlgaeBalanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;
	// A whole tank: fish, an established filter, plants, feeding, water changes, a glass scrub.
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	AddFishSchool(Tank, 15, 0.8, 0.5);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		AddPlantItem(Tank, MakePlantSpec(), 0.8);
	}
	Tank.Water.NitrateMgN = 5.0 * Tank.Water.VolumeL;
	const double SystemStart = Tank.GetSystemNitrogenMgN();
	const double NetStart = Tank.Ledger.GetNetAddedMgN();
	double WorstImbalance = 0.0;
	FAquariaStepReport Total;
	for (int32 DayIndex = 0; DayIndex < 20; ++DayIndex)
	{
		for (int32 Meal = 0; Meal < 3; ++Meal)
		{
			FAquariaTankSimulator::Feed(Tank, Tuning, 0.3 * FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning));
			Total.Accumulate(RunFor(Tank, Tuning, 8.0 * Hour));
		}
		if (DayIndex % 7 == 6)
		{
			FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.3);
		}
		if (DayIndex == 10)
		{
			FAquariaTankSimulator::ScrubGlass(Tank, Tuning);
		}
		WorstImbalance = FMath::Max(WorstImbalance, FMath::Abs(Imbalance(Tank, SystemStart, NetStart)));
	}
	TestTrue(TEXT("Algae grew"), Total.AlgaeGrowthMg > 0.0 && Tank.AlgaeFilmMg > 0.0);
	TestTrue(FString::Printf(TEXT("Nitrogen balances every day with algae (worst %.3g mg N)"), WorstImbalance), WorstImbalance < 1e-9 * FMath::Max(SystemStart, 1.0));
	TestEqual(TEXT("No value had to be corrected"), Tank.InvalidValueCorrections, 0);
	ExpectTankValid(*this, TEXT("The state stays valid"), Tank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeScrubTest, "Aquaria.Sim.Algae.ScrubGlass", AquariaSimTest::Flags)

bool FAquariaAlgaeScrubTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter();
	Tank.SimTimeSeconds = LightsOffTime();
	Tank.AlgaeFilmMg = 600.0;
	Tank.AlgaeFilmNMgN = 42.0;
	const double SystemStart = Tank.GetSystemNitrogenMgN();
	const FAquariaNitrogenLedger LedgerStart = Tank.Ledger;
	const double ClarityBefore = FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning);

	const double Loose = FAquariaTankSimulator::ScrubGlass(Tank, Tuning);
	TestEqual(TEXT("A scrub knocks AlgaeScrubRemovedFraction of the film loose"), Loose, 600.0 * Tuning.AlgaeScrubRemovedFraction, 1e-9);
	TestEqual(TEXT("...leaving the rest on the glass"), Tank.AlgaeFilmMg, 600.0 * (1.0 - Tuning.AlgaeScrubRemovedFraction), 1e-9);
	TestEqual(TEXT("...with its share of the nitrogen"), Tank.AlgaeFilmNMgN, 42.0 * (1.0 - Tuning.AlgaeScrubRemovedFraction), 1e-9);
	TestEqual(TEXT("The loose algae drift in the water as particulates"), Tank.Water.SuspendedDegradableMg, Loose, 1e-9);
	TestEqual(TEXT("...holding their nitrogen"), Tank.Water.SuspendedOrganicNMgN, 42.0 * Tuning.AlgaeScrubRemovedFraction, 1e-9);
	TestEqual(TEXT("Nothing leaves the tank: system nitrogen is unchanged"), Tank.GetSystemNitrogenMgN(), SystemStart, 1e-9);
	TestEqual(TEXT("...and the ledger records nothing"), Tank.Ledger.GetNetAddedMgN(), LedgerStart.GetNetAddedMgN());
	TestTrue(TEXT("The water clouds for a while"), FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning) < ClarityBefore);

	RunFor(Tank, Tuning, 3.0 * Hour);
	TestTrue(TEXT("...until the filter catches the loose algae"), FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning) > 99.0 && Tank.Filters[0].MediaSlots[SpongeSlot].GetDebrisMg() > 0.5 * Loose);

	FAquariaTankState Clean = MakeTankWithFilter();
	TestEqual(TEXT("Scrubbing clean glass knocks nothing loose"), FAquariaTankSimulator::ScrubGlass(Clean, Tuning), 0.0);
	TestEqual(TEXT("...and leaves the water alone"), Clean.Water.SuspendedDegradableMg, 0.0);

	// Through the simulation.
	AddExpectedMessagePlain(TEXT("ScrubGlass: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaSimulation Simulation;
	FAquariaTankState Registered = MakeTankWithFilter();
	Registered.AlgaeFilmMg = 100.0;
	const FGuid TankId = Registered.TankId;
	Simulation.AddTank(MoveTemp(Registered));
	TestEqual(TEXT("The simulation scrubs a tank's glass"), Simulation.ScrubGlass(TankId), 100.0 * Tuning.AlgaeScrubRemovedFraction, 1e-9);
	TestEqual(TEXT("...and refuses an unknown tank"), Simulation.ScrubGlass(FGuid::NewGuid()), double(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeWaterTest, "Aquaria.Sim.Algae.WaterFilterAndClarity", AquariaSimTest::Flags)

bool FAquariaAlgaeWaterTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;
	const FAquariaSimTuning Tuning;

	// Floating algae are too fine for the sponge; particulates of the same mass are caught.
	{
		FAquariaTankState Green = Darkened(MakeTankWithFilter());
		FAquariaTankState Cloudy = Darkened(MakeTankWithFilter());
		Green.Water.SuspendedAlgaeMg = 1000.0;
		Cloudy.Water.SuspendedInertMg = 1000.0;
		RunFor(Green, Tuning, Hour);
		RunFor(Cloudy, Tuning, Hour);
		TestEqual(TEXT("The filter does not catch floating algae: an hour only takes their die-off"), Green.Water.SuspendedAlgaeMg,
			1000.0 * FMath::Exp(-Tuning.AlgaeGreenLossPerDay / 24.0), 1e-6);
		TestTrue(TEXT("...while it catches most particulates in that hour"), Cloudy.Water.SuspendedInertMg < 300.0);
	}

	// Water changes dilute them, and the ledger counts their nitrogen as removed.
	{
		FAquariaTankState Tank = MakeTank();
		Tank.Water.SuspendedAlgaeMg = 1000.0;
		Tank.Water.SuspendedAlgaeNMgN = 70.0;
		Tank.AlgaeFilmMg = 300.0;
		const double SystemStart = Tank.GetSystemNitrogenMgN();
		FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.5);
		TestEqual(TEXT("A 50% water change halves the floating algae"), Tank.Water.SuspendedAlgaeMg, 500.0, 1e-9);
		TestEqual(TEXT("...and their nitrogen"), Tank.Water.SuspendedAlgaeNMgN, 35.0, 1e-9);
		TestEqual(TEXT("...which the ledger records as removed by the water change"), Tank.Ledger.RemovedByWaterChangeMgN, 35.0, 1e-9);
		TestEqual(TEXT("...balancing the system's nitrogen"), Tank.GetSystemNitrogenMgN(), SystemStart - 35.0, 1e-9);
		TestEqual(TEXT("The film on the glass stays"), Tank.AlgaeFilmMg, 300.0);
	}

	// Clarity: particles cloud the water, floating algae tint it green; together they multiply.
	{
		FAquariaWaterState Water;
		Water.VolumeL = 100.0;
		TestEqual(TEXT("Clean water is fully clear"), FAquariaTankSimulator::GetClarityPercent(Water, Tuning), 100.0);
		Water.SuspendedAlgaeMg = Tuning.ClarityAlgaeScaleMgPerL * Water.VolumeL;
		TestEqual(TEXT("Floating algae at ClarityAlgaeScaleMgPerL leave exp(-1) of the clarity"), FAquariaTankSimulator::GetClarityPercent(Water, Tuning), 100.0 * FMath::Exp(-1.0), 1e-9);
		TestEqual(TEXT("...all of it lost to green water"), FAquariaTankSimulator::GetParticleClarityPercent(Water, Tuning), 100.0);
		Water.SuspendedInertMg = Tuning.ClaritySolidsScaleMgPerL * Water.VolumeL;
		TestEqual(TEXT("Particles and algae together"), FAquariaTankSimulator::GetClarityPercent(Water, Tuning), 100.0 * FMath::Exp(-2.0), 1e-9);
		TestEqual(TEXT("...the product of each one's clarity"), FAquariaTankSimulator::GetClarityPercent(Water, Tuning),
			FAquariaTankSimulator::GetParticleClarityPercent(Water, Tuning) * FAquariaTankSimulator::GetAlgaeClarityPercent(Water, Tuning) / 100.0, 1e-9);
		TestEqual(TEXT("Floating algae are not particulates"), Water.GetSuspendedSolidsMg(), Water.SuspendedInertMg);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeValidationTest, "Aquaria.Sim.Algae.Validation", AquariaSimTest::Flags)

bool FAquariaAlgaeValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAlgaeTest;

	// Tuning: every algae value is checked.
	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FAquariaSimTuning&)> Break;
	};
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const TArray<FCase> Cases = {
		{ TEXT("AlgaeLightHalfSaturation"), [](FAquariaSimTuning& T) { T.AlgaeLightHalfSaturation = 0.0; } },
		{ TEXT("AlgaePlantHalfSuppressionMgPerL"), [](FAquariaSimTuning& T) { T.AlgaePlantHalfSuppressionMgPerL = -1.0; } },
		{ TEXT("AlgaeNitrogenFraction"), [](FAquariaSimTuning& T) { T.AlgaeNitrogenFraction = 1.5; } },
		{ TEXT("AlgaeOxygenPerDryMassMg"), [NaN](FAquariaSimTuning& T) { T.AlgaeOxygenPerDryMassMg = NaN; } },
		{ TEXT("AlgaeRespirationMgO2PerGramPerHour"), [](FAquariaSimTuning& T) { T.AlgaeRespirationMgO2PerGramPerHour = -0.1; } },
		{ TEXT("AlgaeFilmMaxGrowthPerDay"), [](FAquariaSimTuning& T) { T.AlgaeFilmMaxGrowthPerDay = -1.0; } },
		{ TEXT("AlgaeFilmNitrogenHalfSaturationMgNPerL"), [](FAquariaSimTuning& T) { T.AlgaeFilmNitrogenHalfSaturationMgNPerL = 0.0; } },
		{ TEXT("AlgaeFilmLossPerDay"), [](FAquariaSimTuning& T) { T.AlgaeFilmLossPerDay = -0.01; } },
		{ TEXT("AlgaeFilmCapacityMgPerL"), [](FAquariaSimTuning& T) { T.AlgaeFilmCapacityMgPerL = 0.0; } },
		{ TEXT("AlgaeFilmSeedFraction"), [](FAquariaSimTuning& T) { T.AlgaeFilmSeedFraction = 2.0; } },
		{ TEXT("AlgaeScrubRemovedFraction"), [](FAquariaSimTuning& T) { T.AlgaeScrubRemovedFraction = -0.5; } },
		{ TEXT("AlgaeGreenMaxGrowthPerDay"), [NaN](FAquariaSimTuning& T) { T.AlgaeGreenMaxGrowthPerDay = NaN; } },
		{ TEXT("AlgaeGreenNitrogenHalfSaturationMgNPerL"), [](FAquariaSimTuning& T) { T.AlgaeGreenNitrogenHalfSaturationMgNPerL = -2.0; } },
		{ TEXT("AlgaeGreenLossPerDay"), [](FAquariaSimTuning& T) { T.AlgaeGreenLossPerDay = -1.0; } },
		{ TEXT("AlgaeGreenCapacityMgPerL"), [](FAquariaSimTuning& T) { T.AlgaeGreenCapacityMgPerL = 0.0; } },
		{ TEXT("AlgaeGreenSeedFraction"), [](FAquariaSimTuning& T) { T.AlgaeGreenSeedFraction = -0.1; } },
		{ TEXT("ClarityAlgaeScaleMgPerL"), [](FAquariaSimTuning& T) { T.ClarityAlgaeScaleMgPerL = 0.0; } },
	};
	TArray<FString> Errors;
	TestTrue(TEXT("The default tuning is valid"), FAquariaSimTuning().Validate(Errors));
	for (const FCase& Case : Cases)
	{
		FAquariaSimTuning Broken;
		Case.Break(Broken);
		Errors.Reset();
		TestFalse(FString::Printf(TEXT("A bad %s is refused"), Case.Name), Broken.Validate(Errors));
		TestTrue(FString::Printf(TEXT("...naming %s"), Case.Name), Errors.Num() == 1 && Errors[0].Contains(Case.Name));
	}

	// State: algae amounts must not be negative.
	FAquariaTankState Tank = MakeTankWithFilter();
	Tank.AlgaeFilmMg = -1.0;
	Tank.Water.SuspendedAlgaeNMgN = -2.0;
	Errors.Reset();
	TestFalse(TEXT("A tank with negative algae is refused"), AquariaStateValidation::ValidateTank(Tank, Errors));
	TestTrue(TEXT("...naming the film and the floating algae"), Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("AlgaeFilmMg")); })
		&& Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("SuspendedAlgaeNMgN")); }));

	// Steps clamp drift and record the nitrogen the correction made.
	AddExpectedMessagePlain(TEXT("invalid simulation value(s)"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState Drifted = MakeTankWithFilter();
	Drifted.SimTimeSeconds = LightsOffTime();
	Drifted.AlgaeFilmNMgN = -0.5;
	Drifted.Water.SuspendedAlgaeMg = -3.0;
	FAquariaTankSimulator::Step(Drifted, FAquariaSimTuning(), StepSeconds);
	ExpectTankValid(*this, TEXT("A step clamps negative algae"), Drifted);
	TestTrue(TEXT("...recording the nitrogen added"), Drifted.Ledger.SanitizeCorrectionMgN > 0.0 && Drifted.InvalidValueCorrections >= 2);

	// How long the tank's lights are lit a day.
	FAquariaTankState Schedule = MakeTank();
	TestEqual(TEXT("The default light is on 10 hours a day"), FAquariaTankSimulator::GetLightHoursPerDay(Schedule), 10.0);
	FAquariaTankSimulator::SetLightSchedule(Schedule, Schedule.Lights[0].LightId, 20.0, 6.0);
	TestEqual(TEXT("...over midnight too"), FAquariaTankSimulator::GetLightHoursPerDay(Schedule), 10.0);
	FAquariaTankSimulator::InstallLight(Schedule, MakeLightSpec(0.5), FGuid::NewGuid(), 5.0, 7.0);
	TestEqual(TEXT("A second light adds only the hours the first leaves dark"), FAquariaTankSimulator::GetLightHoursPerDay(Schedule), 11.0, 1e-9);
	FAquariaTankSimulator::SetLightPowered(Schedule, Schedule.Lights[0].LightId, false);
	TestEqual(TEXT("A switched-off light counts no hours"), FAquariaTankSimulator::GetLightHoursPerDay(Schedule), 2.0, 1e-9);
	TestFalse(TEXT("A timer hour off the clock is refused"), FAquariaTankSimulator::SetLightSchedule(Schedule, Schedule.Lights[1].LightId, 25.0, 6.0));
	TestEqual(TEXT("...changing nothing"), Schedule.Lights[1].OnHour, 5.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
