// Whole-system scenarios: nitrogen mass balance, validity under stress, and the new-tank cycle.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaMassBalanceTest, "Aquaria.Sim.Scenario.NitrogenMassBalance", AquariaSimTest::Flags)

bool FAquariaMassBalanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaSimTuning Tuning;
	Tuning.SourceWaterNitrateMgNPerL = 1.0; // exercise every ledger entry
	FAquariaTankState Tank = MakeTankWithFilter();
	AddFishSchool(Tank, 10, 2.0, 1.0);
	const FGuid FilterId = Tank.Filters[0].FilterId;
	const FGuid SpongeId = Tank.Filters[0].MediaSlots[SpongeSlot].SlotId;
	const FGuid RingsId = Tank.Filters[0].MediaSlots[RingsSlot].SlotId;
	const FGuid PlantA = AddPlantItem(Tank, MakePlantSpec(), 1.0);
	const FGuid PlantB = AddPlantItem(Tank, MakePlantSpec(800.0, 0.15), 0.5, 1.3);

	const double SystemStart = Tank.GetSystemNitrogenMgN();
	const double NetStart = Tank.Ledger.GetNetAddedMgN();
	double WorstImbalance = 0.0;
	int32 Deaths = 0;
	int32 RottedAway = 0;
	int32 Removed = 0;

	for (int32 DayIndex = 0; DayIndex < 30; ++DayIndex)
	{
		FAquariaTankSimulator::Feed(Tank, Tuning, DayIndex % 5 == 4 ? 1200.0 : 400.0); // with occasional overfeeding
		if (DayIndex % 7 == 6)
		{
			FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.25);
		}
		if (DayIndex == 14)
		{
			FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
		}
		if (DayIndex == 21)
		{
			FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, RingsId, EAquariaMediaCleaning::RinseInTapWater);
		}
		if (DayIndex % 10 == 9)
		{
			FAquariaTankSimulator::TrimPlant(Tank, Tuning, PlantA);
		}
		if (DayIndex == 12)
		{
			FAquariaTankSimulator::UpdatePlant(Tank, *Tank.FindPlant(PlantB), MakePlantSpec(800.0, 0.15), 0.9); // made smaller
		}
		if (DayIndex == 18)
		{
			FAquariaTankSimulator::UpdatePlant(Tank, *Tank.FindPlant(PlantB), MakePlantSpec(800.0, 0.15), 1.6); // and larger
		}
		if (DayIndex == 25)
		{
			FAquariaTankSimulator::RemovePlant(Tank, PlantB);
		}
		// A fish at the brink dies on day 2 and another on day 6; both are taken out on day 7, part
		// rotted. The rest die of the new tank's ammonia from about day 11
		// (Aquaria.Sim.Scenario.NewTankSyndrome) and rot away in the tank.
		if ((DayIndex == 2 || DayIndex == 6) && Tank.Fish.Num() > 0)
		{
			Tank.Fish[0].Health = 1e-9;
			Tank.Fish[0].Stress = 1.0;
		}
		if (DayIndex == 7)
		{
			Removed += FAquariaTankSimulator::RemoveDeadFish(Tank);
		}
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
		Deaths += Report.Deaths.Num();
		RottedAway += Report.RottedAway.Num();

		const double Imbalance = FMath::Abs((Tank.GetSystemNitrogenMgN() - SystemStart) - (Tank.Ledger.GetNetAddedMgN() - NetStart));
		WorstImbalance = FMath::Max(WorstImbalance, Imbalance);
	}

	const double Throughput = Tank.Ledger.AddedAsFoodMgN + Tank.Ledger.BasalExcretionMgN + Tank.Ledger.AddedBySourceWaterMgN + Tank.Ledger.AddedWithPlantsMgN
		+ Tank.Ledger.AddedByDeadFishMgN;
	TestTrue(TEXT("Every plant ledger entry was exercised"), Tank.Ledger.AddedWithPlantsMgN > 0.0 && Tank.Ledger.RemovedWithPlantsMgN > 0.0 && Tank.Ledger.RemovedByTrimmingMgN > 0.0);
	TestTrue(TEXT("Fish died, a body rotted away and one was taken out"), Deaths >= 2 && RottedAway >= 1 && Removed >= 1);
	TestTrue(TEXT("Both dead-fish ledger entries were exercised"), Tank.Ledger.AddedByDeadFishMgN > 0.0 && Tank.Ledger.RemovedWithDeadFishMgN > 0.0);
	AddInfo(FString::Printf(TEXT("30 days: %.1f mg N in, worst daily imbalance %.3g mg N; %d fish died, %d rotted away, %d taken out"),
		Throughput, WorstImbalance, Deaths, RottedAway, Removed));
	TestTrue(TEXT("Nitrogen balances: change in the system = sources - sinks (every day)"), WorstImbalance <= 1e-6 * FMath::Max(Throughput, 1.0));
	TestEqual(TEXT("No nitrogen created by clamping invalid values"), Tank.Ledger.SanitizeCorrectionMgN, 0.0, 0.0);
	TestEqual(TEXT("No invalid values corrected"), Tank.InvalidValueCorrections, 0);
	TestTrue(TEXT("Nitrate accumulates without being removed by the filter"), Tank.Water.NitrateMgN > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStressValidityTest, "Aquaria.Sim.Scenario.StressStaysValid", AquariaSimTest::Flags)

