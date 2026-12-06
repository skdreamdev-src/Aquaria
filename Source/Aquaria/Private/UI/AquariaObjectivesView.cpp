#include "UI/AquariaObjectivesView.h"

#include "AquariaEconomy.h"
#include "AquariaObjectives.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "UI/AquariaFinanceView.h"

#define LOCTEXT_NAMESPACE "AquariaObjectivesView"

namespace AquariaObjectivesViewImpl
{
	using namespace AquariaUIFormat;

	/** A fraction as a whole percent, rounded down while it falls short (so 79.6% of 80% does not read "80%"). */
	FText ShortPercent(double Fraction, bool bMet)
	{
		const double Safe = FMath::IsFinite(Fraction) ? FMath::Clamp(Fraction, 0.0, 1.0) : 0.0;
		return bMet ? Percent(Safe) : Percent(FMath::FloorToDouble(Safe * 100.0) / 100.0);
	}

	/** A fraction as a whole percent, rounded up while it is above its limit (so 20.4% of 20% does not read "20%"). */
	FText OverPercent(double Fraction, bool bMet)
	{
		const double Safe = FMath::IsFinite(Fraction) ? FMath::Clamp(Fraction, 0.0, 1.0) : 0.0;
		return bMet ? Percent(Safe) : Percent(FMath::CeilToDouble(Safe * 100.0 - 1e-9) / 100.0);
	}

	/** A held time for "Held {0} of {1}", rounded down while the hold is short (so 23.5 h of 24 h reads "23 h"). */
	FText HeldDuration(double HeldSeconds, double NeededSeconds)
	{
		if (HeldSeconds >= NeededSeconds)
		{
			return Duration(NeededSeconds);
		}
		// The unit Duration shows for this length (minutes, hours, days), whole units only.
		const double Unit = HeldSeconds < 3600.0 ? 60.0 : HeldSeconds < 2.0 * 86400.0 ? 3600.0 : 86400.0;
		return Duration(FMath::FloorToDouble(HeldSeconds / Unit) * Unit);
	}

	FText OfTarget(const FText& Value, const FText& Target)
	{
		return FText::Format(LOCTEXT("ValueOfTarget", "{0} (needs {1})"), Value, Target);
	}

