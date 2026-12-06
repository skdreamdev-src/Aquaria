// Filter types (M14): how much each filter's return stirs the surface, air-driven sponge filters
// that flow only while the air pumps run, and swapping a filter for another model while the
// bacteria move with the media.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaFiltration.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include <limits>

namespace AquariaFilterTypeTest
{
	using namespace AquariaSimTest;

	/** An air-driven sponge filter for tests (one foam block), independent of the content data. */
	FAquariaFilterModelSpec MakeSpongeSpec(double MaxFlowLph = 300.0, double WaterPerAir = 1.5)
	{
		FAquariaFilterModelSpec Spec;
		Spec.ModelId = TEXT("filter.example.sponge");
		Spec.NominalFlowLph = MaxFlowLph;
		Spec.PowerW = 0.0;
		Spec.RatedTankVolumeL = 100.0;
		Spec.SurfaceAgitation = 0.5;
		Spec.AirLiftWaterPerAir = WaterPerAir;

		FAquariaMediaSlotSpec Foam;
		Foam.MediaId = TEXT("media.example.sponge_block");
		Foam.Process = EAquariaFilterProcess::Mechanical;
		Foam.DebrisCapacityMg = 1500.0;
		Foam.BioCapacityMgNPerDay = 60.0;
		Spec.MediaSlots = { Foam };
		return Spec;
	}

	/** A hang-on-back filter for tests: floss, a bio cartridge and carbon, a waterfall return. */
	FAquariaFilterModelSpec MakeHangOnBackSpec(double BioCapacityMgNPerDay = 100.0)
	{
		FAquariaFilterModelSpec Spec;
		Spec.ModelId = TEXT("filter.example.hang_on_back");
		Spec.NominalFlowLph = 600.0;
		Spec.PowerW = 7.0;
		Spec.RatedTankVolumeL = 200.0;
		Spec.SurfaceAgitation = 2.0;

		FAquariaMediaSlotSpec Floss;
		Floss.MediaId = TEXT("media.example.floss");
		Floss.Process = EAquariaFilterProcess::Mechanical;
		Floss.DebrisCapacityMg = 1200.0;
		Floss.CaptureEfficiency = 0.8;

		FAquariaMediaSlotSpec Bio;
		Bio.MediaId = TEXT("media.example.bio_cartridge");
		Bio.Process = EAquariaFilterProcess::Biological;
		Bio.BioCapacityMgNPerDay = BioCapacityMgNPerDay;

		Spec.MediaSlots = { Floss, Bio, MakeCarbonSpec() };
		return Spec;
	}

	double OxygenAfterAnHour(double SurfaceAgitation)
	{
		FAquariaTankState Tank = MakeDarkTank();
		FAquariaFilterModelSpec Model = MakeCompactCanisterSpec();
		Model.SurfaceAgitation = SurfaceAgitation;
		FAquariaTankSimulator::InstallFilter(Tank, Model, FGuid::NewGuid());
		Tank.Water.DissolvedOxygenMg = 4.0 * Tank.Water.VolumeL;
		RunFor(Tank, WithoutFishHarm(), Hour);
		return Tank.Water.GetDissolvedOxygenMgPerL();
	}

	/** Highest total ammonia (mg N/L) and nitrite (mg N/L) seen at any step. */
	struct FPeaks
	{
		double AmmoniaMgNPerL = 0.0;
		double NitriteMgNPerL = 0.0;
	};

	FPeaks RunAndWatch(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Seconds)
	{
		FPeaks Peaks;
		const int32 Steps = FMath::RoundToInt32(Seconds / StepSeconds);
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
			Peaks.AmmoniaMgNPerL = FMath::Max(Peaks.AmmoniaMgNPerL, Tank.Water.AmmoniaMgN / Tank.Water.VolumeL);
			Peaks.NitriteMgNPerL = FMath::Max(Peaks.NitriteMgNPerL, Tank.Water.NitriteMgN / Tank.Water.VolumeL);
		}
		return Peaks;
	}

	/**
	 * A stocked 200 L tank whose canister has been running a long time (mature bacteria), with
	 * 25 fish of 4 g, fed by their hunger. Returns the tank after a day to settle.
	 */
	FAquariaTankState MakeStockedTank(const FAquariaSimTuning& Tuning)
	{
		FAquariaTankState Tank = MakeTank(200.0);
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
		SetMaturity(Tank, 1.0, 1.0);
		AddFishSchool(Tank, 25, 4.0, 0.3);
		RunFor(Tank, Tuning, Day);
		return Tank;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterSurfaceAgitationTest, "Aquaria.Sim.FilterTypes.SurfaceAgitation", AquariaSimTest::Flags)

bool FAquariaFilterSurfaceAgitationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFilterTypeTest;
	const FAquariaSimTuning Tuning;

	// K = base + flow coefficient x (flow x agitation) / volume: doubling the agitation doubles the
	// filter's part of the exchange, at the same flow.
	FAquariaTankState Tank = MakeDarkTank();
	FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
	const double Flow = Tank.Filters[0].CurrentFlowLph;
	TestEqual(TEXT("A canister (agitation 1) stirs the surface with its whole flow"), FAquariaTankSimulator::GetAgitatingTurnoversPerHour(Tank), Flow / Tank.Water.VolumeL, 1e-12);
	const double Canister = FAquariaTankSimulator::GetGasExchangePerHour(Tank, Tuning, 0.0);
	Tank.Filters[0].SurfaceAgitation = 2.0;
	const double Waterfall = FAquariaTankSimulator::GetGasExchangePerHour(Tank, Tuning, 0.0);
	Tank.Filters[0].SurfaceAgitation = 0.5;
	const double Bubbling = FAquariaTankSimulator::GetGasExchangePerHour(Tank, Tuning, 0.0);
	TestEqual(TEXT("Agitation 2 doubles the filter's part of the gas exchange"), Waterfall - Tuning.BaseReaerationPerHour, 2.0 * (Canister - Tuning.BaseReaerationPerHour), 1e-12);
	TestEqual(TEXT("Agitation 0.5 halves it"), Bubbling - Tuning.BaseReaerationPerHour, 0.5 * (Canister - Tuning.BaseReaerationPerHour), 1e-12);
	Tank.Filters[0].SurfaceAgitation = 0.0;
	TestEqual(TEXT("A return that does not stir the surface leaves only the still surface's exchange"), FAquariaTankSimulator::GetGasExchangePerHour(Tank, Tuning, 0.0), Tuning.BaseReaerationPerHour, 1e-12);
	Tank.Filters[0].SurfaceAgitation = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("A damaged agitation counts as a canister's"), FAquariaTankSimulator::GetGasExchangePerHour(Tank, Tuning, 0.0), Canister, 1e-12);

	// In the water: from 4 mg/L, an hour with a waterfall return brings in more oxygen than an
	// hour with a canister's nozzle, and that more than a gentle return.
	const double Low = OxygenAfterAnHour(0.5);
	const double Mid = OxygenAfterAnHour(1.0);
	const double High = OxygenAfterAnHour(2.0);
	AddInfo(FString::Printf(TEXT("O2 after an hour from 4 mg/L: agitation 0.5 %.2f, 1 %.2f, 2 %.2f mg/L"), Low, Mid, High));
	TestTrue(TEXT("More stirring brings oxygen back faster"), Low < Mid && Mid < High);

	// The model's value is checked and clamped as the other values are.
	FAquariaFilterModelSpec Model = MakeCompactCanisterSpec();
	TArray<FString> Errors;
	TestTrue(TEXT("The test canister is a usable model"), FAquariaTankSimulator::IsUsableFilterModel(Model, TEXT("Filter"), Errors) && Errors.IsEmpty());
	Model.SurfaceAgitation = 6.0;
	TestFalse(TEXT("Agitation over 5 is not usable"), FAquariaTankSimulator::IsUsableFilterModel(Model, TEXT("Filter"), Errors));
	TestTrue(TEXT("...and the message names it"), Errors.Num() == 1 && Errors[0].Contains(TEXT("SurfaceAgitation must be within 0..5")));
	FAquariaTankState Clamped = MakeDarkTank();
	FAquariaTankSimulator::InstallFilter(Clamped, Model, FGuid::NewGuid());
	TestEqual(TEXT("Installing such a model clamps it to 5"), Clamped.Filters[0].SurfaceAgitation, 5.0);
	Model.SurfaceAgitation = std::numeric_limits<double>::quiet_NaN();
	FAquariaTankSimulator::InstallFilter(Clamped, Model, FGuid::NewGuid());
	TestEqual(TEXT("...and a damaged one to a canister's 1"), Clamped.Filters[1].SurfaceAgitation, 1.0);

	TArray<FString> StateErrors;
	Tank.Filters[0].SurfaceAgitation = 1.0;
	TestTrue(TEXT("The state validates"), AquariaStateValidation::ValidateTank(Tank, StateErrors));
	Tank.Filters[0].SurfaceAgitation = -1.0;
	StateErrors.Reset();
	TestFalse(TEXT("A negative agitation does not"), AquariaStateValidation::ValidateTank(Tank, StateErrors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAirDrivenFilterTest, "Aquaria.Sim.FilterTypes.AirDrivenSponge", AquariaSimTest::Flags)

bool FAquariaAirDrivenFilterTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFilterTypeTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	FAquariaTankState Tank = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Tank, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaFilterState* Sponge = &Tank.Filters[0];
	TestTrue(TEXT("A filter that lifts water with air is air-driven"), Sponge->IsAirDriven() && Sponge->AirLiftWaterPerAir == 1.5 && Sponge->PowerW == 0.0);
	TestTrue(TEXT("Without an air pump it does not flow"), Sponge->DrivingAirLph == 0.0 && Sponge->CurrentFlowLph == 0.0);

	const FGuid PumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(120.0, 3.0), PumpId, EAquariaAirPumpMode::Always);
	Sponge = &Tank.Filters[0];
	TestEqual(TEXT("With an air pump of 120 L/h running, it flows at once: 1.5 x 120 L/h"), Sponge->CurrentFlowLph, 180.0, 1e-9);
	TestEqual(TEXT("...driven by the pump's air"), Sponge->DrivingAirLph, 120.0, 1e-9);
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("...and after a step"), Tank.Filters[0].CurrentFlowLph, 180.0, 1e-6);

	FAquariaTankState Strong = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Strong, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallAirPump(Strong, MakeAirPumpSpec(400.0, 5.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	TestEqual(TEXT("More air than it can use: it flows at most its rated 300 L/h"), Strong.Filters[0].CurrentFlowLph, 300.0, 1e-9);

	TestTrue(TEXT("Switching the pump off stops the filter at once"), FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off)
		&& Tank.Filters[0].CurrentFlowLph == 0.0 && Tank.Filters[0].DrivingAirLph == 0.0);

	// Run on the light's schedule (lit 10:00-20:00): it flows only while the lights are off.
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::LightsOff);
	// (Game time 0 is 09:00.)
	Tank.SimTimeSeconds = (12.0 - AquariaUnits::StartHourOfDay) * Hour;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("With the pump on at night only, the sponge stands still by day"), Tank.Filters[0].CurrentFlowLph, 0.0);
	Tank.SimTimeSeconds = (22.0 - AquariaUnits::StartHourOfDay) * Hour;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("...and flows at night"), Tank.Filters[0].CurrentFlowLph, 180.0, 1e-6);

	// Two sponge filters share the air equally (one gang valve, simplified).
	FAquariaTankState Twin = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Twin, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallFilter(Twin, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallFilter(Twin, MakeCompactCanisterSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallAirPump(Twin, MakeAirPumpSpec(120.0, 3.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	TestTrue(TEXT("Two sponge filters get 60 L/h of air each and flow 90 L/h"), Twin.Filters[0].DrivingAirLph == 60.0 && FMath::IsNearlyEqual(Twin.Filters[0].CurrentFlowLph, 90.0, 1e-9)
		&& FMath::IsNearlyEqual(Twin.Filters[1].CurrentFlowLph, 90.0, 1e-9));
	TestTrue(TEXT("...and the canister, with its own pump, takes no air"), Twin.Filters[2].DrivingAirLph == 0.0 && Twin.Filters[2].CurrentFlowLph == 700.0);

	// Its energy is the air pump's: the filter meters none.
	FAquariaTankState Metered = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Metered, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallAirPump(Metered, MakeAirPumpSpec(120.0, 3.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	RunFor(Metered, Tuning, Hour);
	TestEqual(TEXT("An hour of a sponge filter uses no energy of its own"), Metered.Filters[0].EnergyUsedWh, 0.0);
	TestEqual(TEXT("...the air pump uses 3 Wh"), Metered.AirPumps[0].EnergyUsedWh, 3.0, 1e-6);

	// Without air, the bacteria in the sponge get no water: ammonia stays in the tank.
	auto AmmoniaLeft = [&Tuning](EAquariaAirPumpMode Mode)
	{
		FAquariaTankState Test = MakeDarkTank(100.0);
		FAquariaTankSimulator::InstallFilter(Test, MakeSpongeSpec(), FGuid::NewGuid());
		SetMaturity(Test, 1.0, 1.0);
		FAquariaTankSimulator::InstallAirPump(Test, MakeAirPumpSpec(120.0, 3.0), FGuid::NewGuid(), Mode);
		Test.Water.AmmoniaMgN = 0.1 * Test.Water.VolumeL;
		RunFor(Test, Tuning, 12.0 * Hour);
		return Test.Water.AmmoniaMgN / Test.Water.VolumeL;
	};
	const double Running = AmmoniaLeft(EAquariaAirPumpMode::Always);
	const double Stopped = AmmoniaLeft(EAquariaAirPumpMode::Off);
	AddInfo(FString::Printf(TEXT("Ammonia after 12 h from 0.1 mg N/L: air on %.4f, air off %.4f mg N/L"), Running, Stopped));
	TestTrue(TEXT("With the air on the sponge's bacteria clear most of the ammonia; with it off they cannot"), Running < 0.03 && Stopped > 0.09);

	// The flow its drive allows: the explanations judge clogging against it, so a sponge filter on
	// little air does not read as clogged.
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	FAquariaTankState Weak = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Weak, MakeSpongeSpec(), FGuid::NewGuid());
	FAquariaTankSimulator::InstallAirPump(Weak, MakeAirPumpSpec(60.0, 2.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	TestEqual(TEXT("On 60 L/h of air its drive allows 90 L/h"), FAquariaFiltration::GetDrivenFlowLph(Weak.Filters[0]), 90.0, 1e-9);
	TestEqual(TEXT("...and, clean, it flows all of it"), Weak.Filters[0].CurrentFlowLph, 90.0, 1e-9);
	TestEqual(TEXT("On 400 L/h of air it would be allowed its rated 300 L/h"), FAquariaFiltration::GetDrivenFlowLph(Weak.Filters[0], 400.0), 300.0, 1e-9);
	TestEqual(TEXT("...and flow it"), FAquariaFiltration::ComputeEffectiveFlowLph(Weak.Filters[0], Tuning, 400.0), 300.0, 1e-9);
	TestEqual(TEXT("A damaged air amount allows nothing"), FAquariaFiltration::GetDrivenFlowLph(Weak.Filters[0], NaN), 0.0);
	TestEqual(TEXT("A canister's drive allows its nominal flow, whatever the air"), FAquariaFiltration::GetDrivenFlowLph(Twin.Filters[2], 0.0), 700.0);

	// The air pump's figures: the exchange at an airflow counts the sponge filter's flow at that
	// air, so it is the same whether the pump runs now or not.
	const double WithAir = FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Weak, Tuning, 60.0);
	TestEqual(TEXT("With the pump running, the exchange at its airflow is the exchange now"), WithAir, FAquariaTankSimulator::GetGasExchangePerHour(Weak, Tuning, 60.0), 1e-12);
	TestEqual(TEXT("Without air the sponge filter stands still: the still surface only"), FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Weak, Tuning, 0.0),
		Tuning.BaseReaerationPerHour, 1e-12);
	FAquariaTankSimulator::SetAirPumpMode(Weak, Weak.AirPumps[0].AirPumpId, EAquariaAirPumpMode::Off);
	TestEqual(TEXT("With the pump off, the exchange at its airflow is the same"), FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Weak, Tuning, 60.0), WithAir, 1e-12);
	FAquariaTankState Plain = MakeDarkTank(100.0);
	FAquariaTankSimulator::InstallFilter(Plain, MakeCompactCanisterSpec(), FGuid::NewGuid());
	TestEqual(TEXT("Without an air-driven filter it is the exchange with that air"), FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Plain, Tuning, 120.0),
		FAquariaTankSimulator::GetGasExchangePerHour(Plain, Tuning, 120.0), 1e-12);

	// A damaged driving air is set right by the next step (a filter with its own pump takes none).
	AddExpectedMessagePlain(TEXT("corrected 1 invalid simulation value"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Plain.Filters[0].DrivingAirLph = NaN;
	FAquariaTankSimulator::Step(Plain, Tuning, StepSeconds);
	TestEqual(TEXT("A step sets a damaged driving air to 0"), Plain.Filters[0].DrivingAirLph, 0.0);

	// Values are checked like the other model values.
	FAquariaFilterModelSpec Bad = MakeSpongeSpec(300.0, 11.0);
	TArray<FString> Errors;
	TestFalse(TEXT("Lifting more than 10 L of water per L of air is not usable"), FAquariaTankSimulator::IsUsableFilterModel(Bad, TEXT("Filter"), Errors));
	TestTrue(TEXT("...and the message names it"), Errors.Num() == 1 && Errors[0].Contains(TEXT("AirLiftWaterPerAir must be within 0..10")));

	TArray<FString> StateErrors;
	TestTrue(TEXT("The state validates"), AquariaStateValidation::ValidateTank(Tank, StateErrors));
	Tank.Filters[0].DrivingAirLph = -1.0;
	StateErrors.Reset();
	TestFalse(TEXT("A negative driving air does not"), AquariaStateValidation::ValidateTank(Tank, StateErrors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaReplaceFilterTest, "Aquaria.Sim.FilterTypes.ReplaceFilter", AquariaSimTest::Flags)

bool FAquariaReplaceFilterTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFilterTypeTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	FAquariaTankState Tank = MakeStockedTank(Tuning);
	SetMaturity(Tank, 1.0, 1.0);
	FAquariaFilterState& Old = Tank.Filters[0];
	const FGuid FilterId = Old.FilterId;
	const FGuid OldSlotId = Old.MediaSlots[0].SlotId;
	TestTrue(TEXT("The old canister has caught debris"), Old.MediaSlots[SpongeSlot].GetDebrisMg() > 0.0);
	Old.bPowered = true;
	Old.EnergyUsedWh = 50.0;

	// The canister's media hold 135 mg N/day of fully mature bacteria; the new filter's 100.
	const FAquariaFilterSwapPreview Preview = FAquariaTankSimulator::PreviewFilterSwap(Old, MakeHangOnBackSpec(100.0));
	TestEqual(TEXT("The preview sums the old media's capacity"), Preview.OldBioCapacityMgNPerDay, 135.0, 1e-9);
	TestEqual(TEXT("...and the new"), Preview.NewBioCapacityMgNPerDay, 100.0, 1e-9);
	TestTrue(TEXT("...more bacteria than the new media hold: they are full at once"), Preview.AobMaturity == 1.0 && Preview.NobMaturity == 1.0);
	TestEqual(TEXT("...and the rest are lost"), Preview.KeptShare, 100.0 / 135.0, 1e-9);
	TestEqual(TEXT("...the new filter works off 100 mg N/day at once"), Preview.NewWorkingCapacityMgNPerDay, 100.0, 1e-9);
	const FAquariaFilterSwapPreview Bigger = FAquariaTankSimulator::PreviewFilterSwap(Old, MakeHangOnBackSpec(270.0));
	TestTrue(TEXT("Into twice the capacity, the same bacteria make half the maturity"), FMath::IsNearlyEqual(Bigger.AobMaturity, 0.5, 1e-9) && FMath::IsNearlyEqual(Bigger.NobMaturity, 0.5, 1e-9)
		&& FMath::IsNearlyEqual(Bigger.KeptShare, 1.0, 1e-9) && FMath::IsNearlyEqual(Bigger.NewWorkingCapacityMgNPerDay, 135.0, 1e-9));

	const double SystemBefore = Tank.GetSystemNitrogenMgN();
	const double NetBefore = Tank.Ledger.GetNetAddedMgN();
	const double HeldNitrogen = [&Old]()
	{
		double Held = 0.0;
		for (const FAquariaMediaSlotState& Slot : Old.MediaSlots)
		{
			Held += Slot.DebrisOrganicNMgN + Slot.GetHeldAmmoniaMgN();
		}
		return Held;
	}();
	const double RemovedBefore = Tank.Ledger.RemovedByMaintenanceMgN;
	TestTrue(TEXT("The canister is replaced by a hang-on-back filter"), FAquariaTankSimulator::ReplaceFilter(Tank, Tuning, FilterId, MakeHangOnBackSpec(100.0)));
	const FAquariaFilterState& New = Tank.Filters[0];
	TestTrue(TEXT("...in its place: same id and tank, still switched on"), Tank.Filters.Num() == 1 && New.FilterId == FilterId && New.TankId == Tank.TankId && New.bPowered);
	TestTrue(TEXT("...with the new model's values"), New.ModelId == FName(TEXT("filter.example.hang_on_back")) && New.NominalFlowLph == 600.0 && New.PowerW == 7.0
		&& New.SurfaceAgitation == 2.0 && !New.IsAirDriven() && New.EnergyUsedWh == 0.0 && New.PumpCondition == 1.0);
	TestTrue(TEXT("...and its media, new and clean"), New.MediaSlots.Num() == 3 && New.MediaSlots[0].SlotId != OldSlotId && New.MediaSlots[0].GetDebrisMg() == 0.0
		&& New.MediaSlots[2].ChemicalLoad == 0.0);
	TestTrue(TEXT("...the bacteria moved: its bio media are fully mature"), New.MediaSlots[1].AobMaturity == 1.0 && New.MediaSlots[1].NobMaturity == 1.0);
	TestTrue(TEXT("...and the floss, which hosts none, holds none"), New.MediaSlots[0].AobMaturity == 0.0 && New.MediaSlots[0].NobMaturity == 0.0);
	TestEqual(TEXT("...it flows at once"), New.CurrentFlowLph, 600.0, 1e-9);
	TestEqual(TEXT("The nitrogen the old media held leaves with them"), Tank.Ledger.RemovedByMaintenanceMgN - RemovedBefore, HeldNitrogen, 1e-9);
	TestEqual(TEXT("...and the books balance"), Tank.GetSystemNitrogenMgN() - SystemBefore, Tank.Ledger.GetNetAddedMgN() - NetBefore, 1e-9);
	TArray<FString> StateErrors;
	TestTrue(TEXT("The tank is valid"), AquariaStateValidation::ValidateTank(Tank, StateErrors));

	// Into a sponge filter: it is driven by the air the tank's pumps push.
	FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(120.0, 3.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	TestTrue(TEXT("The hang-on-back filter is replaced by a sponge filter"), FAquariaTankSimulator::ReplaceFilter(Tank, Tuning, FilterId, MakeSpongeSpec()));
	TestTrue(TEXT("...which flows on the running pump's air at once"), Tank.Filters[0].IsAirDriven() && FMath::IsNearlyEqual(Tank.Filters[0].CurrentFlowLph, 180.0, 1e-9));
	TestTrue(TEXT("...with the bacteria of the 100 mg N/day media in its 60: full"), Tank.Filters[0].MediaSlots[0].AobMaturity == 1.0);

	// A switched-off filter stays switched off.
	Tank.Filters[0].bPowered = false;
	FAquariaTankSimulator::ReplaceFilter(Tank, Tuning, FilterId, MakeCompactCanisterSpec());
	TestTrue(TEXT("A filter switched off stays off when replaced"), !Tank.Filters[0].bPowered && Tank.Filters[0].CurrentFlowLph == 0.0);
	TestTrue(TEXT("...and the 60 mg N/day of bacteria spread over 135: 44% mature"), FMath::IsNearlyEqual(Tank.Filters[0].MediaSlots[RingsSlot].AobMaturity, 60.0 / 135.0, 1e-9));

	// Refusals.
	AddExpectedMessagePlain(TEXT("ReplaceFilter: "), EAutomationExpectedMessageFlags::Contains, 2);
	const FAquariaTankState Before = Tank;
	TestFalse(TEXT("An unknown filter is not replaced"), FAquariaTankSimulator::ReplaceFilter(Tank, Tuning, FGuid::NewGuid(), MakeHangOnBackSpec()));
	FAquariaFilterModelSpec Broken = MakeHangOnBackSpec();
	Broken.NominalFlowLph = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("...nor replaced by a broken model"), FAquariaTankSimulator::ReplaceFilter(Tank, Tuning, FilterId, Broken));
	FString Difference;
	TestTrue(TEXT("...and a refusal changes nothing"), AreTanksIdentical(Tank, Before, Difference));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterSwapScenarioTest, "Aquaria.Sim.Scenario.FilterSwapKeepsTheCycle", AquariaSimTest::Flags)

bool FAquariaFilterSwapScenarioTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFilterTypeTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	// A stocked tank swaps its canister for a hang-on-back filter. Moving the bacteria with the
	// media (what ReplaceFilter does) keeps the tank cycled; a filter set up with new media and
	// none of the old bacteria starts a new cycle with the fish in the tank.
	FAquariaTankState Kept = MakeStockedTank(Tuning);
	const FPeaks Settled = RunAndWatch(Kept, Tuning, Day);
	FAquariaTankState Fresh = Kept;

	FAquariaTankSimulator::ReplaceFilter(Kept, Tuning, Kept.Filters[0].FilterId, MakeHangOnBackSpec(100.0));
	const FPeaks KeptPeaks = RunAndWatch(Kept, Tuning, 4.0 * Day);

	FAquariaTankSimulator::ReplaceFilter(Fresh, Tuning, Fresh.Filters[0].FilterId, MakeHangOnBackSpec(100.0));
	SetMaturity(Fresh, 0.0, 0.0);
	const FPeaks FreshPeaks = RunAndWatch(Fresh, Tuning, 4.0 * Day);

	AddInfo(FString::Printf(TEXT("Peak ammonia / nitrite (mg N/L): before the swap %.3f / %.3f; bacteria moved %.3f / %.3f; new media only %.3f / %.3f"),
		Settled.AmmoniaMgNPerL, Settled.NitriteMgNPerL, KeptPeaks.AmmoniaMgNPerL, KeptPeaks.NitriteMgNPerL, FreshPeaks.AmmoniaMgNPerL, FreshPeaks.NitriteMgNPerL));
	TestTrue(TEXT("With the bacteria moved, ammonia stays as low as before the swap"), KeptPeaks.AmmoniaMgNPerL <= FMath::Max(2.0 * Settled.AmmoniaMgNPerL, 0.05));
	TestTrue(TEXT("...and nitrite too"), KeptPeaks.NitriteMgNPerL <= FMath::Max(2.0 * Settled.NitriteMgNPerL, 0.05));
	TestTrue(TEXT("With new media only, ammonia climbs at least five times as high"), FreshPeaks.AmmoniaMgNPerL > 5.0 * KeptPeaks.AmmoniaMgNPerL);

	// A sponge filter on an air pump that runs at night only flows at night only: the bacteria
	// work half the day, and ammonia rises by day.
	auto RunSponge = [&Tuning](EAquariaAirPumpMode Mode)
	{
		FAquariaTankState Tank = MakeTank(100.0);
		FAquariaTankSimulator::InstallFilter(Tank, MakeSpongeSpec(), FGuid::NewGuid());
		SetMaturity(Tank, 1.0, 1.0);
		FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(120.0, 3.0), FGuid::NewGuid(), Mode);
		AddFishSchool(Tank, 12, 3.0, 0.3);
		RunFor(Tank, Tuning, Day);
		return RunAndWatch(Tank, Tuning, 2.0 * Day);
	};
	const FPeaks Always = RunSponge(EAquariaAirPumpMode::Always);
	const FPeaks Night = RunSponge(EAquariaAirPumpMode::LightsOff);
	AddInfo(FString::Printf(TEXT("Sponge filter, peak ammonia (mg N/L): air always %.3f, at night only %.3f"), Always.AmmoniaMgNPerL, Night.AmmoniaMgNPerL));
	TestTrue(TEXT("A sponge filter whose air runs at night only lets ammonia rise by day"), Night.AmmoniaMgNPerL > 2.0 * Always.AmmoniaMgNPerL);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterHostTest, "Aquaria.Sim.Host.ReplaceFilter", AquariaSimTest::Flags)
bool FAquariaFilterHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFilterTypeTest;
	AddExpectedMessagePlain(TEXT("ReplaceTankFilter: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceFilter: filter"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Initial, MakeCompactCanisterSpec(), FGuid::NewGuid());
	const FGuid TankId = Initial.TankId;
	const FGuid FilterId = Initial.Filters[0].FilterId;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));

	TestFalse(TEXT("A filter in an unknown tank is not replaced"), Simulation.ReplaceTankFilter(FGuid::NewGuid(), FilterId, MakeSpongeSpec()));
	TestFalse(TEXT("An unknown filter is not replaced"), Simulation.ReplaceTankFilter(TankId, FGuid::NewGuid(), MakeSpongeSpec()));
	TestTrue(TEXT("The tank's filter is replaced"), Simulation.ReplaceTankFilter(TankId, FilterId, MakeSpongeSpec()));

	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	if (!TestNotNull(TEXT("The tank is still registered"), Tank))
	{
		return false;
	}
	TestEqual(TEXT("The tank keeps one filter"), Tank->Filters.Num(), 1);
	if (Tank->Filters.Num() == 1)
	{
		const FAquariaFilterState& Filter = Tank->Filters[0];
		TestEqual(TEXT("The swap keeps the filter's id"), Filter.FilterId, FilterId);
		TestTrue(TEXT("The new filter is air-driven"), Filter.IsAirDriven());
		TestEqual(TEXT("Without an air pump the sponge filter does not flow"), Filter.CurrentFlowLph, 0.0);
	}
	TArray<FString> Errors;
	TestTrue(TEXT("The tank is valid after the swap"), AquariaStateValidation::ValidateTank(*Tank, Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}

	// The host's light and air actions give a sponge filter its flow with the host's tuning, as
	// the next step will (the tank's own actions only know the default tuning).
	FAquariaSimulation Tuned;
	Tuned.Tuning.MaxCloggingFlowLoss = 0.5;
	FAquariaTankState Clogged = MakeTank(100.0);
	FAquariaTankSimulator::InstallFilter(Clogged, MakeSpongeSpec(), FGuid::NewGuid());
	const FGuid PumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallAirPump(Clogged, MakeAirPumpSpec(120.0, 3.0), PumpId, EAquariaAirPumpMode::Off);
	FAquariaMediaSlotState& Foam = Clogged.Filters[0].MediaSlots[0];
	Foam.DebrisInertMg = Foam.DebrisCapacityMg; // full: the clogging loss is the whole MaxCloggingFlowLoss
	const FGuid CloggedId = Clogged.TankId;
	TestTrue(TEXT("The clogged tank registers"), Tuned.AddTank(MoveTemp(Clogged)));
	TestTrue(TEXT("Its air pump is switched on through the host"), Tuned.SetTankAirPumpMode(CloggedId, PumpId, EAquariaAirPumpMode::Always));
	const FAquariaTankState* AfterMode = Tuned.FindTank(CloggedId);
	TestTrue(TEXT("...and the full sponge flows half its 180 L/h at once, by the host's tuning (the default's would give 18 L/h)"),
		AfterMode && FMath::IsNearlyEqual(AfterMode->Filters[0].CurrentFlowLph, 90.0, 1e-9));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
