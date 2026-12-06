#include "AquariaObjectives.h"

#include "AquariaEconomy.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"

namespace AquariaObjectivesImpl
{
	/** Slack for values compared with their targets (a target reached exactly counts). */
	constexpr double Tolerance = 1e-9;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}

	FAquariaObjectiveCondition MakeBand(EAquariaObjectiveFactor Factor, EAquariaWaterBand Band)
	{
		FAquariaObjectiveCondition Condition;
		Condition.Factor = Factor;
		Condition.Band = Band;
		Condition.bMet = Band == EAquariaWaterBand::Safe;
		return Condition;
	}

	FAquariaObjectiveCondition MakeAtLeast(EAquariaObjectiveFactor Factor, double Value, double Target)
	{
		FAquariaObjectiveCondition Condition;
		Condition.Factor = Factor;
		Condition.Value = Value;
		Condition.Target = Target;
		Condition.bMet = FMath::IsFinite(Value) && Value >= Target - Tolerance;
		return Condition;
	}

	double SafeMaturity(const FAquariaFilterState& Filter)
	{
		const double Maturity = FAquariaFiltration::GetBiologicalMaturity(Filter);
		return FMath::IsFinite(Maturity) ? FMath::Clamp(Maturity, 0.0, 1.0) : 0.0;
	}

	double SafeLoad(const FAquariaFilterState& Filter)
	{
		const double Load = FAquariaFiltration::GetMechanicalLoadFraction(Filter);
		return FMath::IsFinite(Load) ? FMath::Clamp(Load, 0.0, 1.0) : 0.0;
	}

	/** The filters' bacteria: the weakest filter's maturity against Target, or NoFilter. */
	void AddBioMaturity(const FAquariaTankState& Tank, double Target, TArray<FAquariaObjectiveCondition>& Out)
	{
		if (Tank.Filters.IsEmpty())
		{
			FAquariaObjectiveCondition None;
			None.Factor = EAquariaObjectiveFactor::NoFilter;
			Out.Add(None);
			return;
		}
		double Weakest = 1.0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			Weakest = FMath::Min(Weakest, SafeMaturity(Filter));
		}
		Out.Add(MakeAtLeast(EAquariaObjectiveFactor::BioMaturity, Weakest, Target));
	}

	/** SchoolKept: the schooling species with living fish nearest its goal (group and health met first, then the fullest group). */
	void AddSchool(const FAquariaObjectiveSpec& Spec, const FAquariaTankState& Tank, TArray<FAquariaObjectiveCondition>& Out)
	{
		const FAquariaTankSpecies* Best = nullptr;
		int32 BestCount = 0;
		double BestWeakest = 0.0;
		double BestScore = -1.0;
		for (const FAquariaTankSpecies& Entry : Tank.Species)
		{
			if (Entry.SocialGroupMinimum < 2)
			{
				continue;
			}
			int32 Count = 0;
			double Weakest = 1.0;
			for (const FAquariaFishState& Fish : Tank.Fish)
			{
				if (Fish.SpeciesId == Entry.SpeciesId)
				{
					++Count;
					Weakest = FMath::Min(Weakest, FMath::IsFinite(Fish.Health) ? FMath::Clamp(Fish.Health, 0.0, 1.0) : 0.0);
				}
			}
			if (Count == 0)
			{
				continue;
			}
			const bool bGroup = Count >= Entry.SocialGroupMinimum;
			const bool bHealthy = Weakest >= Spec.MinHealth - Tolerance;
			const double Score = (bGroup ? 2.0 : 0.0) + (bHealthy ? 1.0 : 0.0) + 0.5 * FMath::Min(static_cast<double>(Count) / Entry.SocialGroupMinimum, 1.0);
			if (Score > BestScore)
			{
				Best = &Entry;
				BestCount = Count;
				BestWeakest = Weakest;
				BestScore = Score;
			}
		}
		if (!Best)
		{
			FAquariaObjectiveCondition None;
			None.Factor = EAquariaObjectiveFactor::SchoolGroup;
			Out.Add(None);
			return;
		}
		FAquariaObjectiveCondition Group = MakeAtLeast(EAquariaObjectiveFactor::SchoolGroup, BestCount, Best->SocialGroupMinimum);
		Group.Subject = Best->SpeciesId;
		Out.Add(Group);
		FAquariaObjectiveCondition Health = MakeAtLeast(EAquariaObjectiveFactor::SchoolHealth, BestWeakest, Spec.MinHealth);
		Health.Subject = Best->SpeciesId;
		Out.Add(Health);
	}

	/** ClearedClog: the watched filter's cleaning, or the wait for a filter to clog. */
	void CheckClog(const FAquariaObjectiveSpec& Spec, const FAquariaTankState& Tank, const FAquariaObjectiveStreak* Streak, FAquariaObjectiveCheck& Result)
	{
		const bool bWatching = Streak && Streak->ClogFilterId.IsValid();
		if (const FAquariaFilterState* Watched = bWatching ? Tank.FindFilter(Streak->ClogFilterId) : nullptr)
		{
			const double Load = SafeLoad(*Watched);
			FAquariaObjectiveCondition Cleaned;
			Cleaned.Factor = EAquariaObjectiveFactor::CleanedLoad;
			Cleaned.Value = Load;
			Cleaned.Target = Spec.CleanLoadFraction;
			Cleaned.bMet = Load <= Spec.CleanLoadFraction + Tolerance;
			// Every medium that holds bacteria must keep them: the whole filter's maturity, weighted by
			// capacity, would hide a sponge rinsed under the tap beside well-colonized rings.
			const FAquariaObjectiveCondition Bacteria = MakeAtLeast(EAquariaObjectiveFactor::MediaBacteria, AquariaObjectives::GetWeakestMediaMaturity(*Watched), Spec.MinBioMaturity);
			Result.Conditions = { Cleaned, Bacteria };
			Result.bMet = Cleaned.bMet && Bacteria.bMet;
			// Cleaned too harshly: this clog no longer counts; the next one will.
			Result.bClogLost = Cleaned.bMet && !Bacteria.bMet;
			return;
		}
		Result.bClogLost = bWatching; // its filter is gone
		const FAquariaFilterState* Most = nullptr;
		double MostLoad = -1.0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			const double Load = SafeLoad(Filter);
			if (Load > MostLoad)
			{
				Most = &Filter;
				MostLoad = Load;
			}
		}
		if (!Most)
		{
			FAquariaObjectiveCondition None;
			None.Factor = EAquariaObjectiveFactor::NoFilter;
			Result.Conditions = { None };
			return;
		}
		const FAquariaObjectiveCondition Waiting = MakeAtLeast(EAquariaObjectiveFactor::ClogWaiting, MostLoad, Spec.ClogLoadFraction);
		Result.Conditions = { Waiting };
		if (Waiting.bMet)
		{
			Result.CloggedFilterId = Most->FilterId;
		}
	}
}

