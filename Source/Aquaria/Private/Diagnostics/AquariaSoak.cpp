#include "Diagnostics/AquariaSoak.h"

#include "AquariaCycling.h"
#include "AquariaEconomy.h"
#include "AquariaEquipmentState.h"
#include "AquariaSimUnits.h"
#include "AquariaStateValidation.h"
#include "AquariaStocking.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Diagnostics/AquariaRunSetup.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaPriceView.h"

// ---------------------------------------------------------------------------------------------
// Options

FAquariaSoakOptions FAquariaSoakOptions::Parse(const TCHAR* CommandLine, TArray<FString>& OutErrors)
{
	FAquariaSoakOptions Options;
	if (!CommandLine)
	{
		return Options;
	}
	// Up to a space (or the closing quote of a quoted folder), not to a ',' or ')': a folder may have them.
	FParse::Value(CommandLine, TEXT("AquariaSoak="), Options.OutDir, /*bShouldStopOnSeparator*/ false);
	Options.OutDir.TrimStartAndEndInline();
	using AquariaRunSetup::ParseNumber;
	double Number = 0.0;
	if (ParseNumber(CommandLine, TEXT("AquariaSoakMinutes="), Number, OutErrors))
	{
		Options.Minutes = FMath::Clamp(Number, 1.0, 1440.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaSoakTanks="), Number, OutErrors))
	{
		Options.Tanks = FMath::TruncToInt32(FMath::Clamp(Number, 1.0, 4.0));
	}
	if (ParseNumber(CommandLine, TEXT("AquariaSoakSpeed="), Number, OutErrors))
	{
		Options.SimSpeed = FMath::Clamp(Number, 1.0, 21600.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaSoakSampleSeconds="), Number, OutErrors))
	{
		Options.SampleSeconds = FMath::Clamp(Number, 5.0, 300.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaSoakSaveDays="), Number, OutErrors))
	{
		Options.SaveDays = FMath::TruncToInt32(FMath::Clamp(Number, 0.0, 365.0));
	}
	if (ParseNumber(CommandLine, TEXT("AquariaSoakCare="), Number, OutErrors))
	{
		Options.bCare = Number != 0.0;
	}
	return Options;
}

// ---------------------------------------------------------------------------------------------
// The log

FString FAquariaLogTally::MakeKey(const TCHAR* Message)
{
	FString Key;
	bool bInDigits = false;
	for (const TCHAR* Char = Message ? Message : TEXT(""); *Char && Key.Len() < MaxMessageLength; ++Char)
	{
		const bool bDigit = FChar::IsDigit(*Char);
		if (!bDigit)
		{
			Key.AppendChar(*Char);
		}
		else if (!bInDigits)
		{
			Key.AppendChar(TEXT('#'));
		}
		bInDigits = bDigit;
	}
	return Key;
}

void FAquariaLogTally::Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category)
{
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level != ELogVerbosity::Fatal && Level != ELogVerbosity::Error && Level != ELogVerbosity::Warning)
	{
		return;
	}
	// Nothing here may log: it would come back here.
	const FString Key = MakeKey(Message);
	FScopeLock Guard(&Lock);
	for (FKind& Kind : Kinds)
	{
		if (Kind.Verbosity == Level && Kind.Category == Category && Kind.Key == Key)
		{
			++Kind.Count;
			return;
		}
	}
	if (Kinds.Num() >= MaxKinds)
	{
		++OtherCount;
		return;
	}
	FKind& Kind = Kinds.AddDefaulted_GetRef();
	Kind.Category = Category;
	Kind.Verbosity = Level;
	Kind.Example = FString(Message ? Message : TEXT("")).Left(MaxMessageLength);
	Kind.Key = Key;
	Kind.Count = 1;
}

TArray<FAquariaLogTally::FKind> FAquariaLogTally::GetKinds() const
{
	FScopeLock Guard(&Lock);
	return Kinds;
}

int32 FAquariaLogTally::GetOtherCount() const
{
	FScopeLock Guard(&Lock);
	return OtherCount;
}

// ---------------------------------------------------------------------------------------------
// Checks

namespace AquariaSoakImpl
{
	const TCHAR* SeverityName(ELogVerbosity::Type Verbosity)
	{
		return Verbosity == ELogVerbosity::Warning ? TEXT("warning") : Verbosity == ELogVerbosity::Error ? TEXT("error") : TEXT("fatal error");
	}

	double Median(TConstArrayView<double> Values)
	{
		TArray<double> Sorted(Values.GetData(), Values.Num());
		Sorted.Sort();
		const int32 Count = Sorted.Num();
		return Count == 0 ? 0.0 : Count % 2 == 1 ? Sorted[Count / 2] : 0.5 * (Sorted[Count / 2 - 1] + Sorted[Count / 2]);
	}

	/** What passed through a tank's nitrogen: food, the fish's own excretion, the source water and the water changed. */
	double ThroughputOf(const FAquariaNitrogenLedger& Ledger)
	{
		return Ledger.AddedAsFoodMgN + Ledger.BasalExcretionMgN + Ledger.AddedBySourceWaterMgN + Ledger.RemovedByWaterChangeMgN;
	}
}

TConstArrayView<FAquariaSoakAllowance> AquariaSoak::GetAllowedWarnings()
{
	// Each: the warning, how often a run may log it, and why it is accepted. None of the game's
	// own warnings is: each is a problem to fix.
	static const TArray<FAquariaSoakAllowance> Allowed;
	return Allowed;
}

const FAquariaSoakAllowance* AquariaSoak::FindAllowance(const FAquariaLogTally::FKind& Kind, TConstArrayView<FAquariaSoakAllowance> Allowed)
{
	if (Kind.Verbosity != ELogVerbosity::Warning)
	{
		return nullptr;
	}
	for (const FAquariaSoakAllowance& Allowance : Allowed)
	{
		if (Kind.Category == FName(Allowance.Category) && Kind.Example.Contains(Allowance.Contains))
		{
			return &Allowance;
		}
	}
	return nullptr;
}

bool AquariaSoak::MeasureGrowth(TConstArrayView<double> Values, double& OutFrom, double& OutTo)
{
	if (Values.Num() < MinSamplesForGrowth)
	{
		return false;
	}
	// The first quarter is left out: it holds the start (shaders, streaming, the first saves).
	const int32 Quarter = Values.Num() / 4;
	OutFrom = AquariaSoakImpl::Median(Values.Slice(Quarter, Quarter));
	OutTo = AquariaSoakImpl::Median(Values.Slice(Values.Num() - Quarter, Quarter));
	return true;
}

FAquariaSoakTankStart AquariaSoak::StartOf(const FAquariaTankState& Tank)
{
	FAquariaSoakTankStart Start;
	Start.SystemMgN = Tank.GetSystemNitrogenMgN();
	Start.NetAddedMgN = Tank.Ledger.GetNetAddedMgN();
	Start.ThroughputMgN = AquariaSoakImpl::ThroughputOf(Tank.Ledger);
	Start.SanitizeCorrectionMgN = Tank.Ledger.SanitizeCorrectionMgN;
	Start.InvalidValueCorrections = Tank.InvalidValueCorrections;
	return Start;
}

bool AquariaSoak::CheckTank(const FAquariaTankState& Tank, const FAquariaSoakTankStart& Start, const FString& Where, TArray<FString>& OutProblems)
{
	const int32 Before = OutProblems.Num();
	TArray<FString> Errors;
	if (!AquariaStateValidation::ValidateTank(Tank, Errors))
	{
		for (const FString& Error : Errors)
		{
			OutProblems.Add(FString::Printf(TEXT("%s: %s"), *Where, *Error));
		}
	}
	if (Tank.InvalidValueCorrections != Start.InvalidValueCorrections)
	{
		OutProblems.Add(FString::Printf(TEXT("%s: %d invalid value(s) corrected"), *Where, Tank.InvalidValueCorrections - Start.InvalidValueCorrections));
	}
	if (Tank.Ledger.SanitizeCorrectionMgN != Start.SanitizeCorrectionMgN)
	{
		OutProblems.Add(FString::Printf(TEXT("%s: %.6g mg N created by clamping invalid values"), *Where, Tank.Ledger.SanitizeCorrectionMgN - Start.SanitizeCorrectionMgN));
	}
	const FAquariaSoakTankStart Now = StartOf(Tank);
	const double Imbalance = FMath::Abs((Now.SystemMgN - Start.SystemMgN) - (Now.NetAddedMgN - Start.NetAddedMgN));
	const double Throughput = Now.ThroughputMgN - Start.ThroughputMgN;
	if (!(Imbalance <= NitrogenTolerance * FMath::Max(Throughput, 1.0)))
	{
		OutProblems.Add(FString::Printf(TEXT("%s: nitrogen does not balance: %.6g mg N apart, of %.6g mg N passed through"), *Where, Imbalance, Throughput));
	}
	return OutProblems.Num() == Before;
}

FAquariaSoakVerdict AquariaSoak::Evaluate(const FAquariaSoakFindings& Findings, TConstArrayView<FAquariaSoakAllowance> Allowed)
{
	using namespace AquariaSoakImpl;
	FAquariaSoakVerdict Verdict;
	auto Fail = [&Verdict](FString Why)
	{
		Verdict.bPassed = false;
		Verdict.Failures.Add(MoveTemp(Why));
	};
	if (Findings.Samples.IsEmpty())
	{
		Fail(TEXT("no sample was taken"));
	}

	// The run itself: the room it was asked for, a clock that ran, and nothing that paused it.
	if (Findings.TanksInRoom < Findings.TanksAsked)
	{
		Fail(FString::Printf(TEXT("the room held %d aquarium(s) of the %d asked for"), Findings.TanksInRoom, Findings.TanksAsked));
	}
	if (Findings.ExpectedGameDays > 0.0)
	{
		const FString Clock = FString::Printf(TEXT("the game clock ran %.1f of the %.1f game days the run's time asks for"), Findings.GameDaysRun, Findings.ExpectedGameDays);
		if (!(Findings.GameDaysRun >= MinClockShare * Findings.ExpectedGameDays))
		{
			Fail(FString::Printf(TEXT("%s (at least %.0f%% must run)"), *Clock, 100.0 * MinClockShare));
		}
		else if (Findings.GameDaysRun < NoteClockShare * Findings.ExpectedGameDays)
		{
			Verdict.Notes.Add(FString::Printf(TEXT("%s: slow frames lose game time"), *Clock));
		}
	}
	if (Findings.TimesFoundPaused > 0)
	{
		Fail(FString::Printf(TEXT("the simulation was found paused %d time(s), and run again"), Findings.TimesFoundPaused));
	}

	// The log: errors never pass; warnings only as allowed.
	TMap<const FAquariaSoakAllowance*, int32> AllowedCounts;
	for (const FAquariaLogTally::FKind& Kind : Findings.Logged)
	{
		if (const FAquariaSoakAllowance* Allowance = FindAllowance(Kind, Allowed))
		{
			AllowedCounts.FindOrAdd(Allowance) += Kind.Count;
		}
		else
		{
			Fail(FString::Printf(TEXT("%d %s(s) logged: %s: %s"), Kind.Count, SeverityName(Kind.Verbosity), *Kind.Category.ToString(), *Kind.Example));
		}
	}
	for (const TPair<const FAquariaSoakAllowance*, int32>& Pair : AllowedCounts)
	{
		if (Pair.Value > Pair.Key->MaxCount)
		{
			Fail(FString::Printf(TEXT("the warning %s \"%s\" was logged %d times, more than the %d allowed"), Pair.Key->Category, Pair.Key->Contains, Pair.Value, Pair.Key->MaxCount));
		}
		else
		{
			Verdict.Notes.Add(FString::Printf(TEXT("allowed: %d warning(s) %s \"%s\" (%s)"), Pair.Value, Pair.Key->Category, Pair.Key->Contains, Pair.Key->Reason));
		}
	}
	if (Findings.OtherLogged > 0)
	{
		Fail(FString::Printf(TEXT("%d more warning(s) or error(s) logged, of kinds past the first %d"), Findings.OtherLogged, FAquariaLogTally::MaxKinds));
	}

	// Growth from the second quarter of the run to the last.
	auto Check = [&](const TCHAR* What, const TArray<double>& Values, double Absolute, double Fraction, const TCHAR* Unit, bool bFails)
	{
		double From = 0.0;
		double To = 0.0;
		if (!MeasureGrowth(Values, From, To))
		{
			Verdict.Notes.Add(FString::Printf(TEXT("%s: too few values (%d) to measure growth"), What, Values.Num()));
			return;
		}
		const double Limit = FMath::Max(Absolute, Fraction * From);
		const FString Text = FString::Printf(TEXT("%s: %.1f %s in the run's second quarter, %.1f %s in its last (a limit of +%.1f %s)"), What, From, Unit, To, Unit, Limit, Unit);
		if (!(To - From <= Limit))
		{
			if (bFails)
			{
				Fail(FString::Printf(TEXT("%s grew: %s"), What, *Text));
			}
			else
			{
				Verdict.Notes.Add(FString::Printf(TEXT("%s grew (not a failure): %s"), What, *Text));
			}
		}
		else
		{
			Verdict.Notes.Add(Text);
		}
	};
	TArray<double> Committed;
	TArray<double> Physical;
	TArray<double> Objects;
	for (const FAquariaSoakSample& Sample : Findings.Samples)
	{
		Committed.Add(Sample.CommittedMb);
		Physical.Add(Sample.PhysicalMb);
		Objects.Add(Sample.Objects);
	}
	Check(TEXT("committed memory"), Committed, MemoryGrowthMb, MemoryGrowthFraction, TEXT("MB"), true);
	// The working set is the system's to trim and grow: noted, not failed.
	Check(TEXT("memory in RAM"), Physical, MemoryGrowthMb, MemoryGrowthFraction, TEXT("MB"), false);
	Check(TEXT("objects alive"), Objects, ObjectGrowth, ObjectGrowthFraction, TEXT("objects"), true);

	// The saves.
	TArray<double> SaveBytes;
	int32 SaveFailures = 0;
	for (const FAquariaSoakSave& Save : Findings.Saves)
	{
		if (Save.bSaved)
		{
			SaveBytes.Add(static_cast<double>(Save.Bytes));
		}
		if (!Save.bSaved || !Save.bLoaded)
		{
			if (++SaveFailures <= MaxListed)
			{
				Fail(FString::Printf(TEXT("%s after %.1f game days failed: %s"), Save.bSaved ? TEXT("loading") : TEXT("saving"), Save.GameDays,
					Save.Problems.IsEmpty() ? TEXT("no reason given") : *FString::Join(Save.Problems, TEXT("; "))));
			}
		}
	}
	if (SaveFailures > MaxListed)
	{
		Fail(FString::Printf(TEXT("%d more saves or loads failed"), SaveFailures - MaxListed));
	}
	if (Findings.Saves.IsEmpty())
	{
		Fail(TEXT("nothing was saved and loaded"));
	}
	Check(TEXT("save size"), SaveBytes, SaveGrowthBytes, SaveGrowthFraction, TEXT("bytes"), true);

	// The aquariums' state.
	if (Findings.StateProblemCount > 0)
	{
		Fail(FString::Printf(TEXT("%d problem(s) in the aquariums' state, the first: %s"), Findings.StateProblemCount,
			Findings.StateProblems.IsEmpty() ? TEXT("(not kept)") : *Findings.StateProblems[0]));
	}
	return Verdict;
}

// ---------------------------------------------------------------------------------------------
// The keeper

namespace AquariaSoakImpl
{
	constexpr int32 FeedingsPerDay = UE_ARRAY_COUNT(FAquariaSoakKeeper::FeedingHours);

	int32 WeekOf(int32 Day)
	{
		return FMath::Max(Day - 1, 0) / 7;
	}

	FString CauseName(EAquariaStressor Cause)
	{
		const UEnum* Enum = StaticEnum<EAquariaStressor>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Cause)) : FString::FromInt(static_cast<int32>(Cause));
	}

	bool IsWorn(double Condition)
	{
		return !(Condition >= AquariaWear::ServiceSoonCondition);
	}
}

void FAquariaSoakKeeper::Watch(const AAquariaTankActor& Tank, const UAquariaSimulationSubsystem& Simulation)
{
	const FAquariaTankState* State = Tank.IsRunningInSimulation() ? Simulation.FindTank(Tank.GetActiveTankId()) : nullptr;
	if (!State)
	{
		return;
	}
	for (const FAquariaDeadFish& Dead : State->DeadFish)
	{
		bool bAlreadySeen = false;
		SeenDead.Add(Dead.FishId, &bAlreadySeen);
		if (!bAlreadySeen)
		{
			++Deaths.FindOrAdd(AquariaSoakImpl::CauseName(Dead.Cause));
		}
	}
}

int32 FAquariaSoakKeeper::GetDeathCount() const
{
	int32 Count = 0;
	for (const TPair<FString, int32>& Pair : Deaths)
	{
		Count += Pair.Value;
	}
	return Count;
}

int32 FAquariaSoakKeeper::GetDailyPortions(const FGuid& TankId) const
{
	const FTankCare* Found = Care.Find(TankId);
	return Found ? Found->Portions : 0;
}

bool FAquariaSoakKeeper::Count(EAquariaPurchaseResult Result, int32& OutDone)
{
	switch (Result)
	{
	case EAquariaPurchaseResult::Done:
		++OutDone;
		return true;
	case EAquariaPurchaseResult::CannotAfford:
		++Counts.Unaffordable;
		return false;
	default:
		++Counts.Failed;
		return false;
	}
}

int32 FAquariaSoakKeeper::CountPortions(const AAquariaTankActor& Tank, const UAquariaSimulationSubsystem& Simulation) const
{
	const FAquariaTankState* State = Simulation.FindTank(Tank.GetActiveTankId());
	if (!State)
	{
		return 0;
	}
	const double RationMg = Simulation.GetDailyRationMg(Tank.GetActiveTankId());
	const double PortionMg = Tank.GetFeedPortionMg();
	double FromFeedersMg = 0.0;
	for (const FAquariaFeederState& Feeder : State->Feeders)
	{
		if (Feeder.bPowered && !Feeder.HasFailed() && Feeder.FoodInHopperMg > 0.0)
		{
			FromFeedersMg += Feeder.GetDailyFoodMg();
		}
	}
	if (State->Fish.IsEmpty())
	{
		// No fish: the food a day the panels advise for cycling (FAquariaSimTuning::CyclingFoodMgPerDay),
		// spread over the feeding hours (PortionsAt), rots to the ammonia that grows the filter's bacteria.
		return PortionMg > 0.0 ? FMath::Max(1, FMath::RoundToInt32(Simulation.GetTuning().CyclingFoodMgPerDay / PortionMg)) : 0;
	}
	if (!(PortionMg > 0.0) || !(RationMg > FromFeedersMg))
	{
		return 0;
	}
	return FMath::Clamp(FMath::CeilToInt32((RationMg - FromFeedersMg) / PortionMg - 1e-6), 0, AquariaSoakImpl::FeedingsPerDay);
}

void FAquariaSoakKeeper::Look(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation)
{
	using namespace AquariaSoakImpl;
	Watch(Tank, Simulation);
	const FGuid TankId = Tank.GetActiveTankId();
	const FAquariaTankState* State = Tank.IsRunningInSimulation() ? Simulation.FindTank(TankId) : nullptr;
	if (!State)
	{
		return;
	}
	const double Now = State->SimTimeSeconds;
	const int32 Day = AquariaUnits::DayNumber(Now);
	const double Hour = AquariaUnits::HourOfDay(Now);
	// The last feeding hour passed: before the first of the day, the day before's last.
	int32 Index = -1;
	for (const double FeedingHour : FeedingHours)
	{
		Index += Hour >= FeedingHour ? 1 : 0;
	}
	const int64 Slot = static_cast<int64>(Day) * FeedingsPerDay + Index;
	FTankCare* Found = Care.Find(TankId);
	if (!Found)
	{
		// First seen: furnished if bare; its day and week begin now; the feeding hour just passed is still due.
		Furnish(Tank, Simulation);
		Found = &Care.Add(TankId);
		Found->Day = Day;
		Found->Week = WeekOf(Day);
		Found->FeedSlot = Slot - 1;
		Found->Portions = CountPortions(Tank, Simulation);
		Found->bCycling = State->Fish.IsEmpty();
	}
	FTankCare& TankCare = *Found;
	if (Day > TankCare.Day)
	{
		TankCare.Day = Day;
		DailyCare(Tank, Simulation, TankCare);
	}
	if (WeekOf(Day) > TankCare.Week)
	{
		TankCare.Week = WeekOf(Day);
		WeeklyCare(Tank, Simulation);
	}
	if (Slot > TankCare.FeedSlot)
	{
		// The portions of the hour just passed; hours skipped in one frame are not made up.
		TankCare.FeedSlot = Slot;
		const int32 Due = PortionsAt(Index, TankCare);
		for (int32 Portion = 0; Portion < Due; ++Portion)
		{
			if (Tank.Feed())
			{
				++Counts.Feedings;
			}
			else
			{
				++Counts.Failed;
			}
		}
	}
}

void FAquariaSoakKeeper::DailyCare(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation, FTankCare& TankCare)
{
	const FGuid TankId = Tank.GetActiveTankId();
	const FAquariaTankState* State = Simulation.FindTank(TankId);
	if (State && !State->DeadFish.IsEmpty())
	{
		Counts.DeadRemoved += FMath::Max(Simulation.RemoveDeadFish(TankId), 0);
	}
	// A working feeder's hopper, refilled and paid for as the panel does.
	TArray<FGuid> ToRefill;
	State = Simulation.FindTank(TankId);
	for (const FAquariaFeederState& Feeder : State ? MakeArrayView(State->Feeders) : TArrayView<const FAquariaFeederState>())
	{
		if (Feeder.bPowered && !Feeder.HasFailed() && Feeder.HopperCapacityMg > 0.0 && Feeder.FoodInHopperMg < RefillBelowFraction * Feeder.HopperCapacityMg)
		{
			ToRefill.Add(Feeder.FeederId);
		}
	}
	const UAquariaEquipmentCatalog* Catalog = Tank.GetEquipmentCatalog();
	for (const FGuid& FeederId : ToRefill)
	{
		const FAquariaTankState* Now = Simulation.FindTank(TankId);
		const FAquariaFeederState* Feeder = Now ? Now->FindFeeder(FeederId) : nullptr;
		if (!Feeder)
		{
			continue;
		}
		const double Price = Catalog ? Catalog->GetRefillCoins(Feeder->HopperCapacityMg - Feeder->FoodInHopperMg) : 0.0;
		const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Supplies, FText::FromString(TEXT("Feeder food")), Price, TankId);
		Count(Simulation.Buy(Charge, [&Simulation, &TankId, &FeederId]() { return Simulation.RefillFeeder(TankId, FeederId) > 0.0; }), Counts.Refills);
	}
	ServiceWorn(Tank, Simulation);
	// The water panel's advice for a low KH: add buffer (a water change also brings KH back, but
	// an aquarium cycling without fish keeps its water, so the ammonia that grows its bacteria stays).
	State = Simulation.FindTank(TankId);
	if (State && FAquariaWaterGuidance::GetTestKitKhDkh(State->Water) < Simulation.GetWaterGuidance().KhCautionDkh)
	{
		const double Price = Catalog ? Catalog->BufferDoseCoins : 0.0;
		const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Supplies, FText::FromString(TEXT("Buffer dose")), Price, TankId);
		Count(Simulation.Buy(Charge, [&Simulation, &TankId]() { return Simulation.AddBuffer(TankId) > 0.0; }), Counts.BufferDoses);
	}
	Stock(Tank, Simulation);
	TankCare.Portions = CountPortions(Tank, Simulation);
	State = Simulation.FindTank(TankId);
	TankCare.bCycling = State && State->Fish.IsEmpty();
}

