// Carbonate chemistry (M10): carbonate hardness (KH), CO2 and the pH they set.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimulation.h"
#include <limits>

namespace AquariaCarbonateTest
{
	using namespace AquariaSimTest;

	double MgPerLForDkh(double Dkh) { return Dkh * AquariaUnits::MgCaCO3PerLPerDkh; }

	/** The water's pH matches its alkalinity and carbon (the simulation keeps it so). */
	bool IsPhSettled(const FAquariaWaterState& Water) { return FMath::Abs(Water.Ph - AquariaCarbonate::GetEquilibriumPh(Water)) <= 1e-12; }

	/** No algae and no fish harm, so a test sees only the processes it looks at. */
	FAquariaSimTuning Isolated() { return WithoutFishHarm(WithoutAlgae()); }

	/** The nitrogen cycle's protons in a report, mg as CaCO3, when plants are the only ones taking up nitrogen (no algae). */
	double AlkalinityFromNitrogen(const FAquariaStepReport& Report)
	{
		return AquariaUnits::AlkalinityPerNitrogen * (Report.AmmoniaExcretedMgN + Report.AmmoniaFromDecayMgN - 2.0 * Report.AmmoniaOxidizedMgN
			- Report.PlantAmmoniaUptakeMgN + Report.PlantNitrateUptakeMgN - Report.AlgaeAmmoniaUptakeMgN + Report.AlgaeNitrateUptakeMgN);
	}

	/** Game time of an hour of the day on a day (the game starts at 09:00 on day 0). */
	double TimeOfDay(int32 DayIndex, double HourOfDay)
	{
		return DayIndex * Day + (HourOfDay - AquariaUnits::StartHourOfDay) * Hour;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateEquilibriaTest, "Aquaria.Sim.Carbonate.Equilibria", AquariaSimTest::Flags)

bool FAquariaCarbonateEquilibriaTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	const AquariaCarbonate::FConstants K = AquariaCarbonate::GetConstants(25.0);
	TestEqual(TEXT("pK1 at 25 degC is 6.35"), -FMath::LogX(10.0, K.K1), 6.35, 0.01);
	TestEqual(TEXT("pK2 at 25 degC is 10.33"), -FMath::LogX(10.0, K.K2), 10.33, 0.01);
	TestEqual(TEXT("pKw at 25 degC is 14.0"), -FMath::LogX(10.0, K.Kw), 14.0, 0.01);
	TestEqual(TEXT("Henry's constant of CO2 at 25 degC is 0.034 mol/(L atm)"), K.Henry, 0.034, 0.0005);
	const AquariaCarbonate::FConstants Warm = AquariaCarbonate::GetConstants(30.0);
	TestTrue(TEXT("In warmer water carbonic acid is a little stronger and CO2 less soluble"), Warm.K1 > K.K1 && Warm.Henry < K.Henry);

	TestEqual(TEXT("Pure water is neutral"), AquariaCarbonate::SolvePh(0.0, 0.0, 25.0), 7.0, 0.01);
	const double AirCO2 = AquariaCarbonate::AirEquilibriumMgPerL(25.0, 420.0);
	TestEqual(TEXT("Water at equilibrium with outdoor air holds about 0.6 mg/L of CO2"), AirCO2, 0.63, 0.03);
	TestEqual(TEXT("...which, without alkalinity, gives rain's pH of 5.6"), AquariaCarbonate::SolvePh(0.0, AirCO2, 25.0), 5.6, 0.05);
	TestEqual(TEXT("A textbook water: 2 meq/L of alkalinity and 2.2 mmol/L of carbon is at pH 7.35"),
		AquariaCarbonate::SolvePh(2.0 * AquariaUnits::MgCaCO3PerMilliequivalent, 2.2 * AquariaUnits::MolarMassCO2, 25.0), 7.35, 0.02);
	TestTrue(TEXT("Colder water holds more CO2 from the air"), AquariaCarbonate::AirEquilibriumMgPerL(15.0, 420.0) > AirCO2);

