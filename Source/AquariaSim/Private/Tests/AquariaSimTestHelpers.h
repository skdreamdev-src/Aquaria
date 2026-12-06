#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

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

	// Indices of the media slots in MakeCompactCanisterSpec().
	inline constexpr int32 SpongeSlot = 0;
	inline constexpr int32 RingsSlot = 1;
	inline constexpr int32 CarbonSlot = 2;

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

		FAquariaMediaSlotSpec Carbon;
		Carbon.MediaId = TEXT("media.example.activated_carbon");
		Carbon.Process = EAquariaFilterProcess::Chemical;
		Carbon.ChemicalCapacity = 40.0;

		Spec.MediaSlots = { Sponge, Rings, Carbon };
		return Spec;
	}

	inline FAquariaTankState MakeTank(double VolumeL = 250.0)
	{
		return FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), VolumeL, 25.0, 7.2);
	}

	inline FAquariaTankState MakeTankWithFilter(bool bWithBiology = true)
	{
		FAquariaTankState Tank = MakeTank();
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(bWithBiology), FGuid::NewGuid());
		return Tank;
	}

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
			&& Check(TEXT("SuspendedDegradableMg"), W.SuspendedDegradableMg, 0.0, Inf)
			&& Check(TEXT("SuspendedInertMg"), W.SuspendedInertMg, 0.0, Inf)
			&& Check(TEXT("SuspendedOrganicNMgN"), W.SuspendedOrganicNMgN, 0.0, Inf);
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			bValid = bValid && Check(TEXT("Fish.PendingExcretionMgN"), Fish.PendingExcretionMgN, 0.0, Inf)
				&& Check(TEXT("Fish.Hunger"), Fish.Hunger, 0.0, 1.0);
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
					&& Check(TEXT("Slot.NobMaturity"), Slot.NobMaturity, 0.0, 1.0);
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
			&& Same(TEXT("SuspendedDegradableMg"), A.Water.SuspendedDegradableMg, B.Water.SuspendedDegradableMg)
			&& Same(TEXT("SuspendedInertMg"), A.Water.SuspendedInertMg, B.Water.SuspendedInertMg)
			&& Same(TEXT("SuspendedOrganicNMgN"), A.Water.SuspendedOrganicNMgN, B.Water.SuspendedOrganicNMgN)
			&& A.Fish.Num() == B.Fish.Num() && A.Filters.Num() == B.Filters.Num();
		for (int32 Index = 0; bSame && Index < A.Fish.Num(); ++Index)
		{
			bSame = Same(TEXT("Fish.Hunger"), A.Fish[Index].Hunger, B.Fish[Index].Hunger)
				&& Same(TEXT("Fish.PendingExcretionMgN"), A.Fish[Index].PendingExcretionMgN, B.Fish[Index].PendingExcretionMgN);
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
					&& Same(TEXT("Slot.NobMaturity"), SA.NobMaturity, SB.NobMaturity);
			}
		}
		if (!bSame && OutDifference.IsEmpty())
		{
			OutDifference = TEXT("Different number of fish, filters or media slots");
		}
		return bSame;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
