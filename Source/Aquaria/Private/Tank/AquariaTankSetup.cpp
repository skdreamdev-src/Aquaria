#include "Tank/AquariaTankSetup.h"

#include "AquariaCarbonate.h"
#include "AquariaSimIds.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"

namespace AquariaTankSetupImpl
{
	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}

	FString DescribeSpecies(const UAquariaSpeciesDefinition& Species)
	{
		return Species.SpeciesId.IsNone() ? Species.GetName() : Species.SpeciesId.ToString();
	}

	/** Whether two geometries are the same tank, to within AquariaTankFit::ToleranceCm. */
	bool IsSameGeometry(const FAquariaTankGeometry& A, const FAquariaTankGeometry& B)
	{
		const double Tolerance = AquariaTankFit::ToleranceCm;
		return FMath::IsNearlyEqual(A.InteriorWidthCm, B.InteriorWidthCm, Tolerance)
			&& FMath::IsNearlyEqual(A.InteriorDepthCm, B.InteriorDepthCm, Tolerance)
			&& FMath::IsNearlyEqual(A.InteriorHeightCm, B.InteriorHeightCm, Tolerance)
			&& FMath::IsNearlyEqual(A.WaterLevelCm, B.WaterLevelCm, Tolerance)
			&& FMath::IsNearlyEqual(A.SubstrateDepthCm, B.SubstrateDepthCm, Tolerance)
			&& FMath::IsNearlyEqual(A.GlassThicknessCm, B.GlassThicknessCm, Tolerance)
			&& FMath::IsNearlyEqual(A.StandHeightCm, B.StandHeightCm, Tolerance);
	}

	/** Whether everything Rule asks is asked by ByRule too (so what ByRule unlocks, Rule has unlocked). */
	bool IsCoveredBy(const FAquariaUnlockRule& Rule, const FAquariaUnlockRule& ByRule)
	{
		if (Rule.MinReputation > ByRule.MinReputation)
		{
			return false;
		}
		for (const FName& ObjectiveId : Rule.RequiredObjectives)
		{
			if (!ObjectiveId.IsNone() && !ByRule.RequiredObjectives.Contains(ObjectiveId))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Unlocks (M20): every rule of the content the tank offers or starts with names objectives the
	 * objective catalog offers (else it could never unlock: an error; without a catalog a warning,
	 * since the objectives are the player's and another tank's catalog may offer them), and what the tank starts with
	 * is unlocked in a new game (else a warning: the player starts with something they could not
	 * choose). Each definition is checked once. The rules' own values are checked with their
	 * definitions.
	 */
	void ValidateUnlocks(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, TArray<FString>& OutErrors, TArray<FString>& OutWarnings)
	{
		TSet<FName> Known;
		if (Setup.ObjectiveCatalog)
		{
			for (const FAquariaObjectiveSpec& Spec : Setup.ObjectiveCatalog->GetSpecs())
			{
				Known.Add(Spec.ObjectiveId);
			}
		}
		TSet<const UObject*> Checked;
		const bool bHasCatalog = Setup.ObjectiveCatalog != nullptr;
		auto CheckRule = [&Known, &Checked, bHasCatalog, &OutErrors, &OutWarnings](const UObject* Definition, const FAquariaUnlockRule& Rule, const FString& Name)
		{
			bool bAlreadyChecked = false;
			Checked.Add(Definition, &bAlreadyChecked);
			if (bAlreadyChecked)
			{
				return;
			}
			for (const FName& ObjectiveId : Rule.RequiredObjectives)
			{
				if (ObjectiveId.IsNone() || Known.Contains(ObjectiveId))
				{
					continue;
				}
				if (bHasCatalog)
				{
					OutErrors.Add(FString::Printf(TEXT("%s unlocks with %s, which the objective catalog does not offer: it could never unlock."), *Name, *ObjectiveId.ToString()));
				}
				else
				{
					OutWarnings.Add(FString::Printf(TEXT("%s unlocks with %s, and this tank has no objective catalog: it unlocks only if another tank's catalog offers it."), *Name, *ObjectiveId.ToString()));
				}
			}
		};
		const FAquariaProgressionState NewGame;
		TSet<const UObject*> Started;
		auto CheckStart = [&NewGame, &Started, &OutWarnings](const UObject* Definition, const FAquariaUnlockRule& Rule, const FString& Name)
		{
			bool bAlreadyChecked = false;
			Started.Add(Definition, &bAlreadyChecked);
			if (!bAlreadyChecked && !AquariaUnlocks::IsUnlocked(Rule, NewGame))
			{
				OutWarnings.Add(FString::Printf(TEXT("The tank starts with %s, which a new game has not unlocked yet."), *Name));
			}
		};

		if (Setup.EquipmentCatalog)
		{
			for (const UAquariaEquipmentDefinition* Definition : Setup.EquipmentCatalog->Equipment)
			{
				if (Definition)
				{
					CheckRule(Definition, Definition->Unlock, Definition->GetEquipmentId().ToString());
				}
			}
			for (const UAquariaFilterModelDefinition* Model : Setup.EquipmentCatalog->Filters)
			{
				if (!Model)
				{
					continue;
				}
				CheckRule(Model, Model->Unlock, Model->GetModelId().ToString());
				// A filter swapped in comes with its own media, unchecked: media that unlock later than
				// the filter would arrive early, and fresh ones of the kind installed are always sold.
				for (const FAquariaMediaSlotSpec& Slot : Model->Spec.MediaSlots)
				{
					const UAquariaFilterMediaDefinition* Medium = Setup.MediaCatalog ? Setup.MediaCatalog->FindMedium(Slot.MediaId) : nullptr;
					if (Medium && !IsCoveredBy(Medium->Unlock, Model->Unlock))
					{
						OutWarnings.Add(FString::Printf(TEXT("Filter %s comes with %s, which unlocks later than the filter: swapping the filter in gives it early."),
							*Model->GetModelId().ToString(), *Medium->GetMediaId().ToString()));
					}
				}
			}
		}
		if (Setup.MediaCatalog)
		{
			for (const UAquariaFilterMediaDefinition* Medium : Setup.MediaCatalog->Media)
			{
				if (Medium)
				{
					CheckRule(Medium, Medium->Unlock, Medium->GetMediaId().ToString());
				}
			}
		}
		if (Setup.ScapeCatalog)
		{
			for (const UAquariaScapeItemDefinition* Item : Setup.ScapeCatalog->Items)
			{
				if (Item)
				{
					CheckRule(Item, Item->Unlock, Item->ItemId.ToString());
				}
			}
		}
		if (Setup.SpeciesCatalog)
		{
			TArray<FString> CatalogErrors;
			if (!Setup.SpeciesCatalog->Validate(CatalogErrors))
			{
				for (const FString& Error : CatalogErrors)
				{
					OutErrors.Add(FString::Printf(TEXT("Species catalog %s: %s"), *Setup.SpeciesCatalog->GetName(), *Error));
				}
			}
			for (const UAquariaSpeciesDefinition* Species : Setup.SpeciesCatalog->Species)
			{
				if (Species)
				{
					CheckRule(Species, Species->Unlock, DescribeSpecies(*Species));
				}
			}
		}

		if (Setup.TankFormatCatalog)
		{
			for (const UAquariaTankFormatDefinition* Format : Setup.TankFormatCatalog->Formats)
			{
				if (!Format)
				{
					continue;
				}
				CheckRule(Format, Format->Unlock, Format->FormatId.ToString());
				// A bought tank comes with its filter, unchecked like a swapped filter's media.
				if (Format->StarterFilter && !IsCoveredBy(Format->StarterFilter->Unlock, Format->Unlock))
				{
					OutWarnings.Add(FString::Printf(TEXT("Tank format %s comes with filter %s, which unlocks later than the format: buying the tank gives it early."),
						*Format->FormatId.ToString(), *Format->StarterFilter->GetModelId().ToString()));
				}
			}
		}

		// What the tank starts with.
		auto Start = [&CheckRule, &CheckStart](const UObject* Definition, const FAquariaUnlockRule& Rule, const FString& Name)
		{
			CheckRule(Definition, Rule, Name);
			CheckStart(Definition, Rule, Name);
		};
		if (FilterModel)
		{
			Start(FilterModel, FilterModel->Unlock, FilterModel->GetModelId().ToString());
			if (Setup.MediaCatalog)
			{
				for (const FAquariaMediaSlotSpec& Slot : FilterModel->Spec.MediaSlots)
				{
					if (const UAquariaFilterMediaDefinition* Medium = Setup.MediaCatalog->FindMedium(Slot.MediaId))
					{
						Start(Medium, Medium->Unlock, Medium->GetMediaId().ToString());
					}
				}
			}
		}
		const UAquariaEquipmentDefinition* const Models[] = { Setup.HeaterModel, Setup.LightModel, Setup.AirPumpModel, Setup.FeederModel };
		for (const UAquariaEquipmentDefinition* Model : Models)
		{
			if (Model)
			{
				Start(Model, Model->Unlock, Model->GetEquipmentId().ToString());
			}
		}
		for (const FAquariaStockingEntry& Entry : Setup.Stocking)
		{
			if (!Entry.Species)
			{
				continue;
			}
			Start(Entry.Species, Entry.Species->Unlock, DescribeSpecies(*Entry.Species));
			if (Setup.SpeciesCatalog && Setup.SpeciesCatalog->FindSpecies(Entry.Species->SpeciesId) != Entry.Species)
			{
				OutWarnings.Add(FString::Printf(TEXT("%s is stocked but not in the species catalog, so the encyclopedia does not list it."), *DescribeSpecies(*Entry.Species)));
			}
		}
		for (const FAquariaScapePlacement& Placement : Setup.Scape)
		{
			if (Placement.Item)
			{
				Start(Placement.Item, Placement.Item->Unlock, Placement.Item->ItemId.ToString());
			}
		}
	}

	FString DescribeItem(const UAquariaScapeItemDefinition& Item)
	{
		return Item.ItemId.IsNone() ? Item.GetName() : Item.ItemId.ToString();
	}

	FString DescribeHeater(const UAquariaHeaterDefinition& Heater)
	{
		return Heater.GetEquipmentId().IsNone() ? Heater.GetName() : Heater.GetEquipmentId().ToString();
	}

	/** The placement as an item state, before it settles on the substrate. */
	FAquariaScapeItemState ToItemState(const FGuid& ItemId, const FAquariaScapePlacement& Placement)
	{
		FAquariaScapeItemState Item;
		Item.ItemId = ItemId;
		Item.DefinitionId = Placement.Item ? Placement.Item->ItemId : NAME_None;
		Item.PositionCm = FVector(Placement.PositionCm.X, Placement.PositionCm.Y, 0.0);
		Item.YawDeg = Placement.YawDeg;
		Item.Scale = Placement.Scale;
		return Item;
	}
}

bool AquariaTankSetup::Validate(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, TArray<FString>& OutErrors, TArray<FString>& OutWarnings, const FAquariaSimTuning* Tuning)
{
	using namespace AquariaTankSetupImpl;

	const FAquariaSimTuning DefaultTuning;
	const FAquariaSimTuning& HeatTuning = Tuning ? *Tuning : DefaultTuning;
	const int32 ErrorsBefore = OutErrors.Num();
	const FAquariaTankGeometry& Geometry = Setup.Geometry;
	Geometry.Validate(OutErrors);

	if (!IsWithin(Setup.TemperatureC, 0.0, 40.0))
	{
		OutErrors.Add(FString::Printf(TEXT("TemperatureC must be within 0..40 (is %g)."), Setup.TemperatureC));
	}
	if (!IsWithin(Setup.Ph, 0.0, 14.0))
	{
		OutErrors.Add(FString::Printf(TEXT("Ph must be within 0..14 (is %g)."), Setup.Ph));
	}
	if (!IsWithin(Setup.KhDkh, 0.0, AquariaCarbonate::MaxBufferedKhDkh))
	{
		OutErrors.Add(FString::Printf(TEXT("KhDkh must be within 0..%g (is %g)."), AquariaCarbonate::MaxBufferedKhDkh, Setup.KhDkh));
	}
	else if (IsWithin(Setup.Ph, 0.0, 14.0) && IsWithin(Setup.TemperatureC, 0.0, 40.0))
	{
		// Water too soft for its pH: even without any CO2 it is more acid.
		const double ReachedPh = AquariaCarbonate::SolvePh(Setup.KhDkh * AquariaUnits::MgCaCO3PerLPerDkh,
			AquariaCarbonate::InorganicCarbonForPh(Setup.KhDkh * AquariaUnits::MgCaCO3PerLPerDkh, Setup.Ph, Setup.TemperatureC), Setup.TemperatureC);
		if (FMath::Abs(ReachedPh - Setup.Ph) > 0.01)
		{
			OutWarnings.Add(FString::Printf(TEXT("Water of KH %g cannot hold pH %g; the tank starts at pH %.2f."), Setup.KhDkh, Setup.Ph, ReachedPh));
		}
		// Water too hard for its pH: it would need more CO2 than real water holds (it outgasses within days).
		const double FreeCarbonDioxide = AquariaCarbonate::FreeCarbonDioxideForKhAndPh(Setup.KhDkh, Setup.Ph, Setup.TemperatureC);
		if (FreeCarbonDioxide > AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL)
		{
			OutWarnings.Add(FString::Printf(TEXT("Water of KH %g at pH %g would need %.0f mg/L of free CO2; real water holds at most about %g, so the pH will climb as it escapes."),
				Setup.KhDkh, Setup.Ph, FreeCarbonDioxide, AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL));
		}
	}
	if (!IsWithin(Setup.InitialAobMaturity, 0.0, 1.0) || !IsWithin(Setup.InitialNobMaturity, 0.0, 1.0))
	{
		OutErrors.Add(TEXT("Initial bacterial maturities must be within 0..1."));
	}
	if (!IsWithin(Setup.InitialHunger, 0.0, 1.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InitialHunger must be within 0..1 (is %g)."), Setup.InitialHunger));
	}
	if (!FMath::IsFinite(Setup.InitialPlantFullness) || Setup.InitialPlantFullness < 0.05 || Setup.InitialPlantFullness > 2.0)
	{
		OutErrors.Add(FString::Printf(TEXT("InitialPlantFullness must be within 0.05..2 (is %g)."), Setup.InitialPlantFullness));
	}
	if (!IsWithin(Setup.InitialTanninFraction, 0.0, 1.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InitialTanninFraction must be within 0..1 (is %g)."), Setup.InitialTanninFraction));
	}

	// Filtration is mandatory.
	if (!FilterModel)
	{
		OutErrors.Add(TEXT("No filter model is assigned; every tank needs a filter."));
	}
	else
	{
		TArray<FString> FilterErrors;
		if (!FilterModel->Validate(FilterErrors))
		{
			for (const FString& Error : FilterErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Filter %s: %s"), *FilterModel->GetName(), *Error));
			}
		}
		// Each filter type has its own layout and fit checks (M14).
		UAquariaFilterComponent::CheckFits(Geometry, *FilterModel, OutErrors);
		if (FilterModel->Spec.IsAirDriven() && (!Setup.AirPumpModel || Setup.AirPumpMode == EAquariaAirPumpMode::Off))
		{
			OutWarnings.Add(FString::Printf(TEXT("Filter %s is driven by the air pump's air, but the tank starts with %s: it does not flow until the player runs one."),
				*FilterModel->GetName(), Setup.AirPumpModel ? TEXT("its air pump off") : TEXT("no air pump")));
		}
		// A catalog that offers no filters offers no swaps, so there is nothing to put back.
		if (Setup.EquipmentCatalog && !Setup.EquipmentCatalog->GetFilters().IsEmpty() && Setup.EquipmentCatalog->FindFilter(FilterModel->GetModelId()) != FilterModel)
		{
			OutWarnings.Add(FString::Printf(TEXT("Filter %s is not among the filters of equipment catalog %s, so once replaced it cannot be put back."),
				*FilterModel->GetName(), *Setup.EquipmentCatalog->GetName()));
		}
		const double VolumeL = Geometry.GetWaterVolumeL();
		if (VolumeL > FilterModel->Spec.RatedTankVolumeL)
		{
			OutWarnings.Add(FString::Printf(TEXT("Filter %s is rated for %g L; the tank holds %.0f L."), *FilterModel->GetName(), FilterModel->Spec.RatedTankVolumeL, VolumeL));
		}
	}

	// The media catalog: what the player can swap into the filter.
	if (!Setup.MediaCatalog)
	{
		OutWarnings.Add(TEXT("No filter media catalog (MediaCatalog) is assigned, so the filter's media cannot be swapped."));
	}
	else
	{
		TArray<FString> CatalogErrors;
		if (!Setup.MediaCatalog->Validate(CatalogErrors))
		{
			for (const FString& Error : CatalogErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Media catalog %s: %s"), *Setup.MediaCatalog->GetName(), *Error));
			}
		}
		if (FilterModel)
		{
			for (const FAquariaMediaSlotSpec& Slot : FilterModel->Spec.MediaSlots)
			{
				if (!Setup.MediaCatalog->FindMedium(Slot.MediaId))
				{
					OutWarnings.Add(FString::Printf(TEXT("The filter's medium %s is not in media catalog %s, so once replaced it cannot be put back."), *Slot.MediaId.ToString(), *Setup.MediaCatalog->GetName()));
				}
			}
		}
	}

	// Heat: the room, and the heater that holds the water warmer than it.
	const bool bRoomValid = Setup.Room.Validate(TEXT("Room"), OutErrors);
	const UAquariaHeaterDefinition* Heater = Setup.HeaterModel;
	bool bHeaterValid = false;
	if (!Heater)
	{
		OutWarnings.Add(FString::Printf(TEXT("No heater (HeaterModel) is assigned, so the water follows the room (%g..%g degC)."), Setup.Room.GetColdestC(), Setup.Room.GetWarmestC()));
	}
	else
	{
		const FString HeaterName = DescribeHeater(*Heater);
		TArray<FString> HeaterErrors;
		bHeaterValid = Heater->Validate(HeaterErrors);
		for (const FString& Error : HeaterErrors)
		{
			OutErrors.Add(FString::Printf(TEXT("Heater %s: %s"), *HeaterName, *Error));
		}
		if (!IsWithin(Setup.HeaterSetpointC, Heater->Spec.MinSetpointC, Heater->Spec.MaxSetpointC))
		{
			OutErrors.Add(FString::Printf(TEXT("HeaterSetpointC must be on heater %s's dial, %g..%g degC (is %g)."), *HeaterName, Heater->Spec.MinSetpointC, Heater->Spec.MaxSetpointC, Setup.HeaterSetpointC));
			bHeaterValid = false;
		}
		AquariaHeaterLayout::CheckFits(Geometry, *Heater, UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel), OutErrors);
		const double VolumeL = Geometry.GetWaterVolumeL();
		if (bHeaterValid && !Heater->SuitsTankVolume(VolumeL))
		{
			OutWarnings.Add(FString::Printf(TEXT("Heater %s suits tanks of %g..%g L; the tank holds %.0f L."), *HeaterName, Heater->MinTankVolumeL, Heater->MaxTankVolumeL, VolumeL));
		}
		if (bHeaterValid && bRoomValid)
		{
			const double NeededW = GetHeatNeededAtColdestW(Setup, FilterModel, Setup.HeaterSetpointC, HeatTuning);
			if (NeededW > Heater->Spec.PowerW)
			{
				OutWarnings.Add(FString::Printf(TEXT("Heater %s gives %g W; holding %g degC when the room is coldest (%g degC) needs about %.0f W, so the water will cool below its setpoint."),
					*HeaterName, Heater->Spec.PowerW, Setup.HeaterSetpointC, Setup.Room.GetColdestC(), NeededW));
			}
		}
		if (Setup.EquipmentCatalog && Setup.EquipmentCatalog->FindHeater(Heater->GetEquipmentId()) != Heater)
		{
			OutWarnings.Add(FString::Printf(TEXT("Heater %s is not in equipment catalog %s, so once replaced it cannot be put back."), *HeaterName, *Setup.EquipmentCatalog->GetName()));
		}
	}
	// Light: without one nothing grows; its timer must be on the clock.
	if (!IsWithin(Setup.LightOnHour, 0.0, 24.0) || !IsWithin(Setup.LightOffHour, 0.0, 24.0))
	{
		OutErrors.Add(FString::Printf(TEXT("LightOnHour and LightOffHour must be within 0..24 (are %g and %g)."), Setup.LightOnHour, Setup.LightOffHour));
	}
	if (const UAquariaLightDefinition* Light = Setup.LightModel)
	{
		const FString LightName = Light->GetEquipmentId().IsNone() ? Light->GetName() : Light->GetEquipmentId().ToString();
		TArray<FString> LightErrors;
		const bool bLightValid = Light->Validate(LightErrors);
		for (const FString& Error : LightErrors)
		{
			OutErrors.Add(FString::Printf(TEXT("Light %s: %s"), *LightName, *Error));
		}
		AquariaLightLayout::CheckFits(Geometry, *Light, OutErrors);
		FAquariaLightState Timer;
		Timer.OnHour = Setup.LightOnHour;
		Timer.OffHour = Setup.LightOffHour;
		if (IsWithin(Setup.LightOnHour, 0.0, 24.0) && IsWithin(Setup.LightOffHour, 0.0, 24.0) && !(Timer.GetTimerHoursPerDay() > 0.0))
		{
			OutWarnings.Add(FString::Printf(TEXT("Light %s's timer (on %g, off %g) switches it on and off at the same hour, so it never lights the tank: plants and algae cannot grow."),
				*LightName, Setup.LightOnHour, Setup.LightOffHour));
		}
		if (bLightValid && !Light->SuitsTankVolume(Geometry.GetWaterVolumeL()))
		{
			OutWarnings.Add(FString::Printf(TEXT("Light %s suits tanks of %g..%g L; the tank holds %.0f L."), *LightName, Light->MinTankVolumeL, Light->MaxTankVolumeL, Geometry.GetWaterVolumeL()));
		}
		if (Setup.EquipmentCatalog && Setup.EquipmentCatalog->FindLight(Light->GetEquipmentId()) != Light)
		{
			OutWarnings.Add(FString::Printf(TEXT("Light %s is not in equipment catalog %s, so once replaced it cannot be put back."), *LightName, *Setup.EquipmentCatalog->GetName()));
		}
	}
	else
	{
		OutWarnings.Add(TEXT("No light (LightModel) is assigned, so the tank is dark: plants and algae cannot grow."));
	}

	// Air pump: optional; its stone must keep clear of the filter's pipes and the heater (with a
	// sponge filter it drives the filter instead, M14).
	if (const UAquariaAirPumpDefinition* Pump = Setup.AirPumpModel)
	{
		const FString PumpName = Pump->GetEquipmentId().IsNone() ? Pump->GetName() : Pump->GetEquipmentId().ToString();
		TArray<FString> PumpErrors;
		const bool bPumpValid = Pump->Validate(PumpErrors);
		for (const FString& Error : PumpErrors)
		{
			OutErrors.Add(FString::Printf(TEXT("Air pump %s: %s"), *PumpName, *Error));
		}
		AquariaAirPumpLayout::CheckFits(Geometry, *Pump, UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel), AquariaHeaterLayout::Compute(Geometry, Heater).Obstacles, OutErrors);
		if (bPumpValid && !Pump->SuitsTankVolume(Geometry.GetWaterVolumeL()))
		{
			OutWarnings.Add(FString::Printf(TEXT("Air pump %s suits tanks of %g..%g L; the tank holds %.0f L."), *PumpName, Pump->MinTankVolumeL, Pump->MaxTankVolumeL, Geometry.GetWaterVolumeL()));
		}
		if (Setup.EquipmentCatalog && Setup.EquipmentCatalog->FindAirPump(Pump->GetEquipmentId()) != Pump)
		{
			OutWarnings.Add(FString::Printf(TEXT("Air pump %s is not in equipment catalog %s, so once replaced it cannot be put back."), *PumpName, *Setup.EquipmentCatalog->GetName()));
		}
	}
	if (Setup.AirPumpMode != EAquariaAirPumpMode::Off && Setup.AirPumpMode != EAquariaAirPumpMode::Always && Setup.AirPumpMode != EAquariaAirPumpMode::LightsOff)
	{
		OutErrors.Add(TEXT("AirPumpMode must be Off, Always or LightsOff."));
	}

	// Feeder (M15): optional; its drum on the back rim must keep clear of the other equipment.
	if (const UAquariaFeederDefinition* Feeder = Setup.FeederModel)
	{
		const FString FeederName = Feeder->GetEquipmentId().IsNone() ? Feeder->GetName() : Feeder->GetEquipmentId().ToString();
		TArray<FString> FeederErrors;
		const bool bFeederValid = Feeder->Validate(FeederErrors);
		for (const FString& Error : FeederErrors)
		{
			OutErrors.Add(FString::Printf(TEXT("Feeder %s: %s"), *FeederName, *Error));
		}
		const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel);
		const FAquariaLightLayout LightLayout = AquariaLightLayout::Compute(Geometry, Setup.LightModel);
		const FAquariaHeaterLayout HeaterLayout = AquariaHeaterLayout::Compute(Geometry, Heater);
		const FAquariaAirPumpLayout AirLayout = AquariaAirPumpLayout::Compute(Geometry, Setup.AirPumpModel, &FilterLayout);
		AquariaFeederLayout::CheckFits(Geometry, *Feeder, &LightLayout, &FilterLayout, &HeaterLayout, &AirLayout, OutErrors);
		if (bFeederValid && !Feeder->SuitsTankVolume(Geometry.GetWaterVolumeL()))
		{
			OutWarnings.Add(FString::Printf(TEXT("Feeder %s suits tanks of %g..%g L; the tank holds %.0f L."), *FeederName, Feeder->MinTankVolumeL, Feeder->MaxTankVolumeL, Geometry.GetWaterVolumeL()));
		}
		if (Setup.EquipmentCatalog && Setup.EquipmentCatalog->FindFeeder(Feeder->GetEquipmentId()) != Feeder)
		{
			OutWarnings.Add(FString::Printf(TEXT("Feeder %s is not in equipment catalog %s, so once replaced it cannot be put back."), *FeederName, *Setup.EquipmentCatalog->GetName()));
		}
	}

	if (!Setup.ObjectiveCatalog)
	{
		OutWarnings.Add(TEXT("No objective catalog (ObjectiveCatalog) is assigned, so the game offers no objectives."));
	}
	else
	{
		TArray<FString> CatalogErrors;
		if (!Setup.ObjectiveCatalog->Validate(CatalogErrors))
		{
			for (const FString& Error : CatalogErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Objective catalog %s: %s"), *Setup.ObjectiveCatalog->GetName(), *Error));
			}
		}
	}
	if (!Setup.EquipmentCatalog)
	{
		OutWarnings.Add(TEXT("No equipment catalog (EquipmentCatalog) is assigned, so the equipment cannot be swapped."));
	}
	else
	{
		TArray<FString> CatalogErrors;
		if (!Setup.EquipmentCatalog->Validate(CatalogErrors))
		{
			for (const FString& Error : CatalogErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Equipment catalog %s: %s"), *Setup.EquipmentCatalog->GetName(), *Error));
			}
		}
	}

	int32 TotalFish = 0;
	for (int32 Index = 0; Index < Setup.Stocking.Num(); ++Index)
	{
		const FAquariaStockingEntry& Entry = Setup.Stocking[Index];
		if (!Entry.Species)
		{
			OutErrors.Add(FString::Printf(TEXT("Stocking entry %d has no species."), Index));
			continue;
		}
		const FString Name = DescribeSpecies(*Entry.Species);
		if (Entry.Count < 1)
		{
			OutErrors.Add(FString::Printf(TEXT("Stocking entry %d (%s) needs a count of at least 1 (is %d)."), Index, *Name, Entry.Count));
		}
		TotalFish += FMath::Max(Entry.Count, 0);

		TArray<FString> SpeciesErrors;
		TArray<FString> SpeciesWarnings;
		const bool bSpeciesValid = Entry.Species->Validate(SpeciesErrors, SpeciesWarnings);
		for (const FString& Warning : SpeciesWarnings)
		{
			OutWarnings.Add(FString::Printf(TEXT("Species %s: %s"), *Name, *Warning));
		}
		if (!bSpeciesValid)
		{
			for (const FString& Error : SpeciesErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Species %s: %s"), *Name, *Error));
			}
			continue;
		}

		const FAquariaSpeciesSimSpec& Sim = Entry.Species->Sim;
		if (!Sim.TemperatureC.Contains(Setup.TemperatureC))
		{
			OutWarnings.Add(FString::Printf(TEXT("%s tolerates %g..%g degC; the tank starts at %g degC."), *Name, Sim.TemperatureC.Min, Sim.TemperatureC.Max, Setup.TemperatureC));
		}
		if (bHeaterValid && !Sim.TemperatureC.Contains(Setup.HeaterSetpointC))
		{
			OutWarnings.Add(FString::Printf(TEXT("%s tolerates %g..%g degC; the heater is set to %g degC."), *Name, Sim.TemperatureC.Min, Sim.TemperatureC.Max, Setup.HeaterSetpointC));
		}
		if (!Sim.Ph.Contains(Setup.Ph))
		{
			OutWarnings.Add(FString::Printf(TEXT("%s tolerates pH %g..%g; the tank starts at pH %g."), *Name, Sim.Ph.Min, Sim.Ph.Max, Setup.Ph));
		}
		if (Entry.Count > 0 && Entry.Count < Entry.Species->SocialGroupMinimum)
		{
			OutWarnings.Add(FString::Printf(TEXT("%s should be kept in groups of at least %d (stocked: %d)."), *Name, Entry.Species->SocialGroupMinimum, Entry.Count));
		}
	}
	if (TotalFish > MaxFishPerTank)
	{
		OutErrors.Add(FString::Printf(TEXT("The tank is stocked with %d fish; at most %d are supported."), TotalFish, MaxFishPerTank));
	}

	// The aquascape: a catalog for construction, and a starting aquascape that follows the same
	// placement rules as the player's (in order, each item checked against those before it).
	if (!Setup.ScapeCatalog && Setup.Scape.Num() > 0)
	{
		OutErrors.Add(FString::Printf(TEXT("No aquascape catalog (ScapeCatalog) is assigned, but the setup places %d aquascape items; assign the catalog that lists them."), Setup.Scape.Num()));
	}
	else if (!Setup.ScapeCatalog)
	{
		OutWarnings.Add(TEXT("No aquascape catalog (ScapeCatalog) is assigned, so construction mode offers no items and saved items are not shown."));
	}
	else
	{
		TArray<FString> CatalogErrors;
		if (!Setup.ScapeCatalog->Validate(CatalogErrors))
		{
			for (const FString& Error : CatalogErrors)
			{
				OutErrors.Add(FString::Printf(TEXT("Aquascape catalog %s: %s"), *Setup.ScapeCatalog->GetName(), *Error));
			}
		}
	}
	FAquariaScapeContext Context;
	Context.Geometry = Geometry;
	Context.FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel);
	Context.HeaterObstacles = AquariaHeaterLayout::Compute(Geometry, Heater).Obstacles;
	Context.AirObstacles = AquariaAirPumpLayout::Compute(Geometry, Setup.AirPumpModel, &Context.FilterLayout).Obstacles;
	Context.Catalog = Setup.ScapeCatalog;
	for (int32 Index = 0; Index < Setup.Scape.Num(); ++Index)
	{
		const FAquariaScapePlacement& Placement = Setup.Scape[Index];
		if (!Placement.Item)
		{
			OutErrors.Add(FString::Printf(TEXT("Aquascape item %d has no item."), Index));
			continue;
		}
		const FString Name = DescribeItem(*Placement.Item);
		if (Setup.ScapeCatalog && Setup.ScapeCatalog->FindItem(Placement.Item->ItemId) != Placement.Item)
		{
			OutErrors.Add(FString::Printf(TEXT("Aquascape item %d (%s) is not in the tank's aquascape catalog."), Index, *Name));
			continue;
		}
		if (!Setup.ScapeCatalog)
		{
			continue;
		}
		// Any id unique among the placements will do: the check only tells items apart by id.
		const FAquariaScapeItemState Candidate = ToItemState(FGuid(0, 0, 0, uint32(Index) + 1), Placement);
		const FAquariaScapeCheck Check = AquariaScapePlacement::Check(Context, Candidate);
		for (const FText& Reason : Check.Reasons)
		{
			OutErrors.Add(FString::Printf(TEXT("Aquascape item %d (%s at %s): %s"), Index, *Name, *Placement.PositionCm.ToString(), *Reason.ToString()));
		}
		if (Check.IsValid())
		{
			Context.Items.Add(Check.Placed);
		}
	}
	// The tank's format and the formats the room sells (M23). A sold format with broken data is
	// not sold (UAquariaRoomSubsystem::GetOffer), so it does not stop this tank: a warning.
	if (Setup.TankFormatCatalog)
	{
		TArray<FString> CatalogErrors;
		if (!Setup.TankFormatCatalog->Validate(CatalogErrors))
		{
			for (const FString& Error : CatalogErrors)
			{
				OutWarnings.Add(FString::Printf(TEXT("Tank format catalog %s: %s"), *Setup.TankFormatCatalog->GetName(), *Error));
			}
			OutWarnings.Add(TEXT("The room does not sell a tank format whose data has problems."));
		}
	}
	if (Setup.TankFormat)
	{
		if (!IsSameGeometry(Setup.Geometry, Setup.TankFormat->Geometry))
		{
			OutErrors.Add(FString::Printf(TEXT("Geometry differs from that of its format %s: re-import the setup, or clear TankFormat."), *Setup.TankFormat->FormatId.ToString()));
		}
		if (Setup.TankFormatCatalog && Setup.TankFormatCatalog->FindFormat(Setup.TankFormat->FormatId) != Setup.TankFormat)
		{
			OutWarnings.Add(FString::Printf(TEXT("The tank's format %s is not in the tank format catalog, so the room does not sell another."), *Setup.TankFormat->FormatId.ToString()));
		}
	}

	ValidateUnlocks(Setup, FilterModel, OutErrors, OutWarnings);
	return OutErrors.Num() == ErrorsBefore;
}