bool AquariaObjectives::IsHeld(EAquariaObjectiveKind Kind)
{
	switch (Kind)
	{
	case EAquariaObjectiveKind::SteadyWater:
	case EAquariaObjectiveKind::NitrogenCycle:
	case EAquariaObjectiveKind::SchoolKept:
	case EAquariaObjectiveKind::PlantedCommunity:
	case EAquariaObjectiveKind::ClearWater:
		return true;
	default:
		return false;
	}
}

bool AquariaObjectives::IsOpenInPass(const FAquariaObjectiveSpec& Spec, const FAquariaProgressionState& Progression, int32 CompletedBefore)
{
	if (Progression.IsCompleted(Spec.ObjectiveId))
	{
		return false;
	}
	for (const FName Required : Spec.Requires)
	{
		const int32 Index = Progression.Completed.IndexOfByPredicate([Required](const FAquariaObjectiveCompletion& Done) { return Done.ObjectiveId == Required; });
		if (Index == INDEX_NONE || Index >= CompletedBefore)
		{
			return false;
		}
	}
	return true;
}

double AquariaObjectives::GetWeakestMediaMaturity(const FAquariaFilterState& Filter)
{
	double Weakest = 1.0;
	bool bAny = false;
	for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		if (!(Slot.BioCapacityMgNPerDay > 0.0))
		{
			continue;
		}
		bAny = true;
		const double Maturity = FMath::Min(Slot.AobMaturity, Slot.NobMaturity);
		Weakest = FMath::Min(Weakest, FMath::IsFinite(Maturity) ? FMath::Clamp(Maturity, 0.0, 1.0) : 0.0);
	}
	return bAny ? Weakest : 0.0;
}

