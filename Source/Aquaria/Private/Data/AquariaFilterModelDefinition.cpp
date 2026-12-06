#include "Data/AquariaFilterModelDefinition.h"

#include "AquariaEconomy.h"
#include "AquariaTankSimulator.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaFilterModelDefinition"

namespace AquariaFilterModelDefinitionImpl
{
	/** Largest footprint side a filter may have: filtration stays visually secondary. */
	constexpr double MaxFootprintCm = 60.0;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

bool UAquariaFilterModelDefinition::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaFilterModelDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	if (Spec.ModelId.IsNone() || Spec.ModelId.ToString().Contains(TEXT(" ")))
	{
		OutErrors.Add(TEXT("Spec.ModelId must be set and contain no spaces."));
	}
	if (DisplayName.IsEmpty())
	{
		OutErrors.Add(TEXT("DisplayName must be set."));
	}
	if (MaintenanceNotes.IsEmpty())
	{
		OutErrors.Add(TEXT("MaintenanceNotes must be written."));
	}
	AquariaUnlocks::ValidateRule(Unlock, TEXT("Unlock"), OutErrors);
	if (!IsWithin(Spec.NominalFlowLph, 1.0, 20000.0))
	{
		OutErrors.Add(FString::Printf(TEXT("NominalFlowLph must be within 1..20000 (is %g)."), Spec.NominalFlowLph));
	}
	if (!IsWithin(Spec.PowerW, 0.0, 1000.0))
	{
		OutErrors.Add(FString::Printf(TEXT("PowerW must be within 0..1000 (is %g)."), Spec.PowerW));
	}
	if (!IsWithin(Spec.RatedTankVolumeL, 1.0, 10000.0))
	{
		OutErrors.Add(FString::Printf(TEXT("RatedTankVolumeL must be within 1..10000 (is %g)."), Spec.RatedTankVolumeL));
	}
	if (!IsWithin(Spec.MediaResistanceFactor, 0.05, 1.0))
	{
		OutErrors.Add(FString::Printf(TEXT("MediaResistanceFactor must be within 0.05..1 (is %g)."), Spec.MediaResistanceFactor));
	}
	// Filter types (M14): how much the return stirs the surface, and what drives the water.
	if (!IsWithin(Spec.SurfaceAgitation, 0.0, FAquariaFilterModelSpec::MaxSurfaceAgitation))
	{
		OutErrors.Add(FString::Printf(TEXT("SurfaceAgitation must be within 0..%g (is %g)."), FAquariaFilterModelSpec::MaxSurfaceAgitation, Spec.SurfaceAgitation));
	}
	if (!IsWithin(Spec.AirLiftWaterPerAir, 0.0, FAquariaFilterModelSpec::MaxAirLiftWaterPerAir))
	{
		OutErrors.Add(FString::Printf(TEXT("AirLiftWaterPerAir must be within 0..%g (is %g)."), FAquariaFilterModelSpec::MaxAirLiftWaterPerAir, Spec.AirLiftWaterPerAir));
	}
	else if ((FilterType == EAquariaFilterType::Sponge) != Spec.IsAirDriven())
	{
		OutErrors.Add(FilterType == EAquariaFilterType::Sponge
			? TEXT("A sponge filter is driven by the air pump's air: it needs AirLiftWaterPerAir > 0.")
			: TEXT("Only a sponge filter is driven by air: AirLiftWaterPerAir must be 0 for a filter with its own pump."));
	}
	if (Spec.IsAirDriven() && Spec.PowerW != 0.0)
	{
		OutErrors.Add(FString::Printf(TEXT("An air-driven filter uses no power of its own (the air pump drives it): PowerW must be 0 (is %g)."), Spec.PowerW));
	}
	// Wear (M16): a filter's own pump wears out; an air-driven filter has none.
	if (!IsWithin(Spec.PumpLifeHours, 0.0, AquariaWear::MaxLifeHours))
	{
		OutErrors.Add(FString::Printf(TEXT("PumpLifeHours must be within 0..%g (is %g)."), AquariaWear::MaxLifeHours, Spec.PumpLifeHours));
	}
	else if (Spec.IsAirDriven() ? Spec.PumpLifeHours != 0.0 : !(Spec.PumpLifeHours > 0.0))
	{
		OutErrors.Add(Spec.IsAirDriven()
			? TEXT("An air-driven filter has no pump of its own to wear: PumpLifeHours must be 0.")
			: TEXT("A filter with its own pump needs PumpLifeHours > 0: the hours it runs before its impeller wears out."));
	}

