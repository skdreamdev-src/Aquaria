#pragma once

#include "CoreMinimal.h"
#include "AquariaUnlocks.h"

class UAquariaObjectiveCatalog;
struct FAquariaProgressionState;
struct FAquariaTankSetup;

/** Where a piece of content's unlock stands for the player (M20). */
struct AQUARIA_API FAquariaUnlockView
{
	/** Offered: the rule is met, or the progression is not known. */
	bool bUnlocked = true;

	/** Locked: what is still missing, "Unlocks at reputation 30 (your best so far: 22) and with the goal A steady week." Empty when unlocked. */
	FText Reason;

	/** The whole rule, met or not: "Reputation 30 and the goal A steady week". Empty for a rule that asks for nothing. */
	FText Requirement;
};

/** One offer of a tank's setup that asks for something before it is offered (M20). */
struct AQUARIA_API FAquariaUnlockable
{
	/** Its id: "species.otocinclus", "heater.compact_300w" (content ids carry their kind, so they never clash). */
	FName Id;
	/** "Otocinclus" */
	FText Name;
	FAquariaUnlockRule Rule;
};

/**
 * The words for unlocks (M20), shared by the panels that offer content: swaps, media, aquascape
 * items and the encyclopedia. A null progression means it is not known: everything is offered,
 * as a null economy makes everything affordable.
 */
namespace AquariaUnlockView
{
	AQUARIA_API FAquariaUnlockView Make(const FAquariaUnlockRule& Rule, const FAquariaProgressionState* Progression, const UAquariaObjectiveCatalog* Objectives);

	/** A locked option's label: "Swap for: Basic LED bar (locked)". */
	AQUARIA_API FText LockedLabel(const FText& Label);

	/** An objective's name from the catalog ("A steady week"), or one made from its id. */
	AQUARIA_API FText ObjectiveName(FName ObjectiveId, const UAquariaObjectiveCatalog* Objectives);

	/**
	 * Every offer of a tank's setup that asks for something (free ones are left out), each once:
	 * the species catalog's species, then the equipment catalog's filters, heaters, lights, air pumps
	 * and feeders, the media catalog's media, the aquascape catalog's items and the tank format
	 * catalog's formats (M23).
	 */
	AQUARIA_API TArray<FAquariaUnlockable> Gather(const FAquariaTankSetup& Setup);

	/** The ids of Offers unlocked under Progression. */
	AQUARIA_API TSet<FName> GetUnlockedIds(TConstArrayView<FAquariaUnlockable> Offers, const FAquariaProgressionState& Progression);

	/** The names of Offers unlocked now that were not before, in Offers' order. */
	AQUARIA_API TArray<FText> GetNewlyUnlocked(TConstArrayView<FAquariaUnlockable> Offers, const TSet<FName>& Before, const TSet<FName>& Now);

	/** "Unlocked: Otocinclus." / "Unlocked: Lava rock and Zeolite." / "Unlocked: A, B, C and 2 more." Empty for no names. */
	AQUARIA_API FText Announcement(TConstArrayView<FText> Names);
}
