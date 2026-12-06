// Filtration spec tests (Docs/FILTRATION_SYSTEM_SPEC.md section 12): installation, flow, clogging,
// pump failure, mechanical capture, and cleaning.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace AquariaFiltrationTests
{
	void AddParticulates(FAquariaWaterState& Water)
	{
		Water.SuspendedDegradableMg = 700.0;
		Water.SuspendedInertMg = 300.0;
		Water.SuspendedOrganicNMgN = 49.0;
	}

	double TotalDebrisMg(const FAquariaTankState& Tank)
	{
		double Total = 0.0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
			{
				Total += Slot.GetDebrisMg();
			}
		}
		return Total;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterInstallTest, "Aquaria.Sim.Filter.InstallAssignsTank", AquariaSimTest::Flags)

bool FAquariaFilterInstallTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaTankState Tank = MakeTank();
	const FGuid FilterId = FGuid::NewGuid();
	const FAquariaFilterModelSpec Spec = MakeCompactCanisterSpec();
	const FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Spec, FilterId);

	TestEqual(TEXT("Filter keeps the requested id"), Filter.FilterId, FilterId);
	TestEqual(TEXT("Filter is assigned to the tank it was installed in"), Filter.TankId, Tank.TankId);
	TestEqual(TEXT("Model id copied"), Filter.ModelId, Spec.ModelId);
	TestEqual(TEXT("Nominal flow copied"), Filter.NominalFlowLph, 700.0, 0.0);
	TestEqual(TEXT("One media slot per model slot"), Filter.MediaSlots.Num(), 3);
	TestTrue(TEXT("Media slots have unique, valid ids"),
		Filter.MediaSlots[0].SlotId.IsValid() && Filter.MediaSlots[0].SlotId != Filter.MediaSlots[1].SlotId && Filter.MediaSlots[1].SlotId != Filter.MediaSlots[2].SlotId);
	TestTrue(TEXT("New media start without bacteria"), Filter.MediaSlots[RingsSlot].AobMaturity == 0.0 && Filter.MediaSlots[RingsSlot].NobMaturity == 0.0);
	TestNotNull(TEXT("Tank can find the filter by id"), Tank.FindFilter(FilterId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterFlowRequiresPowerTest, "Aquaria.Sim.Filter.FlowRequiresPower", AquariaSimTest::Flags)

bool FAquariaFilterFlowRequiresPowerTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;

	FAquariaTankState Unpowered = MakeTankWithFilter();
	Unpowered.Filters[0].bPowered = false;
	FAquariaTankSimulator::Step(Unpowered, Tuning, StepSeconds);
	TestEqual(TEXT("Unpowered filter has no flow"), Unpowered.Filters[0].CurrentFlowLph, 0.0, 0.0);
	TestEqual(TEXT("Unpowered filter uses no energy"), Unpowered.Filters[0].EnergyUsedWh, 0.0, 0.0);

	FAquariaTankState Powered = MakeTankWithFilter();
	TestEqual(TEXT("A newly installed filter reports its flow before the first step"), Powered.Filters[0].CurrentFlowLph, 700.0, 1e-9);
	FAquariaTankSimulator::Step(Powered, Tuning, StepSeconds);
	TestEqual(TEXT("Powered clean filter runs at nominal flow"), Powered.Filters[0].CurrentFlowLph, 700.0, 1e-9);
	TestEqual(TEXT("Powered filter uses power x time"), Powered.Filters[0].EnergyUsedWh, 10.0 / 60.0, 1e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterCloggingReducesFlowTest, "Aquaria.Sim.Filter.CloggingReducesFlow", AquariaSimTest::Flags)

bool FAquariaFilterCloggingReducesFlowTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter();
	FAquariaFilterState& Filter = Tank.Filters[0];
	FAquariaMediaSlotState& Sponge = Filter.MediaSlots[SpongeSlot];

	double PreviousFlow = TNumericLimits<double>::Max();
	for (const double Load : { 0.0, 0.25, 0.5, 0.75, 1.0 })
	{
		Sponge.DebrisInertMg = Load * Sponge.DebrisCapacityMg;
		const double Flow = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning);
		TestTrue(FString::Printf(TEXT("Flow at %.0f%% load (%.2f L/h) is lower than at the previous load"), Load * 100.0, Flow), Flow < PreviousFlow);
		TestTrue(TEXT("Flow is never negative"), Flow >= 0.0);
		PreviousFlow = Flow;
	}

	Sponge.DebrisInertMg = 0.0;
	TestEqual(TEXT("Clean media: nominal flow"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning), 700.0, 1e-9);
	Sponge.DebrisInertMg = Sponge.DebrisCapacityMg;
	TestEqual(TEXT("Full media: flow reduced by MaxCloggingFlowLoss"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning), 700.0 * (1.0 - Tuning.MaxCloggingFlowLoss), 1e-9);
	Sponge.DebrisInertMg = 3.0 * Sponge.DebrisCapacityMg;
	TestEqual(TEXT("Overloaded media: flow does not drop further or go negative"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning), 700.0 * (1.0 - Tuning.MaxCloggingFlowLoss), 1e-9);

	FAquariaSimTuning TotalLoss = Tuning;
	TotalLoss.MaxCloggingFlowLoss = 1.0;
	TestEqual(TEXT("Even total clogging gives zero, not negative, flow"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, TotalLoss), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterPumpConditionTest, "Aquaria.Sim.Filter.PumpFailureStopsFlow", AquariaSimTest::Flags)

bool FAquariaFilterPumpConditionTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter();
	FAquariaFilterState& Filter = Tank.Filters[0];

	// A worn pump loses flow late in its life (M16): 1 - 0.4 x (1 - condition)^2 of its flow.
	Filter.PumpCondition = 0.5;
	TestEqual(TEXT("Half worn, the pump gives 90% of its flow"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning), 630.0, 1e-9);
	Filter.PumpCondition = 0.1;
	TestEqual(TEXT("Nearly worn out, 67.6%"), FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning), 700.0 * 0.676, 1e-9);

	Filter.PumpCondition = 0.0;
	AquariaFiltrationTests::AddParticulates(Tank.Water);
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("Failed pump: no flow"), Tank.Filters[0].CurrentFlowLph, 0.0, 0.0);
	TestEqual(TEXT("Failed pump: no particulates captured"), AquariaFiltrationTests::TotalDebrisMg(Tank), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterMechanicalCaptureTest, "Aquaria.Sim.Filter.MechanicalCapturesSolids", AquariaSimTest::Flags)

bool FAquariaFilterMechanicalCaptureTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter(/*bWithBiology*/ false);
	AquariaFiltrationTests::AddParticulates(Tank.Water);
	const double SolidsBefore = Tank.Water.GetSuspendedSolidsMg();
	const double ClarityBefore = FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning);

	const FAquariaStepReport Report = RunFor(Tank, Tuning, 2.0 * Hour);
	const double SolidsAfter = Tank.Water.GetSuspendedSolidsMg();
	const double Debris = AquariaFiltrationTests::TotalDebrisMg(Tank);

	TestTrue(FString::Printf(TEXT("Suspended solids fell from %.1f to %.1f mg (< 20%%)"), SolidsBefore, SolidsAfter), SolidsAfter < 0.2 * SolidsBefore);
	TestTrue(TEXT("Mechanical media accumulated debris"), Tank.Filters[0].MediaSlots[SpongeSlot].GetDebrisMg() > 0.0);
	TestTrue(TEXT("Report records captured solids"), Report.SolidsCapturedMg > 0.0);
	TestEqual(TEXT("Dry mass is conserved: suspended + debris + decomposed = initial"), SolidsAfter + Debris + Report.DegradableDecayedMg, SolidsBefore, 1e-6);
	TestTrue(TEXT("Clarity improved"), FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning) > ClarityBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterMechanicalNotChemicalTest, "Aquaria.Sim.Filter.MechanicalDoesNotRemoveDissolvedAmmonia", AquariaSimTest::Flags)

