#include "Tank/AquariaTankSetup.h"

#include "AquariaSimIds.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Tank/AquariaFilterComponent.h"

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
}

bool AquariaTankSetup::Validate(const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition* FilterModel, TArray<FString>& OutErrors, TArray<FString>& OutWarnings)
{
	using namespace AquariaTankSetupImpl;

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
	if (!IsWithin(Setup.InitialAobMaturity, 0.0, 1.0) || !IsWithin(Setup.InitialNobMaturity, 0.0, 1.0))
	{
		OutErrors.Add(TEXT("Initial bacterial maturities must be within 0..1."));
	}
	if (!IsWithin(Setup.InitialHunger, 0.0, 1.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InitialHunger must be within 0..1 (is %g)."), Setup.InitialHunger));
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

	// Rocks stay inside the glass and under the water, and clear of the filter's pipes in the water
	// (the same capsules the fish swim around; the drawn rock is a little flatter than its sphere).
	const FBox Interior = Geometry.GetInteriorBox();
	const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel);
	for (int32 Index = 0; Index < Setup.Rocks.Num(); ++Index)
	{
		const FAquariaRockPlacement& Rock = Setup.Rocks[Index];
		if (Rock.CenterCm.ContainsNaN() || !IsWithin(Rock.RadiusCm, 1.0, 50.0))
		{
			OutErrors.Add(FString::Printf(TEXT("Rock %d needs a finite centre and a radius within 1..50 cm."), Index));
			continue;
		}
		const bool bInsideGlass = Rock.CenterCm.X - Rock.RadiusCm >= Interior.Min.X && Rock.CenterCm.X + Rock.RadiusCm <= Interior.Max.X
			&& Rock.CenterCm.Y - Rock.RadiusCm >= Interior.Min.Y && Rock.CenterCm.Y + Rock.RadiusCm <= Interior.Max.Y
			&& Rock.CenterCm.Z - Rock.RadiusCm >= Interior.Min.Z && Rock.CenterCm.Z + Rock.RadiusCm <= Geometry.WaterLevelCm;
		if (!bInsideGlass)
		{
			OutErrors.Add(FString::Printf(TEXT("Rock %d (centre %s, radius %g cm) pokes through the glass or out of the water."), Index, *Rock.CenterCm.ToString(), Rock.RadiusCm));
			continue;
		}
		bool bHitsIntake = false;
		bool bHitsReturn = false;
		for (int32 ObstacleIndex = 0; ObstacleIndex < FilterLayout.Obstacles.Num(); ++ObstacleIndex)
		{
			if (FAquariaFishSchoolSim::DistanceToObstacle(FilterLayout.Obstacles[ObstacleIndex], Rock.CenterCm) < Rock.RadiusCm)
			{
				const bool bIntake = FilterLayout.ObstacleGroups.IsValidIndex(ObstacleIndex) && FilterLayout.ObstacleGroups[ObstacleIndex] == EAquariaFilterPartGroup::Intake;
				(bIntake ? bHitsIntake : bHitsReturn) = true;
			}
		}
		if (bHitsIntake || bHitsReturn)
		{
			const TCHAR* Parts = bHitsIntake && bHitsReturn ? TEXT("intake and return pipes")
				: bHitsIntake ? TEXT("intake pipe (back right)") : TEXT("return pipe and nozzle (back left)");
			OutErrors.Add(FString::Printf(TEXT("Rock %d (centre %s, radius %g cm) is in the way of the filter's %s."), Index, *Rock.CenterCm.ToString(), Rock.RadiusCm, Parts));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

FGuid AquariaTankSetup::MakeFilterId(const FGuid& TankId)
{
	return AquariaIds::Derive(TankId, TEXT("filter"), 0);
}

FGuid AquariaTankSetup::MakeFishId(const FGuid& TankId, FName SpeciesId, int32 Ordinal)
{
	return AquariaIds::Derive(TankId, FString(TEXT("fish/")) + SpeciesId.ToString(), Ordinal);
}

FAquariaTankState AquariaTankSetup::BuildInitialState(const FGuid& TankId, const FAquariaTankSetup& Setup, const UAquariaFilterModelDefinition& FilterModel)
{
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(TankId, Setup.Geometry.GetWaterVolumeL(), Setup.TemperatureC, Setup.Ph);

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
		int32& Ordinal = NextOrdinal.FindOrAdd(SpeciesId, 0);
		for (int32 Count = 0; Count < Entry.Count; ++Count)
		{
			FAquariaTankSimulator::AddFish(Tank, MakeFishId(TankId, SpeciesId, Ordinal++), SpeciesId, Entry.Species->Sim.AdultBodyMassG, Setup.InitialHunger);
		}
	}
	return Tank;
}
