// Equipment wear (M16): how fast each part wears in use, what a worn or failed part does, the
// step's wear events, servicing, validation and the host.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEquipmentWear.h"
#include "AquariaSimTestHelpers.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include <limits>

namespace AquariaWearTest
{
	using namespace AquariaSimTest;

	/** The test canister with a pump that wears out in LifeHours of running. */
	FAquariaFilterModelSpec MakePumpedSpec(double LifeHours)
	{
		FAquariaFilterModelSpec Spec = MakeCompactCanisterSpec();
		Spec.PumpLifeHours = LifeHours;
		return Spec;
	}

	/** An air-driven sponge filter (one foam block), independent of the content data. */
	FAquariaFilterModelSpec MakeSpongeSpec()
	{
		FAquariaFilterModelSpec Spec;
		Spec.ModelId = TEXT("filter.example.sponge");
		Spec.NominalFlowLph = 300.0;
		Spec.PowerW = 0.0;
		Spec.RatedTankVolumeL = 100.0;
		Spec.SurfaceAgitation = 0.5;
		Spec.AirLiftWaterPerAir = 1.5;
		FAquariaMediaSlotSpec Foam;
		Foam.MediaId = TEXT("media.example.sponge_block");
		Foam.Process = EAquariaFilterProcess::Mechanical;
		Foam.DebrisCapacityMg = 1500.0;
		Foam.BioCapacityMgNPerDay = 60.0;
		Spec.MediaSlots = { Foam };
		return Spec;
	}

	FAquariaHeaterSpec MakeHeaterSpec(double LifeHours)
	{
		FAquariaHeaterSpec Spec;
		Spec.ModelId = TEXT("heater.example");
		Spec.PowerW = 200.0;
		Spec.MinSetpointC = 18.0;
		Spec.MaxSetpointC = 32.0;
		Spec.ThermostatBandC = 0.5;
		Spec.LifeHours = LifeHours;
		return Spec;
	}

	FAquariaAirPumpSpec MakeWearingAirPumpSpec(double LifeHours)
	{
		FAquariaAirPumpSpec Spec = MakeAirPumpSpec();
		Spec.LifeHours = LifeHours;
		return Spec;
	}

	FAquariaFeederSpec MakeFeederSpec(int32 LifeFeedings)
	{
		FAquariaFeederSpec Spec;
		Spec.ModelId = TEXT("feeder.example.drum");
		Spec.HopperCapacityMg = 10000.0;
		Spec.MinPortionMg = 50.0;
		Spec.MaxPortionMg = 600.0;
		Spec.MaxFeedingsPerDay = 4;
		Spec.LifeFeedings = LifeFeedings;
		return Spec;
	}

