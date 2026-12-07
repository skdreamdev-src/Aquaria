#include "UI/AquariaFinanceView.h"

#include "AquariaEconomy.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "UI/AquariaDebugText.h"

#define LOCTEXT_NAMESPACE "AquariaFinanceView"

namespace AquariaFinanceViewImpl
{
	using namespace AquariaUIFormat;
	using namespace AquariaFinanceView;

	EAquariaWaterBand RateScore(double Score)
	{
		return !FMath::IsFinite(Score) ? EAquariaWaterBand::Unknown
			: Score >= GoodCare ? EAquariaWaterBand::Safe
			: Score >= PoorCare ? EAquariaWaterBand::Caution
			: EAquariaWaterBand::Danger;
	}

	int64 WholeCoins(double Amount)
	{
		return FMath::IsFinite(Amount) ? static_cast<int64>(FMath::RoundHalfFromZero(Amount)) : 0;
	}

	FAquariaFinanceDayView BuildDay(const FAquariaCareDay& Day, const FGuid& ViewedTankId)
	{
		FAquariaFinanceDayView View;
		View.Label = ViewedTankId.IsValid() && Day.TankId != ViewedTankId
			? FText::Format(LOCTEXT("DayOtherTank", "Day {0} · another tank"), FText::AsNumber(Day.Day))
			: FText::Format(LOCTEXT("DayLabel", "Day {0}"), FText::AsNumber(Day.Day));
		View.Income = FText::Format(LOCTEXT("DayIncome", "{0} coins"), SignedCoins(Day.Income));
		const FText Deaths = Day.Deaths > 0
			? FText::Format(LOCTEXT("DayDeaths", ", {0} {0}|plural(one=fish,other=fish) died"), FText::AsNumber(Day.Deaths))
			: FText::GetEmpty();
		// A day without fish (M23) is not scored: it paid nothing and left the reputation alone.
		if (!(Day.StockedSeconds > 0.0))
		{
			View.Care = LOCTEXT("DayNoFish", "No fish");
			View.Band = EAquariaWaterBand::Unknown;
			View.Detail = FText::Format(LOCTEXT("DayNoFishDetail", "Not scored: the tank held no fish{0}."), Deaths);
			return View;
		}
		View.Care = Percent(Day.Care);
		View.Band = RateScore(Day.Care);
		// A day with fish for less than a whole day (the first, which starts in the morning, or a tank stocked during it) says so.
		const FText Span = Day.StockedSeconds < AquariaUnits::SecondsPerDay - 1.0
			? FText::Format(LOCTEXT("DaySpan", ", over {0}"), Duration(Day.StockedSeconds))
			: FText::GetEmpty();
		View.Detail = FText::Format(LOCTEXT("DayDetail", "Water {0}, fish {1}{2}{3}"), Percent(Day.WaterScore), Percent(Day.FishScore), Deaths, Span);
		return View;
	}

	FAquariaFinanceTransactionView BuildTransaction(const FAquariaTransaction& Transaction)
	{
		FAquariaFinanceTransactionView View;
		View.When = FText::FromString(AquariaDebugText::FormatGameTime(Transaction.SimSeconds));
		View.Label = FText::FromString(Transaction.Label);
		View.Amount = SignedCoins(Transaction.Amount);
		View.bIncoming = Transaction.Amount >= 0.0;
		return View;
	}