int32 FAquariaSoakKeeper::PortionsAt(int32 Index, const FTankCare& TankCare)
{
	using AquariaSoakImpl::FeedingsPerDay;
	if (Index < 0 || Index >= FeedingsPerDay || TankCare.Portions <= 0)
	{
		return 0;
	}
	// Fish: one at each of the first hours. Cycling: the day's portions spread evenly (6: 1, 2, 1, 2).
	return TankCare.bCycling
		? (Index + 1) * TankCare.Portions / FeedingsPerDay - Index * TankCare.Portions / FeedingsPerDay
		: (Index < TankCare.Portions ? 1 : 0);
}

void FAquariaSoakKeeper::Furnish(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation)
{
	const UAquariaEquipmentCatalog* Catalog = Tank.GetEquipmentCatalog();
	const double VolumeL = Tank.Setup.Geometry.GetWaterVolumeL();
	// The models rated for the tank's water first, in catalog order, then the others. Refusals are
	// reported only when no model could be installed: a model that does not fit is no finding.
	auto InstallFirst = [this, &Tank, VolumeL](EAquariaEquipmentKind Kind, const auto& Models)
	{
		TArray<FName> Order;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const auto* Model : Models)
			{
				if (Model && Model->SuitsTankVolume(VolumeL) == (Pass == 0))
				{
					Order.Add(Model->Spec.ModelId);
				}
			}
		}
		TArray<TPair<FName, FText>> Refusals;
		for (const FName& ModelId : Order)
		{
			FText Reason;
			if (Tank.InstallEquipment(Kind, ModelId, Reason))
			{
				++Counts.Installed;
				return;
			}
			Refusals.Emplace(ModelId, Reason);
		}
		for (const TPair<FName, FText>& Refusal : Refusals)
		{
			Refused(Tank, FString::Printf(TEXT("installing %s"), *Refusal.Key.ToString()), Refusal.Value);
		}
		++Counts.Failed;
	};
	const FAquariaTankState* State = Simulation.FindTank(Tank.GetActiveTankId());
	if (Catalog && State && State->Heaters.IsEmpty())
	{
		InstallFirst(EAquariaEquipmentKind::Heater, Catalog->GetHeaters());
	}
	State = Simulation.FindTank(Tank.GetActiveTankId());
	if (Catalog && State && State->Lights.IsEmpty())
	{
		InstallFirst(EAquariaEquipmentKind::Light, Catalog->GetLights());
	}
}

