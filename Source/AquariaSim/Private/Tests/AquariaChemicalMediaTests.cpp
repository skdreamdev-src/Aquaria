#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaFiltration.h"
#include "AquariaSimulation.h"
#include "AquariaTankSimulator.h"

// Chemical filtration and dissolved organics (M11): activated carbon takes up the dissolved
// organics (tannins, yellowing) that tint the water, zeolite takes up ammonium; each takes only its
// target, fills up and is replaced; the organics come from decaying waste and driftwood.

namespace AquariaChemicalMediaTest
{
	using namespace AquariaSimTest;

	/** Nothing but the process under test: no algae, decay, breakdown of organics or bacteria growth. */
	FAquariaSimTuning Quiet()
	{
		FAquariaSimTuning Tuning = WithoutAlgae();
		Tuning.OrganicDecayPerDay = 0.0;
		Tuning.DissolvedOrganicsBreakdownPerDay = 0.0;
		Tuning.AobGrowthPerDay = 0.0;
		Tuning.NobGrowthPerDay = 0.0;
		Tuning.StarvationDecayPerDay = 0.0;
		return Tuning;
	}

	/** A filter whose only medium is Medium (700 L/h). */
	FAquariaFilterModelSpec OneMediumFilter(const FAquariaMediaSlotSpec& Medium)
	{
		FAquariaFilterModelSpec Model;
		Model.ModelId = TEXT("filter.example.one_medium");
		Model.NominalFlowLph = 700.0;
		Model.MediaSlots = { Medium };
		return Model;
	}

	/** The alkalinity the nitrogen cycle's protons account for (excretion, decay, nitrification, plant and algae uptake), mg CaCO3. */
	double AlkalinityFromNitrogen(const FAquariaStepReport& Report)
	{
		return AquariaUnits::AlkalinityPerNitrogen * (Report.AmmoniaExcretedMgN + Report.AmmoniaFromDecayMgN - 2.0 * Report.AmmoniaOxidizedMgN
			- Report.PlantAmmoniaUptakeMgN + Report.PlantNitrateUptakeMgN - Report.AlgaeAmmoniaUptakeMgN + Report.AlgaeNitrateUptakeMgN);
	}

	FAquariaMediaSlotState& OnlySlot(FAquariaTankState& Tank)
	{
		return Tank.Filters[0].MediaSlots[0];
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaChemicalTargetsTest, "Aquaria.Sim.ChemicalMedia.TakesOnlyItsTarget", AquariaSimTest::Flags)

bool FAquariaChemicalTargetsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	const FAquariaSimTuning Tuning = Quiet();
	for (const bool bCarbon : { true, false })
	{
		FAquariaTankState Tank = MakeTank();
		FAquariaTankSimulator::InstallFilter(Tank, OneMediumFilter(bCarbon ? MakeCarbonSpec() : MakeZeoliteSpec()), FGuid::NewGuid());
		const double VolumeL = Tank.Water.VolumeL;
		Tank.Water.AmmoniaMgN = 0.5 * VolumeL;
		Tank.Water.NitriteMgN = 0.3 * VolumeL;
		Tank.Water.NitrateMgN = 10.0 * VolumeL;
		Tank.Water.DissolvedOrganicsMg = 5.0 * VolumeL;
		const FAquariaWaterState Before = Tank.Water;
		const double SystemNitrogenBefore = Tank.GetSystemNitrogenMgN();
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Hour);
		const FAquariaWaterState& After = Tank.Water;
		const TCHAR* Name = bCarbon ? TEXT("Activated carbon") : TEXT("Zeolite");
		if (bCarbon)
		{
			TestTrue(TEXT("Activated carbon takes up dissolved organics"), After.DissolvedOrganicsMg < 0.9 * Before.DissolvedOrganicsMg);
			TestEqual(TEXT("...as much as the report says"), Before.DissolvedOrganicsMg - After.DissolvedOrganicsMg, Report.DissolvedOrganicsAdsorbedMg, 1e-9);
			TestEqual(TEXT("...which is what it holds"), OnlySlot(Tank).ChemicalLoad, Report.DissolvedOrganicsAdsorbedMg, 1e-9);
			TestEqual(TEXT("...and not ammonia"), After.AmmoniaMgN, Before.AmmoniaMgN);
			TestEqual(TEXT("...nor does it count as holding nitrogen"), OnlySlot(Tank).GetHeldAmmoniaMgN(), 0.0);
		}
		else
		{
			TestTrue(TEXT("Zeolite takes up ammonia"), After.AmmoniaMgN < 0.9 * Before.AmmoniaMgN);
			TestEqual(TEXT("...as much as the report says"), Before.AmmoniaMgN - After.AmmoniaMgN, Report.AmmoniaAdsorbedMgN, 1e-9);
			TestEqual(TEXT("...which it holds as nitrogen"), OnlySlot(Tank).GetHeldAmmoniaMgN(), Report.AmmoniaAdsorbedMgN, 1e-9);
			TestEqual(TEXT("...and not dissolved organics"), After.DissolvedOrganicsMg, Before.DissolvedOrganicsMg);
			// Ion exchange trades ammonium for another cation: the carbonate buffer is untouched.
			TestEqual(TEXT("...without changing the alkalinity"), After.AlkalinityMgCaCO3, Before.AlkalinityMgCaCO3);
		}
		TestEqual(FString::Printf(TEXT("%s: nitrite untouched"), Name), After.NitriteMgN, Before.NitriteMgN);
		TestEqual(FString::Printf(TEXT("%s: nitrate untouched"), Name), After.NitrateMgN, Before.NitrateMgN);
		TestEqual(FString::Printf(TEXT("%s: the tank's nitrogen is unchanged (held in the medium counts)"), Name), Tank.GetSystemNitrogenMgN(), SystemNitrogenBefore, 1e-9);
	}

	// An inert medium (a save made before chemical media acted) takes up nothing.
	FAquariaMediaSlotSpec Inert = MakeCarbonSpec();
	Inert.ChemicalTarget = EAquariaChemicalTarget::None;
	FAquariaTankState Tank = MakeTank();
	FAquariaTankSimulator::InstallFilter(Tank, OneMediumFilter(Inert), FGuid::NewGuid());
	Tank.Water.DissolvedOrganicsMg = 1000.0;
	RunFor(Tank, Tuning, Hour);
	TestEqual(TEXT("A chemical medium without a target takes up nothing"), Tank.Water.DissolvedOrganicsMg, 1000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaChemicalSaturationTest, "Aquaria.Sim.ChemicalMedia.FillsUpAndIsReplaced", AquariaSimTest::Flags)

bool FAquariaChemicalSaturationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	AddExpectedMessagePlain(TEXT("ReplaceMedia: medium"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("ReplaceMedia: filter"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const FAquariaSimTuning Tuning = Quiet();

	// A half-full medium takes up half as much as a fresh one from the same water.
	{
		FAquariaTankState Fresh = MakeTank();
		FAquariaTankSimulator::InstallFilter(Fresh, OneMediumFilter(MakeCarbonSpec(10000.0)), FGuid::NewGuid());
		Fresh.Water.DissolvedOrganicsMg = 1000.0;
		FAquariaTankState HalfFull = Fresh;
		OnlySlot(HalfFull).ChemicalLoad = 5000.0;
		const double TakenFresh = FAquariaTankSimulator::Step(Fresh, Tuning, StepSeconds).DissolvedOrganicsAdsorbedMg;
		const double TakenHalf = FAquariaTankSimulator::Step(HalfFull, Tuning, StepSeconds).DissolvedOrganicsAdsorbedMg;
		TestTrue(TEXT("A fresh medium takes some up in a step"), TakenFresh > 0.0);
		TestEqual(TEXT("A half-full medium takes half as much"), TakenHalf / TakenFresh, 0.5, 1e-9);
	}

	// A small medium in water with plenty to take: it fills to its capacity and then stops.
	FAquariaTankState Tank = MakeTank();
	FAquariaTankSimulator::InstallFilter(Tank, OneMediumFilter(MakeCarbonSpec(100.0, 0.8)), FGuid::NewGuid());
	Tank.Water.DissolvedOrganicsMg = 2500.0;
	RunFor(Tank, Tuning, 2.0 * Day);
	FAquariaMediaSlotState& Slot = OnlySlot(Tank);
	TestTrue(FString::Printf(TEXT("After two days it is nearly full (%.4f)"), Slot.GetChemicalSaturation()), Slot.GetChemicalSaturation() > 0.99);
	TestTrue(TEXT("...and never holds more than its capacity"), Slot.ChemicalLoad <= Slot.ChemicalCapacity);
	TestEqual(TEXT("...all of it taken from the water"), 2500.0 - Tank.Water.DissolvedOrganicsMg, Slot.ChemicalLoad, 1e-9);
	Slot.ChemicalLoad = Slot.ChemicalCapacity;
	const double Organics = Tank.Water.DissolvedOrganicsMg;
	const FAquariaStepReport Full = RunFor(Tank, Tuning, Hour);
	TestEqual(TEXT("A used-up medium takes up nothing more"), Full.DissolvedOrganicsAdsorbedMg, 0.0);
	TestEqual(TEXT("...so the water keeps its organics"), Tank.Water.DissolvedOrganicsMg, Organics);

	const FGuid FilterId = Tank.Filters[0].FilterId;
	const FGuid SlotId = OnlySlot(Tank).SlotId;
	TestTrue(TEXT("Rinsing a chemical medium is allowed"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SlotId, EAquariaMediaCleaning::RinseInTapWater));
	TestEqual(TEXT("...but does nothing for what it holds"), OnlySlot(Tank).ChemicalLoad, OnlySlot(Tank).ChemicalCapacity);
	TestTrue(TEXT("Replacing it"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SlotId, EAquariaMediaCleaning::Replace));
	TestEqual(TEXT("...gives a fresh medium"), OnlySlot(Tank).ChemicalLoad, 0.0);
	TestTrue(TEXT("...which takes up organics again"), RunFor(Tank, Tuning, Hour).DissolvedOrganicsAdsorbedMg > 0.0);

	// Another kind of medium in the same slot: the old one leaves with what it held.
	OnlySlot(Tank).ChemicalLoad = 0.0;
	TestTrue(TEXT("Zeolite goes in place of the carbon"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, SlotId, MakeZeoliteSpec()));
	TestTrue(TEXT("...in the same slot, now holding zeolite"), OnlySlot(Tank).SlotId == SlotId && OnlySlot(Tank).MediaId == MakeZeoliteSpec().MediaId
		&& OnlySlot(Tank).ChemicalTarget == EAquariaChemicalTarget::Ammonia && OnlySlot(Tank).ChemicalLoad == 0.0);
	OnlySlot(Tank).ChemicalLoad = 120.0;
	const double SystemBefore = Tank.GetSystemNitrogenMgN();
	const double RemovedBefore = Tank.Ledger.RemovedByMaintenanceMgN;
	TestTrue(TEXT("Carbon goes back in place of a loaded zeolite"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, SlotId, MakeCarbonSpec()));
	TestEqual(TEXT("...and the ammonia the zeolite held leaves the tank with it"), Tank.Ledger.RemovedByMaintenanceMgN - RemovedBefore, 120.0, 1e-9);
	TestEqual(TEXT("...as the tank's nitrogen shows"), SystemBefore - Tank.GetSystemNitrogenMgN(), 120.0, 1e-9);

	FAquariaMediaSlotSpec Sponge;
	Sponge.MediaId = TEXT("media.example.sponge");
	Sponge.Process = EAquariaFilterProcess::Mechanical;
	Sponge.DebrisCapacityMg = 1000.0;
	const FAquariaTankState Unchanged = Tank;
	TestFalse(TEXT("A sponge does not go in a chemical slot"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, SlotId, Sponge));
	FAquariaMediaSlotSpec Broken = MakeCarbonSpec();
	Broken.ChemicalEfficiency = 2.0;
	TestFalse(TEXT("An unusable medium is refused"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, SlotId, Broken));
	TestFalse(TEXT("An unknown slot is refused"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, FGuid::NewGuid(), MakeCarbonSpec()));
	FString Difference;
	TestTrue(FString::Printf(TEXT("...each changing nothing (%s)"), *Difference), AreTanksIdentical(Unchanged, Tank, Difference));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaZeoliteBalanceTest, "Aquaria.Sim.ChemicalMedia.ZeoliteNitrogenAndProtons", AquariaSimTest::Flags)

bool FAquariaZeoliteBalanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	// A young, stocked tank fed daily with zeolite in the chemical slot, replaced on day 5. Every day
	// the tank's nitrogen changes by what the ledger records, and the alkalinity by the nitrogen
	// cycle's protons alone: the zeolite's ammonia is held, not lost, and its exchange moves no protons.
	const FAquariaSimTuning Tuning = WithoutFishHarm();
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 0.1, 0.05);
	AddFishSchool(Tank, 12, 2.0, 1.0);
	const FGuid FilterId = Tank.Filters[0].FilterId;
	const FGuid SlotId = Tank.Filters[0].MediaSlots[CarbonSlot].SlotId;
	TestTrue(TEXT("Zeolite goes in the chemical slot"), FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, FilterId, SlotId, MakeZeoliteSpec(2000.0)));
	double WorstNitrogen = 0.0;
	double WorstProtons = 0.0;
	double Adsorbed = 0.0;
	double HeldAtReplacement = 0.0;
	for (int32 DayIndex = 0; DayIndex < 10; ++DayIndex)
	{
		if (DayIndex == 5)
		{
			HeldAtReplacement = Tank.Filters[0].MediaSlots[CarbonSlot].GetHeldAmmoniaMgN();
			FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SlotId, EAquariaMediaCleaning::Replace);
		}
		FAquariaTankSimulator::Feed(Tank, Tuning, 300.0);
		const double SystemBefore = Tank.GetSystemNitrogenMgN();
		const double NetBefore = Tank.Ledger.GetNetAddedMgN();
		const double AlkalinityBefore = Tank.Water.AlkalinityMgCaCO3;
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
		Adsorbed += Report.AmmoniaAdsorbedMgN;
		WorstNitrogen = FMath::Max(WorstNitrogen, FMath::Abs((Tank.GetSystemNitrogenMgN() - SystemBefore) - (Tank.Ledger.GetNetAddedMgN() - NetBefore)));
		WorstProtons = FMath::Max(WorstProtons, FMath::Abs((Tank.Water.AlkalinityMgCaCO3 - AlkalinityBefore) - AlkalinityFromNitrogen(Report)));
	}
	AddInfo(FString::Printf(TEXT("10 days: zeolite took up %.1f mg N (%.1f held when replaced on day 5); worst daily mismatch %.2g mg N, %.2g mg CaCO3"),
		Adsorbed, HeldAtReplacement, WorstNitrogen, WorstProtons));
	TestTrue(TEXT("The zeolite took up ammonia"), Adsorbed > 0.0 && HeldAtReplacement > 0.0);
	TestTrue(TEXT("The tank's nitrogen changed by what the ledger records, every day (replacement included)"), WorstNitrogen <= 1e-6);
	TestTrue(TEXT("The alkalinity changed by the nitrogen cycle's protons alone, every day"), WorstProtons <= 1e-6);
	TestEqual(TEXT("Nothing was corrected"), Tank.InvalidValueCorrections, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaZeoliteNewTankTest, "Aquaria.Sim.Scenario.ZeoliteInANewTank", AquariaSimTest::Flags)

bool FAquariaZeoliteNewTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	// Two new tanks, stocked and fed alike; one has zeolite in its chemical slot. The zeolite holds
	// the ammonia down while the bacteria establish, and for the same reason they establish more
	// slowly: they get less to eat. A trade-off, not a free fix.
	const FAquariaSimTuning Tuning = WithoutFishHarm(WithoutAlgae());
	struct FOutcome
	{
		double MaxAmmoniaMgNPerL = 0.0;
		double AobMaturity = 0.0;
		double Adsorbed = 0.0;
	};
	auto Run = [&](bool bZeolite)
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		AddFishSchool(Tank, 12, 2.0, 1.0);
		if (bZeolite)
		{
			FAquariaTankSimulator::ReplaceMedia(Tank, Tuning, Tank.Filters[0].FilterId, Tank.Filters[0].MediaSlots[CarbonSlot].SlotId, MakeZeoliteSpec(3000.0));
		}
		FOutcome Outcome;
		for (int32 DayIndex = 0; DayIndex < 14; ++DayIndex)
		{
			FAquariaTankSimulator::Feed(Tank, Tuning, 300.0);
			for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
			{
				Outcome.Adsorbed += RunFor(Tank, Tuning, Hour).AmmoniaAdsorbedMgN;
				Outcome.MaxAmmoniaMgNPerL = FMath::Max(Outcome.MaxAmmoniaMgNPerL, Tank.Water.GetAmmoniaMgNPerL());
			}
		}
		double Aob = 0.0;
		double Nob = 0.0;
		FAquariaFiltration::GetBacterialMaturity(Tank.Filters[0], Aob, Nob);
		Outcome.AobMaturity = Aob;
		return Outcome;
	};
	const FOutcome Without = Run(false);
	const FOutcome With = Run(true);
	AddInfo(FString::Printf(TEXT("14 days, new tank: without zeolite ammonia peaks at %.3f mg N/L, ammonia bacteria %.0f%% mature; with zeolite (%.0f mg N taken up) %.3f mg N/L, %.0f%%"),
		Without.MaxAmmoniaMgNPerL, 100.0 * Without.AobMaturity, With.Adsorbed, With.MaxAmmoniaMgNPerL, 100.0 * With.AobMaturity));
	TestTrue(TEXT("Zeolite holds a new tank's ammonia peak down"), With.MaxAmmoniaMgNPerL < 0.75 * Without.MaxAmmoniaMgNPerL);
	TestTrue(TEXT("...and the bacteria establish more slowly with it"), With.AobMaturity < Without.AobMaturity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaOrganicsTest, "Aquaria.Sim.Organics.SourcesAndSinks", AquariaSimTest::Flags)

