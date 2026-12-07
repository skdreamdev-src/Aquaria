#include "Save/AquariaSaveCodec.h"

#include "AquariaCarbonate.h"
#include "AquariaEconomy.h"
#include "AquariaObjectives.h"
#include "AquariaSimUnits.h"
#include "AquariaStateValidation.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Room/AquariaRoomLayout.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace AquariaSaveCodecImpl
{
	// -----------------------------------------------------------------------------------------
	// Writing

	FString IdText(const FGuid& Id)
	{
		return Id.ToString(EGuidFormats::DigitsWithHyphensLower);
	}

	const TCHAR* ProcessText(EAquariaFilterProcess Process)
	{
		switch (Process)
		{
		case EAquariaFilterProcess::Mechanical: return TEXT("mechanical");
		case EAquariaFilterProcess::Biological: return TEXT("biological");
		case EAquariaFilterProcess::Chemical: return TEXT("chemical");
		}
		return TEXT("unknown");
	}

	bool ParseProcess(const FString& Text, EAquariaFilterProcess& OutProcess)
	{
		for (const EAquariaFilterProcess Process : { EAquariaFilterProcess::Mechanical, EAquariaFilterProcess::Biological, EAquariaFilterProcess::Chemical })
		{
			if (Text == ProcessText(Process))
			{
				OutProcess = Process;
				return true;
			}
		}
		return false;
	}

	const TCHAR* ChemicalTargetText(EAquariaChemicalTarget Target)
	{
		switch (Target)
		{
		case EAquariaChemicalTarget::None: return TEXT("none");
		case EAquariaChemicalTarget::DissolvedOrganics: return TEXT("dissolved_organics");
		case EAquariaChemicalTarget::Ammonia: return TEXT("ammonia");
		}
		return TEXT("unknown");
	}

	bool ParseChemicalTarget(const FString& Text, EAquariaChemicalTarget& OutTarget)
	{
		for (const EAquariaChemicalTarget Target : { EAquariaChemicalTarget::None, EAquariaChemicalTarget::DissolvedOrganics, EAquariaChemicalTarget::Ammonia })
		{
			if (Text == ChemicalTargetText(Target))
			{
				OutTarget = Target;
				return true;
			}
		}
		return false;
	}

	const TCHAR* StressorText(EAquariaStressor Stressor)
	{
		switch (Stressor)
		{
		case EAquariaStressor::None: return TEXT("none");
		case EAquariaStressor::Ammonia: return TEXT("ammonia");
		case EAquariaStressor::Nitrite: return TEXT("nitrite");
		case EAquariaStressor::Nitrate: return TEXT("nitrate");
		case EAquariaStressor::Oxygen: return TEXT("oxygen");
		case EAquariaStressor::Temperature: return TEXT("temperature");
		case EAquariaStressor::Ph: return TEXT("ph");
		case EAquariaStressor::Hunger: return TEXT("hunger");
		case EAquariaStressor::Group: return TEXT("group");
		case EAquariaStressor::Tankmates: return TEXT("tankmates");
		}
		return TEXT("unknown");
	}

	bool ParseStressor(const FString& Text, EAquariaStressor& OutStressor)
	{
		for (uint8 Value = 0; Value <= static_cast<uint8>(EAquariaStressor::Tankmates); ++Value)
		{
			const EAquariaStressor Stressor = static_cast<EAquariaStressor>(Value);
			if (Text == StressorText(Stressor))
			{
				OutStressor = Stressor;
				return true;
			}
		}
		return false;
	}

	const TCHAR* AirPumpModeText(EAquariaAirPumpMode Mode)
	{
		switch (Mode)
		{
		case EAquariaAirPumpMode::Off: return TEXT("off");
		case EAquariaAirPumpMode::Always: return TEXT("always");
		case EAquariaAirPumpMode::LightsOff: return TEXT("lights_off");
		}
		return TEXT("unknown");
	}

	bool ParseAirPumpMode(const FString& Text, EAquariaAirPumpMode& OutMode)
	{
		for (const EAquariaAirPumpMode Mode : { EAquariaAirPumpMode::Off, EAquariaAirPumpMode::Always, EAquariaAirPumpMode::LightsOff })
		{
			if (Text == AirPumpModeText(Mode))
			{
				OutMode = Mode;
				return true;
			}
		}
		return false;
	}

	TSharedRef<FJsonObject> WriteRange(const FAquariaToleranceRange& Range)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("min"), Range.Min);
		Json->SetNumberField(TEXT("max"), Range.Max);
		Json->SetNumberField(TEXT("preferred"), Range.Preferred);
		return Json;
	}

	TSharedPtr<FJsonValue> ObjectValue(const TSharedRef<FJsonObject>& Object)
	{
		return MakeShared<FJsonValueObject>(Object);
	}

	// The economy (M17).
	const TCHAR* TransactionWord(EAquariaTransactionKind Kind)
	{
		switch (Kind)
		{
		case EAquariaTransactionKind::Purchase: return TEXT("purchase");
		case EAquariaTransactionKind::Service: return TEXT("service");
		case EAquariaTransactionKind::Supplies: return TEXT("supplies");
		case EAquariaTransactionKind::Reward: return TEXT("reward");
		default: return TEXT("income");
		}
	}

	bool TransactionFromWord(const FString& Word, EAquariaTransactionKind& OutKind)
	{
		for (const EAquariaTransactionKind Kind : { EAquariaTransactionKind::Income, EAquariaTransactionKind::Purchase, EAquariaTransactionKind::Service,
			EAquariaTransactionKind::Supplies, EAquariaTransactionKind::Reward })
		{
			if (Word == TransactionWord(Kind))
			{
				OutKind = Kind;
				return true;
			}
		}
		return false;
	}

	TSharedRef<FJsonObject> WriteCareTally(const FAquariaCareTally& Tally)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("day"), Tally.Day);
		Json->SetNumberField(TEXT("sampled_seconds"), Tally.SampledSeconds);
		Json->SetNumberField(TEXT("stocked_seconds"), Tally.StockedSeconds);
		Json->SetNumberField(TEXT("water_score_seconds"), Tally.WaterScoreSeconds);
		Json->SetNumberField(TEXT("fish_score_seconds"), Tally.FishScoreSeconds);
		Json->SetNumberField(TEXT("deaths"), Tally.Deaths);
		return Json;
	}

	TSharedRef<FJsonObject> WriteCareDay(const FAquariaCareDay& Day)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("tank_id"), IdText(Day.TankId));
		Json->SetNumberField(TEXT("day"), Day.Day);
		Json->SetNumberField(TEXT("sampled_seconds"), Day.SampledSeconds);
		Json->SetNumberField(TEXT("stocked_seconds"), Day.StockedSeconds);
		Json->SetNumberField(TEXT("water_score"), Day.WaterScore);
		Json->SetNumberField(TEXT("fish_score"), Day.FishScore);
		Json->SetNumberField(TEXT("deaths"), Day.Deaths);
		Json->SetNumberField(TEXT("care"), Day.Care);
		Json->SetNumberField(TEXT("reputation_factor"), Day.ReputationFactor);
		Json->SetNumberField(TEXT("income"), Day.Income);
		return Json;
	}

	TSharedRef<FJsonObject> WriteEconomy(const FAquariaEconomyState& Economy)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("funds"), Economy.Funds);
		Json->SetNumberField(TEXT("reputation"), Economy.Reputation);
		TArray<TSharedPtr<FJsonValue>> History;
		for (const FAquariaCareDay& Day : Economy.History)
		{
			History.Add(ObjectValue(WriteCareDay(Day)));
		}
		Json->SetArrayField(TEXT("history"), MoveTemp(History));
		TArray<TSharedPtr<FJsonValue>> Transactions;
		for (const FAquariaTransaction& Transaction : Economy.Transactions)
		{
			TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetNumberField(TEXT("sim_seconds"), Transaction.SimSeconds);
			Item->SetNumberField(TEXT("day"), Transaction.Day);
			Item->SetStringField(TEXT("kind"), TransactionWord(Transaction.Kind));
			Item->SetNumberField(TEXT("amount"), Transaction.Amount);
			// A transaction for no tank (the player's own) has no id: an empty string.
			Item->SetStringField(TEXT("tank_id"), Transaction.TankId.IsValid() ? IdText(Transaction.TankId) : FString());
			Item->SetStringField(TEXT("label"), Transaction.Label);
			Transactions.Add(ObjectValue(Item));
		}
		Json->SetArrayField(TEXT("transactions"), MoveTemp(Transactions));
		return Json;
	}

	TSharedRef<FJsonObject> WriteProgression(const FAquariaProgressionState& Progression)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> Completed;
		for (const FAquariaObjectiveCompletion& Entry : Progression.Completed)
		{
			TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("objective_id"), Entry.ObjectiveId.ToString());
			Item->SetStringField(TEXT("tank_id"), IdText(Entry.TankId));
			Item->SetNumberField(TEXT("sim_seconds"), Entry.SimSeconds);
			Item->SetNumberField(TEXT("day"), Entry.Day);
			Item->SetNumberField(TEXT("reward_coins"), Entry.RewardCoins);
			Item->SetNumberField(TEXT("reward_reputation"), Entry.RewardReputation);
			Completed.Add(ObjectValue(Item));
		}
		Json->SetArrayField(TEXT("completed"), MoveTemp(Completed));
		Json->SetNumberField(TEXT("peak_reputation"), Progression.PeakReputation);
		return Json;
	}

	TArray<TSharedPtr<FJsonValue>> WriteStreaks(const TArray<FAquariaObjectiveStreak>& Streaks)
	{
		TArray<TSharedPtr<FJsonValue>> Items;
		for (const FAquariaObjectiveStreak& Streak : Streaks)
		{
			TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("objective_id"), Streak.ObjectiveId.ToString());
			Item->SetNumberField(TEXT("held_seconds"), Streak.HeldSeconds);
			// No clogged filter watched: an empty string.
			Item->SetStringField(TEXT("clog_filter_id"), Streak.ClogFilterId.IsValid() ? IdText(Streak.ClogFilterId) : FString());
			Item->SetNumberField(TEXT("days_in_row"), Streak.DaysInRow);
			Items.Add(ObjectValue(Item));
		}
		return Items;
	}

	TSharedRef<FJsonObject> WriteWater(const FAquariaWaterState& Water)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("volume_l"), Water.VolumeL);
		Json->SetNumberField(TEXT("temperature_c"), Water.TemperatureC);
		Json->SetNumberField(TEXT("ph"), Water.Ph);
		Json->SetNumberField(TEXT("alkalinity_mg_caco3"), Water.AlkalinityMgCaCO3);
		Json->SetNumberField(TEXT("inorganic_carbon_mg_co2"), Water.InorganicCarbonMgCO2);
		Json->SetNumberField(TEXT("ammonia_mg_n"), Water.AmmoniaMgN);
		Json->SetNumberField(TEXT("nitrite_mg_n"), Water.NitriteMgN);
		Json->SetNumberField(TEXT("nitrate_mg_n"), Water.NitrateMgN);
		Json->SetNumberField(TEXT("dissolved_oxygen_mg"), Water.DissolvedOxygenMg);
		Json->SetNumberField(TEXT("suspended_degradable_mg"), Water.SuspendedDegradableMg);
		Json->SetNumberField(TEXT("suspended_inert_mg"), Water.SuspendedInertMg);
		Json->SetNumberField(TEXT("suspended_organic_n_mg_n"), Water.SuspendedOrganicNMgN);
		Json->SetNumberField(TEXT("suspended_algae_mg"), Water.SuspendedAlgaeMg);
		Json->SetNumberField(TEXT("suspended_algae_n_mg_n"), Water.SuspendedAlgaeNMgN);
		Json->SetNumberField(TEXT("dissolved_organics_mg"), Water.DissolvedOrganicsMg);
		return Json;
	}

	TSharedRef<FJsonObject> WriteLedger(const FAquariaNitrogenLedger& Ledger)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("added_as_food_mg_n"), Ledger.AddedAsFoodMgN);
		Json->SetNumberField(TEXT("basal_excretion_mg_n"), Ledger.BasalExcretionMgN);
		Json->SetNumberField(TEXT("added_by_source_water_mg_n"), Ledger.AddedBySourceWaterMgN);
		Json->SetNumberField(TEXT("retained_by_fish_mg_n"), Ledger.RetainedByFishMgN);
		Json->SetNumberField(TEXT("removed_by_water_change_mg_n"), Ledger.RemovedByWaterChangeMgN);
		Json->SetNumberField(TEXT("removed_by_maintenance_mg_n"), Ledger.RemovedByMaintenanceMgN);
		Json->SetNumberField(TEXT("sanitize_correction_mg_n"), Ledger.SanitizeCorrectionMgN);
		Json->SetNumberField(TEXT("added_with_plants_mg_n"), Ledger.AddedWithPlantsMgN);
		Json->SetNumberField(TEXT("removed_with_plants_mg_n"), Ledger.RemovedWithPlantsMgN);
		Json->SetNumberField(TEXT("removed_by_trimming_mg_n"), Ledger.RemovedByTrimmingMgN);
		Json->SetNumberField(TEXT("added_by_dead_fish_mg_n"), Ledger.AddedByDeadFishMgN);
		Json->SetNumberField(TEXT("removed_with_dead_fish_mg_n"), Ledger.RemovedWithDeadFishMgN);
		return Json;
	}

	TSharedRef<FJsonObject> WritePlant(const FAquariaPlantState& Plant)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("item_id"), IdText(Plant.ItemId));
		Json->SetNumberField(TEXT("full_dry_mass_mg"), Plant.FullDryMassMg);
		Json->SetNumberField(TEXT("dry_mass_mg"), Plant.DryMassMg);
		Json->SetNumberField(TEXT("nitrogen_mg_n"), Plant.NitrogenMgN);
		Json->SetNumberField(TEXT("planted_at_sim_seconds"), Plant.PlantedAtSimSeconds);
		TSharedRef<FJsonObject> Spec = MakeShared<FJsonObject>();
		Spec->SetNumberField(TEXT("full_dry_mass_mg"), Plant.Spec.FullDryMassMg);
		Spec->SetNumberField(TEXT("max_growth_per_day"), Plant.Spec.MaxGrowthPerDay);
		Spec->SetNumberField(TEXT("light_half_saturation"), Plant.Spec.LightHalfSaturation);
		Spec->SetNumberField(TEXT("nitrogen_fraction"), Plant.Spec.NitrogenFraction);
		Spec->SetNumberField(TEXT("min_temperature_c"), Plant.Spec.MinTemperatureC);
		Spec->SetNumberField(TEXT("max_temperature_c"), Plant.Spec.MaxTemperatureC);
		Json->SetObjectField(TEXT("spec"), Spec);
		return Json;
	}

	TSharedRef<FJsonObject> WriteFish(const FAquariaFishState& Fish)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("fish_id"), IdText(Fish.FishId));
		Json->SetStringField(TEXT("species_id"), Fish.SpeciesId.ToString());
		Json->SetNumberField(TEXT("body_mass_g"), Fish.BodyMassG);
		Json->SetNumberField(TEXT("hunger"), Fish.Hunger);
		Json->SetNumberField(TEXT("pending_excretion_mg_n"), Fish.PendingExcretionMgN);
		Json->SetNumberField(TEXT("stress"), Fish.Stress);
		Json->SetNumberField(TEXT("health"), Fish.Health);
		Json->SetStringField(TEXT("harm_cause"), StressorText(Fish.HarmCause));
		return Json;
	}

	TSharedRef<FJsonObject> WriteDeadFish(const FAquariaDeadFish& Dead)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("fish_id"), IdText(Dead.FishId));
		Json->SetStringField(TEXT("species_id"), Dead.SpeciesId.ToString());
		Json->SetNumberField(TEXT("body_mass_g"), Dead.BodyMassG);
		Json->SetNumberField(TEXT("remaining_mg"), Dead.RemainingMg);
		Json->SetNumberField(TEXT("nitrogen_mg_n"), Dead.NitrogenMgN);
		Json->SetNumberField(TEXT("died_at_sim_seconds"), Dead.DiedAtSimSeconds);
		Json->SetStringField(TEXT("cause"), StressorText(Dead.Cause));
		return Json;
	}

	TSharedRef<FJsonObject> WriteSpecies(const FAquariaTankSpecies& Entry)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("species_id"), Entry.SpeciesId.ToString());
		Json->SetNumberField(TEXT("adult_body_mass_g"), Entry.Sim.AdultBodyMassG);
		Json->SetObjectField(TEXT("temperature_c"), WriteRange(Entry.Sim.TemperatureC));
		Json->SetObjectField(TEXT("ph"), WriteRange(Entry.Sim.Ph));
		Json->SetNumberField(TEXT("social_group_minimum"), Entry.SocialGroupMinimum);
		Json->SetNumberField(TEXT("adult_length_cm"), Entry.AdultLengthCm);
		Json->SetNumberField(TEXT("aggression"), Entry.Aggression);
		return Json;
	}

	TSharedRef<FJsonObject> WriteMedium(const FAquariaMediaSlotState& Slot)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("slot_id"), IdText(Slot.SlotId));
		Json->SetStringField(TEXT("media_id"), Slot.MediaId.ToString());
		Json->SetStringField(TEXT("process"), ProcessText(Slot.Process));
		Json->SetNumberField(TEXT("debris_capacity_mg"), Slot.DebrisCapacityMg);
		Json->SetNumberField(TEXT("capture_efficiency"), Slot.CaptureEfficiency);
		Json->SetNumberField(TEXT("bio_capacity_mg_n_per_day"), Slot.BioCapacityMgNPerDay);
		Json->SetStringField(TEXT("chemical_target"), ChemicalTargetText(Slot.ChemicalTarget));
		Json->SetNumberField(TEXT("chemical_capacity"), Slot.ChemicalCapacity);
		Json->SetNumberField(TEXT("chemical_efficiency"), Slot.ChemicalEfficiency);
		Json->SetNumberField(TEXT("chemical_load"), Slot.ChemicalLoad);
		Json->SetNumberField(TEXT("debris_degradable_mg"), Slot.DebrisDegradableMg);
		Json->SetNumberField(TEXT("debris_inert_mg"), Slot.DebrisInertMg);
		Json->SetNumberField(TEXT("debris_organic_n_mg_n"), Slot.DebrisOrganicNMgN);
		Json->SetNumberField(TEXT("aob_maturity"), Slot.AobMaturity);
		Json->SetNumberField(TEXT("nob_maturity"), Slot.NobMaturity);
		Json->SetNumberField(TEXT("installed_at_sim_seconds"), Slot.InstalledAtSimSeconds);
		return Json;
	}

	TSharedRef<FJsonObject> WriteFilter(const FAquariaFilterState& Filter)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("filter_id"), IdText(Filter.FilterId));
		Json->SetStringField(TEXT("model_id"), Filter.ModelId.ToString());
		Json->SetNumberField(TEXT("nominal_flow_lph"), Filter.NominalFlowLph);
		Json->SetNumberField(TEXT("power_w"), Filter.PowerW);
		Json->SetNumberField(TEXT("rated_tank_volume_l"), Filter.RatedTankVolumeL);
		Json->SetNumberField(TEXT("media_resistance_factor"), Filter.MediaResistanceFactor);
		Json->SetBoolField(TEXT("powered"), Filter.bPowered);
		Json->SetNumberField(TEXT("pump_condition"), Filter.PumpCondition);
		Json->SetNumberField(TEXT("current_flow_lph"), Filter.CurrentFlowLph);
		Json->SetNumberField(TEXT("energy_used_wh"), Filter.EnergyUsedWh);
		Json->SetNumberField(TEXT("surface_agitation"), Filter.SurfaceAgitation);
		Json->SetNumberField(TEXT("air_lift_water_per_air"), Filter.AirLiftWaterPerAir);
		Json->SetNumberField(TEXT("driving_air_lph"), Filter.DrivingAirLph);
		Json->SetNumberField(TEXT("pump_life_hours"), Filter.PumpLifeHours);
		TArray<TSharedPtr<FJsonValue>> Media;
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Media.Add(ObjectValue(WriteMedium(Slot)));
		}
		Json->SetArrayField(TEXT("media"), MoveTemp(Media));
		return Json;
	}

	TSharedRef<FJsonObject> WriteHeater(const FAquariaHeaterState& Heater)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("heater_id"), IdText(Heater.HeaterId));
		Json->SetStringField(TEXT("model_id"), Heater.ModelId.ToString());
		Json->SetNumberField(TEXT("power_w"), Heater.PowerW);
		Json->SetNumberField(TEXT("min_setpoint_c"), Heater.MinSetpointC);
		Json->SetNumberField(TEXT("max_setpoint_c"), Heater.MaxSetpointC);
		Json->SetNumberField(TEXT("thermostat_band_c"), Heater.ThermostatBandC);
		Json->SetNumberField(TEXT("setpoint_c"), Heater.SetpointC);
		Json->SetBoolField(TEXT("powered"), Heater.bPowered);
		Json->SetBoolField(TEXT("heating"), Heater.bHeating);
		Json->SetNumberField(TEXT("energy_used_wh"), Heater.EnergyUsedWh);
		Json->SetNumberField(TEXT("installed_at_sim_seconds"), Heater.InstalledAtSimSeconds);
		Json->SetNumberField(TEXT("life_hours"), Heater.LifeHours);
		Json->SetNumberField(TEXT("condition"), Heater.Condition);
		return Json;
	}

	TSharedRef<FJsonObject> WriteLight(const FAquariaLightState& Light)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("light_id"), IdText(Light.LightId));
		Json->SetStringField(TEXT("model_id"), Light.ModelId.ToString());
		Json->SetNumberField(TEXT("power_w"), Light.PowerW);
		Json->SetNumberField(TEXT("intensity"), Light.Intensity);
		Json->SetNumberField(TEXT("on_hour"), Light.OnHour);
		Json->SetNumberField(TEXT("off_hour"), Light.OffHour);
		Json->SetBoolField(TEXT("powered"), Light.bPowered);
		Json->SetNumberField(TEXT("energy_used_wh"), Light.EnergyUsedWh);
		Json->SetNumberField(TEXT("installed_at_sim_seconds"), Light.InstalledAtSimSeconds);
		return Json;
	}

	TSharedRef<FJsonObject> WriteAirPump(const FAquariaAirPumpState& Pump)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("air_pump_id"), IdText(Pump.AirPumpId));
		Json->SetStringField(TEXT("model_id"), Pump.ModelId.ToString());
		Json->SetNumberField(TEXT("power_w"), Pump.PowerW);
		Json->SetNumberField(TEXT("airflow_lph"), Pump.AirflowLph);
		Json->SetStringField(TEXT("mode"), AirPumpModeText(Pump.Mode));
		Json->SetBoolField(TEXT("running"), Pump.bRunning);
		Json->SetNumberField(TEXT("energy_used_wh"), Pump.EnergyUsedWh);
		Json->SetNumberField(TEXT("installed_at_sim_seconds"), Pump.InstalledAtSimSeconds);
		Json->SetNumberField(TEXT("life_hours"), Pump.LifeHours);
		Json->SetNumberField(TEXT("condition"), Pump.Condition);
		return Json;
	}

	TSharedRef<FJsonObject> WriteFeeder(const FAquariaFeederState& Feeder)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("feeder_id"), IdText(Feeder.FeederId));
		Json->SetStringField(TEXT("model_id"), Feeder.ModelId.ToString());
		Json->SetNumberField(TEXT("hopper_capacity_mg"), Feeder.HopperCapacityMg);
		Json->SetNumberField(TEXT("min_portion_mg"), Feeder.MinPortionMg);
		Json->SetNumberField(TEXT("max_portion_mg"), Feeder.MaxPortionMg);
		Json->SetNumberField(TEXT("max_feedings_per_day"), Feeder.MaxFeedingsPerDay);
		Json->SetNumberField(TEXT("food_in_hopper_mg"), Feeder.FoodInHopperMg);
		Json->SetNumberField(TEXT("portion_mg"), Feeder.PortionMg);
		TArray<TSharedPtr<FJsonValue>> Hours;
		for (const double Hour : Feeder.FeedingHours)
		{
			Hours.Add(MakeShared<FJsonValueNumber>(Hour));
		}
		Json->SetArrayField(TEXT("feeding_hours"), MoveTemp(Hours));
		Json->SetBoolField(TEXT("powered"), Feeder.bPowered);
		Json->SetNumberField(TEXT("feedings_given"), Feeder.FeedingsGiven);
		Json->SetNumberField(TEXT("feedings_missed"), Feeder.FeedingsMissed);
		Json->SetNumberField(TEXT("food_dispensed_mg"), Feeder.FoodDispensedMg);
		Json->SetNumberField(TEXT("installed_at_sim_seconds"), Feeder.InstalledAtSimSeconds);
		Json->SetNumberField(TEXT("life_feedings"), Feeder.LifeFeedings);
		Json->SetNumberField(TEXT("condition"), Feeder.Condition);
		return Json;
	}

	TSharedRef<FJsonObject> WriteTank(const FAquariaTankState& Tank)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("tank_id"), IdText(Tank.TankId));
		Json->SetNumberField(TEXT("sim_time_seconds"), Tank.SimTimeSeconds);
		Json->SetNumberField(TEXT("invalid_value_corrections"), Tank.InvalidValueCorrections);
		Json->SetObjectField(TEXT("water"), WriteWater(Tank.Water));
		Json->SetObjectField(TEXT("ledger"), WriteLedger(Tank.Ledger));
		TArray<TSharedPtr<FJsonValue>> Fish;
		for (const FAquariaFishState& One : Tank.Fish)
		{
			Fish.Add(ObjectValue(WriteFish(One)));
		}
		Json->SetArrayField(TEXT("fish"), MoveTemp(Fish));
		TArray<TSharedPtr<FJsonValue>> DeadFish;
		for (const FAquariaDeadFish& Dead : Tank.DeadFish)
		{
			DeadFish.Add(ObjectValue(WriteDeadFish(Dead)));
		}
		Json->SetArrayField(TEXT("dead_fish"), MoveTemp(DeadFish));
		TArray<TSharedPtr<FJsonValue>> Species;
		for (const FAquariaTankSpecies& Entry : Tank.Species)
		{
			Species.Add(ObjectValue(WriteSpecies(Entry)));
		}
		Json->SetArrayField(TEXT("species"), MoveTemp(Species));
		TArray<TSharedPtr<FJsonValue>> Filters;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			Filters.Add(ObjectValue(WriteFilter(Filter)));
		}
		Json->SetArrayField(TEXT("filters"), MoveTemp(Filters));
		TSharedRef<FJsonObject> Room = MakeShared<FJsonObject>();
		Room->SetNumberField(TEXT("mean_temperature_c"), Tank.Room.MeanTemperatureC);
		Room->SetNumberField(TEXT("daily_swing_c"), Tank.Room.DailySwingC);
		Room->SetNumberField(TEXT("warmest_hour"), Tank.Room.WarmestHour);
		Json->SetObjectField(TEXT("room"), Room);
		Json->SetNumberField(TEXT("heat_loss_w_per_k"), Tank.HeatLossWPerK);
		Json->SetBoolField(TEXT("heaters_from_setup"), Tank.bHeatersFromSetup);
		TArray<TSharedPtr<FJsonValue>> Heaters;
		for (const FAquariaHeaterState& Heater : Tank.Heaters)
		{
			Heaters.Add(ObjectValue(WriteHeater(Heater)));
		}
		Json->SetArrayField(TEXT("heaters"), MoveTemp(Heaters));
		Json->SetBoolField(TEXT("lights_from_setup"), Tank.bLightsFromSetup);
		TArray<TSharedPtr<FJsonValue>> Lights;
		for (const FAquariaLightState& Light : Tank.Lights)
		{
			Lights.Add(ObjectValue(WriteLight(Light)));
		}
		Json->SetArrayField(TEXT("lights"), MoveTemp(Lights));
		Json->SetBoolField(TEXT("air_pumps_from_setup"), Tank.bAirPumpsFromSetup);
		TArray<TSharedPtr<FJsonValue>> AirPumps;
		for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
		{
			AirPumps.Add(ObjectValue(WriteAirPump(Pump)));
		}
		Json->SetArrayField(TEXT("air_pumps"), MoveTemp(AirPumps));
		Json->SetBoolField(TEXT("feeders_from_setup"), Tank.bFeedersFromSetup);
		TArray<TSharedPtr<FJsonValue>> Feeders;
		for (const FAquariaFeederState& Feeder : Tank.Feeders)
		{
			Feeders.Add(ObjectValue(WriteFeeder(Feeder)));
		}
		Json->SetArrayField(TEXT("feeders"), MoveTemp(Feeders));
		Json->SetBoolField(TEXT("lives_from_models"), Tank.bLivesFromModels);
		Json->SetObjectField(TEXT("care"), WriteCareTally(Tank.Care));
		Json->SetArrayField(TEXT("objective_streaks"), WriteStreaks(Tank.ObjectiveStreaks));
		Json->SetBoolField(TEXT("scape_from_setup"), Tank.bScapeFromSetup);
		TArray<TSharedPtr<FJsonValue>> Scape;
		for (const FAquariaScapeItemState& Item : Tank.ScapeItems)
		{
			TSharedRef<FJsonObject> ItemJson = MakeShared<FJsonObject>();
			ItemJson->SetStringField(TEXT("item_id"), IdText(Item.ItemId));
			ItemJson->SetStringField(TEXT("definition_id"), Item.DefinitionId.ToString());
			ItemJson->SetArrayField(TEXT("position_cm"), {
				MakeShared<FJsonValueNumber>(Item.PositionCm.X), MakeShared<FJsonValueNumber>(Item.PositionCm.Y), MakeShared<FJsonValueNumber>(Item.PositionCm.Z) });
			ItemJson->SetNumberField(TEXT("yaw_deg"), Item.YawDeg);
			ItemJson->SetNumberField(TEXT("scale"), Item.Scale);
			ItemJson->SetNumberField(TEXT("tannin_remaining_mg"), Item.TanninRemainingMg);
			ItemJson->SetNumberField(TEXT("tannin_release_per_day"), Item.TanninReleasePerDay);
			Scape.Add(ObjectValue(ItemJson));
		}
		Json->SetArrayField(TEXT("scape"), MoveTemp(Scape));
		TArray<TSharedPtr<FJsonValue>> Plants;
		for (const FAquariaPlantState& Plant : Tank.Plants)
		{
			Plants.Add(ObjectValue(WritePlant(Plant)));
		}
		Json->SetArrayField(TEXT("plants"), MoveTemp(Plants));
		Json->SetNumberField(TEXT("plant_litter_mg"), Tank.PlantLitterMg);
		Json->SetNumberField(TEXT("plant_litter_n_mg_n"), Tank.PlantLitterNMgN);
		Json->SetNumberField(TEXT("algae_film_mg"), Tank.AlgaeFilmMg);
		Json->SetNumberField(TEXT("algae_film_n_mg_n"), Tank.AlgaeFilmNMgN);
		return Json;
	}

	// -----------------------------------------------------------------------------------------
	// Reading

	/** Reads the fields of one JSON object, recording each problem with its place in the file. */
	struct FReader
	{
		const FJsonObject& Object;
		FString Path;
		TArray<FString>& Errors;

		void Fail(const FString& Key, const FString& Message) const
		{
			Errors.Add(FString::Printf(TEXT("%s%s%s: %s"), *Path, Path.IsEmpty() ? TEXT("") : TEXT("."), *Key, *Message));
		}

		TSharedPtr<FJsonValue> Field(const TCHAR* Key, EJson Type, const TCHAR* TypeName) const
		{
			const TSharedPtr<FJsonValue> Value = Object.TryGetField(Key);
			if (!Value.IsValid())
			{
				Fail(Key, TEXT("is missing."));
				return nullptr;
			}
			if (Value->Type != Type)
			{
				Fail(Key, FString::Printf(TEXT("must be %s."), TypeName));
				return nullptr;
			}
			return Value;
		}

		/** A JSON number. The value check (finite, in range) is AquariaStateValidation's job. */
		double Number(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Number, TEXT("a number"));
			return Value.IsValid() ? Value->AsNumber() : 0.0;
		}

		int32 Integer(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Number, TEXT("a whole number"));
			if (!Value.IsValid())
			{
				return 0;
			}
			const double Number = Value->AsNumber();
			if (!FMath::IsFinite(Number) || Number != FMath::FloorToDouble(Number) || Number < MIN_int32 || Number > MAX_int32)
			{
				Fail(Key, TEXT("must be a whole number."));
				return 0;
			}
			return static_cast<int32>(Number);
		}

		bool Bool(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Boolean, TEXT("true or false"));
			return Value.IsValid() && Value->AsBool();
		}

		FString String(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::String, TEXT("a string"));
			return Value.IsValid() ? Value->AsString() : FString();
		}

		FName Name(const TCHAR* Key) const
		{
			const FString Text = String(Key);
			// An FName holds fewer than NAME_SIZE characters; a longer one asserts in development
			// builds. Content ids are short, so a long one is a damaged or hand-edited file.
			if (Text.Len() >= NAME_SIZE)
			{
				Fail(Key, FString::Printf(TEXT("is %d characters long; an id has at most %d."), Text.Len(), NAME_SIZE - 1));
				return NAME_None;
			}
			return FName(*Text);
		}

		FGuid Id(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::String, TEXT("an id string"));
			if (!Value.IsValid())
			{
				return FGuid();
			}
			FGuid Id;
			if (!FGuid::ParseExact(Value->AsString(), EGuidFormats::DigitsWithHyphens, Id) || !Id.IsValid())
			{
				Fail(Key, FString::Printf(TEXT("\"%s\" is not an id (expected 8-4-4-4-12 hexadecimal digits)."), *Value->AsString()));
				return FGuid();
			}
			return Id;
		}

		/** A list of three numbers (x, y, z). */
		FVector Vector(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Array, TEXT("a list of three numbers"));
			if (!Value.IsValid())
			{
				return FVector::ZeroVector;
			}
			const TArray<TSharedPtr<FJsonValue>>& Items = Value->AsArray();
			if (Items.Num() != 3 || Items.ContainsByPredicate([](const TSharedPtr<FJsonValue>& Item) { return !Item.IsValid() || Item->Type != EJson::Number; }))
			{
				Fail(Key, TEXT("must be a list of three numbers."));
				return FVector::ZeroVector;
			}
			return FVector(Items[0]->AsNumber(), Items[1]->AsNumber(), Items[2]->AsNumber());
		}

		/** A list of numbers, of any length. */
		TArray<double> Numbers(const TCHAR* Key) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Array, TEXT("a list of numbers"));
			TArray<double> Result;
			if (!Value.IsValid())
			{
				return Result;
			}
			for (const TSharedPtr<FJsonValue>& Item : Value->AsArray())
			{
				if (!Item.IsValid() || Item->Type != EJson::Number)
				{
					Fail(Key, TEXT("must be a list of numbers."));
					return TArray<double>();
				}
				Result.Add(Item->AsNumber());
			}
			return Result;
		}

		/** Calls Read with a reader for the object in Key. Returns false if it is missing or not an object. */
		template <typename FunctionType>
		bool Child(const TCHAR* Key, FunctionType&& Read) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Object, TEXT("an object"));
			if (!Value.IsValid())
			{
				return false;
			}
			const FReader ChildReader{ *Value->AsObject(), Path.IsEmpty() ? FString(Key) : FString::Printf(TEXT("%s.%s"), *Path, Key), Errors };
			Read(ChildReader);
			return true;
		}

		/** Calls Read with a reader for each object in the array in Key. */
		template <typename FunctionType>
		void Each(const TCHAR* Key, FunctionType&& Read) const
		{
			const TSharedPtr<FJsonValue> Value = Field(Key, EJson::Array, TEXT("a list"));
			if (!Value.IsValid())
			{
				return;
			}
			const TArray<TSharedPtr<FJsonValue>>& Items = Value->AsArray();
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				const FString ItemPath = FString::Printf(TEXT("%s%s%s[%d]"), *Path, Path.IsEmpty() ? TEXT("") : TEXT("."), Key, Index);
				if (!Items[Index].IsValid() || Items[Index]->Type != EJson::Object)
				{
					Errors.Add(FString::Printf(TEXT("%s: must be an object."), *ItemPath));
					continue;
				}
				const FReader ItemReader{ *Items[Index]->AsObject(), ItemPath, Errors };
				Read(ItemReader);
			}
		}
	};

	void ReadWater(const FReader& In, FAquariaWaterState& Water)
	{
		Water.VolumeL = In.Number(TEXT("volume_l"));
		Water.TemperatureC = In.Number(TEXT("temperature_c"));
		Water.Ph = In.Number(TEXT("ph"));
		Water.AlkalinityMgCaCO3 = In.Number(TEXT("alkalinity_mg_caco3"));
		Water.InorganicCarbonMgCO2 = In.Number(TEXT("inorganic_carbon_mg_co2"));
		Water.AmmoniaMgN = In.Number(TEXT("ammonia_mg_n"));
		Water.NitriteMgN = In.Number(TEXT("nitrite_mg_n"));
		Water.NitrateMgN = In.Number(TEXT("nitrate_mg_n"));
		Water.DissolvedOxygenMg = In.Number(TEXT("dissolved_oxygen_mg"));
		Water.SuspendedDegradableMg = In.Number(TEXT("suspended_degradable_mg"));
		Water.SuspendedInertMg = In.Number(TEXT("suspended_inert_mg"));
		Water.SuspendedOrganicNMgN = In.Number(TEXT("suspended_organic_n_mg_n"));
		Water.SuspendedAlgaeMg = In.Number(TEXT("suspended_algae_mg"));
		Water.SuspendedAlgaeNMgN = In.Number(TEXT("suspended_algae_n_mg_n"));
		Water.DissolvedOrganicsMg = In.Number(TEXT("dissolved_organics_mg"));
	}

	void ReadLedger(const FReader& In, FAquariaNitrogenLedger& Ledger)
	{
		Ledger.AddedAsFoodMgN = In.Number(TEXT("added_as_food_mg_n"));
		Ledger.BasalExcretionMgN = In.Number(TEXT("basal_excretion_mg_n"));
		Ledger.AddedBySourceWaterMgN = In.Number(TEXT("added_by_source_water_mg_n"));
		Ledger.RetainedByFishMgN = In.Number(TEXT("retained_by_fish_mg_n"));
		Ledger.RemovedByWaterChangeMgN = In.Number(TEXT("removed_by_water_change_mg_n"));
		Ledger.RemovedByMaintenanceMgN = In.Number(TEXT("removed_by_maintenance_mg_n"));
		Ledger.SanitizeCorrectionMgN = In.Number(TEXT("sanitize_correction_mg_n"));
		Ledger.AddedWithPlantsMgN = In.Number(TEXT("added_with_plants_mg_n"));
		Ledger.RemovedWithPlantsMgN = In.Number(TEXT("removed_with_plants_mg_n"));
		Ledger.RemovedByTrimmingMgN = In.Number(TEXT("removed_by_trimming_mg_n"));
		Ledger.AddedByDeadFishMgN = In.Number(TEXT("added_by_dead_fish_mg_n"));
		Ledger.RemovedWithDeadFishMgN = In.Number(TEXT("removed_with_dead_fish_mg_n"));
	}

	void ReadRange(const FReader& In, FAquariaToleranceRange& Range)
	{
		Range.Min = In.Number(TEXT("min"));
		Range.Max = In.Number(TEXT("max"));
		Range.Preferred = In.Number(TEXT("preferred"));
	}

	void ReadSpecies(const FReader& In, FAquariaTankSpecies& Entry)
	{
		Entry.SpeciesId = In.Name(TEXT("species_id"));
		Entry.Sim.AdultBodyMassG = In.Number(TEXT("adult_body_mass_g"));
		In.Child(TEXT("temperature_c"), [&Entry](const FReader& Child) { ReadRange(Child, Entry.Sim.TemperatureC); });
		In.Child(TEXT("ph"), [&Entry](const FReader& Child) { ReadRange(Child, Entry.Sim.Ph); });
		Entry.SocialGroupMinimum = In.Integer(TEXT("social_group_minimum"));
		Entry.AdultLengthCm = In.Number(TEXT("adult_length_cm"));
		Entry.Aggression = In.Number(TEXT("aggression"));
	}

	void ReadDeadFish(const FReader& In, FAquariaDeadFish& Dead)
	{
		Dead.FishId = In.Id(TEXT("fish_id"));
		Dead.SpeciesId = In.Name(TEXT("species_id"));
		Dead.BodyMassG = In.Number(TEXT("body_mass_g"));
		Dead.RemainingMg = In.Number(TEXT("remaining_mg"));
		Dead.NitrogenMgN = In.Number(TEXT("nitrogen_mg_n"));
		Dead.DiedAtSimSeconds = In.Number(TEXT("died_at_sim_seconds"));
		const FString Cause = In.String(TEXT("cause"));
		if (In.Object.HasTypedField(TEXT("cause"), EJson::String) && !ParseStressor(Cause, Dead.Cause))
		{
			In.Fail(TEXT("cause"), FString::Printf(TEXT("\"%s\" is not a known cause of death."), *Cause));
		}
	}

	void ReadPlant(const FReader& In, FAquariaPlantState& Plant)
	{
		Plant.ItemId = In.Id(TEXT("item_id"));
		Plant.FullDryMassMg = In.Number(TEXT("full_dry_mass_mg"));
		Plant.DryMassMg = In.Number(TEXT("dry_mass_mg"));
		Plant.NitrogenMgN = In.Number(TEXT("nitrogen_mg_n"));
		Plant.PlantedAtSimSeconds = In.Number(TEXT("planted_at_sim_seconds"));
		In.Child(TEXT("spec"), [&Plant](const FReader& Spec)
		{
			Plant.Spec.FullDryMassMg = Spec.Number(TEXT("full_dry_mass_mg"));
			Plant.Spec.MaxGrowthPerDay = Spec.Number(TEXT("max_growth_per_day"));
			Plant.Spec.LightHalfSaturation = Spec.Number(TEXT("light_half_saturation"));
			Plant.Spec.NitrogenFraction = Spec.Number(TEXT("nitrogen_fraction"));
			Plant.Spec.MinTemperatureC = Spec.Number(TEXT("min_temperature_c"));
			Plant.Spec.MaxTemperatureC = Spec.Number(TEXT("max_temperature_c"));
		});
	}

	void ReadMedium(const FReader& In, FAquariaMediaSlotState& Slot)
	{
		Slot.SlotId = In.Id(TEXT("slot_id"));
		Slot.MediaId = In.Name(TEXT("media_id"));
		const FString Process = In.String(TEXT("process"));
		if (In.Object.HasTypedField(TEXT("process"), EJson::String) && !ParseProcess(Process, Slot.Process))
		{
			In.Fail(TEXT("process"), FString::Printf(TEXT("\"%s\" is not mechanical, biological or chemical."), *Process));
		}
		Slot.DebrisCapacityMg = In.Number(TEXT("debris_capacity_mg"));
		Slot.CaptureEfficiency = In.Number(TEXT("capture_efficiency"));
		Slot.BioCapacityMgNPerDay = In.Number(TEXT("bio_capacity_mg_n_per_day"));
		const FString Target = In.String(TEXT("chemical_target"));
		if (In.Object.HasTypedField(TEXT("chemical_target"), EJson::String) && !ParseChemicalTarget(Target, Slot.ChemicalTarget))
		{
			In.Fail(TEXT("chemical_target"), FString::Printf(TEXT("\"%s\" is not none, dissolved_organics or ammonia."), *Target));
		}
		Slot.ChemicalCapacity = In.Number(TEXT("chemical_capacity"));
		Slot.ChemicalEfficiency = In.Number(TEXT("chemical_efficiency"));
		Slot.ChemicalLoad = In.Number(TEXT("chemical_load"));
		Slot.DebrisDegradableMg = In.Number(TEXT("debris_degradable_mg"));
		Slot.DebrisInertMg = In.Number(TEXT("debris_inert_mg"));
		Slot.DebrisOrganicNMgN = In.Number(TEXT("debris_organic_n_mg_n"));
		Slot.AobMaturity = In.Number(TEXT("aob_maturity"));
		Slot.NobMaturity = In.Number(TEXT("nob_maturity"));
		Slot.InstalledAtSimSeconds = In.Number(TEXT("installed_at_sim_seconds"));
	}

	void ReadFilter(const FReader& In, const FGuid& TankId, FAquariaFilterState& Filter)
	{
		Filter.FilterId = In.Id(TEXT("filter_id"));
		// A filter is saved inside its tank, so the tank it belongs to is never stored twice.
		Filter.TankId = TankId;
		Filter.ModelId = In.Name(TEXT("model_id"));
		Filter.NominalFlowLph = In.Number(TEXT("nominal_flow_lph"));
		Filter.PowerW = In.Number(TEXT("power_w"));
		Filter.RatedTankVolumeL = In.Number(TEXT("rated_tank_volume_l"));
		Filter.MediaResistanceFactor = In.Number(TEXT("media_resistance_factor"));
		Filter.bPowered = In.Bool(TEXT("powered"));
		Filter.PumpCondition = In.Number(TEXT("pump_condition"));
		Filter.CurrentFlowLph = In.Number(TEXT("current_flow_lph"));
		Filter.EnergyUsedWh = In.Number(TEXT("energy_used_wh"));
		Filter.SurfaceAgitation = In.Number(TEXT("surface_agitation"));
		Filter.AirLiftWaterPerAir = In.Number(TEXT("air_lift_water_per_air"));
		Filter.DrivingAirLph = In.Number(TEXT("driving_air_lph"));
		Filter.PumpLifeHours = In.Number(TEXT("pump_life_hours"));
		In.Each(TEXT("media"), [&Filter](const FReader& Item) { ReadMedium(Item, Filter.MediaSlots.AddDefaulted_GetRef()); });
	}

	void ReadTank(const FReader& In, FAquariaTankState& Tank)
	{
		Tank.TankId = In.Id(TEXT("tank_id"));
		Tank.SimTimeSeconds = In.Number(TEXT("sim_time_seconds"));
		Tank.InvalidValueCorrections = In.Integer(TEXT("invalid_value_corrections"));
		In.Child(TEXT("water"), [&Tank](const FReader& Child) { ReadWater(Child, Tank.Water); });
		In.Child(TEXT("ledger"), [&Tank](const FReader& Child) { ReadLedger(Child, Tank.Ledger); });
		In.Each(TEXT("fish"), [&Tank](const FReader& Item)
		{
			FAquariaFishState& Fish = Tank.Fish.AddDefaulted_GetRef();
			Fish.FishId = Item.Id(TEXT("fish_id"));
			Fish.SpeciesId = Item.Name(TEXT("species_id"));
			Fish.BodyMassG = Item.Number(TEXT("body_mass_g"));
			Fish.Hunger = Item.Number(TEXT("hunger"));
			Fish.PendingExcretionMgN = Item.Number(TEXT("pending_excretion_mg_n"));
			Fish.Stress = Item.Number(TEXT("stress"));
			Fish.Health = Item.Number(TEXT("health"));
			const FString HarmCause = Item.String(TEXT("harm_cause"));
			if (Item.Object.HasTypedField(TEXT("harm_cause"), EJson::String) && !ParseStressor(HarmCause, Fish.HarmCause))
			{
				Item.Fail(TEXT("harm_cause"), FString::Printf(TEXT("\"%s\" is not a known stressor."), *HarmCause));
			}
		});
		In.Each(TEXT("dead_fish"), [&Tank](const FReader& Item) { ReadDeadFish(Item, Tank.DeadFish.AddDefaulted_GetRef()); });
		In.Each(TEXT("species"), [&Tank](const FReader& Item) { ReadSpecies(Item, Tank.Species.AddDefaulted_GetRef()); });
		In.Each(TEXT("filters"), [&Tank](const FReader& Item) { ReadFilter(Item, Tank.TankId, Tank.Filters.AddDefaulted_GetRef()); });
		In.Child(TEXT("room"), [&Tank](const FReader& Child)
		{
			Tank.Room.MeanTemperatureC = Child.Number(TEXT("mean_temperature_c"));
			Tank.Room.DailySwingC = Child.Number(TEXT("daily_swing_c"));
			Tank.Room.WarmestHour = Child.Number(TEXT("warmest_hour"));
		});
		Tank.HeatLossWPerK = In.Number(TEXT("heat_loss_w_per_k"));
		Tank.bHeatersFromSetup = In.Bool(TEXT("heaters_from_setup"));
		In.Each(TEXT("heaters"), [&Tank](const FReader& Item)
		{
			FAquariaHeaterState& Heater = Tank.Heaters.AddDefaulted_GetRef();
			Heater.HeaterId = Item.Id(TEXT("heater_id"));
			Heater.ModelId = Item.Name(TEXT("model_id"));
			Heater.PowerW = Item.Number(TEXT("power_w"));
			Heater.MinSetpointC = Item.Number(TEXT("min_setpoint_c"));
			Heater.MaxSetpointC = Item.Number(TEXT("max_setpoint_c"));
			Heater.ThermostatBandC = Item.Number(TEXT("thermostat_band_c"));
			Heater.SetpointC = Item.Number(TEXT("setpoint_c"));
			Heater.bPowered = Item.Bool(TEXT("powered"));
			Heater.bHeating = Item.Bool(TEXT("heating"));
			Heater.EnergyUsedWh = Item.Number(TEXT("energy_used_wh"));
			Heater.InstalledAtSimSeconds = Item.Number(TEXT("installed_at_sim_seconds"));
			Heater.LifeHours = Item.Number(TEXT("life_hours"));
			Heater.Condition = Item.Number(TEXT("condition"));
		});
		Tank.bLightsFromSetup = In.Bool(TEXT("lights_from_setup"));
		In.Each(TEXT("lights"), [&Tank](const FReader& Item)
		{
			FAquariaLightState& Light = Tank.Lights.AddDefaulted_GetRef();
			Light.LightId = Item.Id(TEXT("light_id"));
			Light.ModelId = Item.Name(TEXT("model_id"));
			Light.PowerW = Item.Number(TEXT("power_w"));
			Light.Intensity = Item.Number(TEXT("intensity"));
			Light.OnHour = Item.Number(TEXT("on_hour"));
			Light.OffHour = Item.Number(TEXT("off_hour"));
			Light.bPowered = Item.Bool(TEXT("powered"));
			Light.EnergyUsedWh = Item.Number(TEXT("energy_used_wh"));
			Light.InstalledAtSimSeconds = Item.Number(TEXT("installed_at_sim_seconds"));
		});
		Tank.bAirPumpsFromSetup = In.Bool(TEXT("air_pumps_from_setup"));
		In.Each(TEXT("air_pumps"), [&Tank](const FReader& Item)
		{
			FAquariaAirPumpState& Pump = Tank.AirPumps.AddDefaulted_GetRef();
			Pump.AirPumpId = Item.Id(TEXT("air_pump_id"));
			Pump.ModelId = Item.Name(TEXT("model_id"));
			Pump.PowerW = Item.Number(TEXT("power_w"));
			Pump.AirflowLph = Item.Number(TEXT("airflow_lph"));
			const FString Mode = Item.String(TEXT("mode"));
			if (Item.Object.HasTypedField(TEXT("mode"), EJson::String) && !ParseAirPumpMode(Mode, Pump.Mode))
			{
				Item.Fail(TEXT("mode"), FString::Printf(TEXT("\"%s\" is not an air pump mode (off, always or lights_off)."), *Mode));
			}
			Pump.bRunning = Item.Bool(TEXT("running"));
			Pump.EnergyUsedWh = Item.Number(TEXT("energy_used_wh"));
			Pump.InstalledAtSimSeconds = Item.Number(TEXT("installed_at_sim_seconds"));
			Pump.LifeHours = Item.Number(TEXT("life_hours"));
			Pump.Condition = Item.Number(TEXT("condition"));
		});
		Tank.bFeedersFromSetup = In.Bool(TEXT("feeders_from_setup"));
		In.Each(TEXT("feeders"), [&Tank](const FReader& Item)
		{
			FAquariaFeederState& Feeder = Tank.Feeders.AddDefaulted_GetRef();
			Feeder.FeederId = Item.Id(TEXT("feeder_id"));
			Feeder.ModelId = Item.Name(TEXT("model_id"));
			Feeder.HopperCapacityMg = Item.Number(TEXT("hopper_capacity_mg"));
			Feeder.MinPortionMg = Item.Number(TEXT("min_portion_mg"));
			Feeder.MaxPortionMg = Item.Number(TEXT("max_portion_mg"));
			Feeder.MaxFeedingsPerDay = Item.Integer(TEXT("max_feedings_per_day"));
			Feeder.FoodInHopperMg = Item.Number(TEXT("food_in_hopper_mg"));
			Feeder.PortionMg = Item.Number(TEXT("portion_mg"));
			Feeder.FeedingHours = Item.Numbers(TEXT("feeding_hours"));
			Feeder.bPowered = Item.Bool(TEXT("powered"));
			Feeder.FeedingsGiven = Item.Integer(TEXT("feedings_given"));
			Feeder.FeedingsMissed = Item.Integer(TEXT("feedings_missed"));
			Feeder.FoodDispensedMg = Item.Number(TEXT("food_dispensed_mg"));
			Feeder.InstalledAtSimSeconds = Item.Number(TEXT("installed_at_sim_seconds"));
			Feeder.LifeFeedings = Item.Integer(TEXT("life_feedings"));
			Feeder.Condition = Item.Number(TEXT("condition"));
		});
		Tank.bLivesFromModels = In.Bool(TEXT("lives_from_models"));
		In.Child(TEXT("care"), [&Tank](const FReader& Care)
		{
			Tank.Care.Day = Care.Integer(TEXT("day"));
			Tank.Care.SampledSeconds = Care.Number(TEXT("sampled_seconds"));
			Tank.Care.StockedSeconds = Care.Number(TEXT("stocked_seconds"));
			Tank.Care.WaterScoreSeconds = Care.Number(TEXT("water_score_seconds"));
			Tank.Care.FishScoreSeconds = Care.Number(TEXT("fish_score_seconds"));
			Tank.Care.Deaths = Care.Integer(TEXT("deaths"));
		});
		In.Each(TEXT("objective_streaks"), [&Tank](const FReader& Item)
		{
			FAquariaObjectiveStreak& Streak = Tank.ObjectiveStreaks.AddDefaulted_GetRef();
			Streak.ObjectiveId = Item.Name(TEXT("objective_id"));
			Streak.HeldSeconds = Item.Number(TEXT("held_seconds"));
			// An empty id is no clogged filter watched.
			if (!Item.String(TEXT("clog_filter_id")).IsEmpty())
			{
				Streak.ClogFilterId = Item.Id(TEXT("clog_filter_id"));
			}
			Streak.DaysInRow = Item.Integer(TEXT("days_in_row"));
		});
		Tank.bScapeFromSetup = In.Bool(TEXT("scape_from_setup"));
		In.Each(TEXT("scape"), [&Tank](const FReader& Item)
		{
			FAquariaScapeItemState& Scape = Tank.ScapeItems.AddDefaulted_GetRef();
			Scape.ItemId = Item.Id(TEXT("item_id"));
			Scape.DefinitionId = Item.Name(TEXT("definition_id"));
			Scape.PositionCm = Item.Vector(TEXT("position_cm"));
			Scape.YawDeg = Item.Number(TEXT("yaw_deg"));
			Scape.Scale = Item.Number(TEXT("scale"));
			Scape.TanninRemainingMg = Item.Number(TEXT("tannin_remaining_mg"));
			Scape.TanninReleasePerDay = Item.Number(TEXT("tannin_release_per_day"));
		});
		In.Each(TEXT("plants"), [&Tank](const FReader& Item) { ReadPlant(Item, Tank.Plants.AddDefaulted_GetRef()); });
		Tank.PlantLitterMg = In.Number(TEXT("plant_litter_mg"));
		Tank.PlantLitterNMgN = In.Number(TEXT("plant_litter_n_mg_n"));
		Tank.AlgaeFilmMg = In.Number(TEXT("algae_film_mg"));
		Tank.AlgaeFilmNMgN = In.Number(TEXT("algae_film_n_mg_n"));
	}

	/**
	 * The bought tanks (version 16, M23): each a tank of the save (its state is saved with the others),
	 * of a format, in a slot 1..AquariaRoom::MaxBoughtTanks, no tank or slot twice. Whether the room
	 * sells the format is checked when the save loads (UAquariaRoomSubsystem::CheckLoad).
	 */
	void CheckBoughtTanks(const FAquariaSaveData& Data, TArray<FString>& OutErrors)
	{
		TSet<FGuid> Ids;
		TSet<int32> Slots;
		for (int32 Index = 0; Index < Data.BoughtTanks.Num(); ++Index)
		{
			const FAquariaBoughtTank& Record = Data.BoughtTanks[Index];
			const FString Where = FString::Printf(TEXT("bought_tanks[%d]"), Index);
			if (!Record.TankId.IsValid() || !Data.FindTank(Record.TankId))
			{
				OutErrors.Add(FString::Printf(TEXT("%s: tank %s is not one of the save's tanks."), *Where, *Record.TankId.ToString()));
			}
			if (Record.FormatId.IsNone())
			{
				OutErrors.Add(FString::Printf(TEXT("%s: the format must be named."), *Where));
			}
			if (Record.Slot < 1 || Record.Slot > AquariaRoom::MaxBoughtTanks)
			{
				OutErrors.Add(FString::Printf(TEXT("%s: the slot must be within 1..%d (is %d)."), *Where, AquariaRoom::MaxBoughtTanks, Record.Slot));
			}
			bool bIdTwice = false;
			Ids.Add(Record.TankId, &bIdTwice);
			bool bSlotTwice = false;
			Slots.Add(Record.Slot, &bSlotTwice);
			if (bIdTwice || bSlotTwice)
			{
				OutErrors.Add(FString::Printf(TEXT("%s: %s."), *Where, bIdTwice ? TEXT("the tank is listed twice") : TEXT("another bought tank stands in its slot")));
			}
		}
	}

	/** Every id in the save must be unique across all tanks, not only within one. */
	void CheckIdsUniqueAcrossTanks(const TArray<FAquariaTankState>& Tanks, TArray<FString>& OutErrors)
	{
		TMap<FGuid, FString> Owners;
		auto Claim = [&Owners, &OutErrors](const FGuid& Id, const FString& Where)
		{
			if (!Id.IsValid())
			{
				return;
			}
			if (const FString* Existing = Owners.Find(Id))
			{
				if (*Existing != Where)
				{
					OutErrors.Add(FString::Printf(TEXT("Id %s is used by %s and by %s."), *IdText(Id), **Existing, *Where));
				}
				return;
			}
			Owners.Add(Id, Where);
		};
		for (int32 Index = 0; Index < Tanks.Num(); ++Index)
		{
			const FAquariaTankState& Tank = Tanks[Index];
			const FString Where = FString::Printf(TEXT("tanks[%d]"), Index);
			Claim(Tank.TankId, Where);
			for (const FAquariaFishState& Fish : Tank.Fish)
			{
				Claim(Fish.FishId, Where);
			}
			for (const FAquariaDeadFish& Dead : Tank.DeadFish)
			{
				Claim(Dead.FishId, Where);
			}
			for (const FAquariaFilterState& Filter : Tank.Filters)
			{
				Claim(Filter.FilterId, Where);
				for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
				{
					Claim(Slot.SlotId, Where);
				}
			}
			for (const FAquariaScapeItemState& Item : Tank.ScapeItems)
			{
				Claim(Item.ItemId, Where);
			}
			for (const FAquariaHeaterState& Heater : Tank.Heaters)
			{
				Claim(Heater.HeaterId, Where);
			}
			for (const FAquariaLightState& Light : Tank.Lights)
			{
				Claim(Light.LightId, Where);
			}
			for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
			{
				Claim(Pump.AirPumpId, Where);
			}
			for (const FAquariaFeederState& Feeder : Tank.Feeders)
			{
				Claim(Feeder.FeederId, Where);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// FAquariaSaveMigrator

FAquariaSaveMigrator FAquariaSaveMigrator::MakeDefault()
{
	// One step per layout change, oldest first. A step changes only what its version changed and
	// leaves the rest for the reader to check.
	TArray<FAquariaSaveMigrationStep> Steps;
	Steps.Add({ 1, TEXT("tanks take their aquascape from their setup (version 1 saves held none)."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (Tank.IsValid() && Tank->Type == EJson::Object)
			{
				Tank->AsObject()->SetBoolField(TEXT("scape_from_setup"), true);
				Tank->AsObject()->SetArrayField(TEXT("scape"), TArray<TSharedPtr<FJsonValue>>());
			}
		}
		return true;
	} });
	Steps.Add({ 2, TEXT("plants grow (version 2 saves held no plant growth): each tank's plants are planted again by its tank, as grown as its setup's plants start."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			TankObject->SetArrayField(TEXT("plants"), TArray<TSharedPtr<FJsonValue>>());
			TankObject->SetNumberField(TEXT("plant_litter_mg"), 0.0);
			TankObject->SetNumberField(TEXT("plant_litter_n_mg_n"), 0.0);
			const TSharedPtr<FJsonObject>* Ledger = nullptr;
			if (TankObject->TryGetObjectField(TEXT("ledger"), Ledger) && Ledger && Ledger->IsValid())
			{
				(*Ledger)->SetNumberField(TEXT("added_with_plants_mg_n"), 0.0);
				(*Ledger)->SetNumberField(TEXT("removed_with_plants_mg_n"), 0.0);
				(*Ledger)->SetNumberField(TEXT("removed_by_trimming_mg_n"), 0.0);
			}
		}
		return true;
	} });
	Steps.Add({ 3, TEXT("algae grow (version 3 saves held no algae): every tank starts with clean glass and no floating algae."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			TankObject->SetNumberField(TEXT("algae_film_mg"), 0.0);
			TankObject->SetNumberField(TEXT("algae_film_n_mg_n"), 0.0);
			const TSharedPtr<FJsonObject>* Water = nullptr;
			if (TankObject->TryGetObjectField(TEXT("water"), Water) && Water && Water->IsValid())
			{
				(*Water)->SetNumberField(TEXT("suspended_algae_mg"), 0.0);
				(*Water)->SetNumberField(TEXT("suspended_algae_n_mg_n"), 0.0);
			}
		}
		return true;
	} });
	Steps.Add({ 4, TEXT("fish health (version 4 saves held none): every fish is healthy and calm, no fish has died, and each tank takes its species' values from the content when it loads."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			TankObject->SetArrayField(TEXT("dead_fish"), {});
			TankObject->SetArrayField(TEXT("species"), {});
			const TArray<TSharedPtr<FJsonValue>>* Fish = nullptr;
			if (TankObject->TryGetArrayField(TEXT("fish"), Fish))
			{
				for (const TSharedPtr<FJsonValue>& One : *Fish)
				{
					if (One.IsValid() && One->Type == EJson::Object)
					{
						One->AsObject()->SetNumberField(TEXT("stress"), 0.0);
						One->AsObject()->SetNumberField(TEXT("health"), 1.0);
						One->AsObject()->SetStringField(TEXT("harm_cause"), TEXT("none"));
					}
				}
			}
			const TSharedPtr<FJsonObject>* Ledger = nullptr;
			if (TankObject->TryGetObjectField(TEXT("ledger"), Ledger) && Ledger && Ledger->IsValid())
			{
				(*Ledger)->SetNumberField(TEXT("added_by_dead_fish_mg_n"), 0.0);
				(*Ledger)->SetNumberField(TEXT("removed_with_dead_fish_mg_n"), 0.0);
			}
		}
		return true;
	} });
	Steps.Add({ 5, FString::Printf(TEXT("carbonate chemistry (version 5 saves held none): every tank's water gets a KH of %g dKH and the dissolved CO2 that keeps its saved pH."), AquariaSave::MigratedKhDkh),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			const TSharedPtr<FJsonObject>* Water = nullptr;
			if (!Tank.IsValid() || Tank->Type != EJson::Object || !Tank->AsObject()->TryGetObjectField(TEXT("water"), Water) || !Water || !Water->IsValid())
			{
				continue; // the reader reports what is missing
			}
			double VolumeL = 0.0;
			double TemperatureC = 0.0;
			double Ph = 0.0;
			const bool bReadable = (*Water)->TryGetNumberField(TEXT("volume_l"), VolumeL)
				&& (*Water)->TryGetNumberField(TEXT("temperature_c"), TemperatureC) && (*Water)->TryGetNumberField(TEXT("ph"), Ph);
			const double AlkalinityMgPerL = AquariaSave::MigratedKhDkh * AquariaUnits::MgCaCO3PerLPerDkh;
			const double Volume = bReadable && FMath::IsFinite(VolumeL) ? FMath::Max(VolumeL, 0.0) : 0.0;
			(*Water)->SetNumberField(TEXT("alkalinity_mg_caco3"), AlkalinityMgPerL * Volume);
			(*Water)->SetNumberField(TEXT("inorganic_carbon_mg_co2"), bReadable ? AquariaCarbonate::InorganicCarbonForPh(AlkalinityMgPerL, Ph, TemperatureC) * Volume : 0.0);
		}
		return true;
	} });
	Steps.Add({ 6, FString::Printf(TEXT("dissolved organics and chemical media (version 6 saves held neither): the water holds no dissolved organics, aquascape items no tannins, "
		"every medium catches particles at %g, and chemical media do nothing until replaced (they held no target)."), AquariaSave::MigratedCaptureEfficiency),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		auto EachObject = [](const FJsonObject& Owner, const TCHAR* Key, TFunctionRef<void(FJsonObject&)> Visit)
		{
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Owner.TryGetArrayField(Key, Items))
			{
				for (const TSharedPtr<FJsonValue>& Item : *Items)
				{
					if (Item.IsValid() && Item->Type == EJson::Object)
					{
						Visit(*Item->AsObject());
					}
				}
			}
		};
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue; // the reader reports what is missing
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			const TSharedPtr<FJsonObject>* Water = nullptr;
			if (TankObject->TryGetObjectField(TEXT("water"), Water) && Water && Water->IsValid())
			{
				(*Water)->SetNumberField(TEXT("dissolved_organics_mg"), 0.0);
			}
			EachObject(*TankObject, TEXT("filters"), [&EachObject](FJsonObject& Filter)
			{
				EachObject(Filter, TEXT("media"), [](FJsonObject& Medium)
				{
					Medium.SetNumberField(TEXT("capture_efficiency"), AquariaSave::MigratedCaptureEfficiency);
					Medium.SetStringField(TEXT("chemical_target"), TEXT("none"));
					Medium.SetNumberField(TEXT("chemical_efficiency"), 0.0);
					Medium.SetNumberField(TEXT("chemical_load"), 0.0);
				});
			});
			EachObject(*TankObject, TEXT("scape"), [](FJsonObject& Item)
			{
				Item.SetNumberField(TEXT("tannin_remaining_mg"), 0.0);
				Item.SetNumberField(TEXT("tannin_release_per_day"), 0.0);
			});
		}
		return true;
	} });
	Steps.Add({ 7, TEXT("heat and heaters (version 7 saves held neither): every tank stands in a room as warm as its water, keeps its temperature until its tank "
		"sets its heat loss, and takes its setup's heaters."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue; // the reader reports what is missing
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			// The room is as warm as the saved water (the reader checks the water's temperature;
			// one it cannot read leaves the room at 25 degC, and the save is refused anyway).
			double TemperatureC = 25.0;
			const TSharedPtr<FJsonObject>* Water = nullptr;
			if (TankObject->TryGetObjectField(TEXT("water"), Water) && Water && Water->IsValid())
			{
				double Saved = 0.0;
				if ((*Water)->TryGetNumberField(TEXT("temperature_c"), Saved) && FMath::IsFinite(Saved))
				{
					TemperatureC = Saved;
				}
			}
			TSharedRef<FJsonObject> Room = MakeShared<FJsonObject>();
			Room->SetNumberField(TEXT("mean_temperature_c"), TemperatureC);
			Room->SetNumberField(TEXT("daily_swing_c"), 0.0);
			Room->SetNumberField(TEXT("warmest_hour"), AquariaSave::MigratedWarmestHour);
			TankObject->SetObjectField(TEXT("room"), Room);
			TankObject->SetNumberField(TEXT("heat_loss_w_per_k"), 0.0);
			TankObject->SetBoolField(TEXT("heaters_from_setup"), true);
			TankObject->SetArrayField(TEXT("heaters"), TArray<TSharedPtr<FJsonValue>>());
		}
		return true;
	} });
	Steps.Add({ 8, TEXT("lights and air pumps as equipment (version 8 saves held neither: every tank was lit by one schedule): every tank takes its setup's "
		"lights and air pumps."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue; // the reader reports what is missing
			}
			const TSharedPtr<FJsonObject> TankObject = Tank->AsObject();
			TankObject->SetBoolField(TEXT("lights_from_setup"), true);
			TankObject->SetArrayField(TEXT("lights"), TArray<TSharedPtr<FJsonValue>>());
			TankObject->SetBoolField(TEXT("air_pumps_from_setup"), true);
			TankObject->SetArrayField(TEXT("air_pumps"), TArray<TSharedPtr<FJsonValue>>());
		}
		return true;
	} });
	Steps.Add({ 9, TEXT("filter types (version 9 filters all had their own pump and a return just under the surface): every filter stirs the surface "
		"as a canister does and is not air-driven."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			const TArray<TSharedPtr<FJsonValue>>* Filters = nullptr;
			if (!Tank.IsValid() || Tank->Type != EJson::Object || !Tank->AsObject()->TryGetArrayField(TEXT("filters"), Filters))
			{
				continue; // the reader reports what is missing
			}
			for (const TSharedPtr<FJsonValue>& Filter : *Filters)
			{
				if (Filter.IsValid() && Filter->Type == EJson::Object)
				{
					Filter->AsObject()->SetNumberField(TEXT("surface_agitation"), 1.0);
					Filter->AsObject()->SetNumberField(TEXT("air_lift_water_per_air"), 0.0);
					Filter->AsObject()->SetNumberField(TEXT("driving_air_lph"), 0.0);
				}
			}
		}
		return true;
	} });
	Steps.Add({ 10, TEXT("automatic feeders (version 10 saves held none): every tank takes its setup's feeders."), [](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue; // the reader reports what is missing
			}
			Tank->AsObject()->SetBoolField(TEXT("feeders_from_setup"), true);
			Tank->AsObject()->SetArrayField(TEXT("feeders"), TArray<TSharedPtr<FJsonValue>>());
		}
		return true;
	} });
	Steps.Add({ 11, TEXT("equipment wear (version 11 equipment did not wear): every part is as new, and takes its model's life when the tank loads."),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		// Sets these fields on every object of a tank's list (the reader reports what is missing).
		const auto SetEach = [](const FJsonObject& Tank, const TCHAR* List, TFunctionRef<void(FJsonObject&)> Set)
		{
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Tank.TryGetArrayField(List, Items))
			{
				for (const TSharedPtr<FJsonValue>& Item : *Items)
				{
					if (Item.IsValid() && Item->Type == EJson::Object)
					{
						Set(*Item->AsObject());
					}
				}
			}
		};
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue;
			}
			FJsonObject& Object = *Tank->AsObject();
			Object.SetBoolField(TEXT("lives_from_models"), true);
			SetEach(Object, TEXT("filters"), [](FJsonObject& Filter) { Filter.SetNumberField(TEXT("pump_life_hours"), 0.0); });
			const auto New = [](const TCHAR* LifeField)
			{
				return [LifeField](FJsonObject& Part)
				{
					Part.SetNumberField(LifeField, 0.0);
					Part.SetNumberField(TEXT("condition"), 1.0);
				};
			};
			SetEach(Object, TEXT("heaters"), New(TEXT("life_hours")));
			SetEach(Object, TEXT("air_pumps"), New(TEXT("life_hours")));
			SetEach(Object, TEXT("feeders"), New(TEXT("life_feedings")));
		}
		return true;
	} });
	Steps.Add({ 12, TEXT("the economy (version 12 saves had none): the player starts with a new game's coins and reputation, and each tank's care is tallied from its current day."),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (!Tank.IsValid() || Tank->Type != EJson::Object)
			{
				continue; // the reader reports what is missing
			}
			FJsonObject& Object = *Tank->AsObject();
			double SimSeconds = 0.0;
			Object.TryGetNumberField(TEXT("sim_time_seconds"), SimSeconds);
			FAquariaCareTally Tally;
			Tally.Day = AquariaUnits::DayNumber(SimSeconds);
			Object.SetObjectField(TEXT("care"), AquariaSaveCodecImpl::WriteCareTally(Tally));
		}
		Root.SetObjectField(TEXT("economy"), AquariaSaveCodecImpl::WriteEconomy(FAquariaEconomyState()));
		return true;
	} });
	Steps.Add({ 13, TEXT("objectives (version 13 saves had none): no objective is complete yet, and every tank starts toward them now."),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			if (Tank.IsValid() && Tank->Type == EJson::Object)
			{
				Tank->AsObject()->SetArrayField(TEXT("objective_streaks"), TArray<TSharedPtr<FJsonValue>>());
			}
		}
		Root.SetObjectField(TEXT("progression"), AquariaSaveCodecImpl::WriteProgression(FAquariaProgressionState()));
		return true;
	} });
	Steps.Add({ 14, TEXT("unlocks (version 14 saves did not keep the highest reputation reached): it starts at the reputation saved, or a new game's if that is lower."),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		const TSharedPtr<FJsonObject>* Progression = nullptr;
		if (!Root.TryGetObjectField(TEXT("progression"), Progression) || !Progression->IsValid())
		{
			OutErrors.Add(TEXT("progression: is missing or not an object."));
			return false;
		}
		double Reputation = AquariaEconomy::StartingReputation;
		const TSharedPtr<FJsonObject>* Economy = nullptr;
		if (Root.TryGetObjectField(TEXT("economy"), Economy) && Economy->IsValid())
		{
			(*Economy)->TryGetNumberField(TEXT("reputation"), Reputation);
		}
		// A reputation the reader will refuse is left for it to report; the peak only has to be sound.
		const double Peak = FMath::IsFinite(Reputation) ? FMath::Clamp(FMath::Max(Reputation, AquariaEconomy::StartingReputation), 0.0, AquariaEconomy::MaxReputation) : AquariaEconomy::StartingReputation;
		(*Progression)->SetNumberField(TEXT("peak_reputation"), Peak);
		return true;
	} });
	Steps.Add({ 15, TEXT("stocked time and bought tanks (version 15 saves scored every hour of a tank's day, with or without fish, and had only the map's tanks): each tank's day so far, and each day in the history, counts as stocked throughout, as it was scored, and no tank was bought."),
		[](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		// The version 15 sums were taken over every sampled second, so counting all of it as stocked keeps the scores as they were.
		auto Stock = [](FJsonObject& Object)
		{
			double Sampled = 0.0;
			Object.TryGetNumberField(TEXT("sampled_seconds"), Sampled);
			Object.SetNumberField(TEXT("stocked_seconds"), Sampled);
		};
		const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
		if (!Root.TryGetArrayField(TEXT("tanks"), Tanks))
		{
			OutErrors.Add(TEXT("tanks: is missing or not a list."));
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Tank : *Tanks)
		{
			const TSharedPtr<FJsonObject>* Care = nullptr;
			if (Tank.IsValid() && Tank->Type == EJson::Object && Tank->AsObject()->TryGetObjectField(TEXT("care"), Care) && Care->IsValid())
			{
				Stock(**Care);
			}
		}
		// No tank had been bought: version 15 had only the map's tanks.
		Root.SetArrayField(TEXT("bought_tanks"), TArray<TSharedPtr<FJsonValue>>());
		const TSharedPtr<FJsonObject>* Economy = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* History = nullptr;
		if (Root.TryGetObjectField(TEXT("economy"), Economy) && Economy->IsValid() && (*Economy)->TryGetArrayField(TEXT("history"), History))
		{
			for (const TSharedPtr<FJsonValue>& Day : *History)
			{
				if (Day.IsValid() && Day->Type == EJson::Object)
				{
					Stock(*Day->AsObject());
				}
			}
		}
		return true;
	} });
	return FAquariaSaveMigrator(AquariaSave::CurrentSchemaVersion, MoveTemp(Steps));
}