bool AquariaObjectives::IsAvailable(const FAquariaObjectiveSpec& Spec, const FAquariaProgressionState& Progression)
{
	if (Progression.IsCompleted(Spec.ObjectiveId))
	{
		return false;
	}
	for (const FName Required : Spec.Requires)
	{
		if (!Progression.IsCompleted(Required))
		{
			return false;
		}
	}
	return true;
}

FAquariaObjectiveCheck AquariaObjectives::Check(const FAquariaObjectiveSpec& Spec, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
	const FAquariaWaterGuidance& Guidance, const FAquariaEconomyState& Economy, const FAquariaObjectiveStreak* Streak)
{
	using namespace AquariaObjectivesImpl;
	FAquariaObjectiveCheck Result;
	TArray<FAquariaObjectiveCondition>& Out = Result.Conditions;
	switch (Spec.Kind)
	{
	case EAquariaObjectiveKind::SteadyWater:
		Out.Add(MakeBand(EAquariaObjectiveFactor::WaterChemistry, FAquariaWaterAssessment::AssessTank(Tank, Tuning, Guidance).Chemistry));
		break;
	case EAquariaObjectiveKind::NitrogenCycle:
	{
		AddBioMaturity(Tank, Spec.MinBioMaturity, Out);
		const FAquariaWaterAssessment Water = FAquariaWaterAssessment::AssessTank(Tank, Tuning, Guidance);
		Out.Add(MakeBand(EAquariaObjectiveFactor::Ammonia, Water.Ammonia));
		Out.Add(MakeBand(EAquariaObjectiveFactor::Nitrite, Water.Nitrite));
		break;
	}
	case EAquariaObjectiveKind::SchoolKept:
		AddSchool(Spec, Tank, Out);
		break;
	case EAquariaObjectiveKind::PlantedCommunity:
	{
		const int32 Grown = Tank.Plants.FilterByPredicate([&Spec](const FAquariaPlantState& Plant)
		{
			const double Fullness = Plant.GetFullness();
			return FMath::IsFinite(Fullness) && Fullness >= Spec.MinPlantFullness - Tolerance;
		}).Num();
		TSet<FName> Living;
		for (const FAquariaFishState& Fish : Tank.Fish)
		{
			Living.Add(Fish.SpeciesId);
		}
		Out.Add(MakeAtLeast(EAquariaObjectiveFactor::Plants, Grown, Spec.MinPlants));
		Out.Add(MakeAtLeast(EAquariaObjectiveFactor::Species, Living.Num(), Spec.MinSpecies));
		Out.Add(MakeBand(EAquariaObjectiveFactor::WaterChemistry, FAquariaWaterAssessment::AssessTank(Tank, Tuning, Guidance).Chemistry));
		break;
	}
	case EAquariaObjectiveKind::ClearWater:
	{
		FAquariaObjectiveCondition Clarity;
		Clarity.Factor = EAquariaObjectiveFactor::Clarity;
		Clarity.Value = FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning);
		Clarity.Target = Guidance.ClarityHazyPercent;
		Clarity.Band = FAquariaWaterAssessment::RateClarity(Clarity.Value, Guidance);
		Clarity.bMet = Clarity.Band == EAquariaWaterBand::Safe;
		Out.Add(Clarity);
		AddBioMaturity(Tank, Spec.MinBioMaturity, Out);
		break;
	}
	case EAquariaObjectiveKind::ClearedClog:
		CheckClog(Spec, Tank, Streak, Result);
		return Result;
	case EAquariaObjectiveKind::CareDays:
		Out.Add(MakeAtLeast(EAquariaObjectiveFactor::CareDays, Streak ? Streak->DaysInRow : 0, Spec.Days));
		break;
	case EAquariaObjectiveKind::Reputation:
		Out.Add(MakeAtLeast(EAquariaObjectiveFactor::Reputation, Economy.Reputation, Spec.MinReputation));
		break;
	}
	Result.bMet = !Out.IsEmpty() && !Out.ContainsByPredicate([](const FAquariaObjectiveCondition& Condition) { return !Condition.bMet; });
	return Result;
}