bool FAquariaOrganicsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	// Decaying waste leaves a share of its mass as dissolved organics.
	{
		FAquariaSimTuning Tuning = Quiet();
		Tuning.OrganicDecayPerDay = 0.2;
		FAquariaTankState Tank = MakeTank();
		Tank.Water.SuspendedDegradableMg = 1000.0;
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
		TestTrue(TEXT("Waste decayed"), Report.DegradableDecayedMg > 0.0);
		TestEqual(TEXT("...leaving DecayDissolvedOrganicsFraction of it dissolved"), Report.DissolvedOrganicsFromDecayMg, Report.DegradableDecayedMg * Tuning.DecayDissolvedOrganicsFraction, 1e-9);
		TestEqual(TEXT("...in the water"), Tank.Water.DissolvedOrganicsMg, Report.DissolvedOrganicsFromDecayMg, 1e-9);
	}
	// Driftwood releases what it has left at its rate; bacteria break the organics down slowly.
	{
		FAquariaSimTuning Tuning = Quiet();
		FAquariaTankState Tank = MakeTank();
		FAquariaScapeItemState Wood;
		Wood.ItemId = FGuid::NewGuid();
		Wood.DefinitionId = TEXT("scape.example.driftwood");
		Wood.TanninRemainingMg = 1000.0;
		Wood.TanninReleasePerDay = 0.1;
		Tank.ScapeItems.Add(Wood);
		const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
		TestEqual(TEXT("Driftwood keeps exp(-rate) of its tannins after a day"), Tank.ScapeItems[0].TanninRemainingMg, 1000.0 * FMath::Exp(-0.1), 1e-6);
		TestEqual(TEXT("...and the rest is in the water"), Tank.Water.DissolvedOrganicsMg, 1000.0 * (1.0 - FMath::Exp(-0.1)), 1e-6);
		TestEqual(TEXT("...as the report says"), Report.TanninReleasedMg, Tank.Water.DissolvedOrganicsMg, 1e-9);

		Tuning.DissolvedOrganicsBreakdownPerDay = 0.02;
		Tank.ScapeItems.Reset();
		Tank.Water.DissolvedOrganicsMg = 1000.0;
		const FAquariaStepReport Breakdown = RunFor(Tank, Tuning, Day);
		TestEqual(TEXT("Bacteria break down 1 - exp(-0.02) of the organics a day"), Tank.Water.DissolvedOrganicsMg, 1000.0 * FMath::Exp(-0.02), 1e-6);
		TestEqual(TEXT("...as the report says"), Breakdown.DissolvedOrganicsBrokenDownMg, 1000.0 - Tank.Water.DissolvedOrganicsMg, 1e-9);
		FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.25);
		TestEqual(TEXT("A 25% water change takes a quarter of them"), Tank.Water.DissolvedOrganicsMg, 750.0 * FMath::Exp(-0.02), 1e-6);
	}
	// The tint: clarity and the light that reaches plants and algae.
	{
		const FAquariaSimTuning Tuning;
		FAquariaTankState Tank = MakeTank();
		TestEqual(TEXT("Water without organics lets all light through"), FAquariaTankSimulator::GetTintTransmission(Tank.Water, Tuning), 1.0);
		Tank.Water.DissolvedOrganicsMg = Tuning.TintScaleMgPerL * Tank.Water.VolumeL;
		const double Transmission = FAquariaTankSimulator::GetTintTransmission(Tank.Water, Tuning);
		TestEqual(TEXT("At TintScaleMgPerL it lets 1/e through"), Transmission, FMath::Exp(-1.0), 1e-12);
		TestEqual(TEXT("...which is its clarity, with no particles or algae"), FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning), 100.0 * Transmission, 1e-9);
		Tank.SimTimeSeconds = LightsOnTime();
		TestEqual(TEXT("...and the share of the lamp's light plants and algae get"), FAquariaTankSimulator::GetLightInWater(Tank, Tuning),
			FAquariaTankSimulator::GetLightLevel(Tank, Tuning) * Transmission, 1e-12);
		const FGuid PlantId = AddPlantItem(Tank, MakePlantSpec(), 0.5);
		const FAquariaPlantGrowthFactors Tinted = FAquariaTankSimulator::GetPlantGrowthFactors(Tank, *Tank.FindPlant(PlantId), Tuning);
		Tank.Water.DissolvedOrganicsMg = 0.0;
		const FAquariaPlantGrowthFactors Clear = FAquariaTankSimulator::GetPlantGrowthFactors(Tank, *Tank.FindPlant(PlantId), Tuning);
		TestTrue(TEXT("Plants get less light in tinted water"), Tinted.Light < Clear.Light);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaMediaCaptureTest, "Aquaria.Sim.Filtration.MediaCaptureEfficiency", AquariaSimTest::Flags)

bool FAquariaMediaCaptureTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	// Each mechanical medium catches its own share of the particulates that pass (M11): a fine pad
	// catches more than a coarse sponge in the same water.
	const FAquariaSimTuning Tuning = Quiet();
	auto Captured = [&](double Efficiency)
	{
		FAquariaMediaSlotSpec Medium;
		Medium.MediaId = TEXT("media.example.pad");
		Medium.Process = EAquariaFilterProcess::Mechanical;
		Medium.DebrisCapacityMg = 100000.0;
		Medium.CaptureEfficiency = Efficiency;
		FAquariaTankState Tank = MakeTank();
		FAquariaTankSimulator::InstallFilter(Tank, OneMediumFilter(Medium), FGuid::NewGuid());
		Tank.Water.SuspendedInertMg = 1000.0;
		return FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds).SolidsCapturedMg;
	};
	const double Coarse = Captured(0.6);
	const double Fine = Captured(0.9);
	TestTrue(TEXT("A coarse sponge catches particulates"), Coarse > 0.0);
	TestEqual(TEXT("A fine pad catches 0.9/0.6 as much in a step"), Fine / Coarse, 0.9 / 0.6, 1e-9);
	TestEqual(TEXT("A medium that catches nothing"), Captured(0.0), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTanninsStayTest, "Aquaria.Sim.Organics.TanninsStayWithTheItem", AquariaSimTest::Flags)