FGuid AquariaTankSetup::MakeFilterId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("filter"), 0);
}

FGuid AquariaTankSetup::MakeHeaterId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("heater"), 0);
}

FGuid AquariaTankSetup::MakeLightId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("light"), 0);
}

FGuid AquariaTankSetup::MakeAirPumpId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("air_pump"), 0);
}

FGuid AquariaTankSetup::MakeFeederId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("feeder"), 0);
}

double AquariaTankSetup::GetHeatLossWPerK(const FAquariaTankGeometry& Geometry, const FAquariaSimTuning& Tuning)
{
	return FAquariaTankSimulator::GetHeatLossWPerK(Geometry.InteriorWidthCm, Geometry.InteriorDepthCm, Geometry.WaterLevelCm, Tuning);
}

double AquariaTankSetup::GetHeatNeededAtColdestW(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, double SetpointC, const FAquariaSimTuning& Tuning)
{
	const double LossW = GetHeatLossWPerK(Setup.Geometry, Tuning) * (SetpointC - Setup.Room.GetColdestC());
	const double PumpW = FilterModel ? FMath::Max(FilterModel->Spec.PowerW, 0.0) * FMath::Clamp(Tuning.PumpHeatToWaterFraction, 0.0, 1.0) : 0.0;
	const double NeededW = LossW - PumpW;
	return FMath::IsFinite(NeededW) ? FMath::Max(NeededW, 0.0) : 0.0;
}

