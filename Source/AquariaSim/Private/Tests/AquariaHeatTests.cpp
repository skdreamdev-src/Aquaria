#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include <limits>

// Heat (M12): the water loses heat to the room through its glass, floor and surface, gains it from
// heaters and the filter pumps, and the heaters' thermostats hold it near their setpoint.

namespace AquariaHeatTest
{
	using namespace AquariaSimTest;

	/** Heat loss used by these tests, W/K (about that of a 250 L tank). */
	constexpr double Loss = 15.0;

	/** A 250 L tank with no filter (so no pump heat), in a room held at RoomC, with water at WaterC. */
	FAquariaTankState MakeHeatTank(double RoomC, double WaterC, double SwingC = 0.0)
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), 250.0, WaterC, 7.2, KhDkh);
		Tank.Room.MeanTemperatureC = RoomC;
		Tank.Room.DailySwingC = SwingC;
		Tank.HeatLossWPerK = Loss;
		return Tank;
	}

	FAquariaHeaterSpec MakeHeaterSpec(double PowerW = 200.0)
	{
		FAquariaHeaterSpec Spec;
		Spec.ModelId = TEXT("heater.example");
		Spec.PowerW = PowerW;
		Spec.MinSetpointC = 18.0;
		Spec.MaxSetpointC = 32.0;
		Spec.ThermostatBandC = 0.5;
		return Spec;
	}

	/** Runs Seconds of steps of StepLength, returning their report. */
	FAquariaStepReport Run(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Seconds, double StepLength = StepSeconds)
	{
		FAquariaStepReport Total;
		const int32 Steps = FMath::RoundToInt32(Seconds / StepLength);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Total.Accumulate(FAquariaTankSimulator::Step(Tank, Tuning, StepLength));
		}
		return Total;
	}

	/** Heat in less heat lost less heat stored over a run, Wh (0 when the books balance). */
	double HeatMismatchWh(const FAquariaStepReport& Report, double CapacityJPerK, double StartC, double EndC)
	{
		const double StoredWh = CapacityJPerK * (EndC - StartC) / AquariaUnits::SecondsPerHour;
		return Report.HeaterEnergyWh + Report.PumpHeatWh - Report.HeatLostWh - StoredWh;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeatCoolingTest, "Aquaria.Sim.Heat.WaterFollowsTheRoom", AquariaSimTest::Flags)

