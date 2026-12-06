#include "AquariaStateValidation.h"

#include "AquariaEconomy.h"
#include "AquariaObjectives.h"
#include "AquariaScapeState.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"

namespace AquariaStateValidationImpl
{
	/** Collects problems under a location prefix ("Tank 1a2b3c4d, fish 2: "). */
	struct FChecker
	{
		TArray<FString>& Errors;
		FString Where;

		void Fail(const FString& Message) const
		{
			Errors.Add(FString::Printf(TEXT("%s: %s"), *Where, *Message));
		}

		void Finite(const TCHAR* Name, double Value) const
		{
			if (!FMath::IsFinite(Value))
			{
				Fail(FString::Printf(TEXT("%s is not a number."), Name));
			}
		}

		void NonNegative(const TCHAR* Name, double Value) const
		{
			if (!FMath::IsFinite(Value) || Value < 0.0)
			{
				Fail(FString::Printf(TEXT("%s must be a number of at least 0 (is %g)."), Name, Value));
			}
		}

		void Positive(const TCHAR* Name, double Value) const
		{
			if (!FMath::IsFinite(Value) || Value <= 0.0)
			{
				Fail(FString::Printf(TEXT("%s must be greater than 0 (is %g)."), Name, Value));
			}
		}

		void Within(const TCHAR* Name, double Value, double Min, double Max) const
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
			{
				Fail(FString::Printf(TEXT("%s must be within %g..%g (is %g)."), Name, Min, Max, Value));
			}
		}

		void Id(const TCHAR* Name, const FGuid& Value) const
		{
			if (!Value.IsValid())
			{
				Fail(FString::Printf(TEXT("%s is missing."), Name));
			}
		}

		void ContentId(const TCHAR* Name, FName Value) const
		{
			if (Value.IsNone())
			{
				Fail(FString::Printf(TEXT("%s is missing."), Name));
			}
		}

		/** Records Value in Seen; fails if it was there already. */
		void Unique(const TCHAR* Kind, const FGuid& Value, TSet<FGuid>& Seen) const
		{
			if (Value.IsValid())
			{
				bool bAlreadyThere = false;
				Seen.Add(Value, &bAlreadyThere);
				if (bAlreadyThere)
				{
					Fail(FString::Printf(TEXT("%s id %s is used more than once."), Kind, *Value.ToString(EGuidFormats::DigitsWithHyphensLower)));
				}
			}
		}
	};

	FString ShortId(const FGuid& Id)
	{
		return Id.IsValid() ? Id.ToString(EGuidFormats::Digits).Left(8).ToLower() : FString(TEXT("(no id)"));
	}
}

