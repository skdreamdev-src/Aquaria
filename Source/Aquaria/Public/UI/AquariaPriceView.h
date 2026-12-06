#pragma once

#include "CoreMinimal.h"
#include "AquariaEconomy.h"

/** What something costs and whether the player can pay for it, for a button (M18). */
struct AQUARIA_API FAquariaPriceView
{
	/** Whole coins; 0 is free. */
	double Coins = 0.0;

	/** "40 coins", or "Free". */
	FText Text;

	/** The funds cover it: always when it is free or the funds are not known. */
	bool bAffordable = true;
};

/**
 * Prices on the panels and in the feedback line (M18): what a button costs, whether the player
 * can pay, what to say when they cannot, and the charge the HUD pays it with. Prices are content
 * (the definitions' PriceCoins and ServiceCoins, the equipment catalog's supplies).
 */
namespace AquariaPriceView
{
	/** Coins against the funds of Economy (null when they are not known: affordable). */
	AQUARIA_API FAquariaPriceView Make(double Coins, const FAquariaEconomyState* Economy);

	/** A button's label with its price: "Swap for: Basic LED bar (40 coins)". A free one's label is unchanged. */
	AQUARIA_API FText WithPrice(const FText& Label, const FAquariaPriceView& Price);

	/** A button's tooltip with its price: the tooltip, then "Costs 40 coins." or, when the funds are short, "Costs 40 coins: you have 12 coins." */
	AQUARIA_API FText TipWithPrice(const FText& Tip, const FAquariaPriceView& Price, const FAquariaEconomyState* Economy);

	/** Why something cannot be paid for: "Compact heater, 300 W costs 50 coins: you have 12 coins." */
	AQUARIA_API FText ShortOfCoins(const FText& What, double Coins, double Funds);

	/** A feedback message with what was paid: "Message Paid 40 coins." (unchanged when it was free). */
	AQUARIA_API FText WithPaid(const FText& Message, double Coins);

	/** A charge for the tank TankId, labelled with What (shown as written in the finance panel). */
	AQUARIA_API FAquariaCharge MakeCharge(EAquariaTransactionKind Kind, const FText& What, double Coins, const FGuid& TankId);
}