	/** The report's wear events for Id. */
	TArray<FAquariaWearEvent> EventsFor(const FAquariaStepReport& Report, const FGuid& Id)
	{
		return Report.WearEvents.FilterByPredicate([&Id](const FAquariaWearEvent& Event) { return Event.EquipmentId == Id; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWearRatesTest, "Aquaria.Sim.Wear.Rates", AquariaSimTest::Flags)

bool FAquariaWearRatesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWearTest;
	const double NaN = std::numeric_limits<double>::quiet_NaN();

	// The worn pump's flow (or air) falls late in its life, to none once it fails.
	TestEqual(TEXT("A new pump gives all its flow"), AquariaWear::GetWornPumpFactor(1.0), 1.0);
	TestEqual(TEXT("Half worn, 90%"), AquariaWear::GetWornPumpFactor(0.5), 0.9, 1e-12);
	TestEqual(TEXT("Nearly worn out, 67.6%"), AquariaWear::GetWornPumpFactor(0.1), 0.676, 1e-12);
	TestEqual(TEXT("Failed, none"), AquariaWear::GetWornPumpFactor(0.0), 0.0);
	TestEqual(TEXT("Below 0 is failed"), AquariaWear::GetWornPumpFactor(-0.5), 0.0);
	TestEqual(TEXT("Above 1 is new"), AquariaWear::GetWornPumpFactor(1.5), 1.0);
	TestEqual(TEXT("NaN is taken as new (the step corrects it to 1)"), AquariaWear::GetWornPumpFactor(NaN), 1.0);
	{
		// ...and so is it everywhere a part's failure is read.
		FAquariaHeaterState Heater;
		FAquariaAirPumpState Air;
		FAquariaFeederState Feeder;
		FAquariaFilterState Filter;
		Heater.Condition = Air.Condition = Feeder.Condition = Filter.PumpCondition = NaN;
		TestTrue(TEXT("A NaN condition has not failed"), !Heater.HasFailed() && !Air.HasFailed() && !Feeder.HasFailed() && !Filter.HasPumpFailed());
		Heater.Condition = Air.Condition = Feeder.Condition = Filter.PumpCondition = 0.0;
		TestTrue(TEXT("0 has failed"), Heater.HasFailed() && Air.HasFailed() && Feeder.HasFailed() && Filter.HasPumpFailed());
		Heater.Condition = -0.5;
		TestTrue(TEXT("...and so has below 0"), Heater.HasFailed());
	}

	FAquariaTankState Tank = MakeDarkTank();
	const FGuid FilterId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Tank, MakePumpedSpec(100.0), FilterId);
	FAquariaFilterState& Filter = *Tank.FindFilter(FilterId);
	TestEqual(TEXT("The filter takes its model's pump life"), Filter.PumpLifeHours, 100.0);
	TestEqual(TEXT("A clean filter's pump loses 1 / life an hour"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.01, 1e-12);
	TestEqual(TEXT("...24 times that a day"), AquariaEquipmentWear::GetFilterPumpWearPerDay(Filter), 0.24, 1e-12);
	FAquariaMediaSlotState& Sponge = Filter.MediaSlots[AquariaSimTest::SpongeSlot];
	Sponge.DebrisInertMg = 0.5 * Sponge.DebrisCapacityMg;
	TestEqual(TEXT("Half clogged, it wears half as fast again"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.015, 1e-12);
	Sponge.DebrisInertMg = Sponge.DebrisCapacityMg;
	TestEqual(TEXT("Fully clogged, twice as fast"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.02, 1e-12);
	Filter.bPowered = false;
	TestEqual(TEXT("Switched off, it does not wear"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.0);
	Filter.bPowered = true;
	Filter.PumpCondition = 0.0;
	TestEqual(TEXT("Failed, it wears no further"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.0);
	Filter.PumpCondition = 1.0;
	Filter.PumpLifeHours = 0.0;
	TestEqual(TEXT("Without a life, it does not wear"), AquariaEquipmentWear::GetFilterPumpWearPerHour(Filter), 0.0);

	const FGuid SpongeId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Tank, MakeSpongeSpec(), SpongeId);
	FAquariaFilterState& AirDriven = *Tank.FindFilter(SpongeId);
	AirDriven.PumpLifeHours = 100.0;
	TestEqual(TEXT("An air-driven filter has no pump of its own to wear, even given a life"), AquariaEquipmentWear::GetFilterPumpWearPerHour(AirDriven), 0.0);

	const FGuid HeaterId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(240.0), HeaterId, 25.0);
	FAquariaHeaterState& Heater = *Tank.FindHeater(HeaterId);
	TestEqual(TEXT("The heater takes its model's life"), Heater.LifeHours, 240.0);
	TestEqual(TEXT("A heater switched on all day loses 24 / life"), AquariaEquipmentWear::GetHeaterWearPerDay(Heater), 0.1, 1e-12);
	Heater.bPowered = false;
	TestEqual(TEXT("...none switched off"), AquariaEquipmentWear::GetHeaterWearPerDay(Heater), 0.0);
	Heater.bPowered = true;
	Heater.Condition = 0.0;
	TestEqual(TEXT("...none once failed"), AquariaEquipmentWear::GetHeaterWearPerDay(Heater), 0.0);

	const FGuid PumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallAirPump(Tank, MakeWearingAirPumpSpec(140.0), PumpId, EAquariaAirPumpMode::LightsOff);
	FAquariaAirPumpState& Pump = *Tank.FindAirPump(PumpId);
	TestEqual(TEXT("The air pump takes its model's life"), Pump.LifeHours, 140.0);
	TestEqual(TEXT("Lights off: it runs the hours the lights are off"), AquariaEquipmentWear::GetAirPumpRunHoursPerDay(Pump, 10.0), 14.0);
	TestEqual(TEXT("...all day with no light (a NaN lit time is none)"), AquariaEquipmentWear::GetAirPumpRunHoursPerDay(Pump, NaN), 24.0);
	TestEqual(TEXT("Running 14 h a day, it loses 14 / life a day"), AquariaEquipmentWear::GetAirPumpWearPerDay(Pump, 14.0), 0.1, 1e-12);
	Pump.Mode = EAquariaAirPumpMode::Always;
	TestEqual(TEXT("Always: 24 h"), AquariaEquipmentWear::GetAirPumpRunHoursPerDay(Pump, 10.0), 24.0);
	Pump.Mode = EAquariaAirPumpMode::Off;
	TestEqual(TEXT("Off: none"), AquariaEquipmentWear::GetAirPumpRunHoursPerDay(Pump, 10.0), 0.0);
	Pump.Condition = 0.0;
	TestEqual(TEXT("A failed air pump wears no further"), AquariaEquipmentWear::GetAirPumpWearPerDay(Pump, 24.0), 0.0);
	TestEqual(TEXT("...and pushes no air"), Pump.GetEffectiveAirflowLph(), 0.0);
	Pump.Condition = 0.5;
	TestEqual(TEXT("Half worn, it pushes 90% of its air"), Pump.GetEffectiveAirflowLph(), 0.9 * Pump.AirflowLph, 1e-9);

	const FGuid FeederId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(20), FeederId, { 8.0, 20.0 }, 100.0, true);
	FAquariaFeederState& Feeder = *Tank.FindFeeder(FeederId);
	TestEqual(TEXT("The feeder takes its model's life"), Feeder.LifeFeedings, 20);
	TestEqual(TEXT("Two feedings a day: 2 / life a day"), AquariaEquipmentWear::GetFeederWearPerDay(Feeder), 0.1, 1e-12);
	Feeder.bPowered = false;
	TestEqual(TEXT("...none switched off"), AquariaEquipmentWear::GetFeederWearPerDay(Feeder), 0.0);
	Feeder.bPowered = true;
	Feeder.FeedingHours.Reset();
	TestEqual(TEXT("...none with no feedings set"), AquariaEquipmentWear::GetFeederWearPerDay(Feeder), 0.0);

	TestEqual(TEXT("Days left: the condition over the wear a day"), AquariaEquipmentWear::GetDaysLeft(0.5, 0.1), 5.0, 1e-12);
	TestTrue(TEXT("...negative when it does not wear"), AquariaEquipmentWear::GetDaysLeft(0.5, 0.0) < 0.0);
	TestEqual(TEXT("...none for a NaN condition"), AquariaEquipmentWear::GetDaysLeft(NaN, 0.1), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWearStepTest, "Aquaria.Sim.Wear.Step", AquariaSimTest::Flags)

bool FAquariaWearStepTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWearTest;
	const FAquariaSimTuning Tuning = WithoutAlgae();

	// Each part wears for the time it is used. The game starts at 09:00; the light is on 10:00-20:00.
	FAquariaTankState Tank = MakeTank();
	const FGuid FilterId = FGuid::NewGuid();
	const FGuid OnHeaterId = FGuid::NewGuid();
	const FGuid OffHeaterId = FGuid::NewGuid();
	const FGuid AlwaysId = FGuid::NewGuid();
	const FGuid NightId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Tank, MakePumpedSpec(100.0), FilterId);
	FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), OnHeaterId, 25.0);
	FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), OffHeaterId, 25.0);
	FAquariaTankSimulator::SetHeaterPowered(Tank, OffHeaterId, false);
	FAquariaTankSimulator::InstallAirPump(Tank, MakeWearingAirPumpSpec(100.0), AlwaysId, EAquariaAirPumpMode::Always);
	FAquariaTankSimulator::InstallAirPump(Tank, MakeWearingAirPumpSpec(100.0), NightId, EAquariaAirPumpMode::LightsOff);
	const FAquariaStepReport TenHours = RunFor(Tank, Tuning, 10.0 * Hour);
	TestEqual(TEXT("The filter's pump ran 10 h of its 100"), Tank.FindFilter(FilterId)->PumpCondition, 0.9, 1e-9);
	TestEqual(TEXT("The heater switched on wore 10 h"), Tank.FindHeater(OnHeaterId)->Condition, 0.9, 1e-9);
	TestEqual(TEXT("The heater switched off did not wear"), Tank.FindHeater(OffHeaterId)->Condition, 1.0);
	TestEqual(TEXT("The air pump always on wore 10 h"), Tank.FindAirPump(AlwaysId)->Condition, 0.9, 1e-9);
	TestEqual(TEXT("The one on while the lights are off wore the hour before they came on"), Tank.FindAirPump(NightId)->Condition, 0.99, 1e-9);
	TestEqual(TEXT("No part passed the service point"), TenHours.WearEvents.Num(), 0);
	// The step's flow is set before its wear, so it is a step's wear behind.
	TestEqual(TEXT("Worn 10%, the filter gives 99.6% of its flow"), Tank.FindFilter(FilterId)->CurrentFlowLph,
		FAquariaFiltration::ComputeEffectiveFlowLph(*Tank.FindFilter(FilterId), Tuning), 0.02);

	// A part reports once when it passes the service point and once when it fails, at the step's end.
	FAquariaTankState Short = MakeTank();
	const FGuid ShortFilterId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Short, MakePumpedSpec(10.0), ShortFilterId);
	const double Start = Short.SimTimeSeconds;
	const FAquariaStepReport TwelveHours = RunFor(Short, Tuning, 12.0 * Hour);
	const TArray<FAquariaWearEvent> Events = EventsFor(TwelveHours, ShortFilterId);
	if (TestEqual(TEXT("A filter whose pump lasts 10 h reports twice in 12 h"), Events.Num(), 2))
	{
		TestTrue(TEXT("...first passing the service point, at 7.5 h"), !Events[0].bFailed && Events[0].Kind == EAquariaEquipmentKind::Filter
			&& Events[0].SimSeconds >= Start + 7.5 * Hour - 1e-6 && Events[0].SimSeconds <= Start + 7.5 * Hour + StepSeconds + 1e-6);
		TestTrue(TEXT("...then failing, at exactly 10 h (a little rounding is not a step more)"), Events[1].bFailed
			&& FMath::IsNearlyEqual(Events[1].SimSeconds, Start + 10.0 * Hour, 1e-6));
	}
	TestEqual(TEXT("Its pump is broken"), Short.FindFilter(ShortFilterId)->PumpCondition, 0.0);
	// A failed pump shows no flow at once, not a step later (the panels and saves read it).
	FAquariaTankState Exact = MakeTank();
	const FGuid ExactFilterId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Exact, MakePumpedSpec(10.0), ExactFilterId);
	RunFor(Exact, Tuning, 10.0 * Hour);
	TestTrue(TEXT("The step its pump fails, the filter's flow is 0"), Exact.FindFilter(ExactFilterId)->HasPumpFailed() && Exact.FindFilter(ExactFilterId)->CurrentFlowLph == 0.0);
	TestEqual(TEXT("...so the filter does not flow"), Short.FindFilter(ShortFilterId)->CurrentFlowLph, 0.0);
	TestEqual(TEXT("A failed part reports nothing more"), RunFor(Short, Tuning, 2.0 * Hour).WearEvents.Num(), 0);

	// A failed heater fails off: it does not heat, so the water cools to the room.
	FAquariaTankState Cold = MakeTank();
	Cold.Room.MeanTemperatureC = 20.0;
	Cold.Room.DailySwingC = 0.0;
	Cold.HeatLossWPerK = 15.0;
	const FGuid ColdHeaterId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallHeater(Cold, MakeHeaterSpec(2.0), ColdHeaterId, 28.0);
	const FAquariaStepReport Heating = RunFor(Cold, Tuning, 1.0 * Hour);
	TestTrue(TEXT("A heater set above the water heats"), Heating.HeaterOnSeconds > 0.0 && Cold.FindHeater(ColdHeaterId)->bHeating);
	RunFor(Cold, Tuning, 1.0 * Hour);
	TestTrue(TEXT("After its 2 h it has failed"), Cold.FindHeater(ColdHeaterId)->HasFailed());
	const double EnergyAtFailure = Cold.FindHeater(ColdHeaterId)->EnergyUsedWh;
	const double TemperatureAtFailure = Cold.Water.TemperatureC;
	const FAquariaStepReport Failed = RunFor(Cold, Tuning, 6.0 * Hour);
	TestTrue(TEXT("...and does not heat, though switched on and set above the water"), Failed.HeaterOnSeconds == 0.0 && !Cold.FindHeater(ColdHeaterId)->bHeating
		&& Cold.FindHeater(ColdHeaterId)->bPowered && Cold.FindHeater(ColdHeaterId)->EnergyUsedWh == EnergyAtFailure);
	TestTrue(TEXT("...so the water cools"), Cold.Water.TemperatureC < TemperatureAtFailure);

	// A failed air pump still runs and uses power, but pushes no air: the sponge filter it drives stops.
	FAquariaTankState Airy = MakeTank();
	const FGuid SpongeId = FGuid::NewGuid();
	const FGuid AiryPumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Airy, MakeSpongeSpec(), SpongeId);
	FAquariaTankSimulator::InstallAirPump(Airy, MakeWearingAirPumpSpec(1.0), AiryPumpId, EAquariaAirPumpMode::Always);
	RunFor(Airy, Tuning, 0.5 * Hour);
	TestTrue(TEXT("While the air pump works the sponge filter flows"), Airy.FindFilter(SpongeId)->CurrentFlowLph > 0.0);
	RunFor(Airy, Tuning, 0.5 * Hour);
	TestTrue(TEXT("The step the air pump fails, the sponge filter gets no air and does not flow"), Airy.FindAirPump(AiryPumpId)->HasFailed()
		&& Airy.FindFilter(SpongeId)->DrivingAirLph == 0.0 && Airy.FindFilter(SpongeId)->CurrentFlowLph == 0.0);
	RunFor(Airy, Tuning, 0.5 * Hour);
	const FAquariaAirPumpState& Worn = *Airy.FindAirPump(AiryPumpId);
	TestTrue(TEXT("After its hour the air pump has failed, pushing no air"), Worn.HasFailed() && Worn.GetEffectiveAirflowLph() == 0.0);
	const double PumpEnergy = Worn.EnergyUsedWh;
	const FAquariaStepReport Dead = RunFor(Airy, Tuning, 1.0 * Hour);
	TestTrue(TEXT("...though it still runs and uses its power"), Airy.FindAirPump(AiryPumpId)->bRunning && Airy.FindAirPump(AiryPumpId)->EnergyUsedWh > PumpEnergy
		&& Dead.AirPumpOnSeconds > 0.0);
	TestEqual(TEXT("...so the sponge filter does not flow"), Airy.FindFilter(SpongeId)->CurrentFlowLph, 0.0);
	TestEqual(TEXT("...and the air-driven filter itself does not wear"), Airy.FindFilter(SpongeId)->PumpCondition, 1.0);

	// A feeder's drum wears with each feeding and jams after its last: the next feedings are missed.
	FAquariaTankState Fed = MakeTank();
	const FGuid FeederId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFeeder(Fed, MakeFeederSpec(3), FeederId, { 10.0 }, 100.0, true);
	const double FedStart = Fed.SimTimeSeconds;
	const FAquariaStepReport FourDays = RunFor(Fed, WithoutFishHarm(Tuning), 4.0 * Day);
	const FAquariaFeederState& Jammed = *Fed.FindFeeder(FeederId);
	TestTrue(TEXT("A drum that lasts 3 feedings gives 3, then jams"), Jammed.FeedingsGiven == 3 && Jammed.FeedingsMissed == 1 && Jammed.HasFailed());
	TestEqual(TEXT("...turning out no food once jammed"), Jammed.FoodInHopperMg, 10000.0 - 3.0 * 100.0, 1e-9);
	if (TestEqual(TEXT("...each feeding reported"), FourDays.FeederFeedings.Num(), 4))
	{
		TestTrue(TEXT("...the fourth missed because the drum jammed"), FourDays.FeederFeedings[3].bMissed && FourDays.FeederFeedings[3].bJammed
			&& !FourDays.FeederFeedings[2].bMissed && !FourDays.FeederFeedings[2].bJammed);
	}
	const TArray<FAquariaWearEvent> FeederEvents = EventsFor(FourDays, FeederId);
	if (TestEqual(TEXT("...reported once, failing at its third feeding (it never sat below the service point working)"), FeederEvents.Num(), 1))
	{
		TestTrue(TEXT("...at the time of that feeding"), FeederEvents[0].bFailed && FeederEvents[0].Kind == EAquariaEquipmentKind::Feeder
			&& FMath::IsNearlyEqual(FeederEvents[0].SimSeconds, FedStart + 2.0 * Day + 1.0 * Hour, 1e-6));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWearServiceTest, "Aquaria.Sim.Wear.Service", AquariaSimTest::Flags)

