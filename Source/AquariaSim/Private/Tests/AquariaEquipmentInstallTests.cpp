// Adding and removing equipment (M22): the host installs a new heater, light, air pump or feeder in
// a tank, checked as a whole tank and its id against the whole simulation, and takes one out again,
// the air-driven filters following at once; a filter is swapped, never removed.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimulation.h"

namespace AquariaEquipmentInstallTests
{
	using namespace AquariaSimTest;

	FAquariaHeaterSpec MakeHeater()
	{
		FAquariaHeaterSpec Spec;
		Spec.ModelId = TEXT("heater.example");
		Spec.PowerW = 100.0;
		Spec.MinSetpointC = 18.0;
		Spec.MaxSetpointC = 32.0;
		Spec.ThermostatBandC = 0.5;
		Spec.LifeHours = 1000.0;
		return Spec;
	}

	FAquariaFeederSpec MakeFeeder()
	{
		FAquariaFeederSpec Spec;
		Spec.ModelId = TEXT("feeder.example.drum");
		Spec.HopperCapacityMg = 10000.0;
		Spec.MinPortionMg = 50.0;
		Spec.MaxPortionMg = 600.0;
		Spec.MaxFeedingsPerDay = 4;
		Spec.LifeFeedings = 500;
		return Spec;
	}

	/** An air-driven sponge filter (one foam block), independent of the content data. */
	FAquariaFilterModelSpec MakeSponge()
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaInstallAndRemoveEquipmentTest, "Aquaria.Sim.Equipment.InstallAndRemove", AquariaSimTest::Flags)

bool FAquariaInstallAndRemoveEquipmentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEquipmentInstallTests;
	FAquariaSimulation Simulation;
	FAquariaTankState Start = MakeDarkTank(100.0);
	FAquariaTankSimulator::InstallFilter(Start, MakeCompactCanisterSpec(), FGuid::NewGuid());
	const FGuid TankId = Start.TankId;
	const FGuid FilterId = Start.Filters[0].FilterId;
	Simulation.AddTank(MoveTemp(Start));
	Simulation.RunSteps(30);
	const double Now = Simulation.FindTank(TankId)->SimTimeSeconds;
	TestTrue(TEXT("The tank has run a while"), Now > 0.0);

	// Refusals change nothing.
	AddExpectedMessagePlain(TEXT("InstallTankHeater:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	FAquariaHeaterSpec Unusable = MakeHeater();
	Unusable.ModelId = NAME_None;
	TestFalse(TEXT("An unknown tank takes no heater"), Simulation.InstallTankHeater(FGuid::NewGuid(), MakeHeater(), FGuid::NewGuid(), 25.0));
	TestFalse(TEXT("A heater needs a valid id"), Simulation.InstallTankHeater(TankId, MakeHeater(), FGuid(), 25.0));
	TestFalse(TEXT("...one not used anywhere in the simulation (here, the filter's)"), Simulation.InstallTankHeater(TankId, MakeHeater(), FilterId, 25.0));
	TestFalse(TEXT("An unusable model is refused"), Simulation.InstallTankHeater(TankId, Unusable, FGuid::NewGuid(), 25.0));
	TestEqual(TEXT("...and the tank has no heater"), Simulation.FindTank(TankId)->Heaters.Num(), 0);

	// A heater, its setpoint clamped to its dial, new and installed now.
	const FGuid HeaterId = FGuid::NewGuid();
	TestTrue(TEXT("A heater is installed"), Simulation.InstallTankHeater(TankId, MakeHeater(), HeaterId, 40.0));
	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	const FAquariaHeaterState* Heater = Tank->FindHeater(HeaterId);
	TestTrue(TEXT("...with its id and model"), Heater && Heater->ModelId == MakeHeater().ModelId && Tank->Heaters.Num() == 1);
	TestTrue(TEXT("...its setpoint clamped to its dial, new, installed now"), Heater && Heater->SetpointC == 32.0 && Heater->Condition == 1.0 && Heater->InstalledAtSimSeconds == Now);
	TestFalse(TEXT("Its id cannot be given to another part"), Simulation.InstallTankHeater(TankId, MakeHeater(), HeaterId, 25.0));

	// A light, an air pump and a feeder.
	const FGuid LightId = FGuid::NewGuid();
	const FGuid PumpId = FGuid::NewGuid();
	const FGuid FeederId = FGuid::NewGuid();
	TestTrue(TEXT("A light is installed on its timer"), Simulation.InstallTankLight(TankId, MakeLightSpec(), LightId, 9.0, 21.0));
	TestTrue(TEXT("An air pump is installed in its mode"), Simulation.InstallTankAirPump(TankId, MakeAirPumpSpec(), PumpId, EAquariaAirPumpMode::LightsOff));
	TestTrue(TEXT("A feeder is installed"), Simulation.InstallTankFeeder(TankId, MakeFeeder(), FeederId, { 8.0, 18.0 }, 100.0, false));
	Tank = Simulation.FindTank(TankId);
	const FAquariaLightState* Light = Tank->FindLight(LightId);
	const FAquariaAirPumpState* Pump = Tank->FindAirPump(PumpId);
	const FAquariaFeederState* Feeder = Tank->FindFeeder(FeederId);
	TestTrue(TEXT("...the light with its timer"), Light && Light->OnHour == 9.0 && Light->OffHour == 21.0);
	TestTrue(TEXT("...the pump in its mode"), Pump && Pump->Mode == EAquariaAirPumpMode::LightsOff && Pump->Condition == 1.0);
	TestTrue(TEXT("...the feeder full, switched off, with its portion and times"), Feeder && Feeder->FoodInHopperMg == 10000.0 && !Feeder->bPowered
		&& Feeder->PortionMg == 100.0 && Feeder->FeedingHours == TArray<double>({ 8.0, 18.0 }));
	FString Problem;
	TestTrue(FString::Printf(TEXT("The tank stays valid (%s)"), *Problem), AquariaSimTest::IsTankValid(*Tank, Problem));

	// A model out of range is refused as a swap refuses it, not clamped into use.
	{
		AddExpectedMessagePlain(TEXT("InstallTankLight: The new light: Intensity"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		AddExpectedMessagePlain(TEXT("InstallTankAirPump: The new air pump: PowerW"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		AddExpectedMessagePlain(TEXT("InstallTankFeeder: The new feeder"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
		FAquariaLightSpec TooBright = MakeLightSpec();
		TooBright.Intensity = FAquariaLightSpec::MaxIntensity + 2.0;
		FAquariaAirPumpSpec NegativePower = MakeAirPumpSpec();
		NegativePower.PowerW = -1.0;
		FAquariaFeederSpec NoHopper = MakeFeeder();
		NoHopper.HopperCapacityMg = 0.0;
		TestFalse(TEXT("A light brighter than any is refused"), Simulation.InstallTankLight(TankId, TooBright, FGuid::NewGuid(), 9.0, 21.0));
		TestFalse(TEXT("...an air pump drawing negative power"), Simulation.InstallTankAirPump(TankId, NegativePower, FGuid::NewGuid(), EAquariaAirPumpMode::Always));
		TestFalse(TEXT("...a feeder with no hopper"), Simulation.InstallTankFeeder(TankId, NoHopper, FGuid::NewGuid(), { 8.0 }, 100.0, false));
		Tank = Simulation.FindTank(TankId);
		TestTrue(TEXT("...adding nothing"), Tank->Lights.Num() == 1 && Tank->AirPumps.Num() == 1 && Tank->Feeders.Num() == 1);
	}

	// A tank still to take a kind from its setup (an older save whose setup's part could not be
	// given) takes the player's part instead, and no longer waits for the setup's.
	{
		FAquariaTankState Waiting = MakeDarkTank(60.0);
		FAquariaTankSimulator::InstallFilter(Waiting, MakeCompactCanisterSpec(), FGuid::NewGuid());
		Waiting.bHeatersFromSetup = true;
		Waiting.bLightsFromSetup = true;
		Waiting.bAirPumpsFromSetup = true;
		Waiting.bFeedersFromSetup = true;
		const FGuid WaitingId = Waiting.TankId;
		Simulation.AddTank(MoveTemp(Waiting));
		TestTrue(TEXT("A tank waiting for its setup's parts takes a heater"), Simulation.InstallTankHeater(WaitingId, MakeHeater(), FGuid::NewGuid(), 25.0));
		TestTrue(TEXT("...a light"), Simulation.InstallTankLight(WaitingId, MakeLightSpec(), FGuid::NewGuid(), 9.0, 21.0));
		TestTrue(TEXT("...an air pump"), Simulation.InstallTankAirPump(WaitingId, MakeAirPumpSpec(), FGuid::NewGuid(), EAquariaAirPumpMode::Always));
		TestTrue(TEXT("...and a feeder"), Simulation.InstallTankFeeder(WaitingId, MakeFeeder(), FGuid::NewGuid(), { 8.0 }, 100.0, false));
		const FAquariaTankState* Took = Simulation.FindTank(WaitingId);
		TestTrue(TEXT("...and waits for none of the setup's now"), Took && !Took->bHeatersFromSetup && !Took->bLightsFromSetup && !Took->bAirPumpsFromSetup && !Took->bFeedersFromSetup);
		TestTrue(FString::Printf(TEXT("...valid (%s)"), *Problem), Took && AquariaSimTest::IsTankValid(*Took, Problem));
		Simulation.RemoveTank(WaitingId);
		Tank = Simulation.FindTank(TankId);
	}

	// Removing: a filter stays, an unknown id or tank is refused.
	AddExpectedMessagePlain(TEXT("RemoveEquipment:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("RemoveTankEquipment: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Heater;
	TestFalse(TEXT("A filter is not removed"), Simulation.RemoveTankEquipment(TankId, FilterId, &Kind));
	TestTrue(TEXT("...though it is named as one"), Kind == EAquariaEquipmentKind::Filter && Simulation.FindTank(TankId)->Filters.Num() == 1);
	TestFalse(TEXT("An id the tank does not have is refused"), Simulation.RemoveTankEquipment(TankId, FGuid::NewGuid()));
	TestFalse(TEXT("...as is an unknown tank"), Simulation.RemoveTankEquipment(FGuid::NewGuid(), HeaterId));

	// Each of the others comes out; its id is free again.
	TestTrue(TEXT("The heater comes out"), Simulation.RemoveTankEquipment(TankId, HeaterId, &Kind) && Kind == EAquariaEquipmentKind::Heater);
	TestEqual(TEXT("...leaving no heater"), Simulation.FindTank(TankId)->Heaters.Num(), 0);
	TestTrue(TEXT("...and its id can be used again"), Simulation.InstallTankHeater(TankId, MakeHeater(), HeaterId, 25.0));
	const double SystemN = Simulation.FindTank(TankId)->GetSystemNitrogenMgN();
	TestTrue(TEXT("The feeder comes out"), Simulation.RemoveTankEquipment(TankId, FeederId, &Kind) && Kind == EAquariaEquipmentKind::Feeder);
	TestEqual(TEXT("...its hopper's dry food never part of the system's nitrogen"), Simulation.FindTank(TankId)->GetSystemNitrogenMgN(), SystemN);
	TestTrue(TEXT("The light and the air pump come out"), Simulation.RemoveTankEquipment(TankId, LightId) && Simulation.RemoveTankEquipment(TankId, PumpId));
	Tank = Simulation.FindTank(TankId);
	TestTrue(TEXT("...leaving the heater and the filter"), Tank->Lights.IsEmpty() && Tank->AirPumps.IsEmpty() && Tank->Feeders.IsEmpty() && Tank->Heaters.Num() == 1 && Tank->Filters.Num() == 1);
	TestTrue(FString::Printf(TEXT("The tank stays valid (%s)"), *Problem), AquariaSimTest::IsTankValid(*Tank, Problem));

	// The host keeps running it.
	Simulation.RunSteps(30);
	TestTrue(TEXT("...and keeps running"), Simulation.FindTank(TankId)->SimTimeSeconds > Now);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaInstallAndRemoveAirTest, "Aquaria.Sim.Equipment.AirFollows", AquariaSimTest::Flags)

bool FAquariaInstallAndRemoveAirTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEquipmentInstallTests;
	FAquariaSimulation Simulation;
	FAquariaTankState Start = MakeTank(100.0); // lit 10:00-20:00
	FAquariaTankSimulator::InstallFilter(Start, MakeSponge(), FGuid::NewGuid());
	Start.SimTimeSeconds = (12.0 - AquariaUnits::StartHourOfDay) * Hour; // noon: the lights are on
	const FGuid TankId = Start.TankId;
	const FGuid LightId = Start.Lights[0].LightId;
	Simulation.AddTank(MoveTemp(Start));
	auto Sponge = [&]() { return Simulation.FindTank(TankId)->Filters[0]; };
	TestEqual(TEXT("A sponge filter without an air pump does not flow"), Sponge().CurrentFlowLph, 0.0);

	const FGuid PumpId = FGuid::NewGuid();
	TestTrue(TEXT("An air pump running all day is installed"), Simulation.InstallTankAirPump(TankId, MakeAirPumpSpec(120.0, 3.0), PumpId, EAquariaAirPumpMode::Always));
	TestEqual(TEXT("...and the sponge flows at once on its air (1.5 x 120 L/h)"), Sponge().CurrentFlowLph, 180.0, 1e-9);
	TestTrue(TEXT("Taking the pump out..."), Simulation.RemoveTankEquipment(TankId, PumpId));
	TestTrue(TEXT("...stops the sponge at once"), Sponge().CurrentFlowLph == 0.0 && Sponge().DrivingAirLph == 0.0);

	// A pump that runs while the lights are off: taking the light out sets it going.
	TestTrue(TEXT("A pump for the dark hours is installed"), Simulation.InstallTankAirPump(TankId, MakeAirPumpSpec(120.0, 3.0), PumpId, EAquariaAirPumpMode::LightsOff));
	TestEqual(TEXT("...and at noon, under the light, gives no air"), Sponge().CurrentFlowLph, 0.0);
	TestTrue(TEXT("Taking the light out..."), Simulation.RemoveTankEquipment(TankId, LightId));
	TestEqual(TEXT("...leaves the tank dark, so the pump runs and the sponge flows at once"), Sponge().CurrentFlowLph, 180.0, 1e-9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
