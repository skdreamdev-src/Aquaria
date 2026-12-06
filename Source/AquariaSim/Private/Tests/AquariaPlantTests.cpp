// Plants (M7): the light schedule, what limits growth, nitrogen uptake, oxygen, shedding and
// trimming, and how the simulation keeps plants in step with aquascape edits.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"

namespace AquariaPlantTest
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

	/** Change in system nitrogen minus the ledger's net change since the given starting values. */
	double Imbalance(const FAquariaTankState& Tank, double SystemStart, double NetStart)
	{
		return (Tank.GetSystemNitrogenMgN() - SystemStart) - (Tank.Ledger.GetNetAddedMgN() - NetStart);
	}

	FAquariaScapeItemState MakeItem(FName DefinitionId, double Scale = 1.0)
	{
		FAquariaScapeItemState Item;
		Item.ItemId = FGuid::NewGuid();
		Item.DefinitionId = DefinitionId;
		Item.Scale = Scale;
		return Item;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantLightTest, "Aquaria.Sim.Plants.LightSchedule", AquariaSimTest::Flags)

bool FAquariaPlantLightTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	TestEqual(TEXT("A new game starts at 09:00"), AquariaUnits::HourOfDay(0.0), 9.0);
	TestEqual(TEXT("An hour later it is 10:00"), AquariaUnits::HourOfDay(Hour), 10.0);
	TestEqual(TEXT("15 hours later it is midnight"), AquariaUnits::HourOfDay(15.0 * Hour), 0.0, 1e-9);
	TestEqual(TEXT("Invalid times give the start"), AquariaUnits::HourOfDay(-50.0), 9.0);
	TestEqual(TEXT("...a NaN too"), AquariaUnits::HourOfDay(std::numeric_limits<double>::quiet_NaN()), 9.0);

	FAquariaLightState Timer;
	TestFalse(TEXT("A light's timer is off before 10:00"), Timer.IsTimerOnAt(9.99));
	TestTrue(TEXT("...on from 10:00"), Timer.IsTimerOnAt(10.0));
	TestTrue(TEXT("...until 20:00"), Timer.IsTimerOnAt(19.99));
	TestFalse(TEXT("...and off from then"), Timer.IsTimerOnAt(20.0));
	TestEqual(TEXT("...10 hours a day"), Timer.GetTimerHoursPerDay(), 10.0);
	Timer.OnHour = 20.0;
	Timer.OffHour = 6.0;
	TestTrue(TEXT("A timer over midnight is on late"), Timer.IsTimerOnAt(23.0) && Timer.IsTimerOnAt(3.0));
	TestFalse(TEXT("...and off at noon"), Timer.IsTimerOnAt(12.0));
	TestEqual(TEXT("...10 hours a day too"), Timer.GetTimerHoursPerDay(), 10.0);
	Timer.OffHour = 20.0;
	TestFalse(TEXT("On and off at the same hour: never on"), Timer.IsTimerOnAt(20.0));
	TestEqual(TEXT("...0 hours a day"), Timer.GetTimerHoursPerDay(), 0.0);
	Timer.OnHour = 0.0;
	Timer.OffHour = 24.0;
	TestTrue(TEXT("0 to 24: on all day"), Timer.IsTimerOnAt(0.0) && Timer.IsTimerOnAt(23.99));
	TestEqual(TEXT("...24 hours a day"), Timer.GetTimerHoursPerDay(), 24.0);
	Timer.bPowered = false;
	TestFalse(TEXT("A switched-off light is not lit while its timer is on"), Timer.IsLitAt(12.0));

	FAquariaSimTuning Tuning;
	FAquariaTankState Lit = MakeDarkTank();
	TestEqual(TEXT("A tank without a light is dark"), FAquariaTankSimulator::GetLightLevelAt(Lit, 12.0), 0.0);
	TestEqual(TEXT("...0 hours a day"), FAquariaTankSimulator::GetLightHoursPerDay(Lit), 0.0);
	const FGuid MainId = FAquariaTankSimulator::InstallLight(Lit, MakeLightSpec(0.6), FGuid::NewGuid(), 10.0, 20.0).LightId;
	TestEqual(TEXT("At the start of a game the light is off"), FAquariaTankSimulator::GetLightLevel(Lit), 0.0);
	Lit.SimTimeSeconds = LightsOnTime();
	TestEqual(TEXT("...while on, the level is the light's intensity"), FAquariaTankSimulator::GetLightLevel(Lit), 0.6);
	FAquariaTankSimulator::InstallLight(Lit, MakeLightSpec(1.0), FGuid::NewGuid(), 8.0, 12.0);
	TestEqual(TEXT("Two lights lit together add up"), FAquariaTankSimulator::GetLightLevel(Lit), 1.6, 1e-12);
	TestEqual(TEXT("...and are lit 12 hours a day between them (08:00-20:00)"), FAquariaTankSimulator::GetLightHoursPerDay(Lit), 12.0, 1e-9);
	FAquariaTankSimulator::InstallLight(Lit, MakeLightSpec(FAquariaLightSpec::MaxIntensity), FGuid::NewGuid(), 0.0, 24.0);
	TestEqual(TEXT("The level never passes the brightest one light can give"), FAquariaTankSimulator::GetLightLevel(Lit), FAquariaLightSpec::MaxIntensity);
	TestTrue(TEXT("Switching a light off works"), FAquariaTankSimulator::SetLightPowered(Lit, MainId, false));
	TestFalse(TEXT("...a light the tank does not have cannot be switched"), FAquariaTankSimulator::SetLightPowered(Lit, FGuid::NewGuid(), false));

	TArray<FString> Errors;
	TestTrue(TEXT("The default tuning is valid"), FAquariaSimTuning().Validate(Errors));
	Tuning = FAquariaSimTuning();
	Tuning.PlantMaxFullness = 1.0;
	Tuning.TrimTargetFullness = 0.0;
	Errors.Reset();
	TestFalse(TEXT("A growth limit of full size and trimming to nothing are refused"), Tuning.Validate(Errors));
	TestEqual(TEXT("...one message each"), Errors.Num(), 2);
	Tuning = FAquariaSimTuning();
	Tuning.PlantMaxFullness = AquariaStateValidation::MaxPlantFullness + 1.0;
	Errors.Reset();
	TestFalse(TEXT("A growth limit beyond what a saved state may hold is refused"), Tuning.Validate(Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantGrowthTest, "Aquaria.Sim.Plants.GrowthNeedsLightNitrogenAndWarmth", AquariaSimTest::Flags)

bool FAquariaPlantGrowthTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	const FAquariaSimTuning Tuning;
	const FAquariaPlantSpec Spec = MakePlantSpec();

	// One lit hour with plenty of nitrate.
	FAquariaTankState Lit = MakeBareTank(2.0, LightsOnTime());
	const FGuid LitId = AddPlantItem(Lit, Spec, 0.5);
	const double StartMg = Lit.FindPlant(LitId)->DryMassMg;
	const FAquariaPlantGrowthFactors Factors = FAquariaTankSimulator::GetPlantGrowthFactors(Lit, *Lit.FindPlant(LitId), Tuning);
	TestEqual(TEXT("Full light gives L / (L + K) = 0.8 for K = 0.25"), Factors.Light, 0.8, 1e-12);
	TestEqual(TEXT("25 degC is within the plant's range"), Factors.Temperature, 1.0);
	const double FreeCarbonDioxide = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Lit.Water);
	TestEqual(TEXT("Free CO2 C gives C / (C + 2)"), Factors.Carbon, FreeCarbonDioxide / (FreeCarbonDioxide + Tuning.PlantCarbonDioxideHalfSaturationMgPerL), 1e-12);
	TestEqual(TEXT("2 mg N/L gives N / (N + 0.2)"), Factors.Nitrogen, 2.0 / 2.2, 1e-12);
	TestEqual(TEXT("Half grown, it has 1 - 0.5/2 of its room to grow"), Factors.Space, 0.75, 1e-12);
	const FAquariaStepReport LitReport = RunFor(Lit, Tuning, Hour);
	TestTrue(TEXT("In the light, the plant grows"), Lit.FindPlant(LitId)->DryMassMg > StartMg && LitReport.PlantGrowthMg > 0.0);
	const double ExpectedHourly = Spec.MaxGrowthPerDay * Factors.GetProduct() * StartMg / 24.0;
	TestEqual(TEXT("...at about MaxGrowthPerDay x the factors (within 1%)"), LitReport.PlantGrowthMg, ExpectedHourly, 0.01 * ExpectedHourly);

	// The same hour at night: no growth, only old leaves lost.
	FAquariaTankState Night = MakeBareTank(2.0, LightsOffTime());
	const FGuid NightId = AddPlantItem(Night, Spec, 0.5);
	const FAquariaStepReport NightReport = RunFor(Night, Tuning, Hour);
	TestEqual(TEXT("In the dark, nothing grows"), NightReport.PlantGrowthMg, 0.0);
	TestTrue(TEXT("...and the plant slowly loses old leaves"), Night.FindPlant(NightId)->DryMassMg < StartMg && NightReport.PlantLitterShedMg > 0.0);

	// Light but no nitrogen.
	FAquariaTankState Starved = MakeBareTank(0.0, LightsOnTime());
	AddPlantItem(Starved, Spec, 0.5);
	TestEqual(TEXT("Without ammonia or nitrate, nothing grows"), RunFor(Starved, Tuning, Hour).PlantGrowthMg, 0.0);

	// Temperature: full rate in range, half at 2.5 degC below it, none 5 degC or more below. (The
	// growth is divided by the CO2 factor, which also changes with temperature: a colder water
	// holds its carbon as a little more free CO2.)
	auto OneStepGrowth = [&Spec, &Tuning](double TemperatureC)
	{
		FAquariaTankState Tank = MakeBareTank(2.0, LightsOnTime());
		Tank.Water.TemperatureC = TemperatureC;
		const FGuid Id = AddPlantItem(Tank, Spec, 0.5);
		const double Carbon = FAquariaTankSimulator::GetPlantGrowthFactors(Tank, *Tank.FindPlant(Id), Tuning).Carbon;
		return FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds).PlantGrowthMg / Carbon;
	};
	const double Warm = OneStepGrowth(25.0);
	TestEqual(TEXT("2.5 degC below its range, a plant grows at half rate"), OneStepGrowth(17.5) / Warm, 0.5, 1e-9);
	TestEqual(TEXT("...at 15 degC (5 below), not at all"), OneStepGrowth(15.0), 0.0);
	TestEqual(TEXT("...and 2.5 degC above, at half rate too"), OneStepGrowth(30.5) / Warm, 0.5, 1e-9);

	// Room: a plant at PlantMaxFullness stops growing.
	FAquariaTankState Crowded = MakeBareTank(2.0, LightsOnTime());
	AddPlantItem(Crowded, Spec, Tuning.PlantMaxFullness);
	TestEqual(TEXT("At its largest size a plant grows no more"), FAquariaTankSimulator::Step(Crowded, Tuning, StepSeconds).PlantGrowthMg, 0.0);

	// Light need: an undemanding plant does better in dim light than a demanding one.
	const FAquariaSimTuning& Dim = Tuning;
	FAquariaPlantSpec Shade = Spec;
	Shade.LightHalfSaturation = 0.05;
	FAquariaPlantSpec Sun = Spec;
	Sun.LightHalfSaturation = 0.8;
	FAquariaTankState DimTank = MakeBareTank(2.0, LightsOnTime());
	DimTank.Lights[0].Intensity = 0.2;
	const FGuid ShadeId = AddPlantItem(DimTank, Shade, 0.5);
	const FGuid SunId = AddPlantItem(DimTank, Sun, 0.5);
	TestTrue(TEXT("In dim light, a low-light plant grows several times faster than a high-light one"),
		FAquariaTankSimulator::GetPlantGrowthFactors(DimTank, *DimTank.FindPlant(ShadeId), Dim).Light > 3.0 * FAquariaTankSimulator::GetPlantGrowthFactors(DimTank, *DimTank.FindPlant(SunId), Dim).Light);

	// A newly planted, half-grown plant reaches full size within a few weeks under the schedule,
	// given plenty of nitrogen and CO2 (the spec's best rate; in a tank without added CO2 it grows
	// at roughly half to two-thirds of it).
	FAquariaTankState Weeks = MakeBareTank(3.0, 0.0);
	const FGuid WeeksId = AddPlantItem(Weeks, Spec, 0.5);
	int32 DaysToFull = 0;
	while (DaysToFull < 60 && Weeks.FindPlant(WeeksId)->GetFullness() < 1.0)
	{
		Weeks.Water.NitrateMgN = 3.0 * Weeks.Water.VolumeL; // keep nitrogen plentiful
		RunFor(Weeks, WithPlentifulCarbon(Tuning), Day);
		++DaysToFull;
	}
	AddInfo(FString::Printf(TEXT("A fast plant (MaxGrowthPerDay %.2f) grew from half to full size in %d days."), Spec.MaxGrowthPerDay, DaysToFull));
	TestTrue(TEXT("A fast plant grows from half to full size in one to three weeks"), DaysToFull >= 7 && DaysToFull <= 21);
	TestEqual(TEXT("No value needed correcting"), Lit.InvalidValueCorrections + Night.InvalidValueCorrections + Weeks.InvalidValueCorrections, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantUptakeTest, "Aquaria.Sim.Plants.UptakePrefersAmmonia", AquariaSimTest::Flags)

