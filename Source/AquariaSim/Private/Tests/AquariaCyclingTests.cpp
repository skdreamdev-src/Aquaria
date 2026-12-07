// The nitrogen cycle judged (M33): stages, fish waste, what the bacteria take, and empty tanks cycling on food.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCycling.h"
#include "AquariaWaterGuidance.h"

namespace AquariaCyclingTestImpl
{
	using namespace AquariaSimTest;

	/**
	 * The content's compact internal filter (Data/filter_models.json, the Nano 45's and Cube 60's
	 * starter): a sponge hosting 40 mg N a day of bacteria, and carbon. Mirrored here so the scenario
	 * shows what a bought tank does; tuning the content does not change these tests.
	 */
	FAquariaFilterModelSpec MakeInternalSpec()
	{
		FAquariaFilterModelSpec Spec;
		Spec.ModelId = TEXT("filter.example.internal_compact");
		Spec.NominalFlowLph = 450.0;
		Spec.PowerW = 6.0;
		Spec.RatedTankVolumeL = 120.0;
		FAquariaMediaSlotSpec Sponge;
		Sponge.MediaId = TEXT("media.example.coarse_sponge");
		Sponge.Process = EAquariaFilterProcess::Mechanical;
		Sponge.CaptureEfficiency = 0.6;
		Sponge.DebrisCapacityMg = 4000.0;
		Sponge.BioCapacityMgNPerDay = 40.0;
		Spec.MediaSlots = { Sponge, MakeCarbonSpec() };
		return Spec;
	}

	/** The content's compact canister (the Classic formats' starter): the sponge, rings hosting 400 mg N a day, and carbon. */
	FAquariaFilterModelSpec MakeCanisterSpec()
	{
		FAquariaFilterModelSpec Spec = MakeInternalSpec();
		Spec.ModelId = TEXT("filter.example.compact_canister");
		Spec.NominalFlowLph = 700.0;
		Spec.PowerW = 10.0;
		Spec.RatedTankVolumeL = 250.0;
		FAquariaMediaSlotSpec Rings;
		Rings.MediaId = TEXT("media.example.ceramic_rings");
		Rings.Process = EAquariaFilterProcess::Biological;
		Rings.BioCapacityMgNPerDay = 400.0;
		Spec.MediaSlots.Insert(Rings, 1);
		return Spec;
	}

	/** A new, empty, dark tank (no light, so no algae) of VolumeL with Filter installed, its bacteria unseeded. */
	FAquariaTankState MakeNewTank(double VolumeL, const FAquariaFilterModelSpec& Filter, double TemperatureC = 25.0)
	{
		FAquariaTankState Tank = MakeDarkTank(VolumeL);
		Tank.Water.TemperatureC = TemperatureC;
		FAquariaTankSimulator::InstallFilter(Tank, Filter, FGuid::NewGuid());
		return Tank;
	}

	struct FCycleRun
	{
		/** The game day the tank first counted as cycled; negative if it never did. */
		double CycledDay = -1.0;
		FAquariaCycleStatus AtCycled;
		double KhAtCycled = 0.0;
		/** Peak readings, mg/L as NH3 and NO2. */
		double PeakAmmonia = 0.0;
		double PeakNitrite = 0.0;
		FAquariaCycleStatus End;
	};

