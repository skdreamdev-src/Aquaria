#include "UI/AquariaUnlockView.h"

#include "AquariaUnlocks.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Tank/AquariaTankSetup.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaUnlockView"

namespace AquariaUnlockViewImpl
{
	FText Names(TConstArrayView<FName> ObjectiveIds, const UAquariaObjectiveCatalog* Objectives)
	{
		TArray<FText> Names;
		for (const FName& ObjectiveId : ObjectiveIds)
		{
			Names.Add(AquariaUnlockView::ObjectiveName(ObjectiveId, Objectives));
		}
		return FText::Join(FText::FromString(TEXT(", ")), Names);
	}

	/** "the goal A steady week" / "the goals A cycled filter, A steady week" */
	FText Goals(TConstArrayView<FName> ObjectiveIds, const UAquariaObjectiveCatalog* Objectives)
	{
		return ObjectiveIds.Num() == 1
			? FText::Format(LOCTEXT("OneGoal", "the goal {0}"), Names(ObjectiveIds, Objectives))
			: FText::Format(LOCTEXT("Goals", "the goals {0}"), Names(ObjectiveIds, Objectives));
	}
}

FText AquariaUnlockView::ObjectiveName(FName ObjectiveId, const UAquariaObjectiveCatalog* Objectives)
{
	const UAquariaObjectiveDefinition* Objective = Objectives ? Objectives->FindObjective(ObjectiveId) : nullptr;
	return Objective && !Objective->DisplayName.IsEmpty() ? Objective->DisplayName : AquariaUIFormat::NameFromId(ObjectiveId);
}

FText AquariaUnlockView::LockedLabel(const FText& Label)
{
	return FText::Format(LOCTEXT("LockedLabel", "{0} (locked)"), Label);
}

FAquariaUnlockView AquariaUnlockView::Make(const FAquariaUnlockRule& Rule, const FAquariaProgressionState* Progression, const UAquariaObjectiveCatalog* Objectives)
{
	using namespace AquariaUnlockViewImpl;
	using AquariaUIFormat::Compact;

	FAquariaUnlockView View;
	const bool bNeedsReputation = Rule.MinReputation > 0.0;
	if (bNeedsReputation && !Rule.RequiredObjectives.IsEmpty())
	{
		View.Requirement = FText::Format(LOCTEXT("RequirementBoth", "Reputation {0} and {1}"), Compact(Rule.MinReputation, 1), Goals(Rule.RequiredObjectives, Objectives));
	}
	else if (bNeedsReputation)
	{
		View.Requirement = FText::Format(LOCTEXT("RequirementReputation", "Reputation {0}"), Compact(Rule.MinReputation, 1));
	}
	else if (!Rule.RequiredObjectives.IsEmpty())
	{
		// "The goal A steady week": capitalised as the start of the text.
		View.Requirement = Rule.RequiredObjectives.Num() == 1
			? FText::Format(LOCTEXT("RequirementOneGoal", "The goal {0}"), Names(Rule.RequiredObjectives, Objectives))
			: FText::Format(LOCTEXT("RequirementGoals", "The goals {0}"), Names(Rule.RequiredObjectives, Objectives));
	}
	if (!Progression || AquariaUnlocks::IsUnlocked(Rule, *Progression))
	{
		return View;
	}

	View.bUnlocked = false;
	const bool bReputationMissing = !AquariaUnlocks::IsReputationMet(Rule, *Progression);
	const TArray<FName> Missing = AquariaUnlocks::GetMissingObjectives(Rule, *Progression);
	// The best reputation shown never rounds up to the one needed.
	const FText Best = Compact(FMath::FloorToDouble(Progression->PeakReputation), 0);
	if (bReputationMissing && !Missing.IsEmpty())
	{
		View.Reason = FText::Format(LOCTEXT("ReasonBoth", "Unlocks at reputation {0} (your best so far: {1}) and with {2}."), Compact(Rule.MinReputation, 1), Best, Goals(Missing, Objectives));
	}
	else if (bReputationMissing)
	{
		View.Reason = FText::Format(LOCTEXT("ReasonReputation", "Unlocks at reputation {0} (your best so far: {1})."), Compact(Rule.MinReputation, 1), Best);
	}
	else
	{
		View.Reason = FText::Format(LOCTEXT("ReasonGoals", "Unlocks with {0}."), Goals(Missing, Objectives));
	}
	return View;
}

