#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

struct FAquariaCareTally;
struct FAquariaEconomyState;
struct FAquariaTankState;

/** One factor of today's care in the finance panel: what it is, how it stands, and what it means. */
struct AQUARIA_API FAquariaFinanceFactorView
{
	/** "Water" */
	FText Label;
	/** "92%" */
	FText Value;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** What it measures and where to act, one or two sentences. */
	FText Detail;
};

/** One finished day in the finance panel's record. */
struct AQUARIA_API FAquariaFinanceDayView
{
	/** "Day 3", or "Day 3 · another tank" for a tank not in view. */
	FText Label;
	/** "85%" */
	FText Care;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "+42 coins" */
	FText Income;
	/** "Water 100%, fish 85%, 1 fish died, over 15 h" */
	FText Detail;
};

/** One movement of coins in the finance panel's record. */
struct AQUARIA_API FAquariaFinanceTransactionView
{
	/** "Day 3, 00:00" */
	FText When;
	/** "Day 2's care" */
	FText Label;
	/** "+42" or "-12" */
	FText Amount;
	bool bIncoming = true;
};

/** Everything the finance panel and the status strip's coins chip show (M17). */
struct AQUARIA_API FAquariaFinanceView
{
	/** False without a simulation: nothing but Summary is set. */
	bool bHasEconomy = false;
	/** A tank is in view: today's care is shown. */
	bool bHasTank = false;

	/** "533 coins" */
	FText Funds;
	/** The whole coins Funds shows. */
	int64 FundsCoins = 0;
	/** "Known locally" */
	FText ReputationWord;
	/** "32 / 100" */
	FText ReputationValue;
	/** The reputation's effect on income and where it is heading. */
	FText ReputationDetail;
	/** The status strip's chip: "533 coins · Reputation 32" */
	FText Chip;
	FText ChipTooltip;

	/** "Today (day 3) so far" */
	FText TodayTitle;
	/** Today's care so far: Good from GoodCare, Caution from PoorCare, else Danger; Unknown before any of it is tallied. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "85%" */
	FText CareValue;
	/** "Well kept today" */
	FText Summary;
	FAquariaFinanceFactorView Water;
	FAquariaFinanceFactorView Fish;
	FAquariaFinanceFactorView Deaths;
	/** What today is worth so far and what it would pay at midnight (worth, not banked: a death lowers it). */
	FText Earned;
	/** What would most improve the care; empty when nothing is needed. */
	FText Advice;

	/** The last finished days, newest first (at most DaysShown). */
	TArray<FAquariaFinanceDayView> Days;
	/** The last movements of coins, newest first (at most TransactionsShown). */
	TArray<FAquariaFinanceTransactionView> Transactions;
	/** How income and reputation work, one sentence each. */
	TArray<FText> Notes;
};

/** What the finance view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaFinanceViewInput
{
	/** The player's coins and reputation (the simulation's). */
	const FAquariaEconomyState* Economy = nullptr;
	/** The tank in view, for today's care. */
	const FAquariaTankState* Tank = nullptr;
	/**
	 * Every tank's open day, the tank in view's among them: all of them move the reputation at
	 * midnight, so where it is heading is said from all of them. Empty counts the tank in view only.
	 */
	TArray<const FAquariaCareTally*> Tallies;
};

/**
 * Builds the finance panel's content from the economy and the tank in view, with no engine
 * widgets, so it is unit-tested (Aquaria.UI.Panels.FinanceView). Today's figures come from the
 * economy's own functions (AquariaEconomy::GetCare, GetIncome), so what the panel projects is
 * what the day pays.
 */
namespace AquariaFinanceView
{
	AQUARIA_API FAquariaFinanceView Build(const FAquariaFinanceViewInput& Input);

	/** "Little known", "Known locally", "Respected", "Admired" or "Renowned". */
	AQUARIA_API FText ReputationWord(double Reputation);

	/** Whole coins: "533 coins", "1 coin". */
	AQUARIA_API FText Coins(double Amount);

	/** A movement of whole coins with its sign: "+42", "-12", "0". */
	AQUARIA_API FText SignedCoins(double Amount);

	/** Today's care from which the tank counts as well kept. */
	inline constexpr double GoodCare = 0.75;
	/** Today's care below which the tank counts as poorly kept. */
	inline constexpr double PoorCare = 0.4;
	/** Finished days the panel lists. */
	inline constexpr int32 DaysShown = 7;
	/** Transactions the panel lists. */
	inline constexpr int32 TransactionsShown = 10;
}
