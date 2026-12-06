#include "Data/AquariaObjectiveDefinition.h"

#include "AquariaObjectives.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaObjectiveDefinition"

bool UAquariaObjectiveDefinition::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (DisplayName.IsEmpty())
	{
		OutErrors.Add(TEXT("DisplayName must be set."));
	}
	if (Description.IsEmpty())
	{
		OutErrors.Add(TEXT("Description must be written."));
	}
	if (Hint.IsEmpty())
	{
		OutErrors.Add(TEXT("Hint must be written."));
	}
	AquariaObjectives::ValidateSpec(Spec, OutErrors);
	return OutErrors.Num() == ErrorsBefore;
}

const UAquariaObjectiveDefinition* UAquariaObjectiveCatalog::FindObjective(FName ObjectiveId) const
{
	for (const UAquariaObjectiveDefinition* Objective : Objectives)
	{
		if (Objective && Objective->GetObjectiveId() == ObjectiveId)
		{
			return Objective;
		}
	}
	return nullptr;
}

TArray<const UAquariaObjectiveDefinition*> UAquariaObjectiveCatalog::GetObjectives() const
{
	TArray<const UAquariaObjectiveDefinition*> Result;
	for (const UAquariaObjectiveDefinition* Objective : Objectives)
	{
		if (Objective)
		{
			Result.Add(Objective);
		}
	}
	return Result;
}

TArray<FAquariaObjectiveSpec> UAquariaObjectiveCatalog::GetSpecs() const
{
	TArray<FAquariaObjectiveSpec> Specs;
	for (const UAquariaObjectiveDefinition* Objective : Objectives)
	{
		if (Objective)
		{
			Specs.Add(Objective->Spec);
		}
	}
	return Specs;
}

bool UAquariaObjectiveCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const UAquariaObjectiveDefinition* Objective = Objectives[Index];
		if (!Objective)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog objective %d is missing."), Index));
			continue;
		}
		TArray<FString> Errors;
		if (!Objective->Validate(Errors))
		{
			for (const FString& Error : Errors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog objective %d (%s): %s"), Index, *Objective->GetName(), *Error));
			}
		}
	}
	// Together: ids unique, requirements among them and no cycles.
	AquariaObjectives::ValidateSet(GetSpecs(), OutErrors);
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
namespace AquariaObjectiveDefinitionImpl
{
	EDataValidationResult ReportErrors(const TArray<FString>& Errors, FDataValidationContext& Context, EDataValidationResult Result)
	{
		for (const FString& Error : Errors)
		{
			Context.AddError(FText::FromString(Error));
		}
		return Errors.IsEmpty() ? Result : EDataValidationResult::Invalid;
	}
}

EDataValidationResult UAquariaObjectiveDefinition::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	const EDataValidationResult Result = AquariaObjectiveDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Objective targets and rewards are development placeholders; balance them before release."));
	}
	return Result;
}

EDataValidationResult UAquariaObjectiveCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	return AquariaObjectiveDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
}
#endif

#undef LOCTEXT_NAMESPACE