bool FAquariaStressValidityTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;

	// Extreme, unbalanced setups with both normal and very coarse step sizes.
	for (const double StepSize : { 60.0, 3600.0 })
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		Tank.Filters[0].MediaSlots[RingsSlot].BioCapacityMgNPerDay = 1.0e6; // absurd capacity, tiny substrate
		SetMaturity(Tank, 1.0, 1.0);
		AddFishSchool(Tank, 200, 5.0, 1.0);                                // badly overstocked
		Tank.Water.DissolvedOxygenMg = 0.0;                                 // no oxygen at all
		Tank.Water.AmmoniaMgN = 1.0e-9;
		for (int32 Index = 0; Index < 40; ++Index)                           // crowded, absurdly fast plants
		{
			AddPlantItem(Tank, MakePlantSpec(5000.0, 5.0), Index % 2 == 0 ? 1.9 : 0.01);
		}

		FString Problem;
		bool bValid = true;
		const int32 StepsPerHour = FMath::Max(1, FMath::RoundToInt32(Hour / StepSize));
		for (int32 HourIndex = 0; HourIndex < 48 && bValid; ++HourIndex)
		{
			if (HourIndex % 6 == 0)
			{
				FAquariaTankSimulator::Feed(Tank, Tuning, 5000.0);
			}
			if (HourIndex == 12)
			{
				Tank.Filters[0].bPowered = false;
			}
			if (HourIndex == 24)
			{
				Tank.Filters[0].bPowered = true;
				Tank.Filters[0].PumpCondition = 0.3;
			}
			for (int32 Step = 0; Step < StepsPerHour && bValid; ++Step)
			{
				FAquariaTankSimulator::Step(Tank, Tuning, StepSize);
				bValid = IsTankValid(Tank, Problem);
			}
		}
		TestTrue(FString::Printf(TEXT("%.0f s steps: every value stays finite, non-negative and in range %s"), StepSize, *Problem), bValid);
		TestEqual(FString::Printf(TEXT("%.0f s steps: the model never needed clamping"), StepSize), Tank.InvalidValueCorrections, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaNewTankCycleTest, "Aquaria.Sim.Scenario.NewTankCycle", AquariaSimTest::Flags)

bool FAquariaNewTankCycleTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	// The water's chemistry through a new tank's nitrogen cycle, with the same fish throughout:
	// nothing harms them here (Aquaria.Sim.Scenario.NewTankSyndrome shows what the cycle does to fish).
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	// A new 250 L tank, new filter, 10 small fish fed their daily ration. No water changes.
	FAquariaTankState Tank = MakeTankWithFilter();
	AddFishSchool(Tank, 10, 2.0, 1.0);

	double PeakAmmonia = 0.0, PeakAmmoniaDay = 0.0;
	double PeakNitrite = 0.0, PeakNitriteDay = 0.0;
	double MinOxygen = TNumericLimits<double>::Max();
	constexpr int32 Days = 75;
	for (int32 DayIndex = 0; DayIndex < Days; ++DayIndex)
	{
		FAquariaTankSimulator::Feed(Tank, Tuning, 400.0);
		for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
		{
			RunFor(Tank, Tuning, Hour);
			const double Time = DayIndex + (HourIndex + 1) / 24.0;
			if (Tank.Water.GetAmmoniaMgNPerL() > PeakAmmonia)
			{
				PeakAmmonia = Tank.Water.GetAmmoniaMgNPerL();
				PeakAmmoniaDay = Time;
			}
			if (Tank.Water.GetNitriteMgNPerL() > PeakNitrite)
			{
				PeakNitrite = Tank.Water.GetNitriteMgNPerL();
				PeakNitriteDay = Time;
			}
			MinOxygen = FMath::Min(MinOxygen, Tank.Water.GetDissolvedOxygenMgPerL());
		}
	}

	const FAquariaWaterState& Water = Tank.Water;
	AddInfo(FString::Printf(TEXT("Ammonia peak %.2f mg N/L on day %.1f; nitrite peak %.2f mg N/L on day %.1f"), PeakAmmonia, PeakAmmoniaDay, PeakNitrite, PeakNitriteDay));
	AddInfo(FString::Printf(TEXT("Day %d: ammonia %.3f, nitrite %.3f, nitrate %.2f mg N/L; bio maturity %.2f; flow %.0f L/h; clarity %.0f%%; min O2 %.2f mg/L"),
		Days, Water.GetAmmoniaMgNPerL(), Water.GetNitriteMgNPerL(), Water.GetNitrateMgNPerL(),
		FAquariaFiltration::GetBiologicalMaturity(Tank.Filters[0]), Tank.Filters[0].CurrentFlowLph,
		FAquariaTankSimulator::GetClarityPercent(Water, Tuning), MinOxygen));

	TestTrue(TEXT("An ammonia spike appears while the filter is immature"), PeakAmmonia > 0.2);
	TestTrue(TEXT("A nitrite spike follows"), PeakNitrite > 0.2);
	TestTrue(TEXT("Ammonia peaks before nitrite (teachable cycle order)"), PeakAmmoniaDay < PeakNitriteDay);
	TestTrue(TEXT("Cycled: ammonia is low at the end"), Water.GetAmmoniaMgNPerL() < 0.1);
	TestTrue(TEXT("Cycled: nitrite is low at the end"), Water.GetNitriteMgNPerL() < 0.1);
	TestTrue(TEXT("Nitrate has accumulated (only water changes remove it)"), Water.GetNitrateMgNPerL() > 1.0);
	TestTrue(TEXT("Oxygen stays healthy for a moderately stocked tank"), MinOxygen > 3.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
