// Lights and air pumps as equipment (M13): their actions, energy use, the air pump's gas exchange
// and the day-night scenario that makes running it at night the sensible setting.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaCarbonate.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include <limits>

namespace AquariaLightAirTest
{
	using namespace AquariaSimTest;

	/** Lowest dissolved oxygen (mg/L) and mean free CO2 while the light is on (mg/L), sampled every step. */
	struct FDayNight
	{
		double LowestOxygenMgPerL = TNumericLimits<double>::Max();
		double LitCo2Sum = 0.0;
		int32 LitSteps = 0;
		double PlantDryMassStartMg = 0.0;
		double PlantDryMassEndMg = 0.0;
		double AirPumpEnergyWh = 0.0;

		double GetMeanLitCo2() const { return LitSteps > 0 ? LitCo2Sum / LitSteps : 0.0; }
	};

	double PlantDryMass(const FAquariaTankState& Tank)
	{
		double Mass = 0.0;
		for (const FAquariaPlantState& Plant : Tank.Plants)
		{
			Mass += Plant.DryMassMg;
		}
		return Mass;
	}

	/**
	 * A planted, well-stocked 250 L tank: a mature filter turning the water over once an hour (250
	 * L/h), 30 fish of 4 g, four plants at 60% and 10 mg/L of nitrate for them; its light on
	 * 10:00-20:00, with an air pump of 150 L/h in Mode. Runs a day to settle, then Days more, and
	 * records the second part.
	 */
	FDayNight RunPlantedTank(EAquariaAirPumpMode Mode, int32 Days)
	{
		const FAquariaSimTuning Tuning = WithoutFishHarm();
		FAquariaTankState Tank = MakeTank();
		FAquariaFilterModelSpec Filter = MakeCompactCanisterSpec();
		Filter.NominalFlowLph = 250.0;
		FAquariaTankSimulator::InstallFilter(Tank, Filter, FGuid::NewGuid());
		SetMaturity(Tank, 1.0, 1.0);
		AddFishSchool(Tank, 30, 4.0, 0.3);
		Tank.Water.NitrateMgN = 10.0 / AquariaUnits::NitrogenToNitrateNO3 * Tank.Water.VolumeL;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			AddPlantItem(Tank, MakePlantSpec(), 0.6);
		}
		FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(150.0, 4.0), FGuid::NewGuid(), Mode);
		RunFor(Tank, Tuning, Day);

		FDayNight Result;
		Result.PlantDryMassStartMg = PlantDryMass(Tank);
		const int32 Steps = FMath::RoundToInt32(Days * Day / StepSeconds);
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			const FAquariaStepReport Report = FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
			Result.AirPumpEnergyWh += Report.AirPumpEnergyWh;
			Result.LowestOxygenMgPerL = FMath::Min(Result.LowestOxygenMgPerL, Tank.Water.GetDissolvedOxygenMgPerL());
			if (FAquariaTankSimulator::GetLightLevel(Tank) > 0.0)
			{
				Result.LitCo2Sum += AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water);
				++Result.LitSteps;
			}
		}
		Result.PlantDryMassEndMg = PlantDryMass(Tank);
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAirActionsTest, "Aquaria.Sim.LightAir.EquipmentActions", AquariaSimTest::Flags)

