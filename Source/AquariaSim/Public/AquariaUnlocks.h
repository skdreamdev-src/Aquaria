#pragma once

#include "CoreMinimal.h"
#include "AquariaObjectiveState.h"
#include "AquariaUnlocks.generated.h"

/**
 * What the player must achieve before a piece of content is offered (M20): a reputation reached
 * and objectives completed. Content (species, equipment, filters, media, aquascape items) carries
 * one; an empty rule is unlocked from the start.
 *
 * Unlocks follow the highest reputation the player has reached (FAquariaProgressionState::
 * PeakReputation) and the objectives completed, which only ever grow: what is unlocked stays
 * unlocked when the reputation slips back. The simulation knows no content: the game checks each
 * definition's rule against the progression (AquariaUnlocks).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaUnlockRule
{
	GENERATED_BODY()

	/** The reputation the player must have reached at least once, 0..MaxReputation (0: none needed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unlock")
	double MinReputation = 0.0;

	/** Objectives the player must have completed (ids, "objective.<name>"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unlock")
	TArray<FName> RequiredObjectives;

	/** Asks for nothing: unlocked from the start. */
	bool IsFree() const { return MinReputation <= 0.0 && RequiredObjectives.IsEmpty(); }
};

namespace AquariaUnlocks
{
	/** Most objectives one rule may require. */
	inline constexpr int32 MaxRequiredObjectives = 8;

	/** The reputation part of Rule is met: the highest reputation reached is MinReputation or more. */
	AQUARIASIM_API bool IsReputationMet(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression);

	/** The objectives Rule requires that are not completed yet, in the rule's order. */
	AQUARIASIM_API TArray<FName> GetMissingObjectives(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression);

	/** Every part of Rule is met by Progression. */
	AQUARIASIM_API bool IsUnlocked(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression);

	/**
	 * Raises Progression.PeakReputation to Reputation when that is higher (the host after every
	 * step, a load after it sets the economy). A reputation that is not a number is ignored.
	 * Returns true if the peak rose.
	 */
	AQUARIASIM_API bool NoteReputation(FAquariaProgressionState& Progression, double Reputation);

	/**
	 * MinReputation within 0..MaxReputation, at most MaxRequiredObjectives objectives, each named
	 * "objective.<name>" and none twice. Each message starts with Where. Returns true if valid.
	 */
	AQUARIASIM_API bool ValidateRule(const FAquariaUnlockRule& Rule, const FString& Where, TArray<FString>& OutErrors);

	/** As ValidateRule, and every required objective is one of KnownObjectives (the objective catalog's). */
	AQUARIASIM_API bool ValidateRule(const FAquariaUnlockRule& Rule, const TSet<FName>& KnownObjectives, const FString& Where, TArray<FString>& OutErrors);
}