	/** Today's care in the tank in view: its factors, what it earns, and the advice. */
	void BuildToday(FAquariaFinanceView& View, const FAquariaTankState& Tank, double Reputation)
	{
		const FAquariaCareTally& Tally = Tank.Care;
		// Only time with fish is scored (M23).
		const bool bTallied = Tally.IsStocked();
		const bool bEmpty = Tank.Fish.IsEmpty() && !bTallied;
		const double WaterScore = Tally.GetWaterScore();
		const double FishScore = Tally.GetFishScore();
		const double Care = AquariaEconomy::GetCare(Tally);
		const int32 Deaths = FMath::Max(Tally.Deaths, 0);

		View.TodayTitle = FText::Format(LOCTEXT("TodayTitle", "Today (day {0}) so far"), FText::AsNumber(Tally.Day));
		View.Band = bTallied ? RateScore(Care) : EAquariaWaterBand::Unknown;
		View.CareValue = bTallied ? Percent(Care) : bEmpty ? LOCTEXT("CareNoFish", "No fish") : LOCTEXT("CareNotYet", "Not yet");
		View.Summary = bEmpty ? LOCTEXT("SummaryNoFish", "Not scored today: no fish")
			: !bTallied ? LOCTEXT("SummaryNotYet", "Today's care is being tallied.")
			: View.Band == EAquariaWaterBand::Safe ? LOCTEXT("SummaryGood", "Well kept today")
			: View.Band == EAquariaWaterBand::Caution ? LOCTEXT("SummaryFair", "Fairly kept today")
			: LOCTEXT("SummaryPoor", "Poorly kept today");

		View.Water.Label = LOCTEXT("WaterFactor", "Water");
		View.Water.Value = bTallied ? Percent(WaterScore) : LOCTEXT("FactorNotYet", "Not yet");
		View.Water.Band = bTallied ? RateScore(WaterScore) : EAquariaWaterBand::Unknown;
		View.Water.Detail = FText::Format(LOCTEXT("WaterFactorDetail", "How safe the water was today: Good water counts fully, Caution {0}, Danger not at all. The water panel says what to fix."),
			Percent(AquariaEconomy::CautionWaterScore));

		View.Fish.Label = LOCTEXT("FishFactor", "Fish");
		View.Fish.Value = bTallied ? Percent(FishScore) : LOCTEXT("FactorNotYet", "Not yet");
		View.Fish.Band = bTallied ? RateScore(FishScore) : EAquariaWaterBand::Unknown;
		View.Fish.Detail = Tank.Fish.IsEmpty()
			? LOCTEXT("FishFactorNone", "No fish in this tank: a tank earns from the fish it keeps.")
			: LOCTEXT("FishFactorDetail", "The fish's health, less what stress takes from it, averaged over the day. The fish panel says what each needs.");

		View.Deaths.Label = LOCTEXT("DeathsFactor", "Deaths");
		View.Deaths.Value = Deaths == 0 ? LOCTEXT("DeathsNone", "None") : FText::AsNumber(Deaths);
		View.Deaths.Band = Deaths == 0 ? EAquariaWaterBand::Safe : Deaths == 1 ? EAquariaWaterBand::Caution : EAquariaWaterBand::Danger;
		View.Deaths.Detail = FText::Format(LOCTEXT("DeathsFactorDetail", "Each fish that dies costs {0} of the day's care."), Percent(AquariaEconomy::DeathPenaltyShare));

		// What the day pays at midnight if the rest of it goes as it has (the payout's own formula).
		const double Factor = AquariaEconomy::GetReputationFactor(Reputation);
		const double SoFar = AquariaEconomy::GetIncome(Tally, Reputation);
		const double RestSeconds = AquariaUnits::DayNumber(Tank.SimTimeSeconds) == Tally.Day && !Tank.Fish.IsEmpty()
			? FMath::Max(AquariaUnits::DayEndSeconds(Tally.Day) - Tank.SimTimeSeconds, 0.0) : 0.0;
		const double Projected = SoFar + AquariaEconomy::DailyIncomeBase * Care * Factor * RestSeconds / AquariaUnits::SecondsPerDay;
		View.Earned = bEmpty ? LOCTEXT("EarnedNoFish", "A tank is scored only while it holds fish: without them it earns nothing and leaves your reputation alone, so a new tank can cycle empty at no cost.")
			: !bTallied ? LOCTEXT("EarnedNotYet", "Nothing tallied yet today: each tank is paid at midnight for the day's care.")
			: FText::Format(LOCTEXT("Earned", "Today so far is worth {0}, paid at midnight. Kept like this until then, the day pays about {1}."),
				Coins(SoFar), Coins(Projected));

		// The weakest factor first.
		if (Tank.Fish.IsEmpty())
		{
			View.Advice = LOCTEXT("AdviceNoFish", "A tank with no fish earns nothing: income comes from the fish kept in it, and only their days move your reputation.");
		}
		else if (Deaths > 0)
		{
			View.Advice = FText::Format(LOCTEXT("AdviceDeaths", "{0} {0}|plural(one=fish,other=fish) died today, which costs {1} of the day's care. The fish panel says why; take the dead out before they rot."),
				FText::AsNumber(Deaths), Percent(FMath::Min(AquariaEconomy::DeathPenaltyShare * Deaths, 1.0)));
		}
		else if (bTallied && Care < GoodCare)
		{
			View.Advice = WaterScore <= FishScore
				? LOCTEXT("AdviceWater", "The water holds the care back: it was not Good all day. The water panel says what to fix.")
				: LOCTEXT("AdviceFish", "The fish hold the care back: stressed or weak fish count for less. The fish panel says what they need.");
		}
	}
}