void FAquariaSoakKeeper::Stock(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation)
{
	const FGuid TankId = Tank.GetActiveTankId();
	const FAquariaTankState* State = Simulation.FindTank(TankId);
	if (!State || !State->Fish.IsEmpty() || State->Filters.IsEmpty())
	{
		return;
	}
	// Fish wait until the aquarium has cycled, as the panels tell the player (M33).
	const FAquariaCycleStatus Cycle = AquariaCycling::Assess(*State, Simulation.GetTuning(), Simulation.GetWaterGuidance());
	if (!Cycle.IsCycled())
	{
		return;
	}
	// The species most kept in the other aquariums that this one offers; else the smallest it offers.
	TMap<FName, int32> Kept;
	for (const FGuid& OtherId : Simulation.GetTankIds())
	{
		const FAquariaTankState* Other = Simulation.FindTank(OtherId);
		for (int32 Index = 0; Other && Index < Other->Fish.Num(); ++Index)
		{
			++Kept.FindOrAdd(Other->Fish[Index].SpeciesId);
		}
	}
	const UAquariaSpeciesDefinition* Species = nullptr;
	int32 MostKept = 0;
	for (const TPair<FName, int32>& Pair : Kept)
	{
		const UAquariaSpeciesDefinition* Offered = Tank.FindOfferedSpecies(Pair.Key);
		if (Offered && Pair.Value > MostKept)
		{
			Species = Offered;
			MostKept = Pair.Value;
		}
	}
	const UAquariaSpeciesCatalog* Catalog = Tank.GetSpeciesCatalog();
	for (const UAquariaSpeciesDefinition* Offered : !Species && Catalog ? Catalog->GetSpecies() : TArray<const UAquariaSpeciesDefinition*>())
	{
		if (Offered && Tank.FindOfferedSpecies(Offered->SpeciesId) && (!Species || Offered->AdultLengthCm < Species->AdultLengthCm))
		{
			Species = Offered;
		}
	}
	if (!Species || !(Species->AdultLengthCm > 0.0))
	{
		++Counts.Failed;
		return;
	}
	// As many as the stocking rule finds comfortable, the bacteria take now (the Species panel's
	// figure) and the tank has room for; none yet when the bacteria take none of this species.
	const double CapacityCm = AquariaStocking::GetCapacityCm(*State, Simulation.GetTuning());
	const int32 ByLength = FMath::Max(1, FMath::FloorToInt32(AquariaStocking::ComfortableLoad * CapacityCm / Species->AdultLengthCm));
	const int32 ByBacteria = AquariaCycling::GetRoomForFish(Cycle, Species->Sim.AdultBodyMassG, Simulation.GetTuning());
	const int32 Count = FMath::Min3(ByLength, ByBacteria, AquariaStocking::GetRoomForFish(*State));
	if (Count < 1)
	{
		return;
	}
	FText Reason;
	if (Tank.BuyFish(Species->SpeciesId, Count, Reason))
	{
		Counts.FishBought += Count;
		++Counts.Stockings;
	}
	else
	{
		++Counts.Unaffordable;
		Refused(Tank, FString::Printf(TEXT("buying %d %s"), Count, *Species->SpeciesId.ToString()), Reason);
	}
}

