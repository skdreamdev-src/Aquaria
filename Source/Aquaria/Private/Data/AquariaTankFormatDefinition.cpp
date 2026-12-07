#include "Data/AquariaTankFormatDefinition.h"

#include "AquariaEconomy.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Tank/AquariaFilterComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaTankFormatDefinition"

namespace AquariaTankFormatDefinitionImpl
{
	const TCHAR* IdPrefix = TEXT("tank.");
}

bool UAquariaTankFormatDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaTankFormatDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	const FString Id = FormatId.ToString();
	const FString Prefix = IdPrefix;
	if (FormatId.IsNone() || !Id.StartsWith(Prefix) || Id.Len() <= Prefix.Len() || Id.Contains(TEXT(" ")))
	{
		OutErrors.Add(FString::Printf(TEXT("The id must start with \"%s\" and contain no spaces (is \"%s\")."), *Prefix, *Id));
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
	TArray<FString> GeometryErrors;
	const bool bGeometryValid = Geometry.Validate(GeometryErrors);
	for (const FString& Error : GeometryErrors)
	{
		OutErrors.Add(FString::Printf(TEXT("Geometry: %s"), *Error));
	}
	if (!StarterFilter)
	{
		OutErrors.Add(TEXT("StarterFilter must be set: every tank comes with a filter."));
	}
	else
	{
		TArray<FString> FilterErrors;
		if (!StarterFilter->Validate(FilterErrors))
		{
			for (const FString& Error : FilterErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("StarterFilter (%s): %s"), *StarterFilter->GetModelId().ToString(), *Error));
			}
		}
		else if (bGeometryValid)
		{
			// A new tank must not arrive under-filtered: its filter must be rated for its water.
			const double VolumeL = Geometry.GetWaterVolumeL();
			if (VolumeL > StarterFilter->Spec.RatedTankVolumeL)
			{
				OutErrors.Add(FString::Printf(TEXT("StarterFilter (%s) is rated for %g L; the format holds %.0f L."),
					*StarterFilter->GetModelId().ToString(), StarterFilter->Spec.RatedTankVolumeL, VolumeL));
			}
			TArray<FString> FitErrors;
			if (!UAquariaFilterComponent::CheckFits(Geometry, *StarterFilter, FitErrors))
			{
				for (const FString& Error : FitErrors)
				{
					OutErrors.Add(FString::Printf(TEXT("StarterFilter (%s) does not fit: %s"), *StarterFilter->GetModelId().ToString(), *Error));
				}
			}
		}
	}
	if (!AquariaEconomy::IsValidPrice(PriceCoins))
	{
		OutErrors.Add(FString::Printf(TEXT("PriceCoins must be within 0..%g (is %d)."), AquariaEconomy::MaxPriceCoins, PriceCoins));
	}
	AquariaUnlocks::ValidateRule(Unlock, TEXT("Unlock"), OutErrors);
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
EDataValidationResult UAquariaTankFormatDefinition::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Tank format prices and unlocks are development placeholders; balance them before release."));
	}
	return Errors.IsEmpty() ? CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid) : EDataValidationResult::Invalid;
}
#endif

const UAquariaTankFormatDefinition* UAquariaTankFormatCatalog::FindFormat(FName FormatId) const
{
	for (const UAquariaTankFormatDefinition* Definition : Formats)
	{
		if (Definition && Definition->FormatId == FormatId)
		{
			return Definition;
		}
	}
	return nullptr;
}

TArray<const UAquariaTankFormatDefinition*> UAquariaTankFormatCatalog::GetFormats() const
{
	TArray<const UAquariaTankFormatDefinition*> Result;
	for (const UAquariaTankFormatDefinition* Definition : Formats)
	{
		if (Definition)
		{
			Result.Add(Definition);
		}
	}
	return Result;
}

double UAquariaTankFormatCatalog::GetWidestOuterWidthCm() const
{
	double Widest = 0.0;
	for (const UAquariaTankFormatDefinition* Definition : Formats)
	{
		if (Definition)
		{
			const FBox Outer = Definition->Geometry.GetOuterBox();
			Widest = FMath::Max(Widest, Outer.Max.Y - Outer.Min.Y);
		}
	}
	return Widest;
}

bool UAquariaTankFormatCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (Formats.IsEmpty())
	{
		OutErrors.Add(TEXT("The catalog must offer at least one tank format."));
	}
	TSet<FName> Ids;
	for (int32 Index = 0; Index < Formats.Num(); ++Index)
	{
		const UAquariaTankFormatDefinition* Definition = Formats[Index];
		if (!Definition)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog format %d is missing."), Index));
			continue;
		}
		TArray<FString> Errors;
		if (!Definition->Validate(Errors))
		{
			for (const FString& Error : Errors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog format %d (%s): %s"), Index, *Definition->FormatId.ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Definition->FormatId, &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog format %d: %s is listed twice."), Index, *Definition->FormatId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
EDataValidationResult UAquariaTankFormatCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	return Errors.IsEmpty() ? CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid) : EDataValidationResult::Invalid;
}
#endif

#undef LOCTEXT_NAMESPACE
