// M2 slice scenarios: the startup map's aquarium, built from the real content the way the game
// builds it, run for weeks of game time by the simulation core and kept the way a diligent player
// keeps it in the slice: the Feed command four times a day and a 25% water change every week.
// (Until M10 feeding alone was enough; since the pH follows the KH, the soft slice water runs out
// of KH within weeks without water changes, which SliceTankNoWaterChanges shows.) These are
// balancing tests for the slice content: thresholds state design intent
// (Docs/SIMULATION_MODEL.md), not husbandry advice, and the measured values are logged in the
// test report.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCarbonate.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimulation.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaWaterGuidance.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaUnlockView.h"
#include "UI/AquariaWaterHistory.h"
#include "UI/AquariaWaterView.h"
#include <limits>

namespace AquariaSliceScenario
{
	const TCHAR* const StartupMapObject = TEXT("/Game/Aquaria/Maps/L_Aquarium.L_Aquarium");
	const TCHAR* const DriftwoodObject = TEXT("/Game/Aquaria/Data/Scape/DA_Scape_BranchDriftwood.DA_Scape_BranchDriftwood");

	/** The simulation clock's fixed step, s. */
	constexpr double StepSeconds = 60.0;
	constexpr int32 StepsPerHour = 60;
	constexpr double Day = AquariaUnits::SecondsPerDay;

	/** Hours of the day at which the diligent player feeds one portion. */
	constexpr int32 FeedingHours[] = { 8, 12, 16, 20 };

	// Design intent for an established tank that is kept properly: it reads "zero" ammonia and
	// nitrite, i.e. below 0.25 mg/L (the first step above zero on typical hobby test kits), and
	// keeps dissolved oxygen above 5 mg/L (a common minimum for tropical fish).
	constexpr double SafeAmmoniaNH3MgPerL = 0.25;
	constexpr double SafeNitriteNO2MgPerL = 0.25;
	constexpr double MinHealthyOxygenMgPerL = 5.0;

	double AmmoniaNH3(const FAquariaWaterState& Water) { return Water.GetAmmoniaMgNPerL() * AquariaUnits::NitrogenToAmmoniaNH3; }
	double NitriteNO2(const FAquariaWaterState& Water) { return Water.GetNitriteMgNPerL() * AquariaUnits::NitrogenToNitriteNO2; }
	double NitrateNO3(const FAquariaWaterState& Water) { return Water.GetNitrateMgNPerL() * AquariaUnits::NitrogenToNitrateNO3; }

	/** The startup map's tank, as the game starts it. */
	struct FSliceTank
	{
		FAquariaTankState Start;
		double FeedPortionFraction = 0.0;
		double MinFeedPortionMg = 0.0;
		/** The filter's first mechanical medium (the sponge). */
		int32 SpongeSlot = INDEX_NONE;
		/** The biological medium with the most capacity (the ceramic rings). */
		int32 BioSlot = INDEX_NONE;
		/** The filter media the tank offers (names media in the panels). */
		const UAquariaFilterMediaCatalog* MediaCatalog = nullptr;
		/** The objectives the tank sends to the simulation (M19). */
		const UAquariaObjectiveCatalog* ObjectiveCatalog = nullptr;
		/** The setup's offers that ask for something before they are offered (M20). */
		TArray<FAquariaUnlockable> Offers;
	};