FAquariaHeaterState AquariaTankSetup::BuildHeater(const FGuid& TankId, const FAquariaTankSetup& Setup)
{
	FAquariaTankState Scratch;
	if (!Setup.HeaterModel)
	{
		return FAquariaHeaterState();
	}
	return FAquariaTankSimulator::InstallHeater(Scratch, Setup.HeaterModel->Spec, MakeHeaterId(TankId), Setup.HeaterSetpointC);
}

TArray<FAquariaLightState> AquariaTankSetup::BuildLights(const FGuid& TankId, const FAquariaTankSetup& Setup)
{
	FAquariaTankState Scratch;
	if (Setup.LightModel)
	{
		FAquariaTankSimulator::InstallLight(Scratch, Setup.LightModel->Spec, MakeLightId(TankId), Setup.LightOnHour, Setup.LightOffHour);
	}
	return Scratch.Lights;
}

TArray<FAquariaAirPumpState> AquariaTankSetup::BuildAirPumps(const FGuid& TankId, const FAquariaTankSetup& Setup)
{
	FAquariaTankState Scratch;
	if (Setup.AirPumpModel)
	{
		FAquariaTankSimulator::InstallAirPump(Scratch, Setup.AirPumpModel->Spec, MakeAirPumpId(TankId), Setup.AirPumpMode);
	}
	return Scratch.AirPumps;
}

