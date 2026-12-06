#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

class UAquariaSpeciesDefinition;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** One fish in the fish panel's list. */
struct AQUARIA_API FAquariaFishListEntry
{
	FGuid FishId;
	/** "Neon tetra 3" */
	FText Name;
	/** The fish's most pressing need, or "Doing well". */
	FText Status;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
};

/** One labelled fact on the fish detail panel, judged where that makes sense. */
struct AQUARIA_API FAquariaFishFact
{
	FText Label;
	FText Value;
	/** Unknown for plain facts that are not judged (diet, habitat). */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
};

/** Everything the fish detail panel shows for one fish. */
struct AQUARIA_API FAquariaFishDetailView
{
	bool bFound = false;
	FGuid FishId;
	/** "Neon tetra 3" */
	FText Name;
	/** "Neon tetra · Paracheirodon innesi" */
	FText Species;
	/** "Fish 1A2B3C4D" */
	FText Identity;
	/** The worst of the judged facts. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** Hunger, size, temperature, pH, social group: needs judged against this tank. */
	TArray<FAquariaFishFact> Needs;
	/** Diet, temperament, habitat, care level: what the species is like. */
	TArray<FAquariaFishFact> Profile;
	FText CareNotes;
	/** What to do for this fish, most urgent first; empty when it is doing well. */
	TArray<FText> Suggestions;
	/** Said plainly until fish health is simulated. */
	FText HealthNote;
};

/** What the fish views are built from. Pointers are read only during the Build calls and may be null. */
struct AQUARIA_API FAquariaFishViewInput
{
	const FAquariaTankState* Tank = nullptr;
	const FAquariaWaterGuidance* Guidance = nullptr;
	/** Species definitions that may be in the tank, matched by SpeciesId (null entries skipped). */
	TArray<const UAquariaSpeciesDefinition*> Species;
};

/**
 * Builds the fish panel's list and detail content from simulation state and species data, with
 * no engine widgets, so it is unit-tested. Fish are identified by FishId; the number in a name
 * ("Neon tetra 3") is only a label, counted among fish of the same species in the tank's order.
 */
namespace AquariaFishView
{
	AQUARIA_API TArray<FAquariaFishListEntry> BuildList(const FAquariaFishViewInput& Input);

	/** The detail of one fish; bFound is false if the tank has no fish with this id. */
	AQUARIA_API FAquariaFishDetailView BuildDetail(const FAquariaFishViewInput& Input, const FGuid& FishId);

	/** Hunger from which a fish counts as hungry (Caution). Hunger does not harm fish yet. */
	inline constexpr double HungryLevel = 0.75;
}