	/** Builds the startup map's tank from its saved setup and content, as AAquariaTankActor does in BeginPlay. */
	bool LoadSliceTank(FAutomationTestBase& Test, FSliceTank& Out)
	{
		const UWorld* World = LoadObject<UWorld>(nullptr, StartupMapObject);
		if (!Test.TestNotNull(TEXT("The startup map loads"), World) || !Test.TestNotNull(TEXT("The startup map has a persistent level"), World->PersistentLevel.Get()))
		{
			return false;
		}
		const AAquariaTankActor* TankActor = nullptr;
		for (const AActor* Actor : World->PersistentLevel->Actors)
		{
			if (const AAquariaTankActor* Candidate = Cast<AAquariaTankActor>(Actor))
			{
				if (TankActor)
				{
					Test.AddError(TEXT("The startup map has more than one aquarium."));
					return false;
				}
				TankActor = Candidate;
			}
		}
		if (!Test.TestNotNull(TEXT("The startup map has an aquarium"), TankActor))
		{
			return false;
		}

		const UAquariaFilterModelDefinition* Model = TankActor->GetFilter() ? TankActor->GetFilter()->FilterModel.Get() : nullptr;
		TArray<FString> Errors;
		TArray<FString> Warnings;
		const bool bValid = AquariaTankSetup::Validate(TankActor->Setup, Model, Errors, Warnings);
		for (const FString& Error : Errors)
		{
			Test.AddError(FString::Printf(TEXT("Startup tank: %s"), *Error));
		}
		if (!bValid || !Model || !Test.TestTrue(TEXT("The startup tank has a valid id"), TankActor->GetTankId().IsValid()))
		{
			return false;
		}

		Out.Start = AquariaTankSetup::BuildInitialState(TankActor->GetTankId(), TankActor->Setup, *Model);
		Out.FeedPortionFraction = TankActor->FeedPortionFractionOfDailyRation;
		Out.MinFeedPortionMg = TankActor->MinFeedPortionMg;
		Out.MediaCatalog = TankActor->GetMediaCatalog();
		Out.ObjectiveCatalog = TankActor->GetObjectiveCatalog();
		Out.Offers = AquariaUnlockView::Gather(TankActor->Setup);
		if (!Test.TestEqual(TEXT("The startup tank has one filter"), Out.Start.Filters.Num(), 1) || !Test.TestTrue(TEXT("The startup tank has fish"), Out.Start.Fish.Num() > 0))
		{
			return false;
		}
		const TArray<FAquariaMediaSlotState>& Slots = Out.Start.Filters[0].MediaSlots;
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].Process == EAquariaFilterProcess::Mechanical && Out.SpongeSlot == INDEX_NONE)
			{
				Out.SpongeSlot = Index;
			}
			if (Slots[Index].Process == EAquariaFilterProcess::Biological && (Out.BioSlot == INDEX_NONE || Slots[Index].BioCapacityMgNPerDay > Slots[Out.BioSlot].BioCapacityMgNPerDay))
			{
				Out.BioSlot = Index;
			}
		}
		return Test.TestTrue(TEXT("The startup filter has a mechanical and a biological medium"), Out.SpongeSlot != INDEX_NONE && Out.BioSlot != INDEX_NONE);
	}

	/** One feeding: the Feed command's rule (AAquariaTankActor::GetFeedPortionMg). */
	double FeedPortionMg(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FSliceTank& Slice)
	{
		return FMath::Max(Slice.FeedPortionFraction * FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning), Slice.MinFeedPortionMg);
	}

	/** Readings at one moment, in display units. */
	struct FReading
	{
		double Day = 0.0;
		/** The water's temperature, degC. */
		double TemperatureC = 0.0;
		double AmmoniaNH3 = 0.0;
		double NitriteNO2 = 0.0;
		double NitrateNO3 = 0.0;
		double OxygenMgPerL = 0.0;
		double Ph = 0.0;
		double KhDkh = 0.0;
		double CarbonDioxideMgPerL = 0.0;
		double ClarityPercent = 0.0;
		double FlowLph = 0.0;
		double CloggingPercent = 0.0;
		double MaturityPercent = 0.0;
		/** Share of the glass the algae film covers, %. */
		double GlassAlgaePercent = 0.0;
		/** Floating algae, mg/L, and the clarity they alone would leave, %. */
		double GreenAlgaeMgPerL = 0.0;
		double GreenClarityPercent = 100.0;
		/** Dissolved organics, and the share of light their tint lets through, %. */
		double OrganicsMgPerL = 0.0;
		double TintClarityPercent = 100.0;
		/** How full the first activated carbon (dissolved organics medium) is, %; -1 without one. */
		double CarbonUsedPercent = -1.0;
		/** Living and dead fish, the lowest health (0..1) and the highest stress (0..1) among the living. */
		int32 LivingFish = 0;
		int32 DeadFish = 0;
		double LowestHealth = 1.0;
		double HighestStress = 0.0;
		/** The water panel's KH trend arrow at the end of a day of RunDays (from its history of the run). */
		EAquariaTrend KhTrend = EAquariaTrend::Unknown;
	};

	FReading Read(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
	{
		FReading Reading;
		Reading.Day = Tank.SimTimeSeconds / Day;
		Reading.TemperatureC = Tank.Water.TemperatureC;
		Reading.AmmoniaNH3 = AmmoniaNH3(Tank.Water);
		Reading.NitriteNO2 = NitriteNO2(Tank.Water);
		Reading.NitrateNO3 = NitrateNO3(Tank.Water);
		Reading.OxygenMgPerL = Tank.Water.GetDissolvedOxygenMgPerL();
		Reading.Ph = Tank.Water.Ph;
		Reading.KhDkh = Tank.Water.GetKhDkh();
		Reading.CarbonDioxideMgPerL = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water);
		Reading.ClarityPercent = FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning);
		Reading.GlassAlgaePercent = 100.0 * FAquariaTankSimulator::GetAlgaeFilmCoverage(Tank, Tuning);
		Reading.GreenAlgaeMgPerL = Tank.Water.GetSuspendedAlgaeMgPerL();
		Reading.GreenClarityPercent = FAquariaTankSimulator::GetAlgaeClarityPercent(Tank.Water, Tuning);
		Reading.OrganicsMgPerL = Tank.Water.GetDissolvedOrganicsMgPerL();
		Reading.TintClarityPercent = 100.0 * FAquariaTankSimulator::GetTintTransmission(Tank.Water, Tuning);
		Reading.LivingFish = Tank.Fish.Num();
		Reading.DeadFish = Tank.DeadFish.Num();
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			Reading.LowestHealth = FMath::Min(Reading.LowestHealth, Fish.Health);
			Reading.HighestStress = FMath::Max(Reading.HighestStress, Fish.Stress);
		}
		if (Tank.Filters.Num() > 0)
		{
			const FAquariaFilterState& Filter = Tank.Filters[0];
			Reading.FlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning);
			Reading.CloggingPercent = 100.0 * FAquariaFiltration::GetMechanicalLoadFraction(Filter);
			Reading.MaturityPercent = 100.0 * FAquariaFiltration::GetBiologicalMaturity(Filter);
			if (const FAquariaMediaSlotState* Carbon = Filter.MediaSlots.FindByPredicate([](const FAquariaMediaSlotState& Slot)
				{
					return Slot.IsActiveChemical() && Slot.ChemicalTarget == EAquariaChemicalTarget::DissolvedOrganics;
				}))
			{
				Reading.CarbonUsedPercent = 100.0 * Carbon->GetChemicalSaturation();
			}
		}
		return Reading;
	}

	FString Describe(const FReading& Reading)
	{
		return FString::Printf(TEXT("Day %4.1f: water %.2f C | ammonia %.3f, nitrite %.3f, nitrate %.1f mg/L | O2 %.2f mg/L | pH %.2f, KH %.2f, CO2 %.2f mg/L | clarity %.0f%% | flow %.0f L/h, clogging %.0f%% | bacteria %.0f%% mature | glass algae %.0f%%, floating algae %.2f mg/L (%.0f%% clear) | organics %.2f mg/L (tint %.1f%% clear)%s | fish %d alive, %d dead, health >= %.2f, stress <= %.2f"),
			Reading.Day, Reading.TemperatureC, Reading.AmmoniaNH3, Reading.NitriteNO2, Reading.NitrateNO3, Reading.OxygenMgPerL, Reading.Ph, Reading.KhDkh, Reading.CarbonDioxideMgPerL,
			Reading.ClarityPercent, Reading.FlowLph, Reading.CloggingPercent, Reading.MaturityPercent,
			Reading.GlassAlgaePercent, Reading.GreenAlgaeMgPerL, Reading.GreenClarityPercent,
			Reading.OrganicsMgPerL, Reading.TintClarityPercent,
			Reading.CarbonUsedPercent < 0.0 ? TEXT("") : *FString::Printf(TEXT(", carbon %.0f%% used"), Reading.CarbonUsedPercent),
			Reading.LivingFish, Reading.DeadFish, Reading.LowestHealth, Reading.HighestStress);
	}

	/** What happened over a run. */
	struct FRun
	{
		double MaxAmmoniaNH3 = 0.0;
		double MaxAmmoniaDay = 0.0;
		double MaxNitriteNO2 = 0.0;
		double MaxNitriteDay = 0.0;
		double MinOxygenMgPerL = std::numeric_limits<double>::max();
		double MinOxygenDay = 0.0;
		/** The pH's range and the lowest KH at the end of a step. */
		double MinPh = 14.0;
		double MaxPh = 0.0;
		double MinKhDkh = std::numeric_limits<double>::max();
		/** The water temperature's range at the ends of the steps, degC. */
		double MinTemperatureC = std::numeric_limits<double>::max();
		double MaxTemperatureC = std::numeric_limits<double>::lowest();
		/** The lowest health and highest stress any living fish had at the end of a step. */
		double LowestHealth = 1.0;
		double HighestStress = 0.0;
		int32 Feedings = 0;
		double FoodMg = 0.0;
		double EatenMg = 0.0;
		double ThroughputMgN = 0.0;
		double WorstImbalanceMgN = 0.0;
		FAquariaStepReport Report;
		/** Readings at the start and at the end of every day: Daily[N] is the end of day N. */
		TArray<FReading> Daily;
	};

	/** True on a feeding hour of the game's clock (which starts at 09:00, so the light's timer and the feedings keep their places in the day). */
	bool IsFeedingHour(const FAquariaTankState& Tank)
	{
		const int64 HourOfDay = FMath::RoundToInt64(AquariaUnits::HourOfDay(Tank.SimTimeSeconds)) % 24;
		for (const int32 FeedingHour : FeedingHours)
		{
			if (HourOfDay == FeedingHour)
			{
				return true;
			}
		}
		return false;
	}

	/** Player care at the start of a day of RunDays (DayIndex counts from 0). */
	using FDailyCare = TFunction<void(FAquariaTankState& Tank, int32 DayIndex)>;

	/** The kept slice's water change, a share of the water. */
	constexpr double KeptWaterChangeFraction = 0.25;

	/** The kept slice's care: a water change at the start of every seventh day (days 6, 13, 20...). */
	FDailyCare WeeklyWaterChange(const FAquariaSimTuning& Tuning, double Fraction = KeptWaterChangeFraction)
	{
		return [&Tuning, Fraction](FAquariaTankState& Tank, int32 DayIndex)
		{
			if (DayIndex % 7 == 6)
			{
				FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, Fraction);
			}
		};
	}

	/**
	 * Care without water changes that keeps the KH up with buffer: each day, doses until the KH is
	 * at least BelowDkh. Runs that study nitrate (algae) use it so that a pH crash does not
	 * confound them.
	 */
	FDailyCare BufferWhenLow(const FAquariaSimTuning& Tuning, double BelowDkh = 0.75)
	{
		return [&Tuning, BelowDkh](FAquariaTankState& Tank, int32 /*DayIndex*/)
		{
			while (Tank.Water.GetKhDkh() < BelowDkh && FAquariaTankSimulator::AddBuffer(Tank, Tuning) > 0.0)
			{
			}
		};
	}

	/** The pH range every species of the tank tolerates (min above max when there is none). */
	FAquariaToleranceRange SharedPhRange(const FAquariaTankState& Tank)
	{
		FAquariaToleranceRange Shared(0.0, 14.0, 7.0);
		for (const FAquariaTankSpecies& Species : Tank.Species)
		{
			Shared.Min = FMath::Max(Shared.Min, Species.Sim.Ph.Min);
			Shared.Max = FMath::Min(Shared.Max, Species.Sim.Ph.Max);
		}
		return Shared;
	}

	/** The first daily reading (0 = the start) that matches, or INDEX_NONE. */
	int32 FirstDay(const FRun& Run, TFunctionRef<bool(const FReading&)> Matches)
	{
		for (int32 DayNumber = 0; DayNumber < Run.Daily.Num(); ++DayNumber)
		{
			if (Matches(Run.Daily[DayNumber]))
			{
				return DayNumber;
			}
		}
		return INDEX_NONE;
	}

	/**
	 * Runs whole days in fixed steps, feeding one portion at each feeding hour (when bFeed) and
	 * giving Care at the start of every day. Records the extremes of every step and checks the
	 * nitrogen balance at the end of every day. The tank's clock must be on a whole hour.
	 */
	FRun RunDays(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FSliceTank& Slice, int32 Days, bool bFeed = true, const FDailyCare& Care = nullptr)
	{
		FRun Run;
		Run.Daily.Add(Read(Tank, Tuning));
		FAquariaWaterHistory History;
		const double SystemStart = Tank.GetSystemNitrogenMgN();
		const double NetStart = Tank.Ledger.GetNetAddedMgN();
		const FAquariaNitrogenLedger LedgerStart = Tank.Ledger;

		for (int32 DayIndex = 0; DayIndex < Days; ++DayIndex)
		{
			if (Care)
			{
				Care(Tank, DayIndex);
			}
			for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
			{
				if (bFeed && IsFeedingHour(Tank))
				{
					const double PortionMg = FeedPortionMg(Tank, Tuning, Slice);
					Run.EatenMg += FAquariaTankSimulator::Feed(Tank, Tuning, PortionMg);
					Run.FoodMg += PortionMg;
					++Run.Feedings;
				}
				for (int32 StepIndex = 0; StepIndex < StepsPerHour; ++StepIndex)
				{
					Run.Report.Accumulate(FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds));
					History.Record(FAquariaWaterSample::FromTank(Tank, Tuning));
					const double Now = Tank.SimTimeSeconds / Day;
					if (AmmoniaNH3(Tank.Water) > Run.MaxAmmoniaNH3)
					{
						Run.MaxAmmoniaNH3 = AmmoniaNH3(Tank.Water);
						Run.MaxAmmoniaDay = Now;
					}
					if (NitriteNO2(Tank.Water) > Run.MaxNitriteNO2)
					{
						Run.MaxNitriteNO2 = NitriteNO2(Tank.Water);
						Run.MaxNitriteDay = Now;
					}
					Run.MinPh = FMath::Min(Run.MinPh, Tank.Water.Ph);
					Run.MaxPh = FMath::Max(Run.MaxPh, Tank.Water.Ph);
					Run.MinKhDkh = FMath::Min(Run.MinKhDkh, Tank.Water.GetKhDkh());
					Run.MinTemperatureC = FMath::Min(Run.MinTemperatureC, Tank.Water.TemperatureC);
					Run.MaxTemperatureC = FMath::Max(Run.MaxTemperatureC, Tank.Water.TemperatureC);
					if (Tank.Water.GetDissolvedOxygenMgPerL() < Run.MinOxygenMgPerL)
					{
						Run.MinOxygenMgPerL = Tank.Water.GetDissolvedOxygenMgPerL();
						Run.MinOxygenDay = Now;
					}
					for (const FAquariaFishState& Fish : Tank.Fish)
					{
						Run.LowestHealth = FMath::Min(Run.LowestHealth, Fish.Health);
						Run.HighestStress = FMath::Max(Run.HighestStress, Fish.Stress);
					}
				}
			}
			const double Imbalance = FMath::Abs((Tank.GetSystemNitrogenMgN() - SystemStart) - (Tank.Ledger.GetNetAddedMgN() - NetStart));
			Run.WorstImbalanceMgN = FMath::Max(Run.WorstImbalanceMgN, Imbalance);
			Run.Daily.Add(Read(Tank, Tuning));
			Run.Daily.Last().KhTrend = History.GetTrend(EAquariaWaterReading::Kh);
		}
		Run.ThroughputMgN = (Tank.Ledger.AddedAsFoodMgN - LedgerStart.AddedAsFoodMgN)
			+ (Tank.Ledger.BasalExcretionMgN - LedgerStart.BasalExcretionMgN)
			+ (Tank.Ledger.AddedBySourceWaterMgN - LedgerStart.AddedBySourceWaterMgN)
			+ (Tank.Ledger.RemovedByWaterChangeMgN - LedgerStart.RemovedByWaterChangeMgN);
		return Run;
	}

	void LogDays(FAutomationTestBase& Test, const TCHAR* Label, const FRun& Run, std::initializer_list<int32> Days)
	{
		for (const int32 DayNumber : Days)
		{
			if (Run.Daily.IsValidIndex(DayNumber))
			{
				Test.AddInfo(FString::Printf(TEXT("%s %s"), Label, *Describe(Run.Daily[DayNumber])));
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s peaks: water %.2f..%.2f C, ammonia %.3f mg/L (day %.2f), nitrite %.3f mg/L (day %.2f), lowest O2 %.2f mg/L (day %.2f), pH %.2f-%.2f, lowest KH %.2f; %d feedings, %.0f of %.0f mg eaten; fish: lowest health %.3f, highest stress %.3f, %d died"),
			Label, Run.MinTemperatureC, Run.MaxTemperatureC, Run.MaxAmmoniaNH3, Run.MaxAmmoniaDay, Run.MaxNitriteNO2, Run.MaxNitriteDay, Run.MinOxygenMgPerL, Run.MinOxygenDay, Run.MinPh, Run.MaxPh, Run.MinKhDkh,
			Run.Feedings, Run.EatenMg, Run.FoodMg, Run.LowestHealth, Run.HighestStress, Run.Report.Deaths.Num()));
	}

	/** Checks that nitrogen balanced every day and that the model never had to clamp a value. */
	void TestModelHealthy(FAutomationTestBase& Test, const TCHAR* Label, const FRun& Run, const FAquariaTankState& Tank)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: nitrogen balances every day (worst %.3g mg N of %.1f mg N)"), Label, Run.WorstImbalanceMgN, Run.ThroughputMgN),
			Run.WorstImbalanceMgN <= 1e-6 * FMath::Max(Run.ThroughputMgN, 1.0));
		Test.TestEqual(FString::Printf(TEXT("%s: no nitrogen created by clamping invalid values"), Label), Tank.Ledger.SanitizeCorrectionMgN, 0.0, 0.0);
		Test.TestEqual(FString::Printf(TEXT("%s: no invalid values corrected"), Label), Tank.InvalidValueCorrections, 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceThirtyDaysTest, "Aquaria.Scenario.SliceTankThirtyDays", AquariaTest::Flags)

bool FAquariaSliceThirtyDaysTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = Slice.Start;
	const FAquariaFilterState& Filter = Tank.Filters[0];
	double FishMassG = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		FishMassG += Fish.BodyMassG;
	}
	AddInfo(FString::Printf(TEXT("Slice tank: %.1f L at %.1f degC, pH %.1f; %d fish, %.1f g; daily ration %.0f mg, portion %.0f mg; filter %s: %.0f L/h, %.0f mg N/day of bacteria"),
		Tank.Water.VolumeL, Tank.Water.TemperatureC, Tank.Water.Ph, Tank.Fish.Num(), FishMassG,
		FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning), FeedPortionMg(Tank, Tuning, Slice),
		*Filter.ModelId.ToString(), Filter.NominalFlowLph, FAquariaFiltration::GetBioCapacityMgNPerDay(Filter)));

	const FRun Run = RunDays(Tank, Tuning, Slice, 30, true, WeeklyWaterChange(Tuning));
	LogDays(*this, TEXT("Kept:"), Run, { 0, 1, 2, 3, 5, 6, 7, 10, 14, 21, 30 });
	if (!TestEqual(TEXT("A reading for every day"), Run.Daily.Num(), 31))
	{
		return false;
	}

	TestTrue(TEXT("Fish fed four default portions a day eat all of it (the Feed command does not pollute the tank)"), Run.EatenMg >= 0.99 * Run.FoodMg);
	TestTrue(FString::Printf(TEXT("Ammonia reads zero on a test kit for 30 days (peak %.3f mg/L as NH3)"), Run.MaxAmmoniaNH3), Run.MaxAmmoniaNH3 < SafeAmmoniaNH3MgPerL);
	TestTrue(FString::Printf(TEXT("Nitrite reads zero on a test kit for 30 days (peak %.3f mg/L as NO2)"), Run.MaxNitriteNO2), Run.MaxNitriteNO2 < SafeNitriteNO2MgPerL);
	TestTrue(FString::Printf(TEXT("Oxygen stays healthy for 30 days (lowest %.2f mg/L)"), Run.MinOxygenMgPerL), Run.MinOxygenMgPerL > MinHealthyOxygenMgPerL);
	const FAquariaWaterGuidance Guidance;
	TestTrue(FString::Printf(TEXT("Weekly water changes keep the KH out of caution (lowest %.2f dKH)"), Run.MinKhDkh), Run.MinKhDkh >= Guidance.KhCautionDkh);
	const FAquariaToleranceRange SharedPh = SharedPhRange(Slice.Start);
	TestTrue(FString::Printf(TEXT("The pH stays within every species' range, day and night (%.2f-%.2f, range %.1f-%.1f)"), Run.MinPh, Run.MaxPh, SharedPh.Min, SharedPh.Max),
		Run.MinPh >= SharedPh.Min && Run.MaxPh <= SharedPh.Max);

	const FReading& Day5 = Run.Daily[5];
	const FReading& Day10 = Run.Daily[10];
	const FReading& Day30 = Run.Daily[30];
	TestTrue(TEXT("Nitrate accumulates: the biological filter makes nitrate and does not remove it"), Day30.NitrateNO3 > Day10.NitrateNO3 && Day10.NitrateNO3 > 0.0);
	TestTrue(TEXT("The bacteria stay established while they are fed"), Day30.MaturityPercent >= 50.0);
	TestTrue(TEXT("A month without maintenance clogs the sponge: flow is below half of nominal by day 30 (the cue to rinse it)"), Day30.FlowLph < 0.5 * Filter.NominalFlowLph);
	TestTrue(TEXT("Clarity is not chemistry: the full sponge lets the water cloud while ammonia and nitrite stay safe"), Day30.ClarityPercent < Day5.ClarityPercent);
	TestTrue(TEXT("The filter used its rated power for 30 days"), FMath::IsNearlyEqual(Filter.EnergyUsedWh, Filter.PowerW * 30.0 * 24.0, 1e-6 * Filter.PowerW * 30.0 * 24.0));
	TestEqual(TEXT("The stocking's three species are in the tank's table, so their fish are judged by their own ranges"), Slice.Start.Species.Num(), 3);
	TestEqual(TEXT("No fish dies in a kept slice tank"), Run.Report.Deaths.Num(), 0);
	TestTrue(FString::Printf(TEXT("Kept fish stay healthy for 30 days (lowest health %.3f, highest stress %.3f)"), Run.LowestHealth, Run.HighestStress),
		Run.LowestHealth >= 0.99 && Run.HighestStress < 0.25);
	TestModelHealthy(*this, TEXT("30 days"), Run, Tank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceNoWaterChangesTest, "Aquaria.Scenario.SliceTankNoWaterChanges", AquariaTest::Flags)

bool FAquariaSliceNoWaterChangesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	const FAquariaToleranceRange SharedPh = SharedPhRange(Slice.Start);

	// Fed, never given a water change: the filter's bacteria use up the soft water's KH, and once
	// it is gone the pH falls ("old tank syndrome"), stalling the bacteria and harming the fish.
	FAquariaTankState Tank = Slice.Start;
	const FRun Run = RunDays(Tank, Tuning, Slice, 42);
	LogDays(*this, TEXT("Fed only:"), Run, { 7, 14, 17, 21, 24, 28, 35, 42 });
	if (!TestEqual(TEXT("A reading for every day"), Run.Daily.Num(), 43))
	{
		return false;
	}
	TestModelHealthy(*this, TEXT("Fed only"), Run, Tank);
	const int32 KhCautionDay = FirstDay(Run, [&Guidance](const FReading& R) { return R.KhDkh < Guidance.KhCautionDkh; });
	const int32 KhDangerDay = FirstDay(Run, [&Guidance](const FReading& R) { return R.KhDkh < Guidance.KhDangerDkh; });
	const int32 AcidDay = FirstDay(Run, [&SharedPh](const FReading& R) { return R.Ph < SharedPh.Min; });
	const int32 HarmDay = FirstDay(Run, [](const FReading& R) { return R.LowestHealth < 0.99 || R.DeadFish > 0; });
	AddInfo(FString::Printf(TEXT("Fed only: KH below %.2f dKH on day %d, below %.2f on day %d; pH below %.1f on day %d; first fish harmed on day %d; %d of %d fish died"),
		Guidance.KhCautionDkh, KhCautionDay, Guidance.KhDangerDkh, KhDangerDay, SharedPh.Min, AcidDay, HarmDay, Run.Report.Deaths.Num(), Slice.Start.Fish.Num()));

	TestTrue(TEXT("Without water changes the KH runs low (caution) within three weeks"), KhCautionDay != INDEX_NONE && KhCautionDay <= 21);
	TestTrue(TEXT("...and the panel warns at least three days before any fish is harmed"), KhCautionDay != INDEX_NONE && (HarmDay == INDEX_NONE || HarmDay >= KhCautionDay + 3));
	TestTrue(FString::Printf(TEXT("Once the KH is gone the pH crashes (lowest %.2f)"), Run.MinPh), Run.MinPh < SharedPh.Min && AcidDay != INDEX_NONE);
	TestTrue(TEXT("...after the KH has run out, not before"), AcidDay != INDEX_NONE && KhDangerDay != INDEX_NONE && AcidDay >= KhDangerDay);
	// Nitrification stalls on the way down (stopping at pH 5), so the bacteria cannot drive the pH
	// much lower; only the CO2 trapped in the acid water takes it a little further.
	TestTrue(TEXT("...and bottoms out above pH 4.5"), Run.MinPh > 4.5);
	TestTrue(TEXT("The crash harms the fish"), HarmDay != INDEX_NONE);
	if (KhCautionDay == INDEX_NONE)
	{
		return true;
	}
	// The KH reading's trend arrow shows the slow fall before the band does.
	int32 FallingDays = 0;
	for (int32 DayNumber = 1; DayNumber <= KhCautionDay; ++DayNumber)
	{
		FallingDays += Run.Daily[DayNumber].KhTrend == EAquariaTrend::Falling ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("Fed only: the KH arrow pointed down at the end of %d of the %d days before the KH warning"), FallingDays, KhCautionDay));
	TestTrue(TEXT("When the KH warning appears, its trend arrow points down"), Run.Daily[KhCautionDay].KhTrend == EAquariaTrend::Falling);
	TestTrue(TEXT("...as it did on most days before"), FallingDays * 2 > KhCautionDay);

	// Rescued at the warning: a 25% water change and one buffer dose, then the weekly change.
	FAquariaTankState Rescued = Slice.Start;
	const FRun Before = RunDays(Rescued, Tuning, Slice, KhCautionDay);
	const double KhAtWarning = Rescued.Water.GetKhDkh();
	FAquariaTankSimulator::ApplyWaterChange(Rescued, Tuning, KeptWaterChangeFraction);
	const double AddedDkh = FAquariaTankSimulator::AddBuffer(Rescued, Tuning);
	AddInfo(FString::Printf(TEXT("Rescue on day %d: KH %.2f dKH, after the water change and %.2f dKH of buffer %.2f dKH, pH %.2f"),
		KhCautionDay, KhAtWarning, AddedDkh, Rescued.Water.GetKhDkh(), Rescued.Water.Ph));
	const FRun RescueRun = RunDays(Rescued, Tuning, Slice, 21, true, WeeklyWaterChange(Tuning));
	LogDays(*this, TEXT("Rescued:"), RescueRun, { 1, 7, 14, 21 });
	TestModelHealthy(*this, TEXT("Rescued"), RescueRun, Rescued);
	TestTrue(TEXT("The buffer dose raised the KH"), AddedDkh > 0.0);
	TestTrue(FString::Printf(TEXT("Rescued, the KH stays out of caution (lowest %.2f dKH)"), RescueRun.MinKhDkh), RescueRun.MinKhDkh >= Guidance.KhCautionDkh);
	// The buffer's extra KH lifts the light hours' pH a little: it may touch caution, never danger.
	TestTrue(FString::Printf(TEXT("...the pH never goes beyond caution for any species (%.2f-%.2f)"), RescueRun.MinPh, RescueRun.MaxPh),
		RescueRun.MinPh >= SharedPh.Min - Guidance.PhMargin && RescueRun.MaxPh <= SharedPh.Max + Guidance.PhMargin);
	TestTrue(FString::Printf(TEXT("...the fish stay healthy (lowest health %.3f, highest stress %.3f)"), FMath::Min(Before.LowestHealth, RescueRun.LowestHealth), RescueRun.HighestStress),
		Before.LowestHealth >= 0.99 && RescueRun.LowestHealth >= 0.99 && RescueRun.HighestStress < 0.25);
	TestEqual(TEXT("...and no fish dies"), Before.Report.Deaths.Num() + RescueRun.Report.Deaths.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceFilterOutageTest, "Aquaria.Scenario.SliceTankFilterOutage", AquariaTest::Flags)

bool FAquariaSliceFilterOutageTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;

	FAquariaTankState Powered = Slice.Start;
	const FRun PoweredRun = RunDays(Powered, Tuning, Slice, 3);
	FAquariaTankState Outage = Slice.Start;
	Outage.Filters[0].bPowered = false;
	const FRun OutageRun = RunDays(Outage, Tuning, Slice, 3);
	LogDays(*this, TEXT("Powered:"), PoweredRun, { 3 });
	LogDays(*this, TEXT("Outage:"), OutageRun, { 1, 2, 3 });
	if (!TestEqual(TEXT("A reading for every day"), OutageRun.Daily.Num(), 4))
	{
		return false;
	}

	const FReading& PoweredDay3 = PoweredRun.Daily[3];
	const FReading& OutageDay3 = OutageRun.Daily[3];
	TestEqual(TEXT("An unpowered filter does not nitrify"), OutageRun.Report.AmmoniaOxidizedMgN + OutageRun.Report.NitriteOxidizedMgN, 0.0, 0.0);
	TestEqual(TEXT("An unpowered filter captures no particulates"), OutageRun.Report.SolidsCapturedMg, 0.0, 0.0);
	TestEqual(TEXT("An unpowered filter uses no energy"), Outage.Filters[0].EnergyUsedWh, 0.0, 0.0);
	TestTrue(FString::Printf(TEXT("Without the filter, ammonia shows on a test kit within 3 days (%.3f mg/L as NH3)"), OutageDay3.AmmoniaNH3), OutageDay3.AmmoniaNH3 > 2.0 * SafeAmmoniaNH3MgPerL);
	TestTrue(TEXT("The filter is what keeps ammonia down (at least 4x the powered tank's peak)"), OutageDay3.AmmoniaNH3 >= 4.0 * PoweredRun.MaxAmmoniaNH3);
	TestTrue(TEXT("Without the filter's surface agitation, oxygen falls lower"), OutageRun.MinOxygenMgPerL < PoweredRun.MinOxygenMgPerL);
	TestTrue(TEXT("Without mechanical filtration the water clouds"), OutageDay3.ClarityPercent < PoweredDay3.ClarityPercent - 10.0);
	TestTrue(TEXT("Without flow the bacteria starve, slowly"), OutageDay3.MaturityPercent < OutageRun.Daily[0].MaturityPercent && OutageDay3.MaturityPercent >= 0.9 * OutageRun.Daily[0].MaturityPercent);
	TestModelHealthy(*this, TEXT("Outage"), OutageRun, Outage);

	// Power back on: the established filter clears the backlog within days.
	Outage.Filters[0].bPowered = true;
	const FRun RecoveryRun = RunDays(Outage, Tuning, Slice, 4);
	LogDays(*this, TEXT("Recovery:"), RecoveryRun, { 1, 2, 3, 4 });
	const FReading& RecoveryEnd = RecoveryRun.Daily.Last();
	TestTrue(TEXT("After power returns, ammonia is safe again within 4 days"), RecoveryEnd.AmmoniaNH3 < SafeAmmoniaNH3MgPerL);
	TestTrue(TEXT("After power returns, nitrite is safe again within 4 days"), RecoveryEnd.NitriteNO2 < SafeNitriteNO2MgPerL);
	TestModelHealthy(*this, TEXT("Recovery"), RecoveryRun, Outage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceHeaterTest, "Aquaria.Scenario.SliceTankHeater", AquariaTest::Flags)

bool FAquariaSliceHeaterTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = Slice.Start;
	if (!TestEqual(TEXT("The slice tank has one heater"), Tank.Heaters.Num(), 1) || !TestTrue(TEXT("...switched on"), Tank.Heaters[0].bPowered))
	{
		return false;
	}
	const FGuid HeaterId = Tank.Heaters[0].HeaterId;
	const double SetpointC = Tank.Heaters[0].SetpointC;
	const FName Gourami(TEXT("species.pearl_gourami"));
	const FName Neon(TEXT("species.neon_tetra"));
	const FAquariaTankSpecies* GouramiSpecies = Tank.FindSpecies(Gourami);
	if (!TestNotNull(TEXT("The slice tank keeps pearl gouramis"), GouramiSpecies) || !TestNotNull(TEXT("...and neon tetras"), Tank.FindSpecies(Neon)))
	{
		return false;
	}
	const double GouramiMinC = GouramiSpecies->Sim.TemperatureC.Min;
	const auto LowestHealthOf = [&Tank](FName SpeciesId)
	{
		double Lowest = 1.0;
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			Lowest = Fish.SpeciesId == SpeciesId ? FMath::Min(Lowest, Fish.Health) : Lowest;
		}
		return Lowest;
	};
	const auto HarmedByTemperature = [&Tank](FName SpeciesId)
	{
		return Tank.Fish.ContainsByPredicate([SpeciesId](const FAquariaFishState& Fish) { return Fish.SpeciesId == SpeciesId && Fish.HarmCause == EAquariaStressor::Temperature; });
	};

	// Heater on: the thermostat holds the water in its band through the room's cool nights, and
	// the energy it uses matches what the equipment panel estimates.
	const int32 OnDays = 3;
	const FRun OnRun = RunDays(Tank, Tuning, Slice, OnDays);
	LogDays(*this, TEXT("Heater on:"), OnRun, { 1, 3 });
	const FAquariaHeaterState& Held = Tank.Heaters[0];
	TestTrue(FString::Printf(TEXT("The heater holds the water within its thermostat's band (%.2f..%.2f C)"), OnRun.MinTemperatureC, OnRun.MaxTemperatureC),
		OnRun.MinTemperatureC >= Held.GetSwitchOnC() - 0.05 && OnRun.MaxTemperatureC <= Held.GetSwitchOffC() + 0.05);
	const FAquariaHeatNeed Estimate = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, SetpointC, Held.PowerW);
	const double KWhPerDay = Held.EnergyUsedWh / 1000.0 / OnDays;
	AddInfo(FString::Printf(TEXT("Heater on: %.3f kWh a day, heating %.1f%% of the time (the panel estimates %.3f kWh, %.1f%%: %.1f W on average, %.1f W at the coldest hour); thermal time constant %.1f h"),
		KWhPerDay, 100.0 * OnRun.Report.HeaterOnSeconds / (OnDays * Day), Estimate.KWhPerDay, 100.0 * Estimate.Duty, Estimate.AverageW, Estimate.ColdestW,
		FAquariaTankSimulator::GetThermalTimeConstantHours(Tank, Tuning)));
	TestTrue(FString::Printf(TEXT("It uses about the energy the equipment panel estimates (%.2f kWh a day; estimate %.2f)"), KWhPerDay, Estimate.KWhPerDay),
		Estimate.KWhPerDay > 0.0 && FMath::Abs(KWhPerDay - Estimate.KWhPerDay) <= 0.1 * Estimate.KWhPerDay);
	TestFalse(TEXT("No fish is harmed by the temperature"), HarmedByTemperature(Gourami) || HarmedByTemperature(Neon));
	TestModelHealthy(*this, TEXT("Heater on"), OnRun, Tank);

	// Switched off: the water cools toward the room. Within two days the pearl gouramis (the
	// warmest-water fish) are being harmed; the neons, which tolerate cooler water, are not. Harm
	// starts only once the cold stresses them past the harm threshold (about 2 degC below their
	// range), so after two days it has just begun; stress lags, so it goes on a while after the
	// heater is back on.
	const double EnergyBeforeWh = Tank.Heaters[0].EnergyUsedWh;
	TestTrue(TEXT("The heater switches off"), FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, false));
	const FRun OffRun = RunDays(Tank, Tuning, Slice, 2);
	LogDays(*this, TEXT("Heater off:"), OffRun, { 1, 2 });
	const double SettleC = FAquariaTankSimulator::GetSettlingTemperatureC(Tank, Tuning, Tank.Room.MeanTemperatureC, 0.0);
	TestEqual(TEXT("A switched-off heater uses no energy"), Tank.Heaters[0].EnergyUsedWh, EnergyBeforeWh, 1e-9);
	TestTrue(FString::Printf(TEXT("Within a day the water is colder than the gouramis tolerate (%.2f C, below %.1f C)"), OffRun.Daily[1].TemperatureC, GouramiMinC),
		OffRun.Daily[1].TemperatureC < GouramiMinC);
	TestTrue(FString::Printf(TEXT("It settles near what the room and the pump keep it at (%.2f C; about %.2f C)"), OffRun.Daily.Last().TemperatureC, SettleC),
		FMath::Abs(OffRun.Daily.Last().TemperatureC - SettleC) <= 1.0);
	TestTrue(FString::Printf(TEXT("It never gets colder than the room at its coldest (lowest %.2f C)"), OffRun.MinTemperatureC), OffRun.MinTemperatureC >= Tank.Room.GetColdestC());
	const double GouramiHealthOff = LowestHealthOf(Gourami);
	TestTrue(FString::Printf(TEXT("The cold is harming the gouramis (lowest health %.3f)"), GouramiHealthOff), HarmedByTemperature(Gourami) && GouramiHealthOff < 0.99);
	TestFalse(TEXT("...but not the neons"), HarmedByTemperature(Neon));
	TestEqual(TEXT("No fish dies in two days"), OffRun.Report.Deaths.Num(), 0);
	FText Explanation;
	FText Action;
	AquariaEquipmentView::ExplainTemperature(Tank, Tuning, GouramiMinC, 26.0, EAquariaWaterBand::Danger, Explanation, Action);
	TestTrue(FString::Printf(TEXT("The water panel says to switch the heater on (\"%s\")"), *Action.ToString()), Action.ToString().Contains(TEXT("Switch the heater on")));
	TestModelHealthy(*this, TEXT("Heater off"), OffRun, Tank);

	// Switched on again: the water warms back into the band within a day and the gouramis recover.
	TestTrue(TEXT("The heater switches on again"), FAquariaTankSimulator::SetHeaterPowered(Tank, HeaterId, true));
	const FRun BackRun = RunDays(Tank, Tuning, Slice, 3);
	LogDays(*this, TEXT("Heater back on:"), BackRun, { 1, 3 });
	TestTrue(FString::Printf(TEXT("Within a day the water is back at the setpoint (%.2f C)"), BackRun.Daily[1].TemperatureC),
		FMath::Abs(BackRun.Daily[1].TemperatureC - SetpointC) <= 0.5 * Tank.Heaters[0].ThermostatBandC + 0.05);
	TestFalse(TEXT("The cold no longer harms the gouramis"), HarmedByTemperature(Gourami));
	TestTrue(FString::Printf(TEXT("...and they recover (lowest health %.2f, was %.2f)"), LowestHealthOf(Gourami), GouramiHealthOff), LowestHealthOf(Gourami) > GouramiHealthOff);
	TestEqual(TEXT("No fish died"), BackRun.Report.Deaths.Num(), 0);
	TestModelHealthy(*this, TEXT("Heater back on"), BackRun, Tank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceMaintenanceTest, "Aquaria.Scenario.SliceTankMediaMaintenance", AquariaTest::Flags)

bool FAquariaSliceMaintenanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	// A month of feeding and weekly water changes, the filter left alone.
	FAquariaTankState Unmaintained = Slice.Start;
	RunDays(Unmaintained, Tuning, Slice, 30, true, WeeklyWaterChange(Tuning));
	const FGuid FilterId = Unmaintained.Filters[0].FilterId;
	const FGuid SpongeId = Unmaintained.Filters[0].MediaSlots[Slice.SpongeSlot].SlotId;
	const FGuid BioId = Unmaintained.Filters[0].MediaSlots[Slice.BioSlot].SlotId;
	const FReading Before = Read(Unmaintained, Tuning);
	AddInfo(FString::Printf(TEXT("Before maintenance %s"), *Describe(Before)));

	// A gentle rinse of the sponge in old tank water: flow back, bacteria kept, no ammonia spike.
	{
		FAquariaTankState Tank = Unmaintained;
		const double SystemBefore = Tank.GetSystemNitrogenMgN();
		const double NetBefore = Tank.Ledger.GetNetAddedMgN();
		TestTrue(TEXT("The sponge can be rinsed"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater));
		const FReading Rinsed = Read(Tank, Tuning);
		AddInfo(FString::Printf(TEXT("Gentle sponge rinse %s"), *Describe(Rinsed)));
		TestTrue(TEXT("Rinsing the sponge restores the flow (at least 80% of nominal)"), Rinsed.FlowLph >= 0.8 * Tank.Filters[0].NominalFlowLph && Rinsed.FlowLph > Before.FlowLph);
		TestTrue(TEXT("Rinsing the sponge removes most of its debris"), Rinsed.CloggingPercent <= 0.25 * FMath::Max(Before.CloggingPercent, 1.0));
		TestTrue(TEXT("A gentle rinse keeps the bacteria (at least 90%)"), Rinsed.MaturityPercent >= 0.9 * Before.MaturityPercent);
		TestTrue(TEXT("The discarded debris nitrogen is recorded"), Tank.Ledger.RemovedByMaintenanceMgN > Unmaintained.Ledger.RemovedByMaintenanceMgN);
		TestTrue(TEXT("Nitrogen balances across the rinse"), FMath::IsNearlyEqual(Tank.GetSystemNitrogenMgN() - SystemBefore, Tank.Ledger.GetNetAddedMgN() - NetBefore, 1e-6 * FMath::Max(SystemBefore, 1.0)));

		const FRun After = RunDays(Tank, Tuning, Slice, 2);
		LogDays(*this, TEXT("After the gentle rinse:"), After, { 1, 2 });
		TestTrue(TEXT("No ammonia spike after a gentle rinse"), After.MaxAmmoniaNH3 < SafeAmmoniaNH3MgPerL);
		TestTrue(TEXT("No nitrite spike after a gentle rinse"), After.MaxNitriteNO2 < SafeNitriteNO2MgPerL);
		TestTrue(TEXT("The working sponge clears the water again"), After.Daily.Last().ClarityPercent > Before.ClarityPercent);
		TestModelHealthy(*this, TEXT("After the gentle rinse"), After, Tank);
	}

	// Rinsing the ceramic rings under tap water kills most of their bacteria: the cycle is set back.
	{
		FAquariaTankState Untouched = Unmaintained;
		FAquariaTankState Tank = Unmaintained;
		TestTrue(TEXT("The rings can be rinsed"), FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, BioId, EAquariaMediaCleaning::RinseInTapWater));
		const FReading Rinsed = Read(Tank, Tuning);
		TestTrue(TEXT("A tap-water rinse of the main biological medium kills most of the filter's bacteria"), Rinsed.MaturityPercent < 0.6 * Before.MaturityPercent);

		const FRun UntouchedRun = RunDays(Untouched, Tuning, Slice, 3);
		const FRun TapRun = RunDays(Tank, Tuning, Slice, 3);
		LogDays(*this, TEXT("Untouched:"), UntouchedRun, { 3 });
		LogDays(*this, TEXT("After the tap-water rinse:"), TapRun, { 1, 2, 3 });
		TestTrue(TEXT("Ammonia rises after a tap-water rinse (peak at least 1.5x the untouched tank's)"), TapRun.MaxAmmoniaNH3 >= 1.5 * UntouchedRun.MaxAmmoniaNH3);
		TestTrue(TEXT("Nitrite rises after a tap-water rinse"), TapRun.MaxNitriteNO2 > UntouchedRun.MaxNitriteNO2);
		TestModelHealthy(*this, TEXT("After the tap-water rinse"), TapRun, Tank);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceAlgaeTest, "Aquaria.Scenario.SliceTankAlgae", AquariaTest::Flags)

bool FAquariaSliceAlgaeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	const FGuid FilterId = Slice.Start.Filters[0].FilterId;
	const FGuid SpongeId = Slice.Start.Filters[0].MediaSlots[Slice.SpongeSlot].SlotId;
	const FDailyCare Weekly = WeeklyWaterChange(Tuning);
	const FDailyCare Buffered = BufferWhenLow(Tuning);
	const auto LowestGreenClarity = [](const FRun& Run)
	{
		double Lowest = 100.0;
		for (const FReading& Reading : Run.Daily)
		{
			Lowest = FMath::Min(Lowest, Reading.GreenClarityPercent);
		}
		return Lowest;
	};

	// The slice fed but never given a water change (buffer keeps its KH up, so its pH holds): its
	// plants hold algae back, but in a month a film shows on the glass. Its water does not turn green.
	FAquariaTankState Planted = Slice.Start;
	const FRun PlantedRun = RunDays(Planted, Tuning, Slice, 30, true, Buffered);
	LogDays(*this, TEXT("Planted, no water changes:"), PlantedRun, { 7, 14, 21, 30 });

	// The slice as kept, with its weekly water change.
	FAquariaTankState PlantedChanged = Slice.Start;
	const FRun PlantedChangedRun = RunDays(PlantedChanged, Tuning, Slice, 30, true, Weekly);
	LogDays(*this, TEXT("Planted, weekly water changes:"), PlantedChangedRun, { 14, 30 });

	// The same tank with its plants taken out, without water changes, for two months.
	FAquariaTankState Bare = Slice.Start;
	Bare.Plants.Reset();
	const FRun BareRun = RunDays(Bare, Tuning, Slice, 30, true, Buffered);
	LogDays(*this, TEXT("No plants, no water changes:"), BareRun, { 7, 14, 21, 30 });
	const FAquariaTankState BareMonth = Bare;
	const FRun BareLaterRun = RunDays(Bare, Tuning, Slice, 30, true, Buffered);
	LogDays(*this, TEXT("No plants, no water changes:"), BareLaterRun, { 15, 30 });

	// Without plants, with the weekly water change.
	FAquariaTankState Changed = Slice.Start;
	Changed.Plants.Reset();
	const FRun ChangedRun = RunDays(Changed, Tuning, Slice, 60, true, Weekly);
	LogDays(*this, TEXT("No plants, weekly water changes:"), ChangedRun, { 14, 30, 45, 60 });

	if (!TestTrue(TEXT("A reading for every day"), PlantedRun.Daily.Num() == 31 && PlantedChangedRun.Daily.Num() == 31 && BareRun.Daily.Num() == 31
		&& BareLaterRun.Daily.Num() == 31 && ChangedRun.Daily.Num() == 61))
	{
		return false;
	}
	TestModelHealthy(*this, TEXT("Planted"), PlantedRun, Planted);
	TestModelHealthy(*this, TEXT("Planted, water changes"), PlantedChangedRun, PlantedChanged);
	TestModelHealthy(*this, TEXT("No plants, first month"), BareRun, BareMonth);
	TestModelHealthy(*this, TEXT("No plants, second month"), BareLaterRun, Bare);
	TestModelHealthy(*this, TEXT("No plants, water changes"), ChangedRun, Changed);

	const double PlantedFilm = PlantedRun.Daily[30].GlassAlgaePercent;
	TestTrue(FString::Printf(TEXT("A kept planted tank shows an algae film on the glass within a month (%.0f%%)"), PlantedFilm), PlantedFilm >= 5.0);
	TestTrue(TEXT("...its plants holding it back (under 40%)"), PlantedFilm < 40.0);
	TestTrue(FString::Printf(TEXT("...and its water does not turn green (lowest %.1f%% clear of algae)"), LowestGreenClarity(PlantedRun)), LowestGreenClarity(PlantedRun) >= 95.0);
	TestTrue(TEXT("Weekly water changes slow the film (less nitrate to feed on)"), PlantedChangedRun.Daily[30].GlassAlgaePercent < PlantedFilm);
	TestTrue(FString::Printf(TEXT("Without plants the glass coats at least 3x faster (%.0f%% on day 30)"), BareRun.Daily[30].GlassAlgaePercent), BareRun.Daily[30].GlassAlgaePercent >= 3.0 * PlantedFilm);
	TestTrue(TEXT("Without plants or water changes the water stays clear of algae for a month"), BareRun.Daily[30].GreenClarityPercent > 90.0);
	TestTrue(FString::Printf(TEXT("The buffer kept the KH up in the runs without water changes (lowest %.2f and %.2f dKH)"), PlantedRun.MinKhDkh, BareLaterRun.MinKhDkh),
		PlantedRun.MinKhDkh >= 0.5 && BareRun.MinKhDkh >= 0.5 && BareLaterRun.MinKhDkh >= 0.5);
	TestTrue(FString::Printf(TEXT("...but turns green within two months (%.0f%% clear of algae on day 60)"), BareLaterRun.Daily[30].GreenClarityPercent),
		BareLaterRun.Daily[30].GreenClarityPercent < Guidance.ClarityHazyPercent);
	TestTrue(FString::Printf(TEXT("Weekly water changes keep a tank without plants from turning green for two months (lowest %.0f%%)"), LowestGreenClarity(ChangedRun)), LowestGreenClarity(ChangedRun) >= 90.0);
	TestTrue(TEXT("...and slow the film"), ChangedRun.Daily[30].GlassAlgaePercent < BareRun.Daily[30].GlassAlgaePercent);

	// Recovering from green water: plants back in, the sponge rinsed and the glass scrubbed, then a
	// 50% water change every week. (Floating algae pass through filter sponges.)
	{
		FAquariaTankState Recovering = Bare;
		const FRun RecoveryRun = RunDays(Recovering, Tuning, Slice, 21, true, [&](FAquariaTankState& Tank, int32 DayIndex)
		{
			if (DayIndex == 0)
			{
				for (const FAquariaPlantState& Plant : Slice.Start.Plants)
				{
					const FAquariaScapeItemState* Item = Tank.FindScapeItem(Plant.ItemId);
					FAquariaTankSimulator::AddPlant(Tank, Plant.ItemId, Plant.Spec, Item ? Item->Scale : 1.0, Plant.GetFullness());
				}
				FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
				FAquariaTankSimulator::ScrubGlass(Tank, Tuning);
			}
			if (DayIndex % 7 == 0)
			{
				FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.5);
			}
		});
		LogDays(*this, TEXT("Recovering:"), RecoveryRun, { 1, 3, 7, 14, 21 });
		TestModelHealthy(*this, TEXT("Recovering"), RecoveryRun, Recovering);
		TestTrue(FString::Printf(TEXT("Plants and weekly water changes clear green water within three weeks (%.0f%% clear of algae)"), RecoveryRun.Daily[21].GreenClarityPercent),
			RecoveryRun.Daily[21].GreenClarityPercent >= Guidance.ClarityHazyPercent);
	}

	// Scrubbing the month-old film of the tank without plants: the loose algae cloud the water
	// until the filter catches them. A full sponge cannot; rinsed first, it clears them in hours.
	{
		FAquariaTankState RinsedOnly = BareMonth;
		FAquariaTankSimulator::CleanMedia(RinsedOnly, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
		FAquariaTankState RinsedScrubbed = RinsedOnly;
		FAquariaTankState Clogged = BareMonth;
		const double Loose = FAquariaTankSimulator::ScrubGlass(RinsedScrubbed, Tuning);
		FAquariaTankSimulator::ScrubGlass(Clogged, Tuning);
		const FReading Before = Read(RinsedOnly, Tuning);
		const FReading After = Read(RinsedScrubbed, Tuning);
		AddInfo(FString::Printf(TEXT("Scrubbed %.0f mg of algae loose: %s"), Loose, *Describe(After)));
		for (int32 Step = 0; Step < 6 * StepsPerHour; ++Step)
		{
			FAquariaTankSimulator::Step(RinsedOnly, Tuning, StepSeconds);
			FAquariaTankSimulator::Step(RinsedScrubbed, Tuning, StepSeconds);
			FAquariaTankSimulator::Step(Clogged, Tuning, StepSeconds);
		}
		const FReading RinsedOnlyLater = Read(RinsedOnly, Tuning);
		const FReading ScrubbedLater = Read(RinsedScrubbed, Tuning);
		const FReading CloggedLater = Read(Clogged, Tuning);
		AddInfo(FString::Printf(TEXT("6 h later, sponge rinsed, glass scrubbed: %s"), *Describe(ScrubbedLater)));
		AddInfo(FString::Printf(TEXT("6 h later, sponge rinsed, glass not scrubbed: %s"), *Describe(RinsedOnlyLater)));
		AddInfo(FString::Printf(TEXT("6 h later, sponge full, glass scrubbed: %s"), *Describe(CloggedLater)));
		TestTrue(TEXT("Scrubbing knocks most of the film loose"), After.GlassAlgaePercent < 0.2 * Before.GlassAlgaePercent);
		TestTrue(TEXT("...clouding the water noticeably (at least 10 points)"), After.ClarityPercent < Before.ClarityPercent - 10.0);
		TestTrue(TEXT("A rinsed sponge catches the loose algae within 6 hours"), ScrubbedLater.ClarityPercent > RinsedOnlyLater.ClarityPercent - 2.0);
		TestTrue(TEXT("A full sponge cannot: the water stays cloudier"), CloggedLater.ClarityPercent < ScrubbedLater.ClarityPercent - 10.0);
	}
	return true;
}

// M11: the slice's driftwood was soaked before it went in, so it releases little, and the
// filter's activated carbon takes that up. The same tank with the driftwood put in new: tannins
// tint the water yellow-brown, the carbon holds the tint off until it is used up, and fresh carbon
// clears it again. Without carbon only water changes and time lighten it. The tint never harms
// the fish (a labelled simplification: real tannins also soften the water and lower the pH a
// little; Docs/SIMULATION_MODEL.md).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceTanninsTest, "Aquaria.Scenario.SliceTankTannins", AquariaTest::Flags)