TArray<FAquariaFeederState> AquariaTankSetup::BuildFeeders(const FGuid& TankId, const FAquariaTankSetup& Setup)
{
	FAquariaTankState Scratch;
	if (Setup.FeederModel)
	{
		FAquariaTankSimulator::InstallFeeder(Scratch, Setup.FeederModel->Spec, MakeFeederId(TankId), Setup.FeederModel->DefaultFeedingHours,
			Setup.FeederModel->DefaultPortionMg, Setup.bFeederPowered);
	}
	return Scratch.Feeders;
}

FGuid AquariaTankSetup::MakeFishId(const FGuid& TankId, FName SpeciesId, int32 Ordinal)
{
	return AquariaIds::Derive(TankId, FString(TEXT("fish/")) + SpeciesId.ToString(), Ordinal);
}

FGuid AquariaTankSetup::MakeScapeItemId(const FGuid& TankId, FName DefinitionId, int32 Ordinal)
{
	return AquariaIds::Derive(TankId, FString(TEXT("scape/")) + DefinitionId.ToString(), Ordinal);
}

TArray<FAquariaScapeItemState> AquariaTankSetup::BuildScapeItems(const FGuid& TankId, const FAquariaTankSetup& Setup)
{
	using namespace AquariaTankSetupImpl;

	// Ordinals count per definition, so adding an item of one kind keeps the ids of the others.
	TArray<FAquariaScapeItemState> Items;
	TMap<FName, int32> NextOrdinal;
	for (const FAquariaScapePlacement& Placement : Setup.Scape)
	{
		if (!Placement.Item)
		{
			continue;
		}
		const FName DefinitionId = Placement.Item->ItemId;
		int32& Ordinal = NextOrdinal.FindOrAdd(DefinitionId, 0);
		FAquariaScapeItemState Item = ToItemState(MakeScapeItemId(TankId, DefinitionId, Ordinal++), Placement);
		Item.PositionCm.Z = AquariaScapePlacement::GetRestingZ(Setup.Geometry, *Placement.Item, Placement.Scale);
		Item.YawDeg = AquariaScapePlacement::NormalizeYaw(Placement.YawDeg);
		Placement.Item->FillTannins(Item, Setup.InitialTanninFraction);
		Items.Add(Item);
	}
	return Items;
}