	/** Feeds the tank FoodMgPerDay in four portions (one every 6 h) for Days, judging its cycle every hour. */
	FCycleRun RunCycle(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance, double FoodMgPerDay, int32 Days, bool bStopWhenCycled)
	{
		FCycleRun Run;
		for (int32 Quarter = 0; Quarter < Days * 4; ++Quarter)
		{
			if (FoodMgPerDay > 0.0)
			{
				FAquariaTankSimulator::Feed(Tank, Tuning, FoodMgPerDay / 4.0);
			}
			for (int32 HourIndex = 0; HourIndex < 6; ++HourIndex)
			{
				RunFor(Tank, Tuning, Hour);
				Run.PeakAmmonia = FMath::Max(Run.PeakAmmonia, FAquariaWaterGuidance::GetAmmoniaMgPerL(Tank.Water));
				Run.PeakNitrite = FMath::Max(Run.PeakNitrite, FAquariaWaterGuidance::GetNitriteMgPerL(Tank.Water));
				const FAquariaCycleStatus Status = AquariaCycling::Assess(Tank, Tuning, Guidance);
				if (Run.CycledDay < 0.0 && Status.IsCycled())
				{
					Run.CycledDay = (Quarter * 6 + HourIndex + 1) / 24.0;
					Run.AtCycled = Status;
					Run.KhAtCycled = Tank.Water.GetKhDkh();
					if (bStopWhenCycled)
					{
						Run.End = Status;
						return Run;
					}
				}
			}
		}
		Run.End = AquariaCycling::Assess(Tank, Tuning, Guidance);
		return Run;
	}

	FString Describe(const FCycleRun& Run)
	{
		return FString::Printf(TEXT("cycled on day %.1f (bacteria %.1f / %.1f mg N/day of %.0f, %.0f%% / %.0f%% of the media; KH %.2f); peaks: ammonia %.2f, nitrite %.2f mg/L"),
			Run.CycledDay, Run.AtCycled.AmmoniaBacteriaMgNPerDay, Run.AtCycled.NitriteBacteriaMgNPerDay, Run.AtCycled.CapacityMgNPerDay,
			Run.AtCycled.CapacityMgNPerDay > 0.0 ? 100.0 * Run.AtCycled.AmmoniaBacteriaMgNPerDay / Run.AtCycled.CapacityMgNPerDay : 0.0,
			Run.AtCycled.CapacityMgNPerDay > 0.0 ? 100.0 * Run.AtCycled.NitriteBacteriaMgNPerDay / Run.AtCycled.CapacityMgNPerDay : 0.0,
			Run.KhAtCycled, Run.PeakAmmonia, Run.PeakNitrite);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCyclingStagesTest, "Aquaria.Sim.Cycling.Stages", AquariaSimTest::Flags)

bool FAquariaCyclingStagesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	using namespace AquariaCyclingTestImpl;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	auto Assess = [&](const FAquariaTankState& Tank) { return AquariaCycling::Assess(Tank, Tuning, Guidance); };

	// Nothing to host bacteria.
	FAquariaTankState Bare = MakeDarkTank(100.0);
	FAquariaCycleStatus Status = Assess(Bare);
	TestTrue(TEXT("No filter: no media"), Status.Stage == EAquariaCycleStage::NoMedia && Status.GetProgress() == 0.0 && !Status.IsCycled() && !Status.HasGrown());
	FAquariaTankState NoBio = MakeDarkTank(100.0);
	FAquariaTankSimulator::InstallFilter(NoBio, MakeCompactCanisterSpec(false), FGuid::NewGuid());
	TestTrue(TEXT("A filter without media for bacteria: no media"), Assess(NoBio).Stage == EAquariaCycleStage::NoMedia);