bool FAquariaTanninsStayTest::RunTest(const FString& Parameters)
{
	using namespace AquariaChemicalMediaTest;
	// An item's tannins are simulation state: moving it keeps what it has left; making it larger or
	// smaller scales that with its size (the square of its scale, like a plant's mass).
	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeTank();
	const FGuid TankId = Initial.TankId;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));
	FAquariaScapeItemState Wood;
	Wood.ItemId = FGuid::NewGuid();
	Wood.DefinitionId = TEXT("scape.example.driftwood");
	Wood.TanninRemainingMg = 1000.0;
	Wood.TanninReleasePerDay = 0.1;
	TestTrue(TEXT("The aquascape is set with the driftwood"), Simulation.SetScape(TankId, { Wood }, {}, 1.0));
	Simulation.RunSteps(static_cast<int32>(Day / FAquariaSimClock().StepSeconds));
	const double Left = Simulation.FindTank(TankId)->FindScapeItem(Wood.ItemId)->TanninRemainingMg;
	TestTrue(FString::Printf(TEXT("A day later it has released some (%.1f mg left)"), Left), Left < 1000.0 && Left > 800.0);

	FAquariaScapeItemState Moved = Wood; // the construction's copy, with the tannins it had when placed
	Moved.PositionCm.X += 5.0;
	TestTrue(TEXT("The driftwood is moved"), Simulation.PutScapeItem(TankId, Moved, nullptr));
	TestEqual(TEXT("...keeping what it has left"), Simulation.FindTank(TankId)->FindScapeItem(Wood.ItemId)->TanninRemainingMg, Left, 1e-9);
	Moved.Scale = 2.0;
	TestTrue(TEXT("The driftwood is made twice as large"), Simulation.PutScapeItem(TankId, Moved, nullptr));
	TestEqual(TEXT("...holding four times as much"), Simulation.FindTank(TankId)->FindScapeItem(Wood.ItemId)->TanninRemainingMg, 4.0 * Left, 1e-9);
	TestTrue(TEXT("The whole aquascape is set again"), Simulation.SetScape(TankId, { Wood }, {}, 1.0));
	TestEqual(TEXT("...and the item, back at scale 1, keeps its share"), Simulation.FindTank(TankId)->FindScapeItem(Wood.ItemId)->TanninRemainingMg, Left, 1e-9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