FAquariaTankState AquariaTankSetup::BuildInitialState(const FGuid& TankId, const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition& FilterModel, const FAquariaSimTuning* Tuning)
{
	const FAquariaSimTuning DefaultTuning;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(TankId, Setup.Geometry.GetWaterVolumeL(), Setup.TemperatureC, Setup.Ph, Setup.KhDkh);
	Tank.Room = Setup.Room;
	Tank.HeatLossWPerK = GetHeatLossWPerK(Setup.Geometry, Tuning ? *Tuning : DefaultTuning);
	Tank.bHeatersFromSetup = false;
	if (Setup.HeaterModel)
	{
		Tank.Heaters.Add(BuildHeater(TankId, Setup));
	}
	Tank.bLightsFromSetup = false;
	Tank.Lights = BuildLights(TankId, Setup);
	Tank.bAirPumpsFromSetup = false;
	Tank.AirPumps = BuildAirPumps(TankId, Setup);
	Tank.bFeedersFromSetup = false;
	Tank.Feeders = BuildFeeders(TankId, Setup);

	FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, FilterModel.Spec, MakeFilterId(TankId));
	FAquariaTankSimulator::SetBacterialMaturity(Filter, Setup.InitialAobMaturity, Setup.InitialNobMaturity);

	// Ordinals continue across entries of the same species, so ids never repeat.
	TMap<FName, int32> NextOrdinal;
	for (const FAquariaStockingEntry& Entry : Setup.Stocking)
	{
		if (!Entry.Species)
		{
			continue;
		}
		const FName SpeciesId = Entry.Species->SpeciesId;
		if (!Tank.FindSpecies(SpeciesId))
		{
			Tank.Species.Add(Entry.Species->MakeTankSpecies());
		}
		int32& Ordinal = NextOrdinal.FindOrAdd(SpeciesId, 0);
		for (int32 Count = 0; Count < Entry.Count; ++Count)
		{
			FAquariaTankSimulator::AddFish(Tank, MakeFishId(TankId, SpeciesId, Ordinal++), SpeciesId, Entry.Species->Sim.AdultBodyMassG, Setup.InitialHunger);
		}
	}
	Tank.ScapeItems = BuildScapeItems(TankId, Setup);
	const TMap<FName, FAquariaPlantSpec> PlantSpecs = Setup.ScapeCatalog ? Setup.ScapeCatalog->GetPlantSpecs() : TMap<FName, FAquariaPlantSpec>();
	for (const FAquariaScapeItemState& Item : Tank.ScapeItems)
	{
		if (const FAquariaPlantSpec* Spec = PlantSpecs.Find(Item.DefinitionId))
		{
			FAquariaTankSimulator::AddPlant(Tank, Item.ItemId, *Spec, Item.Scale, Setup.InitialPlantFullness);
		}
	}
	return Tank;
}
