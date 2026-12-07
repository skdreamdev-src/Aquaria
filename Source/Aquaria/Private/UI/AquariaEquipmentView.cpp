#include "UI/AquariaEquipmentView.h"

#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "UI/AquariaUnlockView.h"

#define LOCTEXT_NAMESPACE "AquariaEquipmentView"

namespace AquariaEquipmentViewImpl
{
	/**
	 * Puts each swap's price (M18) on it: the model's PriceCoins, in its label and its tip; and its
	 * lock (M20): a model the player has not unlocked says what unlocks it.
	 */
	void PriceSwaps(TArray<FAquariaEquipmentSwapView>& Swaps, TFunctionRef<const UAquariaEquipmentDefinition*(FName)> FindModel, const FAquariaEquipmentViewInput& Input)
	{
		for (FAquariaEquipmentSwapView& Swap : Swaps)
		{
			const UAquariaEquipmentDefinition* Model = FindModel(Swap.ModelId);
			Swap.Price = AquariaPriceView::Make(Model ? Model->PriceCoins : 0.0, Input.Economy);
			Swap.Label = AquariaPriceView::WithPrice(Swap.Label, Swap.Price);
			Swap.Consequence = AquariaPriceView::TipWithPrice(Swap.Consequence, Swap.Price, Input.Economy);
			const FAquariaUnlockView Lock = Model ? AquariaUnlockView::Make(Model->Unlock, Input.Progression, Input.Objectives) : FAquariaUnlockView();
			if (!Lock.bUnlocked)
			{
				Swap.bLocked = true;
				Swap.Label = AquariaUnlockView::LockedLabel(Swap.Label);
				Swap.Consequence = FText::Format(LOCTEXT("LockedSwap", "{0}\n{1}"), Lock.Reason, Swap.Consequence);
			}
		}
	}

	using namespace AquariaUIFormat;

	/** Samples of the room over one day for GetHeatNeed (every 15 game minutes). */
	constexpr int32 DaySamples = 96;

	/** A temperature as the panels show it: "25 °C", "24.8 °C". */
	FText Degrees(double TemperatureC)
	{
		return FText::Format(LOCTEXT("Degrees", "{0} °C"), Compact(TemperatureC, 1));
	}

	/** An hour of the day as a clock time: 4.0 -> "04:00". */
	FText ClockTime(double HourOfDay)
	{
		const double Hour = FMath::IsFinite(HourOfDay) ? FMath::Fmod(FMath::Fmod(HourOfDay, 24.0) + 24.0, 24.0) : 0.0;
		const int32 Minutes = FMath::RoundToInt32(Hour * 60.0) % (24 * 60);
		return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60));
	}

	const UAquariaHeaterDefinition* FindModel(const TArray<const UAquariaHeaterDefinition*>& Models, const UAquariaEquipmentCatalog* Catalog, FName ModelId)
	{
		for (const UAquariaHeaterDefinition* Model : Models)
		{
			if (Model && Model->GetEquipmentId() == ModelId)
			{
				return Model;
			}
		}
		return Catalog ? Catalog->FindHeater(ModelId) : nullptr;
	}

	FText HeaterName(const UAquariaHeaterDefinition* Model, FName ModelId)
	{
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : NameFromId(ModelId);
	}

	/** The definition of an installed model: the input's, else the catalog's (as FindModel for heaters). */
	template <typename DefinitionType>
	const DefinitionType* FindDefinition(const TArray<const DefinitionType*>& Models, FName ModelId, TFunctionRef<const DefinitionType*(FName)> FromCatalog)
	{
		for (const DefinitionType* Model : Models)
		{
			if (Model && Model->GetEquipmentId() == ModelId)
			{
				return Model;
			}
		}
		return FromCatalog(ModelId);
	}

	FText EquipmentName(const UAquariaEquipmentDefinition* Model, FName ModelId)
	{
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : NameFromId(ModelId);
	}

	/** An amount of food as the panels show it: "300 mg", "8.4 g". */
	FText FoodText(double Mg)
	{
		const double Value = FMath::IsFinite(Mg) ? FMath::Max(Mg, 0.0) : 0.0;
		// Below what rounds to 1000 mg: 999.6 mg reads "1 g", not "1,000 mg".
		return Value < 999.5
			? FText::Format(LOCTEXT("FoodMg", "{0} mg"), Number(Value, 0))
			: FText::Format(LOCTEXT("FoodG", "{0} g"), Compact(Value / 1000.0, 1));
	}

	/** Clock times joined for a sentence: "11:00", "11:00 and 18:00", "08:00, 12:00 and 18:00". */
	FText TimesText(const TArray<double>& Hours)
	{
		TArray<FText> Times;
		for (const double Hour : Hours)
		{
			Times.Add(ClockTime(Hour));
		}
		if (Times.Num() <= 1)
		{
			return Times.IsEmpty() ? FText::GetEmpty() : Times[0];
		}
		const FText Last = Times.Pop();
		return FText::Format(LOCTEXT("TimesAnd", "{0} and {1}"), FText::Join(LOCTEXT("TimesComma", ", "), Times), Last);
	}

	/** What a light of this brightness suits. */
	FText BrightnessText(double Intensity)
	{
		const FText Value = Compact(Intensity, 1);
		return Intensity < 0.8 ? FText::Format(LOCTEXT("BrightnessLow", "Brightness {0}: enough for undemanding plants."), Value)
			: Intensity <= 1.3 ? FText::Format(LOCTEXT("BrightnessMid", "Brightness {0}: most plants grow well under it."), Value)
			: FText::Format(LOCTEXT("BrightnessHigh", "Brightness {0}: demanding plants thrive, and so do algae."), Value);
	}

	/** "Lit until 20:00." and the like, for one light at the tank's hour. */
	FText LightStatus(const FAquariaLightState& Light, double HourOfDay)
	{
		const double Hours = Light.GetTimerHoursPerDay();
		if (!Light.bPowered)
		{
			return LOCTEXT("LightStatusOff", "Switched off: it gives no light, so plants cannot grow.");
		}
		if (!(Hours > 0.0))
		{
			return LOCTEXT("LightStatusNever", "Never lit: its timer switches it on and off at the same hour.");
		}
		if (Hours >= 24.0)
		{
			return LOCTEXT("LightStatusAlways", "Lit day and night: its timer never switches it off.");
		}
		return Light.IsLitAt(HourOfDay)
			? FText::Format(LOCTEXT("LightStatusLit", "Lit until {0}."), ClockTime(Light.OffHour))
			: FText::Format(LOCTEXT("LightStatusDark", "Dark until {0} (its timer)."), ClockTime(Light.OnHour));
	}

	FText HoursText(double Hours)
	{
		return FText::Format(LOCTEXT("HoursADay", "{0} {0}|plural(one=hour,other=hours) a day"), Compact(Hours, 1));
	}

	FText SpeciesName(const UAquariaSpeciesDefinition& Species)
	{
		return Species.CommonName.IsEmpty() ? NameFromId(Species.SpeciesId) : Species.CommonName;
	}

	/** Whether a heater can heat: switched on and not failed (M16). */
	bool IsHeaterWorking(const FAquariaHeaterState& Heater)
	{
		return Heater.bPowered && !Heater.HasFailed();
	}

	/** Power of the heaters that can heat (switched on, not failed), W. */
	double PoweredHeaterW(const FAquariaTankState& Tank)
	{
		double Watts = 0.0;
		for (const FAquariaHeaterState& Heater : Tank.Heaters)
		{
			Watts += IsHeaterWorking(Heater) ? FMath::Max(Heater.PowerW, 0.0) : 0.0;
		}
		return Watts;
	}

	/** The setpoint the tank is held at: the first heater that can heat, else the first switched on, else the first. */
	const FAquariaHeaterState* LeadHeater(const FAquariaTankState& Tank)
	{
		const FAquariaHeaterState* Working = Tank.Heaters.FindByPredicate([](const FAquariaHeaterState& Heater) { return IsHeaterWorking(Heater); });
		const FAquariaHeaterState* On = Tank.Heaters.FindByPredicate([](const FAquariaHeaterState& Heater) { return Heater.bPowered; });
		return Working ? Working : On ? On : (Tank.Heaters.IsEmpty() ? nullptr : &Tank.Heaters[0]);
	}

	/** The range every species tolerates (Min > Max when there is none); -big..+big without species. */
	void SharedRange(const TArray<const UAquariaSpeciesDefinition*>& Species, double& OutMin, double& OutMax)
	{
		OutMin = -UE_DOUBLE_BIG_NUMBER;
		OutMax = UE_DOUBLE_BIG_NUMBER;
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			OutMin = FMath::Max(OutMin, Definition->Sim.TemperatureC.Min);
			OutMax = FMath::Min(OutMax, Definition->Sim.TemperatureC.Max);
		}
	}

	/**
	 * What a heater of Model would do in this tank and room held at SetpointC: enough when the room
	 * is coldest, too weak then, or too weak at all; and the tank volumes it suits.
	 */
	FText HeaterStrength(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const UAquariaHeaterDefinition& Model, double SetpointC)
	{
		const double PowerW = FMath::Max(Model.Spec.PowerW, 0.0);
		const FAquariaHeatNeed Need = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, SetpointC, PowerW);
		const FText Watts = Number(PowerW, 0);
		FText Strength;
		if (!(Tank.HeatLossWPerK > 0.0))
		{
			Strength = FText::Format(LOCTEXT("SwapStrengthFixed", "{0} W."), Watts);
		}
		else if (PowerW >= Need.ColdestW)
		{
			Strength = FText::Format(LOCTEXT("SwapStrengthEnough", "{0} W: enough here, even when the room is coldest (holding {1} then takes about {2} W). It would heat about {3} of the time."),
				Watts, Degrees(SetpointC), Number(Need.ColdestW, 0), Percent(Need.Duty));
		}
		else if (!Need.bTooWeak)
		{
			Strength = FText::Format(LOCTEXT("SwapStrengthNight", "{0} W: too weak when the room is coldest (holding {1} then takes about {2} W), so the water would cool below the setpoint at night."),
				Watts, Degrees(SetpointC), Number(Need.ColdestW, 0));
		}
		else
		{
			const double SettlesC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Tank.Room.MeanTemperatureC, PowerW);
			Strength = FText::Format(LOCTEXT("SwapStrengthWeak", "{0} W: too weak for this tank in this room (holding {1} takes about {2} W on average), so the water would settle near {3}."),
				Watts, Degrees(SetpointC), Number(Need.AverageW, 0), Degrees(SettlesC));
		}
		if (!Model.SuitsTankVolume(Tank.Water.VolumeL))
		{
			Strength = FText::Format(LOCTEXT("SwapVolume", "{0} It is made for tanks of {1} to {2} L; this one holds {3} L."),
				Strength, Compact(Model.MinTankVolumeL, 0), Compact(Model.MaxTankVolumeL, 0), Number(Tank.Water.VolumeL, 0));
		}
		return Strength;
	}

	/** Text with the tank volumes Model suits added when this tank's is not among them (M22's install offers). */
	FText WithVolumeNote(const FText& Text, const UAquariaEquipmentDefinition& Model, const FAquariaTankState& Tank)
	{
		return Model.SuitsTankVolume(Tank.Water.VolumeL) ? Text
			: FText::Format(LOCTEXT("InstallVolume", "{0} It is made for tanks of {1} to {2} L; this one holds {3} L."),
				Text, Compact(Model.MinTankVolumeL, 0), Compact(Model.MaxTankVolumeL, 0), Number(Tank.Water.VolumeL, 0));
	}

	/** A catalog model offered to install (M22): "Install: X", or why it does not fit (FitProblems). False when it does not fit. */
	bool StartInstall(FAquariaEquipmentSwapView& Install, const UAquariaEquipmentDefinition& Model, const TMap<FName, FText>& FitProblems)
	{
		Install.ModelId = Model.GetEquipmentId();
		Install.Label = FText::Format(LOCTEXT("Install", "Install: {0}"), EquipmentName(&Model, Install.ModelId));
		if (const FText* Problem = FitProblems.Find(Install.ModelId))
		{
			Install.bFits = false;
			Install.Consequence = *Problem;
			return false;
		}
		return true;
	}
}

