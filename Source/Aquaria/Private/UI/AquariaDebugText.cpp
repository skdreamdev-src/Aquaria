#include "UI/AquariaDebugText.h"

#include "AquariaCarbonate.h"
#include "AquariaFiltration.h"
#include "AquariaSimUnits.h"
#include "AquariaSimTuning.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"

namespace AquariaDebugTextImpl
{
	/** Up to one decimal, without a trailing ".0". */
	FString FormatCompact(double Value)
	{
		const double Rounded = FMath::RoundToDouble(Value * 10.0) / 10.0;
		return FMath::IsNearlyEqual(Rounded, FMath::RoundToDouble(Rounded))
			? FString::Printf(TEXT("%.0f"), Rounded)
			: FString::Printf(TEXT("%.1f"), Rounded);
	}

	double Percent(double Fraction)
	{
		return 100.0 * FMath::Clamp(Fraction, 0.0, 1.0);
	}
}

FString AquariaDebugText::FormatGameTime(double SimSeconds)
{
	// A game starts on day 1 at AquariaUnits::StartHourOfDay; days turn at midnight.
	const double Seconds = (FMath::IsFinite(SimSeconds) ? FMath::Max(SimSeconds, 0.0) : 0.0) + AquariaUnits::StartHourOfDay * AquariaUnits::SecondsPerHour;
	const int64 TotalMinutes = static_cast<int64>(FMath::FloorToDouble(Seconds / 60.0));
	const int64 Day = TotalMinutes / (24 * 60) + 1;
	const int32 Hour = static_cast<int32>((TotalMinutes / 60) % 24);
	const int32 Minute = static_cast<int32>(TotalMinutes % 60);
	return FString::Printf(TEXT("Day %lld, %02d:%02d"), Day, Hour, Minute);
}

FString AquariaDebugText::FormatTimeScale(double TimeScale)
{
	using namespace AquariaDebugTextImpl;
	if (!FMath::IsFinite(TimeScale) || TimeScale <= 0.0)
	{
		return TEXT("stopped");
	}
	if (TimeScale >= AquariaUnits::SecondsPerHour)
	{
		return FormatCompact(TimeScale / AquariaUnits::SecondsPerHour) + TEXT(" game h/s");
	}
	if (TimeScale >= 60.0)
	{
		return FormatCompact(TimeScale / 60.0) + TEXT(" game min/s");
	}
	return FormatCompact(TimeScale) + TEXT(" game s/s");
}

FString AquariaDebugText::GetControlsHelp()
{
	return TEXT("Click fish inspect | Right-drag orbit | Middle-drag pan | Wheel zoom | WASD pan | Q/E rotate | F feed | P/Space pause | 1-4 speed | Tab panels | PgUp/PgDn tanks | B build | H hide UI | O settings | C views | V drift | Enter buttons by keyboard | F5 save | F9 load | R reset view | F3 overlay");
}

