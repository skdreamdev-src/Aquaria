#pragma once

#include "CoreMinimal.h"
#include "AquariaScapeState.h"

/**
 * One edit of a tank's aquascape: the item before and after it. Before is unset for an item
 * added, After for an item removed; both are set for a move, turn or resize.
 */
struct AQUARIA_API FAquariaScapeEdit
{
	TOptional<FAquariaScapeItemState> Before;
	TOptional<FAquariaScapeItemState> After;

	/** The id of the item edited. */
	FGuid GetItemId() const;

	/** True when it names one item, set on at least one side, the same id on both. */
	bool IsValid() const;
};

/**
 * Undo and redo for the aquascape edits of one tank, oldest first. Plain data: the tank actor
 * applies the edits it hands out. Undoing an edit puts its Before back; redoing puts its After
 * back. The history is linear, so every state it restores is one the placement rules allowed;
 * anything that changes the aquascape outside it (loading a save) must clear it.
 */
class AQUARIA_API FAquariaScapeHistory
{
public:
	/** Edits kept for undo; the oldest go first. */
	static constexpr int32 MaxEdits = 100;

	/** Adds an edit that was just made and forgets what could be redone. Invalid edits are ignored. */
	void Record(const FAquariaScapeEdit& Edit);

	bool CanUndo() const { return !Done.IsEmpty(); }
	bool CanRedo() const { return !Undone.IsEmpty(); }

	/** The edit Undo would take back, or null. */
	const FAquariaScapeEdit* PeekUndo() const { return Done.IsEmpty() ? nullptr : &Done.Last(); }

	/** The edit Redo would make again, or null. */
	const FAquariaScapeEdit* PeekRedo() const { return Undone.IsEmpty() ? nullptr : &Undone.Last(); }

	/**
	 * Call once PeekUndo's edit is taken back: it moves to the redo list. ItemNow is the item as it
	 * stood before the undo (null if absent): its simulation state (tannins left) replaces the
	 * edit's After, so a redo brings it back as it was, not as it was first placed.
	 */
	void CommitUndo(const FAquariaScapeItemState* ItemNow = nullptr);

	/** Call once PeekRedo's edit is made again: it moves back to the undo list. ItemNow updates its Before likewise. */
	void CommitRedo(const FAquariaScapeItemState* ItemNow = nullptr);

	void Clear();

	int32 GetUndoCount() const { return Done.Num(); }
	int32 GetRedoCount() const { return Undone.Num(); }

private:
	TArray<FAquariaScapeEdit> Done;
	TArray<FAquariaScapeEdit> Undone;
};