bool FAquariaWearServiceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWearTest;
	AddExpectedMessagePlain(TEXT("ServiceEquipment: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const FAquariaSimTuning Tuning = WithoutAlgae();

	FAquariaTankState Tank = MakeTank();
	const FGuid FilterId = FGuid::NewGuid();
	const FGuid SpongeId = FGuid::NewGuid();
	const FGuid HeaterId = FGuid::NewGuid();
	const FGuid PumpId = FGuid::NewGuid();
	const FGuid FeederId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Tank, MakePumpedSpec(100.0), FilterId);
	FAquariaTankSimulator::InstallFilter(Tank, MakeSpongeSpec(), SpongeId);
	FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), HeaterId, 25.0);
	FAquariaTankSimulator::InstallAirPump(Tank, MakeWearingAirPumpSpec(100.0), PumpId, EAquariaAirPumpMode::Always);
	FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(50), FeederId, { 10.0 }, 100.0, true);
	const FGuid LightId = Tank.Lights[0].LightId;

	// Everything worn out.
	Tank.FindFilter(FilterId)->PumpCondition = 0.0;
	Tank.FindHeater(HeaterId)->Condition = 0.0;
	Tank.FindAirPump(PumpId)->Condition = 0.0;
	Tank.FindFeeder(FeederId)->Condition = 0.0;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestTrue(TEXT("Worn out, neither filter flows"), Tank.FindFilter(FilterId)->CurrentFlowLph == 0.0 && Tank.FindFilter(SpongeId)->CurrentFlowLph == 0.0);

	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Light;
	TestTrue(TEXT("The filter's pump is serviced"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, FilterId, &Kind) && Kind == EAquariaEquipmentKind::Filter);
	const FAquariaFilterState& Filter = *Tank.FindFilter(FilterId);
	TestTrue(TEXT("...as new, flowing again at once"), Filter.PumpCondition == 1.0 && Filter.CurrentFlowLph > 0.0
		&& Filter.CurrentFlowLph == FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning) && Filter.PumpLifeHours == 100.0);

	Tank.FindHeater(HeaterId)->SetpointC = 27.0;
	FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, false);
	TestTrue(TEXT("The heater is replaced"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, HeaterId, &Kind) && Kind == EAquariaEquipmentKind::Heater);
	const FAquariaHeaterState& Heater = *Tank.FindHeater(HeaterId);
	TestTrue(TEXT("...as new, set and switched as it was"), Heater.Condition == 1.0 && Heater.SetpointC == 27.0 && !Heater.bPowered && Heater.LifeHours == 100.0);

	TestTrue(TEXT("The air pump gets a new diaphragm"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, PumpId, &Kind) && Kind == EAquariaEquipmentKind::AirPump);
	TestTrue(TEXT("...as new, and the sponge filter flows again at once"), Tank.FindAirPump(PumpId)->Condition == 1.0 && Tank.FindFilter(SpongeId)->CurrentFlowLph > 0.0);

	TestTrue(TEXT("The feeder's drum is cleaned"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, FeederId, &Kind) && Kind == EAquariaEquipmentKind::Feeder);
	TestEqual(TEXT("...as new"), Tank.FindFeeder(FeederId)->Condition, 1.0);
	RunFor(Tank, WithoutFishHarm(Tuning), 2.0 * Hour);
	TestTrue(TEXT("...and feeds again"), Tank.FindFeeder(FeederId)->FeedingsGiven == 1 && Tank.FindFeeder(FeederId)->FeedingsMissed == 0);

	TestFalse(TEXT("A light does not wear: nothing to service"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, LightId, &Kind));
	TestEqual(TEXT("...though it is known as a light"), Kind, EAquariaEquipmentKind::Light);
	Tank.FindFilter(SpongeId)->PumpCondition = 0.5;
	TestFalse(TEXT("An air-driven filter has no pump of its own: its air pump is serviced instead"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, SpongeId, &Kind));
	TestTrue(TEXT("...changing nothing"), Kind == EAquariaEquipmentKind::Filter && Tank.FindFilter(SpongeId)->PumpCondition == 0.5);
	TestFalse(TEXT("An id the tank does not have is refused"), FAquariaTankSimulator::ServiceEquipment(Tank, Tuning, FGuid::NewGuid()));
	TestFalse(TEXT("...and is no kind"), FAquariaTankSimulator::FindEquipmentKind(Tank, FGuid::NewGuid(), Kind));
	TestTrue(TEXT("Each kind is found by its id"), FAquariaTankSimulator::FindEquipmentKind(Tank, HeaterId, Kind) && Kind == EAquariaEquipmentKind::Heater
		&& FAquariaTankSimulator::FindEquipmentKind(Tank, FeederId, Kind) && Kind == EAquariaEquipmentKind::Feeder);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWearValidationTest, "Aquaria.Sim.Wear.Validation", AquariaSimTest::Flags)

