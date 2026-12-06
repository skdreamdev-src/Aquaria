#include "Data/AquariaFilterMediaDefinition.h"

#include "AquariaEconomy.h"
#include "AquariaTankSimulator.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaFilterMediaDefinition"

namespace AquariaFilterMediaDefinitionImpl
{
	/** Largest capacity a medium may have, in its own unit (sanity bound, far above any real medium). */
	constexpr double MaxCapacity = 1.0e7;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

bool UAquariaFilterMediaDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaFilterMediaDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	const FString Id = Spec.MediaId.ToString();
	if (Spec.MediaId.IsNone() || !Id.StartsWith(TEXT("media.")) || Id.Contains(TEXT(" ")))
	{
		OutErrors.Add(FString::Printf(TEXT("Spec.MediaId must start with \"media.\" and contain no spaces (is \"%s\")."), *Id));
	}
	if (DisplayName.IsEmpty())
	{
		OutErrors.Add(TEXT("DisplayName must be set."));
	}
	if (Description.IsEmpty())
	{
		OutErrors.Add(TEXT("Description must be written."));
	}
	if (CareNotes.IsEmpty())
	{
		OutErrors.Add(TEXT("CareNotes must be written."));
	}
	FAquariaTankSimulator::IsUsableMedium(Spec, TEXT("Spec"), OutErrors);
	AquariaUnlocks::ValidateRule(Unlock, TEXT("Unlock"), OutErrors);
	if (!IsWithin(Spec.DebrisCapacityMg, 0.0, MaxCapacity) || !IsWithin(Spec.BioCapacityMgNPerDay, 0.0, MaxCapacity) || !IsWithin(Spec.ChemicalCapacity, 0.0, MaxCapacity))
	{
		OutErrors.Add(FString::Printf(TEXT("Capacities must be within 0..%g."), MaxCapacity));
	}

	// Each process needs the values that make it do anything.
	switch (Spec.Process)
	{
	case EAquariaFilterProcess::Mechanical:
		if (Spec.DebrisCapacityMg <= 0.0 || Spec.CaptureEfficiency <= 0.0)
		{
			OutErrors.Add(TEXT("A mechanical medium needs DebrisCapacityMg > 0 and CaptureEfficiency > 0."));
		}
		break;
	case EAquariaFilterProcess::Biological:
		if (Spec.BioCapacityMgNPerDay <= 0.0)
		{
			OutErrors.Add(TEXT("A biological medium needs BioCapacityMgNPerDay > 0."));
		}
		break;
	case EAquariaFilterProcess::Chemical:
		if (Spec.ChemicalTarget == EAquariaChemicalTarget::None || Spec.ChemicalCapacity <= 0.0 || Spec.ChemicalEfficiency <= 0.0)
		{
			OutErrors.Add(TEXT("A chemical medium needs a ChemicalTarget, ChemicalCapacity > 0 and ChemicalEfficiency > 0."));
		}
		break;
	default:
		break;
	}
	if (!AquariaEconomy::IsValidPrice(PriceCoins))
	{
		OutErrors.Add(FString::Printf(TEXT("PriceCoins must be within 0..%g (is %d)."), AquariaEconomy::MaxPriceCoins, PriceCoins));
	}
	return OutErrors.Num() == ErrorsBefore;
}

const UAquariaFilterMediaDefinition* UAquariaFilterMediaCatalog::FindMedium(FName MediaId) const
{
	for (const UAquariaFilterMediaDefinition* Medium : Media)
	{
		if (Medium && Medium->GetMediaId() == MediaId)
		{
			return Medium;
		}
	}
	return nullptr;
}

TArray<const UAquariaFilterMediaDefinition*> UAquariaFilterMediaCatalog::GetMediaFor(EAquariaFilterProcess Process) const
{
	TArray<const UAquariaFilterMediaDefinition*> Found;
	for (const UAquariaFilterMediaDefinition* Medium : Media)
	{
		if (Medium && Medium->Spec.Process == Process)
		{
			Found.Add(Medium);
		}
	}
	return Found;
}

bool UAquariaFilterMediaCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	TSet<FName> Ids;
	for (int32 Index = 0; Index < Media.Num(); ++Index)
	{
		const UAquariaFilterMediaDefinition* Medium = Media[Index];
		if (!Medium)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog medium %d is missing."), Index));
			continue;
		}
		TArray<FString> MediumErrors;
		if (!Medium->Validate(MediumErrors))
		{
			for (const FString& Error : MediumErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog medium %d (%s): %s"), Index, *Medium->GetMediaId().ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Medium->GetMediaId(), &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog medium %d repeats the id %s."), Index, *Medium->GetMediaId().ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
namespace AquariaFilterMediaDefinitionImpl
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

EDataValidationResult UAquariaFilterMediaDefinition::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	const EDataValidationResult Result = AquariaFilterMediaDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Filter medium values are development placeholders; research them before release."));
	}
	return Result;
}

EDataValidationResult UAquariaFilterMediaCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	return AquariaFilterMediaDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
}
#endif

#undef LOCTEXT_NAMESPACE
