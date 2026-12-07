#include "UI/AquariaProgressView.h"

#include "Misc/Paths.h"
#include "UI/AquariaDebugText.h"

#define LOCTEXT_NAMESPACE "AquariaProgressView"

namespace AquariaProgressViewImpl
{
	FText GameTime(double SimSeconds)
	{
		return FText::FromString(AquariaDebugText::FormatGameTime(SimSeconds));
	}

	/** Why a save could not be used, as the end of "could not be loaded (...)". */
	FText WhyNotLoaded(const FAquariaAutoSaveEvent& Event)
	{
		if (Event.LatestState == EAquariaSaveFileState::FromNewerGame)
		{
			return LOCTEXT("WhyNewer", "it was made by a newer version of the game");
		}
		if (Event.LatestState == EAquariaSaveFileState::Damaged)
		{
			return LOCTEXT("WhyDamaged", "it is damaged");
		}
		return Event.Errors.IsEmpty() ? LOCTEXT("WhyUnknown", "it cannot be read") : FText::FromString(Event.Errors.Last());
	}

	FText FirstError(const TArray<FString>& Errors)
	{
		return Errors.IsEmpty() ? LOCTEXT("NoReason", "no reason was given.") : FText::FromString(Errors[0]);
	}
}

FText AquariaProgressView::IntervalText(double Seconds)
{
	if (Seconds >= 90.0)
	{
		const int32 Minutes = FMath::RoundToInt32(Seconds / 60.0);
		return FText::Format(LOCTEXT("EveryMinutes", "every {0} {0}|plural(one=minute,other=minutes)"), FText::AsNumber(Minutes));
	}
	const int32 Whole = FMath::Max(1, FMath::RoundToInt32(Seconds));
	return FText::Format(LOCTEXT("EverySeconds", "every {0} {0}|plural(one=second,other=seconds)"), FText::AsNumber(Whole));
}

FAquariaProgressView AquariaProgressView::Build(const FAquariaAutoSaveStatus& Status, const FDateTime& NowUtc, const FTimespan& UtcOffset)
{
	using namespace AquariaProgressViewImpl;
	FAquariaProgressView View;
	View.bAvailable = true;
	switch (Status.Off)
	{
	case EAquariaAutoSaveOff::None:
		View.Summary = FText::Format(LOCTEXT("SummaryOn", "Saved by itself {0} while anything changes, and when you quit; the game goes on from the last save when it starts. F5 saves at once, F9 goes back to the last save."),
			IntervalText(Status.IntervalSeconds));
		break;
	case EAquariaAutoSaveOff::NotAGame:
		View.Summary = LOCTEXT("SummaryEditor", "In the editor's Play nothing is saved by itself, and the game does not go on from the last save: save with F5 and load with F9.");
		break;
	case EAquariaAutoSaveOff::Testing:
		View.Summary = LOCTEXT("SummaryTesting", "Nothing is saved by itself while automated tests run.");
		break;
	case EAquariaAutoSaveOff::Diagnostics:
		View.Summary = LOCTEXT("SummaryDiagnostics", "Nothing is saved by itself in a soak or capture run.");
		break;
	case EAquariaAutoSaveOff::CommandLine:
		View.Summary = LOCTEXT("SummaryCommandLine", "Nothing is saved by itself: the game was started with -AquariaNoAutoSave. Save with F5 and load with F9.");
		break;
	case EAquariaAutoSaveOff::AnotherCopy:
		View.Summary = LOCTEXT("SummaryAnotherCopy", "Nothing is saved by itself: another copy of the game is running and saving to the same folder. Play in that one, or close it and start this one again.");
		break;
	case EAquariaAutoSaveOff::SaveNotLoaded:
	default:
		View.Summary = LOCTEXT("SummaryNotLoaded", "The saved aquarium could not be loaded, so nothing is saved by itself. Save (F5) to keep this aquarium: that file is then kept apart, not deleted, and saving by itself starts again.");
		break;
	}

	if (Status.bHasSaved)
	{
		const FDateTime LocalSaved = Status.LastSaved.SavedAtUtc + UtcOffset;
		const FDateTime LocalNow = NowUtc + UtcOffset;
		const FText Clock = FText::FromString(LocalSaved.ToString(TEXT("%H:%M")));
		const FText When = LocalSaved.GetDate() == LocalNow.GetDate()
			? FText::Format(LOCTEXT("SavedToday", "at {0}"), Clock)
			: FText::Format(LOCTEXT("SavedOtherDay", "on {0} at {1}"), FText::FromString(LocalSaved.ToString(TEXT("%Y-%m-%d"))), Clock);
		View.LastSaved = FText::Format(Status.bUnsaved
				? LOCTEXT("LastSavedChanged", "Last saved: the aquarium of {0}, {1}. It has changed since.")
				: LOCTEXT("LastSaved", "Last saved: the aquarium of {0}, {1}."),
			GameTime(Status.LastSaved.SimTimeSeconds), When);
	}
	else
	{
		View.LastSaved = Status.bStarted && !Status.bContinued
			? LOCTEXT("NotSavedNew", "Not saved yet: this aquarium is new.")
			: LOCTEXT("NotSaved", "Not saved yet this session.");
	}
	if (!Status.LastErrors.IsEmpty())
	{
		View.Problem = FText::Format(LOCTEXT("LastFailed", "The last save failed: {0} The save before it is unchanged."), FirstError(Status.LastErrors));
	}
	if (!Status.Directory.IsEmpty())
	{
		View.Folder = FText::Format(LOCTEXT("Folder", "Saves are kept in {0}"), FText::FromString(FPaths::ConvertRelativePathToFull(Status.Directory)));
	}
	View.SaveTooltip = LOCTEXT("SaveTip", "Save the aquarium now (F5). The save before it is kept as a backup.");
	View.bCanStartNew = Status.Off != EAquariaAutoSaveOff::AnotherCopy;
	View.StartNewTooltip = View.bCanStartNew
		? LOCTEXT("StartNewTip", "Start again with a new aquarium, as on a first start. This one is saved first, then set aside in the save folder with its backup: it is never deleted, and the game does not load it again by itself.")
		: LOCTEXT("StartNewAnotherCopyTip", "Not while another copy of the game is running and saving to the same folder.");
	return View;
}