bool FAquariaWearValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWearTest;
	AddExpectedMessagePlain(TEXT("corrected 1 invalid simulation value"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 4);
	const double NaN = std::numeric_limits<double>::quiet_NaN();

	FAquariaTankState Tank = MakeTank();
	FAquariaTankSimulator::InstallFilter(Tank, MakePumpedSpec(100.0), FGuid::NewGuid());
	FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), FGuid::NewGuid(), 25.0);
	FAquariaTankSimulator::InstallAirPump(Tank, MakeWearingAirPumpSpec(100.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	FAquariaTankSimulator::InstallFeeder(Tank, MakeFeederSpec(50), FGuid::NewGuid(), { 10.0 }, 100.0, true);
	TArray<FString> Errors;
	TestTrue(TEXT("A tank whose parts wear is valid"), AquariaStateValidation::ValidateTank(Tank, Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}
	Tank.bLivesFromModels = true;
	TestTrue(TEXT("...also while it waits for its models' lives"), AquariaStateValidation::ValidateTank(Tank, Errors));
	Tank.bLivesFromModels = false;

	auto Refused = [this, &Tank](const TCHAR* What, const TCHAR* Field, TFunctionRef<void(FAquariaTankState&)> Break)
	{
		FAquariaTankState Broken = Tank;
		Break(Broken);
		TArray<FString> BrokenErrors;
		TestFalse(What, AquariaStateValidation::ValidateTank(Broken, BrokenErrors));
		TestTrue(FString::Printf(TEXT("...naming %s"), Field), BrokenErrors.ContainsByPredicate([Field](const FString& Error) { return Error.Contains(Field); }));
	};
	Refused(TEXT("A filter pump better than new"), TEXT("PumpCondition"), [](FAquariaTankState& T) { T.Filters[0].PumpCondition = 1.5; });
	Refused(TEXT("A negative pump life"), TEXT("PumpLifeHours"), [](FAquariaTankState& T) { T.Filters[0].PumpLifeHours = -1.0; });
	Refused(TEXT("A pump life past the limit"), TEXT("PumpLifeHours"), [](FAquariaTankState& T) { T.Filters[0].PumpLifeHours = 2.0 * AquariaWear::MaxLifeHours; });
	Refused(TEXT("A heater worse than failed"), TEXT("Condition"), [](FAquariaTankState& T) { T.Heaters[0].Condition = -0.1; });
	Refused(TEXT("A NaN heater life"), TEXT("LifeHours"), [NaN](FAquariaTankState& T) { T.Heaters[0].LifeHours = NaN; });
	Refused(TEXT("An air pump better than new"), TEXT("Condition"), [](FAquariaTankState& T) { T.AirPumps[0].Condition = 1.01; });
	Refused(TEXT("A negative air pump life"), TEXT("LifeHours"), [](FAquariaTankState& T) { T.AirPumps[0].LifeHours = -5.0; });
	Refused(TEXT("A NaN feeder drum"), TEXT("Condition"), [NaN](FAquariaTankState& T) { T.Feeders[0].Condition = NaN; });
	Refused(TEXT("A negative feeder life"), TEXT("LifeFeedings"), [](FAquariaTankState& T) { T.Feeders[0].LifeFeedings = -1; });

	// Models: a life is 0 (it does not wear) up to the limit.
	FAquariaHeaterSpec Heater = MakeHeaterSpec(-1.0);
	Errors.Reset();
	TestFalse(TEXT("A heater model with a negative life is not usable"), FAquariaTankSimulator::IsUsableHeater(Heater, TEXT("H"), Errors));
	Heater.LifeHours = 0.0;
	TestTrue(TEXT("...one with none is (it does not wear)"), FAquariaTankSimulator::IsUsableHeater(Heater, TEXT("H"), Errors));
	Errors.Reset();
	TestFalse(TEXT("A feeder model with too long a life is not usable"), FAquariaTankSimulator::IsUsableFeeder(MakeFeederSpec(AquariaWear::MaxLifeFeedings + 1), TEXT("F"), Errors));
	TestFalse(TEXT("An air pump model with a NaN life is not usable"), FAquariaTankSimulator::IsUsableAirPump(MakeWearingAirPumpSpec(NaN), TEXT("A"), Errors));
	TestFalse(TEXT("A filter model with a negative pump life is not usable"), FAquariaTankSimulator::IsUsableFilterModel(MakePumpedSpec(-1.0), TEXT("M"), Errors));

	// Out-of-range conditions are corrected at the next step, a NaN to new (each step logs one).
	const FAquariaSimTuning Tuning = WithoutAlgae();
	const int32 CorrectionsBefore = Tank.InvalidValueCorrections;
	Tank.Heaters[0].Condition = NaN;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("A NaN heater condition is corrected to new (a NaN part does not wear: the correction is at the step's end)"), Tank.Heaters[0].Condition, 1.0);
	Tank.AirPumps[0].Condition = 2.0;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("An air pump better than new is corrected to new"), Tank.AirPumps[0].Condition, 1.0);
	Tank.Feeders[0].Condition = -1.0;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("A feeder worse than failed is corrected to failed"), Tank.Feeders[0].Condition, 0.0);
	Tank.Filters[0].PumpCondition = NaN;
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestEqual(TEXT("A NaN filter pump is corrected to new"), Tank.Filters[0].PumpCondition, 1.0);
	TestEqual(TEXT("...each counted"), Tank.InvalidValueCorrections, CorrectionsBefore + 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWearHostTest, "Aquaria.Sim.Host.Wear", AquariaSimTest::Flags)