TArray<FAquariaDebugLine> AquariaDebugText::BuildLines(const FAquariaDebugTextInput& Input)
{
	using namespace AquariaDebugTextImpl;

	TArray<FAquariaDebugLine> Lines;
	auto Add = [&Lines](EAquariaDebugLineKind Kind, FString Text)
	{
		Lines.Add({ MoveTemp(Text), Kind });
	};

	const FString Name = Input.TankName.IsEmpty() ? FString(TEXT("Aquarium")) : Input.TankName;
	const FString Speed = Input.bPaused ? FString(TEXT("PAUSED")) : FString::Printf(TEXT("Speed %s"), *FormatTimeScale(Input.TimeScale));

	if (!Input.Tank)
	{
		Add(EAquariaDebugLineKind::Title, FString::Printf(TEXT("%s | not running | %s"), *Name, *Speed));
	}
	else
	{
		const FAquariaTankState& Tank = *Input.Tank;
		const FAquariaWaterState& Water = Tank.Water;
		Add(EAquariaDebugLineKind::Title, FString::Printf(TEXT("%s | %s | %s"), *Name, *FormatGameTime(Tank.SimTimeSeconds), *Speed));

		Add(EAquariaDebugLineKind::Normal, FString::Printf(TEXT("Water %.1f L | %.1f°C | pH %.2f | KH %.2f dKH | CO2 %.1f mg/L"), Water.VolumeL, Water.TemperatureC, Water.Ph,
			Water.GetKhDkh(), AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Water)));
		Add(EAquariaDebugLineKind::Normal, FString::Printf(TEXT("Total ammonia (as NH3) %.2f mg/L | Nitrite (NO2) %.2f mg/L | Nitrate (NO3) %.1f mg/L"),
			Water.GetAmmoniaMgNPerL() * AquariaUnits::NitrogenToAmmoniaNH3,
			Water.GetNitriteMgNPerL() * AquariaUnits::NitrogenToNitriteNO2,
			Water.GetNitrateMgNPerL() * AquariaUnits::NitrogenToNitrateNO3));

		const double OxygenMgPerL = Water.GetDissolvedOxygenMgPerL();
		const double Saturation = AquariaUnits::OxygenSaturationMgPerL(Water.TemperatureC);
		const double OxygenPercent = Saturation > 0.0 ? 100.0 * OxygenMgPerL / Saturation : 0.0;
		FString OxygenAndClarity = FString::Printf(TEXT("Oxygen %.1f mg/L (%.0f%% of saturation)"), OxygenMgPerL, OxygenPercent);
		if (Input.Tuning)
		{
			OxygenAndClarity += FString::Printf(TEXT(" | Clarity %.0f%% (suspended solids %.1f mg/L, organics %.1f mg/L, tint lets %.0f%% through)"),
				FAquariaTankSimulator::GetClarityPercent(Water, *Input.Tuning), Water.GetSuspendedSolidsMgPerL(), Water.GetDissolvedOrganicsMgPerL(),
				100.0 * FAquariaTankSimulator::GetTintTransmission(Water, *Input.Tuning));
		}
		else
		{
			OxygenAndClarity += FString::Printf(TEXT(" | Suspended solids %.1f mg/L"), Water.GetSuspendedSolidsMgPerL());
		}
		Add(EAquariaDebugLineKind::Normal, MoveTemp(OxygenAndClarity));
		if (Input.Tuning)
		{
			Add(EAquariaDebugLineKind::Normal, FString::Printf(TEXT("Algae: glass %.0f%% coated (film %.0f mg, %+.3f/day) | floating %.2f mg/L (%+.3f/day)"),
				100.0 * FAquariaTankSimulator::GetAlgaeFilmCoverage(Tank, *Input.Tuning), Tank.AlgaeFilmMg, FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Tank, *Input.Tuning),
				Water.GetSuspendedAlgaeMgPerL(), FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(Tank, *Input.Tuning)));
		}

		if (Tank.Filters.IsEmpty())
		{
			Add(EAquariaDebugLineKind::Error, TEXT("No filter installed: waste is not removed or processed."));
		}
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			const double FlowPercent = Filter.NominalFlowLph > 0.0 ? 100.0 * Filter.CurrentFlowLph / Filter.NominalFlowLph : 0.0;
			FString FilterLine = FString::Printf(TEXT("Filter %s: flow %.0f L/h (%.0f%%) | clogging %.0f%% | bacteria %.0f%% mature | %s"),
				*Filter.ModelId.ToString(), Filter.CurrentFlowLph, FlowPercent,
				Percent(FAquariaFiltration::GetMechanicalLoadFraction(Filter)),
				Percent(FAquariaFiltration::GetBiologicalMaturity(Filter)),
				Filter.bPowered ? *FString::Printf(TEXT("%.0f W"), Filter.PowerW) : TEXT("OFF"));
			if (Filter.PumpCondition < 0.995)
			{
				FilterLine += FString::Printf(TEXT(" | pump %.0f%%"), Percent(Filter.PumpCondition));
			}
			for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
			{
				if (Slot.Process == EAquariaFilterProcess::Chemical)
				{
					FilterLine += Slot.IsActiveChemical()
						? FString::Printf(TEXT(" | %s %.0f%% used"), *Slot.MediaId.ToString(), Percent(Slot.GetChemicalSaturation()))
						: FString::Printf(TEXT(" | %s inert"), *Slot.MediaId.ToString());
				}
			}
			Add(Filter.bPowered ? EAquariaDebugLineKind::Normal : EAquariaDebugLineKind::Warning, MoveTemp(FilterLine));
		}

		// Heat (M12): the room now, the heat loss, and each heater's switch, thermostat and setting.
		if (Tank.HeatLossWPerK > 0.0)
		{
			FString HeatLine = FString::Printf(TEXT("Room %.1f°C | heat loss %.1f W/K"), FAquariaTankSimulator::GetRoomTemperatureC(Tank), Tank.HeatLossWPerK);
			bool bAnyOff = false;
			for (const FAquariaHeaterState& Heater : Tank.Heaters)
			{
				HeatLine += FString::Printf(TEXT(" | heater %s %.0f W %s, set %.1f°C, %.2f kWh"), *Heater.ModelId.ToString(), Heater.PowerW,
					!Heater.bPowered ? TEXT("OFF") : Heater.HasFailed() ? TEXT("FAILED") : Heater.bHeating ? TEXT("heating") : TEXT("resting"),
					Heater.SetpointC, Heater.EnergyUsedWh / 1000.0);
				if (Heater.LifeHours > 0.0 && Heater.Condition < 0.995)
				{
					HeatLine += FString::Printf(TEXT(", condition %.0f%%"), Percent(Heater.Condition));
				}
				bAnyOff |= !Heater.bPowered || Heater.HasFailed();
			}
			if (Tank.Heaters.IsEmpty())
			{
				HeatLine += TEXT(" | no heater");
			}
			Add(bAnyOff ? EAquariaDebugLineKind::Warning : EAquariaDebugLineKind::Normal, MoveTemp(HeatLine));
		}

		// Light and air (M13): the light level now, each light's timer and each air pump's mode.
		{
			const double LightLevel = FAquariaTankSimulator::GetLightLevel(Tank);
			FString LightLine = FString::Printf(TEXT("Light %.2f now, %.1f h a day"), LightLevel, FAquariaTankSimulator::GetLightHoursPerDay(Tank));
			bool bAnyOff = Tank.Lights.IsEmpty();
			for (const FAquariaLightState& Light : Tank.Lights)
			{
				LightLine += FString::Printf(TEXT(" | light %s x%.1f %.0f W %s, %05.2f-%05.2f, %.2f kWh"), *Light.ModelId.ToString(), Light.Intensity, Light.PowerW,
					Light.bPowered ? TEXT("on") : TEXT("OFF"), Light.OnHour, Light.OffHour, Light.EnergyUsedWh / 1000.0);
				bAnyOff |= !Light.bPowered;
			}
			if (Tank.Lights.IsEmpty())
			{
				LightLine += TEXT(" | no light");
			}
			for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
			{
				const TCHAR* Mode = Pump.Mode == EAquariaAirPumpMode::Always ? TEXT("always") : Pump.Mode == EAquariaAirPumpMode::LightsOff ? TEXT("lights off") : TEXT("off");
				// The air it pushes now (M16: less when worn, none once its diaphragm has worn through).
				LightLine += FString::Printf(TEXT(" | air %s %.0f L/h %s (%s), %.2f kWh"), *Pump.ModelId.ToString(), Pump.GetEffectiveAirflowLph(), Mode,
					Pump.HasFailed() ? TEXT("FAILED") : Pump.RunsAtLightLevel(LightLevel) ? TEXT("running") : TEXT("resting"), Pump.EnergyUsedWh / 1000.0);
				if (Pump.LifeHours > 0.0 && Pump.Condition < 0.995)
				{
					LightLine += FString::Printf(TEXT(", condition %.0f%%"), Percent(Pump.Condition));
				}
				bAnyOff |= Pump.HasFailed();
			}
			Add(bAnyOff ? EAquariaDebugLineKind::Warning : EAquariaDebugLineKind::Normal, MoveTemp(LightLine));
		}

		double HungerSum = 0.0;
		double LowestHealth = 1.0;
		double HighestStress = 0.0;
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			HungerSum += Fish.Hunger;
			LowestHealth = FMath::Min(LowestHealth, Fish.Health);
			HighestStress = FMath::Max(HighestStress, Fish.Stress);
		}
		FString FishLine = FString::Printf(TEXT("Fish %d"), Tank.Fish.Num());
		if (Input.SwimmingFish != INDEX_NONE && Input.SwimmingFish != Tank.Fish.Num())
		{
			FishLine += FString::Printf(TEXT(" (%d shown)"), Input.SwimmingFish);
		}
		if (!Tank.Fish.IsEmpty())
		{
			FishLine += FString::Printf(TEXT(" | average hunger %.0f%% | lowest health %.0f%% | highest stress %.0f%%"),
				Percent(HungerSum / Tank.Fish.Num()), Percent(LowestHealth), Percent(HighestStress));
		}
		if (!Tank.DeadFish.IsEmpty())
		{
			FishLine += FString::Printf(TEXT(" | %d dead in the tank"), Tank.DeadFish.Num());
		}
		const bool bFishInTrouble = !Tank.DeadFish.IsEmpty() || (Input.Tuning && HighestStress >= Input.Tuning->FishStressHarmThreshold);
		Add(bFishInTrouble ? EAquariaDebugLineKind::Warning : EAquariaDebugLineKind::Normal, MoveTemp(FishLine));

		if (Input.LastFeeding)
		{
			const FAquariaFeedResult& Feeding = *Input.LastFeeding;
			Add(EAquariaDebugLineKind::Normal, FString::Printf(TEXT("Last feeding %.0f mg: %.0f mg eaten, %.0f mg left over as waste"),
				Feeding.FoodMg, Feeding.EatenMg, Feeding.UneatenMg));
		}
	}

	for (const FString& Error : Input.Errors)
	{
		Add(EAquariaDebugLineKind::Error, TEXT("Error: ") + Error);
	}
	for (const FString& Warning : Input.Warnings)
	{
		Add(EAquariaDebugLineKind::Warning, TEXT("Warning: ") + Warning);
	}
	if (Input.bShowControls)
	{
		Add(EAquariaDebugLineKind::Hint, GetControlsHelp());
	}
	return Lines;
}
