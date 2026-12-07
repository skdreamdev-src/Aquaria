#pragma once

#include "CoreMinimal.h"
#include "AquariaCareState.h"
#include "AquariaEconomy.generated.h"

struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/**
 * The economy's values (M17). All are gameplay PLACEHOLDERS, to be balanced with prices (M18):
 * a tank kept well all day earns DailyIncomeBase x the reputation's factor. Coins are the only
 * currency; there is no real-money system.
 */
namespace AquariaEconomy
{
	/** Coins a new game starts with. */
	inline constexpr double StartingFunds = 500.0;

	/** Most coins the wallet holds (a sanity bound). */
	inline constexpr double MaxFunds = 1.0e9;

	/** Reputation a new game starts with, 0..MaxReputation. */
	inline constexpr double StartingReputation = 20.0;

	inline constexpr double MaxReputation = 100.0;

	/** Coins a tank earns for a full day of perfect care at a reputation factor of 1. */
	inline constexpr double DailyIncomeBase = 60.0;

	/** Share of the day's care each fish death costs (two deaths halve it, four take it all). */
	inline constexpr double DeathPenaltyShare = 0.25;

	/** Share of the gap to the day's care (x 100) the reputation closes in a full day. */
	inline constexpr double ReputationDailyRate = 0.15;

	/** The reputation's factor on income: MinReputationFactor at 0, MinReputationFactor + 1 at MaxReputation. */
	inline constexpr double MinReputationFactor = 0.5;

	/** A step's water score for Caution water (Safe 1, Danger 0; Unknown counts as Caution). */
	inline constexpr double CautionWaterScore = 0.5;

	/** How much a fish's stress lowers its score: health x (1 - StressWeight x stress). */
	inline constexpr double StressWeight = 0.5;

	/** Finished days kept for the Finance panel, across all tanks. */
	inline constexpr int32 HistoryDays = 14;

	/** Transactions kept for the Finance panel. */
	inline constexpr int32 MaxTransactions = 30;

	/** Most fish deaths a day's tally counts (a bound for damaged files; the count stops there). */
	inline constexpr int32 MaxDeathsPerDay = 1000000;

	/** The most anything may cost, coins (a bound for damaged content). */
	inline constexpr double MaxPriceCoins = 1.0e6;
}

/** What moved coins (M17 pays income; M18 adds spending). */
UENUM(BlueprintType)
enum class EAquariaTransactionKind : uint8
{
	/** A day's care paid. */
	Income,
	/** Equipment, media or other goods bought. */
	Purchase,
	/** Equipment serviced. */
	Service,
	/** Food, buffer and other supplies. */
	Supplies,
	/** A reward (objectives, from M19). */
	Reward
};

/** One movement of coins, for the Finance panel's record. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaTransaction
{
	GENERATED_BODY()

	/** When it happened: the tank's game time, s. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	double SimSeconds = 0.0;

	/** The game day it happened on, 1 on the first. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	int32 Day = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	EAquariaTransactionKind Kind = EAquariaTransactionKind::Income;

	/** Coins: positive in, negative out. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	double Amount = 0.0;

	/** The tank it was for (none for the player's own). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	FGuid TankId;

	/** What it was, for the player ("Day 3's care", a model's name). Shown as written. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	FString Label;
};

/** The player's coins and reputation, shared by all tanks (M17). Saved at the save's root. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaEconomyState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	double Funds = AquariaEconomy::StartingFunds;

	/** 0..MaxReputation: follows the care the tanks get, day after day. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	double Reputation = AquariaEconomy::StartingReputation;

	/** The last finished days, oldest first (at most AquariaEconomy::HistoryDays). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	TArray<FAquariaCareDay> History;

	/** The last transactions, oldest first (at most AquariaEconomy::MaxTransactions). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Economy")
	TArray<FAquariaTransaction> Transactions;
};

/** What paying for something takes (M18): the coins, and the record it leaves. */
struct AQUARIASIM_API FAquariaCharge
{
	/** Whole coins, 0..AquariaEconomy::MaxPriceCoins. 0 is free: nothing is taken or recorded. */
	double Coins = 0.0;

	/** Purchase, Service or Supplies. */
	EAquariaTransactionKind Kind = EAquariaTransactionKind::Purchase;

	/** What it was, for the player ("Compact heater, 200 W"). Shown as written. */
	FString Label;

	/** The tank it was for. */
	FGuid TankId;
};

/** How paying for an action went (M18). */
enum class EAquariaPurchaseResult : uint8
{
	/** Done, and paid (or free). */
	Done,
	/** Not done: the funds do not cover it. Nothing was taken. */
	CannotAfford,
	/** Not done: the charge is not valid, its tank is not registered, or the action itself failed. Nothing was taken. */
	Failed
};

/** The economy's rules (M17): care scores, closing a day, paying it, and the records. */
namespace AquariaEconomy
{
	/** A day closed in a step, and the tank's game time when it closed (for PayDays). */
	struct FClosedDay
	{
		FAquariaCareDay Day;
		double SimSeconds = 0.0;
	};

	/** MinReputationFactor + Reputation / MaxReputation (0.5..1.5); a broken reputation counts as the starting one. */
	AQUARIASIM_API double GetReputationFactor(double Reputation);

	/**
	 * A step's water score: the tank's chemistry band (the worst reading) as Safe 1, Caution 0.5,
	 * Danger 0. Temperature and pH are judged against the species with living fish in the tank, as
	 * the water panel judges them (the default ranges when it has none).
	 */
	AQUARIASIM_API double GetWaterScore(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance);

