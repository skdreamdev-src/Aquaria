#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCarbonate.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"

/** Shared fixtures for AquariaSim automation tests. */
namespace AquariaSimTest
{
	inline constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
	inline constexpr double StepSeconds = 60.0;
	inline constexpr double Hour = AquariaUnits::SecondsPerHour;
	inline constexpr double Day = AquariaUnits::SecondsPerDay;
	/** Carbonate hardness of test tanks' water, dKH (soft tap water: enough buffer for weeks of nitrification). */
	inline constexpr double KhDkh = 2.0;

	// Indices of the media slots in MakeCompactCanisterSpec().
	inline constexpr int32 SpongeSlot = 0;
	inline constexpr int32 RingsSlot = 1;
	inline constexpr int32 CarbonSlot = 2;

	/** Activated carbon for tests (takes up dissolved organics), independent of Data/filter_media.json. Placeholder values. */
	inline FAquariaMediaSlotSpec MakeCarbonSpec(double CapacityMg = 2000.0, double Efficiency = 0.5)
	{
		FAquariaMediaSlotSpec Carbon;
		Carbon.MediaId = TEXT("media.example.activated_carbon");
		Carbon.Process = EAquariaFilterProcess::Chemical;
		Carbon.ChemicalTarget = EAquariaChemicalTarget::DissolvedOrganics;
		Carbon.ChemicalCapacity = CapacityMg;
		Carbon.ChemicalEfficiency = Efficiency;
		return Carbon;
	}

	/** Zeolite for tests (takes up ammonium), independent of Data/filter_media.json. Placeholder values. */
	inline FAquariaMediaSlotSpec MakeZeoliteSpec(double CapacityMgN = 300.0, double Efficiency = 0.5)
	{
		FAquariaMediaSlotSpec Zeolite;
		Zeolite.MediaId = TEXT("media.example.zeolite");
		Zeolite.Process = EAquariaFilterProcess::Chemical;
		Zeolite.ChemicalTarget = EAquariaChemicalTarget::Ammonia;
		Zeolite.ChemicalCapacity = CapacityMgN;
		Zeolite.ChemicalEfficiency = Efficiency;
		return Zeolite;
	}

	/**
	 * A compact canister for tests, in simulation units. Kept independent of the content data
	 * (Data/filter_models.json) so tests do not change when content is tuned. Values are placeholders.
	 */
	inline FAquariaFilterModelSpec MakeCompactCanisterSpec(bool bWithBiology = true)
	{
		FAquariaFilterModelSpec Spec;
		Spec.ModelId = TEXT("filter.example.compact_canister");
		Spec.NominalFlowLph = 700.0;
		Spec.PowerW = 10.0;
		Spec.RatedTankVolumeL = 250.0;

		FAquariaMediaSlotSpec Sponge;
		Sponge.MediaId = TEXT("media.example.coarse_sponge");
		Sponge.Process = EAquariaFilterProcess::Mechanical;
		Sponge.DebrisCapacityMg = 2000.0;
		Sponge.BioCapacityMgNPerDay = bWithBiology ? 15.0 : 0.0;

		FAquariaMediaSlotSpec Rings;
		Rings.MediaId = TEXT("media.example.ceramic_rings");
		Rings.Process = EAquariaFilterProcess::Biological;
		Rings.BioCapacityMgNPerDay = bWithBiology ? 120.0 : 0.0;

		FAquariaMediaSlotSpec Carbon = MakeCarbonSpec();

		Spec.MediaSlots = { Sponge, Rings, Carbon };
		return Spec;
	}

	/** A light for tests, independent of the content data (Data/equipment.json). Intensity 1 is the slice's light. */
	inline FAquariaLightSpec MakeLightSpec(double Intensity = 1.0, double PowerW = 20.0)
	{
		FAquariaLightSpec Spec;
		Spec.ModelId = TEXT("light.example.led_bar");
		Spec.Intensity = Intensity;
		Spec.PowerW = PowerW;
		return Spec;
	}

