// Biological filtration tests: process direction, nitrate not removed, maturation, cleaning harm,
// and dependence on flow.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace AquariaNitrificationTests
{
	/** Freezes bacterial populations (and keeps algae from growing) so one conversion can be tested in isolation. */
	FAquariaSimTuning FrozenBacteriaTuning()
	{
		FAquariaSimTuning Tuning = AquariaSimTest::WithoutAlgae();
		Tuning.AobGrowthPerDay = 0.0;
		Tuning.NobGrowthPerDay = 0.0;
		Tuning.StarvationDecayPerDay = 0.0;
		return Tuning;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioAmmoniaToNitriteTest, "Aquaria.Sim.Bio.AmmoniaConvertsToNitrite", AquariaSimTest::Flags)

bool FAquariaBioAmmoniaToNitriteTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning = AquariaNitrificationTests::FrozenBacteriaTuning();
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, /*Aob*/ 1.0, /*Nob*/ 0.0);
	Tank.Water.AmmoniaMgN = 50.0;

	const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
	const double AmmoniaRemoved = 50.0 - Tank.Water.AmmoniaMgN;

	TestTrue(FString::Printf(TEXT("Ammonia decreased (%.2f mg N oxidized)"), AmmoniaRemoved), AmmoniaRemoved > 1.0);
	TestEqual(TEXT("Every mg N of ammonia removed became nitrite"), Tank.Water.NitriteMgN, AmmoniaRemoved, 1e-9);
	TestEqual(TEXT("Report matches the ammonia removed"), Report.AmmoniaOxidizedMgN, AmmoniaRemoved, 1e-9);
	TestEqual(TEXT("No nitrate without nitrite-oxidizing bacteria"), Tank.Water.NitrateMgN, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioNitriteToNitrateTest, "Aquaria.Sim.Bio.NitriteConvertsToNitrate", AquariaSimTest::Flags)

bool FAquariaBioNitriteToNitrateTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning = AquariaNitrificationTests::FrozenBacteriaTuning();
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, /*Aob*/ 0.0, /*Nob*/ 1.0);
	Tank.Water.NitriteMgN = 50.0;

	const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
	const double NitriteRemoved = 50.0 - Tank.Water.NitriteMgN;

	TestTrue(FString::Printf(TEXT("Nitrite decreased (%.2f mg N oxidized)"), NitriteRemoved), NitriteRemoved > 1.0);
	TestEqual(TEXT("Every mg N of nitrite removed became nitrate"), Tank.Water.NitrateMgN, NitriteRemoved, 1e-9);
	TestEqual(TEXT("Report matches the nitrite removed"), Report.NitriteOxidizedMgN, NitriteRemoved, 1e-9);
	TestEqual(TEXT("Ammonia is not created"), Tank.Water.AmmoniaMgN, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioDoesNotRemoveNitrateTest, "Aquaria.Sim.Bio.DoesNotRemoveNitrate", AquariaSimTest::Flags)

bool FAquariaBioDoesNotRemoveNitrateTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning = WithoutAlgae(); // algae take up nitrate; this isolates the filter
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	Tank.Water.NitrateMgN = 100.0;

	RunFor(Tank, Tuning, 7.0 * Day);

	TestEqual(TEXT("A fully mature biological filter leaves nitrate unchanged after 7 days"), Tank.Water.NitrateMgN, 100.0, 1e-12);
	TestEqual(TEXT("No ammonia appears"), Tank.Water.AmmoniaMgN, 0.0, 0.0);
	TestEqual(TEXT("No nitrite appears"), Tank.Water.NitriteMgN, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioMaturationTest, "Aquaria.Sim.Bio.MaturationIncreasesCapacity", AquariaSimTest::Flags)