bool FAquariaSliceTanninsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice))
	{
		return false;
	}
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	const FDailyCare Weekly = WeeklyWaterChange(Tuning);
	const FGuid SpongeId = Slice.Start.Filters[0].MediaSlots[Slice.SpongeSlot].SlotId;
	const int32 WoodIndex = Slice.Start.ScapeItems.IndexOfByPredicate([](const FAquariaScapeItemState& Item) { return Item.TanninReleasePerDay > 0.0; });
	const int32 CarbonIndex = Slice.Start.Filters[0].MediaSlots.IndexOfByPredicate([](const FAquariaMediaSlotState& Slot)
		{
			return Slot.IsActiveChemical() && Slot.ChemicalTarget == EAquariaChemicalTarget::DissolvedOrganics;
		});
	const UAquariaScapeItemDefinition* Wood = LoadObject<UAquariaScapeItemDefinition>(nullptr, DriftwoodObject);
	if (!TestTrue(TEXT("The slice has driftwood that releases tannins"), WoodIndex != INDEX_NONE) || !TestNotNull(TEXT("The driftwood definition loads"), Wood)
		|| !TestEqual(TEXT("...and is the slice's driftwood"), Slice.Start.ScapeItems[WoodIndex].DefinitionId, Wood->ItemId)
		|| !TestTrue(TEXT("The slice filter has activated carbon"), CarbonIndex != INDEX_NONE))
	{
		return false;
	}
	const FGuid FilterId = Slice.Start.Filters[0].FilterId;
	const FGuid CarbonId = Slice.Start.Filters[0].MediaSlots[CarbonIndex].SlotId;
	// Above this share of light let through, nobody sees the tint.
	constexpr double UntintedPercent = 95.0;
	// The weekly water change, and the sponge rinsed in tank water every two weeks, so that the
	// particles do not cloud the water and the tint is what the player sees.
	const FDailyCare Kept = [&](FAquariaTankState& Morning, int32 DayIndex)
	{
		Weekly(Morning, DayIndex);
		if (DayIndex > 0 && DayIndex % 14 == 0)
		{
			FAquariaTankSimulator::CleanMedia(Morning, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
		}
	};
	const auto CarbonSaturation = [CarbonId](const FAquariaTankState& Tank)
	{
		const FAquariaMediaSlotState* Carbon = Tank.Filters[0].MediaSlots.FindByPredicate([CarbonId](const FAquariaMediaSlotState& Slot) { return Slot.SlotId == CarbonId; });
		return Carbon ? Carbon->GetChemicalSaturation() : 0.0;
	};
	const auto LowestTint = [](const FRun& Run, int32 FromDay = 0, int32 ToDay = MAX_int32)
	{
		double Lowest = 100.0;
		for (int32 DayNumber = FromDay; DayNumber <= FMath::Min(ToDay, Run.Daily.Num() - 1); ++DayNumber)
		{
			Lowest = FMath::Min(Lowest, Run.Daily[DayNumber].TintClarityPercent);
		}
		return Lowest;
	};
	const auto ClarityView = [&](const FAquariaTankState& Tank)
	{
		FAquariaWaterViewInput Input;
		Input.Tank = &Tank;
		Input.Tuning = &Tuning;
		Input.Guidance = &Guidance;
		Input.MediaCatalog = Slice.MediaCatalog;
		return AquariaWaterView::Build(Input).Clarity;
	};
	const auto LogView = [this](const TCHAR* Label, const FAquariaWaterParameterView& View)
	{
		AddInfo(FString::Printf(TEXT("%s clarity %s: %s | %s"), Label, *View.Value.ToString(), *View.Explanation.ToString(), *View.Action.ToString()));
	};

	// The slice as the game starts it: soaked driftwood, fresh carbon.
	FAquariaTankState Started = Slice.Start;
	AddInfo(FString::Printf(TEXT("Soaked driftwood holds %.0f mg of tannins, releasing %.1f%% a day"), Started.ScapeItems[WoodIndex].TanninRemainingMg, 100.0 * Started.ScapeItems[WoodIndex].TanninReleasePerDay));
	const FRun StartedRun = RunDays(Started, Tuning, Slice, 30, true, Kept);
	LogDays(*this, TEXT("Soaked driftwood, carbon:"), StartedRun, { 7, 30 });
	TestModelHealthy(*this, TEXT("Soaked driftwood"), StartedRun, Started);
	TestTrue(FString::Printf(TEXT("The slice as started never shows a tint (lowest %.1f%% clear of it)"), LowestTint(StartedRun)), LowestTint(StartedRun) >= UntintedPercent);
	TestTrue(FString::Printf(TEXT("...and its carbon lasts well beyond a month (%.0f%% used on day 30)"), StartedRun.Daily[30].CarbonUsedPercent), StartedRun.Daily[30].CarbonUsedPercent < 50.0);

	// The driftwood put in new.
	FAquariaTankState NewWood = Slice.Start;
	Wood->FillTannins(NewWood.ScapeItems[WoodIndex]);
	AddInfo(FString::Printf(TEXT("New driftwood holds %.0f mg of tannins"), NewWood.ScapeItems[WoodIndex].TanninRemainingMg));

	// Without carbon (a filter with no chemical slot): the water tints and only water changes and
	// time lighten it. The water panel names the tint the first morning it is visible.
	{
		FAquariaTankState Tank = NewWood;
		Tank.Filters[0].MediaSlots.RemoveAt(CarbonIndex);
		FAquariaWaterParameterView TintedView;
		int32 TintedDay = INDEX_NONE;
		const FRun Run = RunDays(Tank, Tuning, Slice, 42, true, [&](FAquariaTankState& Morning, int32 DayIndex)
		{
			Kept(Morning, DayIndex);
			if (TintedDay == INDEX_NONE && 100.0 * FAquariaTankSimulator::GetTintTransmission(Morning.Water, Tuning) < Guidance.ClarityHazyPercent)
			{
				TintedDay = DayIndex;
				TintedView = ClarityView(Morning);
			}
		});
		LogDays(*this, TEXT("New driftwood, no carbon:"), Run, { 3, 7, 14, 21, 28, 42 });
		TestModelHealthy(*this, TEXT("New driftwood, no carbon"), Run, Tank);
		const double Lowest = LowestTint(Run);
		const int32 LowestDay = FirstDay(Run, [Lowest](const FReading& Reading) { return Reading.TintClarityPercent <= Lowest; });
		AddInfo(FString::Printf(TEXT("New driftwood, no carbon: tinted below %.0f%% from day %d, lowest %.1f%% clear of the tint on day %d (%.2f mg/L of organics)"),
			Guidance.ClarityHazyPercent, TintedDay, Lowest, LowestDay, Run.Daily.IsValidIndex(LowestDay) ? Run.Daily[LowestDay].OrganicsMgPerL : -1.0));
		if (TestTrue(TEXT("New driftwood without carbon tints the water visibly within two weeks"), TintedDay != INDEX_NONE && TintedDay <= 14))
		{
			LogView(TEXT("Tinted, no carbon:"), TintedView);
			TestTrue(TEXT("...and the water panel says it is a yellow-brown tint"), TintedView.Explanation.ToString().Contains(TEXT("yellow-brown")));
			TestTrue(TEXT("...that does not harm the fish"), TintedView.Action.ToString().Contains(TEXT("does not harm the fish")));
		}
		TestTrue(TEXT("...without harming them"), Run.Report.Deaths.IsEmpty() && Run.LowestHealth > 0.9);
		TestTrue(FString::Printf(TEXT("Water changes and time lighten the tint (day 42: %.1f%%)"), Run.Daily[42].TintClarityPercent), Run.Daily[42].TintClarityPercent > Lowest + 5.0);
	}

	// With the carbon, left in: it holds the tint off until it is used up.
	{
		FAquariaTankState Tank = NewWood;
		FAquariaWaterParameterView UsedUpView;
		bool bUsedUpViewSeen = false;
		const FRun Run = RunDays(Tank, Tuning, Slice, 42, true, [&](FAquariaTankState& Morning, int32 DayIndex)
		{
			Kept(Morning, DayIndex);
			if (!bUsedUpViewSeen && CarbonSaturation(Morning) >= AquariaFilterView::UsedUp)
			{
				FAquariaWaterParameterView View = ClarityView(Morning);
				if (View.Band == EAquariaWaterBand::Caution)
				{
					UsedUpView = MoveTemp(View);
					bUsedUpViewSeen = true;
				}
			}
		});
		LogDays(*this, TEXT("New driftwood, carbon left in:"), Run, { 3, 7, 14, 21, 28, 42 });
		TestModelHealthy(*this, TEXT("New driftwood, carbon left in"), Run, Tank);
		const int32 UsedUpDay = FirstDay(Run, [](const FReading& Reading) { return Reading.CarbonUsedPercent >= 100.0 * AquariaFilterView::UsedUp; });
		AddInfo(FString::Printf(TEXT("The carbon is used up on day %d"), UsedUpDay));
		if (TestTrue(TEXT("New driftwood uses the carbon up within six weeks"), UsedUpDay != INDEX_NONE))
		{
			const double Before = LowestTint(Run, 0, UsedUpDay);
			const double After = LowestTint(Run, UsedUpDay);
			TestTrue(FString::Printf(TEXT("Until then the carbon keeps the water from looking tinted (lowest %.1f%%)"), Before), Before >= Guidance.ClarityHazyPercent);
			TestTrue(FString::Printf(TEXT("...after which the tint deepens (lowest %.1f%%)"), After), After < Before - 2.0);
			if (bUsedUpViewSeen)
			{
				LogView(TEXT("Carbon used up:"), UsedUpView);
				TestTrue(TEXT("When the tint shows, the water panel names it"), UsedUpView.Explanation.ToString().StartsWith(TEXT("The water is tinted yellow-brown")));
				TestTrue(TEXT("...and says to replace the used-up carbon"), UsedUpView.Action.ToString().StartsWith(TEXT("Replace the used-up activated carbon")));
			}
			else
			{
				AddInfo(TEXT("The water never looked hazy after the carbon was used up."));
			}
		}
	}

	// With the carbon replaced the morning after it is used up: the water stays clear.
	{
		FAquariaTankState Tank = NewWood;
		int32 Replacements = 0;
		const FRun Run = RunDays(Tank, Tuning, Slice, 42, true, [&](FAquariaTankState& Morning, int32 DayIndex)
		{
			Kept(Morning, DayIndex);
			if (CarbonSaturation(Morning) >= AquariaFilterView::UsedUp)
			{
				Replacements += FAquariaTankSimulator::CleanMedia(Morning, Tuning, FilterId, CarbonId, EAquariaMediaCleaning::Replace) ? 1 : 0;
			}
		});
		LogDays(*this, TEXT("New driftwood, carbon replaced when used up:"), Run, { 7, 14, 21, 28, 42 });
		TestModelHealthy(*this, TEXT("New driftwood, carbon replaced"), Run, Tank);
		AddInfo(FString::Printf(TEXT("The carbon was replaced %d times in six weeks"), Replacements));
		TestTrue(TEXT("The carbon was replaced at least once"), Replacements >= 1);
		TestTrue(FString::Printf(TEXT("Carbon replaced when used up keeps the water from looking tinted (lowest %.1f%%)"), LowestTint(Run)), LowestTint(Run) >= Guidance.ClarityHazyPercent);
	}
	return true;
}

