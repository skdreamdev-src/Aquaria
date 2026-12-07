#include "AquariaEconomy.h"

#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"

namespace AquariaEconomyImpl
{
	/** A day's tally from its sums, as a finished day at Reputation. */
	FAquariaCareDay MakeDay(const FAquariaCareTally& Tally, const FGuid& TankId, double Reputation)
	{
		FAquariaCareDay Day;
		Day.TankId = TankId;
		Day.Day = Tally.Day;
		Day.SampledSeconds = FMath::Clamp(Tally.SampledSeconds, 0.0, AquariaUnits::SecondsPerDay);
		Day.StockedSeconds = FMath::Clamp(Tally.StockedSeconds, 0.0, Day.SampledSeconds);
		Day.WaterScore = Tally.GetWaterScore();
		Day.FishScore = Tally.GetFishScore();
		Day.Deaths = FMath::Clamp(Tally.Deaths, 0, AquariaEconomy::MaxDeathsPerDay);
		Day.Care = AquariaEconomy::GetCare(Tally);
		Day.ReputationFactor = AquariaEconomy::GetReputationFactor(Reputation);
		// Coins are whole: the day's income is rounded when it is paid.
		Day.Income = FMath::RoundHalfFromZero(AquariaEconomy::GetIncome(Tally, Reputation));
		return Day;
	}

	FAquariaCareTally NewTally(int32 Day)
	{
		FAquariaCareTally Tally;
		Tally.Day = FMath::Max(Day, 1);
		return Tally;
	}

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

double AquariaEconomy::GetReputationFactor(double Reputation)
{
	const double Shown = FMath::IsFinite(Reputation) ? FMath::Clamp(Reputation, 0.0, MaxReputation) : StartingReputation;
	return MinReputationFactor + Shown / MaxReputation;
}

double AquariaEconomy::GetWaterScore(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance)
{
	// Judged against the species with living fish only, as the water panel judges it.
	switch (FAquariaWaterAssessment::AssessTank(Tank, Tuning, Guidance).Chemistry)
	{
	case EAquariaWaterBand::Safe:
		return 1.0;
	case EAquariaWaterBand::Danger:
		return 0.0;
	default:
		return CautionWaterScore;
	}
}

double AquariaEconomy::GetFishScore(const FAquariaTankState& Tank)
{
	if (Tank.Fish.IsEmpty())
	{
		return 0.0;
	}
	double Sum = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		const double Health = FMath::IsFinite(Fish.Health) ? FMath::Clamp(Fish.Health, 0.0, 1.0) : 0.0;
		const double Stress = FMath::IsFinite(Fish.Stress) ? FMath::Clamp(Fish.Stress, 0.0, 1.0) : 1.0;
		Sum += Health * (1.0 - StressWeight * Stress);
	}
	return Sum / Tank.Fish.Num();
}

double AquariaEconomy::GetCare(const FAquariaCareTally& Tally)
{
	const double DeathFactor = FMath::Max(1.0 - DeathPenaltyShare * FMath::Max(Tally.Deaths, 0), 0.0);
	return FMath::Clamp(Tally.GetWaterScore() * Tally.GetFishScore() * DeathFactor, 0.0, 1.0);
}

double AquariaEconomy::GetIncome(const FAquariaCareTally& Tally, double Reputation)
{
	const double DayShare = FMath::IsFinite(Tally.StockedSeconds) ? FMath::Clamp(Tally.StockedSeconds / AquariaUnits::SecondsPerDay, 0.0, 1.0) : 0.0;
	return DailyIncomeBase * GetCare(Tally) * DayShare * GetReputationFactor(Reputation);
}

bool AquariaEconomy::SharesReputation(const FAquariaTankState& Tank)
{
	return !Tank.Fish.IsEmpty() || Tank.Care.IsStocked();
}

double AquariaEconomy::GetReputationWeight(const TArray<FClosedDay>& Days, int32 OtherSharingTanks)
{
	double Largest = 0.0;
	double Sum = FMath::Max(OtherSharingTanks, 0);
	for (const FClosedDay& Closed : Days)
	{
		const double Share = FMath::IsFinite(Closed.Day.StockedSeconds) ? FMath::Clamp(Closed.Day.StockedSeconds / AquariaUnits::SecondsPerDay, 0.0, 1.0) : 0.0;
		Largest = FMath::Max(Largest, Share);
		Sum += Share;
	}
	return Sum > 0.0 ? FMath::Clamp(Largest / Sum, 0.0, 1.0) : 1.0;
}

