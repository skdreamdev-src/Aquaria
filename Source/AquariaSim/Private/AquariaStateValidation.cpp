#include "AquariaStateValidation.h"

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
	WaterCheck.NonNegative(TEXT("AmmoniaMgN"), Water.AmmoniaMgN);
	WaterCheck.NonNegative(TEXT("NitriteMgN"), Water.NitriteMgN);
	WaterCheck.NonNegative(TEXT("NitrateMgN"), Water.NitrateMgN);
	WaterCheck.NonNegative(TEXT("DissolvedOxygenMg"), Water.DissolvedOxygenMg);
	WaterCheck.NonNegative(TEXT("SuspendedDegradableMg"), Water.SuspendedDegradableMg);
	WaterCheck.NonNegative(TEXT("SuspendedInertMg"), Water.SuspendedInertMg);
	WaterCheck.NonNegative(TEXT("SuspendedOrganicNMgN"), Water.SuspendedOrganicNMgN);

	const FAquariaNitrogenLedger& Ledger = Tank.Ledger;
	const FChecker LedgerCheck{ OutErrors, TankWhere + TEXT(", nitrogen ledger") };
	LedgerCheck.NonNegative(TEXT("AddedAsFoodMgN"), Ledger.AddedAsFoodMgN);
	LedgerCheck.NonNegative(TEXT("BasalExcretionMgN"), Ledger.BasalExcretionMgN);
	LedgerCheck.NonNegative(TEXT("AddedBySourceWaterMgN"), Ledger.AddedBySourceWaterMgN);
	LedgerCheck.NonNegative(TEXT("RetainedByFishMgN"), Ledger.RetainedByFishMgN);
	LedgerCheck.NonNegative(TEXT("RemovedByWaterChangeMgN"), Ledger.RemovedByWaterChangeMgN);
	LedgerCheck.NonNegative(TEXT("RemovedByMaintenanceMgN"), Ledger.RemovedByMaintenanceMgN);
	LedgerCheck.NonNegative(TEXT("SanitizeCorrectionMgN"), Ledger.SanitizeCorrectionMgN);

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
	}

	TSet<FGuid> FilterIds;
	TSet<FGuid> SlotIds;
	for (int32 FilterIndex = 0; FilterIndex < Tank.Filters.Num(); ++FilterIndex)
	{
		const FAquariaFilterState& Filter = Tank.Filters[FilterIndex];
		const FString FilterWhere = FString::Printf(TEXT("%s, filter %d (%s)"), *TankWhere, FilterIndex + 1, *ShortId(Filter.FilterId));
		const FChecker FilterCheck{ OutErrors, FilterWhere };
		FilterCheck.Id(TEXT("FilterId"), Filter.FilterId);
		FilterCheck.Unique(TEXT("Filter"), Filter.FilterId, FilterIds);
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
			SlotCheck.NonNegative(TEXT("BioCapacityMgNPerDay"), Slot.BioCapacityMgNPerDay);
			SlotCheck.NonNegative(TEXT("ChemicalCapacity"), Slot.ChemicalCapacity);
			SlotCheck.NonNegative(TEXT("DebrisDegradableMg"), Slot.DebrisDegradableMg);
			SlotCheck.NonNegative(TEXT("DebrisInertMg"), Slot.DebrisInertMg);
			SlotCheck.NonNegative(TEXT("DebrisOrganicNMgN"), Slot.DebrisOrganicNMgN);
			SlotCheck.Within(TEXT("AobMaturity"), Slot.AobMaturity, 0.0, 1.0);
			SlotCheck.Within(TEXT("NobMaturity"), Slot.NobMaturity, 0.0, 1.0);
			SlotCheck.NonNegative(TEXT("InstalledAtSimSeconds"), Slot.InstalledAtSimSeconds);
		}
	}

	return OutErrors.Num() == ErrorsBefore;
}
