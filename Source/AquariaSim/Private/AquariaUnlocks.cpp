#include "AquariaUnlocks.h"

#include "AquariaEconomy.h"

bool AquariaUnlocks::IsReputationMet(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression)
{
	// A rule that asks for no reputation is met whatever the peak holds.
	return Rule.MinReputation <= 0.0 || Progression.PeakReputation >= Rule.MinReputation;
}

TArray<FName> AquariaUnlocks::GetMissingObjectives(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression)
{
	TArray<FName> Missing;
	for (const FName& ObjectiveId : Rule.RequiredObjectives)
	{
		if (!Progression.IsCompleted(ObjectiveId))
		{
			Missing.AddUnique(ObjectiveId);
		}
	}
	return Missing;
}

bool AquariaUnlocks::IsUnlocked(const FAquariaUnlockRule& Rule, const FAquariaProgressionState& Progression)
{
	if (!IsReputationMet(Rule, Progression))
	{
		return false;
	}
	for (const FName& ObjectiveId : Rule.RequiredObjectives)
	{
		if (!Progression.IsCompleted(ObjectiveId))
		{
			return false;
		}
	}
	return true;
}

bool AquariaUnlocks::NoteReputation(FAquariaProgressionState& Progression, double Reputation)
{
	if (!FMath::IsFinite(Reputation) || !(Reputation > Progression.PeakReputation))
	{
		return false;
	}
	Progression.PeakReputation = FMath::Min(Reputation, AquariaEconomy::MaxReputation);
	return true;
}

bool AquariaUnlocks::ValidateRule(const FAquariaUnlockRule& Rule, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (!FMath::IsFinite(Rule.MinReputation) || Rule.MinReputation < 0.0 || Rule.MinReputation > AquariaEconomy::MaxReputation)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: MinReputation must be within 0..%g (is %g)."), *Where, AquariaEconomy::MaxReputation, Rule.MinReputation));
	}
	if (Rule.RequiredObjectives.Num() > MaxRequiredObjectives)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: requires at most %d objectives (has %d)."), *Where, MaxRequiredObjectives, Rule.RequiredObjectives.Num()));
	}
	TSet<FName> Seen;
	for (const FName& ObjectiveId : Rule.RequiredObjectives)
	{
		const FString Name = ObjectiveId.ToString();
		if (ObjectiveId.IsNone() || !Name.StartsWith(TEXT("objective.")) || Name.Len() <= 10)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: the required objective \"%s\" must start with \"objective.\" and name it."), *Where, *Name));
		}
		else if (Seen.Contains(ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: requires %s twice."), *Where, *Name));
		}
		Seen.Add(ObjectiveId);
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaUnlocks::ValidateRule(const FAquariaUnlockRule& Rule, const TSet<FName>& KnownObjectives, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	ValidateRule(Rule, Where, OutErrors);
	for (const FName& ObjectiveId : Rule.RequiredObjectives)
	{
		if (!ObjectiveId.IsNone() && !KnownObjectives.Contains(ObjectiveId))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: requires %s, which is not in the objective catalog."), *Where, *ObjectiveId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}