	/** A step's fish score: the living fish's average health x (1 - StressWeight x stress); 0 with no living fish. */
	AQUARIASIM_API double GetFishScore(const FAquariaTankState& Tank);

	/** The day's care from its tally: water x fish, less DeathPenaltyShare a death, 0..1. */
	AQUARIASIM_API double GetCare(const FAquariaCareTally& Tally);

	/** What a tally would pay at Reputation: DailyIncomeBase x care x the day's stocked share x the factor (a closed day rounds it to whole coins). */
	AQUARIASIM_API double GetIncome(const FAquariaCareTally& Tally, double Reputation);

	/**
	 * Whether a tank takes a share of the reputation's daily move (M23): it holds living fish, or
	 * its day being tallied is scored. The host shares the move among these tanks only.
	 */
	AQUARIASIM_API bool SharesReputation(const FAquariaTankState& Tank);

	/**
	 * The weight each reputation move of Days carries when they close together (M23): the largest
	 * stocked share of a day among them over the sum of their shares, with OtherSharingTanks (tanks
	 * that share the reputation but whose days close in other steps) counted as a whole day each.
	 * One tank moves the reputation by its own share; tanks kept together move it by their average
	 * care weighted by stocked time, so a tank stocked for minutes barely counts. 1 when no day was
	 * stocked.
	 */
	AQUARIASIM_API double GetReputationWeight(const TArray<FClosedDay>& Days, int32 OtherSharingTanks);

	/**
	 * Tallies the step of DtSeconds that just ended (the tank's clock is at its end), scoring the
	 * tank as it is now with Deaths fish dead in the step. The step is scored only if the tank
	 * now holds living fish, or fish died in it or earlier that day (M23: StockedSeconds); its
	 * deaths count either way. A tally of another day is closed first
	 * (with what it holds), and the step's day is closed when the step ends past midnight: each
	 * closed day is added to OutClosed, with its income worked out at Reputation (its reputation
	 * change is PayDay's).
	 */
	AQUARIASIM_API void TallyStep(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance, double DtSeconds,
		int32 Deaths, double Reputation, TArray<FAquariaCareDay>& OutClosed);

	/**
	 * How far a closed day moves a reputation of Reputation: toward its care x MaxReputation by
	 * ReputationDailyRate x its stocked share of a day x ReputationWeight (0..1: the host gives each
	 * of N tanks that share the reputation 1/N, so it follows their average care whatever their
	 * number). A day without fish (M23) moves it not at all.
	 */
	AQUARIASIM_API double GetReputationChange(double Reputation, const FAquariaCareDay& Day, double ReputationWeight = 1.0);

	/**
	 * Pays the days closed in one step together: each day's income into the funds (up to
	 * MaxFunds), the day into the history and its income into the transactions (in tank id order,
	 * then day), and the reputation moved once by all of them from where it stood
	 * (GetReputationChange), so the order the tanks come in does not matter.
	 */
	AQUARIASIM_API void PayDays(FAquariaEconomyState& Economy, TArray<FClosedDay> Days, double ReputationWeight = 1.0);

	/** Pays one closed day (PayDays with one day). SimSeconds is when it was paid. */
	AQUARIASIM_API void PayDay(FAquariaEconomyState& Economy, const FAquariaCareDay& Day, double SimSeconds, double ReputationWeight = 1.0);

	/** Records a transaction, dropping the oldest past MaxTransactions. Does not move the funds. */
	AQUARIASIM_API void AddTransaction(FAquariaEconomyState& Economy, const FAquariaTransaction& Transaction);

	/** Checks a loaded economy: funds 0..MaxFunds, reputation 0..MaxReputation, the records bounded and sound. */
	AQUARIASIM_API bool Validate(const FAquariaEconomyState& Economy, TArray<FString>& OutErrors);

	/** A price is whole coins within 0..MaxPriceCoins (0 is free). */
	AQUARIASIM_API bool IsValidPrice(double Coins);

	/** A charge's coins are a valid price, and its kind is spending (Purchase, Service or Supplies). */
	AQUARIASIM_API bool IsValidCharge(const FAquariaCharge& Charge);

	/** Whether the funds cover Coins (always for 0 or less). */
	AQUARIASIM_API bool CanAfford(const FAquariaEconomyState& Economy, double Coins);

	/**
	 * Takes a valid charge from the funds and records it (a negative amount) at SimSeconds, the
	 * tank's game time. A free charge (0 coins) takes and records nothing. Returns false, changing
	 * nothing, for an invalid charge or one the funds do not cover.
	 */
	AQUARIASIM_API bool Spend(FAquariaEconomyState& Economy, const FAquariaCharge& Charge, double SimSeconds);

	/**
	 * Checks a loaded tally against its tank's game time SimTimeSeconds: its day from 1 and not
	 * after the tank's (an earlier one is a stale tally, closed at the next step), its seconds no
	 * more than its day holds (15 h for day 1) and, on the tank's own day, than has passed of it,
	 * its stocked seconds within them and its sums within its stocked seconds, its deaths within
	 * 0..MaxDeathsPerDay.
	 */
	AQUARIASIM_API bool ValidateTally(const FAquariaCareTally& Tally, double SimTimeSeconds, const FString& Where, TArray<FString>& OutErrors);
}