FAquariaSaveMigrator::FAquariaSaveMigrator(int32 InCurrentVersion, TArray<FAquariaSaveMigrationStep> InSteps)
	: CurrentVersion(InCurrentVersion)
	, Steps(MoveTemp(InSteps))
{
}

bool FAquariaSaveMigrator::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (CurrentVersion < 1)
	{
		OutErrors.Add(FString::Printf(TEXT("The current save version must be at least 1 (is %d)."), CurrentVersion));
	}
	if (Steps.Num() != FMath::Max(CurrentVersion - 1, 0))
	{
		OutErrors.Add(FString::Printf(TEXT("Versions 1 to %d need %d migration steps; there are %d."), CurrentVersion, FMath::Max(CurrentVersion - 1, 0), Steps.Num()));
	}
	for (int32 Index = 0; Index < Steps.Num(); ++Index)
	{
		if (Steps[Index].FromVersion != Index + 1)
		{
			OutErrors.Add(FString::Printf(TEXT("Migration step %d upgrades version %d; it should upgrade version %d."), Index + 1, Steps[Index].FromVersion, Index + 1));
		}
		if (!Steps[Index].Apply)
		{
			OutErrors.Add(FString::Printf(TEXT("Migration step from version %d has no function."), Steps[Index].FromVersion));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool FAquariaSaveMigrator::Migrate(FJsonObject& Root, TArray<FString>& OutApplied, TArray<FString>& OutErrors) const
{
	int32 Version = 0;
	if (!AquariaSaveCodec::ReadSchemaVersion(Root, Version))
	{
		OutErrors.Add(TEXT("schema_version: is missing or not a whole number."));
		return false;
	}
	if (Version < 1)
	{
		OutErrors.Add(FString::Printf(TEXT("schema_version: %d is not a save version."), Version));
		return false;
	}
	if (Version > CurrentVersion)
	{
		OutErrors.Add(FString::Printf(TEXT("The save was made by a newer version of the game (save version %d; this game reads up to %d)."), Version, CurrentVersion));
		return false;
	}
	while (Version < CurrentVersion)
	{
		const FAquariaSaveMigrationStep* Step = Steps.FindByPredicate([Version](const FAquariaSaveMigrationStep& Candidate) { return Candidate.FromVersion == Version; });
		if (!Step || !Step->Apply)
		{
			OutErrors.Add(FString::Printf(TEXT("There is no migration from save version %d."), Version));
			return false;
		}
		if (!Step->Apply(Root, OutErrors))
		{
			OutErrors.Add(FString::Printf(TEXT("The migration from save version %d failed."), Version));
			return false;
		}
		++Version;
		Root.SetNumberField(TEXT("schema_version"), Version);
		OutApplied.Add(FString::Printf(TEXT("Upgraded the save from version %d to %d: %s"), Version - 1, Version, *Step->Description));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// AquariaSaveCodec

TSharedRef<FJsonObject> AquariaSaveCodec::ToJson(const FAquariaSaveData& Data)
{
	using namespace AquariaSaveCodecImpl;
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), AquariaSave::FormatTag);
	Root->SetNumberField(TEXT("schema_version"), Data.SchemaVersion);
	Root->SetStringField(TEXT("saved_at_utc"), Data.SavedAtUtc.ToIso8601());
	Root->SetStringField(TEXT("game_version"), Data.GameVersion);
	Root->SetStringField(TEXT("map"), Data.MapName);

	TSharedRef<FJsonObject> Clock = MakeShared<FJsonObject>();
	Clock->SetNumberField(TEXT("time_scale"), Data.TimeScale);
	Clock->SetBoolField(TEXT("paused"), Data.bPaused);
	Clock->SetNumberField(TEXT("accumulated_seconds"), Data.AccumulatedSeconds);
	Root->SetObjectField(TEXT("clock"), Clock);

	TArray<TSharedPtr<FJsonValue>> Tanks;
	for (const FAquariaTankState& Tank : Data.Tanks)
	{
		Tanks.Add(ObjectValue(WriteTank(Tank)));
	}
	Root->SetArrayField(TEXT("tanks"), MoveTemp(Tanks));
	Root->SetObjectField(TEXT("economy"), WriteEconomy(Data.Economy));
	Root->SetObjectField(TEXT("progression"), WriteProgression(Data.Progression));
	TArray<TSharedPtr<FJsonValue>> Bought;
	for (const FAquariaBoughtTank& Record : Data.BoughtTanks)
	{
		TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("tank_id"), IdText(Record.TankId));
		Item->SetStringField(TEXT("format"), Record.FormatId.ToString());
		Item->SetNumberField(TEXT("slot"), Record.Slot);
		Bought.Add(ObjectValue(Item));
	}
	Root->SetArrayField(TEXT("bought_tanks"), MoveTemp(Bought));
	return Root;
}

FString AquariaSaveCodec::ToJsonString(const FAquariaSaveData& Data)
{
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(ToJson(Data), Writer);
	return Text;
}

bool AquariaSaveCodec::ReadSchemaVersion(const FJsonObject& Root, int32& OutVersion)
{
	const TSharedPtr<FJsonValue> Value = Root.TryGetField(TEXT("schema_version"));
	if (!Value.IsValid() || Value->Type != EJson::Number)
	{
		return false;
	}
	const double Number = Value->AsNumber();
	if (!FMath::IsFinite(Number) || Number != FMath::FloorToDouble(Number) || Number < MIN_int32 || Number > MAX_int32)
	{
		return false;
	}
	OutVersion = static_cast<int32>(Number);
	return true;
}

bool AquariaSaveCodec::FromJson(const FJsonObject& Root, FAquariaSaveData& OutData, TArray<FString>& OutErrors)
{
	using namespace AquariaSaveCodecImpl;
	const int32 ErrorsBefore = OutErrors.Num();
	OutData = FAquariaSaveData();
	const FReader In{ Root, FString(), OutErrors };

	if (In.String(TEXT("format")) != AquariaSave::FormatTag && Root.HasTypedField(TEXT("format"), EJson::String))
	{
		In.Fail(TEXT("format"), FString::Printf(TEXT("must be \"%s\": this is not an AQUARIA save."), AquariaSave::FormatTag));
	}
	OutData.SchemaVersion = In.Integer(TEXT("schema_version"));
	if (Root.HasTypedField(TEXT("schema_version"), EJson::Number) && OutData.SchemaVersion != AquariaSave::CurrentSchemaVersion)
	{
		In.Fail(TEXT("schema_version"), FString::Printf(TEXT("is %d; this reader expects %d (upgrade the save first)."), OutData.SchemaVersion, AquariaSave::CurrentSchemaVersion));
	}
	const FString SavedAt = In.String(TEXT("saved_at_utc"));
	if (Root.HasTypedField(TEXT("saved_at_utc"), EJson::String) && !FDateTime::ParseIso8601(*SavedAt, OutData.SavedAtUtc))
	{
		In.Fail(TEXT("saved_at_utc"), FString::Printf(TEXT("\"%s\" is not an ISO 8601 date."), *SavedAt));
	}
	OutData.GameVersion = In.String(TEXT("game_version"));
	OutData.MapName = In.String(TEXT("map"));
	In.Child(TEXT("clock"), [&OutData](const FReader& Clock)
	{
		OutData.TimeScale = Clock.Number(TEXT("time_scale"));
		OutData.bPaused = Clock.Bool(TEXT("paused"));
		OutData.AccumulatedSeconds = Clock.Number(TEXT("accumulated_seconds"));
		if (Clock.Object.HasTypedField(TEXT("time_scale"), EJson::Number) && (!FMath::IsFinite(OutData.TimeScale) || OutData.TimeScale <= 0.0))
		{
			Clock.Fail(TEXT("time_scale"), FString::Printf(TEXT("must be greater than 0 (is %g)."), OutData.TimeScale));
		}
		if (Clock.Object.HasTypedField(TEXT("accumulated_seconds"), EJson::Number) && (!FMath::IsFinite(OutData.AccumulatedSeconds) || OutData.AccumulatedSeconds < 0.0))
		{
			Clock.Fail(TEXT("accumulated_seconds"), FString::Printf(TEXT("must be at least 0 (is %g)."), OutData.AccumulatedSeconds));
		}
	});
	In.Each(TEXT("tanks"), [&OutData](const FReader& Item) { ReadTank(Item, OutData.Tanks.AddDefaulted_GetRef()); });
	In.Child(TEXT("economy"), [&OutData](const FReader& Economy)
	{
		OutData.Economy = FAquariaEconomyState();
		OutData.Economy.Funds = Economy.Number(TEXT("funds"));
		OutData.Economy.Reputation = Economy.Number(TEXT("reputation"));
		Economy.Each(TEXT("history"), [&OutData](const FReader& Item)
		{
			FAquariaCareDay& Day = OutData.Economy.History.AddDefaulted_GetRef();
			Day.TankId = Item.Id(TEXT("tank_id"));
			Day.Day = Item.Integer(TEXT("day"));
			Day.SampledSeconds = Item.Number(TEXT("sampled_seconds"));
			Day.StockedSeconds = Item.Number(TEXT("stocked_seconds"));
			Day.WaterScore = Item.Number(TEXT("water_score"));
			Day.FishScore = Item.Number(TEXT("fish_score"));
			Day.Deaths = Item.Integer(TEXT("deaths"));
			Day.Care = Item.Number(TEXT("care"));
			Day.ReputationFactor = Item.Number(TEXT("reputation_factor"));
			Day.Income = Item.Number(TEXT("income"));
		});
		Economy.Each(TEXT("transactions"), [&OutData](const FReader& Item)
		{
			FAquariaTransaction& Transaction = OutData.Economy.Transactions.AddDefaulted_GetRef();
			Transaction.SimSeconds = Item.Number(TEXT("sim_seconds"));
			Transaction.Day = Item.Integer(TEXT("day"));
			const FString Kind = Item.String(TEXT("kind"));
			if (Item.Object.HasTypedField(TEXT("kind"), EJson::String) && !TransactionFromWord(Kind, Transaction.Kind))
			{
				Item.Fail(TEXT("kind"), FString::Printf(TEXT("\"%s\" is not a transaction kind (income, purchase, service, supplies or reward)."), *Kind));
			}
			Transaction.Amount = Item.Number(TEXT("amount"));
			// An empty id is a transaction for no tank.
			if (!Item.String(TEXT("tank_id")).IsEmpty())
			{
				Transaction.TankId = Item.Id(TEXT("tank_id"));
			}
			Transaction.Label = Item.String(TEXT("label"));
		});
	});
	In.Child(TEXT("progression"), [&OutData](const FReader& Progression)
	{
		Progression.Each(TEXT("completed"), [&OutData](const FReader& Item)
		{
			FAquariaObjectiveCompletion& Entry = OutData.Progression.Completed.AddDefaulted_GetRef();
			Entry.ObjectiveId = Item.Name(TEXT("objective_id"));
			Entry.TankId = Item.Id(TEXT("tank_id"));
			Entry.SimSeconds = Item.Number(TEXT("sim_seconds"));
			Entry.Day = Item.Integer(TEXT("day"));
			Entry.RewardCoins = Item.Number(TEXT("reward_coins"));
			Entry.RewardReputation = Item.Number(TEXT("reward_reputation"));
		});
		OutData.Progression.PeakReputation = Progression.Number(TEXT("peak_reputation"));
	});
	In.Each(TEXT("bought_tanks"), [&OutData](const FReader& Item)
	{
		FAquariaBoughtTank& Record = OutData.BoughtTanks.AddDefaulted_GetRef();
		Record.TankId = Item.Id(TEXT("tank_id"));
		Record.FormatId = Item.Name(TEXT("format"));
		Record.Slot = Item.Integer(TEXT("slot"));
	});

	if (OutErrors.Num() == ErrorsBefore)
	{
		AquariaEconomy::Validate(OutData.Economy, OutErrors);
		AquariaObjectives::ValidateProgression(OutData.Progression, OutErrors);
		// The values are checked once the shape is right, so each problem is reported once.
		for (int32 Index = 0; Index < OutData.Tanks.Num(); ++Index)
		{
			TArray<FString> TankErrors;
			AquariaStateValidation::ValidateTank(OutData.Tanks[Index], TankErrors);
			for (const FString& Error : TankErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("tanks[%d]: %s"), Index, *Error));
			}
		}
		CheckIdsUniqueAcrossTanks(OutData.Tanks, OutErrors);
		CheckBoughtTanks(OutData, OutErrors);
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaSaveCodec::FromJsonString(const FString& Text, const FAquariaSaveMigrator& Migrator, FAquariaSaveData& OutData, TArray<FString>& OutNotes, TArray<FString>& OutErrors)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutErrors.Add(FString::Printf(TEXT("The file is not valid JSON (%s)."), *Reader->GetErrorMessage()));
		return false;
	}
	if (!Root->HasTypedField(TEXT("format"), EJson::String) || Root->GetStringField(TEXT("format")) != AquariaSave::FormatTag)
	{
		OutErrors.Add(FString::Printf(TEXT("format: must be \"%s\": this is not an AQUARIA save."), AquariaSave::FormatTag));
		return false;
	}
	if (!Migrator.Migrate(*Root, OutNotes, OutErrors))
	{
		return false;
	}
	return FromJson(*Root, OutData, OutErrors);
}