bool FAquariaHeatCoolingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHeatTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm(WithoutAlgae());

	{
		// Cooling from 25 to a 20 degC room follows 20 + 5 e^(-t/tau), tau = capacity / loss.
		FAquariaTankState Tank = MakeHeatTank(20.0, 25.0);
		const double Capacity = FAquariaTankSimulator::GetHeatCapacityJPerK(Tank, Tuning);
		const double TauHours = FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning);
		TestNearlyEqual(TEXT("Time constant = 250 L x 4186 J/(L K) / 15 W/K"), TauHours, 250.0 * 4186.0 / 15.0 / 3600.0, 1e-9);
		const FAquariaStepReport Report = Run(Tank, Tuning, 6.0 * Hour);
		const double Expected = 20.0 + 5.0 * FMath::Exp(-6.0 / TauHours);
		TestNearlyEqual(FString::Printf(TEXT("After 6 h the water is at the exact solution (%.6f degC)"), Expected), Tank.Water.TemperatureC, Expected, 1e-9);
		TestNearlyEqual(TEXT("The heat lost is what the water gave up"), HeatMismatchWh(Report, Capacity, 25.0, Tank.Water.TemperatureC), 0.0, 1e-9);
		TestTrue(TEXT("...and it is positive (the water was warmer)"), Report.HeatLostWh > 0.0);
		TestEqual(TEXT("No heater, no heater energy"), Report.HeaterEnergyWh, 0.0);

		// Steps of 10 s land on the same temperature: the step is exact for a steady room.
		FAquariaTankState Fine = MakeHeatTank(20.0, 25.0);
		Run(Fine, Tuning, 6.0 * Hour, 10.0);
		TestNearlyEqual(TEXT("10 s steps give the same temperature as 60 s steps"), Fine.Water.TemperatureC, Tank.Water.TemperatureC, 1e-9);

		// After one time constant, 63% of the gap is closed.
		FAquariaTankState OneTau = MakeHeatTank(20.0, 25.0);
		Run(OneTau, Tuning, FMath::RoundToDouble(TauHours * Hour / StepSeconds) * StepSeconds);
		TestNearlyEqual(TEXT("One time constant closes 63% of the gap"), (25.0 - OneTau.Water.TemperatureC) / 5.0, 1.0 - FMath::Exp(-1.0), 2e-3);
	}
	{
		// A room warmer than the water warms it: the heat "lost" is negative.
		FAquariaTankState Tank = MakeHeatTank(28.0, 24.0);
		const FAquariaStepReport Report = Run(Tank, Tuning, 3.0 * Hour);
		TestTrue(TEXT("A warmer room warms the water"), Tank.Water.TemperatureC > 24.0 && Tank.Water.TemperatureC < 28.0);
		TestTrue(TEXT("...and the heat lost is negative"), Report.HeatLostWh < 0.0);
	}
	{
		// A running filter's pump warms the water above the room by its heat / loss.
		FAquariaTankState Tank = MakeHeatTank(20.0, 20.0);
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
		const double PumpW = FAquariaTankSimulator::GetPumpHeatW(Tank, Tuning);
		TestNearlyEqual(TEXT("The pump gives half its 10 W to the water"), PumpW, 5.0, 1e-12);
		const double TauHours = FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning);
		const FAquariaStepReport Report = Run(Tank, Tuning, FMath::CeilToDouble(12.0 * TauHours) * Hour);
		TestNearlyEqual(TEXT("The water settles a third of a degree above the room (5 W / 15 W/K)"), Tank.Water.TemperatureC, 20.0 + 5.0 / Loss, 1e-4);
		TestNearlyEqual(TEXT("The settling temperature says the same"), FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, 20.0, 0.0), 20.0 + 5.0 / Loss, 1e-12);
		TestNearlyEqual(TEXT("Pump heat and the heat lost balance the books"),
			HeatMismatchWh(Report, FAquariaTankSimulator::GetHeatCapacityJPerK(Tank, Tuning), 20.0, Tank.Water.TemperatureC), 0.0, 1e-6);
		Tank.Filters[0].bPowered = false;
		TestEqual(TEXT("A switched-off pump gives no heat"), FAquariaTankSimulator::GetPumpHeatW(Tank, Tuning), 0.0);
	}
	{
		// A room that swings 4 degC a day moves the water much less: the tank's heat capacity
		// smooths it, to swing / sqrt(1 + (omega tau)^2) (the first-order filter's gain).
		FAquariaTankState Tank = MakeHeatTank(21.0, 21.0, 2.0);
		const double TauHours = FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning);
		Run(Tank, Tuning, 10.0 * Day);
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (int32 Step = 0; Step < FMath::RoundToInt32(Day / StepSeconds); ++Step)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
			Low = FMath::Min(Low, Tank.Water.TemperatureC);
			High = FMath::Max(High, Tank.Water.TemperatureC);
		}
		const double Omega = UE_DOUBLE_TWO_PI / 24.0;
		const double ExpectedSwing = 2.0 / FMath::Sqrt(1.0 + FMath::Square(Omega * TauHours));
		AddInfo(FString::Printf(TEXT("Room 21 +- 2 degC, tau %.1f h: the water swings +- %.3f degC (expected %.3f)"), TauHours, 0.5 * (High - Low), ExpectedSwing));
		TestNearlyEqual(TEXT("The water's daily swing is the room's, smoothed by the heat capacity"), 0.5 * (High - Low), ExpectedSwing, 0.01 * ExpectedSwing);
		TestNearlyEqual(TEXT("...around the room's mean"), 0.5 * (High + Low), 21.0, 0.01);
	}
	{
		// A tank without a heat loss keeps its temperature: heaters, pumps and the room do nothing.
		FAquariaTankState Tank = MakeHeatTank(10.0, 25.0);
		Tank.HeatLossWPerK = 0.0;
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
		FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(), FGuid::NewGuid(), 30.0);
		const FAquariaStepReport Report = Run(Tank, Tuning, Day);
		TestEqual(TEXT("A tank without heat loss keeps its temperature"), Tank.Water.TemperatureC, 25.0);
		TestTrue(TEXT("...its heater rests and uses nothing"), !Tank.Heaters[0].bHeating && Report.HeaterEnergyWh == 0.0 && Tank.Heaters[0].EnergyUsedWh == 0.0);
		TestEqual(TEXT("...and the time constant reads 0"), FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning), 0.0);
	}
	{
		// Rooms a setup may name but no sensible tank stands in: the water stays within what a save
		// may hold, so the game can still save and load it.
		FAquariaTankState Cold = MakeHeatTank(-5.0, 25.0, 2.0);
		double ColdestC = Cold.Water.TemperatureC;
		for (int32 Step = 0; Step < 3 * 24 * 60; ++Step)
		{
			FAquariaTankSimulator::Step(Cold, Tuning, StepSeconds);
			ColdestC = FMath::Min(ColdestC, Cold.Water.TemperatureC);
		}
		TArray<FString> ColdErrors;
		const bool bColdValid = AquariaStateValidation::ValidateTank(Cold, ColdErrors);
		TestTrue(FString::Printf(TEXT("A room around -5 degC holds the water at 0 degC, not below (%.3f)"), ColdestC), ColdestC == 0.0);
		TestTrue(FString::Printf(TEXT("...and the tank stays valid to save (%s)"), *FString::Join(ColdErrors, TEXT("; "))), bColdValid);

		FAquariaTankState Hot = MakeHeatTank(48.0, 40.0);
		FAquariaHeaterSpec Spec = MakeHeaterSpec(300.0);
		Spec.MaxSetpointC = AquariaStateValidation::MaxTemperatureC;
		Spec.ThermostatBandC = FAquariaHeaterSpec::MaxThermostatBandC;
		FAquariaTankSimulator::InstallHeater(Hot, Spec, FGuid(), AquariaStateValidation::MaxTemperatureC);
		Run(Hot, Tuning, 24.0 * Hour);
		TArray<FString> HotErrors;
		const bool bHotValid = AquariaStateValidation::ValidateTank(Hot, HotErrors);
		TestTrue(FString::Printf(TEXT("A heater set to 50 degC in a 48 degC room holds the water at 50 degC, not above (%.3f)"), Hot.Water.TemperatureC), Hot.Water.TemperatureC == AquariaStateValidation::MaxTemperatureC);
		TestTrue(FString::Printf(TEXT("...and the tank stays valid to save (%s)"), *FString::Join(HotErrors, TEXT("; "))), bHotValid);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeatThermostatTest, "Aquaria.Sim.Heat.ThermostatHoldsTheSetpoint", AquariaSimTest::Flags)

bool FAquariaHeatThermostatTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHeatTest;
	const FAquariaSimTuning Tuning = WithoutFishHarm(WithoutAlgae());

	{
		// A 200 W heater set to 25 degC in a 20 degC room holds the water in its band and runs as
		// much as the loss needs: 15 W/K x 5 degC = 75 W, 37.5% of its 200 W.
		FAquariaTankState Tank = MakeHeatTank(20.0, 25.0);
		const FGuid HeaterId = FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(200.0), FGuid::NewGuid(), 25.0).HeaterId;
		const double Capacity = FAquariaTankSimulator::GetHeatCapacityJPerK(Tank, Tuning);
		// One step of full power can carry the water past the band by at most this much.
		const double Overshoot = 200.0 * StepSeconds / Capacity;
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		FAquariaStepReport Report;
		for (int32 Step = 0; Step < FMath::RoundToInt32(3.0 * Day / StepSeconds); ++Step)
		{
			Report.Accumulate(FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds));
			Low = FMath::Min(Low, Tank.Water.TemperatureC);
			High = FMath::Max(High, Tank.Water.TemperatureC);
		}
		AddInfo(FString::Printf(TEXT("200 W heater at 25 degC, room 20: water %.3f..%.3f degC, heating %.1f%% of the time, %.0f Wh in 3 days"),
			Low, High, 100.0 * Report.HeaterOnSeconds / (3.0 * Day), Report.HeaterEnergyWh));
		TestTrue(TEXT("The water stays within the switching band (24.75..25.25 degC, plus one step)"), Low >= 24.75 - Overshoot && High <= 25.25 + Overshoot);
		TestNearlyEqual(TEXT("It heats 37.5% of the time"), Report.HeaterOnSeconds / (3.0 * Day), 75.0 / 200.0, 0.01);
		TestNearlyEqual(TEXT("It uses the energy the loss needs (75 W for 72 h, give or take a band's worth)"), Report.HeaterEnergyWh, 75.0 * 72.0, 0.5 * Capacity / 3600.0 + 1.0);
		TestNearlyEqual(TEXT("Its meter agrees with the reports"), Tank.FindHeater(HeaterId)->EnergyUsedWh, Report.HeaterEnergyWh, 1e-6);
		TestNearlyEqual(TEXT("Heat in, heat lost and heat stored balance"), HeatMismatchWh(Report, Capacity, 25.0, Tank.Water.TemperatureC), 0.0, 1e-6);
		TestNearlyEqual(TEXT("The heat it needs here is 75 W"), FAquariaTankSimulator::GetHeatNeededW(Tank, Tuning, 25.0, 20.0), 75.0, 1e-9);

		// Switched off, the water cools toward the room.
		FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, false);
		const FAquariaStepReport Off = Run(Tank, Tuning, Day);
		TestTrue(FString::Printf(TEXT("Switched off, it cools within a day (%.2f degC)"), Tank.Water.TemperatureC), Tank.Water.TemperatureC < 22.0 && Tank.Water.TemperatureC > 20.0);
		TestTrue(TEXT("...and uses nothing"), Off.HeaterEnergyWh == 0.0 && !Tank.FindHeater(HeaterId)->bHeating);

		// Switched on again, it warms the water back at about (200 - loss) W.
		FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, true);
		int32 StepsToWarm = 0;
		while (Tank.Water.TemperatureC < 24.75 && StepsToWarm < 10000)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
			++StepsToWarm;
		}
		AddInfo(FString::Printf(TEXT("Switched on again, it is back at 24.75 degC in %.1f h"), StepsToWarm * StepSeconds / Hour));
		TestTrue(TEXT("Switched on again, it warms the water back within a day"), StepsToWarm * StepSeconds < Day);

		// A lower setpoint: the band follows.
		FAquariaTankSimulator::SetHeaterSetpoint(Tank, HeaterId, 23.0);
		Run(Tank, Tuning, 2.0 * Day);
		Low = TNumericLimits<double>::Max();
		High = TNumericLimits<double>::Lowest();
		for (int32 Step = 0; Step < FMath::RoundToInt32(Day / StepSeconds); ++Step)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
			Low = FMath::Min(Low, Tank.Water.TemperatureC);
			High = FMath::Max(High, Tank.Water.TemperatureC);
		}
		TestTrue(FString::Printf(TEXT("Set to 23 degC, it holds 22.75..23.25 (%.3f..%.3f)"), Low, High), Low >= 22.75 - Overshoot && High <= 23.25 + Overshoot);
	}
	{
		// A 50 W heater cannot hold 25 degC in a 20 degC room: from cold water it runs without pause,
		// and the water settles at 20 + 50 / 15 degC.
		FAquariaTankState Tank = MakeHeatTank(20.0, 20.0);
		FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(50.0), FGuid::NewGuid(), 25.0);
		const double TauHours = FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning);
		const FAquariaStepReport Report = Run(Tank, Tuning, FMath::CeilToDouble(12.0 * TauHours) * Hour);
		TestNearlyEqual(TEXT("A weak heater runs all the time"), Report.HeaterOnSeconds / (FMath::CeilToDouble(12.0 * TauHours) * Hour), 1.0, 1e-9);
		TestNearlyEqual(TEXT("...and the water settles where its power can hold it"), Tank.Water.TemperatureC, 20.0 + 50.0 / Loss, 1e-4);
		TestNearlyEqual(TEXT("The settling temperature says the same"), FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, 20.0, 50.0), 20.0 + 50.0 / Loss, 1e-12);
	}
	{
		// A room warmer than the setpoint: the heater never heats, and the water follows the room.
		FAquariaTankState Tank = MakeHeatTank(28.0, 25.0);
		FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(), FGuid::NewGuid(), 25.0);
		const FAquariaStepReport Report = Run(Tank, Tuning, 3.0 * Day);
		TestTrue(FString::Printf(TEXT("A heater cannot cool: in a 28 degC room the water warms past its setpoint (%.2f degC)"), Tank.Water.TemperatureC), Tank.Water.TemperatureC > 27.5);
		TestEqual(TEXT("...and the heater never heats"), Report.HeaterEnergyWh, 0.0);
		TestEqual(TEXT("No heat is needed there"), FAquariaTankSimulator::GetHeatNeededW(Tank, Tuning, 25.0, 28.0), 0.0);
	}
	{
		// Two heaters share the work; each meters its own energy.
		FAquariaTankState Tank = MakeHeatTank(15.0, 25.0);
		FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), FGuid::NewGuid(), 25.0);
		FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(100.0), FGuid::NewGuid(), 25.0);
		const FAquariaStepReport Report = Run(Tank, Tuning, 2.0 * Day);
		TestNearlyEqual(TEXT("Two heaters' meters add up to the reports"), Tank.Heaters[0].EnergyUsedWh + Tank.Heaters[1].EnergyUsedWh, Report.HeaterEnergyWh, 1e-6);
		TestTrue(FString::Printf(TEXT("Together they hold 25 degC in a 15 degC room (%.2f)"), Tank.Water.TemperatureC), FMath::Abs(Tank.Water.TemperatureC - 25.0) < 0.5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeaterActionsTest, "Aquaria.Sim.Heat.HeaterActions", AquariaSimTest::Flags)