bool FAquariaWearHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWearTest;
	AddExpectedMessagePlain(TEXT("ServiceTankEquipment: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("TakeEquipmentLives: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	// A tank loaded from a save made before equipment wore: every part as new, without a life yet.
	FAquariaTankState Initial = MakeTank();
	const FGuid TankId = Initial.TankId;
	const FGuid FilterId = FGuid::NewGuid();
	const FGuid SpongeId = FGuid::NewGuid();
	const FGuid HeaterId = FGuid::NewGuid();
	const FGuid PumpId = FGuid::NewGuid();
	const FGuid FeederId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallFilter(Initial, MakePumpedSpec(0.0), FilterId);
	FAquariaTankSimulator::InstallFilter(Initial, MakeSpongeSpec(), SpongeId);
	FAquariaTankSimulator::InstallHeater(Initial, MakeHeaterSpec(0.0), HeaterId, 25.0);
	FAquariaTankSimulator::InstallAirPump(Initial, MakeWearingAirPumpSpec(0.0), PumpId, EAquariaAirPumpMode::Always);
	FAquariaTankSimulator::InstallFeeder(Initial, MakeFeederSpec(0), FeederId, { 10.0 }, 100.0, true);
	Initial.bLivesFromModels = true;
	FAquariaSimulation Simulation;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));

	const auto LifeOf = [](EAquariaEquipmentKind Kind, FName ModelId) -> double
	{
		switch (Kind)
		{
		case EAquariaEquipmentKind::Filter: return ModelId == FName(TEXT("filter.example.compact_canister")) ? 2000.0 : 999.0;
		case EAquariaEquipmentKind::Heater: return 1500.0;
		case EAquariaEquipmentKind::AirPump: return 1.0e300; // past the limit: clamped
		case EAquariaEquipmentKind::Feeder: return 1.0e300; // would not fit an int32: clamped first
		default: return 0.0;
		}
	};
	TestTrue(TEXT("The tank takes its parts' lives from their models"), Simulation.TakeEquipmentLives(TankId, LifeOf));
	const FAquariaTankState& Tank = *Simulation.FindTank(TankId);
	TestTrue(TEXT("...each part its own"), Tank.FindFilter(FilterId)->PumpLifeHours == 2000.0 && Tank.FindHeater(HeaterId)->LifeHours == 1500.0);
	TestTrue(TEXT("...an air-driven filter none (its air pump wears instead)"), Tank.FindFilter(SpongeId)->PumpLifeHours == 0.0);
	TestTrue(TEXT("...lives past the limits clamped"), Tank.FindAirPump(PumpId)->LifeHours == AquariaWear::MaxLifeHours
		&& Tank.FindFeeder(FeederId)->LifeFeedings == AquariaWear::MaxLifeFeedings);
	TestFalse(TEXT("...and the tank is no longer marked"), Tank.bLivesFromModels);
	TestFalse(TEXT("A tank not marked is not changed"), Simulation.TakeEquipmentLives(TankId, LifeOf));
	TestFalse(TEXT("Nor an unknown tank"), Simulation.TakeEquipmentLives(FGuid::NewGuid(), LifeOf));

	Simulation.RunSteps(60);
	TestTrue(TEXT("Through the host's steps the heater wears"), Simulation.FindTank(TankId)->FindHeater(HeaterId)->Condition < 1.0);
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Light;
	TestTrue(TEXT("The heater is serviced through the host"), Simulation.ServiceTankEquipment(TankId, HeaterId, &Kind) && Kind == EAquariaEquipmentKind::Heater);
	TestEqual(TEXT("...as new"), Simulation.FindTank(TankId)->FindHeater(HeaterId)->Condition, 1.0);
	TestFalse(TEXT("An unknown tank's equipment is not serviced"), Simulation.ServiceTankEquipment(FGuid::NewGuid(), HeaterId));
	return true;
}

#endif