const FAquariaHeaterView* FAquariaEquipmentView::FindHeater(const FGuid& HeaterId) const
{
	return Heaters.FindByPredicate([&HeaterId](const FAquariaHeaterView& Heater) { return Heater.HeaterId == HeaterId; });
}

const FAquariaLightView* FAquariaEquipmentView::FindLight(const FGuid& LightId) const
{
	return Lights.FindByPredicate([&LightId](const FAquariaLightView& Light) { return Light.LightId == LightId; });
}

const FAquariaAirPumpView* FAquariaEquipmentView::FindAirPump(const FGuid& AirPumpId) const
{
	return AirPumps.FindByPredicate([&AirPumpId](const FAquariaAirPumpView& Pump) { return Pump.AirPumpId == AirPumpId; });
}

const FAquariaFeederView* FAquariaEquipmentView::FindFeeder(const FGuid& FeederId) const
{
	return Feeders.FindByPredicate([&FeederId](const FAquariaFeederView& Feeder) { return Feeder.FeederId == FeederId; });
}

FAquariaAirPumpView::FAquariaAirPumpView()
	: Mode(EAquariaAirPumpMode::Off)
{
}

double AquariaEquipmentView::MoveTimerHour(double Hour, double Hours)
{
	const double Moved = (FMath::IsFinite(Hour) ? Hour : 0.0) + (FMath::IsFinite(Hours) ? Hours : 0.0);
	const double Wrapped = FMath::Fmod(FMath::Fmod(Moved, 24.0) + 24.0, 24.0);
	// Fmod of a value just under a multiple of 24 can round to 24 itself.
	return Wrapped >= 24.0 ? 0.0 : Wrapped;
}

double AquariaEquipmentView::GetTimerHours(double OnHour, double OffHour)
{
	FAquariaLightState Timer;
	Timer.OnHour = OnHour;
	Timer.OffHour = OffHour;
	return Timer.GetTimerHoursPerDay();
}

double AquariaEquipmentView::GetAirExchangeGain(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph)
{
	const double Without = FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Tank, Tuning, 0.0);
	const double With = FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(Tank, Tuning, AirflowLph);
	return Without > 0.0 && FMath::IsFinite(With) ? FMath::Max(With / Without - 1.0, 0.0) : 0.0;
}

double AquariaEquipmentView::GetAirDrivenFlowLph(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph)
{
	const int32 AirDriven = Tank.Filters.FilterByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); }).Num();
	double Flow = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		if (Filter.IsAirDriven())
		{
			Flow += FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning, (FMath::IsFinite(AirflowLph) ? FMath::Max(AirflowLph, 0.0) : 0.0) / AirDriven);
		}
	}
	return Flow;
}

TArray<double> AquariaEquipmentView::MoveFeedingHour(const TArray<double>& Hours, int32 Index, double DeltaHours, int32 MaxFeedings)
{
	if (!Hours.IsValidIndex(Index))
	{
		return TArray<double>();
	}
	TArray<double> Moved = Hours;
	Moved[Index] = MoveTimerHour(Hours[Index], DeltaHours);
	Moved.Sort();
	TArray<FString> Errors;
	return FAquariaTankSimulator::IsValidFeedingSchedule(Moved, MaxFeedings, TEXT("MoveFeedingHour"), Errors) ? Moved : TArray<double>();
}

double AquariaEquipmentView::StepPortion(double PortionMg, int32 Steps, double MinMg, double MaxMg)
{
	if (!FMath::IsFinite(PortionMg) || !(MinMg <= MaxMg))
	{
		return PortionMg;
	}
	// Tolerance for a portion already on a step (300 is not "between" 250 and 300).
	constexpr double OnStep = 1.0e-6;
	const double Steps0 = PortionMg / PortionStepMg;
	const double Base = Steps > 0 ? FMath::FloorToDouble(Steps0 + OnStep) : Steps < 0 ? FMath::CeilToDouble(Steps0 - OnStep) : Steps0;
	return FMath::Clamp((Base + Steps) * PortionStepMg, MinMg, MaxMg);
}

FText AquariaEquipmentView::FoodText(double Mg)
{
	return AquariaEquipmentViewImpl::FoodText(Mg);
}

FText AquariaEquipmentView::FeedingTimesText(const TArray<double>& Hours)
{
	return AquariaEquipmentViewImpl::TimesText(Hours);
}

TArray<double> AquariaEquipmentView::RemoveFeedingHour(const TArray<double>& Hours, int32 Index)
{
	TArray<double> Kept = Hours;
	if (Kept.IsValidIndex(Index))
	{
		Kept.RemoveAt(Index);
	}
	return Kept;
}

