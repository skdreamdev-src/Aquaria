#include "Data/AquariaEquipmentDefinition.h"

#include "AquariaEconomy.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaFilterModelDefinition.h"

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

	template <typename DefinitionType>
	const DefinitionType* FindOfKind(const TArray<TObjectPtr<UAquariaEquipmentDefinition>>& Equipment, FName ModelId)
	{
		for (const UAquariaEquipmentDefinition* Definition : Equipment)
		{
			const DefinitionType* OfKind = Cast<DefinitionType>(Definition);
			if (OfKind && OfKind->GetEquipmentId() == ModelId)
			{
				return OfKind;
			}
		}
		return nullptr;
	}

	template <typename DefinitionType>
	TArray<const DefinitionType*> GetOfKind(const TArray<TObjectPtr<UAquariaEquipmentDefinition>>& Equipment)
	{
		TArray<const DefinitionType*> OfKind;
		for (const UAquariaEquipmentDefinition* Definition : Equipment)
		{
			if (const DefinitionType* One = Cast<DefinitionType>(Definition))
			{
				OfKind.Add(One);
			}
		}
		return OfKind;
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
	AquariaUnlocks::ValidateRule(Unlock, TEXT("Unlock"), OutErrors);
	if (!IsWithin(MinTankVolumeL, 0.0, MaxTankVolumeL) || !IsWithin(MaxTankVolumeL, 0.0, MaxTankVolumeL) || MinTankVolumeL > MaxTankVolumeL || MaxTankVolumeL <= 0.0)
	{
		OutErrors.Add(FString::Printf(TEXT("The tank volumes it suits must satisfy 0 <= MinTankVolumeL <= MaxTankVolumeL, MaxTankVolumeL > 0 (are %g and %g)."), MinTankVolumeL, MaxTankVolumeL));
	}
	if (!AquariaEconomy::IsValidPrice(PriceCoins) || !AquariaEconomy::IsValidPrice(ServiceCoins))
	{
		OutErrors.Add(FString::Printf(TEXT("PriceCoins and ServiceCoins must be within 0..%g (are %d and %d)."), AquariaEconomy::MaxPriceCoins, PriceCoins, ServiceCoins));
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
	if (!(Spec.LifeHours > 0.0))
	{
		OutErrors.Add(TEXT("A heater needs Spec.LifeHours > 0: the hours switched on before it fails and must be replaced (M16)."));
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

bool UAquariaLightDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaEquipmentDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	Super::Validate(OutErrors);
	FAquariaTankSimulator::IsUsableLight(Spec, TEXT("Spec"), OutErrors);
	if (Spec.Intensity <= 0.0)
	{
		OutErrors.Add(TEXT("A light needs Spec.Intensity > 0."));
	}
	if (!IsWithin(DefaultOnHour, 0.0, 24.0) || !IsWithin(DefaultOffHour, 0.0, 24.0))
	{
		OutErrors.Add(FString::Printf(TEXT("DefaultOnHour and DefaultOffHour must be within 0..24 (are %g and %g)."), DefaultOnHour, DefaultOffHour));
	}
	if (!IsWithin(LengthCm, 10.0, 300.0))
	{
		OutErrors.Add(FString::Printf(TEXT("LengthCm must be within 10..300 (is %g)."), LengthCm));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool UAquariaAirPumpDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaEquipmentDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	Super::Validate(OutErrors);
	FAquariaTankSimulator::IsUsableAirPump(Spec, TEXT("Spec"), OutErrors);
	if (Spec.AirflowLph <= 0.0)
	{
		OutErrors.Add(TEXT("An air pump needs Spec.AirflowLph > 0."));
	}
	if (!(Spec.LifeHours > 0.0))
	{
		OutErrors.Add(TEXT("An air pump needs Spec.LifeHours > 0: the hours running before its diaphragm wears out (M16)."));
	}
	if (DefaultMode != EAquariaAirPumpMode::Off && DefaultMode != EAquariaAirPumpMode::Always && DefaultMode != EAquariaAirPumpMode::LightsOff)
	{
		OutErrors.Add(TEXT("DefaultMode must be Off, Always or LightsOff."));
	}
	if (!IsWithin(StoneLengthCm, 1.0, 30.0))
	{
		OutErrors.Add(FString::Printf(TEXT("StoneLengthCm must be within 1..30 (is %g)."), StoneLengthCm));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool UAquariaFeederDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaEquipmentDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	Super::Validate(OutErrors);
	if (FAquariaTankSimulator::IsUsableFeeder(Spec, TEXT("Spec"), OutErrors))
	{
		FAquariaTankSimulator::IsValidFeedingSchedule(DefaultFeedingHours, Spec.MaxFeedingsPerDay, TEXT("DefaultFeedingHours"), OutErrors);
		if (Spec.LifeFeedings <= 0)
		{
			OutErrors.Add(TEXT("A feeder needs Spec.LifeFeedings > 0: the feedings its drum gives before it jams (M16)."));
		}
		if (!IsWithin(DefaultPortionMg, Spec.MinPortionMg, Spec.MaxPortionMg))
		{
			OutErrors.Add(FString::Printf(TEXT("DefaultPortionMg must be within Spec's %g..%g (is %g)."), Spec.MinPortionMg, Spec.MaxPortionMg, DefaultPortionMg));
		}
	}
	if (!IsWithin(DrumDiameterCm, 2.0, 20.0))
	{
		OutErrors.Add(FString::Printf(TEXT("DrumDiameterCm must be within 2..20 (is %g)."), DrumDiameterCm));
	}
	if (!IsWithin(DrumLengthCm, 3.0, 40.0))
	{
		OutErrors.Add(FString::Printf(TEXT("DrumLengthCm must be within 3..40 (is %g)."), DrumLengthCm));
	}
	return OutErrors.Num() == ErrorsBefore;
}

const UAquariaHeaterDefinition* UAquariaEquipmentCatalog::FindHeater(FName ModelId) const
{
	return AquariaEquipmentDefinitionImpl::FindOfKind<UAquariaHeaterDefinition>(Equipment, ModelId);
}

TArray<const UAquariaHeaterDefinition*> UAquariaEquipmentCatalog::GetHeaters() const
{
	return AquariaEquipmentDefinitionImpl::GetOfKind<UAquariaHeaterDefinition>(Equipment);
}

const UAquariaLightDefinition* UAquariaEquipmentCatalog::FindLight(FName ModelId) const
{
	return AquariaEquipmentDefinitionImpl::FindOfKind<UAquariaLightDefinition>(Equipment, ModelId);
}

TArray<const UAquariaLightDefinition*> UAquariaEquipmentCatalog::GetLights() const
{
	return AquariaEquipmentDefinitionImpl::GetOfKind<UAquariaLightDefinition>(Equipment);
}

const UAquariaAirPumpDefinition* UAquariaEquipmentCatalog::FindAirPump(FName ModelId) const
{
	return AquariaEquipmentDefinitionImpl::FindOfKind<UAquariaAirPumpDefinition>(Equipment, ModelId);
}

TArray<const UAquariaAirPumpDefinition*> UAquariaEquipmentCatalog::GetAirPumps() const
{
	return AquariaEquipmentDefinitionImpl::GetOfKind<UAquariaAirPumpDefinition>(Equipment);
}

const UAquariaFeederDefinition* UAquariaEquipmentCatalog::FindFeeder(FName ModelId) const
{
	return AquariaEquipmentDefinitionImpl::FindOfKind<UAquariaFeederDefinition>(Equipment, ModelId);
}

TArray<const UAquariaFeederDefinition*> UAquariaEquipmentCatalog::GetFeeders() const
{
	return AquariaEquipmentDefinitionImpl::GetOfKind<UAquariaFeederDefinition>(Equipment);
}

const UAquariaFilterModelDefinition* UAquariaEquipmentCatalog::FindFilter(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	for (const UAquariaFilterModelDefinition* Model : Filters)
	{
		if (Model && Model->GetModelId() == ModelId)
		{
			return Model;
		}
	}
	return nullptr;
}

TArray<const UAquariaFilterModelDefinition*> UAquariaEquipmentCatalog::GetFilters() const
{
	TArray<const UAquariaFilterModelDefinition*> Models;
	for (const UAquariaFilterModelDefinition* Model : Filters)
	{
		if (Model)
		{
			Models.Add(Model);
		}
	}
	return Models;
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
	for (int32 Index = 0; Index < Filters.Num(); ++Index)
	{
		const UAquariaFilterModelDefinition* Model = Filters[Index];
		if (!Model)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog filter %d is missing."), Index));
			continue;
		}
		TArray<FString> ModelErrors;
		if (!Model->Validate(ModelErrors))
		{
			for (const FString& Error : ModelErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog filter %d (%s): %s"), Index, *Model->GetModelId().ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Model->GetModelId(), &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog filter %d repeats the id %s."), Index, *Model->GetModelId().ToString()));
		}
	}
	if (!AquariaEquipmentDefinitionImpl::IsWithin(FoodCoinsPerGram, 0.0, MaxFoodCoinsPerGram))
	{
		OutErrors.Add(FString::Printf(TEXT("FoodCoinsPerGram must be within 0..%g (is %g)."), MaxFoodCoinsPerGram, FoodCoinsPerGram));
	}
	if (!AquariaEconomy::IsValidPrice(BufferDoseCoins))
	{
		OutErrors.Add(FString::Printf(TEXT("BufferDoseCoins must be within 0..%g (is %d)."), AquariaEconomy::MaxPriceCoins, BufferDoseCoins));
	}
	return OutErrors.Num() == ErrorsBefore;
}

double UAquariaEquipmentCatalog::GetRefillCoins(double AddedMg) const
{
	if (!(AddedMg > 0.0) || !FMath::IsFinite(AddedMg) || !(FoodCoinsPerGram > 0.0) || !FMath::IsFinite(FoodCoinsPerGram))
	{
		return 0.0;
	}
	// A hair of tolerance, so food worth exactly 4 coins is not rounded up to 5.
	return FMath::Clamp(FMath::CeilToDouble(AddedMg / 1000.0 * FoodCoinsPerGram - 1e-9), 0.0, AquariaEconomy::MaxPriceCoins);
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
