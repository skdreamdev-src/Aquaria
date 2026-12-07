#pragma once

#include "CoreMinimal.h"
#include "Data/AquariaDataTypes.h"
#include "UI/AquariaFishView.h"
#include "UI/AquariaPriceView.h"
#include "UI/AquariaUIFormat.h"

class UAquariaObjectiveCatalog;
class UAquariaSpeciesDefinition;
struct FAquariaProgressionState;
struct FAquariaSimTuning;
struct FAquariaTankState;

/** Where in the tank a species swims, for the encyclopedia's filter (M20). */
enum class EAquariaSwimZoneFilter : uint8
{
	Any,
	/** Reaches the bottom (its band starts below a quarter of the swimmable height). */
	Bottom,
	/** Swims in the middle (its band reaches into 0.35..0.65). */
	Middle,
	/** Reaches the surface (its band ends above three quarters). */
	Top
};

/** How large an adult grows, for the encyclopedia's filter (M20). */
enum class EAquariaSpeciesSizeFilter : uint8
{
	Any,
	/** Under 5 cm. */
	Small,
	/** 5 cm to under 10 cm. */
	Medium,
	/** 10 cm or more. */
	Large
};

/** Which species the encyclopedia lists (M20). Every part narrows the list; the default lists them all. */
struct AQUARIA_API FAquariaEncyclopediaFilter
{
	/** Only this care level (unset: any). */
	TOptional<EAquariaCareDifficulty> Difficulty;
	/** Only this temperament (unset: any). */
	TOptional<EAquariaTemperament> Temperament;
	EAquariaSwimZoneFilter Zone = EAquariaSwimZoneFilter::Any;
	EAquariaSpeciesSizeFilter Size = EAquariaSpeciesSizeFilter::Any;
	/** Only species that would suit the aquarium in view now (no Danger among its fit facts). */
	bool bSuitsTankOnly = false;
	/** Only species the player has unlocked. */
	bool bUnlockedOnly = false;

	/** Lists every species. */
	bool IsEmpty() const;

	/** The filter with its next difficulty: any, beginner, intermediate, advanced, any... (and likewise for the others). */
	FAquariaEncyclopediaFilter NextDifficulty() const;
	FAquariaEncyclopediaFilter NextTemperament() const;
	FAquariaEncyclopediaFilter NextZone() const;
	FAquariaEncyclopediaFilter NextSize() const;

	/** For the HUD's structure signature: "d1 t- z0 s0 f0 u0". */
	FString GetKey() const;
};

/** A button that buys fish of a species for the aquarium in view (M21). */
struct AQUARIA_API FAquariaSpeciesBuyView
{
	/** How many fish it buys. */
	int32 Count = 1;
	/** "Buy one (3 coins)" / "Buy 5 for a group (15 coins)"; a locked species' says so. */
	FText Label;
	/** What buying them does (how stocked the aquarium would be), or why they cannot be bought; with the price. */
	FText Tooltip;
	/** What they all cost, and whether the funds cover it. */
	FAquariaPriceView Price;
	/** False while the species is locked, the aquarium has no room for them or the funds are short (Tooltip says why). */
	bool bEnabled = false;
	/**
	 * The aquarium would not suit them (fit Unsuitable), would be overstocked, or its filter's
	 * bacteria are not ready for them (M33: not cycled, catching up, or more waste than they take
	 * now): the button asks for confirmation.
	 */
	bool bNeedsConfirmation = false;
};

/** One species in the encyclopedia. */
struct AQUARIA_API FAquariaSpeciesEntryView
{
	FName SpeciesId;
	/** "Neon tetra" */
	FText CommonName;
	/** "Paracheirodon innesi" */
	FText ScientificName;
	/** One line: "3.5 cm · Peaceful · Beginner · Middle" */
	FText Summary;

	/** Care facts: size, diet, temperament, group, care level, swimming zone, temperature, pH, water (plain facts, band Unknown). */
	TArray<FAquariaFishFact> Facts;
	FText Habitat;
	FText CareNotes;
	/** The values are placeholders, still to be checked against husbandry sources. */
	bool bPlaceholder = false;

	/** Offered to the player (M20); a locked species says what unlocks it. */
	bool bUnlocked = true;
	FText LockedReason;
	/** The whole unlock rule ("Reputation 30"); empty for a species offered from the start. */
	FText Requirement;