EAquariaSaveFileState AquariaSaveCodec::Classify(const FString& Text, const FAquariaSaveMigrator& Migrator)
{
	{
		FAquariaSaveData Ignored;
		TArray<FString> IgnoredNotes;
		TArray<FString> IgnoredErrors;
		if (FromJsonString(Text, Migrator, Ignored, IgnoredNotes, IgnoredErrors))
		{
			return EAquariaSaveFileState::Usable;
		}
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	int32 Version = 0;
	if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid()
		&& Root->HasTypedField(TEXT("format"), EJson::String) && Root->GetStringField(TEXT("format")) == AquariaSave::FormatTag
		&& ReadSchemaVersion(*Root, Version) && Version > Migrator.GetCurrentVersion())
	{
		return EAquariaSaveFileState::FromNewerGame;
	}
	return EAquariaSaveFileState::Damaged;
}

FAquariaSaveSummary AquariaSaveCodec::Summarize(const FAquariaSaveData& Data, const FString& Slot, bool bFromBackup, EAquariaSaveFileState LatestState)
{
	FAquariaSaveSummary Summary;
	Summary.Slot = Slot;
	Summary.SchemaVersion = Data.SchemaVersion;
	Summary.SavedAtUtc = Data.SavedAtUtc;
	Summary.MapName = Data.MapName;
	Summary.TankCount = Data.Tanks.Num();
	Summary.SimTimeSeconds = Data.Tanks.Num() > 0 ? Data.Tanks[0].SimTimeSeconds : 0.0;
	Summary.bFromBackup = bFromBackup;
	Summary.LatestState = bFromBackup ? LatestState : EAquariaSaveFileState::Usable;
	return Summary;
}