bool AquariaStateValidation::ValidateTank(const FAquariaTankState& Tank, TArray<FString>& OutErrors)
{
	using namespace AquariaStateValidationImpl;
	const int32 ErrorsBefore = OutErrors.Num();
	const FString TankWhere = FString::Printf(TEXT("Tank %s"), *ShortId(Tank.TankId));

	const FChecker TankCheck{ OutErrors, TankWhere };
	TankCheck.Id(TEXT("TankId"), Tank.TankId);
	TankCheck.NonNegative(TEXT("SimTimeSeconds"), Tank.SimTimeSeconds);
	if (Tank.InvalidValueCorrections < 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("InvalidValueCorrections must be at least 0 (is %d)."), Tank.InvalidValueCorrections));
	}

	const FAquariaWaterState& Water = Tank.Water;
	const FChecker WaterCheck{ OutErrors, TankWhere + TEXT(", water") };
	WaterCheck.Positive(TEXT("VolumeL"), Water.VolumeL);
	WaterCheck.Within(TEXT("TemperatureC"), Water.TemperatureC, 0.0, MaxTemperatureC);
	WaterCheck.Within(TEXT("Ph"), Water.Ph, 0.0, 14.0);
	WaterCheck.Within(TEXT("AlkalinityMgCaCO3 per litre"), Water.GetAlkalinityMgPerL(), MinAlkalinityMgPerL, MaxAlkalinityMgPerL);
	WaterCheck.NonNegative(TEXT("InorganicCarbonMgCO2"), Water.InorganicCarbonMgCO2);
	WaterCheck.NonNegative(TEXT("AmmoniaMgN"), Water.AmmoniaMgN);
	WaterCheck.NonNegative(TEXT("NitriteMgN"), Water.NitriteMgN);
	WaterCheck.NonNegative(TEXT("NitrateMgN"), Water.NitrateMgN);
	WaterCheck.NonNegative(TEXT("DissolvedOxygenMg"), Water.DissolvedOxygenMg);
	WaterCheck.NonNegative(TEXT("SuspendedDegradableMg"), Water.SuspendedDegradableMg);
	WaterCheck.NonNegative(TEXT("SuspendedInertMg"), Water.SuspendedInertMg);
	WaterCheck.NonNegative(TEXT("SuspendedOrganicNMgN"), Water.SuspendedOrganicNMgN);
	WaterCheck.NonNegative(TEXT("SuspendedAlgaeMg"), Water.SuspendedAlgaeMg);
	WaterCheck.NonNegative(TEXT("SuspendedAlgaeNMgN"), Water.SuspendedAlgaeNMgN);
	WaterCheck.NonNegative(TEXT("DissolvedOrganicsMg"), Water.DissolvedOrganicsMg);

	const FAquariaNitrogenLedger& Ledger = Tank.Ledger;
	const FChecker LedgerCheck{ OutErrors, TankWhere + TEXT(", nitrogen ledger") };
	LedgerCheck.NonNegative(TEXT("AddedAsFoodMgN"), Ledger.AddedAsFoodMgN);
	LedgerCheck.NonNegative(TEXT("BasalExcretionMgN"), Ledger.BasalExcretionMgN);
	LedgerCheck.NonNegative(TEXT("AddedBySourceWaterMgN"), Ledger.AddedBySourceWaterMgN);
	LedgerCheck.NonNegative(TEXT("RetainedByFishMgN"), Ledger.RetainedByFishMgN);
	LedgerCheck.NonNegative(TEXT("RemovedByWaterChangeMgN"), Ledger.RemovedByWaterChangeMgN);
	LedgerCheck.NonNegative(TEXT("RemovedByMaintenanceMgN"), Ledger.RemovedByMaintenanceMgN);
	LedgerCheck.NonNegative(TEXT("SanitizeCorrectionMgN"), Ledger.SanitizeCorrectionMgN);
	LedgerCheck.NonNegative(TEXT("AddedWithPlantsMgN"), Ledger.AddedWithPlantsMgN);
	LedgerCheck.NonNegative(TEXT("RemovedWithPlantsMgN"), Ledger.RemovedWithPlantsMgN);
	LedgerCheck.NonNegative(TEXT("RemovedByTrimmingMgN"), Ledger.RemovedByTrimmingMgN);
	LedgerCheck.NonNegative(TEXT("AddedByDeadFishMgN"), Ledger.AddedByDeadFishMgN);
	LedgerCheck.NonNegative(TEXT("RemovedWithDeadFishMgN"), Ledger.RemovedWithDeadFishMgN);

	TSet<FGuid> FishIds;
	for (int32 Index = 0; Index < Tank.Fish.Num(); ++Index)
	{
		const FAquariaFishState& Fish = Tank.Fish[Index];
		const FChecker FishCheck{ OutErrors, FString::Printf(TEXT("%s, fish %d (%s)"), *TankWhere, Index + 1, *ShortId(Fish.FishId)) };
		FishCheck.Id(TEXT("FishId"), Fish.FishId);
		FishCheck.Unique(TEXT("Fish"), Fish.FishId, FishIds);
		FishCheck.ContentId(TEXT("SpeciesId"), Fish.SpeciesId);
		FishCheck.NonNegative(TEXT("BodyMassG"), Fish.BodyMassG);
		FishCheck.Within(TEXT("Hunger"), Fish.Hunger, 0.0, 1.0);
		FishCheck.NonNegative(TEXT("PendingExcretionMgN"), Fish.PendingExcretionMgN);
		FishCheck.Within(TEXT("Stress"), Fish.Stress, 0.0, 1.0);
		// A living fish has some health: at 0 it would have died in the step that took it there.
		if (!FMath::IsFinite(Fish.Health) || Fish.Health <= 0.0 || Fish.Health > 1.0)
		{
			FishCheck.Fail(FString::Printf(TEXT("Health must be above 0 and at most 1 (is %g)."), Fish.Health));
		}
	}
	// Dead fish keep their ids, which no living fish may share.
	for (int32 Index = 0; Index < Tank.DeadFish.Num(); ++Index)
	{
		const FAquariaDeadFish& Body = Tank.DeadFish[Index];
		const FChecker BodyCheck{ OutErrors, FString::Printf(TEXT("%s, dead fish %d (%s)"), *TankWhere, Index + 1, *ShortId(Body.FishId)) };
		BodyCheck.Id(TEXT("FishId"), Body.FishId);
		BodyCheck.Unique(TEXT("Fish"), Body.FishId, FishIds);
		BodyCheck.ContentId(TEXT("SpeciesId"), Body.SpeciesId);
		BodyCheck.NonNegative(TEXT("BodyMassG"), Body.BodyMassG);
		BodyCheck.NonNegative(TEXT("RemainingMg"), Body.RemainingMg);
		BodyCheck.NonNegative(TEXT("NitrogenMgN"), Body.NitrogenMgN);
		BodyCheck.NonNegative(TEXT("DiedAtSimSeconds"), Body.DiedAtSimSeconds);
	}
	TSet<FName> SpeciesIds;
	for (int32 Index = 0; Index < Tank.Species.Num(); ++Index)
	{
		const FAquariaTankSpecies& Entry = Tank.Species[Index];
		const FChecker SpeciesCheck{ OutErrors, FString::Printf(TEXT("%s, species %d (%s)"), *TankWhere, Index + 1, *Entry.SpeciesId.ToString()) };
		TArray<FString> EntryErrors;
		if (!Entry.Validate(EntryErrors))
		{
			for (const FString& Error : EntryErrors)
			{
				SpeciesCheck.Fail(Error);
			}
		}
		bool bAlreadyIn = false;
		SpeciesIds.Add(Entry.SpeciesId, &bAlreadyIn);
		if (bAlreadyIn)
		{
			SpeciesCheck.Fail(TEXT("The species is listed twice."));
		}
	}

	// Filters, heaters, lights and air pumps share one id space within a tank (as the host's
	// IsIdInUse does across tanks), so an action naming an id finds one piece of equipment.
	TSet<FGuid> EquipmentIds;
	TSet<FGuid> SlotIds;
	for (int32 FilterIndex = 0; FilterIndex < Tank.Filters.Num(); ++FilterIndex)
	{
		const FAquariaFilterState& Filter = Tank.Filters[FilterIndex];
		const FString FilterWhere = FString::Printf(TEXT("%s, filter %d (%s)"), *TankWhere, FilterIndex + 1, *ShortId(Filter.FilterId));
		const FChecker FilterCheck{ OutErrors, FilterWhere };
		FilterCheck.Id(TEXT("FilterId"), Filter.FilterId);
		FilterCheck.Unique(TEXT("Filter"), Filter.FilterId, EquipmentIds);
		if (Filter.TankId != Tank.TankId)
		{
			FilterCheck.Fail(FString::Printf(TEXT("is assigned to tank %s, not this tank."), *ShortId(Filter.TankId)));
		}
		FilterCheck.ContentId(TEXT("ModelId"), Filter.ModelId);
		FilterCheck.NonNegative(TEXT("NominalFlowLph"), Filter.NominalFlowLph);
		FilterCheck.NonNegative(TEXT("PowerW"), Filter.PowerW);
		FilterCheck.NonNegative(TEXT("RatedTankVolumeL"), Filter.RatedTankVolumeL);
		FilterCheck.Within(TEXT("MediaResistanceFactor"), Filter.MediaResistanceFactor, 0.0, 1.0);
		FilterCheck.Within(TEXT("PumpCondition"), Filter.PumpCondition, 0.0, 1.0);
		FilterCheck.NonNegative(TEXT("CurrentFlowLph"), Filter.CurrentFlowLph);
		FilterCheck.NonNegative(TEXT("EnergyUsedWh"), Filter.EnergyUsedWh);
		FilterCheck.Within(TEXT("SurfaceAgitation"), Filter.SurfaceAgitation, 0.0, FAquariaFilterModelSpec::MaxSurfaceAgitation);
		FilterCheck.Within(TEXT("AirLiftWaterPerAir"), Filter.AirLiftWaterPerAir, 0.0, FAquariaFilterModelSpec::MaxAirLiftWaterPerAir);
		FilterCheck.NonNegative(TEXT("DrivingAirLph"), Filter.DrivingAirLph);
		FilterCheck.Within(TEXT("PumpLifeHours"), Filter.PumpLifeHours, 0.0, AquariaWear::MaxLifeHours);

		for (int32 SlotIndex = 0; SlotIndex < Filter.MediaSlots.Num(); ++SlotIndex)
		{
			const FAquariaMediaSlotState& Slot = Filter.MediaSlots[SlotIndex];
			const FChecker SlotCheck{ OutErrors, FString::Printf(TEXT("%s, medium %d (%s)"), *FilterWhere, SlotIndex + 1, *ShortId(Slot.SlotId)) };
			SlotCheck.Id(TEXT("SlotId"), Slot.SlotId);
			SlotCheck.Unique(TEXT("Media slot"), Slot.SlotId, SlotIds);
			SlotCheck.ContentId(TEXT("MediaId"), Slot.MediaId);
			if (Slot.Process != EAquariaFilterProcess::Mechanical && Slot.Process != EAquariaFilterProcess::Biological && Slot.Process != EAquariaFilterProcess::Chemical)
			{
				SlotCheck.Fail(FString::Printf(TEXT("Process %d is not a filtration process."), static_cast<int32>(Slot.Process)));
			}
			SlotCheck.NonNegative(TEXT("DebrisCapacityMg"), Slot.DebrisCapacityMg);
			SlotCheck.Within(TEXT("CaptureEfficiency"), Slot.CaptureEfficiency, 0.0, 1.0);
			SlotCheck.NonNegative(TEXT("BioCapacityMgNPerDay"), Slot.BioCapacityMgNPerDay);
			SlotCheck.NonNegative(TEXT("ChemicalCapacity"), Slot.ChemicalCapacity);
			SlotCheck.Within(TEXT("ChemicalEfficiency"), Slot.ChemicalEfficiency, 0.0, 1.0);
			SlotCheck.NonNegative(TEXT("ChemicalLoad"), Slot.ChemicalLoad);
			if (Slot.ChemicalTarget != EAquariaChemicalTarget::None && Slot.ChemicalTarget != EAquariaChemicalTarget::DissolvedOrganics && Slot.ChemicalTarget != EAquariaChemicalTarget::Ammonia)
			{
				SlotCheck.Fail(FString::Printf(TEXT("ChemicalTarget %d is not a target."), static_cast<int32>(Slot.ChemicalTarget)));
			}
			else if (Slot.ChemicalTarget != EAquariaChemicalTarget::None && Slot.Process != EAquariaFilterProcess::Chemical)
			{
				SlotCheck.Fail(TEXT("Only a chemical medium may have a ChemicalTarget."));
			}
			// A medium cannot hold more than it can take up (a little over, from rounding, is fine).
			if (FMath::IsFinite(Slot.ChemicalLoad) && FMath::IsFinite(Slot.ChemicalCapacity) && Slot.ChemicalLoad > Slot.ChemicalCapacity * (1.0 + 1e-9) + 1e-9)
			{
				SlotCheck.Fail(FString::Printf(TEXT("ChemicalLoad %g is more than its ChemicalCapacity %g."), Slot.ChemicalLoad, Slot.ChemicalCapacity));
			}
			SlotCheck.NonNegative(TEXT("DebrisDegradableMg"), Slot.DebrisDegradableMg);
			SlotCheck.NonNegative(TEXT("DebrisInertMg"), Slot.DebrisInertMg);
			SlotCheck.NonNegative(TEXT("DebrisOrganicNMgN"), Slot.DebrisOrganicNMgN);
			SlotCheck.Within(TEXT("AobMaturity"), Slot.AobMaturity, 0.0, 1.0);
			SlotCheck.Within(TEXT("NobMaturity"), Slot.NobMaturity, 0.0, 1.0);
			SlotCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Slot.InstalledAtSimSeconds);
		}
	}

	// The day's care tally (M17).
	AquariaEconomy::ValidateTally(Tank.Care, Tank.SimTimeSeconds, TankWhere, OutErrors);
	AquariaObjectives::ValidateStreaks(Tank.ObjectiveStreaks, Tank.SimTimeSeconds, TankWhere, OutErrors);

	// Heat (M12): the room, the heat loss and the heaters.
	Tank.Room.Validate(TankWhere + TEXT(", room"), OutErrors);
	TankCheck.Within(TEXT("HeatLossWPerK"), Tank.HeatLossWPerK, 0.0, MaxHeatLossWPerK);
	if (Tank.bHeatersFromSetup && Tank.Heaters.Num() > 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("has %d heaters but is marked to take its heaters from its setup."), Tank.Heaters.Num()));
	}
	for (int32 Index = 0; Index < Tank.Heaters.Num(); ++Index)
	{
		const FAquariaHeaterState& Heater = Tank.Heaters[Index];
		const FString HeaterWhere = FString::Printf(TEXT("%s, heater %d (%s)"), *TankWhere, Index + 1, *ShortId(Heater.HeaterId));
		const FChecker HeaterCheck{ OutErrors, HeaterWhere };
		HeaterCheck.Id(TEXT("HeaterId"), Heater.HeaterId);
		HeaterCheck.Unique(TEXT("Heater"), Heater.HeaterId, EquipmentIds);
		FAquariaHeaterSpec Model;
		Model.ModelId = Heater.ModelId;
		Model.PowerW = Heater.PowerW;
		Model.MinSetpointC = Heater.MinSetpointC;
		Model.MaxSetpointC = Heater.MaxSetpointC;
		Model.ThermostatBandC = Heater.ThermostatBandC;
		Model.LifeHours = Heater.LifeHours;
		FAquariaTankSimulator::IsUsableHeater(Model, HeaterWhere, OutErrors);
		HeaterCheck.Within(TEXT("Condition"), Heater.Condition, 0.0, 1.0);
		if (FMath::IsFinite(Heater.MinSetpointC) && FMath::IsFinite(Heater.MaxSetpointC) && Heater.MinSetpointC <= Heater.MaxSetpointC)
		{
			HeaterCheck.Within(TEXT("SetpointC"), Heater.SetpointC, Heater.MinSetpointC, Heater.MaxSetpointC);
		}
		HeaterCheck.NonNegative(TEXT("EnergyUsedWh"), Heater.EnergyUsedWh);
		HeaterCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Heater.InstalledAtSimSeconds);
	}

	// Lights and air pumps (M13).
	if (Tank.bLightsFromSetup && Tank.Lights.Num() > 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("has %d lights but is marked to take its lights from its setup."), Tank.Lights.Num()));
	}
	for (int32 Index = 0; Index < Tank.Lights.Num(); ++Index)
	{
		const FAquariaLightState& Light = Tank.Lights[Index];
		const FString LightWhere = FString::Printf(TEXT("%s, light %d (%s)"), *TankWhere, Index + 1, *ShortId(Light.LightId));
		const FChecker LightCheck{ OutErrors, LightWhere };
		LightCheck.Id(TEXT("LightId"), Light.LightId);
		LightCheck.Unique(TEXT("Light"), Light.LightId, EquipmentIds);
		FAquariaLightSpec Model;
		Model.ModelId = Light.ModelId;
		Model.PowerW = Light.PowerW;
		Model.Intensity = Light.Intensity;
		FAquariaTankSimulator::IsUsableLight(Model, LightWhere, OutErrors);
		LightCheck.Within(TEXT("OnHour"), Light.OnHour, 0.0, 24.0);
		LightCheck.Within(TEXT("OffHour"), Light.OffHour, 0.0, 24.0);
		LightCheck.NonNegative(TEXT("EnergyUsedWh"), Light.EnergyUsedWh);
		LightCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Light.InstalledAtSimSeconds);
	}
	if (Tank.bAirPumpsFromSetup && Tank.AirPumps.Num() > 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("has %d air pumps but is marked to take its air pumps from its setup."), Tank.AirPumps.Num()));
	}
	for (int32 Index = 0; Index < Tank.AirPumps.Num(); ++Index)
	{
		const FAquariaAirPumpState& Pump = Tank.AirPumps[Index];
		const FString PumpWhere = FString::Printf(TEXT("%s, air pump %d (%s)"), *TankWhere, Index + 1, *ShortId(Pump.AirPumpId));
		const FChecker PumpCheck{ OutErrors, PumpWhere };
		PumpCheck.Id(TEXT("AirPumpId"), Pump.AirPumpId);
		PumpCheck.Unique(TEXT("Air pump"), Pump.AirPumpId, EquipmentIds);
		FAquariaAirPumpSpec Model;
		Model.ModelId = Pump.ModelId;
		Model.PowerW = Pump.PowerW;
		Model.AirflowLph = Pump.AirflowLph;
		Model.LifeHours = Pump.LifeHours;
		FAquariaTankSimulator::IsUsableAirPump(Model, PumpWhere, OutErrors);
		PumpCheck.Within(TEXT("Condition"), Pump.Condition, 0.0, 1.0);
		if (!IsAirPumpMode(Pump.Mode))
		{
			PumpCheck.Fail(FString::Printf(TEXT("Mode %d is not a mode."), int32(Pump.Mode)));
		}
		PumpCheck.NonNegative(TEXT("EnergyUsedWh"), Pump.EnergyUsedWh);
		PumpCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Pump.InstalledAtSimSeconds);
	}

	// Automatic feeders (M15).
	if (Tank.bFeedersFromSetup && Tank.Feeders.Num() > 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("has %d feeders but is marked to take its feeders from its setup."), Tank.Feeders.Num()));
	}
	for (int32 Index = 0; Index < Tank.Feeders.Num(); ++Index)
	{
		const FAquariaFeederState& Feeder = Tank.Feeders[Index];
		const FString FeederWhere = FString::Printf(TEXT("%s, feeder %d (%s)"), *TankWhere, Index + 1, *ShortId(Feeder.FeederId));
		const FChecker FeederCheck{ OutErrors, FeederWhere };
		FeederCheck.Id(TEXT("FeederId"), Feeder.FeederId);
		FeederCheck.Unique(TEXT("Feeder"), Feeder.FeederId, EquipmentIds);
		const FAquariaFeederSpec Model = Feeder.GetSpec();
		if (FAquariaTankSimulator::IsUsableFeeder(Model, FeederWhere, OutErrors))
		{
			FeederCheck.Within(TEXT("FoodInHopperMg"), Feeder.FoodInHopperMg, 0.0, Feeder.HopperCapacityMg);
			FeederCheck.Within(TEXT("PortionMg"), Feeder.PortionMg, Feeder.MinPortionMg, Feeder.MaxPortionMg);
			FAquariaTankSimulator::IsValidFeedingSchedule(Feeder.FeedingHours, Feeder.MaxFeedingsPerDay, FeederWhere, OutErrors);
		}
		if (Feeder.FeedingsGiven < 0 || Feeder.FeedingsMissed < 0)
		{
			FeederCheck.Fail(FString::Printf(TEXT("feeding counts must not be negative (given %d, missed %d)."), Feeder.FeedingsGiven, Feeder.FeedingsMissed));
		}
		FeederCheck.NonNegative(TEXT("FoodDispensedMg"), Feeder.FoodDispensedMg);
		FeederCheck.Within(TEXT("Condition"), Feeder.Condition, 0.0, 1.0);
		FeederCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Feeder.InstalledAtSimSeconds);
	}

	TSet<FGuid> ItemIds;
	if (Tank.bScapeFromSetup && Tank.ScapeItems.Num() > 0)
	{
		TankCheck.Fail(FString::Printf(TEXT("has %d aquascape items but is marked to take its aquascape from its setup."), Tank.ScapeItems.Num()));
	}
	for (int32 Index = 0; Index < Tank.ScapeItems.Num(); ++Index)
	{
		const FAquariaScapeItemState& Item = Tank.ScapeItems[Index];
		const FString ItemWhere = FString::Printf(TEXT("%s, aquascape item %d (%s)"), *TankWhere, Index + 1, *ShortId(Item.ItemId));
		ValidateScapeItem(Item, ItemWhere, OutErrors);
		FChecker{ OutErrors, ItemWhere }.Unique(TEXT("Aquascape item"), Item.ItemId, ItemIds);
	}

	TankCheck.NonNegative(TEXT("PlantLitterMg"), Tank.PlantLitterMg);
	TankCheck.NonNegative(TEXT("PlantLitterNMgN"), Tank.PlantLitterNMgN);
	TankCheck.NonNegative(TEXT("AlgaeFilmMg"), Tank.AlgaeFilmMg);
	TankCheck.NonNegative(TEXT("AlgaeFilmNMgN"), Tank.AlgaeFilmNMgN);

	TSet<FGuid> PlantItemIds;
	for (int32 Index = 0; Index < Tank.Plants.Num(); ++Index)
	{
		const FAquariaPlantState& Plant = Tank.Plants[Index];
		const FString PlantWhere = FString::Printf(TEXT("%s, plant %d (%s)"), *TankWhere, Index + 1, *ShortId(Plant.ItemId));
		const FChecker PlantCheck{ OutErrors, PlantWhere };
		PlantCheck.Id(TEXT("ItemId"), Plant.ItemId);
		PlantCheck.Unique(TEXT("Plant item"), Plant.ItemId, PlantItemIds);
		if (Plant.ItemId.IsValid() && !Tank.FindScapeItem(Plant.ItemId))
		{
			PlantCheck.Fail(TEXT("belongs to no aquascape item of this tank."));
		}
		Plant.Spec.Validate(PlantWhere + TEXT(", spec"), OutErrors);
		PlantCheck.Positive(TEXT("FullDryMassMg"), Plant.FullDryMassMg);
		PlantCheck.NonNegative(TEXT("DryMassMg"), Plant.DryMassMg);
		PlantCheck.NonNegative(TEXT("NitrogenMgN"), Plant.NitrogenMgN);
		PlantCheck.NonNegative(TEXT("PlantedAtSimSeconds"), Plant.PlantedAtSimSeconds);
		if (FMath::IsFinite(Plant.FullDryMassMg) && Plant.FullDryMassMg > 0.0 && FMath::IsFinite(Plant.DryMassMg) && Plant.GetFullness() > MaxPlantFullness)
		{
			PlantCheck.Fail(FString::Printf(TEXT("is %g times its full-grown size; at most %g is accepted."), Plant.GetFullness(), MaxPlantFullness));
		}
	}

	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaStateValidation::ValidateScapeItem(const FAquariaScapeItemState& Item, const FString& Where, TArray<FString>& OutErrors)
{
	using namespace AquariaStateValidationImpl;
	const int32 ErrorsBefore = OutErrors.Num();
	const FChecker Check{ OutErrors, Where };
	Check.Id(TEXT("ItemId"), Item.ItemId);
	Check.ContentId(TEXT("DefinitionId"), Item.DefinitionId);
	Check.Within(TEXT("PositionCm.X"), Item.PositionCm.X, -MaxScapeCoordinateCm, MaxScapeCoordinateCm);
	Check.Within(TEXT("PositionCm.Y"), Item.PositionCm.Y, -MaxScapeCoordinateCm, MaxScapeCoordinateCm);
	Check.Within(TEXT("PositionCm.Z"), Item.PositionCm.Z, -MaxScapeCoordinateCm, MaxScapeCoordinateCm);
	Check.Finite(TEXT("YawDeg"), Item.YawDeg);
	Check.NonNegative(TEXT("TanninRemainingMg"), Item.TanninRemainingMg);
	Check.Within(TEXT("TanninReleasePerDay"), Item.TanninReleasePerDay, 0.0, 1.0);
	if (!FMath::IsFinite(Item.Scale) || Item.Scale <= 0.0 || Item.Scale > MaxScapeScale)
	{
		Check.Fail(FString::Printf(TEXT("Scale must be greater than 0 and at most %g (is %g)."), MaxScapeScale, Item.Scale));
	}
	return OutErrors.Num() == ErrorsBefore;
}