	/** Living fish of the species in the aquarium in view. */
	int32 InTank = 0;
	/** How it would fare in the aquarium in view: the worst of FitFacts (Unknown without one). */
	EAquariaWaterBand Fit = EAquariaWaterBand::Unknown;
	/** "Suits this aquarium" / "Possible here, with care" / "Unsuitable for this aquarium now" / "No aquarium in view to compare with" */
	FText FitSummary;
	/** The fit in a word, for its badge: "Suits" / "With care" / "Unsuitable" (empty without an aquarium). */
	FText FitLabel;
	/** The reasons, each judged: water temperature, pH, tankmates (both ways), group, water type, stocking. */
	TArray<FAquariaFishFact> FitFacts;

	/** One fish's price (M21): "3 coins a fish", or "Free". */
	FText PriceLine;
	/**
	 * Buying for the aquarium in view (M21): one fish, then, for a schooling species short of its
	 * group, as many as complete it. Empty without an aquarium.
	 */
	TArray<FAquariaSpeciesBuyView> Buys;

	/** The player picked it: the panel shows its facts. */
	bool bSelected = false;
};

/** Everything the encyclopedia panel shows (M20). */
struct AQUARIA_API FAquariaEncyclopediaView
{
	/** False with no species to list (no catalog and no fish). */
	bool bHasSpecies = false;
	bool bHasTank = false;
	int32 TotalCount = 0;
	int32 UnlockedCount = 0;
	/** "6 species · 3 unlocked" */
	FText Summary;
	/** "Showing 2 of 6" when filtered, else empty. */
	FText Shown;
	/** The filter the view was built with (each filter button sets the next one). */
	FAquariaEncyclopediaFilter Filter;
	/** The filter's parts, each a button label: "Care: any", "Temperament: peaceful", "Zone: bottom", "Size: any". */
	FText DifficultyLabel;
	FText TemperamentLabel;
	FText ZoneLabel;
	FText SizeLabel;
	/** The species that pass the filter, in the catalog's order. */
	TArray<FAquariaSpeciesEntryView> Entries;
	/** When the filter leaves none: "No species match these filters." */
	FText Empty;
	/** How the encyclopedia judges, one sentence each (simplifications labelled). */
	TArray<FText> Notes;
};

/** What the encyclopedia view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaEncyclopediaViewInput
{
	/** The species to list, in order (the species catalog's, or the tank's own without one); null entries skipped. */
	TArray<const UAquariaSpeciesDefinition*> Species;
	/** The player's progression, for unlocks; null when not known (all unlocked). */
	const FAquariaProgressionState* Progression = nullptr;
	/** The objectives, to name those an unlock needs (optional). */
	const UAquariaObjectiveCatalog* Objectives = nullptr;
	/** The aquarium in view: its water and fish, for each species' fit (optional). */
	const FAquariaTankState* Tank = nullptr;
	/** The simulation's rules (how much harassment harms, the stocking rule); defaults without it. */
	const FAquariaSimTuning* Tuning = nullptr;
	/** The readings' bands, for the aquarium's cycle (M33, AquariaCycling); defaults without it. */
	const FAquariaWaterGuidance* Guidance = nullptr;
	/** The player's funds, for the buy buttons (null: not known, all affordable). */
	const FAquariaEconomyState* Economy = nullptr;
	FAquariaEncyclopediaFilter Filter;
	/** The species the player picked (none: no facts shown). */
	FName SelectedSpeciesId;
};

/**
 * Builds the species encyclopedia (M20) from content, the player's progression and the aquarium
 * in view, with no engine widgets, so it is unit-tested (Aquaria.UI.Panels.Encyclopedia). Each
 * species' fit uses the simulation's own rules: its tolerated ranges against the water now, and
 * FAquariaFishHealth::GetHarassment both ways with the fish living here.
 */
namespace AquariaEncyclopediaView
{
	AQUARIA_API FAquariaEncyclopediaView Build(const FAquariaEncyclopediaViewInput& Input);

	/** Whether a species passes the zone filter (its swimming height band). */
	AQUARIA_API bool MatchesZone(const UAquariaSpeciesDefinition& Species, EAquariaSwimZoneFilter Zone);

	/** Whether a species passes the size filter (its adult length). */
	AQUARIA_API bool MatchesSize(const UAquariaSpeciesDefinition& Species, EAquariaSpeciesSizeFilter Size);

	/**
	 * Why an aquarium cannot take more fish (M21), given its room (AquariaStocking::GetRoomForFish):
	 * "This aquarium holds at most 64 fish, living and dead: it has room for 2 more." The tank says it
	 * too when a purchase is refused.
	 */
	AQUARIA_API FText NoRoomReason(int32 Room);

	/** Why a purchase is refused when it would cost more than one charge can (AquariaEconomy::MaxPriceCoins). */
	AQUARIA_API FText OverPriceLimitReason();
}