	/** An air pump for tests, independent of the content data. */
	inline FAquariaAirPumpSpec MakeAirPumpSpec(double AirflowLph = 120.0, double PowerW = 3.0)
	{
		FAquariaAirPumpSpec Spec;
		Spec.ModelId = TEXT("air_pump.example.small");
		Spec.AirflowLph = AirflowLph;
		Spec.PowerW = PowerW;
		return Spec;
	}

	/** A tank with no equipment and no light. */
	inline FAquariaTankState MakeDarkTank(double VolumeL = 250.0)
	{
		return FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), VolumeL, 25.0, 7.2, KhDkh);
	}

	/** A tank with the default light: intensity 1, on 10:00-20:00 (the placeholder schedule before M13). */
	inline FAquariaTankState MakeTank(double VolumeL = 250.0)
	{
		FAquariaTankState Tank = MakeDarkTank(VolumeL);
		FAquariaTankSimulator::InstallLight(Tank, MakeLightSpec(), FGuid::NewGuid(), 10.0, 20.0);
		return Tank;
	}

	inline FAquariaTankState MakeTankWithFilter(bool bWithBiology = true)
	{
		FAquariaTankState Tank = MakeTank();
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(bWithBiology), FGuid::NewGuid());
		return Tank;
	}

	/** A fast-growing plant for tests, independent of the content data (Data/scape_items.json). Placeholder values. */
	inline FAquariaPlantSpec MakePlantSpec(double FullDryMassMg = 2000.0, double MaxGrowthPerDay = 0.3)
	{
		FAquariaPlantSpec Spec;
		Spec.FullDryMassMg = FullDryMassMg;
		Spec.MaxGrowthPerDay = MaxGrowthPerDay;
		Spec.LightHalfSaturation = 0.25;
		Spec.NitrogenFraction = 0.03;
		Spec.MinTemperatureC = 20.0;
		Spec.MaxTemperatureC = 28.0;
		return Spec;
	}

	/** Adds an aquascape item (as construction would) and its plant, Fullness grown. Returns the item id. */
	inline FGuid AddPlantItem(FAquariaTankState& Tank, const FAquariaPlantSpec& Spec, double Fullness, double Scale = 1.0)
	{
		FAquariaScapeItemState& Item = Tank.ScapeItems.AddDefaulted_GetRef();
		Item.ItemId = FGuid::NewGuid();
		Item.DefinitionId = TEXT("scape.example.plant");
		Item.Scale = Scale;
		FAquariaTankSimulator::AddPlant(Tank, Item.ItemId, Spec, Scale, Fullness);
		return Item.ItemId;
	}

	/** Game time at which the (default, placeholder) light is on or off: the game starts at 09:00, the light is on 10:00-20:00. */
	inline double LightsOnTime(int32 DayIndex = 0) { return DayIndex * Day + 2.0 * Hour; }  // 11:00
	inline double LightsOffTime(int32 DayIndex = 0) { return DayIndex * Day + 14.0 * Hour; } // 23:00

	inline void AddFishSchool(FAquariaTankState& Tank, int32 Count, double BodyMassG, double Hunger)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("species.example.community_fish"), BodyMassG, Hunger);
		}
	}

	inline void SetMaturity(FAquariaTankState& Tank, double Aob, double Nob)
	{
		for (FAquariaFilterState& Filter : Tank.Filters)
		{
			FAquariaTankSimulator::SetBacterialMaturity(Filter, Aob, Nob);
		}
	}

	/** Tuning in which algae never grow, for tests that isolate another process (algae have their own tests). */
	inline FAquariaSimTuning WithoutAlgae(FAquariaSimTuning Tuning = FAquariaSimTuning())
	{
		Tuning.AlgaeFilmMaxGrowthPerDay = 0.0;
		Tuning.AlgaeGreenMaxGrowthPerDay = 0.0;
		return Tuning;
	}

	/**
	 * Tuning in which nothing harms fish (they never lose health, so never die), for tests of the
	 * water's chemistry that keep the same fish throughout (fish health has its own tests).
	 */
	inline FAquariaSimTuning WithoutFishHarm(FAquariaSimTuning Tuning = FAquariaSimTuning())
	{
		Tuning.FishHealthLossPerDay = 0.0;
		return Tuning;
	}

	/**
	 * Tuning in which plants never run short of CO2 (a half-saturation near zero), for tests of
	 * plant growth in a bare tank, whose water holds only the air's CO2 since no fish breathe in it
	 * (the CO2 factor has its own checks).
	 */
	inline FAquariaSimTuning WithPlentifulCarbon(FAquariaSimTuning Tuning = FAquariaSimTuning())
	{
		Tuning.PlantCarbonDioxideHalfSaturationMgPerL = 1e-9;
		return Tuning;
	}

	/** Runs whole fixed steps covering Seconds of game time. */
	inline FAquariaStepReport RunFor(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Seconds, double Step = StepSeconds)
	{
		FAquariaStepReport Total;
		const int32 Steps = FMath::RoundToInt32(Seconds / Step);
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			Total.Accumulate(FAquariaTankSimulator::Step(Tank, Tuning, Step));
		}
		return Total;
	}

	/** Returns false and describes the first value that is negative, non-finite or out of range. */
	inline bool IsTankValid(const FAquariaTankState& Tank, FString& OutProblem)
	{
		auto Check = [&OutProblem](const TCHAR* Name, double Value, double Min, double Max) -> bool
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
			{
				OutProblem = FString::Printf(TEXT("%s = %g (allowed %g..%g)"), Name, Value, Min, Max);
				return false;
			}
			return true;
		};
		constexpr double Inf = TNumericLimits<double>::Max();
		const FAquariaWaterState& W = Tank.Water;
		bool bValid = Check(TEXT("AmmoniaMgN"), W.AmmoniaMgN, 0.0, Inf)
			&& Check(TEXT("NitriteMgN"), W.NitriteMgN, 0.0, Inf)
			&& Check(TEXT("NitrateMgN"), W.NitrateMgN, 0.0, Inf)
			&& Check(TEXT("DissolvedOxygenMg"), W.DissolvedOxygenMg, 0.0, Inf)
			&& Check(TEXT("InorganicCarbonMgCO2"), W.InorganicCarbonMgCO2, 0.0, Inf)
			&& Check(TEXT("AlkalinityMgCaCO3"), W.AlkalinityMgCaCO3, -Inf, Inf)
			&& Check(TEXT("Ph"), W.Ph, 0.0, 14.0)
			&& Check(TEXT("SuspendedDegradableMg"), W.SuspendedDegradableMg, 0.0, Inf)
			&& Check(TEXT("SuspendedInertMg"), W.SuspendedInertMg, 0.0, Inf)
			&& Check(TEXT("SuspendedOrganicNMgN"), W.SuspendedOrganicNMgN, 0.0, Inf)
			&& Check(TEXT("PlantLitterMg"), Tank.PlantLitterMg, 0.0, Inf)
			&& Check(TEXT("PlantLitterNMgN"), Tank.PlantLitterNMgN, 0.0, Inf)
			&& Check(TEXT("SuspendedAlgaeMg"), W.SuspendedAlgaeMg, 0.0, Inf)
			&& Check(TEXT("SuspendedAlgaeNMgN"), W.SuspendedAlgaeNMgN, 0.0, Inf)
			&& Check(TEXT("AlgaeFilmMg"), Tank.AlgaeFilmMg, 0.0, Inf)
			&& Check(TEXT("AlgaeFilmNMgN"), Tank.AlgaeFilmNMgN, 0.0, Inf)
			&& Check(TEXT("DissolvedOrganicsMg"), W.DissolvedOrganicsMg, 0.0, Inf);
		for (const FAquariaScapeItemState& Item : Tank.ScapeItems)
		{
			bValid = bValid && Check(TEXT("Item.TanninRemainingMg"), Item.TanninRemainingMg, 0.0, Inf);
		}
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			bValid = bValid && Check(TEXT("Fish.PendingExcretionMgN"), Fish.PendingExcretionMgN, 0.0, Inf)
				&& Check(TEXT("Fish.Hunger"), Fish.Hunger, 0.0, 1.0)
				&& Check(TEXT("Fish.Stress"), Fish.Stress, 0.0, 1.0)
				&& Check(TEXT("Fish.Health"), Fish.Health, UE_SMALL_NUMBER, 1.0);
		}
		for (const FAquariaDeadFish& Body : Tank.DeadFish)
		{
			bValid = bValid && Check(TEXT("DeadFish.RemainingMg"), Body.RemainingMg, 0.0, Inf)
				&& Check(TEXT("DeadFish.NitrogenMgN"), Body.NitrogenMgN, 0.0, Inf);
		}
		for (const FAquariaPlantState& Plant : Tank.Plants)
		{
			bValid = bValid && Check(TEXT("Plant.DryMassMg"), Plant.DryMassMg, 0.0, Inf)
				&& Check(TEXT("Plant.NitrogenMgN"), Plant.NitrogenMgN, 0.0, Inf);
		}
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			bValid = bValid && Check(TEXT("Filter.CurrentFlowLph"), Filter.CurrentFlowLph, 0.0, Inf);
			for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
			{
				bValid = bValid && Check(TEXT("Slot.DebrisDegradableMg"), Slot.DebrisDegradableMg, 0.0, Inf)
					&& Check(TEXT("Slot.DebrisInertMg"), Slot.DebrisInertMg, 0.0, Inf)
					&& Check(TEXT("Slot.DebrisOrganicNMgN"), Slot.DebrisOrganicNMgN, 0.0, Inf)
					&& Check(TEXT("Slot.AobMaturity"), Slot.AobMaturity, 0.0, 1.0)
					&& Check(TEXT("Slot.NobMaturity"), Slot.NobMaturity, 0.0, 1.0)
					&& Check(TEXT("Slot.ChemicalLoad"), Slot.ChemicalLoad, 0.0, FMath::Max(Slot.ChemicalCapacity, 0.0) * (1.0 + 1e-9) + 1e-9);
			}
		}
		return bValid;
	}

	/** Exact (bitwise-equal doubles) comparison of the simulated quantities of two tanks. */
	inline bool AreTanksIdentical(const FAquariaTankState& A, const FAquariaTankState& B, FString& OutDifference)
	{
		auto Same = [&OutDifference](const TCHAR* Name, double X, double Y) -> bool
		{
			if (X != Y)
			{
				OutDifference = FString::Printf(TEXT("%s: %.17g vs %.17g"), Name, X, Y);
				return false;
			}
			return true;
		};
		bool bSame = Same(TEXT("SimTimeSeconds"), A.SimTimeSeconds, B.SimTimeSeconds)
			&& Same(TEXT("AmmoniaMgN"), A.Water.AmmoniaMgN, B.Water.AmmoniaMgN)
			&& Same(TEXT("NitriteMgN"), A.Water.NitriteMgN, B.Water.NitriteMgN)
			&& Same(TEXT("NitrateMgN"), A.Water.NitrateMgN, B.Water.NitrateMgN)
			&& Same(TEXT("DissolvedOxygenMg"), A.Water.DissolvedOxygenMg, B.Water.DissolvedOxygenMg)
			&& Same(TEXT("Ph"), A.Water.Ph, B.Water.Ph)
			&& Same(TEXT("AlkalinityMgCaCO3"), A.Water.AlkalinityMgCaCO3, B.Water.AlkalinityMgCaCO3)
			&& Same(TEXT("InorganicCarbonMgCO2"), A.Water.InorganicCarbonMgCO2, B.Water.InorganicCarbonMgCO2)
			&& Same(TEXT("SuspendedDegradableMg"), A.Water.SuspendedDegradableMg, B.Water.SuspendedDegradableMg)
			&& Same(TEXT("SuspendedInertMg"), A.Water.SuspendedInertMg, B.Water.SuspendedInertMg)
			&& Same(TEXT("SuspendedOrganicNMgN"), A.Water.SuspendedOrganicNMgN, B.Water.SuspendedOrganicNMgN)
			&& Same(TEXT("PlantLitterMg"), A.PlantLitterMg, B.PlantLitterMg)
			&& Same(TEXT("PlantLitterNMgN"), A.PlantLitterNMgN, B.PlantLitterNMgN)
			&& Same(TEXT("SuspendedAlgaeMg"), A.Water.SuspendedAlgaeMg, B.Water.SuspendedAlgaeMg)
			&& Same(TEXT("SuspendedAlgaeNMgN"), A.Water.SuspendedAlgaeNMgN, B.Water.SuspendedAlgaeNMgN)
			&& Same(TEXT("AlgaeFilmMg"), A.AlgaeFilmMg, B.AlgaeFilmMg)
			&& Same(TEXT("AlgaeFilmNMgN"), A.AlgaeFilmNMgN, B.AlgaeFilmNMgN)
			&& Same(TEXT("DissolvedOrganicsMg"), A.Water.DissolvedOrganicsMg, B.Water.DissolvedOrganicsMg)
			&& Same(TEXT("Ledger.AddedAsFoodMgN"), A.Ledger.AddedAsFoodMgN, B.Ledger.AddedAsFoodMgN)
			&& Same(TEXT("Ledger.BasalExcretionMgN"), A.Ledger.BasalExcretionMgN, B.Ledger.BasalExcretionMgN)
			&& Same(TEXT("Ledger.AddedBySourceWaterMgN"), A.Ledger.AddedBySourceWaterMgN, B.Ledger.AddedBySourceWaterMgN)
			&& Same(TEXT("Ledger.RetainedByFishMgN"), A.Ledger.RetainedByFishMgN, B.Ledger.RetainedByFishMgN)
			&& Same(TEXT("Ledger.RemovedByWaterChangeMgN"), A.Ledger.RemovedByWaterChangeMgN, B.Ledger.RemovedByWaterChangeMgN)
			&& Same(TEXT("Ledger.RemovedByMaintenanceMgN"), A.Ledger.RemovedByMaintenanceMgN, B.Ledger.RemovedByMaintenanceMgN)
			&& Same(TEXT("Ledger.AddedWithPlantsMgN"), A.Ledger.AddedWithPlantsMgN, B.Ledger.AddedWithPlantsMgN)
			&& Same(TEXT("Ledger.RemovedWithPlantsMgN"), A.Ledger.RemovedWithPlantsMgN, B.Ledger.RemovedWithPlantsMgN)
			&& Same(TEXT("Ledger.RemovedByTrimmingMgN"), A.Ledger.RemovedByTrimmingMgN, B.Ledger.RemovedByTrimmingMgN)
			&& Same(TEXT("Ledger.SanitizeCorrectionMgN"), A.Ledger.SanitizeCorrectionMgN, B.Ledger.SanitizeCorrectionMgN)
			&& Same(TEXT("Ledger.AddedByDeadFishMgN"), A.Ledger.AddedByDeadFishMgN, B.Ledger.AddedByDeadFishMgN)
			&& Same(TEXT("Ledger.RemovedWithDeadFishMgN"), A.Ledger.RemovedWithDeadFishMgN, B.Ledger.RemovedWithDeadFishMgN)
			&& A.Fish.Num() == B.Fish.Num() && A.Filters.Num() == B.Filters.Num() && A.Plants.Num() == B.Plants.Num()
			&& A.DeadFish.Num() == B.DeadFish.Num() && A.Species.Num() == B.Species.Num() && A.ScapeItems.Num() == B.ScapeItems.Num();
		for (int32 Index = 0; bSame && Index < A.ScapeItems.Num(); ++Index)
		{
			bSame = Same(TEXT("ScapeItem.TanninRemainingMg"), A.ScapeItems[Index].TanninRemainingMg, B.ScapeItems[Index].TanninRemainingMg)
				&& Same(TEXT("ScapeItem.TanninReleasePerDay"), A.ScapeItems[Index].TanninReleasePerDay, B.ScapeItems[Index].TanninReleasePerDay);
			if (bSame && A.ScapeItems[Index] != B.ScapeItems[Index])
			{
				OutDifference = FString::Printf(TEXT("Aquascape item %d: placement differs"), Index);
				bSame = false;
			}
		}
		for (int32 Index = 0; bSame && Index < A.DeadFish.Num(); ++Index)
		{
			const FAquariaDeadFish& DA = A.DeadFish[Index];
			const FAquariaDeadFish& DB = B.DeadFish[Index];
			bSame = Same(TEXT("DeadFish.RemainingMg"), DA.RemainingMg, DB.RemainingMg)
				&& Same(TEXT("DeadFish.NitrogenMgN"), DA.NitrogenMgN, DB.NitrogenMgN)
				&& Same(TEXT("DeadFish.BodyMassG"), DA.BodyMassG, DB.BodyMassG)
				&& Same(TEXT("DeadFish.DiedAtSimSeconds"), DA.DiedAtSimSeconds, DB.DiedAtSimSeconds);
			if (bSame && (DA.FishId != DB.FishId || DA.SpeciesId != DB.SpeciesId || DA.Cause != DB.Cause))
			{
				OutDifference = FString::Printf(TEXT("Dead fish %d: id, species or cause differs"), Index);
				bSame = false;
			}
		}
		for (int32 Index = 0; bSame && Index < A.Species.Num(); ++Index)
		{
			const FAquariaTankSpecies& SA = A.Species[Index];
			const FAquariaTankSpecies& SB = B.Species[Index];
			bSame = Same(TEXT("Species.AdultLengthCm"), SA.AdultLengthCm, SB.AdultLengthCm)
				&& Same(TEXT("Species.Aggression"), SA.Aggression, SB.Aggression)
				&& Same(TEXT("Species.AdultBodyMassG"), SA.Sim.AdultBodyMassG, SB.Sim.AdultBodyMassG)
				&& Same(TEXT("Species.TemperatureMin"), SA.Sim.TemperatureC.Min, SB.Sim.TemperatureC.Min)
				&& Same(TEXT("Species.TemperatureMax"), SA.Sim.TemperatureC.Max, SB.Sim.TemperatureC.Max)
				&& Same(TEXT("Species.TemperaturePreferred"), SA.Sim.TemperatureC.Preferred, SB.Sim.TemperatureC.Preferred)
				&& Same(TEXT("Species.PhMin"), SA.Sim.Ph.Min, SB.Sim.Ph.Min)
				&& Same(TEXT("Species.PhMax"), SA.Sim.Ph.Max, SB.Sim.Ph.Max)
				&& Same(TEXT("Species.PhPreferred"), SA.Sim.Ph.Preferred, SB.Sim.Ph.Preferred);
			if (bSame && (SA.SpeciesId != SB.SpeciesId || SA.SocialGroupMinimum != SB.SocialGroupMinimum))
			{
				OutDifference = FString::Printf(TEXT("Species %d: id or group minimum differs"), Index);
				bSame = false;
			}
		}
		for (int32 Index = 0; bSame && Index < A.Plants.Num(); ++Index)
		{
			bSame = Same(TEXT("Plant.DryMassMg"), A.Plants[Index].DryMassMg, B.Plants[Index].DryMassMg)
				&& Same(TEXT("Plant.NitrogenMgN"), A.Plants[Index].NitrogenMgN, B.Plants[Index].NitrogenMgN)
				&& Same(TEXT("Plant.FullDryMassMg"), A.Plants[Index].FullDryMassMg, B.Plants[Index].FullDryMassMg)
				&& Same(TEXT("Plant.PlantedAtSimSeconds"), A.Plants[Index].PlantedAtSimSeconds, B.Plants[Index].PlantedAtSimSeconds);
			if (bSame && (A.Plants[Index].ItemId != B.Plants[Index].ItemId || A.Plants[Index].Spec != B.Plants[Index].Spec))
			{
				OutDifference = FString::Printf(TEXT("Plant %d: item id or spec differs"), Index);
				bSame = false;
			}
		}
		for (int32 Index = 0; bSame && Index < A.Fish.Num(); ++Index)
		{
			bSame = Same(TEXT("Fish.Hunger"), A.Fish[Index].Hunger, B.Fish[Index].Hunger)
				&& Same(TEXT("Fish.PendingExcretionMgN"), A.Fish[Index].PendingExcretionMgN, B.Fish[Index].PendingExcretionMgN)
				&& Same(TEXT("Fish.Stress"), A.Fish[Index].Stress, B.Fish[Index].Stress)
				&& Same(TEXT("Fish.Health"), A.Fish[Index].Health, B.Fish[Index].Health);
		}
		for (int32 FilterIndex = 0; bSame && FilterIndex < A.Filters.Num(); ++FilterIndex)
		{
			const FAquariaFilterState& FA = A.Filters[FilterIndex];
			const FAquariaFilterState& FB = B.Filters[FilterIndex];
			bSame = Same(TEXT("Filter.CurrentFlowLph"), FA.CurrentFlowLph, FB.CurrentFlowLph) && FA.MediaSlots.Num() == FB.MediaSlots.Num();
			for (int32 SlotIndex = 0; bSame && SlotIndex < FA.MediaSlots.Num(); ++SlotIndex)
			{
				const FAquariaMediaSlotState& SA = FA.MediaSlots[SlotIndex];
				const FAquariaMediaSlotState& SB = FB.MediaSlots[SlotIndex];
				bSame = Same(TEXT("Slot.DebrisDegradableMg"), SA.DebrisDegradableMg, SB.DebrisDegradableMg)
					&& Same(TEXT("Slot.DebrisInertMg"), SA.DebrisInertMg, SB.DebrisInertMg)
					&& Same(TEXT("Slot.DebrisOrganicNMgN"), SA.DebrisOrganicNMgN, SB.DebrisOrganicNMgN)
					&& Same(TEXT("Slot.AobMaturity"), SA.AobMaturity, SB.AobMaturity)
					&& Same(TEXT("Slot.NobMaturity"), SA.NobMaturity, SB.NobMaturity)
					&& Same(TEXT("Slot.ChemicalLoad"), SA.ChemicalLoad, SB.ChemicalLoad)
					&& Same(TEXT("Slot.CaptureEfficiency"), SA.CaptureEfficiency, SB.CaptureEfficiency)
					&& Same(TEXT("Slot.ChemicalCapacity"), SA.ChemicalCapacity, SB.ChemicalCapacity)
					&& Same(TEXT("Slot.ChemicalEfficiency"), SA.ChemicalEfficiency, SB.ChemicalEfficiency);
				if (bSame && (SA.ChemicalTarget != SB.ChemicalTarget || SA.MediaId != SB.MediaId))
				{
					OutDifference = FString::Printf(TEXT("Filter %d slot %d: medium or chemical target differs"), FilterIndex, SlotIndex);
					bSame = false;
				}
			}
		}
		if (!bSame && OutDifference.IsEmpty())
		{
			OutDifference = TEXT("Different number of fish, plants, filters or media slots");
		}
		return bSame;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