bool FAquariaHeaterActionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHeatTest;
	AddExpectedMessagePlain(TEXT("ReplaceHeater: Heater: PowerW must be within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const FAquariaSimTuning Tuning;
	const double NaN = std::numeric_limits<double>::quiet_NaN();

	// The heat loss of a tank's size: wetted walls, surface and floor at their coefficients.
	TestNearlyEqual(TEXT("A 120 x 45 cm tank with 47 cm of water loses 14.7 W/K"), FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, Tuning),
		2.0 * (1.2 + 0.45) * 0.47 * 6.0 + 1.2 * 0.45 * (8.0 + 2.0), 1e-9);
	TestEqual(TEXT("No size, no heat loss"), FAquariaTankSimulator::GetHeatLossWPerK(0.0, 45.0, 47.0, Tuning), 0.0);
	TestEqual(TEXT("Not a number, no heat loss"), FAquariaTankSimulator::GetHeatLossWPerK(NaN, 45.0, 47.0, Tuning), 0.0);

	// The room's day.
	FAquariaRoomClimate Room;
	Room.MeanTemperatureC = 21.0;
	Room.DailySwingC = 2.0;
	Room.WarmestHour = 16.0;
	TestNearlyEqual(TEXT("The room is warmest at its warmest hour"), Room.GetTemperatureC(16.0), 23.0, 1e-12);
	TestNearlyEqual(TEXT("...and coldest twelve hours later"), Room.GetTemperatureC(4.0), 19.0, 1e-12);
	TestEqual(TEXT("The coldest hour is 4"), Room.GetColdestHour(), 4.0);
	TestNearlyEqual(TEXT("At 10:00 it is at its mean"), Room.GetTemperatureC(10.0), 21.0, 1e-9);
	TArray<FString> Errors;
	TestTrue(TEXT("The room is valid"), Room.Validate(TEXT("Room"), Errors));
	FAquariaRoomClimate BadRoom = Room;
	BadRoom.DailySwingC = -1.0;
	TestFalse(TEXT("A negative swing is refused"), BadRoom.Validate(TEXT("Room"), Errors));
	BadRoom = Room;
	BadRoom.WarmestHour = NaN;
	TestFalse(TEXT("A warmest hour that is not a number is refused"), BadRoom.Validate(TEXT("Room"), Errors));
	BadRoom = Room;
	BadRoom.MeanTemperatureC = 45.0;
	BadRoom.DailySwingC = 10.0;
	TestFalse(TEXT("A room that would reach 55 degC is refused"), BadRoom.Validate(TEXT("Room"), Errors));

	// Usable heater models.
	Errors.Reset();
	TestTrue(TEXT("The test heater is usable"), FAquariaTankSimulator::IsUsableHeater(MakeHeaterSpec(), TEXT("Heater"), Errors));
	FAquariaHeaterSpec Bad = MakeHeaterSpec();
	Bad.ModelId = NAME_None;
	TestFalse(TEXT("A heater without a model id is refused"), FAquariaTankSimulator::IsUsableHeater(Bad, TEXT("Heater"), Errors));
	Bad = MakeHeaterSpec();
	Bad.MinSetpointC = 30.0;
	Bad.MaxSetpointC = 20.0;
	TestFalse(TEXT("A dial whose low end is above its high end is refused"), FAquariaTankSimulator::IsUsableHeater(Bad, TEXT("Heater"), Errors));
	Bad = MakeHeaterSpec();
	Bad.ThermostatBandC = 9.0;
	TestFalse(TEXT("A switching band of 9 degC is refused"), FAquariaTankSimulator::IsUsableHeater(Bad, TEXT("Heater"), Errors));

	// Installing and setting.
	FAquariaTankState Tank = MakeHeatTank(20.0, 25.0);
	FAquariaHeaterState& Installed = FAquariaTankSimulator::InstallHeater(Tank, MakeHeaterSpec(), FGuid(), 40.0);
	const FGuid HeaterId = Installed.HeaterId;
	TestTrue(TEXT("A heater installed without an id gets one"), HeaterId.IsValid());
	TestEqual(TEXT("...and a setpoint above its dial is kept on it"), Installed.SetpointC, 32.0);
	TestTrue(TEXT("The setpoint is set"), FAquariaTankSimulator::SetHeaterSetpoint(Tank, HeaterId, 26.5) && Tank.FindHeater(HeaterId)->SetpointC == 26.5);
	TestTrue(TEXT("A setpoint below the dial is kept on it"), FAquariaTankSimulator::SetHeaterSetpoint(Tank, HeaterId, 5.0) && Tank.FindHeater(HeaterId)->SetpointC == 18.0);
	TestFalse(TEXT("A setpoint that is not a number is refused"), FAquariaTankSimulator::SetHeaterSetpoint(Tank, HeaterId, NaN));
	TestFalse(TEXT("An unknown heater is refused"), FAquariaTankSimulator::SetHeaterSetpoint(Tank, FGuid::NewGuid(), 25.0));
	TestFalse(TEXT("...when switching too"), FAquariaTankSimulator::SetHeaterPowered(Tank, FGuid::NewGuid(), false));

	// The thermostat's band.
	FAquariaHeaterState Thermostat = *Tank.FindHeater(HeaterId);
	Thermostat.SetpointC = 25.0;
	Thermostat.bHeating = false;
	TestTrue(TEXT("Below the band it heats"), FAquariaTankSimulator::IsHeaterCalling(Thermostat, 24.7));
	TestFalse(TEXT("In the band, resting, it keeps resting"), FAquariaTankSimulator::IsHeaterCalling(Thermostat, 24.9));
	Thermostat.bHeating = true;
	TestTrue(TEXT("In the band, heating, it keeps heating"), FAquariaTankSimulator::IsHeaterCalling(Thermostat, 25.2));
	TestFalse(TEXT("Above the band it rests"), FAquariaTankSimulator::IsHeaterCalling(Thermostat, 25.3));
	Thermostat.bPowered = false;
	TestFalse(TEXT("Switched off, it never heats"), FAquariaTankSimulator::IsHeaterCalling(Thermostat, 10.0));

	// Replacing a heater with another model.
	FAquariaTankSimulator::SetHeaterSetpoint(Tank, HeaterId, 26.0);
	FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, false);
	Tank.FindHeater(HeaterId)->EnergyUsedWh = 1234.0;
	FAquariaHeaterSpec Small = MakeHeaterSpec(50.0);
	Small.ModelId = TEXT("heater.example.small");
	Small.MaxSetpointC = 24.0;
	TestTrue(TEXT("A heater is replaced by another model"), FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Small));
	const FAquariaHeaterState& Replaced = *Tank.FindHeater(HeaterId);
	TestTrue(TEXT("...keeping its id, taking the new model's power"), Replaced.ModelId == Small.ModelId && Replaced.PowerW == 50.0);
	TestEqual(TEXT("...its setpoint kept on the new dial"), Replaced.SetpointC, 24.0);
	TestFalse(TEXT("...switched off as the old one was"), Replaced.bPowered);
	TestEqual(TEXT("...with a new energy meter"), Replaced.EnergyUsedWh, 0.0);
	FAquariaHeaterSpec Broken = MakeHeaterSpec(NaN);
	TestFalse(TEXT("An unusable model is refused"), FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Broken));
	TestEqual(TEXT("...changing nothing"), Tank.FindHeater(HeaterId)->ModelId, Small.ModelId);
	TestFalse(TEXT("An unknown heater is not replaced"), FAquariaTankSimulator::ReplaceHeater(Tank, FGuid::NewGuid(), Small));

	// A temperature that is not a number is corrected, toward the room.
	Tank.Water.TemperatureC = NaN;
	AddExpectedMessagePlain(TEXT("corrected 1 invalid simulation value"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
	TestTrue(TEXT("A broken temperature is corrected to a number"), FMath::IsFinite(Tank.Water.TemperatureC) && FMath::Abs(Tank.Water.TemperatureC - 20.0) < 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeatHostTest, "Aquaria.Sim.Host.HeatersAndClimate", AquariaSimTest::Flags)

bool FAquariaHeatHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHeatTest;
	// Expected messages match without regard to case: one pattern per function.
	AddExpectedMessagePlain(TEXT("SetClimate: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);
	// The heater given its tank's filter id logs twice: the tank's equipment shares one id space
	// ("used more than once"), and the id is in use in the simulation.
	AddExpectedMessagePlain(TEXT("SetHeaters: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 5);
	AddExpectedMessagePlain(TEXT("SetTankHeaterSetpoint: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("SetTankHeaterPowered: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("ReplaceTankHeater: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = MakeTankWithFilter();
	const FGuid TankId = Initial.TankId;
	const FGuid FishLikeId = FGuid::NewGuid();
	Initial.bHeatersFromSetup = true;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));

	FAquariaRoomClimate Room;
	Room.MeanTemperatureC = 21.0;
	Room.DailySwingC = 2.0;
	TestFalse(TEXT("An unknown tank's climate is refused"), Simulation.SetClimate(FGuid::NewGuid(), Room, 15.0));
	FAquariaRoomClimate BadRoom = Room;
	BadRoom.DailySwingC = 40.0;
	TestFalse(TEXT("An impossible room is refused"), Simulation.SetClimate(TankId, BadRoom, 15.0));
	TestFalse(TEXT("A negative heat loss is refused"), Simulation.SetClimate(TankId, Room, -1.0));
	TestTrue(TEXT("The climate is set"), Simulation.SetClimate(TankId, Room, 15.0));
	TestTrue(TEXT("...the tank has it"), Simulation.FindTank(TankId)->Room == Room && Simulation.FindTank(TankId)->HeatLossWPerK == 15.0);
	TestFalse(TEXT("Setting it again changes nothing"), Simulation.SetClimate(TankId, Room, 15.0));

	FAquariaTankState Scratch = MakeHeatTank(20.0, 25.0);
	FAquariaHeaterState Heater = FAquariaTankSimulator::InstallHeater(Scratch, MakeHeaterSpec(), FGuid::NewGuid(), 25.0);
	TestFalse(TEXT("An unknown tank's heaters are refused"), Simulation.SetHeaters(FGuid::NewGuid(), { Heater }));
	FAquariaHeaterState OffDial = Heater;
	OffDial.SetpointC = 40.0;
	TestFalse(TEXT("A heater set off its dial is refused"), Simulation.SetHeaters(TankId, { OffDial }));
	FAquariaHeaterState Clashing = Heater;
	Clashing.HeaterId = Simulation.FindTank(TankId)->Filters[0].FilterId;
	TestFalse(TEXT("A heater whose id is in use is refused"), Simulation.SetHeaters(TankId, { Clashing }));
	TestTrue(TEXT("The setup's heater is given"), Simulation.SetHeaters(TankId, { Heater }));
	TestTrue(TEXT("...and the tank no longer waits for it"), !Simulation.FindTank(TankId)->bHeatersFromSetup && Simulation.FindTank(TankId)->Heaters.Num() == 1);
	TestFalse(TEXT("A tank that has its heaters takes no more from its setup"), Simulation.SetHeaters(TankId, { Heater }));

	TestTrue(TEXT("The setpoint is set through the host"), Simulation.SetTankHeaterSetpoint(TankId, Heater.HeaterId, 24.0) && Simulation.FindTank(TankId)->Heaters[0].SetpointC == 24.0);
	TestTrue(TEXT("The heater is switched off through the host"), Simulation.SetTankHeaterPowered(TankId, Heater.HeaterId, false) && !Simulation.FindTank(TankId)->Heaters[0].bPowered);
	FAquariaHeaterSpec Bigger = MakeHeaterSpec(300.0);
	Bigger.ModelId = TEXT("heater.example.big");
	TestTrue(TEXT("The heater is replaced through the host"), Simulation.ReplaceTankHeater(TankId, Heater.HeaterId, Bigger) && Simulation.FindTank(TankId)->Heaters[0].PowerW == 300.0);
	TestFalse(TEXT("Unknown tanks are refused: setpoint"), Simulation.SetTankHeaterSetpoint(FishLikeId, Heater.HeaterId, 24.0));
	TestFalse(TEXT("...switch"), Simulation.SetTankHeaterPowered(FishLikeId, Heater.HeaterId, true));
	TestFalse(TEXT("...replace"), Simulation.ReplaceTankHeater(FishLikeId, Heater.HeaterId, Bigger));

	TArray<FString> Errors;
	TestTrue(TEXT("The tank's state stays valid"), AquariaStateValidation::ValidateTank(*Simulation.FindTank(TankId), Errors));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