	FText SpeciesName(FName SpeciesId, const TArray<const UAquariaSpeciesDefinition*>& Species)
	{
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			if (Definition && Definition->SpeciesId == SpeciesId && !Definition->CommonName.IsEmpty())
			{
				return Definition->CommonName;
			}
		}
		return NameFromId(SpeciesId);
	}

	FAquariaObjectiveConditionView BuildCondition(const FAquariaObjectiveCondition& Condition, const FAquariaObjectiveSpec& Spec,
		const TArray<const UAquariaSpeciesDefinition*>& Species)
	{
		using EFactor = EAquariaObjectiveFactor;
		FAquariaObjectiveConditionView View;
		View.bMet = Condition.bMet;
		View.Band = Condition.bMet ? EAquariaWaterBand::Safe : EAquariaWaterBand::Caution;
		const auto Count = [](double Value) { return FText::AsNumber(FMath::FloorToInt64(FMath::IsFinite(Value) ? FMath::Max(Value, 0.0) : 0.0)); };
		switch (Condition.Factor)
		{
		case EFactor::WaterChemistry:
		case EFactor::Ammonia:
		case EFactor::Nitrite:
			View.Label = Condition.Factor == EFactor::WaterChemistry ? LOCTEXT("ChemistryLabel", "Water chemistry")
				: Condition.Factor == EFactor::Ammonia ? LOCTEXT("AmmoniaLabel", "Ammonia")
				: LOCTEXT("NitriteLabel", "Nitrite");
			View.Value = Condition.bMet ? BandLabel(Condition.Band) : OfTarget(BandLabel(Condition.Band), BandLabel(EAquariaWaterBand::Safe));
			View.Band = Condition.Band == EAquariaWaterBand::Unknown && !Condition.bMet ? EAquariaWaterBand::Caution : Condition.Band;
			break;
		case EFactor::NoFilter:
			View.Label = LOCTEXT("NoFilterLabel", "Filter");
			View.Value = LOCTEXT("NoFilterValue", "None installed: bacteria need a filter to live on");
			break;
		case EFactor::BioMaturity:
			View.Label = LOCTEXT("BioLabel", "Filter bacteria");
			View.Value = Condition.bMet ? ShortPercent(Condition.Value, true) : OfTarget(ShortPercent(Condition.Value, false), Percent(Condition.Target));
			break;
		case EFactor::MediaBacteria:
			View.Label = LOCTEXT("MediaBacteriaLabel", "Bacteria on its weakest medium");
			View.Value = Condition.bMet ? ShortPercent(Condition.Value, true) : OfTarget(ShortPercent(Condition.Value, false), Percent(Condition.Target));
			break;
		case EFactor::SchoolGroup:
			if (Condition.Subject.IsNone())
			{
				View.Label = LOCTEXT("SchoolNoneLabel", "School");
				View.Value = LOCTEXT("SchoolNoneValue", "No living fish of a species that needs a group");
			}
			else
			{
				View.Label = FText::Format(LOCTEXT("SchoolLabel", "{0} in the group"), SpeciesName(Condition.Subject, Species));
				View.Value = Condition.bMet ? Count(Condition.Value) : OfTarget(Count(Condition.Value), Count(Condition.Target));
			}
			break;
		case EFactor::SchoolHealth:
			View.Label = FText::Format(LOCTEXT("SchoolHealthLabel", "Weakest {0}'s health"), SpeciesName(Condition.Subject, Species));
			View.Value = Condition.bMet ? ShortPercent(Condition.Value, true) : OfTarget(ShortPercent(Condition.Value, false), Percent(Condition.Target));
			break;
		case EFactor::Plants:
			View.Label = FText::Format(LOCTEXT("PlantsLabel", "Plants grown to {0} or more"), Percent(Spec.MinPlantFullness));
			View.Value = Condition.bMet ? Count(Condition.Value) : OfTarget(Count(Condition.Value), Count(Condition.Target));
			break;
		case EFactor::Species:
			View.Label = LOCTEXT("SpeciesLabel", "Species of fish");
			View.Value = Condition.bMet ? Count(Condition.Value) : OfTarget(Count(Condition.Value), Count(Condition.Target));
			break;
		case EFactor::Clarity:
		{
			View.Label = LOCTEXT("ClarityLabel", "Clarity");
			// Rounded down while it falls short, so 84.6% of 85% does not read "85%".
			const double Clarity = FMath::IsFinite(Condition.Value) ? FMath::Clamp(Condition.Value, 0.0, 100.0) : 0.0;
			const FText Value = FText::Format(LOCTEXT("ClarityValue", "{0}%"), Number(Condition.bMet ? Clarity : FMath::FloorToDouble(Clarity), 0));
			View.Value = Condition.bMet ? Value : OfTarget(Value, FText::Format(LOCTEXT("ClarityTarget", "{0}% or more"), Number(Condition.Target, 0)));
			View.Band = Condition.bMet ? EAquariaWaterBand::Safe : Condition.Band == EAquariaWaterBand::Danger ? EAquariaWaterBand::Danger : EAquariaWaterBand::Caution;
			break;
		}
		case EFactor::ClogWaiting:
			View.Label = LOCTEXT("ClogWaitingLabel", "Sponge load");
			View.Value = FText::Format(LOCTEXT("ClogWaitingValue", "{0}: the goal waits for it to clog ({1})"),
				ShortPercent(Condition.Value, Condition.bMet), Percent(Condition.Target));
			// Waiting is not a fault: it shows as neither good nor a warning.
			View.Band = Condition.bMet ? EAquariaWaterBand::Safe : EAquariaWaterBand::Unknown;
			break;
		case EFactor::CleanedLoad:
			View.Label = LOCTEXT("CleanedLabel", "Clogged sponge");
			View.Value = Condition.bMet ? FText::Format(LOCTEXT("CleanedValueMet", "Cleaned ({0})"), ShortPercent(Condition.Value, true))
				: FText::Format(LOCTEXT("CleanedValue", "{0} loaded: clean it to {1} or less"), OverPercent(Condition.Value, false), Percent(Condition.Target));
			break;
		case EFactor::CareDays:
			View.Label = LOCTEXT("CareDaysLabel", "Good days in a row");
			View.Value = Condition.bMet ? Count(Condition.Value) : OfTarget(Count(Condition.Value), Count(Condition.Target));
			break;
		case EFactor::Reputation:
			View.Label = LOCTEXT("ReputationLabel", "Reputation");
			// Met within the check's tolerance just below the target: shown rounded, not floored below it.
			View.Value = Condition.bMet ? Number(FMath::IsFinite(Condition.Value) ? FMath::Max(Condition.Value, 0.0) : 0.0, 0)
				: OfTarget(Count(Condition.Value), Number(Condition.Target, 0));
			break;
		}
		return View;
	}

	/** How far an open objective has come, from its check and the tank's streak. */
	void BuildProgress(FAquariaObjectiveView& View, const FAquariaObjectiveSpec& Spec, const FAquariaObjectiveCheck& Check, const FAquariaObjectiveStreak* Streak,
		const FAquariaEconomyState* Economy)
	{
		View.bMetNow = Check.bMet;
		if (AquariaObjectives::IsHeld(Spec.Kind))
		{
			const double Needed = Spec.HoldHours * AquariaUnits::SecondsPerHour;
			const double Held = Streak ? FMath::Clamp(Streak->HeldSeconds, 0.0, Needed) : 0.0;
			// A hold of 0 h completes as soon as it is met, so its bar is full only then.
			View.ProgressFraction = Needed > 0.0 ? AquariaObjectives::GetHeldFraction(Spec, Streak) : Check.bMet ? 1.0 : 0.0;
			View.Progress = !Check.bMet
				? FText::Format(LOCTEXT("HeldBroken", "Not held now: once every condition is met it must hold {0} without a break."), Duration(Needed))
				: Held <= 0.0
					? FText::Format(LOCTEXT("HeldStarting", "Met: it must hold {0} without a break."), Duration(Needed))
					: FText::Format(LOCTEXT("Held", "Held {0} of {1}."), HeldDuration(Held, Needed), Duration(Needed));
			return;
		}
		switch (Spec.Kind)
		{
		case EAquariaObjectiveKind::CareDays:
		{
			const int32 Days = Streak ? FMath::Max(Streak->DaysInRow, 0) : 0;
			View.ProgressFraction = Spec.Days > 0 ? FMath::Clamp(static_cast<double>(Days) / Spec.Days, 0.0, 1.0) : 0.0;
			View.Progress = FText::Format(LOCTEXT("CareDaysProgress", "{0} of {1} {1}|plural(one=day,other=days) in a row with {2} care or more; each day counts when it ends at midnight."),
				FText::AsNumber(Days), FText::AsNumber(Spec.Days), Percent(Spec.MinCare));
			break;
		}
		case EAquariaObjectiveKind::ClearedClog:
		{
			const bool bWatching = Streak && Streak->ClogFilterId.IsValid();
			View.ProgressFraction = Check.bMet ? 1.0 : bWatching ? 0.5 : 0.0;
			View.Progress = Check.bMet
				? LOCTEXT("ClogCleaned", "Cleaned, with its bacteria kept: the goal is done as soon as the game runs on.")
				: bWatching
				? LOCTEXT("ClogWatching", "A filter's sponge is clogged: rinse it gently, in tank water, to keep its bacteria.")
				: LOCTEXT("ClogWaiting", "Nothing to clean yet: the sponge fills with dirt over days, faster with more fish and food.");
			break;
		}
		case EAquariaObjectiveKind::Reputation:
		{
			const double Reputation = Economy && FMath::IsFinite(Economy->Reputation) ? Economy->Reputation : 0.0;
			View.ProgressFraction = Spec.MinReputation > 0.0 ? FMath::Clamp(Reputation / Spec.MinReputation, 0.0, 1.0) : 1.0;
			View.Progress = FText::Format(LOCTEXT("ReputationProgress", "Reputation {0} of {1}."),
				FText::AsNumber(FMath::FloorToInt32(FMath::Clamp(Reputation, 0.0, AquariaEconomy::MaxReputation))), Number(Spec.MinReputation, 0));
			break;
		}
		default:
			View.ProgressFraction = Check.bMet ? 1.0 : 0.0;
			break;
		}
	}

	FText NameOf(const UAquariaObjectiveDefinition* Definition, FName ObjectiveId)
	{
		return Definition && !Definition->DisplayName.IsEmpty() ? Definition->DisplayName : NameFromId(ObjectiveId);
	}

	/** "60 coins and 2 reputation", "60 coins", "2 reputation", or empty when it pays nothing. */
	FText RewardParts(double Coins, double Reputation)
	{
		const bool bCoins = FMath::IsFinite(Coins) && Coins >= 0.5;
		const bool bReputation = FMath::IsFinite(Reputation) && Reputation > 0.0;
		const FText ReputationText = FText::Format(LOCTEXT("ReputationAmount", "{0} reputation"), Compact(bReputation ? Reputation : 0.0, 1));
		if (bCoins && bReputation)
		{
			return FText::Format(LOCTEXT("RewardBoth", "{0} and {1}"), AquariaFinanceView::Coins(Coins), ReputationText);
		}
		return bCoins ? AquariaFinanceView::Coins(Coins) : bReputation ? ReputationText : FText::GetEmpty();
	}
}