void AquariaEconomy::TallyStep(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance, double DtSeconds,
	int32 Deaths, double Reputation, TArray<FAquariaCareDay>& OutClosed)
{
	using namespace AquariaEconomyImpl;
	if (!(DtSeconds > 0.0) || !FMath::IsFinite(DtSeconds) || !FMath::IsFinite(Tank.SimTimeSeconds))
	{
		return;
	}
	FAquariaCareTally& Tally = Tank.Care;
	// The step belongs to the day it started in. A tally of another day (a tank that was not
	// stepped for a while, or a broken one) is closed with what it holds.
	const int32 StartDay = AquariaUnits::DayNumber(Tank.SimTimeSeconds - DtSeconds);
	if (Tally.Day != StartDay)
	{
		if (Tally.SampledSeconds > 0.0)
		{
			OutClosed.Add(MakeDay(Tally, Tank.TankId, Reputation));
		}
		Tally = NewTally(StartDay);
	}
	// Only the part of the step before midnight is this day's (a step longer than the rest of the
	// day samples no more than the day has; the days it skips past are not tallied).
	const double StartSeconds = Tank.SimTimeSeconds - DtSeconds;
	const double Seconds = FMath::Clamp(FMath::Min(DtSeconds, AquariaUnits::DayEndSeconds(StartDay) - FMath::Max(StartSeconds, 0.0)), 0.0,
		FMath::Max(AquariaUnits::SecondsPerDay - Tally.SampledSeconds, 0.0));
	Tally.SampledSeconds += Seconds;
	// Only time with living fish is scored (M23): an empty tank is not being kept for anyone. A day
	// on which fish died stays scored to its end (the empty tank scores 0), so losing them all is
	// not cheaper than keeping them badly.
	if (!Tank.Fish.IsEmpty() || Deaths > 0 || Tally.Deaths > 0)
	{
		Tally.StockedSeconds += Seconds;
		Tally.WaterScoreSeconds += GetWaterScore(Tank, Tuning, Guidance) * Seconds;
		Tally.FishScoreSeconds += GetFishScore(Tank) * Seconds;
	}
	Tally.Deaths = static_cast<int32>(FMath::Min<int64>(static_cast<int64>(FMath::Max(Tally.Deaths, 0)) + FMath::Max(Deaths, 0), MaxDeathsPerDay));
	// Past midnight the day is over: it is paid, and the new day's tally opens.
	const int32 EndDay = AquariaUnits::DayNumber(Tank.SimTimeSeconds);
	if (EndDay != Tally.Day)
	{
		OutClosed.Add(MakeDay(Tally, Tank.TankId, Reputation));
		Tally = NewTally(EndDay);
	}
}

double AquariaEconomy::GetReputationChange(double Reputation, const FAquariaCareDay& Day, double ReputationWeight)
{
	// Reputation follows the care a day at a time: a partial day moves it by its share, and each
	// tank's day by its weight (the tanks' days together make one day's move).
	const double Weight = FMath::IsFinite(ReputationWeight) ? FMath::Clamp(ReputationWeight, 0.0, 1.0) : 1.0;
	const double DayShare = Weight * (FMath::IsFinite(Day.StockedSeconds) ? FMath::Clamp(Day.StockedSeconds / AquariaUnits::SecondsPerDay, 0.0, 1.0) : 0.0);
	const double Care = FMath::IsFinite(Day.Care) ? FMath::Clamp(Day.Care, 0.0, 1.0) : 0.0;
	const double From = FMath::IsFinite(Reputation) ? FMath::Clamp(Reputation, 0.0, MaxReputation) : StartingReputation;
	return (Care * MaxReputation - From) * ReputationDailyRate * DayShare;
}