bool FAquariaLightAirActionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaLightAirTest;
	AddExpectedMessagePlain(TEXT("ReplaceLight: Light: Intensity must be within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceAirPump: Air pump: AirflowLph must be within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState Tank = MakeDarkTank();

	// Lights: timer, switch and swaps.
	const FGuid LightId = FGuid::NewGuid();
	FAquariaLightState& Installed = FAquariaTankSimulator::InstallLight(Tank, MakeLightSpec(1.0, 20.0), LightId, -3.0, 30.0);
	TestTrue(TEXT("Installing keeps the timer on the clock"), Installed.OnHour == 0.0 && Installed.OffHour == 24.0 && Installed.bPowered && Installed.LightId == LightId);
	TestTrue(TEXT("...and an invalid id gets a new one"), FAquariaTankSimulator::InstallLight(Tank, MakeLightSpec(), FGuid(), 10.0, 20.0).LightId.IsValid());
	Tank.Lights.SetNum(1);
	TestTrue(TEXT("A timer over midnight is set"), FAquariaTankSimulator::SetLightSchedule(Tank, LightId, 22.0, 6.0) && Tank.Lights[0].OnHour == 22.0 && Tank.Lights[0].OffHour == 6.0);
	TestFalse(TEXT("An hour past 24 is refused"), FAquariaTankSimulator::SetLightSchedule(Tank, LightId, 10.0, 25.0));
	TestFalse(TEXT("...a negative hour too"), FAquariaTankSimulator::SetLightSchedule(Tank, LightId, -1.0, 20.0));
	TestFalse(TEXT("...and a NaN"), FAquariaTankSimulator::SetLightSchedule(Tank, LightId, std::numeric_limits<double>::quiet_NaN(), 20.0));
	TestFalse(TEXT("...and an unknown light"), FAquariaTankSimulator::SetLightSchedule(Tank, FGuid::NewGuid(), 10.0, 20.0));
	TestTrue(TEXT("...changing nothing"), Tank.Lights[0].OnHour == 22.0 && Tank.Lights[0].OffHour == 6.0);

	Tank.Lights[0].EnergyUsedWh = 50.0;
	FAquariaTankSimulator::SetLightPowered(Tank, LightId, false);
	FAquariaLightSpec Bright = MakeLightSpec(1.6, 36.0);
	Bright.ModelId = TEXT("light.example.bright");
	TestTrue(TEXT("A light is replaced"), FAquariaTankSimulator::ReplaceLight(Tank, LightId, Bright));
	const FAquariaLightState& Replaced = Tank.Lights[0];
	TestTrue(TEXT("...keeping its id, timer and switch, with the new model's brightness and power"), Replaced.LightId == LightId && Replaced.ModelId == Bright.ModelId
		&& Replaced.Intensity == 1.6 && Replaced.PowerW == 36.0 && Replaced.OnHour == 22.0 && Replaced.OffHour == 6.0 && !Replaced.bPowered);
	TestTrue(TEXT("...and a fresh energy meter"), Replaced.EnergyUsedWh == 0.0);
	FAquariaLightSpec TooBright = MakeLightSpec(FAquariaLightSpec::MaxIntensity + 1.0);
	TArray<FString> Errors;
	TestFalse(TEXT("A light brighter than any is not usable"), FAquariaTankSimulator::IsUsableLight(TooBright, TEXT("Light"), Errors));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), Errors.IsEmpty() ? TEXT("") : *Errors[0]), Errors.Num() == 1 && Errors[0].StartsWith(TEXT("Light: Intensity must be within")));
	TestFalse(TEXT("...and is not put in"), FAquariaTankSimulator::ReplaceLight(Tank, LightId, TooBright));
	FAquariaLightSpec Unnamed = MakeLightSpec();
	Unnamed.ModelId = NAME_None;
	Unnamed.PowerW = -1.0;
	Errors.Reset();
	TestFalse(TEXT("A light without a model id and with negative power is not usable"), FAquariaTankSimulator::IsUsableLight(Unnamed, TEXT("Light"), Errors));
	TestEqual(TEXT("...one message per problem"), Errors.Num(), 2);
	TestFalse(TEXT("An unknown light is not replaced"), FAquariaTankSimulator::ReplaceLight(Tank, FGuid::NewGuid(), Bright));
	TestTrue(TEXT("...and the light is unchanged"), Tank.Lights[0].ModelId == Bright.ModelId);

	// Air pumps: modes and swaps.
	const FGuid PumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(150.0, 4.0), PumpId, EAquariaAirPumpMode::LightsOff);
	TestTrue(TEXT("An air pump is installed in its mode"), Tank.AirPumps.Num() == 1 && Tank.AirPumps[0].Mode == EAquariaAirPumpMode::LightsOff && Tank.AirPumps[0].AirflowLph == 150.0);
	TestTrue(TEXT("Installing with an unknown mode leaves it off"),
		FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(), FGuid::NewGuid(), static_cast<EAquariaAirPumpMode>(7)).Mode == EAquariaAirPumpMode::Off);
	Tank.AirPumps.SetNum(1);
	TestTrue(TEXT("Its mode is set"), FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Always) && Tank.AirPumps[0].Mode == EAquariaAirPumpMode::Always);
	TestFalse(TEXT("An unknown mode is refused"), FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, static_cast<EAquariaAirPumpMode>(7)));
	TestFalse(TEXT("...and an unknown pump"), FAquariaTankSimulator::SetAirPumpMode(Tank, FGuid::NewGuid(), EAquariaAirPumpMode::Off));
	TestTrue(TEXT("...changing nothing"), Tank.AirPumps[0].Mode == EAquariaAirPumpMode::Always);
	Tank.AirPumps[0].EnergyUsedWh = 10.0;
	FAquariaAirPumpSpec Small = MakeAirPumpSpec(60.0, 2.0);
	Small.ModelId = TEXT("air_pump.example.tiny");
	TestTrue(TEXT("An air pump is replaced"), FAquariaTankSimulator::ReplaceAirPump(Tank, PumpId, Small));
	TestTrue(TEXT("...keeping its id and mode, with a fresh energy meter"), Tank.AirPumps[0].AirPumpId == PumpId && Tank.AirPumps[0].ModelId == Small.ModelId
		&& Tank.AirPumps[0].AirflowLph == 60.0 && Tank.AirPumps[0].PowerW == 2.0 && Tank.AirPumps[0].Mode == EAquariaAirPumpMode::Always && Tank.AirPumps[0].EnergyUsedWh == 0.0);
	FAquariaAirPumpSpec Gale = MakeAirPumpSpec(FAquariaAirPumpSpec::MaxAirflowLph + 1.0);
	Errors.Reset();
	TestFalse(TEXT("An air pump past the largest airflow is not usable"), FAquariaTankSimulator::IsUsableAirPump(Gale, TEXT("Air pump"), Errors));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), Errors.IsEmpty() ? TEXT("") : *Errors[0]), Errors.Num() == 1 && Errors[0].StartsWith(TEXT("Air pump: AirflowLph must be within")));
	TestFalse(TEXT("...and is not put in"), FAquariaTankSimulator::ReplaceAirPump(Tank, PumpId, Gale) || Tank.AirPumps[0].AirflowLph != 60.0);

	// When a pump runs.
	FAquariaAirPumpState Pump;
	Pump.Mode = EAquariaAirPumpMode::Off;
	TestTrue(TEXT("Off: never runs"), !Pump.RunsAtLightLevel(0.0) && !Pump.RunsAtLightLevel(1.0));
	Pump.Mode = EAquariaAirPumpMode::Always;
	TestTrue(TEXT("Always: runs day and night"), Pump.RunsAtLightLevel(0.0) && Pump.RunsAtLightLevel(1.0));
	Pump.Mode = EAquariaAirPumpMode::LightsOff;
	TestTrue(TEXT("At night: runs only in the dark"), Pump.RunsAtLightLevel(0.0) && !Pump.RunsAtLightLevel(0.2));
	TestTrue(TEXT("...a NaN light level counts as dark"), Pump.RunsAtLightLevel(std::numeric_limits<double>::quiet_NaN()));

	Errors.Reset();
	TestTrue(FString::Printf(TEXT("The tank's state stays valid (%s)"), *FString::Join(Errors, TEXT(" | "))), AquariaStateValidation::ValidateTank(Tank, Errors));
	Tank.AirPumps[0].Mode = static_cast<EAquariaAirPumpMode>(7);
	Errors.Reset();
	TestFalse(TEXT("A state with an unknown air pump mode is invalid"), AquariaStateValidation::ValidateTank(Tank, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAirEnergyTest, "Aquaria.Sim.LightAir.EnergyAndRunning", AquariaSimTest::Flags)

bool FAquariaLightAirEnergyTest::RunTest(const FString& Parameters)
{
	using namespace AquariaLightAirTest;
	const FAquariaSimTuning Tuning;
	// From 09:00, a day: the 20 W light is lit 10:00-20:00 (10 h), the 4 W pump set to run at night
	// runs the other 14 h.
	FAquariaTankState Tank = MakeTank();
	const FGuid PumpId = FGuid::NewGuid();
	FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(150.0, 4.0), PumpId, EAquariaAirPumpMode::LightsOff);
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestTrue(TEXT("At 09:00, in the dark, the pump runs"), Tank.AirPumps[0].bRunning);
	Tank.SimTimeSeconds = 0.0;
	Tank.Lights[0].EnergyUsedWh = 0.0;
	Tank.AirPumps[0].EnergyUsedWh = 0.0;
	const FAquariaStepReport Report = RunFor(Tank, Tuning, Day);
	TestEqual(TEXT("The light uses 20 W for 10 hours"), Tank.Lights[0].EnergyUsedWh, 200.0, 1e-6);
	TestEqual(TEXT("The pump uses 4 W for 14 hours"), Tank.AirPumps[0].EnergyUsedWh, 56.0, 1e-6);
	TestTrue(TEXT("...as the step reports add up"), FMath::IsNearlyEqual(Report.LightEnergyWh, 200.0, 1e-6) && FMath::IsNearlyEqual(Report.AirPumpEnergyWh, 56.0, 1e-6)
		&& FMath::IsNearlyEqual(Report.AirPumpOnSeconds, 14.0 * Hour, 1e-6));
	Tank.SimTimeSeconds = 2.0 * Hour; // 11:00
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestFalse(TEXT("In the light the pump rests"), Tank.AirPumps[0].bRunning);

	FAquariaTankSimulator::SetLightPowered(Tank, Tank.Lights[0].LightId, false);
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off);
	const FAquariaStepReport Idle = RunFor(Tank, Tuning, Day);
	TestTrue(TEXT("A light switched off and a pump set off use nothing"), Idle.LightEnergyWh == 0.0 && Idle.AirPumpEnergyWh == 0.0 && Idle.AirPumpOnSeconds == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAirExchangeTest, "Aquaria.Sim.LightAir.AirRaisesOxygenAndDrivesOutCo2", AquariaSimTest::Flags)