bool AquariaEquipmentView::FindFeedingToAdd(const TArray<double>& Hours, int32 MaxFeedings, double& OutHour)
{
	if (Hours.Num() >= MaxFeedings)
	{
		return false;
	}
	if (Hours.IsEmpty())
	{
		OutHour = 11.0;
		return true;
	}
	double BestGap = -1.0;
	for (int32 Hour = 8; Hour <= 21; ++Hour)
	{
		double Gap = 24.0;
		for (const double Set : Hours)
		{
			const double Apart = FMath::Abs(Hour - Set);
			Gap = FMath::Min(Gap, FMath::Min(Apart, 24.0 - Apart));
		}
		TArray<double> With = Hours;
		With.Add(Hour);
		With.Sort();
		TArray<FString> Errors;
		if (Gap > BestGap && FAquariaTankSimulator::IsValidFeedingSchedule(With, MaxFeedings, TEXT("FindFeedingToAdd"), Errors))
		{
			BestGap = Gap;
			OutHour = Hour;
		}
	}
	return BestGap >= 0.0;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetFeederSwaps(const FAquariaFeederState& Feeder, const FAquariaTankState& Tank,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	for (const UAquariaFeederDefinition* Model : Catalog->GetFeeders())
	{
		const FName ModelId = Model->GetEquipmentId();
		if (ModelId == Feeder.ModelId)
		{
			continue;
		}
		FAquariaEquipmentSwapView Swap;
		Swap.ModelId = ModelId;
		Swap.Label = FText::Format(LOCTEXT("SwapFeeder", "Swap for: {0}"), EquipmentName(Model, ModelId));
		if (const FText* Problem = FitProblems.Find(ModelId))
		{
			Swap.bFits = false;
			Swap.Consequence = *Problem;
			Swaps.Add(MoveTemp(Swap));
			continue;
		}
		const FAquariaFeederSpec& Spec = Model->Spec;
		FText Consequence = FText::Format(LOCTEXT("SwapFeederEffect", "Holds {0}; {1} to {2} a feeding, up to {3} feedings a day. It comes full."),
			FoodText(Spec.HopperCapacityMg), FoodText(Spec.MinPortionMg), FoodText(Spec.MaxPortionMg), Spec.MaxFeedingsPerDay);
		// What the swap keeps (FAquariaTankSimulator::ReplaceFeeder): the switch, the schedule (cut to
		// what it gives) and the portion (brought into its range).
		const TArray<double> Kept = FAquariaTankSimulator::MakeFeedingSchedule(Feeder.FeedingHours, Spec.MaxFeedingsPerDay);
		const double Portion = FMath::Clamp(Feeder.PortionMg, Spec.MinPortionMg, Spec.MaxPortionMg);
		Consequence = Kept.Num() < Feeder.FeedingHours.Num()
			? FText::Format(LOCTEXT("SwapFeederCut", "{0} It keeps only the feedings at {1}."), Consequence, TimesText(Kept))
			: FText::Format(LOCTEXT("SwapFeederKeeps", "{0} It keeps the feeding times."), Consequence);
		if (Portion != Feeder.PortionMg)
		{
			Consequence = FText::Format(LOCTEXT("SwapFeederPortion", "{0} Its portion becomes {1} (this one: {2})."), Consequence, FoodText(Portion), FoodText(Feeder.PortionMg));
		}
		if (!Model->SuitsTankVolume(Tank.Water.VolumeL))
		{
			Consequence = FText::Format(LOCTEXT("SwapFeederVolume", "{0} It is made for tanks of {1} to {2} L; this one holds {3} L."),
				Consequence, Compact(Model->MinTankVolumeL, 0), Compact(Model->MaxTankVolumeL, 0), Number(Tank.Water.VolumeL, 0));
		}
		Swap.Consequence = MoveTemp(Consequence);
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

FText AquariaEquipmentView::AirPumpModeLabel(EAquariaAirPumpMode Mode)
{
	switch (Mode)
	{
	case EAquariaAirPumpMode::Always: return LOCTEXT("ModeAlways", "Always");
	case EAquariaAirPumpMode::LightsOff: return LOCTEXT("ModeLightsOff", "At night");
	default: return LOCTEXT("ModeOff", "Off");
	}
}

EAquariaAirPumpMode AquariaEquipmentView::GetNewAirPumpMode(const UAquariaAirPumpDefinition& Model, const FAquariaTankState& Tank)
{
	return Tank.Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); }) ? EAquariaAirPumpMode::Always : Model.DefaultMode;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetHeaterInstalls(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Installs;
	if (!Catalog || !Tank.Heaters.IsEmpty())
	{
		return Installs;
	}
	for (const UAquariaHeaterDefinition* Model : Catalog->GetHeaters())
	{
		FAquariaEquipmentSwapView& Install = Installs.AddDefaulted_GetRef();
		if (StartInstall(Install, *Model, FitProblems))
		{
			// It comes set to its default setpoint, within its dial, and switched on (FAquariaTankSimulator::InstallHeater).
			const double SetpointC = FMath::Clamp(Model->DefaultSetpointC, Model->Spec.MinSetpointC, Model->Spec.MaxSetpointC);
			Install.Consequence = FText::Format(LOCTEXT("InstallHeaterSet", "{0} It comes set to {1}, switched on."), HeaterStrength(Tank, Tuning, *Model, SetpointC), Degrees(SetpointC));
		}
	}
	return Installs;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetLightInstalls(const FAquariaTankState& Tank, const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Installs;
	if (!Catalog || !Tank.Lights.IsEmpty())
	{
		return Installs;
	}
	for (const UAquariaLightDefinition* Model : Catalog->GetLights())
	{
		FAquariaEquipmentSwapView& Install = Installs.AddDefaulted_GetRef();
		if (StartInstall(Install, *Model, FitProblems))
		{
			const double Hours = GetTimerHours(Model->DefaultOnHour, Model->DefaultOffHour);
			const FText Timer = Hours >= 24.0 ? LOCTEXT("InstallLightAllDay", "Its timer comes set to light the tank all day.")
				: FText::Format(LOCTEXT("InstallLightTimer", "Its timer comes set to light the tank from {0} to {1} ({2})."),
					ClockTime(Model->DefaultOnHour), ClockTime(Model->DefaultOffHour), HoursText(Hours));
			Install.Consequence = WithVolumeNote(FText::Format(LOCTEXT("InstallLightEffect", "{0} {1} W. {2}"), BrightnessText(Model->Spec.Intensity),
				Number(Model->Spec.PowerW, 0), Timer), *Model, Tank);
		}
	}
	return Installs;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetAirPumpInstalls(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Installs;
	if (!Catalog || !Tank.AirPumps.IsEmpty())
	{
		return Installs;
	}
	const bool bDrivesFilter = Tank.Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); });
	// With no light switched on the lights are always off, so a pump set for the night runs all day too.
	const bool bDark = !Tank.Lights.ContainsByPredicate([](const FAquariaLightState& Light) { return Light.bPowered; });
	for (const UAquariaAirPumpDefinition* Model : Catalog->GetAirPumps())
	{
		FAquariaEquipmentSwapView& Install = Installs.AddDefaulted_GetRef();
		if (!StartInstall(Install, *Model, FitProblems))
		{
			continue;
		}
		const double AirLph = Model->Spec.AirflowLph;
		const FText Effect = bDrivesFilter
			? FText::Format(LOCTEXT("InstallAirFilter", "{0} L/h, {1} W: while it runs it would lift about {2} L/h through the sponge filter, which does not flow without it, and the surface would trade gas about {3} faster."),
				Number(AirLph, 0), Number(Model->Spec.PowerW, 0), Number(GetAirDrivenFlowLph(Tank, Tuning, AirLph), 0), Percent(GetAirExchangeGain(Tank, Tuning, AirLph)))
			: FText::Format(LOCTEXT("InstallAirEffect", "{0} L/h, {1} W: while it runs the surface would trade gas about {2} faster: more oxygen, less CO2."),
				Number(AirLph, 0), Number(Model->Spec.PowerW, 0), Percent(GetAirExchangeGain(Tank, Tuning, AirLph)));
		const EAquariaAirPumpMode Mode = GetNewAirPumpMode(*Model, Tank);
		const FText ModeText = Mode == EAquariaAirPumpMode::Always
			? (bDrivesFilter ? LOCTEXT("InstallAirAlwaysFilter", "It comes set to run all the time, so the sponge filter flows day and night.")
				: LOCTEXT("InstallAirAlways", "It comes set to run all the time."))
			: Mode == EAquariaAirPumpMode::LightsOff
			? (bDark ? LOCTEXT("InstallAirNightDark", "It comes set to run while the lights are off, which in this tank, with no light on, is all the time.")
				: LOCTEXT("InstallAirNight", "It comes set to run while the lights are off: oxygen at night, and the CO2 left for the plants by day."))
			: LOCTEXT("InstallAirOff", "It comes switched off: choose when it runs on its card.");
		Install.Consequence = WithVolumeNote(FText::Format(LOCTEXT("InstallAirModeJoin", "{0} {1}"), Effect, ModeText), *Model, Tank);
	}
	return Installs;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetFeederInstalls(const FAquariaTankState& Tank, const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Installs;
	if (!Catalog || !Tank.Feeders.IsEmpty())
	{
		return Installs;
	}
	for (const UAquariaFeederDefinition* Model : Catalog->GetFeeders())
	{
		FAquariaEquipmentSwapView& Install = Installs.AddDefaulted_GetRef();
		if (!StartInstall(Install, *Model, FitProblems))
		{
			continue;
		}
		// How it comes (FAquariaTankSimulator::InstallFeeder): full, switched off, its default times
		// (as many as it gives) and portion (within its range).
		const FAquariaFeederSpec& Spec = Model->Spec;
		const TArray<double> Hours = FAquariaTankSimulator::MakeFeedingSchedule(Model->DefaultFeedingHours, Spec.MaxFeedingsPerDay);
		const double PortionMg = FMath::Clamp(Model->DefaultPortionMg, Spec.MinPortionMg, Spec.MaxPortionMg);
		const FText Holds = FText::Format(LOCTEXT("InstallFeederHolds", "Holds {0}; {1} to {2} a feeding, up to {3} feedings a day."),
			FoodText(Spec.HopperCapacityMg), FoodText(Spec.MinPortionMg), FoodText(Spec.MaxPortionMg), Spec.MaxFeedingsPerDay);
		const FText Comes = Hours.IsEmpty()
			? LOCTEXT("InstallFeederNoTimes", "It comes full and switched off, with no feeding times set.")
			: FText::Format(LOCTEXT("InstallFeederComes", "It comes full and switched off, set to drop {0} at {1}: switch it on when you are ready."), FoodText(PortionMg), TimesText(Hours));
		Install.Consequence = WithVolumeNote(FText::Format(LOCTEXT("InstallFeederJoin", "{0} {1}"), Holds, Comes), *Model, Tank);
	}
	return Installs;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetLightSwaps(const FAquariaLightState& Light, const FAquariaTankState& Tank,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	for (const UAquariaLightDefinition* Model : Catalog->GetLights())
	{
		const FName ModelId = Model->GetEquipmentId();
		if (ModelId == Light.ModelId)
		{
			continue;
		}
		FAquariaEquipmentSwapView Swap;
		Swap.ModelId = ModelId;
		Swap.Label = FText::Format(LOCTEXT("SwapLight", "Swap for: {0}"), EquipmentName(Model, ModelId));
		if (const FText* Problem = FitProblems.Find(ModelId))
		{
			Swap.bFits = false;
			Swap.Consequence = *Problem;
			Swaps.Add(MoveTemp(Swap));
			continue;
		}
		FText Consequence = FText::Format(LOCTEXT("SwapLightBrightness", "{0} (this light gives {1}.) {2} W."),
			BrightnessText(Model->Spec.Intensity), Compact(Light.Intensity, 1), Number(Model->Spec.PowerW, 0));
		if (!Model->SuitsTankVolume(Tank.Water.VolumeL))
		{
			Consequence = FText::Format(LOCTEXT("SwapLightVolume", "{0} It is made for tanks of {1} to {2} L; this one holds {3} L."),
				Consequence, Compact(Model->MinTankVolumeL, 0), Compact(Model->MaxTankVolumeL, 0), Number(Tank.Water.VolumeL, 0));
		}
		// The swap keeps the timer and the switch (FAquariaTankSimulator::ReplaceLight).
		Swap.Consequence = Light.bPowered
			? FText::Format(LOCTEXT("SwapLightKeeps", "{0} It keeps the timer."), Consequence)
			: FText::Format(LOCTEXT("SwapLightStaysOff", "{0} It keeps the timer and, like the light it replaces, stays switched off until you switch it on."), Consequence);
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

TArray<FAquariaEquipmentSwapView> AquariaEquipmentView::GetAirPumpSwaps(const FAquariaAirPumpState& Pump, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaEquipmentSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	const bool bDrivesFilter = Tank.Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); });
	for (const UAquariaAirPumpDefinition* Model : Catalog->GetAirPumps())
	{
		const FName ModelId = Model->GetEquipmentId();
		if (ModelId == Pump.ModelId)
		{
			continue;
		}
		FAquariaEquipmentSwapView Swap;
		Swap.ModelId = ModelId;
		Swap.Label = FText::Format(LOCTEXT("SwapAirPump", "Swap for: {0}"), EquipmentName(Model, ModelId));
		if (const FText* Problem = FitProblems.Find(ModelId))
		{
			Swap.bFits = false;
			Swap.Consequence = *Problem;
			Swaps.Add(MoveTemp(Swap));
			continue;
		}
		// With a sponge filter (M14) the pump's air is the filter's flow: say what each would lift.
		// "This pump" is what it pushes now, worn (M16): a swap puts in a new one.
		const double ThisAirLph = Pump.GetEffectiveAirflowLph();
		FText Consequence = bDrivesFilter
			? FText::Format(LOCTEXT("SwapAirPumpEffectFilter", "{0} L/h, {1} W: while it runs it would lift about {2} L/h through the sponge filter (this pump: {3} L/h), and the surface would trade gas about {4} faster (this pump: {5})."),
				Number(Model->Spec.AirflowLph, 0), Number(Model->Spec.PowerW, 0), Number(GetAirDrivenFlowLph(Tank, Tuning, Model->Spec.AirflowLph), 0),
				Number(GetAirDrivenFlowLph(Tank, Tuning, ThisAirLph), 0), Percent(GetAirExchangeGain(Tank, Tuning, Model->Spec.AirflowLph)),
				Percent(GetAirExchangeGain(Tank, Tuning, ThisAirLph)))
			: FText::Format(LOCTEXT("SwapAirPumpEffect", "{0} L/h, {1} W: while it runs the surface would trade gas about {2} faster (this pump: {3})."),
				Number(Model->Spec.AirflowLph, 0), Number(Model->Spec.PowerW, 0), Percent(GetAirExchangeGain(Tank, Tuning, Model->Spec.AirflowLph)),
				Percent(GetAirExchangeGain(Tank, Tuning, ThisAirLph)));
		if (!Model->SuitsTankVolume(Tank.Water.VolumeL))
		{
			Consequence = FText::Format(LOCTEXT("SwapAirPumpVolume", "{0} It is made for tanks of {1} to {2} L; this one holds {3} L."),
				Consequence, Compact(Model->MinTankVolumeL, 0), Compact(Model->MaxTankVolumeL, 0), Number(Tank.Water.VolumeL, 0));
		}
		// The swap keeps the mode (FAquariaTankSimulator::ReplaceAirPump).
		Swap.Consequence = FText::Format(LOCTEXT("SwapAirPumpKeeps", "{0} It keeps the setting ({1})."), Consequence, AirPumpModeLabel(Pump.Mode));
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

FAquariaHeatNeed AquariaEquipmentView::GetHeatNeed(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double SetpointC, double HeaterW)
{
	using namespace AquariaEquipmentViewImpl;

	FAquariaHeatNeed Need;
	Need.ColdestRoomC = Tank.Room.GetColdestC();
	if (!(Tank.HeatLossWPerK > 0.0) || !FMath::IsFinite(SetpointC))
	{
		return Need;
	}
	const double Power = FMath::IsFinite(HeaterW) ? FMath::Max(HeaterW, 0.0) : 0.0;
	double Total = 0.0;
	double Delivered = 0.0;
	for (int32 Sample = 0; Sample < DaySamples; ++Sample)
	{
		const double Watts = FAquariaTankSimulator::GetHeatNeededW(Tank, Tuning, SetpointC, Tank.Room.GetTemperatureC(24.0 * Sample / DaySamples));
		Total += Watts;
		Delivered += FMath::Min(Watts, Power);
	}
	Need.AverageW = Total / DaySamples;
	Need.ColdestW = FAquariaTankSimulator::GetHeatNeededW(Tank, Tuning, SetpointC, Need.ColdestRoomC);
	// Heaters that cannot hold the setpoint with the room at its mean never bring the water up to
	// it: they run all day. (Not the average need: hours when the room is warmer than the setpoint
	// need nothing, but they do not make up for the hours that need more than the heaters give.)
	Need.bTooWeak = Power > 0.0 && FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Tank.Room.MeanTemperatureC, Power) < SetpointC;
	Need.DeliveredW = Need.bTooWeak ? Power : Delivered / DaySamples;
	Need.Duty = Power > 0.0 ? FMath::Clamp(Need.DeliveredW / Power, 0.0, 1.0) : 0.0;
	Need.KWhPerDay = Need.DeliveredW * AquariaUnits::SecondsPerDay / AquariaUnits::SecondsPerHour / 1000.0;
	return Need;
}

TArray<FAquariaHeaterSwapView> AquariaEquipmentView::GetHeaterSwaps(const FAquariaHeaterState& Heater, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaEquipmentViewImpl;

	TArray<FAquariaHeaterSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	for (const UAquariaHeaterDefinition* Model : Catalog->GetHeaters())
	{
		const FName ModelId = Model->GetEquipmentId();
		if (ModelId == Heater.ModelId)
		{
			continue;
		}
		FAquariaHeaterSwapView Swap;
		Swap.ModelId = ModelId;
		Swap.Label = FText::Format(LOCTEXT("SwapHeater", "Swap for: {0}"), HeaterName(Model, ModelId));
		if (const FText* Problem = FitProblems.Find(ModelId))
		{
			Swap.bFits = false;
			Swap.Consequence = *Problem;
			Swaps.Add(MoveTemp(Swap));
			continue;
		}
		// The new heater keeps the setpoint, within its own dial (FAquariaTankSimulator::ReplaceHeater).
		const double SetpointC = FMath::Clamp(Heater.SetpointC, Model->Spec.MinSetpointC, Model->Spec.MaxSetpointC);
		const FText Strength = HeaterStrength(Tank, Tuning, *Model, SetpointC);
		// The swap keeps the switch (FAquariaTankSimulator::ReplaceHeater).
		Swap.Consequence = Heater.bPowered
			? Strength
			: FText::Format(LOCTEXT("SwapStaysOff", "{0} Like the heater it replaces, it stays switched off until you switch it on."), Strength);
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

FAquariaEquipmentView AquariaEquipmentView::Build(const FAquariaEquipmentViewInput& Input)
{
	using namespace AquariaEquipmentViewImpl;

	FAquariaEquipmentView View;
	if (!Input.Tank || !Input.Tuning)
	{
		View.Empty = LOCTEXT("NoTank", "No running aquarium in view.");
		return View;
	}
	View.bHasTank = true;
	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = *Input.Tuning;
	const FAquariaRoomClimate& Room = Tank.Room;
	const bool bFixed = !(Tank.HeatLossWPerK > 0.0);
	const double WaterC = Tank.Water.TemperatureC;

	TArray<const UAquariaSpeciesDefinition*> Species;
	for (const UAquariaSpeciesDefinition* Definition : Input.Species)
	{
		if (Definition)
		{
			Species.AddUnique(Definition);
		}
	}
	double SafeMinC = 0.0;
	double SafeMaxC = 0.0;
	SharedRange(Species, SafeMinC, SafeMaxC);

	// The room and the water.
	View.Room = FMath::Abs(Room.DailySwingC) > 0.0
		? FText::Format(LOCTEXT("Room", "Room: {0} now, {1} to {2} over the day (coldest around {3})."),
			Degrees(FAquariaTankSimulator::GetRoomTemperatureC(Tank)), Degrees(Room.GetColdestC()), Degrees(Room.GetWarmestC()), ClockTime(Room.GetColdestHour()))
		: FText::Format(LOCTEXT("RoomSteady", "Room: {0}, the same all day."), Degrees(Room.MeanTemperatureC));
	View.Water = bFixed
		? FText::Format(LOCTEXT("WaterFixed", "Water: {0} °C. This tank's temperature is held fixed."), Number(WaterC, 1))
		: FText::Format(LOCTEXT("Water", "Water: {0} °C. It follows the heater and the room slowly: about {1} to close most of a gap."),
			Number(WaterC, 1), Duration(FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning) * AquariaUnits::SecondsPerHour));

	// What holding the setpoint takes, with the heaters that are on.
	const FAquariaHeaterState* Lead = LeadHeater(Tank);
	const double PowerW = PoweredHeaterW(Tank);
	const FAquariaHeatNeed Need = Lead ? GetHeatNeed(Tank, Tuning, Lead->SetpointC, PowerW) : FAquariaHeatNeed();
	const bool bWeakAtColdest = Lead && !bFixed && PowerW > 0.0 && Need.ColdestW > PowerW;
	if (Lead && !bFixed)
	{
		const FText Setpoint = Degrees(Lead->SetpointC);
		if (Need.ColdestW <= 0.0)
		{
			View.Need = FText::Format(LOCTEXT("NeedNothing", "The room and the filter's pump keep the water at {0} or warmer all day: the heater has nothing to do."), Setpoint);
		}
		else if (PowerW <= 0.0)
		{
			View.Need = FText::Format(LOCTEXT("NeedOff", "Holding {0} would take about {1} W on average and {2} W when the room is coldest."),
				Setpoint, Number(Need.AverageW, 0), Number(Need.ColdestW, 0));
		}
		else
		{
			View.Need = FText::Format(LOCTEXT("Need", "Holding {0} takes about {1} W on average and {2} W when the room is coldest: the heater runs about {3} of the time and uses about {4} kWh a day."),
				Setpoint, Number(Need.AverageW, 0), Number(Need.ColdestW, 0), Percent(Need.Duty), Number(Need.KWhPerDay, 1));
		}
	}

	// Warnings, most serious first: a heater switched off, heaters too weak, a setpoint some fish
	// do not tolerate, a room that warms the water too far, no heater in a room too cold.
	TArray<FText> Warnings;
	bool bAnyFailed = false;
	for (const FAquariaHeaterState& Heater : Tank.Heaters)
	{
		const FText Name = HeaterName(FindModel(Input.HeaterModels, Input.Catalog, Heater.ModelId), Heater.ModelId);
		if (Heater.HasFailed())
		{
			// Worn out (M16): it fails off, so it no longer heats whatever it is set to.
			bAnyFailed = true;
			Warnings.Add(bFixed ? FText::Format(LOCTEXT("WarnFailedFixed", "{0} has failed: its thermostat wore out. Replace it."), Name)
				: PowerW > 0.0 ? FText::Format(LOCTEXT("WarnFailedOthersOn", "{0} has failed: its thermostat wore out, so it does not heat; the heaters still working carry the load. Replace it."), Name)
				: FText::Format(LOCTEXT("WarnFailed", "{0} has failed: its thermostat wore out, so it does not heat and the water drifts toward the room, settling near {1}. Replace it."),
					Name, Degrees(FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.MeanTemperatureC, 0.0))));
		}
		else if (Heater.bPowered && Heater.Condition < AquariaWear::ServiceSoonCondition && Heater.LifeHours > 0.0)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnHeaterWorn", "{0} is worn ({1} condition): replace it soon, before its thermostat fails."), Name, Percent(Heater.Condition)));
		}
		else if (!Heater.bPowered)
		{
			if (bFixed)
			{
				Warnings.Add(FText::Format(LOCTEXT("WarnOffFixed", "{0} is switched off."), Name));
			}
			else if (PowerW > 0.0)
			{
				// The heaters still on hold their setpoint if they can; the room may keep it warmer.
				const double HeldC = FMath::Max(FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.MeanTemperatureC, 0.0),
					FMath::Min(FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.MeanTemperatureC, PowerW), Lead->SetpointC));
				Warnings.Add(FText::Format(LOCTEXT("WarnOffOthersOn", "{0} is switched off: the heaters still on hold the water near {1}."), Name, Degrees(HeldC)));
			}
			else
			{
				Warnings.Add(FText::Format(LOCTEXT("WarnOff", "{0} is switched off: the water drifts toward the room and settles near {1}."),
					Name, Degrees(FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.MeanTemperatureC, 0.0))));
			}
		}
	}
	if (bWeakAtColdest)
	{
		Warnings.Add(Need.bTooWeak
			? FText::Format(LOCTEXT("WarnTooWeak", "The heater is too weak for this tank in this room: holding {0} takes about {1} W on average and it gives {2} W, so the water settles near {3}. Swap it for a stronger one."),
				Degrees(Lead->SetpointC), Number(Need.AverageW, 0), Number(PowerW, 0), Degrees(FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.MeanTemperatureC, PowerW)))
			: FText::Format(LOCTEXT("WarnWeakAtNight", "When the room is coldest ({0}) holding {1} takes about {2} W and the heater gives {3} W, so the water cools below its setpoint at night. A stronger heater keeps it steady."),
				Degrees(Need.ColdestRoomC), Degrees(Lead->SetpointC), Number(Need.ColdestW, 0), Number(PowerW, 0)));
	}
	TSet<FGuid> HeatersOffRange;
	for (const FAquariaHeaterState& Heater : Tank.Heaters)
	{
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			const FAquariaToleranceRange& Range = Definition->Sim.TemperatureC;
			if (Range.Contains(Heater.SetpointC))
			{
				continue;
			}
			HeatersOffRange.Add(Heater.HeaterId);
			const FText Problem = FText::Format(LOCTEXT("WarnSetpoint", "{0} tolerates {1} to {2}; the heater is set to {3}."),
				SpeciesName(*Definition), Compact(Range.Min, 1), Degrees(Range.Max), Degrees(Heater.SetpointC));
			Warnings.Add(SafeMinC <= SafeMaxC
				? FText::Format(LOCTEXT("WarnSetpointFix", "{0} Set it between {1} and {2}, which suits every fish here."), Problem, Compact(SafeMinC, 1), Degrees(SafeMaxC))
				: FText::Format(LOCTEXT("WarnSetpointNoFix", "{0} No setting suits every fish here."), Problem));
		}
	}
	for (const FText& ItemName : Input.ItemsCrowdingHeater)
	{
		Warnings.Add(FText::Format(LOCTEXT("WarnCrowded", "{0} stands against the heater: move it at least {1} cm away, so the current spreads the heater's warmth."),
			ItemName, Compact(AquariaHeaterLayout::ClearanceCm, 1)));
	}
	if (!bFixed)
	{
		// The pump's heat alone, with the room at its warmest: a heater cannot take warmth away.
		const double WarmC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetWarmestC(), 0.0);
		const UAquariaSpeciesDefinition* TooWarm = nullptr;
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			TooWarm = !TooWarm && WarmC > Definition->Sim.TemperatureC.Max ? Definition : TooWarm;
		}
		if (TooWarm)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnRoomWarm", "When the room is warmest ({0}) it warms the water toward {1}: warmer than {2} tolerates. A heater can only warm, not cool."),
				Degrees(Room.GetWarmestC()), Degrees(WarmC), SpeciesName(*TooWarm)));
		}
	}
	if (Tank.Heaters.IsEmpty())
	{
		const double LowC = bFixed ? WaterC : FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetColdestC(), 0.0);
		const double HighC = bFixed ? WaterC : FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetWarmestC(), 0.0);
		View.Empty = bFixed
			? LOCTEXT("NoHeaterFixed", "No heater installed. This tank's temperature is held fixed.")
			: FText::Format(LOCTEXT("NoHeater", "No heater installed: the water follows the room, between about {0} and {1}."), Degrees(LowC), Degrees(HighC));
		const UAquariaSpeciesDefinition* TooCold = nullptr;
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			TooCold = !TooCold && LowC < Definition->Sim.TemperatureC.Min ? Definition : TooCold;
		}
		if (TooCold && !bFixed)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnNoHeater", "With no heater the water cools toward {0} when the room is coldest: colder than {1} tolerates ({2} to {3})."),
				Degrees(LowC), SpeciesName(*TooCold), Compact(TooCold->Sim.TemperatureC.Min, 1), Degrees(TooCold->Sim.TemperatureC.Max)));
		}
	}

	// The heater cards.
	for (const FAquariaHeaterState& Heater : Tank.Heaters)
	{
		const UAquariaHeaterDefinition* Model = FindModel(Input.HeaterModels, Input.Catalog, Heater.ModelId);
		FAquariaHeaterView Card;
		Card.HeaterId = Heater.HeaterId;
		Card.ModelId = Heater.ModelId;
		Card.Title = HeaterName(Model, Heater.ModelId);
		Card.Notes = Model ? Model->CareNotes : FText::GetEmpty();
		Card.SetpointC = Heater.SetpointC;
		Card.bPowered = Heater.bPowered;
		constexpr double Tolerance = 1e-9;
		Card.bCanRaise = Heater.SetpointC + SetpointStepC <= Heater.MaxSetpointC + Tolerance;
		Card.bCanLower = Heater.SetpointC - SetpointStepC >= Heater.MinSetpointC - Tolerance;
		Card.Setpoint = FText::Format(LOCTEXT("Setpoint", "Set to {0} (dial {1} to {2})."), Degrees(Heater.SetpointC), Compact(Heater.MinSetpointC, 1), Degrees(Heater.MaxSetpointC));
		Card.Power = FText::Format(Heater.bPowered ? LOCTEXT("Power", "{0} W · {1} kWh used") : LOCTEXT("PowerOff", "Off · {1} kWh used"),
			Number(Heater.PowerW, 0), Number(Heater.EnergyUsedWh / 1000.0, 2));
		Card.Wear = AquariaWearView::ForHeater(Heater);
		AquariaWearView::ApplyServicePrice(Card.Wear, Model ? Model->ServiceCoins : 0.0, Input.Economy);
		if (Heater.HasFailed())
		{
			Card.Status = LOCTEXT("StatusFailed", "Failed: its thermostat wore out, so it does not heat. Replace it.");
		}
		else if (!Heater.bPowered)
		{
			Card.Status = LOCTEXT("StatusOff", "Off: it does not heat, and the water drifts toward the room.");
		}
		else if (bFixed)
		{
			Card.Status = LOCTEXT("StatusFixed", "On (this tank's temperature is held fixed).");
		}
		else if (Heater.bHeating)
		{
			Card.Status = FText::Format(LOCTEXT("StatusHeating", "Heating until the water reaches {0}."), Degrees(Heater.GetSwitchOffC()));
		}
		else
		{
			Card.Status = FText::Format(LOCTEXT("StatusResting", "Resting: it heats again when the water falls below {0}."), Degrees(Heater.GetSwitchOnC()));
		}
		Card.Band = !Heater.bPowered || (bWeakAtColdest && Heater.bPowered) || HeatersOffRange.Contains(Heater.HeaterId) ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		Card.Band = Card.Wear.bWears || Heater.HasFailed() ? FAquariaWaterGuidance::Worst(Card.Band, Heater.HasFailed() ? EAquariaWaterBand::Danger : Card.Wear.Band) : Card.Band;
		if (&Heater == &Tank.Heaters[0])
		{
			Card.Swaps = GetHeaterSwaps(Heater, Tank, Tuning, Input.Catalog, Input.HeaterFitProblems);
		}
		// Taking it out (M22): with no heater left the water follows the room.
		if (Tank.Heaters.Num() > 1)
		{
			Card.RemoveTip = LOCTEXT("RemoveHeaterOne", "Take this heater out, with no refund: the others keep heating.");
		}
		else if (bFixed)
		{
			Card.RemoveTip = LOCTEXT("RemoveHeaterFixed", "Take the heater out, with no refund. This tank's temperature is held fixed.");
		}
		else
		{
			const double BareLowC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetColdestC(), 0.0);
			const double BareHighC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetWarmestC(), 0.0);
			Card.RemoveTip = FText::Format(LOCTEXT("RemoveHeater", "Take the heater out, with no refund: the water then follows the room, between about {0} and {1}."),
				Degrees(BareLowC), Degrees(BareHighC));
			const UAquariaSpeciesDefinition* const* TooCold = Species.FindByPredicate([BareLowC](const UAquariaSpeciesDefinition* Definition) { return BareLowC < Definition->Sim.TemperatureC.Min; });
			if (TooCold)
			{
				Card.RemoveTip = FText::Format(LOCTEXT("RemoveHeaterCold", "{0} That is colder than {1} tolerates ({2} to {3})."), Card.RemoveTip, SpeciesName(**TooCold),
					Compact((*TooCold)->Sim.TemperatureC.Min, 1), Degrees((*TooCold)->Sim.TemperatureC.Max));
			}
		}
		View.Heaters.Add(MoveTemp(Card));
	}

	// Lights (M13): their day, and what it does to plants and algae.
	const double HourOfDay = AquariaUnits::HourOfDay(Tank.SimTimeSeconds);
	const double LitHours = FAquariaTankSimulator::GetLightHoursPerDay(Tank);
	const bool bHasPlants = !Tank.Plants.IsEmpty();
	const auto FromCatalogLight = [&Input](FName ModelId) -> const UAquariaLightDefinition* { return Input.Catalog ? Input.Catalog->FindLight(ModelId) : nullptr; };
	const auto FromCatalogPump = [&Input](FName ModelId) -> const UAquariaAirPumpDefinition* { return Input.Catalog ? Input.Catalog->FindAirPump(ModelId) : nullptr; };
	if (Tank.Lights.IsEmpty())
	{
		View.NoLights = LOCTEXT("NoLights", "No light: plants and algae cannot grow.");
		if (bHasPlants)
		{
			Warnings.Add(LOCTEXT("WarnNoLight", "The tank has no light, so its plants cannot grow."));
		}
	}
	else
	{
		const FAquariaLightState* OnlyPowered = nullptr;
		int32 Powered = 0;
		for (const FAquariaLightState& Light : Tank.Lights)
		{
			if (Light.bPowered)
			{
				OnlyPowered = &Light;
				++Powered;
			}
		}
		View.LightDay = !(LitHours > 0.0) ? LOCTEXT("LightDayNone", "Lights: dark all day, so plants cannot grow.")
			: Powered == 1 && LitHours < 24.0
				? FText::Format(LOCTEXT("LightDayOne", "Lights: on {0} ({1} to {2})."), HoursText(LitHours), ClockTime(OnlyPowered->OnHour), ClockTime(OnlyPowered->OffHour))
				: FText::Format(LOCTEXT("LightDay", "Lights: on {0}."), HoursText(LitHours));
	}
	for (const FAquariaLightState& Light : Tank.Lights)
	{
		const UAquariaLightDefinition* Model = FindDefinition<UAquariaLightDefinition>(Input.LightModels, Light.ModelId, FromCatalogLight);
		const FText Name = EquipmentName(Model, Light.ModelId);
		const double TimerHours = Light.GetTimerHoursPerDay();
		if (!Light.bPowered)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnLightOff", "{0} is switched off: without its light plants stop growing."), Name));
		}
		else if (!(TimerHours > 0.0))
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnLightNever", "{0}'s timer switches it on and off at the same hour, so it never lights the tank. Move the off time later."), Name));
		}
		FAquariaLightView Card;
		Card.LightId = Light.LightId;
		Card.ModelId = Light.ModelId;
		Card.Title = Name;
		Card.Notes = Model ? Model->CareNotes : FText::GetEmpty();
		Card.Status = LightStatus(Light, HourOfDay);
		Card.OnHour = Light.OnHour;
		Card.OffHour = Light.OffHour;
		Card.bPowered = Light.bPowered;
		Card.Timer = TimerHours >= 24.0 ? LOCTEXT("LightTimerAllDay", "Timer: on all day (24 hours).")
			: FText::Format(LOCTEXT("LightTimer", "Timer: on at {0}, off at {1} ({2})."), ClockTime(Light.OnHour), ClockTime(Light.OffHour), HoursText(TimerHours));
		Card.Brightness = BrightnessText(Light.Intensity);
		Card.Power = FText::Format(Light.bPowered ? LOCTEXT("LightPower", "{0} W · {1} kWh used") : LOCTEXT("LightPowerOff", "Off · {1} kWh used"),
			Number(Light.PowerW, 0), Number(Light.EnergyUsedWh / 1000.0, 2));
		Card.Band = !Light.bPowered || !(TimerHours > 0.0) || TimerHours > LongPhotoperiodHours ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		if (&Light == &Tank.Lights[0])
		{
			Card.Swaps = GetLightSwaps(Light, Tank, Input.Catalog, Input.LightFitProblems);
		}
		// Taking it out (M22): with no light left a pump set to run in the dark runs all the time.
		const bool bNightPump = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode == EAquariaAirPumpMode::LightsOff; });
		Card.RemoveTip = Tank.Lights.Num() > 1 ? LOCTEXT("RemoveLightOne", "Take this light out, with no refund: the other lights stay.")
			: bNightPump ? LOCTEXT("RemoveLightNightPump", "Take the light out, with no refund: the tank goes dark, so algae stop growing and plants slowly shrink, shedding leaves that rot into ammonia. The air pump set to run while the lights are off then runs all the time.")
			: LOCTEXT("RemoveLight", "Take the light out, with no refund: the tank goes dark, so algae stop growing and plants slowly shrink, shedding leaves that rot into ammonia.");
		View.Lights.Add(MoveTemp(Card));
	}
	if (LitHours > LongPhotoperiodHours)
	{
		Warnings.Add(FText::Format(LOCTEXT("WarnLongDay", "The lights are on {0}: long days feed algae more than plants need. Set the timer to 8 to 10 hours."), HoursText(LitHours)));
	}

	// Air pumps (M13): oxygen, and the CO2 they drive out; and an air-driven sponge filter (M14)
	// flows only while they run.
	const bool bDrivesFilter = Tank.Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); });
	for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
	{
		const UAquariaAirPumpDefinition* Model = FindDefinition<UAquariaAirPumpDefinition>(Input.AirPumpModels, Pump.ModelId, FromCatalogPump);
		const FText Name = EquipmentName(Model, Pump.ModelId);
		// Running by day in a planted tank costs the plants CO2: a caution on its card, not a
		// warning (no chip), as a crowded or warm tank may need the oxygen by day.
		// What it pushes as worn (M16): a pump with its diaphragm worn through runs but pushes none.
		const double AirLph = Pump.GetEffectiveAirflowLph();
		const bool bRunsByDay = Pump.Mode == EAquariaAirPumpMode::Always && AirLph > 0.0 && LitHours > 0.0;
		const bool bCostsPlants = bRunsByDay && bHasPlants;
		const bool bRunning = Pump.RunsAtLightLevel(FAquariaTankSimulator::GetLightLevel(Tank)) && AirLph > 0.0;
		FAquariaAirPumpView Card;
		Card.AirPumpId = Pump.AirPumpId;
		Card.ModelId = Pump.ModelId;
		Card.Title = Name;
		Card.Notes = Model ? Model->CareNotes : FText::GetEmpty();
		Card.Mode = Pump.Mode;
		Card.Wear = AquariaWearView::ForAirPump(Pump, LitHours);
		AquariaWearView::ApplyServicePrice(Card.Wear, Model ? Model->ServiceCoins : 0.0, Input.Economy);
		Card.Status = Pump.Mode == EAquariaAirPumpMode::Off ? (Pump.HasFailed() ? LOCTEXT("AirStatusOffFailed", "Off, and its diaphragm is worn through: fit a new one before you run it.")
				: LOCTEXT("AirStatusOff", "Off: it does not run."))
			: Pump.HasFailed() ? (Pump.RunsAtLightLevel(FAquariaTankSimulator::GetLightLevel(Tank))
				? LOCTEXT("AirStatusFailed", "Diaphragm worn through: it runs and uses power, but pushes no air. Fit a new one.")
				: LOCTEXT("AirStatusFailedResting", "Diaphragm worn through: resting until the lights go off, then it runs and uses power but pushes no air. Fit a new one."))
			: !(AirLph > 0.0) ? LOCTEXT("AirStatusNoAir", "It pushes no air, so it does nothing.")
			: bRunning ? LOCTEXT("AirStatusRunning", "Running: bubbles stir the surface.")
			: LOCTEXT("AirStatusResting", "Resting until the lights go off.");
		// A pump that drives a sponge filter (M14) must run all the time for the filter to flow, so
		// its card does not suggest night-only air for the plants' CO2.
		Card.ModeText = bDrivesFilter
			? (Pump.Mode == EAquariaAirPumpMode::Always
				? LOCTEXT("AirModeAlwaysFilter", "Set to run all the time: the sponge filter it drives flows day and night. By day its bubbles also drive out some of the CO2 plants use.")
				: Pump.Mode == EAquariaAirPumpMode::LightsOff
				? LOCTEXT("AirModeLightsOffFilter", "Set to run while the lights are off: the sponge filter it drives flows only at night.")
				: LOCTEXT("AirModeOffFilter", "Set to stay off: the sponge filter it drives does not flow."))
			: bCostsPlants
			? LOCTEXT("AirModeAlwaysPlants", "Set to run all the time: the most oxygen, but by day it drives out the CO2 plants use. With plants in the tank, run it at night unless the fish need the oxygen by day.")
			: Pump.Mode == EAquariaAirPumpMode::Always
			? LOCTEXT("AirModeAlways", "Set to run all the time: the most oxygen, but by day it drives out the CO2 plants use.")
			: Pump.Mode == EAquariaAirPumpMode::LightsOff
				? LOCTEXT("AirModeLightsOff", "Set to run while the lights are off: oxygen at night, when plants use it too, and the CO2 left for them by day.")
				: LOCTEXT("AirModeOff", "Set to stay off.");
		Card.bDrivesFilter = bDrivesFilter;
		Card.Effect = bDrivesFilter
			? FText::Format(LOCTEXT("AirEffectFilter", "While it runs ({0} L/h) it drives the sponge filter, lifting about {1} L/h through it, and the surface trades gas about {2} faster."),
				Number(AirLph, 0), Number(GetAirDrivenFlowLph(Tank, Tuning, AirLph), 0), Percent(GetAirExchangeGain(Tank, Tuning, AirLph)))
			: FText::Format(LOCTEXT("AirEffect", "While it runs ({0} L/h) the surface trades gas about {1} faster: more oxygen, less CO2."),
				Number(AirLph, 0), Percent(GetAirExchangeGain(Tank, Tuning, AirLph)));
		Card.Power = FText::Format(LOCTEXT("AirPower", "{0} W · {1} kWh used"), Number(Pump.PowerW, 0), Number(Pump.EnergyUsedWh / 1000.0, 2));
		Card.Band = (bCostsPlants && !bDrivesFilter) || !Input.ItemsCrowdingAirStone.IsEmpty() || (bDrivesFilter && Pump.Mode != EAquariaAirPumpMode::Always)
			? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		Card.Band = Card.Wear.bWears || Pump.HasFailed() ? FAquariaWaterGuidance::Worst(Card.Band, Pump.HasFailed() ? EAquariaWaterBand::Danger : Card.Wear.Band) : Card.Band;
		if (Pump.HasFailed())
		{
			bAnyFailed = true;
			Warnings.Add(bDrivesFilter
				? FText::Format(LOCTEXT("WarnAirFailedFilter", "{0}'s diaphragm is worn through: it pushes no air, so the sponge filter it drives does not flow. Fit a new one."), Name)
				: FText::Format(LOCTEXT("WarnAirFailed", "{0}'s diaphragm is worn through: it pushes no air. Fit a new one."), Name));
		}
		else if (Pump.Condition < AquariaWear::ServiceSoonCondition && Pump.LifeHours > 0.0)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnAirWorn", "{0} is worn ({1} condition): fit a new diaphragm soon."), Name, Percent(Pump.Condition)));
		}
		if (&Pump == &Tank.AirPumps[0])
		{
			Card.Swaps = GetAirPumpSwaps(Pump, Tank, Tuning, Input.Catalog, Input.AirPumpFitProblems);
		}
		// Taking it out (M22).
		Card.RemoveTip = Tank.AirPumps.Num() > 1 ? LOCTEXT("RemoveAirPumpOne", "Take this air pump out, with no refund: the others keep running.")
			: bDrivesFilter ? LOCTEXT("RemoveAirPumpFilter", "Take the air pump out, with no refund: the sponge filter it drives stops, so nothing is filtered until you install another air pump or swap the filter.")
			: LOCTEXT("RemoveAirPump", "Take the air pump out, with no refund: the surface then trades gas only as the filter stirs it.");
		View.AirPumps.Add(MoveTemp(Card));
	}
	if (Tank.AirPumps.IsEmpty())
	{
		View.NoAirPumps = bDrivesFilter ? LOCTEXT("NoAirPumpsFilter", "No air pump: the sponge filter, which runs on one's air, does not flow.")
			: LOCTEXT("NoAirPumps", "No air pump: the surface trades gas only as the filter stirs it.");
	}
	if (bDrivesFilter)
	{
		const bool bAnyAlways = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode == EAquariaAirPumpMode::Always && Pump.GetEffectiveAirflowLph() > 0.0; });
		const bool bAnyNight = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode == EAquariaAirPumpMode::LightsOff && Pump.GetEffectiveAirflowLph() > 0.0; });
		const bool bAnyFailedOn = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode != EAquariaAirPumpMode::Off && Pump.HasFailed(); });
		if (Tank.AirPumps.IsEmpty())
		{
			Warnings.Add(LOCTEXT("WarnSpongeNoPump", "The sponge filter is driven by an air pump, and the tank has none: nothing is filtered. Install one below."));
		}
		else if (!bAnyAlways && !bAnyNight && bAnyFailedOn)
		{
			// Said on the worn pump's own warning.
		}
		else if (!bAnyAlways)
		{
			Warnings.Add(bAnyNight
				? LOCTEXT("WarnSpongeNight", "The air pump runs only at night, so the sponge filter filters only at night. Set it to run all the time.")
				: LOCTEXT("WarnSpongeOff", "The air pump is off, so the sponge filter it drives filters nothing. Set it to run all the time."));
		}
	}
	for (const FText& ItemName : Input.ItemsCrowdingAirStone)
	{
		Warnings.Add(FText::Format(LOCTEXT("WarnAirCrowded", "{0} stands against the air stone: move it at least {1} cm away, so the bubbles rise freely."),
			ItemName, Compact(AquariaAirPumpLayout::ClearanceCm, 1)));
	}

	// Automatic feeders (M15): when they feed, whether their portion suits the fish, and how long
	// their hopper lasts.
	const auto FromCatalogFeeder = [&Input](FName ModelId) -> const UAquariaFeederDefinition* { return Input.Catalog ? Input.Catalog->FindFeeder(ModelId) : nullptr; };
	const double RationMg = FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning);
	for (const FAquariaFeederState& Feeder : Tank.Feeders)
	{
		const UAquariaFeederDefinition* Model = FindDefinition<UAquariaFeederDefinition>(Input.FeederModels, Feeder.ModelId, FromCatalogFeeder);
		const FText Name = EquipmentName(Model, Feeder.ModelId);
		const double DailyMg = Feeder.GetDailyFoodMg();
		const double FoodMg = FMath::Max(Feeder.FoodInHopperMg, 0.0);
		const bool bFeeds = Feeder.bPowered && !Feeder.FeedingHours.IsEmpty() && Feeder.PortionMg > 0.0;
		const double DaysLeft = DailyMg > 0.0 ? FoodMg / DailyMg : 0.0;
		// A jammed drum (M16) drops nothing: its hopper and portion are not what is wrong.
		const bool bJammed = Feeder.HasFailed();
		const bool bEmpty = bFeeds && !(FoodMg > 0.0);
		const bool bLow = bFeeds && !bJammed && !bEmpty && DaysLeft < LowHopperDays;
		const bool bOverfeeds = bFeeds && !bJammed && RationMg > 0.0 && DailyMg > OverfeedingShare * RationMg;
		FAquariaFeederView Card;
		Card.FeederId = Feeder.FeederId;
		Card.ModelId = Feeder.ModelId;
		Card.Title = Name;
		Card.Notes = Model ? Model->CareNotes : FText::GetEmpty();
		Card.bPowered = Feeder.bPowered;
		Card.Wear = AquariaWearView::ForFeeder(Feeder);
		AquariaWearView::ApplyServicePrice(Card.Wear, Model ? Model->ServiceCoins : 0.0, Input.Economy);
		if (!Feeder.bPowered)
		{
			Card.Status = bJammed ? LOCTEXT("FeederStatusOffJammed", "Switched off, and its drum is jammed: clean it before you switch it on.")
				: LOCTEXT("FeederStatusOff", "Switched off: it does not feed.");
		}
		else if (bJammed)
		{
			Card.Status = LOCTEXT("FeederStatusJammed", "Drum jammed: it misses its feedings until you clean it.");
		}
		else if (Feeder.FeedingHours.IsEmpty())
		{
			Card.Status = LOCTEXT("FeederStatusNoTimes", "No feeding times set: it does not feed.");
		}
		else if (bEmpty)
		{
			Card.Status = LOCTEXT("FeederStatusEmpty", "Hopper empty: it misses its feedings until you refill it.");
		}
		else
		{
			const FText Next = ClockTime(Feeder.GetNextFeedingHour(HourOfDay));
			Card.Status = FoodMg < Feeder.PortionMg
				? FText::Format(LOCTEXT("FeederStatusLast", "Next feeding at {0}: only {1} left in the hopper."), Next, FoodText(FoodMg))
				: FText::Format(LOCTEXT("FeederStatusNext", "Next feeding at {0}: {1}."), Next, FoodText(Feeder.PortionMg));
		}
		for (int32 Index = 0; Index < Feeder.FeedingHours.Num(); ++Index)
		{
			FAquariaFeedingTimeView Time;
			Time.Hour = Feeder.FeedingHours[Index];
			Time.Time = ClockTime(Time.Hour);
			Time.bCanMoveEarlier = !MoveFeedingHour(Feeder.FeedingHours, Index, -FeedingStepHours, Feeder.MaxFeedingsPerDay).IsEmpty();
			Time.bCanMoveLater = !MoveFeedingHour(Feeder.FeedingHours, Index, FeedingStepHours, Feeder.MaxFeedingsPerDay).IsEmpty();
			Card.Times.Add(MoveTemp(Time));
		}
		Card.Schedule = Feeder.FeedingHours.IsEmpty()
			? FText::Format(LOCTEXT("FeederNoTimes", "No feeding times set (it gives up to {0} a day)."), Feeder.MaxFeedingsPerDay)
			: FText::Format(LOCTEXT("FeederTimes", "Feeds at {0}: {1} of at most {2} feedings a day."), TimesText(Feeder.FeedingHours), Feeder.FeedingHours.Num(), Feeder.MaxFeedingsPerDay);
		Card.bCanAddFeeding = FindFeedingToAdd(Feeder.FeedingHours, Feeder.MaxFeedingsPerDay, Card.AddHour);
		Card.PortionMg = Feeder.PortionMg;
		Card.RaisedPortionMg = StepPortion(Feeder.PortionMg, 1, Feeder.MinPortionMg, Feeder.MaxPortionMg);
		Card.LoweredPortionMg = StepPortion(Feeder.PortionMg, -1, Feeder.MinPortionMg, Feeder.MaxPortionMg);
		Card.bCanRaisePortion = Card.RaisedPortionMg > Feeder.PortionMg + UE_KINDA_SMALL_NUMBER;
		Card.bCanLowerPortion = Card.LoweredPortionMg < Feeder.PortionMg - UE_KINDA_SMALL_NUMBER;
		Card.Portion = Feeder.FeedingHours.IsEmpty()
			? FText::Format(LOCTEXT("FeederPortionOnly", "{0} a feeding."), FoodText(Feeder.PortionMg))
			: !(RationMg > 0.0)
			? FText::Format(LOCTEXT("FeederPortionNoFish", "{0} a feeding, {1} a day, and there are no fish to eat it: it rots to ammonia, which grows the filter's bacteria while the tank cycles (about {2} a day is enough)."),
				FoodText(Feeder.PortionMg), FoodText(DailyMg), FoodText(Tuning.CyclingFoodMgPerDay))
			: FText::Format(LOCTEXT("FeederPortion", "{0} a feeding, {1} a day: about {2} of what the fish eat in a day ({3})."),
				FoodText(Feeder.PortionMg), FoodText(DailyMg), Percent(DailyMg / RationMg), FoodText(RationMg));
		Card.HopperFill = Feeder.HopperCapacityMg > 0.0 ? FMath::Clamp(FoodMg / Feeder.HopperCapacityMg, 0.0, 1.0) : 0.0;
		Card.bCanRefill = FoodMg < Feeder.HopperCapacityMg;
		// The food a refill adds is paid for (M18).
		const double MissingMg = FMath::Max(Feeder.HopperCapacityMg - FoodMg, 0.0);
		Card.RefillPrice = AquariaPriceView::Make(Input.Catalog ? Input.Catalog->GetRefillCoins(MissingMg) : 0.0, Input.Economy);
		Card.RefillLabel = AquariaPriceView::WithPrice(LOCTEXT("Refill", "Refill"), Card.RefillPrice);
		Card.RefillTip = AquariaPriceView::TipWithPrice(Card.bCanRefill
			? FText::Format(LOCTEXT("RefillTip", "Fill the hopper: {0} of food."), FoodText(MissingMg))
			: LOCTEXT("RefillTipFull", "The hopper is full."), Card.RefillPrice, Input.Economy);
		Card.Hopper = DailyMg > 0.0
			? FText::Format(LOCTEXT("FeederHopperDays", "Hopper: {0} of {1}, about {2} at this schedule."), FoodText(FoodMg), FoodText(Feeder.HopperCapacityMg),
				DaysLeft < 1.0 ? FText::Format(LOCTEXT("FeederFeedingsLeft", "{0} {0}|plural(one=feeding,other=feedings)"), FMath::FloorToInt32(FoodMg / FMath::Max(Feeder.PortionMg, UE_SMALL_NUMBER) + 0.999))
					: FText::Format(LOCTEXT("FeederDaysLeft", "{0} {0}|plural(one=day,other=days)"), FMath::FloorToInt32(DaysLeft)))
			: FText::Format(LOCTEXT("FeederHopper", "Hopper: {0} of {1}."), FoodText(FoodMg), FoodText(Feeder.HopperCapacityMg));
		Card.Record = Feeder.FeedingsMissed > 0
			? FText::Format(LOCTEXT("FeederRecordMissed", "Given {0} {0}|plural(one=feeding,other=feedings) ({1}); missed {2}."),
				Feeder.FeedingsGiven, FoodText(Feeder.FoodDispensedMg), Feeder.FeedingsMissed)
			: FText::Format(LOCTEXT("FeederRecord", "Given {0} {0}|plural(one=feeding,other=feedings) ({1})."), Feeder.FeedingsGiven, FoodText(Feeder.FoodDispensedMg));
		Card.Band = bEmpty || bLow || bOverfeeds ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		Card.Band = Card.Wear.bWears || bJammed ? FAquariaWaterGuidance::Worst(Card.Band, bJammed ? EAquariaWaterBand::Danger : Card.Wear.Band) : Card.Band;
		if (&Feeder == &Tank.Feeders[0])
		{
			Card.Swaps = GetFeederSwaps(Feeder, Tank, Input.Catalog, Input.FeederFitProblems);
		}
		// Taking it out (M22): the food in its hopper goes with it.
		Card.RemoveTip = FoodMg > 0.0
			? FText::Format(LOCTEXT("RemoveFeeder", "Take the feeder out, with no refund: the {0} of food in its hopper goes with it. Feed the fish by hand."), FoodText(FoodMg))
			: LOCTEXT("RemoveFeederEmpty", "Take the feeder out, with no refund. Feed the fish by hand.");
		View.Feeders.Add(MoveTemp(Card));
		if (bJammed)
		{
			bAnyFailed = true;
			Warnings.Add(Feeder.bPowered
				? FText::Format(LOCTEXT("WarnFeederJammed", "{0}'s drum has jammed: it misses its feedings. Clean the drum, or feed by hand."), Name)
				: FText::Format(LOCTEXT("WarnFeederJammedOff", "{0}'s drum has jammed: clean it before you switch the feeder on."), Name));
		}
		else if (Feeder.bPowered && Feeder.LifeFeedings > 0 && Feeder.Condition < AquariaWear::ServiceSoonCondition && !Feeder.FeedingHours.IsEmpty())
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnFeederWorn", "{0}'s drum is worn ({1} condition): clean it soon, before it jams."), Name, Percent(Feeder.Condition)));
		}
		if (bEmpty && !bJammed)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnFeederEmpty", "{0}'s hopper is empty: it misses its feedings. Refill it."), Name));
		}
		else if (bFeeds && !bJammed && DaysLeft < 1.0)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnFeederLow", "{0}'s hopper holds less than a day of food: refill it."), Name));
		}
		if (bOverfeeds)
		{
			Warnings.Add(FText::Format(LOCTEXT("WarnFeederOverfeeds", "{0} drops {1} a day, more than the fish eat ({2}): what they leave rots in the water. Lower its portion or remove a feeding."),
				Name, FoodText(DailyMg), FoodText(RationMg)));
		}
	}

	if (Tank.Feeders.IsEmpty())
	{
		View.NoFeeders = LOCTEXT("NoFeeders", "No automatic feeder: you feed the fish by hand.");
	}

	// What can be installed for a kind the tank has none of (M22).
	View.HeaterInstalls = GetHeaterInstalls(Tank, Tuning, Input.Catalog, Input.HeaterFitProblems);
	View.LightInstalls = GetLightInstalls(Tank, Input.Catalog, Input.LightFitProblems);
	View.AirPumpInstalls = GetAirPumpInstalls(Tank, Tuning, Input.Catalog, Input.AirPumpFitProblems);
	View.FeederInstalls = GetFeederInstalls(Tank, Input.Catalog, Input.FeederFitProblems);

	// What each swap and install costs (M18, M22).
	const UAquariaEquipmentCatalog* Catalog = Input.Catalog;
	PriceSwaps(View.HeaterInstalls, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindHeater(Id) : nullptr; }, Input);
	PriceSwaps(View.LightInstalls, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindLight(Id) : nullptr; }, Input);
	PriceSwaps(View.AirPumpInstalls, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindAirPump(Id) : nullptr; }, Input);
	PriceSwaps(View.FeederInstalls, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindFeeder(Id) : nullptr; }, Input);
	for (FAquariaHeaterView& Card : View.Heaters)
	{
		PriceSwaps(Card.Swaps, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindHeater(Id) : nullptr; }, Input);
	}
	for (FAquariaLightView& Card : View.Lights)
	{
		PriceSwaps(Card.Swaps, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindLight(Id) : nullptr; }, Input);
	}
	for (FAquariaAirPumpView& Card : View.AirPumps)
	{
		PriceSwaps(Card.Swaps, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindAirPump(Id) : nullptr; }, Input);
	}
	for (FAquariaFeederView& Card : View.Feeders)
	{
		PriceSwaps(Card.Swaps, [Catalog](FName Id) -> const UAquariaEquipmentDefinition* { return Catalog ? Catalog->FindFeeder(Id) : nullptr; }, Input);
	}

	View.Warnings = MoveTemp(Warnings);
	View.Band = bAnyFailed ? EAquariaWaterBand::Danger : View.Warnings.IsEmpty() ? EAquariaWaterBand::Safe : EAquariaWaterBand::Caution;
	return View;
}