	bool bHasMechanical = false;
	bool bHasBiological = false;
	TSet<FName> MediaIds;
	for (int32 Index = 0; Index < Spec.MediaSlots.Num(); ++Index)
	{
		const FAquariaMediaSlotSpec& Slot = Spec.MediaSlots[Index];
		if (Slot.MediaId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("Media slot %d needs a MediaId."), Index));
		}
		else if (MediaIds.Contains(Slot.MediaId))
		{
			OutErrors.Add(FString::Printf(TEXT("Media slot %d repeats MediaId '%s'."), Index, *Slot.MediaId.ToString()));
		}
		MediaIds.Add(Slot.MediaId);
		if (!IsWithin(Slot.DebrisCapacityMg, 0.0, 1.0e7) || !IsWithin(Slot.BioCapacityMgNPerDay, 0.0, 1.0e5) || !IsWithin(Slot.ChemicalCapacity, 0.0, 1.0e7))
		{
			OutErrors.Add(FString::Printf(TEXT("Media slot %d has a negative or non-finite capacity."), Index));
		}
		// The slot's values are a medium's (M11): efficiencies within 0..1, a target only on a
		// chemical medium, and a medium that does something (the import copies them from
		// Data/filter_media.json, which is validated the same way).
		FAquariaTankSimulator::IsUsableMedium(Slot, FString::Printf(TEXT("Media slot %d"), Index), OutErrors);
		if (Slot.Process == EAquariaFilterProcess::Mechanical && Slot.DebrisCapacityMg > 0.0 && !(Slot.CaptureEfficiency > 0.0))
		{
			OutErrors.Add(FString::Printf(TEXT("Media slot %d is mechanical but captures nothing: it needs CaptureEfficiency > 0."), Index));
		}
		if (Slot.Process == EAquariaFilterProcess::Chemical && (Slot.ChemicalTarget == EAquariaChemicalTarget::None || !(Slot.ChemicalCapacity > 0.0) || !(Slot.ChemicalEfficiency > 0.0)))
		{
			OutErrors.Add(FString::Printf(TEXT("Media slot %d is chemical but takes up nothing: it needs a ChemicalTarget, ChemicalCapacity > 0 and ChemicalEfficiency > 0 (re-import Data/filter_models.json)."), Index));
		}
		bHasMechanical |= Slot.Process == EAquariaFilterProcess::Mechanical && Slot.DebrisCapacityMg > 0.0;
		bHasBiological |= Slot.BioCapacityMgNPerDay > 0.0;
	}
	if (!bHasMechanical)
	{
		OutErrors.Add(TEXT("The filter needs a mechanical medium with DebrisCapacityMg > 0."));
	}
	if (!bHasBiological)
	{
		OutErrors.Add(TEXT("The filter needs a medium with BioCapacityMgNPerDay > 0 (biological filtration)."));
	}

	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (!IsWithin(FootprintCm[Axis], 1.0, MaxFootprintCm))
		{
			OutErrors.Add(FString::Printf(TEXT("FootprintCm must be within 1..%g cm on every axis (is %s)."), MaxFootprintCm, *FootprintCm.ToString()));
			break;
		}
	}
	if (!IsWithin(IntakePipeRadiusCm, 0.3, 5.0) || !IsWithin(OutletPipeRadiusCm, 0.3, 5.0))
	{
		OutErrors.Add(FString::Printf(TEXT("Pipe radii must be within 0.3..5 cm (intake %g, outlet %g)."), IntakePipeRadiusCm, OutletPipeRadiusCm));
	}
	// An internal filter's outlet and a sponge filter's lift tube stand on the body's axis (M14):
	// wider than the body, they would reach past the room the fit checks leave it.
	else if ((FilterType == EAquariaFilterType::Internal || FilterType == EAquariaFilterType::Sponge)
		&& OutletPipeRadiusCm > 0.5 * FMath::Min(FootprintCm.X, FootprintCm.Y))
	{
		OutErrors.Add(FString::Printf(TEXT("OutletPipeRadiusCm (%g) must be at most the body's radius, half the smaller of FootprintCm X and Y (%g): the %s stands on the body's axis."),
			OutletPipeRadiusCm, 0.5 * FMath::Min(FootprintCm.X, FootprintCm.Y), FilterType == EAquariaFilterType::Sponge ? TEXT("lift tube") : TEXT("outlet")));
	}
	if (!AquariaEconomy::IsValidPrice(PriceCoins) || !AquariaEconomy::IsValidPrice(ServiceCoins))
	{
		OutErrors.Add(FString::Printf(TEXT("PriceCoins and ServiceCoins must be within 0..%g (are %d and %d)."), AquariaEconomy::MaxPriceCoins, PriceCoins, ServiceCoins));
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
EDataValidationResult UAquariaFilterModelDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	TArray<FString> Errors;
	if (!Validate(Errors))
	{
		for (const FString& Error : Errors)
		{
			Context.AddError(FText::FromString(Error));
		}
		Result = EDataValidationResult::Invalid;
	}
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Filter values are development placeholders; research them before release."));
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