	// The canister: 440 mg N a day of media, so 20 is needed (not half of 440).
	FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec());
	Status = Assess(Tank);
	TestEqual(TEXT("The canister's media host 440 mg N a day"), Status.CapacityMgNPerDay, 440.0, 1e-9);
	TestEqual(TEXT("A large filter needs Tuning.CycledBacteriaMgNPerDay of each group"), Status.NeededMgNPerDay, Tuning.CycledBacteriaMgNPerDay, 1e-9);
	TestTrue(TEXT("New: the ammonia stage, nothing grown"), Status.Stage == EAquariaCycleStage::Ammonia && Status.GetProgress() == 0.0);

	SetMaturity(Tank, 10.0 / 440.0, 5.0 / 440.0);
	Status = Assess(Tank);
	TestTrue(TEXT("Both groups short: the ammonia stage"), Status.Stage == EAquariaCycleStage::Ammonia);
	TestEqual(TEXT("Its progress is the weaker group's"), Status.GetProgress(), 0.25, 1e-9);
	TestEqual(TEXT("The ammonia converters' figure is capacity x maturity"), Status.AmmoniaBacteriaMgNPerDay, 10.0, 1e-9);

	SetMaturity(Tank, 30.0 / 440.0, 15.0 / 440.0);
	Status = Assess(Tank);
	TestTrue(TEXT("Ammonia converters grown, nitrite converters short: the nitrite stage"), Status.Stage == EAquariaCycleStage::Nitrite && !Status.HasGrown());
	TestEqual(TEXT("...at the nitrite converters' progress"), Status.GetProgress(), 0.75, 1e-9);
	TestTrue(TEXT("...each group judged on its own"), Status.HasAmmoniaBacteria() && !Status.HasNitriteBacteria());

	SetMaturity(Tank, 20.0 / 440.0, 20.0 / 440.0);
	Status = Assess(Tank);
	TestTrue(TEXT("Both grown, clean water: cycled at under 5% of the media"), Status.IsCycled() && Status.HasGrown() && Status.GetProgress() == 1.0
		&& Status.HasAmmoniaBacteria() && Status.HasNitriteBacteria());

	// A filter that is not running keeps its bacteria, but they take no waste.
	Tank.Filters[0].bPowered = true;
	Tank.Filters[0].CurrentFlowLph = 500.0;
	Status = Assess(Tank);
	TestTrue(TEXT("Running: filtering, taking waste"), Status.bFiltering && Status.ComfortableWasteMgNPerDay > 0.0);
	Tank.Filters[0].bPowered = false;
	Status = Assess(Tank);
	TestTrue(TEXT("Switched off: still cycled, its bacteria counted, but taking no waste"), Status.IsCycled() && !Status.bFiltering && Status.ComfortableWasteMgNPerDay == 0.0
		&& FMath::IsNearlyEqual(Status.AmmoniaBacteriaMgNPerDay, 20.0));
	Tank.Filters[0].bPowered = true;
	Tank.Filters[0].CurrentFlowLph = 0.0;
	TestFalse(TEXT("...and so with no flow"), Assess(Tank).bFiltering);
	Tank.Filters[0].CurrentFlowLph = 500.0;
	NoBio.Filters[0].CurrentFlowLph = 500.0;
	TestFalse(TEXT("Without media for bacteria, a running filter is not filtering for them"), Assess(NoBio).bFiltering);

	// Readings at Caution: grown, but catching up.
	Tank.Water.AmmoniaMgN = 0.3 / AquariaUnits::NitrogenToAmmoniaNH3 * Tank.Water.VolumeL;
	Status = Assess(Tank);
	TestTrue(TEXT("Ammonia at Caution: catching up, not cycled"), Status.Stage == EAquariaCycleStage::CatchingUp && Status.HasGrown() && !Status.IsCycled() && Status.GetProgress() == 1.0);
	Tank.Water.AmmoniaMgN = 0.0;
	Tank.Water.NitriteMgN = 0.3 / AquariaUnits::NitrogenToNitriteNO2 * Tank.Water.VolumeL;
	TestTrue(TEXT("Nitrite at Caution: catching up"), Assess(Tank).Stage == EAquariaCycleStage::CatchingUp);
	Tank.Water.NitriteMgN = 0.2 / AquariaUnits::NitrogenToNitriteNO2 * Tank.Water.VolumeL;
	TestTrue(TEXT("Nitrite just under Caution: cycled"), Assess(Tank).IsCycled());
	Tank.Water.NitriteMgN = 0.0;

	// The small filter: half its 40 mg N a day is 20, as the panels asked before M33; exactly half counts.
	FAquariaTankState Nano = MakeNewTank(36.5, MakeInternalSpec());
	SetMaturity(Nano, 0.5, 0.5);
	Status = Assess(Nano);
	TestTrue(TEXT("The sponge at half maturity is cycled"), Status.IsCycled() && FMath::IsNearlyEqual(Status.NeededMgNPerDay, 20.0));
	SetMaturity(Nano, 0.5, 0.49);
	TestTrue(TEXT("...and just under it is not"), Assess(Nano).Stage == EAquariaCycleStage::Nitrite);

	// Media that cannot host the full need count at CycledMaturity of what they hold.
	FAquariaFilterModelSpec Tiny = MakeInternalSpec();
	Tiny.MediaSlots[0].BioCapacityMgNPerDay = 8.0;
	FAquariaTankState Small = MakeNewTank(20.0, Tiny);
	SetMaturity(Small, 0.5, 0.5);
	Status = Assess(Small);
	TestTrue(TEXT("8 mg N a day of media needs 4 of each group"), FMath::IsNearlyEqual(Status.NeededMgNPerDay, 4.0) && Status.IsCycled());

	// Two filters: their bacteria add up.
	FAquariaTankState Two = MakeNewTank(148.0, MakeInternalSpec());
	FAquariaTankSimulator::InstallFilter(Two, MakeInternalSpec(), FGuid::NewGuid());
	SetMaturity(Two, 0.25, 0.25);
	Status = Assess(Two);
	TestTrue(TEXT("Two sponges a quarter grown: 10 + 10, cycled"), FMath::IsNearlyEqual(Status.AmmoniaBacteriaMgNPerDay, 20.0) && FMath::IsNearlyEqual(Status.NeededMgNPerDay, 20.0) && Status.IsCycled());

	// With fish in, what takes their waste at the Caution reading is enough: bacteria settle to the
	// waste they get, so a tank stocked lightly is not sent back to cycling.
	{
		FAquariaTankState Stocked = MakeNewTank(148.0, MakeCanisterSpec());
		AddFishSchool(Stocked, 2, 1.0, 0.0);
		const double NitriteAtCaution = FAquariaFiltration::Saturation(Guidance.NitriteCautionMgPerL / AquariaUnits::NitrogenToNitriteNO2, Tuning.NitriteHalfSaturationMgNPerL);
		const double ForFish = 2.0 * AquariaCycling::GetFishWasteMgNPerDay(1.0, Tuning) / NitriteAtCaution;
		SetMaturity(Stocked, 1.05 * ForFish / 440.0, 1.05 * ForFish / 440.0);
		Status = Assess(Stocked);
		TestEqual(TEXT("Two 1 g fish need what takes their waste at the nitrite Caution reading"), Status.NeededMgNPerDay, ForFish, 1e-9);
		TestTrue(FString::Printf(TEXT("...about 6 mg N a day, under the target (%.2f)"), ForFish), ForFish > 5.0 && ForFish < 7.0);
		TestTrue(TEXT("Stocked lightly, it is cycled with fewer bacteria than the target"), Status.IsCycled());
		SetMaturity(Stocked, 0.9 * ForFish / 440.0, 1.05 * ForFish / 440.0);
		TestTrue(TEXT("...but not with fewer than its fish need"), Assess(Stocked).Stage == EAquariaCycleStage::Ammonia);
		AddFishSchool(Stocked, 30, 1.0, 0.0);
		TestEqual(TEXT("Stocked well, the target again"), Assess(Stocked).NeededMgNPerDay, Tuning.CycledBacteriaMgNPerDay, 1e-9);
		Stocked.Fish.Reset();
		TestEqual(TEXT("Empty, the target"), Assess(Stocked).NeededMgNPerDay, Tuning.CycledBacteriaMgNPerDay, 1e-9);
	}

	// Values that are not numbers count as nothing.
	FAquariaTankState Broken = MakeNewTank(148.0, MakeCanisterSpec());
	SetMaturity(Broken, 0.5, 0.5);
	Broken.Filters[0].MediaSlots[1].AobMaturity = std::numeric_limits<double>::quiet_NaN();
	Status = Assess(Broken);
	TestTrue(TEXT("A maturity that is not a number counts as none"), FMath::IsFinite(Status.AmmoniaBacteriaMgNPerDay) && FMath::IsNearlyEqual(Status.AmmoniaBacteriaMgNPerDay, 20.0) && Status.IsCycled());

	// The tuning's values are validated.
	FAquariaSimTuning Bad;
	Bad.CycledBacteriaMgNPerDay = 0.0;
	Bad.CycledMaturity = 1.5;
	Bad.CyclingFoodMgPerDay = -1.0;
	TArray<FString> Errors;
	TestFalse(TEXT("Bad cycling tuning is refused"), Bad.Validate(Errors));
	TestTrue(TEXT("...naming each value"), Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("CycledBacteriaMgNPerDay")); })
		&& Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("CycledMaturity")); })
		&& Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("CyclingFoodMgPerDay")); }));
	Errors.Reset();
	TestTrue(TEXT("The default tuning is valid"), FAquariaSimTuning().Validate(Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCyclingWasteTest, "Aquaria.Sim.Cycling.FishWasteAndRoom", AquariaSimTest::Flags)

bool FAquariaCyclingWasteTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	using namespace AquariaCyclingTestImpl;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;

	// 2% of a gram a day of food, 7% nitrogen, 70% of it not kept; plus 0.05 basal.
	TestEqual(TEXT("A gram of fish gives about 1 mg N a day"), AquariaCycling::GetFishWasteMgNPerDay(1.0, Tuning), 0.02 * 1000.0 * 0.07 * 0.7 + 0.05, 1e-12);
	TestEqual(TEXT("Waste grows with mass"), AquariaCycling::GetFishWasteMgNPerDay(4.0, Tuning), 4.0 * AquariaCycling::GetFishWasteMgNPerDay(1.0, Tuning), 1e-12);
	TestEqual(TEXT("No mass, no waste"), AquariaCycling::GetFishWasteMgNPerDay(0.0, Tuning), 0.0);
	TestEqual(TEXT("A negative mass makes none"), AquariaCycling::GetFishWasteMgNPerDay(-2.0, Tuning), 0.0);
	TestEqual(TEXT("A mass that is not a number makes none"), AquariaCycling::GetFishWasteMgNPerDay(std::numeric_limits<double>::quiet_NaN(), Tuning), 0.0);

	FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec());
	SetMaturity(Tank, 20.0 / 440.0, 20.0 / 440.0);
	AddFishSchool(Tank, 2, 1.0, 0.0);
	FAquariaCycleStatus Status = AquariaCycling::Assess(Tank, Tuning, Guidance);
	TestEqual(TEXT("The tank's waste is its living fish's"), Status.FishWasteMgNPerDay, 2.0 * AquariaCycling::GetFishWasteMgNPerDay(1.0, Tuning), 1e-12);

	// At 25 degC, pH 7.2 and plenty of oxygen: the nitrite converters at the Caution reading decide.
	const double OxygenFactor = FAquariaFiltration::Saturation(Tank.Water.GetDissolvedOxygenMgPerL(), Tuning.OxygenHalfSaturationMgPerL);
	const double NitriteAtCaution = FAquariaFiltration::Saturation(Guidance.NitriteCautionMgPerL / AquariaUnits::NitrogenToNitriteNO2, Tuning.NitriteHalfSaturationMgNPerL);
	TestEqual(TEXT("What they take is the nitrite converters at the Caution reading"), Status.ComfortableWasteMgNPerDay, 20.0 * NitriteAtCaution * OxygenFactor, 1e-9);
	AddInfo(FString::Printf(TEXT("20 mg N a day of each group takes %.2f mg N a day of fish waste (%.0f%%): about %.1f g of fish"),
		Status.ComfortableWasteMgNPerDay, 100.0 * Status.ComfortableWasteMgNPerDay / 20.0, Status.ComfortableWasteMgNPerDay / AquariaCycling::GetFishWasteMgNPerDay(1.0, Tuning)));
	TestEqual(TEXT("The room left is that less the fish's waste"), Status.GetRoomForWasteMgNPerDay(), Status.ComfortableWasteMgNPerDay - Status.FishWasteMgNPerDay, 1e-12);
	const int32 Neons = AquariaCycling::GetRoomForFish(Status, 0.5, Tuning);
	TestEqual(TEXT("Room for fish is the room over each one's waste, rounded down"), Neons, FMath::FloorToInt32(Status.GetRoomForWasteMgNPerDay() / AquariaCycling::GetFishWasteMgNPerDay(0.5, Tuning)));
	TestTrue(TEXT("...a handful of small fish"), Neons >= 3 && Neons <= 20);
	TestEqual(TEXT("A fish of no mass takes no room"), AquariaCycling::GetRoomForFish(Status, 0.0, Tuning), 0);

	// Cold or acid water slows the bacteria, and a stopped filter takes nothing.
	FAquariaTankState Cold = Tank;
	Cold.Water.TemperatureC = 20.0;
	TestTrue(TEXT("Colder water: they take less"), AquariaCycling::Assess(Cold, Tuning, Guidance).ComfortableWasteMgNPerDay < Status.ComfortableWasteMgNPerDay * 0.8);
	FAquariaTankState Acid = Tank;
	Acid.Water.Ph = 6.0;
	TestTrue(TEXT("Acid water: they take a tenth"), FMath::IsNearlyEqual(AquariaCycling::Assess(Acid, Tuning, Guidance).ComfortableWasteMgNPerDay, Status.ComfortableWasteMgNPerDay * Tuning.NitrificationLowPhFactor, 1e-9));
	FAquariaTankState Off = Tank;
	Off.Filters[0].bPowered = false;
	const FAquariaCycleStatus OffStatus = AquariaCycling::Assess(Off, Tuning, Guidance);
	TestTrue(TEXT("A filter that is off keeps its bacteria but takes no waste"), OffStatus.IsCycled() && OffStatus.ComfortableWasteMgNPerDay == 0.0 && OffStatus.GetRoomForWasteMgNPerDay() == 0.0);
	TestEqual(TEXT("...so no fish fit"), AquariaCycling::GetRoomForFish(OffStatus, 0.5, Tuning), 0);

	// More fish than the bacteria take: no room, never negative.
	AddFishSchool(Tank, 20, 2.0, 0.0);
	Status = AquariaCycling::Assess(Tank, Tuning, Guidance);
	TestTrue(TEXT("Overloaded: no room left"), Status.FishWasteMgNPerDay > Status.ComfortableWasteMgNPerDay && Status.GetRoomForWasteMgNPerDay() == 0.0 && AquariaCycling::GetRoomForFish(Status, 0.5, Tuning) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCyclingEmptyTankTest, "Aquaria.Sim.Cycling.EmptyTankCycles", AquariaSimTest::Flags)

bool FAquariaCyclingEmptyTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	using namespace AquariaCyclingTestImpl;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	constexpr int32 Days = 90;
	// The panels' promise (FAquariaSimTuning::CyclingFoodMgPerDay): about six weeks, heated.
	constexpr double PromisedDays = 45.0;

	// Each format the room sells, bought and heated to 25 degC, fed the advised food.
	struct FCase
	{
		const TCHAR* Name;
		double VolumeL;
		FAquariaFilterModelSpec Filter;
	};
	const FCase Cases[] = {
		{ TEXT("Nano 45, compact internal filter"), 36.5, MakeInternalSpec() },
		{ TEXT("Cube 60, compact internal filter"), 69.0, MakeInternalSpec() },
		{ TEXT("Classic 100, compact canister"), 148.0, MakeCanisterSpec() },
		{ TEXT("Classic 120, compact canister"), 227.0, MakeCanisterSpec() },
	};
	for (const FCase& Case : Cases)
	{
		FAquariaTankState Tank = MakeNewTank(Case.VolumeL, Case.Filter);
		const FCycleRun Run = RunCycle(Tank, Tuning, Guidance, Tuning.CyclingFoodMgPerDay, Days, true);
		AddInfo(FString::Printf(TEXT("%s, %.0f mg of food a day at 25 degC: %s"), Case.Name, Tuning.CyclingFoodMgPerDay, *Describe(Run)));
		TestTrue(FString::Printf(TEXT("%s: cycles on the advised food within %.0f days"), Case.Name, PromisedDays), Run.CycledDay > 0.0 && Run.CycledDay <= PromisedDays);
		TestTrue(FString::Printf(TEXT("%s: the cycle shows (ammonia, then nitrite, read above Caution)"), Case.Name),
			Run.PeakAmmonia > Guidance.AmmoniaCautionMgPerL || Run.PeakNitrite > Guidance.NitriteCautionMgPerL);
		// Two weeks more, fed the same, while the player brings fish: it stays cycled. (Fed so for
		// months without a water change, a small tank's KH runs out and its pH falls, which slows the
		// bacteria: the Water panel's KH advice covers that.)
		const FCycleRun After = RunCycle(Tank, Tuning, Guidance, Tuning.CyclingFoodMgPerDay, 14, false);
		AddInfo(FString::Printf(TEXT("  two weeks later: bacteria %.1f / %.1f mg N/day, ammonia %.3f, nitrite %.3f mg/L, KH %.2f, pH %.2f"),
			After.End.AmmoniaBacteriaMgNPerDay, After.End.NitriteBacteriaMgNPerDay, FAquariaWaterGuidance::GetAmmoniaMgPerL(Tank.Water), FAquariaWaterGuidance::GetNitriteMgPerL(Tank.Water),
			Tank.Water.GetKhDkh(), Tank.Water.Ph));
		TestTrue(FString::Printf(TEXT("%s: still cycled two weeks later, fed the same"), Case.Name), After.End.IsCycled());
		FString Problem;
		TestTrue(FString::Printf(TEXT("%s: the state stays valid (%s)"), Case.Name, *Problem), IsTankValid(Tank, Problem));
	}

	// The canister cycles with most of its media unused: the old test (half of each filter's media) would never pass on this food.
	{
		FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec());
		const FCycleRun Run = RunCycle(Tank, Tuning, Guidance, Tuning.CyclingFoodMgPerDay, Days, false);
		TestTrue(TEXT("The canister's bacteria stay well under half its media"), Run.End.AmmoniaBacteriaMgNPerDay < 0.5 * Run.End.CapacityMgNPerDay && Run.End.NitriteBacteriaMgNPerDay < 0.5 * Run.End.CapacityMgNPerDay);
	}

	// Unheated, at the room's 21 degC, it takes longer (reported only: the panels advise a heater first).
	{
		FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec(), 21.0);
		const FCycleRun Run = RunCycle(Tank, Tuning, Guidance, Tuning.CyclingFoodMgPerDay, Days, true);
		AddInfo(FString::Printf(TEXT("Classic 100 unheated at 21 degC: %s"), *Describe(Run)));
		TestTrue(TEXT("Unheated, it still cycles within the run"), Run.CycledDay > 0.0);
	}

	// Without food nothing grows: an empty tank left alone never cycles.
	{
		FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec());
		const FCycleRun Run = RunCycle(Tank, Tuning, Guidance, 0.0, 30, true);
		TestTrue(TEXT("Unfed, it is still at the ammonia stage after 30 days"), Run.CycledDay < 0.0 && Run.End.Stage == EAquariaCycleStage::Ammonia && Run.End.AmmoniaBacteriaMgNPerDay < 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCyclingStockingTest, "Aquaria.Sim.Cycling.StockingWithinWhatTheBacteriaTake", AquariaSimTest::Flags)