bool FAquariaBioMaturationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter();

	// Fishless cycling: dose 10 mg N of ammonia per day onto brand-new media.
	TArray<double> AobMaturityByDay;
	TArray<double> OxidizedByDay;
	for (int32 DayIndex = 0; DayIndex < 40; ++DayIndex)
	{
		AobMaturityByDay.Add(Tank.Filters[0].MediaSlots[RingsSlot].AobMaturity);
		Tank.Water.AmmoniaMgN += 10.0;
		OxidizedByDay.Add(RunFor(Tank, Tuning, Day).AmmoniaOxidizedMgN);
	}
	const double FinalMaturity = Tank.Filters[0].MediaSlots[RingsSlot].AobMaturity;

	AddInfo(FString::Printf(TEXT("AOB maturity day 0/10/20/30/40: %.3f / %.3f / %.3f / %.3f / %.3f"),
		AobMaturityByDay[0], AobMaturityByDay[10], AobMaturityByDay[20], AobMaturityByDay[30], FinalMaturity));
	AddInfo(FString::Printf(TEXT("Ammonia oxidized on day 3 / 30: %.2f / %.2f mg N"), OxidizedByDay[3], OxidizedByDay[30]));

	TestEqual(TEXT("New media start with no bacteria"), AobMaturityByDay[0], 0.0, 0.0);
	TestTrue(TEXT("Maturity rises from day 10 to day 30"), AobMaturityByDay[10] < AobMaturityByDay[30]);
	TestTrue(TEXT("Maturity is substantial after 40 days of feeding the bacteria"), FinalMaturity > 0.3);
	TestTrue(TEXT("The filter processes far more ammonia on day 30 than on day 3"), OxidizedByDay[30] > 2.0 * OxidizedByDay[3]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioCleaningHarmsBacteriaTest, "Aquaria.Sim.Bio.AggressiveCleaningReducesBacteria", AquariaSimTest::Flags)

bool FAquariaBioCleaningHarmsBacteriaTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Mature = MakeTankWithFilter();
	SetMaturity(Mature, 1.0, 1.0);
	const FGuid FilterId = Mature.Filters[0].FilterId;
	const FGuid SpongeId = Mature.Filters[0].MediaSlots[SpongeSlot].SlotId;
	const FGuid RingsId = Mature.Filters[0].MediaSlots[RingsSlot].SlotId;

	FAquariaTankState Gentle = Mature;
	FAquariaTankSimulator::CleanMedia(Gentle, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
	FAquariaTankState TapWater = Mature;
	FAquariaTankSimulator::CleanMedia(TapWater, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::RinseInTapWater);
	FAquariaTankState Replaced = Mature;
	FAquariaTankSimulator::CleanMedia(Replaced, Tuning, FilterId, RingsId, EAquariaMediaCleaning::Replace);

	const double GentleAob = Gentle.Filters[0].MediaSlots[SpongeSlot].AobMaturity;
	const double TapAob = TapWater.Filters[0].MediaSlots[SpongeSlot].AobMaturity;
	TestEqual(TEXT("Gentle rinse keeps most bacteria"), GentleAob, 1.0 - Tuning.GentleRinseBacteriaLoss, 1e-12);
	TestEqual(TEXT("Tap-water rinse kills many bacteria"), TapAob, 1.0 - Tuning.TapWaterRinseBacteriaLoss, 1e-12);
	TestTrue(TEXT("Tap water harms bacteria more than a gentle rinse"), TapAob < GentleAob);
	TestEqual(TEXT("Cleaning the sponge leaves the ceramic rings untouched"), Gentle.Filters[0].MediaSlots[RingsSlot].AobMaturity, 1.0, 0.0);
	TestEqual(TEXT("Replacing bio media removes its bacteria"), Replaced.Filters[0].MediaSlots[RingsSlot].AobMaturity, 0.0, 0.0);
	TestTrue(TEXT("Total biological maturity reflects the loss"),
		FAquariaFiltration::GetBiologicalMaturity(TapWater.Filters[0]) < FAquariaFiltration::GetBiologicalMaturity(Gentle.Filters[0]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBioNeedsFlowTest, "Aquaria.Sim.Bio.NoFlowNoNitrification", AquariaSimTest::Flags)

bool FAquariaBioNeedsFlowTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning = WithoutAlgae(); // algae take up ammonia; this isolates the filter
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	Tank.Filters[0].bPowered = false;
	Tank.Water.AmmoniaMgN = 50.0;

	const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);

	TestEqual(TEXT("No water reaches the bacteria, so no ammonia is oxidized"), Report.AmmoniaOxidizedMgN, 0.0, 0.0);
	TestEqual(TEXT("Ammonia is unchanged"), Tank.Water.AmmoniaMgN, 50.0, 1e-12);
	TestTrue(TEXT("Bacteria start dying back without flow"), Tank.Filters[0].MediaSlots[RingsSlot].AobMaturity < 1.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
