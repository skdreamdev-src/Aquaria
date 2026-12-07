#pragma once

#include "CoreMinimal.h"
#include "Save/AquariaAutoSaveSubsystem.h"

/** The Settings panel's card on keeping the aquarium (M34): how it is saved, the last save, and starting a new one. */
struct AQUARIA_API FAquariaProgressView
{
	/** False when this world has no automatic saving to show (no card). */
	bool bAvailable = false;
	/** How the aquarium is kept: saved by itself, or why not. */
	FText Summary;
	/** The last save this session, or that there is none yet. */
	FText LastSaved;
	/** A failed save, shown in the advice colour; empty when there is none. */
	FText Problem;
	/** Where the saves are. */
	FText Folder;
	FText SaveTooltip;
	/** Starting a new aquarium is offered (it asks for confirmation). */
	bool bCanStartNew = false;
	FText StartNewTooltip;
};

namespace AquariaProgressView
{
	/**
	 * The card from the automatic saving's status. NowUtc and UtcOffset (local time less UTC) say
	 * when the last save was, in the player's clock: "at 15:42", or with its date on another day.
	 */
	AQUARIA_API FAquariaProgressView Build(const FAquariaAutoSaveStatus& Status, const FDateTime& NowUtc, const FTimespan& UtcOffset);

	/** "every 5 minutes", "every 30 seconds": the interval in words. */
	AQUARIA_API FText IntervalText(double Seconds);

	/**
	 * What to tell the player of an event: empty for one not told (a save made by itself, which the
	 * card shows). bOutProblem: shown as a problem (always shown, before any report).
	 */
	AQUARIA_API FText Message(const FAquariaAutoSaveEvent& Event, bool& bOutProblem);
}
