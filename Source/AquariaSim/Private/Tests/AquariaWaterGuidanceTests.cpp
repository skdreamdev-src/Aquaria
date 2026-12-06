#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaSimUnits.h"
#include "AquariaSimulation.h"
#include "AquariaWaterGuidance.h"
#include <limits>

namespace AquariaGuidanceTest
{
	/** Sets the water's dissolved compounds from test-kit readings (mg/L as NH3, NO2, NO3). */
	void SetReadings(FAquariaWaterState& Water, double AmmoniaNH3, double NitriteNO2, double NitrateNO3)
	{
		Water.AmmoniaMgN = AmmoniaNH3 / AquariaUnits::NitrogenToAmmoniaNH3 * Water.VolumeL;
		Water.NitriteMgN = NitriteNO2 / AquariaUnits::NitrogenToNitriteNO2 * Water.VolumeL;
		Water.NitrateMgN = NitrateNO3 / AquariaUnits::NitrogenToNitrateNO3 * Water.VolumeL;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaGuidanceRatingTest, "Aquaria.Sim.Guidance.Rating", AquariaSimTest::Flags)

bool FAquariaGuidanceRatingTest::RunTest(const FString& Parameters)
{
	using G = FAquariaWaterGuidance;
	const double NaN = std::numeric_limits<double>::quiet_NaN();

	TestTrue(TEXT("Below caution is safe"), G::RateAbove(0.24, 0.25, 1.0) == EAquariaWaterBand::Safe);
	TestTrue(TEXT("At caution is caution"), G::RateAbove(0.25, 0.25, 1.0) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("At danger is danger"), G::RateAbove(1.0, 0.25, 1.0) == EAquariaWaterBand::Danger);
	TestTrue(TEXT("A non-number cannot be judged"), G::RateAbove(NaN, 0.25, 1.0) == EAquariaWaterBand::Unknown);

	TestTrue(TEXT("Oxygen at caution is safe"), G::RateBelow(5.0, 5.0, 3.0) == EAquariaWaterBand::Safe);
	TestTrue(TEXT("Oxygen just below caution is caution"), G::RateBelow(4.99, 5.0, 3.0) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Oxygen at danger is still caution"), G::RateBelow(3.0, 5.0, 3.0) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Oxygen below danger is danger"), G::RateBelow(2.99, 5.0, 3.0) == EAquariaWaterBand::Danger);

