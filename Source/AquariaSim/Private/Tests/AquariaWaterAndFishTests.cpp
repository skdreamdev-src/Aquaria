// Water changes, units, oxygen, feeding and tuning validation.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWaterChangeTest, "Aquaria.Sim.Water.WaterChangeDilutes", AquariaSimTest::Flags)

bool FAquariaWaterChangeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank();
	FAquariaWaterState& Water = Tank.Water;
	Water.AmmoniaMgN = 10.0;
	Water.NitriteMgN = 20.0;
	Water.NitrateMgN = 100.0;
	Water.SuspendedDegradableMg = 70.0;
	Water.SuspendedInertMg = 30.0;
	Water.SuspendedOrganicNMgN = 5.0;
	const double SaturationMg = AquariaUnits::OxygenSaturationMgPerL(Water.TemperatureC) * Water.VolumeL;
	Water.DissolvedOxygenMg = 0.5 * SaturationMg;
	const double NitrogenBefore = Water.GetNitrogenMgN();

	FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.25);

	TestEqual(TEXT("Ammonia diluted by 25%"), Water.AmmoniaMgN, 7.5, 1e-12);
	TestEqual(TEXT("Nitrite diluted by 25%"), Water.NitriteMgN, 15.0, 1e-12);
	TestEqual(TEXT("Nitrate diluted by 25% (nitrate-free source water)"), Water.NitrateMgN, 75.0, 1e-12);
	TestEqual(TEXT("Suspended solids diluted by 25%"), Water.GetSuspendedSolidsMg(), 75.0, 1e-12);
	TestEqual(TEXT("Suspended organic N diluted by 25%"), Water.SuspendedOrganicNMgN, 3.75, 1e-12);
	TestEqual(TEXT("Removed nitrogen is recorded"), Tank.Ledger.RemovedByWaterChangeMgN, 0.25 * NitrogenBefore, 1e-9);
	TestEqual(TEXT("Fresh water is oxygen-saturated"), Water.DissolvedOxygenMg, 0.75 * 0.5 * SaturationMg + 0.25 * SaturationMg, 1e-9);

	Tuning.SourceWaterNitrateMgNPerL = 2.0;
	FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.25);
	TestEqual(TEXT("Source water nitrate is added (75 x 0.75 + 2 mg N/L x 62.5 L)"), Water.NitrateMgN, 75.0 * 0.75 + 125.0, 1e-9);
	TestEqual(TEXT("Source water nitrogen is recorded"), Tank.Ledger.AddedBySourceWaterMgN, 125.0, 1e-9);

	FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 1.5);
	TestEqual(TEXT("Fractions above 1 are treated as a full change"), Water.AmmoniaMgN, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnitsTest, "Aquaria.Sim.Water.UnitConversions", AquariaSimTest::Flags)

bool FAquariaUnitsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnits;
	TestEqual(TEXT("1 mg N/L of total ammonia = 1.216 mg/L as NH3"), NitrogenToAmmoniaNH3, 1.2159, 1e-3);
	TestEqual(TEXT("1 mg N/L of nitrite = 3.285 mg/L as NO2"), NitrogenToNitriteNO2, 3.2845, 1e-3);
	TestEqual(TEXT("1 mg N/L of nitrate = 4.427 mg/L as NO3"), NitrogenToNitrateNO3, 4.4266, 1e-3);

	const double Saturation25 = OxygenSaturationMgPerL(25.0);
	TestTrue(FString::Printf(TEXT("Oxygen saturation at 25 C (%.2f mg/L) is about 8.2 mg/L"), Saturation25), Saturation25 > 8.0 && Saturation25 < 8.4);
	TestTrue(TEXT("Warm water holds less oxygen"), OxygenSaturationMgPerL(30.0) < OxygenSaturationMgPerL(20.0));
	TestEqual(TEXT("Temperatures below 0 C are clamped"), OxygenSaturationMgPerL(-10.0), OxygenSaturationMgPerL(0.0), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaOxygenRecoveryTest, "Aquaria.Sim.Water.OxygenRecoversFasterWithFlow", AquariaSimTest::Flags)

bool FAquariaOxygenRecoveryTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState WithFlow = MakeTankWithFilter();
	WithFlow.Water.DissolvedOxygenMg = 0.0;
	FAquariaTankState Still = WithFlow;
	Still.Filters[0].bPowered = false;

	RunFor(WithFlow, Tuning, 6.0 * Hour);
	RunFor(Still, Tuning, 6.0 * Hour);

	const double Saturation = AquariaUnits::OxygenSaturationMgPerL(25.0);
	TestTrue(TEXT("Oxygen recovers in still water"), Still.Water.GetDissolvedOxygenMgPerL() > 0.0);
	TestTrue(TEXT("Filter flow (surface agitation) speeds oxygen recovery"), WithFlow.Water.GetDissolvedOxygenMgPerL() > Still.Water.GetDissolvedOxygenMgPerL());
	TestTrue(TEXT("Oxygen never exceeds saturation when recovering"), WithFlow.Water.GetDissolvedOxygenMgPerL() <= Saturation + 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeedingTest, "Aquaria.Sim.Fish.FeedingChangesHungerAndWaste", AquariaSimTest::Flags)

bool FAquariaFeedingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank();
	AddFishSchool(Tank, 10, 2.0, 1.0); // each fish can eat 40 mg when fully hungry: 400 mg total

	const double Eaten = FAquariaTankSimulator::Feed(Tank, Tuning, 200.0);
	TestEqual(TEXT("Hungry fish eat a modest feeding completely"), Eaten, 200.0, 1e-9);
	TestEqual(TEXT("Hunger drops by the share of the ration eaten"), Tank.Fish[0].Hunger, 0.5, 1e-9);
	TestTrue(TEXT("Eaten food creates pending ammonia excretion"), Tank.Fish[0].PendingExcretionMgN > 0.0);
	TestEqual(TEXT("Feces become suspended particulates"), Tank.Water.GetSuspendedSolidsMg(), 200.0 * Tuning.FecesDryMassFraction, 1e-9);
	TestEqual(TEXT("Food nitrogen is recorded"), Tank.Ledger.AddedAsFoodMgN, 200.0 * Tuning.FoodNitrogenFraction, 1e-12);
	TestEqual(TEXT("Retained nitrogen is recorded"), Tank.Ledger.RetainedByFishMgN, 200.0 * Tuning.FoodNitrogenFraction * Tuning.AssimilatedNitrogenFraction, 1e-9);

	const double SolidsBefore = Tank.Water.GetSuspendedSolidsMg();
	const double EatenWhenOverfed = FAquariaTankSimulator::Feed(Tank, Tuning, 1000.0);
	TestEqual(TEXT("Fish eat only what their appetite allows"), EatenWhenOverfed, 200.0, 1e-9);
	TestTrue(TEXT("Overfeeding leaves uneaten food as particulates"), Tank.Water.GetSuspendedSolidsMg() >= SolidsBefore + 800.0);
	TestEqual(TEXT("Fed fish are no longer hungry"), Tank.Fish[0].Hunger, 0.0, 1e-9);

	RunFor(Tank, Tuning, Day);
	TestTrue(TEXT("Excretion and decomposing food raise ammonia"), Tank.Water.AmmoniaMgN > 0.0);
	TestTrue(TEXT("Fish grow hungry again over a day"), Tank.Fish[0].Hunger > 0.9);

	FAquariaTankState Empty = MakeTank();
	TestEqual(TEXT("With no fish, nothing is eaten"), FAquariaTankSimulator::Feed(Empty, Tuning, 100.0), 0.0, 0.0);
	TestEqual(TEXT("Negative food is ignored"), FAquariaTankSimulator::Feed(Empty, Tuning, -5.0), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTuningValidationTest, "Aquaria.Sim.Tuning.Validation", AquariaSimTest::Flags)

bool FAquariaTuningValidationTest::RunTest(const FString& Parameters)
{
	TArray<FString> Errors;
	TestTrue(TEXT("Default tuning is valid"), FAquariaSimTuning().Validate(Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}

	FAquariaSimTuning Broken;
	Broken.AssimilatedNitrogenFraction = 0.8;
	Broken.FecalNitrogenFraction = 0.5;
	Broken.CloggedCaptureEfficiencyLoss = 1.5;
	Broken.AmmoniaHalfSaturationMgNPerL = 0.0;
	TArray<FString> BrokenErrors;
	TestFalse(TEXT("Invalid tuning is rejected"), Broken.Validate(BrokenErrors));
	TestEqual(TEXT("Each problem is reported"), BrokenErrors.Num(), 3);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