bool FAquariaAirExchangeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaLightAirTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm();

	// The exchange rate: base + flow + air, each per turnover of the tank's volume.
	FAquariaTankState Still = MakeTankWithFilter();
	Still.Filters[0].CurrentFlowLph = 500.0;
	const double Base = Tuning.BaseReaerationPerHour + Tuning.FlowReaerationPerTurnover * 500.0 / 250.0;
	TestEqual(TEXT("Without air the surface trades at the base and flow rate"), FAquariaTankSimulator::GetGasExchangePerHour(Still, Tuning, 0.0), Base, 1e-12);
	TestEqual(TEXT("150 L/h of air adds 0.5 x 150 / 250 an hour"), FAquariaTankSimulator::GetGasExchangePerHour(Still, Tuning, 150.0), Base + 0.5 * 150.0 / 250.0, 1e-12);
	TestEqual(TEXT("Invalid airflow adds nothing"), FAquariaTankSimulator::GetGasExchangePerHour(Still, Tuning, std::numeric_limits<double>::quiet_NaN()), Base, 1e-12);
	FAquariaTankSimulator::InstallAirPump(Still, MakeAirPumpSpec(150.0), FGuid::NewGuid(), EAquariaAirPumpMode::LightsOff);
	FAquariaTankSimulator::InstallAirPump(Still, MakeAirPumpSpec(50.0), FGuid::NewGuid(), EAquariaAirPumpMode::Always);
	TestEqual(TEXT("Running pumps' airflow adds up: in the dark both run"), FAquariaTankSimulator::GetRunningAirflowLph(Still, 0.0), 200.0);
	TestEqual(TEXT("...in the light only the one that always runs"), FAquariaTankSimulator::GetRunningAirflowLph(Still, 1.0), 50.0);

	// A dark, stocked tank short of oxygen and rich in CO2: with the pump running both return
	// toward the air's faster.
	auto Make = [](EAquariaAirPumpMode Mode)
	{
		FAquariaTankState Tank = MakeDarkTank();
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
		SetMaturity(Tank, 1.0, 1.0);
		AddFishSchool(Tank, 12, 2.0, 0.3);
		Tank.Water.DissolvedOxygenMg = 4.0 * Tank.Water.VolumeL;
		FAquariaTankSimulator::InstallAirPump(Tank, MakeAirPumpSpec(150.0), FGuid::NewGuid(), Mode);
		return Tank;
	};
	FAquariaTankState Off = Make(EAquariaAirPumpMode::Off);
	FAquariaTankState On = Make(EAquariaAirPumpMode::Always);
	RunFor(Off, Tuning, 6.0 * Hour);
	RunFor(On, Tuning, 6.0 * Hour);
	const double OffO2 = Off.Water.GetDissolvedOxygenMgPerL();
	const double OnO2 = On.Water.GetDissolvedOxygenMgPerL();
	const double OffCo2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Off.Water);
	const double OnCo2 = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(On.Water);
	AddInfo(FString::Printf(TEXT("After 6 h in the dark: O2 %.2f mg/L without air, %.2f with; CO2 %.2f mg/L without, %.2f with; pH %.2f / %.2f."),
		OffO2, OnO2, OffCo2, OnCo2, Off.Water.Ph, On.Water.Ph));
	TestTrue(TEXT("The pump raises the oxygen"), OnO2 > OffO2 + 0.2);
	TestTrue(TEXT("...drives out CO2"), OnCo2 < OffCo2);
	TestTrue(TEXT("...and so raises the pH"), On.Water.Ph > Off.Water.Ph);
	TestTrue(TEXT("...and never pushes oxygen past saturation"), OnO2 <= AquariaUnits::OxygenSaturationMgPerL(On.Water.TemperatureC) + 1e-6);

	FAquariaTankState Zero = Make(EAquariaAirPumpMode::Always);
	Zero.AirPumps[0].AirflowLph = 0.0;
	FAquariaTankState Bare = Make(EAquariaAirPumpMode::Off);
	Bare.AirPumps.Reset();
	RunFor(Zero, Tuning, Hour);
	RunFor(Bare, Tuning, Hour);
	TestEqual(TEXT("A pump without airflow changes nothing"), Zero.Water.DissolvedOxygenMg, Bare.Water.DissolvedOxygenMg, 1e-9);
	FString Problem;
	TestTrue(FString::Printf(TEXT("The states stay valid (%s)"), *Problem), IsTankValid(On, Problem));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAirPumpScenarioTest, "Aquaria.Sim.Scenario.AirPumpDayAndNight", AquariaSimTest::Flags)