bool FAquariaFilterMechanicalNotChemicalTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	// Without algae: the filter's carbon clears the tint decay leaves (M11), and algae in clearer
	// water would take up a little more ammonia, which is not what this test is about.
	const FAquariaSimTuning Tuning = WithoutAlgae();

	FAquariaTankState Filtered = MakeTankWithFilter(/*bWithBiology*/ false);
	AquariaFiltrationTests::AddParticulates(Filtered.Water);
	Filtered.Water.AmmoniaMgN = 25.0;
	FAquariaTankState Unfiltered = Filtered;
	Unfiltered.Filters[0].bPowered = false;

	RunFor(Filtered, Tuning, 6.0 * Hour);
	RunFor(Unfiltered, Tuning, 6.0 * Hour);

	TestTrue(TEXT("Mechanical filtration improved clarity"), Filtered.Water.GetSuspendedSolidsMg() < Unfiltered.Water.GetSuspendedSolidsMg());
	TestEqual(TEXT("Dissolved ammonia is the same with and without mechanical filtration"), Filtered.Water.AmmoniaMgN, Unfiltered.Water.AmmoniaMgN, 1e-9);
	TestEqual(TEXT("No nitrite produced without biological media"), Filtered.Water.NitriteMgN, 0.0, 0.0);
	TestEqual(TEXT("No nitrate produced without biological media"), Filtered.Water.NitrateMgN, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterCleaningRestoresFlowTest, "Aquaria.Sim.Filter.CleaningRestoresMechanicalCapacity", AquariaSimTest::Flags)

bool FAquariaFilterCleaningRestoresFlowTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTankWithFilter();
	const FGuid FilterId = Tank.Filters[0].FilterId;
	const FGuid SpongeId = Tank.Filters[0].MediaSlots[SpongeSlot].SlotId;

	{
		FAquariaMediaSlotState& Sponge = Tank.Filters[0].MediaSlots[SpongeSlot];
		Sponge.DebrisInertMg = 0.9 * Sponge.DebrisCapacityMg * 0.6;
		Sponge.DebrisDegradableMg = 0.9 * Sponge.DebrisCapacityMg * 0.4;
		Sponge.DebrisOrganicNMgN = 50.0;
	}
	const double DebrisBefore = Tank.Filters[0].MediaSlots[SpongeSlot].GetDebrisMg();
	const double CloggedFlow = FAquariaFiltration::ComputeEffectiveFlowLph(Tank.Filters[0], Tuning);

	TestTrue(TEXT("Gentle rinse succeeds"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater));
	const FAquariaMediaSlotState& Sponge = Tank.Filters[0].MediaSlots[SpongeSlot];
	TestEqual(TEXT("Gentle rinse removes GentleRinseDebrisRemoved of the debris"), Sponge.GetDebrisMg(), DebrisBefore * (1.0 - Tuning.GentleRinseDebrisRemoved), 1e-9);
	TestTrue(TEXT("Cleaning restores flow"), Tank.Filters[0].CurrentFlowLph > CloggedFlow);
	TestEqual(TEXT("Discarded debris nitrogen is recorded as removed"), Tank.Ledger.RemovedByMaintenanceMgN, 50.0 * Tuning.GentleRinseDebrisRemoved, 1e-9);

	TestTrue(TEXT("Replace succeeds"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::Replace));
	TestEqual(TEXT("Replaced media holds no debris"), Tank.Filters[0].MediaSlots[SpongeSlot].GetDebrisMg(), 0.0, 0.0);
	TestEqual(TEXT("Replaced media restores nominal flow"), Tank.Filters[0].CurrentFlowLph, 700.0, 1e-9);

	AddExpectedMessagePlain(TEXT("CleanMedia: filter"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	TestFalse(TEXT("Cleaning a slot that does not exist fails"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, FGuid::NewGuid(), EAquariaMediaCleaning::Replace));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
