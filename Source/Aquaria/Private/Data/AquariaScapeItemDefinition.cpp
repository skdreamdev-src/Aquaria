#include "Data/AquariaScapeItemDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaScapeItemDefinition"

namespace AquariaScapeItemDefinitionImpl
{
	/** Sizes of one item at scale 1, cm: a pebble to a large root. */
	constexpr double MinBaseSizeCm = 0.5;
	constexpr double MaxBaseSizeCm = 100.0;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

bool UAquariaScapeItemDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaScapeItemDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	const FString Id = ItemId.ToString();
	if (ItemId.IsNone() || !Id.StartsWith(TEXT("scape.")) || Id.Contains(TEXT(" ")))
	{
		OutErrors.Add(FString::Printf(TEXT("ItemId must start with \"scape.\" and contain no spaces (is \"%s\")."), *Id));
	}
	if (DisplayName.IsEmpty())
	{
		OutErrors.Add(TEXT("DisplayName must be set."));
	}
	if (Description.IsEmpty())
	{
		OutErrors.Add(TEXT("Description must be written."));
	}
	if (!IsWithin(BaseSizeCm.X, MinBaseSizeCm, MaxBaseSizeCm) || !IsWithin(BaseSizeCm.Y, MinBaseSizeCm, MaxBaseSizeCm) || !IsWithin(BaseSizeCm.Z, MinBaseSizeCm, MaxBaseSizeCm))
	{
		OutErrors.Add(FString::Printf(TEXT("BaseSizeCm must be within %g..%g cm on every axis (is %s)."), MinBaseSizeCm, MaxBaseSizeCm, *BaseSizeCm.ToString()));
	}
	if (!IsWithin(MinScale, 0.1, 10.0) || !IsWithin(MaxScale, 0.1, 10.0) || MinScale > MaxScale)
	{
		OutErrors.Add(FString::Printf(TEXT("MinScale and MaxScale must be within 0.1..10, MinScale not above MaxScale (are %g and %g)."), MinScale, MaxScale));
	}
	if (!IsWithin(SinkFraction, 0.0, 0.5))
	{
		OutErrors.Add(FString::Printf(TEXT("SinkFraction must be within 0..0.5 (is %g)."), SinkFraction));
	}
	if (IsPlant() != (PlantZone != EAquariaPlantZone::None))
	{
		OutErrors.Add(IsPlant() ? TEXT("A plant needs a PlantZone (foreground, midground or background).") : TEXT("Only plants have a PlantZone."));
	}
	if (IsPlant())
	{
		PlantSpec.Validate(TEXT("PlantSpec"), OutErrors);
	}
	return OutErrors.Num() == ErrorsBefore;
}

const UAquariaScapeItemDefinition* UAquariaScapeCatalog::FindItem(FName ItemId) const
{
	for (const UAquariaScapeItemDefinition* Item : Items)
	{
		if (Item && Item->ItemId == ItemId)
		{
			return Item;
		}
	}
	return nullptr;
}

TMap<FName, FAquariaPlantSpec> UAquariaScapeCatalog::GetPlantSpecs() const
{
	TMap<FName, FAquariaPlantSpec> Specs;
	for (const UAquariaScapeItemDefinition* Item : Items)
	{
		if (const FAquariaPlantSpec* Spec = Item ? Item->FindPlantSpec() : nullptr)
		{
			Specs.Add(Item->ItemId, *Spec);
		}
	}
	return Specs;
}

TSet<FName> UAquariaScapeCatalog::GetNonPlantIds() const
{
	TSet<FName> Ids;
	for (const UAquariaScapeItemDefinition* Item : Items)
	{
		if (Item && !Item->IsPlant())
		{
			Ids.Add(Item->ItemId);
		}
	}
	return Ids;
}

bool UAquariaScapeCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	TSet<FName> Ids;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const UAquariaScapeItemDefinition* Item = Items[Index];
		if (!Item)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog item %d is missing."), Index));
			continue;
		}
		TArray<FString> ItemErrors;
		if (!Item->Validate(ItemErrors))
		{
			for (const FString& Error : ItemErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog item %d (%s): %s"), Index, *Item->ItemId.ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Item->ItemId, &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog item %d repeats the id %s."), Index, *Item->ItemId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
namespace AquariaScapeItemDefinitionImpl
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

EDataValidationResult UAquariaScapeItemDefinition::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	const EDataValidationResult Result = AquariaScapeItemDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Aquascape item values and shape are development placeholders; replace them with researched values and the Blender mesh before release."));
	}
	return Result;
}

EDataValidationResult UAquariaScapeCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	return AquariaScapeItemDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
}
#endif

#undef LOCTEXT_NAMESPACE
