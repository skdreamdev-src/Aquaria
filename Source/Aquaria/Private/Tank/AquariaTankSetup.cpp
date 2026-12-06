#include "Tank/AquariaTankSetup.h"

#include "AquariaCarbonate.h"
#include "AquariaSimIds.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"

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
		if (UAquariaFilterComponent::HasLayout(FilterModel))
		{
			UAquariaFilterComponent::CheckCanisterSize(*FilterModel, OutErrors);
			UAquariaFilterComponent::CheckFitsStand(Geometry, *FilterModel, OutErrors);
			UAquariaFilterComponent::CheckPipesFit(Geometry, *FilterModel, OutErrors);
		}
		else
		{
			OutWarnings.Add(FString::Printf(TEXT("Filter %s is a %s filter; this build draws only canister filters, so it is simulated but not shown."),
				*FilterModel->GetName(), *UEnum::GetDisplayValueAsText(FilterModel->FilterType).ToString()));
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
	if (!Setup.EquipmentCatalog)
	{
		OutWarnings.Add(TEXT("No equipment catalog (EquipmentCatalog) is assigned, so the heater cannot be swapped."));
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