TArray<FAquariaUnlockable> AquariaUnlockView::Gather(const FAquariaTankSetup& Setup)
{
	TArray<FAquariaUnlockable> Offers;
	TSet<FName> Seen;
	auto Add = [&Offers, &Seen](FName Id, const FText& Name, const FAquariaUnlockRule& Rule)
	{
		if (Id.IsNone() || Rule.IsFree() || Seen.Contains(Id))
		{
			return;
		}
		Seen.Add(Id);
		Offers.Add({ Id, Name.IsEmpty() ? AquariaUIFormat::NameFromId(Id) : Name, Rule });
	};
	if (const UAquariaSpeciesCatalog* Species = Setup.SpeciesCatalog)
	{
		for (const UAquariaSpeciesDefinition* Each : Species->GetSpecies())
		{
			Add(Each->SpeciesId, Each->CommonName, Each->Unlock);
		}
	}
	if (const UAquariaEquipmentCatalog* Equipment = Setup.EquipmentCatalog)
	{
		for (const UAquariaFilterModelDefinition* Each : Equipment->GetFilters())
		{
			Add(Each->GetModelId(), Each->DisplayName, Each->Unlock);
		}
		auto AddAll = [&Add](const auto& Models)
		{
			for (const UAquariaEquipmentDefinition* Each : Models)
			{
				Add(Each->GetEquipmentId(), Each->DisplayName, Each->Unlock);
			}
		};
		AddAll(Equipment->GetHeaters());
		AddAll(Equipment->GetLights());
		AddAll(Equipment->GetAirPumps());
		AddAll(Equipment->GetFeeders());
	}
	if (const UAquariaFilterMediaCatalog* Media = Setup.MediaCatalog)
	{
		for (const UAquariaFilterMediaDefinition* Each : Media->Media)
		{
			if (Each)
			{
				Add(Each->GetMediaId(), Each->DisplayName, Each->Unlock);
			}
		}
	}
	if (const UAquariaScapeCatalog* Scape = Setup.ScapeCatalog)
	{
		for (const UAquariaScapeItemDefinition* Each : Scape->Items)
		{
			if (Each)
			{
				Add(Each->ItemId, Each->DisplayName, Each->Unlock);
			}
		}
	}
	if (const UAquariaTankFormatCatalog* Formats = Setup.TankFormatCatalog)
	{
		for (const UAquariaTankFormatDefinition* Each : Formats->GetFormats())
		{
			Add(Each->FormatId, Each->DisplayName, Each->Unlock);
		}
	}
	return Offers;
}

TSet<FName> AquariaUnlockView::GetUnlockedIds(TConstArrayView<FAquariaUnlockable> Offers, const FAquariaProgressionState& Progression)
{
	TSet<FName> Unlocked;
	for (const FAquariaUnlockable& Offer : Offers)
	{
		if (AquariaUnlocks::IsUnlocked(Offer.Rule, Progression))
		{
			Unlocked.Add(Offer.Id);
		}
	}
	return Unlocked;
}

TArray<FText> AquariaUnlockView::GetNewlyUnlocked(TConstArrayView<FAquariaUnlockable> Offers, const TSet<FName>& Before, const TSet<FName>& Now)
{
	TArray<FText> Names;
	for (const FAquariaUnlockable& Offer : Offers)
	{
		if (Now.Contains(Offer.Id) && !Before.Contains(Offer.Id))
		{
			Names.Add(Offer.Name);
		}
	}
	return Names;
}

FText AquariaUnlockView::Announcement(TConstArrayView<FText> Names)
{
	// At most three by name, so the line stays short; the panels list every one.
	constexpr int32 MaxNamed = 3;
	if (Names.IsEmpty())
	{
		return FText::GetEmpty();
	}
	if (Names.Num() == 1)
	{
		return FText::Format(LOCTEXT("UnlockedOne", "Unlocked: {0}."), Names[0]);
	}
	if (Names.Num() <= MaxNamed)
	{
		return FText::Format(LOCTEXT("UnlockedSome", "Unlocked: {0} and {1}."),
			FText::Join(FText::FromString(TEXT(", ")), TArray<FText>(Names.GetData(), Names.Num() - 1)), Names.Last());
	}
	return FText::Format(LOCTEXT("UnlockedMany", "Unlocked: {0} and {1} more."),
		FText::Join(FText::FromString(TEXT(", ")), TArray<FText>(Names.GetData(), MaxNamed)), FText::AsNumber(Names.Num() - MaxNamed));
}

#undef LOCTEXT_NAMESPACE