	const FAquariaToleranceRange Range(22.0, 28.0, 25.0);
	TestTrue(TEXT("Inside the range is safe (bounds included)"), G::RateInRange(22.0, Range, 2.0) == EAquariaWaterBand::Safe && G::RateInRange(28.0, Range, 2.0) == EAquariaWaterBand::Safe);
	TestTrue(TEXT("Within the margin below is caution"), G::RateInRange(20.0, Range, 2.0) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Within the margin above is caution"), G::RateInRange(30.0, Range, 2.0) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Beyond the margin is danger"), G::RateInRange(30.01, Range, 2.0) == EAquariaWaterBand::Danger && G::RateInRange(19.99, Range, 2.0) == EAquariaWaterBand::Danger);
	TestTrue(TEXT("An invalid range cannot judge"), G::RateInRange(25.0, FAquariaToleranceRange(28.0, 22.0, 25.0), 2.0) == EAquariaWaterBand::Unknown);
	TestTrue(TEXT("A negative margin counts as none"), G::RateInRange(28.5, Range, -1.0) == EAquariaWaterBand::Danger);

	TestTrue(TEXT("Danger is worse than caution"), G::Worst(EAquariaWaterBand::Caution, EAquariaWaterBand::Danger) == EAquariaWaterBand::Danger);
	TestTrue(TEXT("Caution is worse than safe"), G::Worst(EAquariaWaterBand::Caution, EAquariaWaterBand::Safe) == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Safe is worse than unknown (unknown is the absence of a verdict)"), G::Worst(EAquariaWaterBand::Unknown, EAquariaWaterBand::Safe) == EAquariaWaterBand::Safe);

	TArray<FString> Errors;
	TestTrue(TEXT("The default guidance is valid"), FAquariaWaterGuidance().Validate(Errors));
	TestEqual(TEXT("...with no errors"), Errors.Num(), 0);

	FAquariaWaterGuidance Bad;
	Bad.AmmoniaDangerMgPerL = 0.1;          // below its caution threshold
	Bad.OxygenDangerMgPerL = 6.0;           // above its caution threshold (lower is worse)
	Bad.NitriteCautionMgPerL = NaN;
	Bad.NitrateCautionMgPerL = -1.0;
	Bad.TemperatureMarginC = -1.0;
	Bad.DefaultPh = FAquariaToleranceRange(8.0, 6.5, 7.0);
	Bad.ClarityHazyPercent = 120.0;
	Bad.KhDangerDkh = 0.6;                  // above its caution threshold (lower is worse)
	Errors.Reset();
	TestFalse(TEXT("Broken guidance is refused"), Bad.Validate(Errors));
	TestEqual(TEXT("One message per problem"), Errors.Num(), 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaGuidanceAssessmentTest, "Aquaria.Sim.Guidance.Assessment", AquariaSimTest::Flags)

bool FAquariaGuidanceAssessmentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaGuidanceTest;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;

	FAquariaTankState Tank = AquariaSimTest::MakeTank(100.0);
	FAquariaWaterState& Water = Tank.Water;
	Water.TemperatureC = 25.0;
	Water.Ph = 7.0;
	Water.DissolvedOxygenMg = 8.0 * Water.VolumeL;
	SetReadings(Water, 0.0, 0.0, 5.0);

	FAquariaWaterAssessment A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("Clean water is safe"), A.Chemistry == EAquariaWaterBand::Safe);
	TestTrue(TEXT("...and clear"), A.Clarity == EAquariaWaterBand::Safe);

	SetReadings(Water, 1.5, 0.3, 50.0);
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("Ammonia at 1.5 mg/L is danger"), A.Ammonia == EAquariaWaterBand::Danger);
	TestTrue(TEXT("Nitrite at 0.3 mg/L is caution"), A.Nitrite == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Nitrate at 50 mg/L is caution"), A.Nitrate == EAquariaWaterBand::Caution);
	TestTrue(TEXT("The worst reading decides"), A.Chemistry == EAquariaWaterBand::Danger);

	// Clarity is appearance: it never changes the chemical verdict.
	SetReadings(Water, 0.0, 0.0, 5.0);
	Water.SuspendedInertMg = 20.0 * Water.VolumeL;
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("Cloudy water looks hazy"), A.Clarity == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Cloudy but clean water is still chemically safe"), A.Chemistry == EAquariaWaterBand::Safe);
	Water.SuspendedInertMg = 0.0;

	Water.DissolvedOxygenMg = 2.0 * Water.VolumeL;
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("Oxygen at 2 mg/L is danger"), A.Oxygen == EAquariaWaterBand::Danger && A.Chemistry == EAquariaWaterBand::Danger);
	Water.DissolvedOxygenMg = 8.0 * Water.VolumeL;

	// KH (M10): no harm itself, but the buffer against a pH crash.
	TestTrue(TEXT("2 dKH is a safe buffer"), A.Kh == EAquariaWaterBand::Safe);
	AquariaCarbonate::SetKhAndPh(Water, 0.4, 7.0);
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("0.4 dKH is caution, and so is the verdict"), A.Kh == EAquariaWaterBand::Caution && A.Chemistry == EAquariaWaterBand::Caution);
	AquariaCarbonate::SetKhAndPh(Water, 0.2, 7.0);
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("0.2 dKH is danger: the pH can crash any day"), A.Kh == EAquariaWaterBand::Danger && A.Chemistry == EAquariaWaterBand::Danger);
	TestEqual(TEXT("A test kit reads the KH as it is"), FAquariaWaterGuidance::GetTestKitKhDkh(Water), 0.2, 1e-12);
	Water.AlkalinityMgCaCO3 = -0.05 * AquariaUnits::MgCaCO3PerLPerDkh * Water.VolumeL;
	TestEqual(TEXT("...and acid water's slightly negative alkalinity as 0"), FAquariaWaterGuidance::GetTestKitKhDkh(Water), 0.0);
	Water.AlkalinityMgCaCO3 = std::numeric_limits<double>::quiet_NaN();
	TestTrue(TEXT("...and a broken value stays broken (not a reassuring 0)"), FMath::IsNaN(FAquariaWaterGuidance::GetTestKitKhDkh(Water)));
	AquariaCarbonate::SetKhAndPh(Water, AquariaSimTest::KhDkh, 7.0);

	// Temperature and pH: the species decide, the worst species wins; with none, the defaults.
	FAquariaSpeciesSimSpec Warm;
	Warm.TemperatureC = FAquariaToleranceRange(26.0, 30.0, 28.0);
	FAquariaSpeciesSimSpec Cool;
	Cool.TemperatureC = FAquariaToleranceRange(18.0, 24.0, 21.0);
	Water.TemperatureC = 25.0;
	const FAquariaSpeciesSimSpec* Both[] = { &Warm, nullptr, &Cool };
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, Both);
	TestTrue(TEXT("25 °C is just outside both ranges: caution (null species skipped)"), A.Temperature == EAquariaWaterBand::Caution);
	Water.TemperatureC = 29.0;
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, Both);
	TestTrue(TEXT("29 °C suits the warm species but is 5 °C too warm for the cool one: danger"), A.Temperature == EAquariaWaterBand::Danger);
	const FAquariaSpeciesSimSpec* OnlyWarm[] = { &Warm };
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, OnlyWarm);
	TestTrue(TEXT("29 °C suits the warm species alone"), A.Temperature == EAquariaWaterBand::Safe);
	const FAquariaSpeciesSimSpec* OnlyNull[] = { nullptr };
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, OnlyNull);
	TestTrue(TEXT("Only null species: the default range (22-28 °C) applies, 29 °C is caution"), A.Temperature == EAquariaWaterBand::Caution);

	// A reading that cannot be judged makes the verdict unknown, unless another reading is a concern.
	Water.TemperatureC = std::numeric_limits<double>::quiet_NaN();
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("An unknown temperature leaves the verdict unknown"), A.Chemistry == EAquariaWaterBand::Unknown);
	SetReadings(Water, 2.0, 0.0, 5.0);
	A = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, {});
	TestTrue(TEXT("...but a dangerous reading still shows as danger"), A.Chemistry == EAquariaWaterBand::Danger);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHostMaintenanceTest, "Aquaria.Sim.Host.MaintenanceActions", AquariaSimTest::Flags)