bool FAquariaPlantUptakeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	const FAquariaSimTuning Tuning;

	// No filter and no fish: only the plant moves nitrogen between ammonia and nitrate.
	FAquariaTankState Tank = MakeBareTank(2.0, LightsOnTime());
	Tank.Water.AmmoniaMgN = 50.0;
	const FGuid PlantId = AddPlantItem(Tank, MakePlantSpec(), 0.6);
	const double NitrateBefore = Tank.Water.NitrateMgN;
	const double PlantNBefore = Tank.FindPlant(PlantId)->NitrogenMgN;
	const FAquariaStepReport Report = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestTrue(TEXT("With ammonia present, the plant takes ammonia"), Report.PlantAmmoniaUptakeMgN > 0.0);
	TestEqual(TEXT("...and leaves the nitrate alone"), Report.PlantNitrateUptakeMgN, 0.0);
	TestEqual(TEXT("...so nitrate is unchanged"), Tank.Water.NitrateMgN, NitrateBefore);
	TestEqual(TEXT("The plant holds what it took up, less what its shed leaves held"), Tank.FindPlant(PlantId)->NitrogenMgN - PlantNBefore,
		Report.PlantAmmoniaUptakeMgN - Tank.PlantLitterNMgN, 1e-12);
	TestEqual(TEXT("Uptake = growth x the plant's nitrogen fraction"), Report.PlantAmmoniaUptakeMgN, Report.PlantGrowthMg * 0.03, 1e-12);

	// No ammonia, and no shed leaves left to rot into ammonia during the step.
	Tank.Water.AmmoniaMgN = 0.0;
	Tank.PlantLitterMg = 0.0;
	Tank.PlantLitterNMgN = 0.0;
	const FAquariaStepReport NitrateReport = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestTrue(TEXT("Without ammonia, the plant takes nitrate"), NitrateReport.PlantNitrateUptakeMgN > 0.0 && NitrateReport.PlantAmmoniaUptakeMgN == 0.0);
	TestTrue(TEXT("...so plants lower nitrate, which the filter never does"), Tank.Water.NitrateMgN < NitrateBefore);

	// Short of nitrogen: many large plants share the little there is, and take no more than it.
	FAquariaTankState Short = MakeBareTank(0.0, LightsOnTime());
	Short.Water.AmmoniaMgN = 1.0e-4;
	Short.Water.NitrateMgN = 2.0e-4;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		AddPlantItem(Short, MakePlantSpec(50000.0, 3.0), 0.5);
	}
	const double SystemStart = Short.GetSystemNitrogenMgN();
	const double NetStart = Short.Ledger.GetNetAddedMgN();
	const FAquariaStepReport ShortReport = FAquariaTankSimulator::Step(Short, Tuning, 3600.0);
	TestTrue(TEXT("Plants take no more nitrogen than the water holds"), ShortReport.PlantAmmoniaUptakeMgN + ShortReport.PlantNitrateUptakeMgN <= 3.0e-4 + 1e-15);
	TestTrue(TEXT("...and nothing goes negative"), Short.Water.AmmoniaMgN >= 0.0 && Short.Water.NitrateMgN >= 0.0);
	TestEqual(TEXT("...with nothing needing correction"), Short.InvalidValueCorrections, 0);
	TestEqual(TEXT("...and nitrogen balanced"), Imbalance(Short, SystemStart, NetStart), 0.0, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantOxygenTest, "Aquaria.Sim.Plants.OxygenDayAndNight", AquariaSimTest::Flags)

bool FAquariaPlantOxygenTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	const FAquariaSimTuning Tuning;

	FAquariaTankState Lit = MakeBareTank(2.0, LightsOnTime());
	AddPlantItem(Lit, MakePlantSpec(10000.0), 1.0);
	const FAquariaStepReport Day1 = RunFor(Lit, Tuning, Hour);
	TestTrue(TEXT("Growing plants release oxygen in the light"), Day1.PlantOxygenProducedMg > 0.0);
	TestEqual(TEXT("...PlantOxygenPerDryMassMg per mg grown"), Day1.PlantOxygenProducedMg, Day1.PlantGrowthMg * Tuning.PlantOxygenPerDryMassMg, 1e-9);

	FAquariaTankState Dark = MakeBareTank(2.0, LightsOffTime());
	AddPlantItem(Dark, MakePlantSpec(10000.0), 1.0);
	const FAquariaStepReport Night1 = RunFor(Dark, Tuning, Hour);
	TestEqual(TEXT("At night they release none"), Night1.PlantOxygenProducedMg, 0.0);
	TestTrue(TEXT("...but they still breathe"), Night1.OxygenConsumedMg > 0.0);

	// A planted tank against a bare one through a day, both with a filter stirring the surface:
	// more oxygen by evening, less by dawn.
	FAquariaTankState Planted = MakeTankWithFilter();
	Planted.Water.NitrateMgN = 3.0 * Planted.Water.VolumeL;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		AddPlantItem(Planted, MakePlantSpec(5000.0), 1.0);
	}
	FAquariaTankState Bare = MakeTankWithFilter();
	Bare.Water.NitrateMgN = Planted.Water.NitrateMgN;
	RunFor(Planted, Tuning, 10.0 * Hour); // 09:00 -> 19:00, lit from 10:00
	RunFor(Bare, Tuning, 10.0 * Hour);
	TestTrue(TEXT("By evening, a planted tank holds more oxygen than a bare one"), Planted.Water.DissolvedOxygenMg > Bare.Water.DissolvedOxygenMg);
	RunFor(Planted, Tuning, 14.0 * Hour); // -> 09:00, dark from 20:00
	RunFor(Bare, Tuning, 14.0 * Hour);
	TestTrue(TEXT("By dawn, after a night of breathing, it holds less"), Planted.Water.DissolvedOxygenMg < Bare.Water.DissolvedOxygenMg);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantTrimTest, "Aquaria.Sim.Plants.OvergrowthAndTrimming", AquariaSimTest::Flags)

