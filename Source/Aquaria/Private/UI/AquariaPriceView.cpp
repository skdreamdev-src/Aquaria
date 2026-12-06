#include "UI/AquariaPriceView.h"

#include "UI/AquariaFinanceView.h"

#define LOCTEXT_NAMESPACE "AquariaPriceView"

FAquariaPriceView AquariaPriceView::Make(double Coins, const FAquariaEconomyState* Economy)
{
	FAquariaPriceView Price;
	Price.Coins = FMath::IsFinite(Coins) ? FMath::Max(Coins, 0.0) : 0.0;
	Price.Text = Price.Coins > 0.0 ? AquariaFinanceView::Coins(Price.Coins) : LOCTEXT("Free", "Free");
	Price.bAffordable = !Economy || AquariaEconomy::CanAfford(*Economy, Price.Coins);
	return Price;
}

FText AquariaPriceView::WithPrice(const FText& Label, const FAquariaPriceView& Price)
{
	return Price.Coins > 0.0 ? FText::Format(LOCTEXT("WithPrice", "{0} ({1})"), Label, Price.Text) : Label;
}

FText AquariaPriceView::TipWithPrice(const FText& Tip, const FAquariaPriceView& Price, const FAquariaEconomyState* Economy)
{
	if (!(Price.Coins > 0.0))
	{
		return Tip;
	}
	const FText Cost = Price.bAffordable || !Economy
		? FText::Format(LOCTEXT("Costs", "Costs {0}."), Price.Text)
		: FText::Format(LOCTEXT("CostsShort", "Costs {0}: you have {1}."), Price.Text, AquariaFinanceView::Coins(Economy->Funds));
	return Tip.IsEmpty() ? Cost : FText::Format(LOCTEXT("TipAndCost", "{0} {1}"), Tip, Cost);
}

FText AquariaPriceView::ShortOfCoins(const FText& What, double Coins, double Funds)
{
	return FText::Format(LOCTEXT("ShortOfCoins", "{0} costs {1}: you have {2}."), What, AquariaFinanceView::Coins(Coins),
		AquariaFinanceView::Coins(FMath::IsFinite(Funds) ? FMath::Max(Funds, 0.0) : 0.0));
}

FText AquariaPriceView::WithPaid(const FText& Message, double Coins)
{
	return Coins > 0.0 ? FText::Format(LOCTEXT("WithPaid", "{0} Paid {1}."), Message, AquariaFinanceView::Coins(Coins)) : Message;
}

FAquariaCharge AquariaPriceView::MakeCharge(EAquariaTransactionKind Kind, const FText& What, double Coins, const FGuid& TankId)
{
	FAquariaCharge Charge;
	Charge.Coins = Coins;
	Charge.Kind = Kind;
	Charge.Label = What.ToString();
	Charge.TankId = TankId;
	return Charge;
}

#undef LOCTEXT_NAMESPACE
