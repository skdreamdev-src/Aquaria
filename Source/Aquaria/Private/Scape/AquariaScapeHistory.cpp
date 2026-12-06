#include "Scape/AquariaScapeHistory.h"

FGuid FAquariaScapeEdit::GetItemId() const
{
	return After.IsSet() ? After->ItemId : (Before.IsSet() ? Before->ItemId : FGuid());
}

bool FAquariaScapeEdit::IsValid() const
{
	if (!Before.IsSet() && !After.IsSet())
	{
		return false;
	}
	if (Before.IsSet() && After.IsSet() && Before->ItemId != After->ItemId)
	{
		return false;
	}
	return GetItemId().IsValid();
}

void FAquariaScapeHistory::Record(const FAquariaScapeEdit& Edit)
{
	if (!Edit.IsValid())
	{
		return;
	}
	Undone.Reset();
	Done.Add(Edit);
	if (Done.Num() > MaxEdits)
	{
		Done.RemoveAt(0, Done.Num() - MaxEdits);
	}
}

namespace AquariaScapeHistoryImpl
{
	/** The side of an edit the item leaves takes its simulation state (M11: tannins), which time has changed since. */
	void KeepSimulationState(TOptional<FAquariaScapeItemState>& Side, const FAquariaScapeItemState* ItemNow)
	{
		if (Side.IsSet() && ItemNow && ItemNow->ItemId == Side->ItemId)
		{
			Side->TanninRemainingMg = ItemNow->TanninRemainingMg;
			Side->TanninReleasePerDay = ItemNow->TanninReleasePerDay;
		}
	}
}

void FAquariaScapeHistory::CommitUndo(const FAquariaScapeItemState* ItemNow)
{
	if (!Done.IsEmpty())
	{
		FAquariaScapeEdit Edit = Done.Pop();
		AquariaScapeHistoryImpl::KeepSimulationState(Edit.After, ItemNow);
		Undone.Add(MoveTemp(Edit));
	}
}

void FAquariaScapeHistory::CommitRedo(const FAquariaScapeItemState* ItemNow)
{
	if (!Undone.IsEmpty())
	{
		FAquariaScapeEdit Edit = Undone.Pop();
		AquariaScapeHistoryImpl::KeepSimulationState(Edit.Before, ItemNow);
		Done.Add(MoveTemp(Edit));
	}
}

void FAquariaScapeHistory::Clear()
{
	Done.Reset();
	Undone.Reset();
}