	// The carbon that gives a pH gives that pH back.
	for (const double Kh : { 0.5, 2.0, 8.0 })
	{
		for (const double TargetPh : { 6.0, 7.0, 8.0 })
		{
			const double Carbon = AquariaCarbonate::InorganicCarbonForPh(MgPerLForDkh(Kh), TargetPh, 25.0);
			TestEqual(FString::Printf(TEXT("KH %g at pH %g round-trips"), Kh, TargetPh), AquariaCarbonate::SolvePh(MgPerLForDkh(Kh), Carbon, 25.0), TargetPh, 1e-9);
		}
	}
	const double TwoDkh = MgPerLForDkh(2.0);
	TestTrue(TEXT("More KH at the same carbon: a higher pH"), AquariaCarbonate::SolvePh(MgPerLForDkh(4.0), 60.0, 25.0) > AquariaCarbonate::SolvePh(TwoDkh, 60.0, 25.0));
	TestTrue(TEXT("More carbon (CO2) at the same KH: a lower pH"), AquariaCarbonate::SolvePh(TwoDkh, 80.0, 25.0) < AquariaCarbonate::SolvePh(TwoDkh, 60.0, 25.0));
	TestTrue(TEXT("Water holding strong acid (alkalinity below 0) is acid"), AquariaCarbonate::SolvePh(-5.0, 1.0, 25.0) < 5.0);
	TestEqual(TEXT("Water without KH cannot be at pH 8: no amount of carbon gives it"), AquariaCarbonate::InorganicCarbonForPh(0.0, 8.0, 25.0), 0.0);
	TestEqual(TEXT("At pH = pK1 half the carbon is free CO2"), AquariaCarbonate::FreeCarbonDioxideShare(-FMath::LogX(10.0, K.K1), 25.0), 0.5, 0.001);
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const double Broken = AquariaCarbonate::SolvePh(NaN, NaN, NaN);
	TestTrue(TEXT("Not-a-number inputs still give a usable pH"), FMath::IsFinite(Broken) && Broken >= 0.0 && Broken <= 14.0);

	FAquariaWaterState Water;
	Water.VolumeL = 200.0;
	AquariaCarbonate::SetKhAndPh(Water, 3.0, 7.2);
	TestEqual(TEXT("Filled water holds the KH asked for"), Water.GetKhDkh(), 3.0, 1e-12);
	TestEqual(TEXT("...at the pH asked for"), Water.Ph, 7.2, 1e-9);
	TestEqual(TEXT("...and its free CO2 is what that pH and KH mean (6.7 mg/L)"), AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Water), 6.7, 0.1);
	AquariaCarbonate::SetKhAndPh(Water, 0.0, 8.0);
	TestEqual(TEXT("Water without KH asked to be at pH 8 is neutral instead"), Water.Ph, 7.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateBalanceTest, "Aquaria.Sim.Carbonate.ProtonAndCarbonBalance", AquariaSimTest::Flags)

bool FAquariaCarbonateBalanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	// A stocked, planted tank fed daily, with no water changes. Every day the alkalinity changes by
	// what the report says and by exactly the nitrogen cycle's protons (excretion, decay,
	// nitrification, and plant and algae uptake of ammonium and nitrate), and the inorganic carbon by
	// respiration, photosynthesis and surface exchange.
	for (const bool bAlgae : { false, true })
	{
		const FAquariaSimTuning Tuning = bAlgae ? WithoutFishHarm() : Isolated();
		FAquariaTankState Tank = MakeTankWithFilter();
		SetMaturity(Tank, 1.0, 1.0);
		AddFishSchool(Tank, 10, 2.0, 1.0);
		AddPlantItem(Tank, MakePlantSpec(), 0.6);
		AddPlantItem(Tank, MakePlantSpec(800.0, 0.15), 0.5);
		double WorstAlkalinity = 0.0;
		double WorstNitrogenCycle = 0.0;
		double WorstAlgaeSplit = 0.0;
		double WorstCarbon = 0.0;
		bool bPhSettled = true;
		FAquariaStepReport Total;
		for (int32 DayIndex = 0; DayIndex < 10; ++DayIndex)
		{
			FAquariaTankSimulator::Feed(Tank, Tuning, DayIndex % 4 == 3 ? 1200.0 : 400.0);
			const FAquariaWaterState Before = Tank.Water;
			const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
			Total.Accumulate(Report);
			const double AlkalinityChange = Tank.Water.AlkalinityMgCaCO3 - Before.AlkalinityMgCaCO3;
			WorstAlkalinity = FMath::Max(WorstAlkalinity, FMath::Abs(AlkalinityChange - Report.AlkalinityChangeMg));
			WorstNitrogenCycle = FMath::Max(WorstNitrogenCycle, FMath::Abs(AlkalinityChange - AlkalinityFromNitrogen(Report)));
			WorstAlgaeSplit = FMath::Max(WorstAlgaeSplit, FMath::Abs(Report.AlgaeAmmoniaUptakeMgN + Report.AlgaeNitrateUptakeMgN - Report.AlgaeNitrogenUptakeMgN));
			const double CarbonChange = Tank.Water.InorganicCarbonMgCO2 - Before.InorganicCarbonMgCO2;
			WorstCarbon = FMath::Max(WorstCarbon, FMath::Abs(CarbonChange - (Report.CarbonDioxideRespiredMg - Report.CarbonDioxideFixedMg + Report.CarbonDioxideExchangedMg)));
			bPhSettled = bPhSettled && IsPhSettled(Tank.Water);
		}
		const TCHAR* Case = bAlgae ? TEXT("With algae") : TEXT("Without algae");
		AddInfo(FString::Printf(TEXT("%s, 10 days: KH %.2f, pH %.2f, alkalinity %+.0f mg (worst daily mismatch %.2g mg against the report, %.2g mg against the nitrogen cycle; algae took up %.1f mg N), CO2 respired %.0f mg, fixed %.0f mg, exchanged %+.0f mg (worst %.2g mg)"),
			Case, Tank.Water.GetKhDkh(), Tank.Water.Ph, Total.AlkalinityChangeMg, WorstAlkalinity, WorstNitrogenCycle, Total.AlgaeNitrogenUptakeMgN,
			Total.CarbonDioxideRespiredMg, Total.CarbonDioxideFixedMg, Total.CarbonDioxideExchangedMg, WorstCarbon));
		TestTrue(FString::Printf(TEXT("%s: every process moved"), Case), Total.AmmoniaOxidizedMgN > 0.0 && Total.PlantNitrateUptakeMgN + Total.PlantAmmoniaUptakeMgN > 0.0
			&& Total.CarbonDioxideRespiredMg > 0.0 && Total.CarbonDioxideFixedMg > 0.0 && Total.CarbonDioxideExchangedMg != 0.0);
		TestTrue(FString::Printf(TEXT("%s: the alkalinity changed as reported, every day"), Case), WorstAlkalinity <= 1e-6);
		TestTrue(FString::Printf(TEXT("%s: the inorganic carbon changed as reported, every day"), Case), WorstCarbon <= 1e-6);
		TestTrue(FString::Printf(TEXT("%s: the pH always matches the water's alkalinity and carbon"), Case), bPhSettled);
		TestTrue(FString::Printf(TEXT("%s: the nitrification of a fed tank uses up KH"), Case), Total.AlkalinityChangeMg < 0.0);
		TestTrue(FString::Printf(TEXT("%s: the alkalinity changed by exactly the nitrogen cycle's protons, every day"), Case), WorstNitrogenCycle <= 1e-6);
		TestTrue(FString::Printf(TEXT("%s: the algae's ammonium and nitrate uptake add up to their nitrogen uptake"), Case), WorstAlgaeSplit <= 1e-9);
		if (bAlgae)
		{
			TestTrue(TEXT("With algae: the algae took up nitrogen"), Total.AlgaeNitrogenUptakeMgN > 0.0);
		}
		TestEqual(FString::Printf(TEXT("%s: nothing was corrected"), Case), Tank.InvalidValueCorrections, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateDirectionsTest, "Aquaria.Sim.Carbonate.ProcessDirections", AquariaSimTest::Flags)

bool FAquariaCarbonateDirectionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	const double AlkalinityPerN = AquariaUnits::AlkalinityPerNitrogen;
	const FAquariaSimTuning Tuning = Isolated();
	FAquariaSimTuning Sealed = Tuning; // no gas exchange at all: CO2 stays where it is made
	Sealed.BaseReaerationPerHour = 0.0;

	// Nitrification alone: two protons per nitrogen.
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		SetMaturity(Tank, 1.0, 1.0);
		Tank.Water.AmmoniaMgN = 2.0 * Tank.Water.VolumeL;
		const double KhBefore = Tank.Water.GetKhDkh();
		const FAquariaStepReport Report = RunFor(Tank, Tuning, 6.0 * Hour);
		TestTrue(TEXT("Nitrification ran"), Report.AmmoniaOxidizedMgN > 10.0);
		TestEqual(TEXT("...and used 7.14 mg of alkalinity (as CaCO3) per mg N"), Report.AlkalinityChangeMg, -2.0 * AlkalinityPerN * Report.AmmoniaOxidizedMgN, 1e-9);
		TestTrue(TEXT("...so the KH fell"), Tank.Water.GetKhDkh() < KhBefore);
	}
	// Ammonia excreted by fish (and from their waste) becomes ammonium: one proton taken up per nitrogen.
	{
		FAquariaTankState Tank = MakeTank();
		AddFishSchool(Tank, 10, 2.0, 1.0);
		FAquariaTankSimulator::Feed(Tank, Tuning, 400.0);
		const double KhBefore = Tank.Water.GetKhDkh();
		const FAquariaStepReport Report = RunFor(Tank, Tuning, 12.0 * Hour);
		TestTrue(TEXT("Fish excreted ammonia"), Report.AmmoniaExcretedMgN > 1.0);
		TestEqual(TEXT("...which raised the alkalinity by 3.57 mg per mg N"), Report.AlkalinityChangeMg, AlkalinityPerN * (Report.AmmoniaExcretedMgN + Report.AmmoniaFromDecayMgN), 1e-9);
		TestTrue(TEXT("...so the KH rose (no filter turns it to nitrite here)"), Tank.Water.GetKhDkh() > KhBefore);
	}
	// Plants taking up nitrate take up a proton; taking up ammonium releases one.
	for (const bool bNitrate : { true, false })
	{
		FAquariaTankState Tank = MakeTank();
		AddPlantItem(Tank, MakePlantSpec(), 0.5);
		(bNitrate ? Tank.Water.NitrateMgN : Tank.Water.AmmoniaMgN) = 5.0 * Tank.Water.VolumeL;
		const FAquariaSimTuning Growing = WithPlentifulCarbon(Tuning); // a bare tank holds only the air's CO2
		RunFor(Tank, Growing, LightsOnTime());
		const FAquariaStepReport Report = RunFor(Tank, Growing, 6.0 * Hour);
		const double Uptake = bNitrate ? Report.PlantNitrateUptakeMgN : Report.PlantAmmoniaUptakeMgN;
		const TCHAR* What = bNitrate ? TEXT("nitrate") : TEXT("ammonium");
		TestTrue(FString::Printf(TEXT("Plants took up %s in the light"), What), Uptake > 1.0);
		TestEqual(FString::Printf(TEXT("...and the alkalinity changed by the nitrogen cycle's protons (%s)"), What), Report.AlkalinityChangeMg, AlkalinityFromNitrogen(Report), 1e-9);
		TestTrue(FString::Printf(TEXT("...%s"), bNitrate ? TEXT("raising it") : TEXT("lowering it")), bNitrate ? Report.AlkalinityChangeMg > 0.0 : Report.AlkalinityChangeMg < 0.0);
	}
	// Respiration adds CO2: in sealed water the pH falls.
	{
		FAquariaTankState Tank = MakeTank();
		AddFishSchool(Tank, 10, 2.0, 0.0);
		const double PhBefore = Tank.Water.Ph;
		const double FreeBefore = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water);
		const FAquariaStepReport Report = RunFor(Tank, Sealed, 6.0 * Hour);
		TestEqual(TEXT("Fish breathing out CO2: one molecule per O2 they use"), Report.CarbonDioxideRespiredMg,
			Report.OxygenConsumedMg * AquariaUnits::CarbonDioxidePerOxygen * Sealed.RespiratoryQuotient, 1e-9);
		TestEqual(TEXT("...none of it leaves sealed water"), Report.CarbonDioxideExchangedMg, 0.0);
		TestTrue(TEXT("...so the free CO2 rises and the pH falls"), AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water) > FreeBefore && Tank.Water.Ph < PhBefore - 0.01);
	}
	// Photosynthesis takes CO2: in sealed water the pH rises.
	{
		FAquariaTankState Tank = MakeTank();
		AddPlantItem(Tank, MakePlantSpec(4000.0, 0.3), 1.0);
		Tank.Water.NitrateMgN = 10.0 * Tank.Water.VolumeL;
		RunFor(Tank, Sealed, LightsOnTime());
		const double PhBefore = Tank.Water.Ph;
		const FAquariaStepReport Report = RunFor(Tank, Sealed, 6.0 * Hour);
		TestEqual(TEXT("Plants take one CO2 per O2 they release"), Report.CarbonDioxideFixedMg,
			Report.PlantOxygenProducedMg * AquariaUnits::CarbonDioxidePerOxygen * Sealed.RespiratoryQuotient, 1e-9);
		TestTrue(TEXT("...more than they breathe out, so the pH rises"), Report.CarbonDioxideFixedMg > Report.CarbonDioxideRespiredMg && Tank.Water.Ph > PhBefore + 0.01);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateExchangeTest, "Aquaria.Sim.Carbonate.SurfaceExchange", AquariaSimTest::Flags)

bool FAquariaCarbonateExchangeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	const FAquariaSimTuning Tuning = Isolated();
	const double Equilibrium = AquariaCarbonate::AirEquilibriumMgPerL(25.0, Tuning.AirCarbonDioxidePpm);
	// Empty tanks of KH 2 water, rich or poor in CO2, left a day with or without the filter's flow.
	auto Settle = [&](bool bFilter, double StartPh)
	{
		FAquariaTankState Tank = bFilter ? MakeTankWithFilter(false) : MakeTank();
		AquariaCarbonate::SetKhAndPh(Tank.Water, KhDkh, StartPh);
		RunFor(Tank, Tuning, Day);
		return Tank;
	};
	const FAquariaTankState Degassed = Settle(true, 6.5);
	const FAquariaTankState Still = Settle(false, 6.5);
	const FAquariaTankState Absorbed = Settle(true, 9.0);
	const double DegassedCO2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Degassed.Water);
	const double StillCO2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Still.Water);
	const double AbsorbedCO2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Absorbed.Water);
	AddInfo(FString::Printf(TEXT("Air equilibrium %.2f mg/L CO2. After a day: degassed with flow %.2f mg/L (pH %.2f), still water %.2f mg/L (pH %.2f), absorbed %.2f mg/L (pH %.2f)"),
		Equilibrium, DegassedCO2, Degassed.Water.Ph, StillCO2, Still.Water.Ph, AbsorbedCO2, Absorbed.Water.Ph));
	TestEqual(TEXT("With the filter's flow, CO2-rich water degasses to equilibrium with the room's air within a day"), DegassedCO2, Equilibrium, 0.05 * Equilibrium);
	TestTrue(TEXT("...still water, far more slowly"), StillCO2 > 2.0 * Equilibrium);
	TestEqual(TEXT("CO2-poor water takes CO2 from the air to the same balance"), AbsorbedCO2, Equilibrium, 0.05 * Equilibrium);
	TestEqual(TEXT("...and both end at the same pH"), Degassed.Water.Ph, Absorbed.Water.Ph, 0.02);
	TestEqual(TEXT("Gas exchange leaves the KH alone (CO2 is not alkalinity)"), Degassed.Water.GetKhDkh(), KhDkh, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateDayNightTest, "Aquaria.Sim.Carbonate.DayNightSwing", AquariaSimTest::Flags)

bool FAquariaCarbonateDayNightTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	const FAquariaSimTuning Tuning = Isolated();
	// A planted, stocked tank: the plants take CO2 while the light is on (10:00-20:00), and
	// respiration adds it back in the dark.
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	AddFishSchool(Tank, 10, 2.0, 0.0);
	AddPlantItem(Tank, MakePlantSpec(4000.0, 0.3), 1.0);
	AddPlantItem(Tank, MakePlantSpec(4000.0, 0.3), 1.0);
	Tank.Water.NitrateMgN = 10.0 * Tank.Water.VolumeL;
	const FAquariaLightState& Light = Tank.Lights[0];
	const double HoursLit = Light.GetTimerHoursPerDay();
	RunFor(Tank, Tuning, TimeOfDay(2, Light.OnHour)); // two days to settle
	const double DawnPh = Tank.Water.Ph;
	const double DawnCO2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water);
	RunFor(Tank, Tuning, HoursLit * Hour);
	const double DuskPh = Tank.Water.Ph;
	const double DuskCO2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water);
	RunFor(Tank, Tuning, (24.0 - HoursLit) * Hour);
	const double NextDawnPh = Tank.Water.Ph;
	AddInfo(FString::Printf(TEXT("Lights on: pH %.2f (CO2 %.2f mg/L); lights off: pH %.2f (CO2 %.2f mg/L); next lights on: pH %.2f"),
		DawnPh, DawnCO2, DuskPh, DuskCO2, NextDawnPh));
	TestTrue(TEXT("Plants take CO2 in the light: the free CO2 is lower when the light goes off"), DuskCO2 < DawnCO2);
	TestTrue(TEXT("...and the pH higher"), DuskPh > DawnPh + 0.02);
	TestTrue(TEXT("Overnight, respiration brings it back down"), NextDawnPh < DuskPh - 0.02);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCarbonateActionsTest, "Aquaria.Sim.Carbonate.WaterChangeAndBuffer", AquariaSimTest::Flags)