bool FAquariaPlantTrimTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	const FAquariaSimTuning Tuning;
	const FAquariaPlantSpec Spec = MakePlantSpec();

	// At night (no growth), an overgrown plant sheds more than its share: turnover on all of it,
	// plus shedding of the part beyond full size.
	FAquariaTankState Full = MakeBareTank(2.0, LightsOffTime());
	AddPlantItem(Full, Spec, 1.0);
	FAquariaTankState Over = MakeBareTank(2.0, LightsOffTime());
	AddPlantItem(Over, Spec, 1.5);
	const double FullShed = FAquariaTankSimulator::Step(Full, Tuning, StepSeconds).PlantLitterShedMg;
	const double OverShed = FAquariaTankSimulator::Step(Over, Tuning, StepSeconds).PlantLitterShedMg;
	const double ExpectedRatio = (Tuning.PlantLeafTurnoverPerDay * 1.5 + Tuning.PlantOvergrowthSheddingPerDay * 0.5) / Tuning.PlantLeafTurnoverPerDay;
	TestEqual(TEXT("A plant 1.5 times full size sheds (turnover + overgrowth) / turnover times as much"), OverShed / FullShed, ExpectedRatio, 1e-9);
	TestTrue(TEXT("Shed leaves settle on the substrate as litter, holding their nitrogen"), Over.PlantLitterMg > 0.0 && Over.PlantLitterNMgN > 0.0);
	TestEqual(TEXT("...not clouding the water"), Over.Water.SuspendedDegradableMg + Over.Water.SuspendedInertMg, 0.0);

	// Litter rots into ammonia at PlantLitterDecayPerDay, all of it (none is inert).
	{
		FAquariaTankState Rotting = MakeBareTank(0.0, LightsOffTime());
		Rotting.PlantLitterMg = 1000.0;
		Rotting.PlantLitterNMgN = 30.0;
		const double SystemBefore = Rotting.GetSystemNitrogenMgN();
		RunFor(Rotting, WithoutAlgae(Tuning), Day); // dead algae film would add to the litter
		const double Kept = FMath::Exp(-Tuning.PlantLitterDecayPerDay);
		TestEqual(TEXT("A day of rot leaves exp(-rate) of the litter"), Rotting.PlantLitterMg, 1000.0 * Kept, 1e-6);
		TestEqual(TEXT("...and of its nitrogen"), Rotting.PlantLitterNMgN, 30.0 * Kept, 1e-7);
		TestTrue(TEXT("...which becomes ammonia"), Rotting.Water.AmmoniaMgN > 0.0);
		TestEqual(TEXT("...without losing or making nitrogen"), Rotting.GetSystemNitrogenMgN(), SystemBefore, 1e-9);
	}

	// Trimming cuts back to TrimTargetFullness and takes the trimmings' nitrogen out of the tank.
	const FGuid OverId = Over.Plants[0].ItemId;
	const FAquariaPlantState Before = *Over.FindPlant(OverId);
	const double SystemBefore = Over.GetSystemNitrogenMgN();
	const double Cut = FAquariaTankSimulator::TrimPlant(Over, Tuning, OverId);
	const FAquariaPlantState& After = *Over.FindPlant(OverId);
	TestEqual(TEXT("Trimming cuts the plant back to the target size"), After.GetFullness(), Tuning.TrimTargetFullness, 1e-12);
	TestEqual(TEXT("...returning the dry mass cut"), Cut, Before.DryMassMg - After.DryMassMg, 1e-9);
	TestEqual(TEXT("...whose nitrogen leaves with the trimmings"), Over.Ledger.RemovedByTrimmingMgN, Before.NitrogenMgN - After.NitrogenMgN, 1e-12);
	TestEqual(TEXT("...so the system holds that much less"), SystemBefore - Over.GetSystemNitrogenMgN(), Over.Ledger.RemovedByTrimmingMgN, 1e-12);
	TestEqual(TEXT("A plant already at the target is not trimmed"), FAquariaTankSimulator::TrimPlant(Over, Tuning, OverId), 0.0);
	FAquariaTankState Young = MakeBareTank(2.0, 0.0);
	const FGuid YoungId = AddPlantItem(Young, Spec, 0.5);
	TestEqual(TEXT("...nor a young one"), FAquariaTankSimulator::TrimPlant(Young, Tuning, YoungId), 0.0);
	TestEqual(TEXT("An item without a plant is not trimmed"), FAquariaTankSimulator::TrimPlant(Young, Tuning, FGuid::NewGuid()), 0.0);

	// Left alone in good conditions (plenty of nitrogen and CO2), a fast plant overgrows: it
	// settles where growth meets shedding, well above full size, so the player trims it.
	FAquariaTankState Untrimmed = MakeBareTank(3.0, 0.0);
	const FGuid UntrimmedId = AddPlantItem(Untrimmed, Spec, 1.0);
	for (int32 DayIndex = 0; DayIndex < 60; ++DayIndex)
	{
		Untrimmed.Water.NitrateMgN = 3.0 * Untrimmed.Water.VolumeL;
		RunFor(Untrimmed, WithPlentifulCarbon(Tuning), Day);
	}
	const double Settled = Untrimmed.FindPlant(UntrimmedId)->GetFullness();
	AddInfo(FString::Printf(TEXT("Untrimmed for 60 days, the fast plant settled at %.2f times full size."), Settled));
	TestTrue(TEXT("An untrimmed fast plant overgrows, but stays below its growth limit"), Settled > 1.2 && Settled < Tuning.PlantMaxFullness);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantHostTest, "Aquaria.Sim.Plants.ScapeEditsKeepPlantsInStep", AquariaSimTest::Flags)