bool FAquariaAirPumpScenarioTest::RunTest(const FString& Parameters)
{
	using namespace AquariaLightAirTest;
	// A planted, stocked tank over two days with its air pump off, at night only, and always on.
	const FDayNight Off = RunPlantedTank(EAquariaAirPumpMode::Off, 2);
	const FDayNight Night = RunPlantedTank(EAquariaAirPumpMode::LightsOff, 2);
	const FDayNight Always = RunPlantedTank(EAquariaAirPumpMode::Always, 2);
	auto Growth = [](const FDayNight& Run) { return Run.PlantDryMassEndMg - Run.PlantDryMassStartMg; };
	AddInfo(FString::Printf(TEXT("Lowest O2 (mg/L): off %.2f, at night %.2f, always %.2f. CO2 in the light (mg/L): off %.2f, at night %.2f, always %.2f. ")
		TEXT("Plant growth over 2 days (mg): off %.0f, at night %.0f, always %.0f. Air pump energy (Wh): at night %.0f, always %.0f."),
		Off.LowestOxygenMgPerL, Night.LowestOxygenMgPerL, Always.LowestOxygenMgPerL, Off.GetMeanLitCo2(), Night.GetMeanLitCo2(), Always.GetMeanLitCo2(),
		Growth(Off), Growth(Night), Growth(Always), Night.AirPumpEnergyWh, Always.AirPumpEnergyWh));
	TestTrue(TEXT("The plants grow in every case"), Growth(Off) > 0.0 && Growth(Night) > 0.0 && Growth(Always) > 0.0);
	TestTrue(TEXT("Running at night raises the night's lowest oxygen"), Night.LowestOxygenMgPerL > Off.LowestOxygenMgPerL + 0.2);
	TestTrue(TEXT("...most of what running all the time gives (the night is when oxygen runs lowest)"),
		Night.LowestOxygenMgPerL - Off.LowestOxygenMgPerL >= 0.7 * (Always.LowestOxygenMgPerL - Off.LowestOxygenMgPerL));
	TestTrue(TEXT("Running all the time drives out the plants' CO2 by day"), Always.GetMeanLitCo2() < Night.GetMeanLitCo2() - 0.1);
	TestTrue(TEXT("...so the plants grow less than with it running at night"), Growth(Always) < Growth(Night));
	// The night's aeration still lowers the morning's CO2, which builds up again only slowly by day.
	TestTrue(TEXT("Running at night costs the plants a little CO2 by day (less than running all the time)"), Night.GetMeanLitCo2() <= Off.GetMeanLitCo2() && Growth(Night) <= Growth(Off));
	TestTrue(TEXT("At night the 4 W pump runs 14 hours a day (112 Wh in 2 days); always, 24 (192 Wh)"),
		FMath::IsNearlyEqual(Night.AirPumpEnergyWh, 112.0, 1e-6) && FMath::IsNearlyEqual(Always.AirPumpEnergyWh, 192.0, 1e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAirHostTest, "Aquaria.Sim.Host.LightsAndAirPumps", AquariaSimTest::Flags)

bool FAquariaLightAirHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaLightAirTest;
	// The light given the filter's id logs twice: used more than once in the tank, and in use in the simulation.
	AddExpectedMessagePlain(TEXT("SetLights: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 5);
	AddExpectedMessagePlain(TEXT("SetAirPumps: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);
	AddExpectedMessagePlain(TEXT("SetTankLightSchedule: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SetTankLightPowered: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceTankLight: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SetTankAirPumpMode: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceTankAirPump: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeDarkTank();
	FAquariaTankSimulator::InstallFilter(Initial, MakeCompactCanisterSpec(), FGuid::NewGuid());
	const FGuid TankId = Initial.TankId;
	const FGuid FilterId = Initial.Filters[0].FilterId;
	Initial.bLightsFromSetup = true;
	Initial.bAirPumpsFromSetup = true;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));
	FAquariaTankState Other = MakeDarkTank();
	const FGuid OtherLightId = FAquariaTankSimulator::InstallLight(Other, MakeLightSpec(), FGuid::NewGuid(), 10.0, 20.0).LightId;
	TestTrue(TEXT("Another tank registers"), Simulation.AddTank(MoveTemp(Other)));

	FAquariaTankState Scratch = MakeDarkTank();
	const FAquariaLightState Light = FAquariaTankSimulator::InstallLight(Scratch, MakeLightSpec(), FGuid::NewGuid(), 10.0, 20.0);
	const FAquariaAirPumpState Pump = FAquariaTankSimulator::InstallAirPump(Scratch, MakeAirPumpSpec(), FGuid::NewGuid(), EAquariaAirPumpMode::LightsOff);
	TestFalse(TEXT("An unknown tank's lights are refused"), Simulation.SetLights(FGuid::NewGuid(), { Light }));
	FAquariaLightState OffClock = Light;
	OffClock.OffHour = 30.0;
	TestFalse(TEXT("A light off the clock is refused"), Simulation.SetLights(TankId, { OffClock }));
	FAquariaLightState Clashing = Light;
	Clashing.LightId = FilterId;
	TestFalse(TEXT("A light whose id is the filter's is refused"), Simulation.SetLights(TankId, { Clashing }));
	TestTrue(TEXT("The setup's light is given"), Simulation.SetLights(TankId, { Light }));
	TestTrue(TEXT("...and the tank no longer waits for it"), !Simulation.FindTank(TankId)->bLightsFromSetup && Simulation.FindTank(TankId)->Lights.Num() == 1);
	TestFalse(TEXT("A tank that has its lights takes no more from its setup"), Simulation.SetLights(TankId, { Light }));

	FAquariaAirPumpState SharedId = Pump;
	SharedId.AirPumpId = OtherLightId;
	TestFalse(TEXT("An air pump whose id another tank's light has is refused"), Simulation.SetAirPumps(TankId, { SharedId }));
	FAquariaAirPumpState BadMode = Pump;
	BadMode.Mode = static_cast<EAquariaAirPumpMode>(7);
	TestFalse(TEXT("An air pump in an unknown mode is refused"), Simulation.SetAirPumps(TankId, { BadMode }));
	TestTrue(TEXT("The setup's air pump is given"), Simulation.SetAirPumps(TankId, { Pump }));
	TestTrue(TEXT("...and the tank no longer waits for it"), !Simulation.FindTank(TankId)->bAirPumpsFromSetup && Simulation.FindTank(TankId)->AirPumps.Num() == 1);
	TestFalse(TEXT("A tank that has its air pumps takes no more from its setup"), Simulation.SetAirPumps(TankId, { Pump }));

	TestTrue(TEXT("The timer is set through the host"), Simulation.SetTankLightSchedule(TankId, Light.LightId, 9.0, 17.0) && Simulation.FindTank(TankId)->Lights[0].OffHour == 17.0);
	TestTrue(TEXT("The light is switched off through the host"), Simulation.SetTankLightPowered(TankId, Light.LightId, false) && !Simulation.FindTank(TankId)->Lights[0].bPowered);
	FAquariaLightSpec Bright = MakeLightSpec(1.6, 36.0);
	Bright.ModelId = TEXT("light.example.bright");
	TestTrue(TEXT("The light is replaced through the host"), Simulation.ReplaceTankLight(TankId, Light.LightId, Bright) && Simulation.FindTank(TankId)->Lights[0].Intensity == 1.6);
	TestTrue(TEXT("The air pump's mode is set through the host"), Simulation.SetTankAirPumpMode(TankId, Pump.AirPumpId, EAquariaAirPumpMode::Always)
		&& Simulation.FindTank(TankId)->AirPumps[0].Mode == EAquariaAirPumpMode::Always);
	FAquariaAirPumpSpec Tiny = MakeAirPumpSpec(60.0, 2.0);
	Tiny.ModelId = TEXT("air_pump.example.tiny");
	TestTrue(TEXT("The air pump is replaced through the host"), Simulation.ReplaceTankAirPump(TankId, Pump.AirPumpId, Tiny) && Simulation.FindTank(TankId)->AirPumps[0].AirflowLph == 60.0);
	const FGuid Unknown = FGuid::NewGuid();
	TestFalse(TEXT("Unknown tanks are refused: timer"), Simulation.SetTankLightSchedule(Unknown, Light.LightId, 9.0, 17.0));
	TestFalse(TEXT("...switch"), Simulation.SetTankLightPowered(Unknown, Light.LightId, true));
	TestFalse(TEXT("...light swap"), Simulation.ReplaceTankLight(Unknown, Light.LightId, Bright));
	TestFalse(TEXT("...mode"), Simulation.SetTankAirPumpMode(Unknown, Pump.AirPumpId, EAquariaAirPumpMode::Off));
	TestFalse(TEXT("...air pump swap"), Simulation.ReplaceTankAirPump(Unknown, Pump.AirPumpId, Tiny));

	TArray<FString> Errors;
	TestTrue(TEXT("The tank's state stays valid"), AquariaStateValidation::ValidateTank(*Simulation.FindTank(TankId), Errors));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