FText AquariaProgressView::Message(const FAquariaAutoSaveEvent& Event, bool& bOutProblem)
{
	using namespace AquariaProgressViewImpl;
	bOutProblem = false;
	switch (Event.Kind)
	{
	case EAquariaAutoSaveEvent::Continued:
		return Event.Summary.bFromBackup
			? FText::Format(LOCTEXT("ContinuedBackup", "Welcome back: your aquarium goes on from {0}, its backup save (the latest save could not be used)."), GameTime(Event.Summary.SimTimeSeconds))
			: FText::Format(LOCTEXT("Continued", "Welcome back: your aquarium goes on from {0}, where it was saved."), GameTime(Event.Summary.SimTimeSeconds));
	case EAquariaAutoSaveEvent::NotContinued:
		bOutProblem = true;
		return Event.SetAsideName.IsEmpty()
			? FText::Format(LOCTEXT("NotContinued", "The saved aquarium could not be loaded ({0}), so a new one has started. Nothing is saved by itself until you save (F5), which keeps that file apart, not deleted."),
				WhyNotLoaded(Event))
			: FText::Format(LOCTEXT("NotContinuedSetAside", "The saved aquarium could not be loaded ({0}), so a new one has started, and is saved by itself. The old save is kept in the save folder as {1}, not deleted."),
				WhyNotLoaded(Event), FText::FromString(Event.SetAsideName));
	case EAquariaAutoSaveEvent::AnotherCopy:
		bOutProblem = true;
		return LOCTEXT("AnotherCopy", "Another copy of the game is running and saving to the same folder, so this one starts a new aquarium and saves nothing by itself. Play in the other copy, or close it and start this one again.");
	case EAquariaAutoSaveEvent::NewFailed:
		bOutProblem = true;
		return Event.SetAsideName.IsEmpty()
			? FText::Format(LOCTEXT("NewFailed", "The new aquarium could not be opened: {0} This aquarium goes on."), FirstError(Event.Errors))
			: FText::Format(LOCTEXT("NewFailedSetAside", "The new aquarium could not be opened: {0} This aquarium goes on; its last save is also kept in the save folder as {1}."),
				FirstError(Event.Errors), FText::FromString(Event.SetAsideName));
	case EAquariaAutoSaveEvent::StartedNew:
		if (Event.bOnRequest)
		{
			if (!Event.SetAsideName.IsEmpty())
			{
				return FText::Format(LOCTEXT("StartedNewSetAside", "A new aquarium. The one before is kept in the save folder as {0}, not deleted."), FText::FromString(Event.SetAsideName));
			}
			return Event.bSavesByItself
				? LOCTEXT("StartedNewRequest", "A new aquarium. It is saved by itself as you play and when you quit (Settings).")
				: LOCTEXT("StartedNewRequestNoAuto", "A new aquarium. Nothing is saved by itself here: save with F5.");
		}
		return LOCTEXT("StartedNewFirst", "A new aquarium. It is saved by itself as you play and when you quit, and goes on from there next time (Settings). F1 shows how to begin and the controls.");
	case EAquariaAutoSaveEvent::SaveFailed:
		bOutProblem = true;
		return FText::Format(LOCTEXT("SaveFailed", "Saving by itself failed: {0} The save before it is unchanged; try saving with F5."), FirstError(Event.Errors));
	case EAquariaAutoSaveEvent::Saved:
	default:
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
