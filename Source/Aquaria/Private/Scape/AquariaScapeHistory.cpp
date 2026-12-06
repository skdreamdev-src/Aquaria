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

void FAquariaScapeHistory::CommitUndo()
{
	if (!Done.IsEmpty())
	{
		Undone.Add(Done.Pop());
	}
}

void FAquariaScapeHistory::CommitRedo()
{
	if (!Undone.IsEmpty())
	{
		Done.Add(Undone.Pop());
	}
}

void FAquariaScapeHistory::Clear()
{
	Done.Reset();
	Undone.Reset();
}