void AquariaObjectives::CountCareDays(const FAquariaObjectiveSpec& Spec, TConstArrayView<FAquariaCareDay> ClosedDays, FAquariaObjectiveStreak& Streak)
{
	if (Spec.Kind != EAquariaObjectiveKind::CareDays)
	{
		return;
	}
	for (const FAquariaCareDay& Day : ClosedDays)
	{
		Streak.DaysInRow = FMath::IsFinite(Day.Care) && Day.Care >= Spec.MinCare - AquariaObjectivesImpl::Tolerance ? FMath::Min(Streak.DaysInRow + 1, MaxDays) : 0;
	}
}

void AquariaObjectives::UpdateStreak(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveCheck& Check, double DtSeconds, FAquariaObjectiveStreak& Streak)
{
	if (IsHeld(Spec.Kind))
	{
		const double Dt = FMath::IsFinite(DtSeconds) ? FMath::Max(DtSeconds, 0.0) : 0.0;
		Streak.HeldSeconds = Check.bMet ? Streak.HeldSeconds + Dt : 0.0;
		return;
	}
	if (Spec.Kind == EAquariaObjectiveKind::ClearedClog)
	{
		if (Check.bClogLost)
		{
			Streak.ClogFilterId.Invalidate();
		}
		if (!Streak.ClogFilterId.IsValid() && Check.CloggedFilterId.IsValid())
		{
			Streak.ClogFilterId = Check.CloggedFilterId;
		}
	}
}

bool AquariaObjectives::IsAchieved(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveCheck& Check, const FAquariaObjectiveStreak& Streak)
{
	if (!Check.bMet)
	{
		return false;
	}
	return !IsHeld(Spec.Kind) || Streak.HeldSeconds >= Spec.HoldHours * AquariaUnits::SecondsPerHour - 1e-6;
}

double AquariaObjectives::GetHeldFraction(const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveStreak* Streak)
{
	if (!IsHeld(Spec.Kind))
	{
		return 0.0;
	}
	const double Needed = Spec.HoldHours * AquariaUnits::SecondsPerHour;
	if (!(Needed > 0.0))
	{
		return 1.0;
	}
	return Streak ? FMath::Clamp(Streak->HeldSeconds / Needed, 0.0, 1.0) : 0.0;
}

FAquariaObjectiveCompletion AquariaObjectives::Complete(const FAquariaObjectiveSpec& Spec, const FGuid& TankId, double SimSeconds, FAquariaEconomyState& Economy,
	FAquariaProgressionState& Progression)
{
	if (const FAquariaObjectiveCompletion* Done = Progression.FindCompleted(Spec.ObjectiveId))
	{
		return *Done;
	}
	FAquariaObjectiveCompletion Record;
	Record.ObjectiveId = Spec.ObjectiveId;
	Record.TankId = TankId;
	Record.SimSeconds = FMath::IsFinite(SimSeconds) ? FMath::Max(SimSeconds, 0.0) : 0.0;
	Record.Day = AquariaUnits::DayNumber(Record.SimSeconds);

	const double FundsBefore = FMath::IsFinite(Economy.Funds) ? FMath::Clamp(Economy.Funds, 0.0, AquariaEconomy::MaxFunds) : 0.0;
	const double Coins = AquariaEconomy::IsValidPrice(Spec.RewardCoins) ? Spec.RewardCoins : 0.0;
	Economy.Funds = FMath::Min(FundsBefore + Coins, AquariaEconomy::MaxFunds);
	Record.RewardCoins = Economy.Funds - FundsBefore;

	const double ReputationBefore = FMath::IsFinite(Economy.Reputation) ? FMath::Clamp(Economy.Reputation, 0.0, AquariaEconomy::MaxReputation) : AquariaEconomy::StartingReputation;
	const double Reputation = FMath::IsFinite(Spec.RewardReputation) ? FMath::Max(Spec.RewardReputation, 0.0) : 0.0;
	Economy.Reputation = FMath::Min(ReputationBefore + Reputation, AquariaEconomy::MaxReputation);
	Record.RewardReputation = Economy.Reputation - ReputationBefore;

	if (Record.RewardCoins > 0.0)
	{
		FAquariaTransaction Transaction;
		Transaction.SimSeconds = Record.SimSeconds;
		Transaction.Day = Record.Day;
		Transaction.Kind = EAquariaTransactionKind::Reward;
		Transaction.Amount = Record.RewardCoins;
		Transaction.TankId = TankId;
		Transaction.Label = Spec.RewardLabel.IsEmpty() ? Spec.ObjectiveId.ToString() : Spec.RewardLabel;
		AquariaEconomy::AddTransaction(Economy, Transaction);
	}
	Progression.Completed.Add(Record);
	return Record;
}