bool FAquariaPlantHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	AddExpectedMessagePlain(TEXT("must not be above MaxTemperatureC"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("the fullness of new plants must be greater than 0"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("TrimPlant: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("TrimAllPlants: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SyncPlants: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeTankWithFilter();
	Initial.Water.NitrateMgN = 3.0 * Initial.Water.VolumeL; // nitrogen for the plants to grow on
	const FGuid TankId = Initial.TankId;
	Simulation.AddTank(MoveTemp(Initial));
	auto Tank = [&Simulation, &TankId]() { return Simulation.FindTank(TankId); };
	const double SystemStart = Tank()->GetSystemNitrogenMgN();
	const double NetStart = Tank()->Ledger.GetNetAddedMgN();
	const FName PlantDef = TEXT("scape.example.plant");
	const FName RockDef = TEXT("scape.example.rock");
	const FAquariaPlantSpec Spec = MakePlantSpec();

	// A new plant item is planted, as bought.
	FAquariaScapeItemState Fern = MakeItem(PlantDef);
	TestTrue(TEXT("A plant item is put"), Simulation.PutScapeItem(TankId, Fern, &Spec));
	const FAquariaPlantState* Plant = Tank()->FindPlant(Fern.ItemId);
	if (!TestNotNull(TEXT("...and planted"), Plant))
	{
		return false;
	}
	TestEqual(TEXT("...as grown as a new plant is"), Plant->GetFullness(), Simulation.Tuning.NewPlantFullness, 1e-12);
	TestEqual(TEXT("...its full size from its spec"), Plant->FullDryMassMg, Spec.FullDryMassMg);
	TestEqual(TEXT("...holding its share of nitrogen, recorded as added with plants"), Tank()->Ledger.AddedWithPlantsMgN, Plant->DryMassMg * Spec.NitrogenFraction, 1e-12);

	// Moving keeps the plant; resizing keeps its fullness.
	Simulation.RunSteps(600);
	const FAquariaPlantState Grown = *Tank()->FindPlant(Fern.ItemId);
	Fern.PositionCm = FVector(5.0, -10.0, 4.0);
	Simulation.PutScapeItem(TankId, Fern, &Spec);
	TestTrue(TEXT("Moving a plant keeps it as it is"), Tank()->FindPlant(Fern.ItemId)->DryMassMg == Grown.DryMassMg && Tank()->FindPlant(Fern.ItemId)->NitrogenMgN == Grown.NitrogenMgN);
	Fern.Scale = 1.5;
	Simulation.PutScapeItem(TankId, Fern, &Spec);
	Plant = Tank()->FindPlant(Fern.ItemId);
	TestEqual(TEXT("Made larger, it keeps its fullness"), Plant->GetFullness(), Grown.GetFullness(), 1e-12);
	TestEqual(TEXT("...its full size growing with the square of the scale"), Plant->FullDryMassMg, Spec.FullDryMassMg * 2.25, 1e-9);
	TestEqual(TEXT("...and its nitrogen with it"), Plant->NitrogenMgN, Grown.NitrogenMgN * 2.25, 1e-9);
	Fern.Scale = 0.8;
	const double RemovedBefore = Tank()->Ledger.RemovedWithPlantsMgN;
	Simulation.PutScapeItem(TankId, Fern, &Spec);
	TestTrue(TEXT("Made smaller, the nitrogen it loses is recorded as removed with plants"), Tank()->Ledger.RemovedWithPlantsMgN > RemovedBefore);

	// A refused spec changes nothing.
	FAquariaPlantSpec Broken = Spec;
	Broken.MinTemperatureC = 30.0;
	const FAquariaPlantState Kept = *Tank()->FindPlant(Fern.ItemId);
	FAquariaScapeItemState Moved = Fern;
	Moved.PositionCm.X += 3.0;
	TestFalse(TEXT("An unusable plant spec is refused"), Simulation.PutScapeItem(TankId, Moved, &Broken));
	TestTrue(TEXT("...and nothing changes"), *Tank()->FindScapeItem(Fern.ItemId) == Fern && Tank()->FindPlant(Fern.ItemId)->DryMassMg == Kept.DryMassMg);

	// Put without a spec (no longer a plant), the plant goes; removing the item takes it too.
	Simulation.PutScapeItem(TankId, Fern, nullptr);
	TestNull(TEXT("Put as hardscape, the item has no plant"), Tank()->FindPlant(Fern.ItemId));
	Simulation.PutScapeItem(TankId, Fern, &Spec);
	TestEqual(TEXT("Put as a plant again, it is a new plant"), Tank()->FindPlant(Fern.ItemId)->GetFullness(), Simulation.Tuning.NewPlantFullness, 1e-12);
	Simulation.RemoveScapeItem(TankId, Fern.ItemId);
	TestTrue(TEXT("Removing the item removes its plant"), Tank()->Plants.IsEmpty());

	// SetScape plants what is new, keeps what stays, and removes the rest.
	const FAquariaScapeItemState A = MakeItem(PlantDef);
	const FAquariaScapeItemState B = MakeItem(RockDef);
	const FAquariaScapeItemState C = MakeItem(PlantDef, 1.2);
	TMap<FName, FAquariaPlantSpec> Specs;
	Specs.Add(PlantDef, Spec);
	TestTrue(TEXT("A whole aquascape is set"), Simulation.SetScape(TankId, { A, B }, Specs, 0.9));
	TestTrue(TEXT("...its plant item planted at the given fullness, the rock not"), Tank()->Plants.Num() == 1 && FMath::IsNearlyEqual(Tank()->FindPlant(A.ItemId)->GetFullness(), 0.9) && !Tank()->FindPlant(B.ItemId));
	Simulation.RunSteps(600);
	const double AGrown = Tank()->FindPlant(A.ItemId)->DryMassMg;
	TestTrue(TEXT("Set again with A and a new plant C"), Simulation.SetScape(TankId, { A, C }, Specs, 0.9));
	TestTrue(TEXT("...A keeps its plant as grown, C is planted"), Tank()->Plants.Num() == 2 && Tank()->FindPlant(A.ItemId)->DryMassMg == AGrown && Tank()->FindPlant(C.ItemId));
	TestFalse(TEXT("A bad fullness for new plants is refused"), Simulation.SetScape(TankId, { A }, Specs, 0.0));
	TestTrue(TEXT("Set with no plant specs: nothing is a plant any more"), Simulation.SetScape(TankId, { A, C }, {}, 0.9) && Tank()->Plants.IsEmpty());

	// SyncPlants plants plant items without a plant and refreshes specs, keeping fullness.
	TestEqual(TEXT("Syncing plants both plant items"), Simulation.SyncPlants(TankId, Specs, 0.7), 2);
	TestEqual(TEXT("...at the given fullness"), Tank()->FindPlant(C.ItemId)->GetFullness(), 0.7, 1e-12);
	FAquariaPlantSpec Retuned = Spec;
	Retuned.FullDryMassMg = 3000.0;
	Specs[PlantDef] = Retuned;
	int32 Added = INDEX_NONE;
	TestEqual(TEXT("Syncing with retuned content changes both plants"), Simulation.SyncPlants(TankId, Specs, 0.7, {}, &Added), 2);
	TestEqual(TEXT("...adding none"), Added, 0);
	TestTrue(TEXT("...giving them the content's new spec, keeping the fullness"), Tank()->FindPlant(C.ItemId)->Spec == Retuned && FMath::IsNearlyEqual(Tank()->FindPlant(C.ItemId)->GetFullness(), 0.7, 1e-12));
	TestEqual(TEXT("Syncing again changes nothing"), Simulation.SyncPlants(TankId, Specs, 0.7), 0);
	TestEqual(TEXT("Plants whose content is missing are kept as they are"), Simulation.SyncPlants(TankId, {}, 0.7), 0);
	TestEqual(TEXT("...so both are still there"), Tank()->Plants.Num(), 2);
	const double RemovedBeforeSync = Tank()->Ledger.RemovedWithPlantsMgN;
	TestEqual(TEXT("Plants of content that is no longer a plant are removed"), Simulation.SyncPlants(TankId, {}, 0.7, { PlantDef }), 2);
	TestTrue(TEXT("...their nitrogen recorded as removed with plants"), Tank()->Plants.IsEmpty() && Tank()->Ledger.RemovedWithPlantsMgN > RemovedBeforeSync);
	TestEqual(TEXT("Synced as plants again, both are planted"), Simulation.SyncPlants(TankId, Specs, 0.7), 2);
	Specs[PlantDef] = Broken;
	TestEqual(TEXT("A bad spec is refused"), Simulation.SyncPlants(TankId, Specs, 0.7), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("...and an unknown tank"), Simulation.SyncPlants(FGuid::NewGuid(), {}, 0.7), static_cast<int32>(INDEX_NONE));

	// Trimming through the simulation.
	TestEqual(TEXT("Nothing to trim on plants below the target"), Simulation.TrimAllPlants(TankId), 0);
	Simulation.RunSteps(30 * 1440);
	const int32 Trimmed = Simulation.TrimAllPlants(TankId);
	TestTrue(TEXT("After a month of growth both plants are trimmed"), Trimmed == 2 && Tank()->Ledger.RemovedByTrimmingMgN > 0.0);
	TestEqual(TEXT("Trimming an item with no plant is refused"), Simulation.TrimPlant(TankId, B.ItemId), static_cast<double>(INDEX_NONE));
	TestEqual(TEXT("...and trimming an unknown tank"), Simulation.TrimAllPlants(FGuid::NewGuid()), static_cast<int32>(INDEX_NONE));

	TestEqual(TEXT("Nitrogen balanced through every edit"), Imbalance(*Tank(), SystemStart, NetStart), 0.0, 1e-6);
	TArray<FString> Errors;
	TestTrue(TEXT("The state is valid throughout"), AquariaStateValidation::ValidateTank(*Tank(), Errors));
	TestEqual(TEXT("No value needed correcting"), Tank()->InvalidValueCorrections, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantValidationTest, "Aquaria.Sim.Plants.Validation", AquariaSimTest::Flags)

bool FAquariaPlantValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPlantTest;
	FAquariaTankState Good = MakeBareTank(1.0, 0.0);
	const FGuid PlantId = AddPlantItem(Good, MakePlantSpec(), 1.0);
	TArray<FString> Errors;
	TestTrue(TEXT("A planted tank is valid"), AquariaStateValidation::ValidateTank(Good, Errors));

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FAquariaTankState&)> Break;
		const TCHAR* Expected;
	};
	const TArray<FCase> Cases = {
		{ TEXT("plant of no item"), [](FAquariaTankState& Tank) { Tank.Plants[0].ItemId = FGuid::NewGuid(); }, TEXT("belongs to no aquascape item") },
		{ TEXT("plant without an id"), [](FAquariaTankState& Tank) { Tank.Plants[0].ItemId.Invalidate(); }, TEXT("ItemId is missing") },
		{ TEXT("two plants on one item"), [](FAquariaTankState& Tank) { const FAquariaPlantState Copy = Tank.Plants[0]; Tank.Plants.Add(Copy); }, TEXT("used more than once") },
		{ TEXT("negative mass"), [](FAquariaTankState& Tank) { Tank.Plants[0].DryMassMg = -1.0; }, TEXT("DryMassMg must be a number of at least 0") },
		{ TEXT("no full size"), [](FAquariaTankState& Tank) { Tank.Plants[0].FullDryMassMg = 0.0; }, TEXT("FullDryMassMg must be greater than 0") },
		{ TEXT("absurd size"), [](FAquariaTankState& Tank) { Tank.Plants[0].DryMassMg = 100.0 * Tank.Plants[0].FullDryMassMg; }, TEXT("times its full-grown size") },
		{ TEXT("bad spec"), [](FAquariaTankState& Tank) { Tank.Plants[0].Spec.NitrogenFraction = 0.0; }, TEXT("NitrogenFraction must be greater than 0") },
		{ TEXT("negative ledger entry"), [](FAquariaTankState& Tank) { Tank.Ledger.RemovedByTrimmingMgN = -2.0; }, TEXT("RemovedByTrimmingMgN must be a number of at least 0") },
	};
	for (const FCase& Case : Cases)
	{
		FAquariaTankState Broken = Good;
		Case.Break(Broken);
		Errors.Reset();
		const bool bValid = AquariaStateValidation::ValidateTank(Broken, Errors);
		TestTrue(FString::Printf(TEXT("Refused: %s (got: %s)"), Case.Name, *FString::Join(Errors, TEXT(" | "))),
			!bValid && Errors.ContainsByPredicate([&Case](const FString& Error) { return Error.Contains(Case.Expected); }));
	}
	TestNotNull(TEXT("The plant is found by its item"), Good.FindPlant(PlantId));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