bool FAquariaHostMaintenanceTest::RunTest(const FString& Parameters)
{
	AddExpectedMessagePlain(TEXT("is not registered"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("is not a fraction within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 4);
	AddExpectedMessagePlain(TEXT("not found in tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	FAquariaSimulation Simulation;
	FAquariaTankState Initial = AquariaSimTest::MakeTankWithFilter();
	Initial.Water.SuspendedInertMg = 400.0;
	Initial.Water.NitrateMgN = 100.0;
	FAquariaMediaSlotState& Sponge = Initial.Filters[0].MediaSlots[AquariaSimTest::SpongeSlot];
	Sponge.DebrisInertMg = 1000.0;
	Sponge.AobMaturity = 0.8;
	Sponge.NobMaturity = 0.6;
	const FGuid TankId = Initial.TankId;
	const FGuid FilterId = Initial.Filters[0].FilterId;
	const FGuid SpongeId = Sponge.SlotId;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));
	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	if (!TestNotNull(TEXT("The tank is found"), Tank))
	{
		return false;
	}

	// Water changes.
	TestFalse(TEXT("An unknown tank is refused"), Simulation.ChangeTankWater(FGuid(1, 2, 3, 4), 0.5));
	for (const double Bad : { 0.0, -0.25, 1.5, NaN })
	{
		TestFalse(FString::Printf(TEXT("Fraction %g is refused"), Bad), Simulation.ChangeTankWater(TankId, Bad));
	}
	TestEqual(TEXT("Refused changes leave the nitrate"), Tank->Water.NitrateMgN, 100.0, 0.0);
	TestTrue(TEXT("A 25% change works"), Simulation.ChangeTankWater(TankId, 0.25));
	TestEqual(TEXT("It removes 25% of the nitrate (source water has none)"), Tank->Water.NitrateMgN, 75.0, 1e-9);
	TestEqual(TEXT("...and 25% of the suspended particles"), Tank->Water.SuspendedInertMg, 300.0, 1e-9);
	TestTrue(TEXT("A full change is allowed"), Simulation.ChangeTankWater(TankId, 1.0));
	TestEqual(TEXT("A full change removes all nitrate"), Tank->Water.NitrateMgN, 0.0, 1e-12);

	// Media cleaning.
	TestFalse(TEXT("Cleaning in an unknown tank is refused"), Simulation.CleanTankMedia(FGuid(1, 2, 3, 4), FilterId, SpongeId, EAquariaMediaCleaning::Replace));
	TestFalse(TEXT("Cleaning an unknown filter is refused"), Simulation.CleanTankMedia(TankId, FGuid(5, 6, 7, 8), SpongeId, EAquariaMediaCleaning::Replace));
	TestFalse(TEXT("Cleaning an unknown medium is refused"), Simulation.CleanTankMedia(TankId, FilterId, FGuid(5, 6, 7, 8), EAquariaMediaCleaning::Replace));
	const FAquariaMediaSlotState& Slot = Tank->Filters[0].MediaSlots[AquariaSimTest::SpongeSlot];
	TestEqual(TEXT("Refused cleanings leave the debris"), Slot.DebrisInertMg, 1000.0, 0.0);
	FAquariaSimTuning Tuning;
	TestTrue(TEXT("A gentle rinse works"), Simulation.CleanTankMedia(TankId, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater));
	TestEqual(TEXT("It removes the tuned share of debris"), Slot.DebrisInertMg, 1000.0 * (1.0 - Tuning.GentleRinseDebrisRemoved), 1e-9);
	TestEqual(TEXT("...and loses the tuned share of bacteria"), Slot.AobMaturity, 0.8 * (1.0 - Tuning.GentleRinseBacteriaLoss), 1e-9);

	// Per-group maturity for display: capacity-weighted, the weaker group is the overall maturity.
	FAquariaFilterState Filter = Tank->Filters[0];
	for (FAquariaMediaSlotState& Media : Filter.MediaSlots)
	{
		Media.AobMaturity = 0.0;
		Media.NobMaturity = 0.0;
	}
	Filter.MediaSlots[AquariaSimTest::SpongeSlot].AobMaturity = 1.0;    // 15 of 135 mg N/day capacity
	Filter.MediaSlots[AquariaSimTest::RingsSlot].AobMaturity = 0.5;     // 120 of 135
	Filter.MediaSlots[AquariaSimTest::RingsSlot].NobMaturity = 0.25;
	double Aob = -1.0;
	double Nob = -1.0;
	FAquariaFiltration::GetBacterialMaturity(Filter, Aob, Nob);
	TestEqual(TEXT("Ammonia oxidizers are weighted by capacity"), Aob, (15.0 * 1.0 + 120.0 * 0.5) / 135.0, 1e-12);
	TestEqual(TEXT("Nitrite oxidizers are weighted by capacity"), Nob, 120.0 * 0.25 / 135.0, 1e-12);
	TestEqual(TEXT("The overall maturity is the weaker group"), FAquariaFiltration::GetBiologicalMaturity(Filter), Nob, 1e-12);
	Filter.MediaSlots.Reset();
	FAquariaFiltration::GetBacterialMaturity(Filter, Aob, Nob);
	TestTrue(TEXT("Without bio capacity both groups are 0"), Aob == 0.0 && Nob == 0.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