FText AquariaFinanceView::ReputationWord(double Reputation)
{
	const double Value = FMath::IsFinite(Reputation) ? Reputation : 0.0;
	return Value >= 80.0 ? LOCTEXT("RepRenowned", "Renowned")
		: Value >= 60.0 ? LOCTEXT("RepAdmired", "Admired")
		: Value >= 40.0 ? LOCTEXT("RepRespected", "Respected")
		: Value >= 20.0 ? LOCTEXT("RepKnown", "Known locally")
		: LOCTEXT("RepLittle", "Little known");
}

FText AquariaFinanceView::Coins(double Amount)
{
	const int64 Whole = AquariaFinanceViewImpl::WholeCoins(Amount);
	return FText::Format(LOCTEXT("Coins", "{0} {1}|plural(one=coin,other=coins)"), FText::AsNumber(Whole), Whole);
}

FText AquariaFinanceView::SignedCoins(double Amount)
{
	const int64 Whole = AquariaFinanceViewImpl::WholeCoins(Amount);
	return Whole > 0 ? FText::Format(LOCTEXT("CoinsIn", "+{0}"), FText::AsNumber(Whole))
		: Whole < 0 ? FText::Format(LOCTEXT("CoinsOut", "-{0}"), FText::AsNumber(-Whole))
		: FText::AsNumber(0);
}

