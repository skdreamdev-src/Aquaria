#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.h"
#include "Data/AquariaDataTypes.h"
#include "UI/AquariaUIFormat.h"

class UAquariaSpeciesDefinition;
struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** One fish in the fish panel's list. */
struct AQUARIA_API FAquariaFishListEntry
{
	FGuid FishId;
	/** "Neon tetra 3", or "Neon tetra 1 (dead)" */
	FText Name;
	/** The fish's most pressing problem, or "Doing well" / "Dead". */
	FText Status;
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** A dead fish still in the tank (listed after the living). */
	bool bDead = false;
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
	/** The fish died; its body is still in the tank. */
	bool bDead = false;
	FGuid FishId;
	/** "Neon tetra 3" */
	FText Name;
	/** "Neon tetra · Paracheirodon innesi" */
	FText Species;
	/** "Fish 1A2B3C4D" */
	FText Identity;
	/** The worst of the judged facts. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/**
	 * Health, stress and what stresses it most, from the simulation's own numbers. For a dead
	 * fish: when and of what it died, and how much of its body is left to rot.
	 */
	TArray<FAquariaFishFact> Condition;
	/** Hunger, size, temperature, pH, social group: needs judged against this tank (living fish). */
	TArray<FAquariaFishFact> Needs;
	/** Diet, temperament, habitat, care level: what the species is like. */
	TArray<FAquariaFishFact> Profile;
	FText CareNotes;
	/** What to do for this fish, most urgent first; empty when it is doing well. */
	TArray<FText> Suggestions;
	/** How health works, in brief (simplified gameplay rules). */
	FText HealthNote;
	/**
	 * A living fish's card offers Rehome (M21): it leaves the aquarium for good. Enabled only when the
	 * fish is healthy enough (bRehomeEnabled, AquariaStocking::CanRehome); RehomeTip says what it
	 * does, or why it cannot be done yet.
	 */
	bool bCanRehome = false;
	bool bRehomeEnabled = false;
	FText RehomeTip;
};

/** How well the tank's species suit each other: shared water ranges, groups, temperament, size. */
struct AQUARIA_API FAquariaFishCompatibilityView
{
	/** The worst of the facts; Unknown with no living fish. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "All species get along" / "Tankmates harass some fish" / ... */
	FText Summary;
	/** Temperature, pH, groups, temperament and size, swimming zones. */
	TArray<FAquariaFishFact> Facts;
};

/** The fish panel's and chip's headline: how many fish, how many need care or died. */
struct AQUARIA_API FAquariaFishSummaryView
{
	int32 Living = 0;
	/** Dead fish still in the tank. */
	int32 Dead = 0;
	/** Living fish whose band is Caution or Danger. */
	int32 NeedCare = 0;
	/** Danger while a dead fish is in the tank; otherwise the worst living fish's band. */
	EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
	/** "Fish 19 · 1 dead" / "Fish 20 · 2 need care" / "Fish 20" */
	FText ChipLabel;
	/** What to do about dead fish (empty when there are none). */
	FText DeadAdvice;
	bool bCanRemoveDead = false;
};

/** What the fish views are built from. Pointers are read only during the Build calls and may be null. */
struct AQUARIA_API FAquariaFishViewInput
{
	const FAquariaTankState* Tank = nullptr;
	/** The simulation's rules (stressors, thresholds); defaults are used without it. */
	const FAquariaSimTuning* Tuning = nullptr;
	const FAquariaWaterGuidance* Guidance = nullptr;
	/** Species definitions that may be in the tank, matched by SpeciesId (null entries skipped). */
	TArray<const UAquariaSpeciesDefinition*> Species;
};

/**
 * Builds the fish panel's list, detail, compatibility and summary from simulation state and
 * species data, with no engine widgets, so it is unit-tested. Fish are identified by FishId; the
 * number in a name ("Neon tetra 3") is only a label, counted among fish of the same species in
 * the tank's order (dead fish are counted among the dead). Health and stress, and what stresses
 * a fish, come from FAquariaFishHealth: what the panel says harms a fish is what does.
 */
namespace AquariaFishView
{
	AQUARIA_API TArray<FAquariaFishListEntry> BuildList(const FAquariaFishViewInput& Input);

	/** The detail of one fish, living or dead; bFound is false if the tank has no fish with this id. */
	AQUARIA_API FAquariaFishDetailView BuildDetail(const FAquariaFishViewInput& Input, const FGuid& FishId);

	AQUARIA_API FAquariaFishCompatibilityView BuildCompatibility(const FAquariaFishViewInput& Input);

	AQUARIA_API FAquariaFishSummaryView BuildSummary(const FAquariaFishViewInput& Input);

	/**
	 * Why a fish cannot be rehomed yet (M21): "Tetra 2 is too weak to move: only a fish at 80% health
	 * or more can be rehomed. Nurse it back first." The tank says it too when it refuses.
	 */
	AQUARIA_API FText TooWeakToRehome(const FText& Name, const FAquariaSimTuning& Tuning);

	/** A diet as the panels show it: "Omnivore (eats most foods)". */
	AQUARIA_API FText DietLabel(EAquariaDiet Diet);

	/** "Peaceful", "Semi-aggressive", "Aggressive" */
	AQUARIA_API FText TemperamentLabel(EAquariaTemperament Temperament);

	/** "Beginner", "Intermediate", "Advanced" */
	AQUARIA_API FText DifficultyLabel(EAquariaCareDifficulty Difficulty);

	/** A stressor in a sentence: "ammonia", "low oxygen", "a group too small". */
	AQUARIA_API FText StressorName(EAquariaStressor Stressor);

	/** A stressor as a label: "Ammonia", "Low oxygen", "Small group". */
	AQUARIA_API FText StressorTitle(EAquariaStressor Stressor);

	/** "ammonia poisoning", "lack of oxygen", "starvation", ... ("unknown causes" for None). */
	AQUARIA_API FText CauseOfDeath(EAquariaStressor Cause);

	/** Hunger from which a fish counts as hungry (Caution); hunger stresses it from the tuning's FishHungerStressStart. */
	inline constexpr double HungryLevel = 0.75;
	/** Health from which a fish counts as healthy (Safe), and below which its health is poor (Danger). */
	inline constexpr double HealthyLevel = 0.8;
	inline constexpr double PoorHealthLevel = 0.4;
	/** Stressors from this size are listed as causes. */
	inline constexpr double ListedStressor = 0.02;
	/** At most this many causes are listed for a fish. */
	inline constexpr int32 MaxListedStressors = 3;
}