void AquariaObjectives::StepTank(TConstArrayView<FAquariaObjectiveSpec> Specs, FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance,
	double DtSeconds, TConstArrayView<FAquariaCareDay> ClosedDays, FAquariaEconomyState& Economy, FAquariaProgressionState& Progression,
	TArray<FAquariaObjectiveCompletion>& OutCompleted, int32 CompletedBefore)
{
	if (Specs.IsEmpty())
	{
		return;
	}
	const int32 PassStart = CompletedBefore == INDEX_NONE ? Progression.Completed.Num() : FMath::Clamp(CompletedBefore, 0, Progression.Completed.Num());
	for (const FAquariaObjectiveSpec& Spec : Specs)
	{
		if (!IsOpenInPass(Spec, Progression, PassStart))
		{
			continue;
		}
		FAquariaObjectiveStreak* Streak = Tank.ObjectiveStreaks.FindByPredicate([&Spec](const FAquariaObjectiveStreak& Each) { return Each.ObjectiveId == Spec.ObjectiveId; });
		if (!Streak)
		{
			Streak = &Tank.ObjectiveStreaks.AddDefaulted_GetRef();
			Streak->ObjectiveId = Spec.ObjectiveId;
		}
		CountCareDays(Spec, ClosedDays, *Streak);
		const FAquariaObjectiveCheck Result = Check(Spec, Tank, Tuning, Guidance, Economy, Streak);
		UpdateStreak(Spec, Result, DtSeconds, *Streak);
		if (IsAchieved(Spec, Result, *Streak))
		{
			OutCompleted.Add(Complete(Spec, Tank.TankId, Tank.SimTimeSeconds, Economy, Progression));
		}
	}
	Tank.ObjectiveStreaks.RemoveAll([&Progression, Specs](const FAquariaObjectiveStreak& Streak)
	{
		return Progression.IsCompleted(Streak.ObjectiveId)
			|| !Specs.ContainsByPredicate([&Streak](const FAquariaObjectiveSpec& Spec) { return Spec.ObjectiveId == Streak.ObjectiveId; });
	});
}