void FAquariaSoakKeeper::Refused(const AAquariaTankActor& Tank, const FString& What, const FText& Reason)
{
	const FString Text = FString::Printf(TEXT("%s: %s refused: %s"), *Tank.GetName(), *What, *Reason.ToString());
	if (Refusals.Num() < AquariaSoak::MaxListed)
	{
		Refusals.AddUnique(Text);
	}
}

void FAquariaSoakKeeper::ServiceWorn(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation)
{
	using AquariaSoakImpl::IsWorn;
	const FGuid TankId = Tank.GetActiveTankId();
	const FAquariaTankState* State = Simulation.FindTank(TankId);
	if (!State)
	{
		return;
	}
	TArray<FGuid> Worn;
	for (const FAquariaFilterState& Filter : State->Filters)
	{
		// A filter driven by an air pump has no pump of its own to wear.
		if (Filter.PumpLifeHours > 0.0 && IsWorn(Filter.PumpCondition))
		{
			Worn.Add(Filter.FilterId);
		}
	}
	for (const FAquariaHeaterState& Heater : State->Heaters)
	{
		if (IsWorn(Heater.Condition))
		{
			Worn.Add(Heater.HeaterId);
		}
	}
	for (const FAquariaAirPumpState& Pump : State->AirPumps)
	{
		if (IsWorn(Pump.Condition))
		{
			Worn.Add(Pump.AirPumpId);
		}
	}
	for (const FAquariaFeederState& Feeder : State->Feeders)
	{
		if (IsWorn(Feeder.Condition))
		{
			Worn.Add(Feeder.FeederId);
		}
	}
	for (const FGuid& EquipmentId : Worn)
	{
		const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Service, FText::FromString(TEXT("Service")), Tank.GetServiceCoins(EquipmentId), TankId);
		Count(Simulation.Buy(Charge, [&Simulation, &TankId, &EquipmentId]() { return Simulation.ServiceEquipment(TankId, EquipmentId); }), Counts.Services);
	}
}