void AquariaEconomy::PayDays(FAquariaEconomyState& Economy, TArray<FClosedDay> Days, double ReputationWeight)
{
	// A stable order for the records, whatever order the tanks were stepped in.
	Days.StableSort([](const FClosedDay& A, const FClosedDay& B)
	{
		return A.Day.TankId != B.Day.TankId ? A.Day.TankId < B.Day.TankId : A.Day.Day < B.Day.Day;
	});
	const double Reputation = FMath::IsFinite(Economy.Reputation) ? FMath::Clamp(Economy.Reputation, 0.0, MaxReputation) : StartingReputation;
	double Change = 0.0;
	for (const FClosedDay& Closed : Days)
	{
		const FAquariaCareDay& Day = Closed.Day;
		const double Income = FMath::IsFinite(Day.Income) ? FMath::Max(Day.Income, 0.0) : 0.0;
		const double Funds = FMath::IsFinite(Economy.Funds) ? Economy.Funds : 0.0;
		Economy.Funds = FMath::Clamp(Funds + Income, 0.0, MaxFunds);
		Change += GetReputationChange(Reputation, Day, ReputationWeight);
		Economy.History.Add(Day);
		FAquariaTransaction Transaction;
		Transaction.SimSeconds = Closed.SimSeconds;
		Transaction.Day = AquariaUnits::DayNumber(Closed.SimSeconds);
		Transaction.Kind = EAquariaTransactionKind::Income;
		Transaction.Amount = Income;
		Transaction.TankId = Day.TankId;
		Transaction.Label = FString::Printf(TEXT("Day %d's care"), Day.Day);
		AddTransaction(Economy, Transaction);
	}
	if (Economy.History.Num() > HistoryDays)
	{
		Economy.History.RemoveAt(0, Economy.History.Num() - HistoryDays);
	}
	Economy.Reputation = FMath::Clamp(Reputation + Change, 0.0, MaxReputation);
}

void AquariaEconomy::PayDay(FAquariaEconomyState& Economy, const FAquariaCareDay& Day, double SimSeconds, double ReputationWeight)
{
	PayDays(Economy, { FClosedDay{ Day, SimSeconds } }, ReputationWeight);
}

void AquariaEconomy::AddTransaction(FAquariaEconomyState& Economy, const FAquariaTransaction& Transaction)
{
	Economy.Transactions.Add(Transaction);
	if (Economy.Transactions.Num() > MaxTransactions)
	{
		Economy.Transactions.RemoveAt(0, Economy.Transactions.Num() - MaxTransactions);
	}
}