bool FAquariaCarbonateActionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	FAquariaSimTuning Tuning;
	Tuning.SourceWaterKhDkh = 4.0;
	Tuning.SourceWaterPh = 7.5;
	FAquariaTankState Tank = MakeTank();
	AquariaCarbonate::SetKhAndPh(Tank.Water, 1.0, 6.5);

	// A water change mixes in the source water's KH and carbon.
	const FAquariaWaterState Before = Tank.Water;
	FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.5);
	const double SourceCarbonMg = AquariaCarbonate::InorganicCarbonForPh(MgPerLForDkh(4.0), 7.5, 25.0) * Tank.Water.VolumeL;
	TestEqual(TEXT("Half the water replaced: the KH is halfway to the source water's"), Tank.Water.GetKhDkh(), 2.5, 1e-9);
	TestEqual(TEXT("...and so is the inorganic carbon"), Tank.Water.InorganicCarbonMgCO2, 0.5 * Before.InorganicCarbonMgCO2 + 0.5 * SourceCarbonMg, 1e-9 * SourceCarbonMg);
	TestTrue(TEXT("...and the pH follows at once"), IsPhSettled(Tank.Water) && Tank.Water.Ph > Before.Ph);

	// A dose of buffer: sodium bicarbonate.
	const double PhBefore = Tank.Water.Ph;
	const double CarbonBefore = Tank.Water.InorganicCarbonMgCO2;
	TestEqual(TEXT("A dose of buffer adds BufferDoseDkh"), FAquariaTankSimulator::AddBuffer(Tank, Tuning), Tuning.BufferDoseDkh);
	TestEqual(TEXT("...to the KH"), Tank.Water.GetKhDkh(), 2.5 + Tuning.BufferDoseDkh, 1e-9);
	TestEqual(TEXT("...with one mole of carbon per equivalent"), Tank.Water.InorganicCarbonMgCO2 - CarbonBefore,
		MgPerLForDkh(Tuning.BufferDoseDkh) * Tank.Water.VolumeL * AquariaUnits::MolarMassCO2 / AquariaUnits::MgCaCO3PerMilliequivalent, 1e-6);
	TestTrue(TEXT("...which raises the pH a little"), IsPhSettled(Tank.Water) && Tank.Water.Ph > PhBefore && Tank.Water.Ph < PhBefore + 0.5);

	AquariaCarbonate::SetKhAndPh(Tank.Water, AquariaCarbonate::MaxBufferedKhDkh - 0.2, 7.5);
	TestEqual(TEXT("Near the limit a dose adds only what is left"), FAquariaTankSimulator::AddBuffer(Tank, Tuning), 0.2, 1e-9);
	TestEqual(TEXT("...up to the limit"), Tank.Water.GetKhDkh(), AquariaCarbonate::MaxBufferedKhDkh, 1e-9);
	TestEqual(TEXT("At the limit a dose adds nothing"), FAquariaTankSimulator::AddBuffer(Tank, Tuning), 0.0);

	FAquariaSimulation Simulation;
	FAquariaTankState Fresh = MakeTank();
	const FGuid FreshId = Fresh.TankId;
	Simulation.AddTank(MoveTemp(Fresh));
	TestEqual(TEXT("The simulation doses a tank"), Simulation.AddTankBuffer(FreshId), Simulation.Tuning.BufferDoseDkh);
	TestEqual(TEXT("...whose KH rises"), Simulation.FindTank(FreshId)->Water.GetKhDkh(), KhDkh + Simulation.Tuning.BufferDoseDkh, 1e-9);
	AddExpectedMessagePlain(TEXT("AddTankBuffer: tank"), EAutomationExpectedMessageFlags::Contains, 1);
	TestEqual(TEXT("...and refuses an unknown tank"), Simulation.AddTankBuffer(FGuid::NewGuid()), static_cast<double>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaNitrificationAcidTest, "Aquaria.Sim.Carbonate.NitrificationStopsInAcidWater", AquariaSimTest::Flags)