bool AquariaObjectives::ValidateSpec(const FAquariaObjectiveSpec& Spec, TArray<FString>& OutErrors)
{
	using AquariaObjectivesImpl::IsWithin;
	const int32 ErrorsBefore = OutErrors.Num();
	const FString Name = Spec.ObjectiveId.ToString();
	auto Add = [&OutErrors, &Name](const FString& Error) { OutErrors.Add(FString::Printf(TEXT("Objective %s: %s"), *Name, *Error)); };
	if (Spec.ObjectiveId.IsNone() || !Name.StartsWith(TEXT("objective.")) || Name.Len() <= 10)
	{
		Add(TEXT("ObjectiveId must start with \"objective.\" and name it."));
	}
	if (static_cast<uint8>(Spec.Kind) > static_cast<uint8>(EAquariaObjectiveKind::Reputation))
	{
		Add(FString::Printf(TEXT("Kind %d is not an objective kind."), static_cast<int32>(Spec.Kind)));
	}
	auto Within = [&Add](const TCHAR* Field, double Value, double Min, double Max)
	{
		if (!IsWithin(Value, Min, Max))
		{
			Add(FString::Printf(TEXT("%s must be within %g..%g (is %g)."), Field, Min, Max, Value));
		}
	};
	Within(TEXT("HoldHours"), Spec.HoldHours, 0.0, MaxHoldHours);
	Within(TEXT("MinBioMaturity"), Spec.MinBioMaturity, 0.0, 1.0);
	Within(TEXT("MinHealth"), Spec.MinHealth, 0.0, 1.0);
	Within(TEXT("MinPlants"), Spec.MinPlants, 0.0, MaxCount);
	Within(TEXT("MinPlantFullness"), Spec.MinPlantFullness, 0.0, 1.0);
	Within(TEXT("MinSpecies"), Spec.MinSpecies, 0.0, MaxCount);
	Within(TEXT("ClogLoadFraction"), Spec.ClogLoadFraction, 0.0, 1.0);
	Within(TEXT("CleanLoadFraction"), Spec.CleanLoadFraction, 0.0, 1.0);
	Within(TEXT("Days"), Spec.Days, 0.0, MaxDays);
	Within(TEXT("MinCare"), Spec.MinCare, 0.0, 1.0);
	Within(TEXT("MinReputation"), Spec.MinReputation, 0.0, AquariaEconomy::MaxReputation);
	Within(TEXT("RewardReputation"), Spec.RewardReputation, 0.0, AquariaEconomy::MaxReputation);
	if (!AquariaEconomy::IsValidPrice(Spec.RewardCoins))
	{
		Add(FString::Printf(TEXT("RewardCoins must be within 0..%g (is %d)."), AquariaEconomy::MaxPriceCoins, Spec.RewardCoins));
	}
	switch (Spec.Kind)
	{
	case EAquariaObjectiveKind::NitrogenCycle:
	case EAquariaObjectiveKind::ClearWater:
		if (!(Spec.MinBioMaturity > 0.0))
		{
			Add(TEXT("it needs MinBioMaturity > 0: it is about keeping the bacteria."));
		}
		break;
	case EAquariaObjectiveKind::PlantedCommunity:
		if (Spec.MinPlants < 1)
		{
			Add(TEXT("a planted aquarium needs MinPlants >= 1."));
		}
		break;
	case EAquariaObjectiveKind::ClearedClog:
		if (!(Spec.ClogLoadFraction > 0.0) || !(Spec.CleanLoadFraction < Spec.ClogLoadFraction))
		{
			Add(FString::Printf(TEXT("it needs ClogLoadFraction > 0 and CleanLoadFraction below it (are %g and %g)."), Spec.ClogLoadFraction, Spec.CleanLoadFraction));
		}
		break;
	case EAquariaObjectiveKind::CareDays:
		if (Spec.Days < 1)
		{
			Add(TEXT("it needs Days >= 1."));
		}
		break;
	case EAquariaObjectiveKind::Reputation:
		if (!(Spec.MinReputation > 0.0))
		{
			Add(TEXT("it needs MinReputation > 0."));
		}
		break;
	default:
		break;
	}
	TSet<FName> Seen;
	for (const FName Required : Spec.Requires)
	{
		if (Required.IsNone() || Required == Spec.ObjectiveId)
		{
			Add(FString::Printf(TEXT("Requires may name neither nothing nor itself (names \"%s\")."), *Required.ToString()));
		}
		else if (Seen.Contains(Required))
		{
			Add(FString::Printf(TEXT("Requires names %s twice."), *Required.ToString()));
		}
		Seen.Add(Required);
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaObjectives::ValidateSpecs(TConstArrayView<FAquariaObjectiveSpec> Specs, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	for (const FAquariaObjectiveSpec& Spec : Specs)
	{
		ValidateSpec(Spec, OutErrors);
	}
	ValidateSet(Specs, OutErrors);
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaObjectives::ValidateSet(TConstArrayView<FAquariaObjectiveSpec> Specs, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	TMap<FName, const FAquariaObjectiveSpec*> ById;
	for (const FAquariaObjectiveSpec& Spec : Specs)
	{
		if (ById.Contains(Spec.ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("Objective %s is listed twice."), *Spec.ObjectiveId.ToString()));
		}
		ById.Add(Spec.ObjectiveId, &Spec);
	}
	for (const FAquariaObjectiveSpec& Spec : Specs)
	{
		for (const FName Required : Spec.Requires)
		{
			if (!Required.IsNone() && Required != Spec.ObjectiveId && !ById.Contains(Required))
			{
				OutErrors.Add(FString::Printf(TEXT("Objective %s requires %s, which is not an objective."), *Spec.ObjectiveId.ToString(), *Required.ToString()));
			}
		}
	}
	// No objective may require itself through others: it could never open.
	TMap<FName, int32> State; // 1 visiting, 2 done
	TFunction<bool(FName)> LeadsBack = [&](FName Id) -> bool
	{
		int32& Mark = State.FindOrAdd(Id);
		if (Mark == 1)
		{
			return true;
		}
		if (Mark == 2)
		{
			return false;
		}
		Mark = 1;
		bool bCycle = false;
		if (const FAquariaObjectiveSpec* const* Spec = ById.Find(Id))
		{
			for (const FName Required : (*Spec)->Requires)
			{
				if (Required != Id && LeadsBack(Required))
				{
					bCycle = true;
					break;
				}
			}
		}
		State.FindOrAdd(Id) = 2;
		return bCycle;
	};
	for (const FAquariaObjectiveSpec& Spec : Specs)
	{
		State.Reset();
		if (LeadsBack(Spec.ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("Objective %s requires itself through other objectives, so it could never open."), *Spec.ObjectiveId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaObjectives::ValidateProgression(const FAquariaProgressionState& Progression, TArray<FString>& OutErrors)
{
	using AquariaObjectivesImpl::IsWithin;
	const int32 ErrorsBefore = OutErrors.Num();
	if (Progression.Completed.Num() > MaxCompleted)
	{
		OutErrors.Add(FString::Printf(TEXT("Progression: at most %d completed objectives are kept (has %d)."), MaxCompleted, Progression.Completed.Num()));
	}
	TSet<FName> Seen;
	for (int32 Index = 0; Index < Progression.Completed.Num(); ++Index)
	{
		const FAquariaObjectiveCompletion& Entry = Progression.Completed[Index];
		const FString Where = FString::Printf(TEXT("Progression: completed[%d]"), Index);
		if (Entry.ObjectiveId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("%s has no objective id."), *Where));
		}
		else if (Seen.Contains(Entry.ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s is completed twice."), *Where, *Entry.ObjectiveId.ToString()));
		}
		Seen.Add(Entry.ObjectiveId);
		if (!Entry.TankId.IsValid())
		{
			OutErrors.Add(FString::Printf(TEXT("%s has no tank id."), *Where));
		}
		if (!IsWithin(Entry.SimSeconds, 0.0, TNumericLimits<double>::Max()) || Entry.Day != AquariaUnits::DayNumber(Entry.SimSeconds))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: SimSeconds must be at least 0 and Day its game day (are %g and %d)."), *Where, Entry.SimSeconds, Entry.Day));
		}
		if (!IsWithin(Entry.RewardCoins, 0.0, AquariaEconomy::MaxFunds) || !IsWithin(Entry.RewardReputation, 0.0, AquariaEconomy::MaxReputation))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: RewardCoins must be within 0..%g and RewardReputation within 0..%g (are %g and %g)."), *Where, AquariaEconomy::MaxFunds,
				AquariaEconomy::MaxReputation, Entry.RewardCoins, Entry.RewardReputation));
		}
	}
	if (!IsWithin(Progression.PeakReputation, 0.0, AquariaEconomy::MaxReputation))
	{
		OutErrors.Add(FString::Printf(TEXT("Progression: PeakReputation must be within 0..%g (is %g)."), AquariaEconomy::MaxReputation, Progression.PeakReputation));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaObjectives::ValidateStreaks(TConstArrayView<FAquariaObjectiveStreak> Streaks, double SimTimeSeconds, const FString& Where, TArray<FString>& OutErrors)
{
	using AquariaObjectivesImpl::IsWithin;
	const int32 ErrorsBefore = OutErrors.Num();
	if (Streaks.Num() > MaxStreaks)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: at most %d objective streaks are kept (has %d)."), *Where, MaxStreaks, Streaks.Num()));
	}
	const double Passed = FMath::IsFinite(SimTimeSeconds) ? FMath::Max(SimTimeSeconds, 0.0) : 0.0;
	// Days that have closed by now: the days before today, and no more than an objective may ask for.
	const int32 DaysClosed = FMath::Min(AquariaUnits::DayNumber(Passed) - 1, MaxDays);
	TSet<FName> Seen;
	for (int32 Index = 0; Index < Streaks.Num(); ++Index)
	{
		const FAquariaObjectiveStreak& Streak = Streaks[Index];
		const FString Item = FString::Printf(TEXT("%s: objective streak %d"), *Where, Index);
		if (Streak.ObjectiveId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("%s has no objective id."), *Item));
		}
		else if (Seen.Contains(Streak.ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s is tracked twice."), *Item, *Streak.ObjectiveId.ToString()));
		}
		Seen.Add(Streak.ObjectiveId);
		if (!IsWithin(Streak.HeldSeconds, 0.0, Passed))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: HeldSeconds must be within 0..%g, the tank's game time (is %g)."), *Item, Passed, Streak.HeldSeconds));
		}
		if (Streak.DaysInRow < 0 || Streak.DaysInRow > DaysClosed)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: DaysInRow must be within 0..%d, the tank's finished days (is %d)."), *Item, DaysClosed, Streak.DaysInRow));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}