void AquariaEquipmentView::ExplainTemperature(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double SafeMinC, double SafeMaxC, EAquariaWaterBand Band,
	FText& OutExplanation, FText& OutAction)
{
	using namespace AquariaEquipmentViewImpl;

	const FAquariaRoomClimate& Room = Tank.Room;
	const double WaterC = Tank.Water.TemperatureC;
	const FAquariaHeaterState* Lead = LeadHeater(Tank);
	const double PowerW = PoweredHeaterW(Tank);
	// The heater is worn out (M16): it fails off, so switching it on would not help.
	const bool bLeadFailed = Lead && Lead->HasFailed();
	OutAction = FText::GetEmpty();
	if (!(Tank.HeatLossWPerK > 0.0))
	{
		OutExplanation = LOCTEXT("ExplainFixed", "Each species tolerates a temperature range. This tank's temperature is held fixed.");
		if (Band == EAquariaWaterBand::Caution || Band == EAquariaWaterBand::Danger)
		{
			OutAction = LOCTEXT("ActionFixed", "Keep species that suit this temperature.");
		}
		return;
	}

	const FText RoomNow = Degrees(FAquariaTankSimulator::GetRoomTemperatureC(Tank));
	if (!Lead)
	{
		OutExplanation = FText::Format(LOCTEXT("ExplainNoHeater", "Each species tolerates a temperature range. With no heater the water slowly follows the room ({0} now, {1} to {2} over the day)."),
			RoomNow, Compact(Room.GetColdestC(), 1), Degrees(Room.GetWarmestC()));
	}
	else if (PowerW <= 0.0)
	{
		OutExplanation = bLeadFailed
			? FText::Format(LOCTEXT("ExplainHeaterFailed", "Each species tolerates a temperature range. The heater has failed (its thermostat wore out), so the water slowly drifts toward the room ({0} now)."), RoomNow)
			: FText::Format(LOCTEXT("ExplainHeaterOff", "Each species tolerates a temperature range. The heater is switched off, so the water slowly drifts toward the room ({0} now)."), RoomNow);
	}
	else
	{
		OutExplanation = FText::Format(LOCTEXT("ExplainHeater", "Each species tolerates a temperature range. The heater holds the water near {0}; the room ({1} now) draws warmth out of it, and the water follows changes slowly."),
			Degrees(Lead->SetpointC), RoomNow);
	}
	if (Band != EAquariaWaterBand::Caution && Band != EAquariaWaterBand::Danger)
	{
		return;
	}

	const bool bShared = SafeMinC <= SafeMaxC;
	FText Action;
	if (!bShared)
	{
		Action = LOCTEXT("ActionNoShared", "No temperature suits every fish here: keep species that suit the same temperatures.");
	}
	else if (WaterC < SafeMinC)
	{
		// Too cold: no heater, a heater switched off, set too low, too weak, or still warming.
		const FAquariaHeatNeed Need = Lead ? GetHeatNeed(Tank, Tuning, Lead->SetpointC, PowerW) : FAquariaHeatNeed();
		if (!Lead)
		{
			Action = LOCTEXT("ActionNoHeater", "This tank has no heater: keep species that suit the room's temperature.");
		}
		else if (PowerW <= 0.0)
		{
			Action = !bLeadFailed ? LOCTEXT("ActionSwitchOn", "Switch the heater on (Equipment panel).")
				: Lead->bPowered ? LOCTEXT("ActionReplaceFailed", "Replace the failed heater (Equipment panel).")
				: LOCTEXT("ActionReplaceFailedOff", "Replace the failed heater and switch it on (Equipment panel).");
		}
		else if (Lead->SetpointC < SafeMinC)
		{
			Action = FText::Format(LOCTEXT("ActionRaise", "Turn the heater up to between {0} and {1} (Equipment panel)."), Compact(SafeMinC, 1), Degrees(SafeMaxC));
		}
		else if (Need.ColdestW > PowerW)
		{
			Action = LOCTEXT("ActionStronger", "The heater is too weak for this tank in this room: swap it for a stronger one (Equipment panel).");
		}
		else
		{
			Action = FText::Format(LOCTEXT("ActionWarming", "The heater is warming the water toward {0}; that takes some hours."), Degrees(Lead->SetpointC));
		}
	}
	else if (WaterC > SafeMaxC)
	{
		// Too warm: set too high, or the room (a heater cannot cool), or still cooling.
		const double WarmC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Room.GetWarmestC(), 0.0);
		if (Lead && PowerW > 0.0 && Lead->SetpointC > SafeMaxC)
		{
			Action = FText::Format(LOCTEXT("ActionLower", "Turn the heater down to between {0} and {1} (Equipment panel)."), Compact(SafeMinC, 1), Degrees(SafeMaxC));
		}
		else if (WarmC > SafeMaxC)
		{
			Action = LOCTEXT("ActionRoomWarm", "The room warms the water, and a heater cannot cool it: keep species that suit this temperature.");
		}
		else if (Lead && PowerW > 0.0)
		{
			Action = LOCTEXT("ActionCooling", "The water is cooling toward the setpoint; that takes some hours.");
		}
		else if (Lead && Lead->SetpointC > SafeMaxC)
		{
			Action = FText::Format(LOCTEXT("ActionCoolingOffHigh", "The water is cooling toward the room; that takes some hours. Before switching the heater on again, turn it down to between {0} and {1} (Equipment panel)."),
				Compact(SafeMinC, 1), Degrees(SafeMaxC));
		}
		else
		{
			Action = LOCTEXT("ActionCoolingRoom", "The water is cooling toward the room; that takes some hours.");
		}
	}
	else
	{
		Action = LOCTEXT("ActionKeep", "Keep species that suit this temperature.");
	}
	OutAction = Band == EAquariaWaterBand::Danger
		? FText::Format(LOCTEXT("ActionDanger", "This temperature is harmful to some fish here. {0}"), Action)
		: Action;
}

#undef LOCTEXT_NAMESPACE