FText AquariaObjectivesView::Reward(double Coins, double Reputation)
{
	const FText Parts = AquariaObjectivesViewImpl::RewardParts(Coins, Reputation);
	return Parts.IsEmpty() ? LOCTEXT("RewardNone", "No reward") : FText::Format(LOCTEXT("Reward", "Reward: {0}"), Parts);
}

FText AquariaObjectivesView::Completed(const FText& Names, int32 Count, double Coins, double Reputation)
{
	const FText Paid = AquariaObjectivesViewImpl::RewardParts(Coins, Reputation);
	return Paid.IsEmpty() ? FText::Format(LOCTEXT("DoneNothing", "{1}|plural(one=Goal,other=Goals) done: {0}."), Names, Count)
		: FText::Format(LOCTEXT("Done", "{1}|plural(one=Goal,other=Goals) done: {0}. You earned {2} (Goals panel)."), Names, Count, Paid);
}

FAquariaObjectivesView AquariaObjectivesView::Build(const FAquariaObjectivesViewInput& Input)
{
	using namespace AquariaObjectivesViewImpl;
	FAquariaObjectivesView View;
	if (!Input.Catalog || !Input.Progression)
	{
		View.Summary = LOCTEXT("NoObjectives", "No goals are set for this game.");
		return View;
	}
	View.bHasObjectives = true;
	const FAquariaProgressionState& Progression = *Input.Progression;
	const bool bCanCheck = Input.Tank && Input.Tuning && Input.Guidance && Input.Economy;
	View.bHasTank = bCanCheck;

	for (const UAquariaObjectiveDefinition* Definition : Input.Catalog->GetObjectives())
	{
		const FAquariaObjectiveSpec& Spec = Definition->Spec;
		++View.TotalCount;
		if (Progression.IsCompleted(Spec.ObjectiveId))
		{
			continue; // listed below, in the order they were completed
		}
		FAquariaObjectiveView Entry;
		Entry.ObjectiveId = Spec.ObjectiveId;
		Entry.Name = NameOf(Definition, Spec.ObjectiveId);
		Entry.Description = Definition->Description;
		Entry.Reward = Reward(AquariaEconomy::IsValidPrice(Spec.RewardCoins) ? Spec.RewardCoins : 0.0, Spec.RewardReputation);
		if (!AquariaObjectives::IsAvailable(Spec, Progression))
		{
			Entry.Status = EAquariaObjectiveStatus::Locked;
			TArray<FText> Waiting;
			for (const FName Required : Spec.Requires)
			{
				if (!Progression.IsCompleted(Required))
				{
					Waiting.Add(NameOf(Input.Catalog->FindObjective(Required), Required));
				}
			}
			Entry.LockedBy = FText::Format(LOCTEXT("LockedBy", "Opens after: {0}"), FText::Join(FText::FromString(TEXT(", ")), Waiting));
			View.Locked.Add(MoveTemp(Entry));
			continue;
		}
		Entry.Status = EAquariaObjectiveStatus::Open;
		Entry.Hint = Definition->Hint;
		if (bCanCheck)
		{
			const FAquariaObjectiveStreak* Streak = Input.Tank->ObjectiveStreaks.FindByPredicate([&Spec](const FAquariaObjectiveStreak& Each) { return Each.ObjectiveId == Spec.ObjectiveId; });
			const FAquariaObjectiveCheck Check = AquariaObjectives::Check(Spec, *Input.Tank, *Input.Tuning, *Input.Guidance, *Input.Economy, Streak);
			for (const FAquariaObjectiveCondition& Condition : Check.Conditions)
			{
				Entry.Conditions.Add(BuildCondition(Condition, Spec, Input.Species));
			}
			BuildProgress(Entry, Spec, Check, Streak, Input.Economy);
		}
		else
		{
			Entry.Progress = LOCTEXT("NoTankProgress", "Look at an aquarium to see how it stands.");
		}
		View.Open.Add(MoveTemp(Entry));
	}

	// Completed, newest first: those the catalog still offers by their words, others by their ids.
	for (int32 Index = Progression.Completed.Num() - 1; Index >= 0; --Index)
	{
		const FAquariaObjectiveCompletion& Done = Progression.Completed[Index];
		const UAquariaObjectiveDefinition* Definition = Input.Catalog->FindObjective(Done.ObjectiveId);
		FAquariaObjectiveView Entry;
		Entry.ObjectiveId = Done.ObjectiveId;
		Entry.Status = EAquariaObjectiveStatus::Completed;
		Entry.Name = NameOf(Definition, Done.ObjectiveId);
		Entry.Description = Definition ? Definition->Description : FText::GetEmpty();
		const FText Paid = RewardParts(Done.RewardCoins, Done.RewardReputation);
		Entry.CompletedDetail = Paid.IsEmpty()
			? FText::Format(LOCTEXT("CompletedNoReward", "Done on day {0}."), FText::AsNumber(Done.Day))
			: FText::Format(LOCTEXT("CompletedDetail", "Done on day {0}: paid {1}."), FText::AsNumber(Done.Day), Paid);
		if (Definition)
		{
			++View.CompletedCount;
		}
		View.Completed.Add(MoveTemp(Entry));
	}

	View.Summary = View.TotalCount == 0 ? LOCTEXT("NoGoals", "No goals are set for this game.")
		: View.CompletedCount == View.TotalCount ? LOCTEXT("AllDone", "Every goal is done.")
		: FText::Format(LOCTEXT("Summary", "{0} of {1} goals done"), FText::AsNumber(View.CompletedCount), FText::AsNumber(View.TotalCount));
	View.Chip = FText::Format(LOCTEXT("Chip", "Goals {0}/{1}"), FText::AsNumber(View.CompletedCount), FText::AsNumber(View.TotalCount));
	if (View.Open.IsEmpty())
	{
		View.ChipTooltip = View.Summary;
	}
	else
	{
		TArray<FText> Names;
		for (const FAquariaObjectiveView& Open : View.Open)
		{
			Names.Add(Open.Name);
		}
		View.ChipTooltip = FText::Format(LOCTEXT("ChipTooltip", "{0}. Open now: {1}. Click for the Goals panel."), View.Summary, FText::Join(FText::FromString(TEXT(", ")), Names));
	}

	View.Notes.Add(LOCTEXT("NoteShared", "Goals are the player's, shared by every aquarium: each is done once, by the first aquarium to meet it. The conditions shown are the aquarium in view."));
	View.Notes.Add(LOCTEXT("NoteHold", "A goal that must hold starts counting when it opens, and starts again whenever a condition breaks."));
	View.Notes.Add(LOCTEXT("NoteReward", "Rewards are paid at once, into your coins and reputation (Finance panel). Targets and rewards are placeholders still being balanced."));
	return View;
}

#undef LOCTEXT_NAMESPACE