FAquariaFinanceView AquariaFinanceView::Build(const FAquariaFinanceViewInput& Input)
{
	using namespace AquariaFinanceViewImpl;
	FAquariaFinanceView View;
	if (!Input.Economy)
	{
		View.Summary = LOCTEXT("NoEconomy", "No running simulation.");
		return View;
	}
	const FAquariaEconomyState& Economy = *Input.Economy;
	View.bHasEconomy = true;
	const double Reputation = FMath::IsFinite(Economy.Reputation) ? FMath::Clamp(Economy.Reputation, 0.0, AquariaEconomy::MaxReputation) : 0.0;
	const int32 ReputationShown = FMath::FloorToInt32(Reputation);
	View.FundsCoins = FMath::IsFinite(Economy.Funds) ? static_cast<int64>(FMath::FloorToDouble(FMath::Max(Economy.Funds, 0.0) + 1.0e-6)) : 0;
	View.Funds = Coins(static_cast<double>(View.FundsCoins));
	View.ReputationWord = ReputationWord(Reputation);
	View.ReputationValue = FText::Format(LOCTEXT("ReputationValue", "{0} / {1}"), FText::AsNumber(ReputationShown), FText::AsNumber(FMath::RoundToInt32(AquariaEconomy::MaxReputation)));
	View.Chip = FText::Format(LOCTEXT("Chip", "{0} · Reputation {1}"), View.Funds, FText::AsNumber(ReputationShown));
	View.ChipTooltip = FText::Format(LOCTEXT("ChipTooltip", "Coins and reputation ({0}). Open the finance panel: what each day earns and why."), View.ReputationWord);

	const FText FactorText = FText::Format(LOCTEXT("ReputationFactor", "Income x{0}."), Compact(AquariaEconomy::GetReputationFactor(Reputation), 2));
	FText Heading = LOCTEXT("ReputationHeading", "Reputation follows how well the tanks are kept, a little each day.");
	// Where today's care takes it at midnight: every stocked tank's day moves it, each by its share
	// of the day with fish (AquariaEconomy::PayDays), so the tanks' care is averaged over that time.
	TArray<const FAquariaCareTally*> Tallies = Input.Tallies;
	if (Tallies.IsEmpty() && Input.Tank)
	{
		Tallies.Add(&Input.Tank->Care);
	}
	double CareSeconds = 0.0;
	double StockedSeconds = 0.0;
	int32 StockedTanks = 0;
	for (const FAquariaCareTally* Tally : Tallies)
	{
		if (Tally && Tally->IsStocked())
		{
			++StockedTanks;
			CareSeconds += AquariaEconomy::GetCare(*Tally) * Tally->StockedSeconds;
			StockedSeconds += Tally->StockedSeconds;
		}
	}
	if (StockedSeconds > 0.0)
	{
		const double Average = CareSeconds / StockedSeconds;
		const double Target = Average * AquariaEconomy::MaxReputation;
		const FText Care = StockedTanks > 1
			? FText::Format(LOCTEXT("ReputationCareTanks", "The tanks' care today ({0} on average)"), Percent(Average))
			: FText::Format(LOCTEXT("ReputationCareTank", "Today's care ({0})"), Percent(Average));
		Heading = Target >= Reputation + 0.5 ? FText::Format(LOCTEXT("ReputationRising", "{0} is above it, so it rises at midnight."), Care)
			: Target <= Reputation - 0.5 ? FText::Format(LOCTEXT("ReputationFalling", "{0} is below it, so it falls at midnight."), Care)
			: FText::Format(LOCTEXT("ReputationSteady", "{0} matches it, so it holds."), Care);
	}
	View.ReputationDetail = FText::Format(LOCTEXT("ReputationDetail", "{0} {1}"), FactorText, Heading);

	if (Input.Tank)
	{
		View.bHasTank = true;
		BuildToday(View, *Input.Tank, Reputation);
	}
	else
	{
		View.Summary = LOCTEXT("NoTank", "No running aquarium in view.");
	}

	const FGuid ViewedTankId = Input.Tank ? Input.Tank->TankId : FGuid();
	for (int32 Index = Economy.History.Num() - 1; Index >= 0 && View.Days.Num() < DaysShown; --Index)
	{
		View.Days.Add(BuildDay(Economy.History[Index], ViewedTankId));
	}
	for (int32 Index = Economy.Transactions.Num() - 1; Index >= 0 && View.Transactions.Num() < TransactionsShown; --Index)
	{
		View.Transactions.Add(BuildTransaction(Economy.Transactions[Index]));
	}

	View.Notes.Add(FText::Format(LOCTEXT("NoteIncome", "Each tank is paid at midnight for the day's care: up to {0} coins for a whole day, times the reputation's multiplier (x{1} to x{2})."),
		FText::AsNumber(FMath::RoundToInt32(AquariaEconomy::DailyIncomeBase)), Compact(AquariaEconomy::MinReputationFactor, 1),
		Compact(AquariaEconomy::MinReputationFactor + 1.0, 1)));
	View.Notes.Add(LOCTEXT("NoteCare", "A day's care is its water times its fish: safe water and healthy, calm fish all day make 100%."));
	View.Notes.Add(LOCTEXT("NoteReputation", "Reputation moves a little each day toward the care the tanks get: it takes a week or more of good keeping to build, and neglect wears it down."));
	View.Notes.Add(LOCTEXT("NoteSpending", "Coins pay for new equipment, fresh filter media, servicing worn parts, feeder food and buffer doses: each button shows its price. Hand feeding, water changes, rinsing media, trimming, scrubbing and settings are free."));
	return View;
}

#undef LOCTEXT_NAMESPACE