bool FAquariaCyclingStockingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	using namespace AquariaCyclingTestImpl;
	// What the panels promise: fish within what the bacteria take keep ammonia and nitrite Safe;
	// three times as many raise a reading past Caution for a while (a mini-cycle), until the bacteria
	// grow to them. Nothing harms the fish here: the water is what is checked.
	const FAquariaSimTuning Tuning = WithoutFishHarm();
	const FAquariaWaterGuidance Guidance;
	constexpr double FishMassG = 1.0;
	constexpr int32 Days = 28;

	struct FResult
	{
		int32 Fish = 0;
		double PeakAmmonia = 0.0;
		double PeakNitrite = 0.0;
		double DaysAboveCaution = 0.0;
		FAquariaCycleStatus End;
	};
	auto Stock = [&](double Share)
	{
		FResult Result;
		// A canister just cycled: each group at the 20 mg N a day needed.
		FAquariaTankState Tank = MakeNewTank(148.0, MakeCanisterSpec());
		SetMaturity(Tank, 20.0 / 440.0, 20.0 / 440.0);
		const FAquariaCycleStatus Before = AquariaCycling::Assess(Tank, Tuning, Guidance);
		Result.Fish = FMath::Max(1, FMath::FloorToInt32(Share * Before.ComfortableWasteMgNPerDay / AquariaCycling::GetFishWasteMgNPerDay(FishMassG, Tuning)));
		AddFishSchool(Tank, Result.Fish, FishMassG, 1.0);
		for (int32 Quarter = 0; Quarter < Days * 4; ++Quarter)
		{
			FAquariaTankSimulator::Feed(Tank, Tuning, FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning) / 4.0);
			for (int32 HourIndex = 0; HourIndex < 6; ++HourIndex)
			{
				RunFor(Tank, Tuning, Hour);
				const double Ammonia = FAquariaWaterGuidance::GetAmmoniaMgPerL(Tank.Water);
				const double Nitrite = FAquariaWaterGuidance::GetNitriteMgPerL(Tank.Water);
				Result.PeakAmmonia = FMath::Max(Result.PeakAmmonia, Ammonia);
				Result.PeakNitrite = FMath::Max(Result.PeakNitrite, Nitrite);
				if (Ammonia >= Guidance.AmmoniaCautionMgPerL || Nitrite >= Guidance.NitriteCautionMgPerL)
				{
					Result.DaysAboveCaution += 1.0 / 24.0;
				}
			}
		}
		Result.End = AquariaCycling::Assess(Tank, Tuning, Guidance);
		return Result;
	};

	const FResult Within = Stock(0.9);
	const FResult Over = Stock(3.0);
	AddInfo(FString::Printf(TEXT("%d fish of 1 g (90%% of what the bacteria take): peaks ammonia %.3f, nitrite %.3f mg/L; %.1f days at Caution or worse; bacteria at the end %.1f / %.1f mg N/day"),
		Within.Fish, Within.PeakAmmonia, Within.PeakNitrite, Within.DaysAboveCaution, Within.End.AmmoniaBacteriaMgNPerDay, Within.End.NitriteBacteriaMgNPerDay));
	AddInfo(FString::Printf(TEXT("%d fish of 1 g (three times as many): peaks ammonia %.3f, nitrite %.3f mg/L; %.1f days at Caution or worse; bacteria at the end %.1f / %.1f mg N/day"),
		Over.Fish, Over.PeakAmmonia, Over.PeakNitrite, Over.DaysAboveCaution, Over.End.AmmoniaBacteriaMgNPerDay, Over.End.NitriteBacteriaMgNPerDay));
	TestTrue(TEXT("Within what they take, ammonia and nitrite stay Safe"), Within.DaysAboveCaution == 0.0);
	TestTrue(TEXT("Three times as many raise a reading past Caution"), Over.DaysAboveCaution > 0.0);
	TestTrue(TEXT("...until the bacteria grow to them"), Over.End.IsCycled() && Over.End.ComfortableWasteMgNPerDay > Over.End.FishWasteMgNPerDay);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