bool FAquariaNitrificationAcidTest::RunTest(const FString& Parameters)
{
	const FAquariaSimTuning Tuning;
	TestEqual(TEXT("pH 7: nitrification is not limited"), FAquariaFiltration::PhFactor(7.0, Tuning), 1.0);
	TestEqual(TEXT("pH 6.5: slowed"), FAquariaFiltration::PhFactor(6.5, Tuning), 0.55, 1e-12);
	TestEqual(TEXT("pH 6: down to NitrificationLowPhFactor"), FAquariaFiltration::PhFactor(6.0, Tuning), Tuning.NitrificationLowPhFactor, 1e-12);
	TestEqual(TEXT("pH 5.5: slower still"), FAquariaFiltration::PhFactor(5.5, Tuning), 0.5 * Tuning.NitrificationLowPhFactor, 1e-12);
	TestEqual(TEXT("pH 5: stopped"), FAquariaFiltration::PhFactor(5.0, Tuning), 0.0);
	TestEqual(TEXT("pH 4: stopped"), FAquariaFiltration::PhFactor(4.0, Tuning), 0.0);

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FAquariaSimTuning&)> Break;
	};
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const TArray<FCase> Cases = {
		{ TEXT("NitrificationStoppedPh"), [](FAquariaSimTuning& T) { T.NitrificationStoppedPh = 6.5; } },
		{ TEXT("SourceWaterKhDkh"), [](FAquariaSimTuning& T) { T.SourceWaterKhDkh = -1.0; } },
		{ TEXT("SourceWaterKhDkh"), [](FAquariaSimTuning& T) { T.SourceWaterKhDkh = 25.0; } },
		{ TEXT("SourceWaterPh"), [](FAquariaSimTuning& T) { T.SourceWaterPh = 3.0; } },
		// Each in range, but together over 1,000 mg/L of free CO2.
		{ TEXT("mg/L of free CO2"), [](FAquariaSimTuning& T) { T.SourceWaterKhDkh = 10.0; T.SourceWaterPh = 5.5; } },
		{ TEXT("AirCarbonDioxidePpm"), [NaN](FAquariaSimTuning& T) { T.AirCarbonDioxidePpm = NaN; } },
		{ TEXT("CarbonDioxideExchangeRatio"), [](FAquariaSimTuning& T) { T.CarbonDioxideExchangeRatio = -0.1; } },
		{ TEXT("RespiratoryQuotient"), [](FAquariaSimTuning& T) { T.RespiratoryQuotient = 3.0; } },
		{ TEXT("BufferDoseDkh"), [](FAquariaSimTuning& T) { T.BufferDoseDkh = 0.0; } },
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
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaOldTankSyndromeTest, "Aquaria.Sim.Scenario.OldTankSyndrome", AquariaSimTest::Flags)

bool FAquariaOldTankSyndromeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCarbonateTest;
	// An established tank of very soft water (KH 0.5) with 10 fish fed daily for 60 days. Left
	// alone, nitrification uses up the KH, the pH crashes and the filter's bacteria nearly stop, so
	// ammonia builds up; weekly 30% water changes with the source water's KH keep it steady.
	// Fish are not harmed here: the chemistry is the point (fish health has its own tests).
	const FAquariaSimTuning Tuning = Isolated();
	struct FOutcome
	{
		double LowestPh = 14.0;
		double LowestKh = 100.0;
		int32 KhGoneDay = INDEX_NONE;
		double FinalKh = 0.0;
		double FinalPh = 0.0;
		double FinalAmmoniaMgPerL = 0.0;
		double LastWeekNitrifiedMgN = 0.0;
		int32 Corrections = 0;
	};
	auto Run = [&](bool bWaterChanges)
	{
		FOutcome Outcome;
		FAquariaTankState Tank = MakeTankWithFilter();
		SetMaturity(Tank, 1.0, 1.0);
		AquariaCarbonate::SetKhAndPh(Tank.Water, 0.5, 7.0);
		AddFishSchool(Tank, 10, 2.0, 1.0);
		for (int32 DayIndex = 0; DayIndex < 60; ++DayIndex)
		{
			if (bWaterChanges && DayIndex % 7 == 6)
			{
				FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.3);
			}
			FAquariaTankSimulator::Feed(Tank, Tuning, 400.0);
			for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
			{
				const FAquariaStepReport Report = RunFor(Tank, Tuning, Hour);
				Outcome.LowestPh = FMath::Min(Outcome.LowestPh, Tank.Water.Ph);
				Outcome.LowestKh = FMath::Min(Outcome.LowestKh, Tank.Water.GetKhDkh());
				if (DayIndex >= 53)
				{
					Outcome.LastWeekNitrifiedMgN += Report.AmmoniaOxidizedMgN;
				}
			}
			if (Outcome.KhGoneDay == INDEX_NONE && Tank.Water.GetKhDkh() <= 0.05)
			{
				Outcome.KhGoneDay = DayIndex + 1;
			}
		}
		Outcome.FinalKh = Tank.Water.GetKhDkh();
		Outcome.FinalPh = Tank.Water.Ph;
		Outcome.FinalAmmoniaMgPerL = FAquariaWaterGuidance::GetAmmoniaMgPerL(Tank.Water);
		Outcome.Corrections = Tank.InvalidValueCorrections;
		return Outcome;
	};
	const FOutcome Alone = Run(false);
	const FOutcome Kept = Run(true);
	AddInfo(FString::Printf(TEXT("Left alone: KH gone by day %d, lowest pH %.2f, after 60 days KH %.2f, pH %.2f, ammonia %.2f mg/L, %.0f mg N nitrified in the last week"),
		Alone.KhGoneDay, Alone.LowestPh, Alone.FinalKh, Alone.FinalPh, Alone.FinalAmmoniaMgPerL, Alone.LastWeekNitrifiedMgN));
	AddInfo(FString::Printf(TEXT("Weekly 30%% water changes: lowest KH %.2f, lowest pH %.2f, after 60 days KH %.2f, pH %.2f, ammonia %.2f mg/L, %.0f mg N nitrified in the last week"),
		Kept.LowestKh, Kept.LowestPh, Kept.FinalKh, Kept.FinalPh, Kept.FinalAmmoniaMgPerL, Kept.LastWeekNitrifiedMgN));
	TestTrue(TEXT("Left alone, nitrification uses up the KH"), Alone.KhGoneDay != INDEX_NONE);
	TestTrue(TEXT("...and the pH crashes by a unit, to about 6, where nitrification (the acid's source) nearly stops"), Alone.LowestPh < 6.2);
	TestTrue(TEXT("...never below 5, where it stops"), Alone.LowestPh >= 5.0);
	TestTrue(TEXT("...the bacteria slow down, so ammonia builds up"), Alone.FinalAmmoniaMgPerL > 5.0 * FMath::Max(Kept.FinalAmmoniaMgPerL, 0.01)
		&& Alone.LastWeekNitrifiedMgN < 0.75 * Kept.LastWeekNitrifiedMgN);
	TestTrue(TEXT("Weekly water changes keep the KH"), Kept.FinalKh >= 1.0 && Kept.LowestKh > 0.3);
	TestTrue(TEXT("...and the pH steady"), Kept.LowestPh >= 6.5);
	TestTrue(TEXT("Nothing was corrected in either"), Alone.Corrections == 0 && Kept.Corrections == 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