// M19: the slice's objectives, checked by the simulation host as the game checks them. The
// diligent player of the other scenarios (four feedings a day, a quarter of the water every week)
// who also rinses the sponge in tank water once the Filtration panel shows it clogged completes the
// early goals within the first days and the week-long ones within the first two weeks. The
// objectives' targets and rewards are placeholders (Data/objectives.json); this test states the
// pace they are meant to give, and logs when each one completed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSliceObjectivesTest, "Aquaria.Scenario.SliceTankObjectives", AquariaTest::Flags)

bool FAquariaSliceObjectivesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSliceScenario;
	FSliceTank Slice;
	if (!LoadSliceTank(*this, Slice) || !TestNotNull(TEXT("The startup tank has an objective catalog"), Slice.ObjectiveCatalog))
	{
		return false;
	}
	FAquariaSimulation Simulation;
	const FGuid TankId = Slice.Start.TankId;
	const FGuid FilterId = Slice.Start.Filters[0].FilterId;
	const FGuid SpongeId = Slice.Start.Filters[0].MediaSlots[Slice.SpongeSlot].SlotId;
	FAquariaTankState Start = Slice.Start;
	if (!TestTrue(TEXT("The simulation takes the catalog's objectives"), Simulation.SetObjectives(Slice.ObjectiveCatalog->GetSpecs()))
		|| !TestTrue(TEXT("The slice tank is added"), Simulation.AddTank(MoveTemp(Start))) || !TestEqual(TEXT("The clock steps a minute"), Simulation.Clock.StepSeconds, StepSeconds))
	{
		return false;
	}

	// The sponge is rinsed at the start of a day once it is this loaded (the panel's clogged cue).
	constexpr double RinseAtLoad = 0.7;
	constexpr int32 Days = 28;
	int32 Rinses = 0;
	int32 Deaths = 0;
	double LowestCare = 1.0;
	// When each locked offer unlocks (M20), hours of game time.
	TMap<FName, double> UnlockedAtHour;
	TestEqual(TEXT("A new game has none of the slice's locked offers"), AquariaUnlockView::GetUnlockedIds(Slice.Offers, Simulation.Progression).Num(), 0);
	for (int32 DayIndex = 0; DayIndex < Days; ++DayIndex)
	{
		const FAquariaTankState& Tank = *Simulation.FindTank(TankId);
		if (DayIndex % 7 == 6)
		{
			Simulation.ChangeTankWater(TankId, KeptWaterChangeFraction);
		}
		if (FAquariaFiltration::GetMechanicalLoadFraction(Tank.Filters[0]) >= RinseAtLoad)
		{
			TestTrue(TEXT("The sponge can be rinsed"), Simulation.CleanTankMedia(TankId, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater));
			++Rinses;
		}
		for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
		{
			if (IsFeedingHour(Tank))
			{
				FAquariaFeedResult Fed;
				Simulation.FeedTank(TankId, FeedPortionMg(Tank, Simulation.Tuning, Slice), Fed);
			}
			for (int32 StepIndex = 0; StepIndex < StepsPerHour; ++StepIndex)
			{
				Simulation.RunSteps(1);
				const FAquariaStepReport* Report = Simulation.FindLastReport(TankId);
				Deaths += Report ? Report->Deaths.Num() : 0;
				for (const FAquariaUnlockable& Offer : Slice.Offers)
				{
					if (!UnlockedAtHour.Contains(Offer.Id) && AquariaUnlocks::IsUnlocked(Offer.Rule, Simulation.Progression))
					{
						UnlockedAtHour.Add(Offer.Id, Simulation.FindTank(TankId)->SimTimeSeconds / 3600.0);
					}
				}
			}
		}
	}
	for (const FAquariaUnlockable& Offer : Slice.Offers)
	{
		const double* At = UnlockedAtHour.Find(Offer.Id);
		AddInfo(At ? FString::Printf(TEXT("%s unlocked after %.1f h (day %d)"), *Offer.Id.ToString(), *At, AquariaUnits::DayNumber(*At * AquariaUnits::SecondsPerHour))
			: FString::Printf(TEXT("%s: still locked after %d days"), *Offer.Id.ToString(), Days));
	}
	TestEqual(FString::Printf(TEXT("The kept slice unlocks all %d locked offers within the four weeks"), Slice.Offers.Num()), UnlockedAtHour.Num(), Slice.Offers.Num());
	TestTrue(TEXT("The slice locks some content"), Slice.Offers.Num() >= 8);
	for (const FAquariaCareDay& CareDay : Simulation.Economy.History)
	{
		LowestCare = FMath::Min(LowestCare, CareDay.Care);
	}

	const FAquariaProgressionState& Progression = Simulation.Progression;
	auto DoneAtHour = [&Progression](const TCHAR* ObjectiveId)
	{
		const FAquariaObjectiveCompletion* Done = Progression.FindCompleted(FName(ObjectiveId));
		return Done ? Done->SimSeconds / 3600.0 : std::numeric_limits<double>::infinity();
	};
	for (const FAquariaObjectiveSpec& Spec : Simulation.GetObjectives())
	{
		const FAquariaObjectiveCompletion* Done = Progression.FindCompleted(Spec.ObjectiveId);
		AddInfo(Done ? FString::Printf(TEXT("%s: done after %.1f h (day %d), paid %.0f coins and %.1f reputation"), *Spec.ObjectiveId.ToString(), Done->SimSeconds / 3600.0, Done->Day, Done->RewardCoins, Done->RewardReputation)
			: FString::Printf(TEXT("%s: not done in %d days"), *Spec.ObjectiveId.ToString(), Days));
	}
	const FAquariaTankState& Tank = *Simulation.FindTank(TankId);
	AddInfo(FString::Printf(TEXT("After %d days: funds %.0f, reputation %.1f, lowest day's care %.3f, %d sponge rinses, %d deaths; %d plants"),
		Days, Simulation.Economy.Funds, Simulation.Economy.Reputation, LowestCare, Rinses, Deaths, Tank.Plants.Num()));

	const double FirstMidnight = AquariaUnits::DayEndSeconds(1) / 3600.0;
	TestEqual(TEXT("A good first day: done at the first midnight"), DoneAtHour(TEXT("objective.first_day")), FirstMidnight, 1e-9);
	TestTrue(TEXT("A cycled filter: the slice starts cycled, so done after its 24 h hold"), DoneAtHour(TEXT("objective.nitrogen_cycle")) <= 24.0 + 1e-9);
	TestTrue(TEXT("A happy school: done after its 24 h hold"), DoneAtHour(TEXT("objective.schooling")) <= 24.0 + 1e-9);
	TestTrue(TEXT("Crystal-clear water: done after its 48 h hold"), DoneAtHour(TEXT("objective.clear_water")) <= 48.0 + 1e-9);
	// An objective opened by a completion counts from the next step.
	const double StepHours = StepSeconds / 3600.0;
	TestTrue(TEXT("A steady week: done a week after the filter is cycled (the water stays safe with weekly changes)"),
		DoneAtHour(TEXT("objective.steady_week")) <= DoneAtHour(TEXT("objective.nitrogen_cycle")) + 168.0 + StepHours + 1e-9);
	TestTrue(TEXT("A week of good care: done at the end of day 8 (it opens at the first midnight; days 2 to 8 count)"), DoneAtHour(TEXT("objective.care_week")) <= AquariaUnits::DayEndSeconds(8) / 3600.0 + 1e-9);
	TestTrue(FString::Printf(TEXT("A gentle clean: done once the sponge clogs and is rinsed in tank water (%d rinses)"), Rinses), Rinses >= 1 && DoneAtHour(TEXT("objective.gentle_clean")) < Days * 24.0);
	TestTrue(TEXT("A trusted keeper: not met the moment it opens after the steady week, but within the four weeks"),
		DoneAtHour(TEXT("objective.trusted_keeper")) > DoneAtHour(TEXT("objective.steady_week")) && DoneAtHour(TEXT("objective.trusted_keeper")) < Days * 24.0);
	TestEqual(TEXT("No fish dies"), Deaths, 0);
	TestTrue(FString::Printf(TEXT("Every day of the kept slice is well kept (lowest care %.3f)"), LowestCare), LowestCare >= 0.8);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
