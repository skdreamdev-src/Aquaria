#include "Data/AquariaEquipmentDefinition.h"

#include "AquariaTankSimulator.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaEquipmentDefinition"

namespace AquariaEquipmentDefinitionImpl
{
	/** Largest tank volume a definition may name, L (a sanity bound). */
	constexpr double MaxTankVolumeL = 100000.0;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

bool UAquariaEquipmentDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaEquipmentDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	const FString Id = GetEquipmentId().ToString();
	const FString Prefix = GetIdPrefix();
	if (GetEquipmentId().IsNone() || !Id.StartsWith(Prefix) || Id.Len() <= Prefix.Len() || Id.Contains(TEXT(" ")))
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
	if (!IsWithin(MinTankVolumeL, 0.0, MaxTankVolumeL) || !IsWithin(MaxTankVolumeL, 0.0, MaxTankVolumeL) || MinTankVolumeL > MaxTankVolumeL || MaxTankVolumeL <= 0.0)
	{
		OutErrors.Add(FString::Printf(TEXT("The tank volumes it suits must satisfy 0 <= MinTankVolumeL <= MaxTankVolumeL, MaxTankVolumeL > 0 (are %g and %g)."), MinTankVolumeL, MaxTankVolumeL));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool UAquariaHeaterDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaEquipmentDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	Super::Validate(OutErrors);
	FAquariaTankSimulator::IsUsableHeater(Spec, TEXT("Spec"), OutErrors);
	if (Spec.PowerW <= 0.0)
	{
		OutErrors.Add(TEXT("A heater needs Spec.PowerW > 0."));
	}
	if (FMath::IsFinite(Spec.MinSetpointC) && FMath::IsFinite(Spec.MaxSetpointC) && !IsWithin(DefaultSetpointC, Spec.MinSetpointC, Spec.MaxSetpointC))
	{
		OutErrors.Add(FString::Printf(TEXT("DefaultSetpointC must be on the dial, %g..%g degC (is %g)."), Spec.MinSetpointC, Spec.MaxSetpointC, DefaultSetpointC));
	}
	if (!IsWithin(LengthCm, 1.0, 100.0))
	{
		OutErrors.Add(FString::Printf(TEXT("LengthCm must be within 1..100 (is %g)."), LengthCm));
	}
	if (!IsWithin(DiameterCm, 0.5, 10.0))
	{
		OutErrors.Add(FString::Printf(TEXT("DiameterCm must be within 0.5..10 (is %g)."), DiameterCm));
	}
	return OutErrors.Num() == ErrorsBefore;
}

const UAquariaHeaterDefinition* UAquariaEquipmentCatalog::FindHeater(FName ModelId) const
{
	for (const UAquariaEquipmentDefinition* Definition : Equipment)
	{
		const UAquariaHeaterDefinition* Heater = Cast<UAquariaHeaterDefinition>(Definition);
		if (Heater && Heater->GetEquipmentId() == ModelId)
		{
			return Heater;
		}
	}
	return nullptr;
}

TArray<const UAquariaHeaterDefinition*> UAquariaEquipmentCatalog::GetHeaters() const
{
	TArray<const UAquariaHeaterDefinition*> Heaters;
	for (const UAquariaEquipmentDefinition* Definition : Equipment)
	{
		if (const UAquariaHeaterDefinition* Heater = Cast<UAquariaHeaterDefinition>(Definition))
		{
			Heaters.Add(Heater);
		}
	}
	return Heaters;
}

bool UAquariaEquipmentCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	TSet<FName> Ids;
	for (int32 Index = 0; Index < Equipment.Num(); ++Index)
	{
		const UAquariaEquipmentDefinition* Definition = Equipment[Index];
		if (!Definition)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog entry %d is missing."), Index));
			continue;
		}
		TArray<FString> DefinitionErrors;
		if (!Definition->Validate(DefinitionErrors))
		{
			for (const FString& Error : DefinitionErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog entry %d (%s): %s"), Index, *Definition->GetEquipmentId().ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Definition->GetEquipmentId(), &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog entry %d repeats the id %s."), Index, *Definition->GetEquipmentId().ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
namespace AquariaEquipmentDefinitionImpl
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

EDataValidationResult UAquariaEquipmentDefinition::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	const EDataValidationResult Result = AquariaEquipmentDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Equipment values are development placeholders; research them before release."));
	}
	return Result;
}

EDataValidationResult UAquariaEquipmentCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	return AquariaEquipmentDefinitionImpl::ReportErrors(Errors, Context, CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid));
}
#endif

#undef LOCTEXT_NAMESPACE