bool AquariaEconomy::Validate(const FAquariaEconomyState& Economy, TArray<FString>& OutErrors)
{
	using AquariaEconomyImpl::IsWithin;
	const int32 ErrorsBefore = OutErrors.Num();
	if (!IsWithin(Economy.Funds, 0.0, MaxFunds))
	{
		OutErrors.Add(FString::Printf(TEXT("Economy: Funds must be within 0..%g (is %g)."), MaxFunds, Economy.Funds));
	}
	if (!IsWithin(Economy.Reputation, 0.0, MaxReputation))
	{
		OutErrors.Add(FString::Printf(TEXT("Economy: Reputation must be within 0..%g (is %g)."), MaxReputation, Economy.Reputation));
	}
	if (Economy.History.Num() > HistoryDays)
	{
		OutErrors.Add(FString::Printf(TEXT("Economy: at most %d days of history are kept (has %d)."), HistoryDays, Economy.History.Num()));
	}
	if (Economy.Transactions.Num() > MaxTransactions)
	{
		OutErrors.Add(FString::Printf(TEXT("Economy: at most %d transactions are kept (has %d)."), MaxTransactions, Economy.Transactions.Num()));
	}
	for (int32 Index = 0; Index < Economy.History.Num(); ++Index)
	{
		const FAquariaCareDay& Day = Economy.History[Index];
		const bool bSound = Day.Day >= 1 && Day.Deaths >= 0 && IsWithin(Day.SampledSeconds, 0.0, AquariaUnits::SecondsPerDay)
			&& IsWithin(Day.StockedSeconds, 0.0, Day.SampledSeconds)
			&& IsWithin(Day.WaterScore, 0.0, 1.0) && IsWithin(Day.FishScore, 0.0, 1.0) && IsWithin(Day.Care, 0.0, 1.0)
			&& IsWithin(Day.ReputationFactor, MinReputationFactor, MinReputationFactor + 1.0) && IsWithin(Day.Income, 0.0, MaxFunds)
			&& Day.Deaths <= MaxDeathsPerDay;
		if (!bSound)
		{
			OutErrors.Add(FString::Printf(TEXT("Economy: history day %d holds a value out of range."), Index));
		}
	}
	for (int32 Index = 0; Index < Economy.Transactions.Num(); ++Index)
	{
		const FAquariaTransaction& Transaction = Economy.Transactions[Index];
		if (!IsWithin(Transaction.SimSeconds, 0.0, UE_DOUBLE_BIG_NUMBER) || Transaction.Day < 1 || !IsWithin(Transaction.Amount, -MaxFunds, MaxFunds))
		{
			OutErrors.Add(FString::Printf(TEXT("Economy: transaction %d holds a value out of range."), Index));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaEconomy::IsValidPrice(double Coins)
{
	return AquariaEconomyImpl::IsWithin(Coins, 0.0, MaxPriceCoins) && Coins == FMath::RoundToDouble(Coins);
}

bool AquariaEconomy::IsValidCharge(const FAquariaCharge& Charge)
{
	const bool bSpending = Charge.Kind == EAquariaTransactionKind::Purchase || Charge.Kind == EAquariaTransactionKind::Service
		|| Charge.Kind == EAquariaTransactionKind::Supplies;
	return bSpending && IsValidPrice(Charge.Coins);
}

bool AquariaEconomy::CanAfford(const FAquariaEconomyState& Economy, double Coins)
{
	return !(Coins > 0.0) || (FMath::IsFinite(Economy.Funds) && Coins <= Economy.Funds);
}

bool AquariaEconomy::Spend(FAquariaEconomyState& Economy, const FAquariaCharge& Charge, double SimSeconds)
{
	if (!IsValidCharge(Charge) || !CanAfford(Economy, Charge.Coins))
	{
		return false;
	}
	if (Charge.Coins <= 0.0)
	{
		return true;
	}
	Economy.Funds = FMath::Clamp(Economy.Funds - Charge.Coins, 0.0, MaxFunds);
	FAquariaTransaction Transaction;
	Transaction.SimSeconds = FMath::IsFinite(SimSeconds) ? FMath::Max(SimSeconds, 0.0) : 0.0;
	Transaction.Day = AquariaUnits::DayNumber(Transaction.SimSeconds);
	Transaction.Kind = Charge.Kind;
	Transaction.Amount = -Charge.Coins;
	Transaction.TankId = Charge.TankId;
	Transaction.Label = Charge.Label;
	AddTransaction(Economy, Transaction);
	return true;
}

bool AquariaEconomy::ValidateTally(const FAquariaCareTally& Tally, double SimTimeSeconds, const FString& Where, TArray<FString>& OutErrors)
{
	using AquariaEconomyImpl::IsWithin;
	const int32 ErrorsBefore = OutErrors.Num();
	const int32 TankDay = AquariaUnits::DayNumber(SimTimeSeconds);
	if (Tally.Day < 1 || Tally.Day > TankDay)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: the care tally's Day must be within 1..%d, the tank's game day (is %d)."), *Where, TankDay, Tally.Day));
	}
	// The time a day holds: up to its midnight, or on the tank's own day, what has passed of it.
	const int32 Day = FMath::Clamp(Tally.Day, 1, TankDay);
	const double DayEnd = Tally.Day == TankDay && FMath::IsFinite(SimTimeSeconds) ? FMath::Max(SimTimeSeconds, 0.0) : AquariaUnits::DayEndSeconds(Day);
	const double MaxSampled = FMath::Max(DayEnd - AquariaUnits::DayStartSeconds(Day), 0.0) * (1.0 + 1.0e-12) + 1.0e-6;
	if (!IsWithin(Tally.SampledSeconds, 0.0, MaxSampled))
	{
		OutErrors.Add(FString::Printf(TEXT("%s: the care tally's SampledSeconds must be within 0..%g, the time its day has had (is %g)."), *Where, MaxSampled, Tally.SampledSeconds));
	}
	else
	{
		// A little rounding over the sampled time is allowed: the scores are at most 1 a second.
		const double StockedLimit = Tally.SampledSeconds * (1.0 + 1.0e-9) + 1.0e-9;
		if (!IsWithin(Tally.StockedSeconds, 0.0, StockedLimit))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: the care tally's StockedSeconds must be within 0..its sampled seconds (is %g)."), *Where, Tally.StockedSeconds));
		}
		else
		{
			const double Limit = Tally.StockedSeconds * (1.0 + 1.0e-9) + 1.0e-9;
			if (!IsWithin(Tally.WaterScoreSeconds, 0.0, Limit) || !IsWithin(Tally.FishScoreSeconds, 0.0, Limit))
			{
				OutErrors.Add(FString::Printf(TEXT("%s: the care tally's score sums must be within 0..its stocked seconds."), *Where));
			}
		}
	}
	if (Tally.Deaths < 0 || Tally.Deaths > MaxDeathsPerDay)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: the care tally's Deaths must be within 0..%d (is %d)."), *Where, MaxDeathsPerDay, Tally.Deaths));
	}
	return OutErrors.Num() == ErrorsBefore;
}