void FAquariaSoakKeeper::WeeklyCare(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation)
{
	const FGuid TankId = Tank.GetActiveTankId();
	// An aquarium cycling without fish keeps its water: its ammonia feeds the bacteria.
	const FAquariaTankState* Before = Simulation.FindTank(TankId);
	if (Before && !Before->Fish.IsEmpty())
	{
		if (Simulation.ChangeWater(TankId, WeeklyWaterChange))
		{
			++Counts.WaterChanges;
		}
		else
		{
			++Counts.Failed;
		}
	}

	// The media: rinsed in tank water when they hold half the debris they can; chemical media,
	// which are only replaced, when nearly saturated.
	struct FMediumCare
	{
		FGuid FilterId;
		FGuid SlotId;
		FName MediaId;
		EAquariaFilterProcess Process = EAquariaFilterProcess::Mechanical;
		bool bReplace = false;
	};
	TArray<FMediumCare> Media;
	const FAquariaTankState* State = Simulation.FindTank(TankId);
	for (const FAquariaFilterState& Filter : State ? MakeArrayView(State->Filters) : TArrayView<const FAquariaFilterState>())
	{
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (Slot.Process == EAquariaFilterProcess::Chemical)
			{
				if (Slot.IsActiveChemical() && Slot.GetChemicalSaturation() >= ReplaceAtSaturation)
				{
					Media.Add({ Filter.FilterId, Slot.SlotId, Slot.MediaId, Slot.Process, true });
				}
			}
			else if (Slot.DebrisCapacityMg > 0.0 && Slot.GetDebrisMg() >= RinseAtDebrisFraction * Slot.DebrisCapacityMg)
			{
				Media.Add({ Filter.FilterId, Slot.SlotId, Slot.MediaId, Slot.Process, false });
			}
		}
	}
	const UAquariaFilterMediaCatalog* MediaCatalog = Tank.GetMediaCatalog();
	for (const FMediumCare& Medium : Media)
	{
		if (!Medium.bReplace)
		{
			if (Simulation.CleanFilterMedia(TankId, Medium.FilterId, Medium.SlotId, EAquariaMediaCleaning::GentleRinseInTankWater))
			{
				++Counts.MediaRinsed;
			}
			else
			{
				++Counts.Failed;
			}
			continue;
		}
		// As the panel does: the catalog's medium of the same kind, at its price; one the catalog
		// does not know, from the slot's own values, with nothing to pay.
		const UAquariaFilterMediaDefinition* Definition = MediaCatalog ? MediaCatalog->FindMedium(Medium.MediaId) : nullptr;
		const bool bFromCatalog = Definition && Definition->Spec.Process == Medium.Process;
		const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, FText::FromString(TEXT("Fresh filter medium")), Definition ? Definition->PriceCoins : 0.0, TankId);
		Count(Simulation.Buy(Charge, [&]()
		{
			return bFromCatalog
				? Simulation.ReplaceFilterMedia(TankId, Medium.FilterId, Medium.SlotId, Definition->Spec)
				: Simulation.CleanFilterMedia(TankId, Medium.FilterId, Medium.SlotId, EAquariaMediaCleaning::Replace);
		}), Counts.MediaReplaced);
	}

	Counts.PlantsTrimmed += FMath::Max(Simulation.TrimAllPlants(TankId), 0);
	Simulation.ScrubGlass(TankId);
	++Counts.GlassScrubs;
}
