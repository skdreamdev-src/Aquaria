#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "Tank/AquariaTankGeometry.h"
#include "Tank/AquariaTankSetup.h"
#include "Tests/AutomationCommon.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

/**
 * Shared fixtures for Aquaria (presentation module) tests. Definitions made here are transient
 * and independent of the imported content, so these tests do not change when content is tuned;
 * the Aquaria.Content tests check the real content.
 */
namespace AquariaTest
{
	inline constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/**
	 * Golden files (M30): files written by older builds of the game (Scripts/MakeGoldenFiles.ps1),
	 * in Source/Aquaria/Private/Tests/Fixtures/<Kind>, named <Prefix>_vNN.json. Returns each one's
	 * path by its version. A <Prefix>_v*.json whose version is not digits only, and a second file of
	 * a version (save_v3 and save_v03), are left out and named in OutProblems.
	 */
	inline TMap<int32, FString> FindGoldenFiles(const TCHAR* Kind, const TCHAR* Prefix, TArray<FString>& OutProblems)
	{
		const FString Folder = FPaths::Combine(FPaths::ProjectDir(), TEXT("Source/Aquaria/Private/Tests/Fixtures"), Kind);
		const FString Start = FString(Prefix) + TEXT("_v");
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *FPaths::Combine(Folder, Start + TEXT("*.json")), /*Files*/ true, /*Directories*/ false);
		TMap<int32, FString> Files;
		for (const FString& Name : Names)
		{
			const FString Number = FPaths::GetBaseFilename(Name).RightChop(Start.Len());
			bool bDigits = !Number.IsEmpty() && Number.Len() <= 4;
			for (const TCHAR Char : Number)
			{
				bDigits &= FChar::IsDigit(Char);
			}
			if (!bDigits)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: its version is not a number"), *Name));
				continue;
			}
			const int32 Version = FCString::Atoi(*Number);
			if (const FString* Other = Files.Find(Version))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: a second file of version %d (with %s)"), *Name, Version, *FPaths::GetCleanFilename(*Other)));
				continue;
			}
			Files.Add(Version, FPaths::Combine(Folder, Name));
		}
		Files.KeySort(TLess<int32>());
		return Files;
	}

	/** A JSON path with every list index written [*], as FindLostJson's Allowed paths are. */
	inline FString WildcardJsonIndices(const FString& Path)
	{
		FString Out;
		bool bInIndex = false;
		for (const TCHAR Char : Path)
		{
			if (Char == TEXT('['))
			{
				bInIndex = true;
				Out += TEXT("[*");
			}
			else if (Char == TEXT(']'))
			{
				bInIndex = false;
				Out += Char;
			}
			else if (!bInIndex)
			{
				Out += Char;
			}
		}
		return Out;
	}

	/**
	 * What of Old is not in New as it was, one line each in OutLost: every field of every object in
	 * Old must be in New with the same value (numbers exactly), and every list must be as long, its
	 * items compared in order. New may hold more. A path looks like tanks[1].filters[0].flow_lph;
	 * one in Allowed (list indices written [*]) is not compared, nor anything under it.
	 */
	inline void FindLostJson(const TSharedPtr<FJsonValue>& Old, const TSharedPtr<FJsonValue>& New, const FString& Path, const TSet<FString>& Allowed, TArray<FString>& OutLost)
	{
		if (!Old.IsValid() || Allowed.Contains(WildcardJsonIndices(Path)))
		{
			return;
		}
		const FString Where = Path.IsEmpty() ? FString(TEXT("(the file)")) : Path;
		if (!New.IsValid())
		{
			OutLost.Add(Where + TEXT(": missing"));
			return;
		}
		if (Old->Type != New->Type)
		{
			OutLost.Add(FString::Printf(TEXT("%s: was JSON type %d, is %d"), *Where, static_cast<int32>(Old->Type), static_cast<int32>(New->Type)));
			return;
		}
		switch (Old->Type)
		{
		case EJson::Object:
			// The map's key is an FString or a shared string, as the engine is configured.
			for (const auto& Field : Old->AsObject()->Values)
			{
				const FString Key = *Field.Key;
				FindLostJson(Field.Value, New->AsObject()->TryGetField(Key), Path.IsEmpty() ? Key : Path + TEXT(".") + Key, Allowed, OutLost);
			}
			break;
		case EJson::Array:
		{
			const TArray<TSharedPtr<FJsonValue>>& OldItems = Old->AsArray();
			const TArray<TSharedPtr<FJsonValue>>& NewItems = New->AsArray();
			if (OldItems.Num() != NewItems.Num())
			{
				OutLost.Add(FString::Printf(TEXT("%s: had %d item(s), has %d"), *Where, OldItems.Num(), NewItems.Num()));
				break;
			}
			for (int32 Index = 0; Index < OldItems.Num(); ++Index)
			{
				FindLostJson(OldItems[Index], NewItems[Index], FString::Printf(TEXT("%s[%d]"), *Path, Index), Allowed, OutLost);
			}
			break;
		}
		case EJson::Number:
			if (Old->AsNumber() != New->AsNumber())
			{
				OutLost.Add(FString::Printf(TEXT("%s: was %.17g, is %.17g"), *Where, Old->AsNumber(), New->AsNumber()));
			}
			break;
		case EJson::String:
			if (Old->AsString() != New->AsString())
			{
				OutLost.Add(FString::Printf(TEXT("%s: was \"%s\", is \"%s\""), *Where, *Old->AsString(), *New->AsString()));
			}
			break;
		case EJson::Boolean:
			if (Old->AsBool() != New->AsBool())
			{
				OutLost.Add(FString::Printf(TEXT("%s: was %s, is %s"), *Where, Old->AsBool() ? TEXT("true") : TEXT("false"), New->AsBool() ? TEXT("true") : TEXT("false")));
			}
			break;
		default:
			break;
		}
	}

	/** An objective definition (M19) named Name, asking Spec, with test words. Rooted for the lifetime of the pointer. */
	inline TStrongObjectPtr<UAquariaObjectiveDefinition> MakeObjective(const FAquariaObjectiveSpec& Spec, const TCHAR* Name)
	{
		TStrongObjectPtr<UAquariaObjectiveDefinition> Objective(NewObject<UAquariaObjectiveDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
		Objective->DisplayName = FText::FromString(Name);
		Objective->Description = FText::FromString(FString::Printf(TEXT("What %s asks."), Name));
		Objective->Hint = FText::FromString(FString::Printf(TEXT("How to get %s."), Name));
		Objective->Spec = Spec;
		return Objective;
	}

	/**
	 * Test objectives (M19, placeholder values): a cycled filter (bacteria 80% for 24 h, 60 coins and
	 * 2 reputation), a steady week after it (168 h, 150 coins), a school (health 80% for 24 h, 50
	 * coins) and a reputation of 45 (200 coins). Rooted for the lifetime of the struct.
	 */
	struct FTestObjectives
	{
		TArray<TStrongObjectPtr<UAquariaObjectiveDefinition>> Definitions;
		TStrongObjectPtr<UAquariaObjectiveCatalog> Catalog;

		FTestObjectives()
		{
			FAquariaObjectiveSpec Cycle;
			Cycle.ObjectiveId = TEXT("objective.test.cycle");
			Cycle.Kind = EAquariaObjectiveKind::NitrogenCycle;
			Cycle.MinBioMaturity = 0.8;
			Cycle.HoldHours = 24.0;
			Cycle.RewardCoins = 60;
			Cycle.RewardReputation = 2.0;
			Cycle.RewardLabel = TEXT("Goal: A cycled filter");
			FAquariaObjectiveSpec Steady;
			Steady.ObjectiveId = TEXT("objective.test.steady");
			Steady.Kind = EAquariaObjectiveKind::SteadyWater;
			Steady.HoldHours = 168.0;
			Steady.Requires = { Cycle.ObjectiveId };
			Steady.RewardCoins = 150;
			FAquariaObjectiveSpec School;
			School.ObjectiveId = TEXT("objective.test.school");
			School.Kind = EAquariaObjectiveKind::SchoolKept;
			School.MinHealth = 0.8;
			School.HoldHours = 24.0;
			School.RewardCoins = 50;
			FAquariaObjectiveSpec Renowned;
			Renowned.ObjectiveId = TEXT("objective.test.renowned");
			Renowned.Kind = EAquariaObjectiveKind::Reputation;
			Renowned.MinReputation = 45.0;
			Renowned.RewardCoins = 200;
			Definitions.Add(MakeObjective(Cycle, TEXT("A cycled filter")));
			Definitions.Add(MakeObjective(Steady, TEXT("A steady week")));
			Definitions.Add(MakeObjective(School, TEXT("A happy school")));
			Definitions.Add(MakeObjective(Renowned, TEXT("A trusted keeper")));
			Catalog.Reset(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
			for (const TStrongObjectPtr<UAquariaObjectiveDefinition>& Definition : Definitions)
			{
				Catalog->Objectives.Add(Definition.Get());
			}
		}
	};

	/**
	 * A valid species definition (placeholder values), rooted for the lifetime of the pointer.
	 * Public, like a saved asset, so a tank's copy-paste text can refer to it.
	 */
	inline TStrongObjectPtr<UAquariaSpeciesDefinition> MakeSpecies(FName SpeciesId, double LengthCm, double MassG, double MinHeight, double MaxHeight)
	{
		TStrongObjectPtr<UAquariaSpeciesDefinition> Species(NewObject<UAquariaSpeciesDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Species->SpeciesId = SpeciesId;
		Species->CommonName = FText::FromString(TEXT("Test fish"));
		Species->ScientificName = FText::FromString(TEXT("Testus fishus"));
		Species->Habitat = FText::FromString(TEXT("Test streams."));
		Species->CareNotes = FText::FromString(TEXT("Test notes."));
		Species->AdultLengthCm = LengthCm;
		Species->Sim.AdultBodyMassG = MassG;
		Species->Sim.TemperatureC = FAquariaToleranceRange(22.0, 28.0, 25.0);
		Species->Sim.Ph = FAquariaToleranceRange(6.0, 7.5, 6.8);
		Species->SocialGroupMinimum = 1;
		Species->CruiseSpeedCmPerSec = 5.0;
		Species->MaxSpeedCmPerSec = 14.0;
		Species->TurnRateDegPerSec = 180.0;
		Species->SchoolingWeight = 0.5;
		Species->SwimHeightMinFraction = MinHeight;
		Species->SwimHeightMaxFraction = MaxHeight;
		Species->WanderRadiusCm = 25.0;
		Species->TailBeatHz = 3.0;
		Species->TailSwingDeg = 15.0;
		Species->BodyHeightRatio = 0.3;
		Species->BodyWidthRatio = 0.15;
		return Species;
	}

	/** A valid compact canister (the slice's placeholder values; its pump lasts 2160 h). Public, like MakeSpecies. */
	inline TStrongObjectPtr<UAquariaFilterModelDefinition> MakeFilterModel()
	{
		TStrongObjectPtr<UAquariaFilterModelDefinition> Model(NewObject<UAquariaFilterModelDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Model->DisplayName = FText::FromString(TEXT("Test canister"));
		Model->MaintenanceNotes = FText::FromString(TEXT("Rinse the sponge in tank water."));
		Model->Spec.ModelId = TEXT("filter.test_canister");
		Model->Spec.NominalFlowLph = 700.0;
		Model->Spec.PowerW = 10.0;
		Model->Spec.RatedTankVolumeL = 250.0;
		Model->Spec.PumpLifeHours = 2160.0;

		FAquariaMediaSlotSpec Sponge;
		Sponge.MediaId = TEXT("media.sponge");
		Sponge.Process = EAquariaFilterProcess::Mechanical;
		Sponge.DebrisCapacityMg = 2000.0;
		Sponge.BioCapacityMgNPerDay = 15.0;
		FAquariaMediaSlotSpec Rings;
		Rings.MediaId = TEXT("media.rings");
		Rings.Process = EAquariaFilterProcess::Biological;
		Rings.BioCapacityMgNPerDay = 120.0;
		Model->Spec.MediaSlots = { Sponge, Rings };
		return Model;
	}

	/**
	 * A valid filter of another type (M14), MakeFilterModel's media and the sizes of the slice's
	 * models of that type (Data/filter_models.json): an internal filter (450 L/h, 6 W, a body 7 x 9
	 * x 18 cm), a hang-on-back (600 L/h, 7 W, a box 12 deep, 22 wide, 16 tall) or an air-driven
	 * sponge filter (up to 300 L/h, 1.5 L of water per L of air, no power, a sponge 10 x 10 x 14 cm,
	 * MakeFilterModel's sponge only). Canister gives MakeFilterModel's canister.
	 */
	inline TStrongObjectPtr<UAquariaFilterModelDefinition> MakeFilterModelOfType(EAquariaFilterType Type)
	{
		TStrongObjectPtr<UAquariaFilterModelDefinition> Model = MakeFilterModel();
		Model->FilterType = Type;
		switch (Type)
		{
		case EAquariaFilterType::Internal:
			Model->DisplayName = FText::FromString(TEXT("Test internal filter"));
			Model->Spec.ModelId = TEXT("filter.test_internal");
			Model->Spec.NominalFlowLph = 450.0;
			Model->Spec.PowerW = 6.0;
			Model->Spec.PumpLifeHours = 1440.0;
			Model->Spec.RatedTankVolumeL = 120.0;
			Model->Spec.SurfaceAgitation = 1.2;
			Model->FootprintCm = FVector(7.0, 9.0, 18.0);
			Model->IntakePipeRadiusCm = 1.0;
			Model->OutletPipeRadiusCm = 1.0;
			break;
		case EAquariaFilterType::HangOnBack:
			Model->DisplayName = FText::FromString(TEXT("Test hang-on-back filter"));
			Model->Spec.ModelId = TEXT("filter.test_hang_on_back");
			Model->Spec.NominalFlowLph = 600.0;
			Model->Spec.PowerW = 7.0;
			Model->Spec.PumpLifeHours = 1440.0;
			Model->Spec.RatedTankVolumeL = 200.0;
			Model->Spec.SurfaceAgitation = 2.0;
			Model->FootprintCm = FVector(12.0, 22.0, 16.0);
			Model->IntakePipeRadiusCm = 1.2;
			Model->OutletPipeRadiusCm = 1.0;
			break;
		case EAquariaFilterType::Sponge:
			Model->DisplayName = FText::FromString(TEXT("Test sponge filter"));
			Model->Spec.ModelId = TEXT("filter.test_sponge");
			Model->Spec.NominalFlowLph = 300.0;
			Model->Spec.PowerW = 0.0;
			Model->Spec.RatedTankVolumeL = 100.0;
			Model->Spec.SurfaceAgitation = 0.5;
			Model->Spec.AirLiftWaterPerAir = 1.5;
			Model->Spec.PumpLifeHours = 0.0;
			Model->Spec.MediaSlots.SetNum(1);
			Model->FootprintCm = FVector(10.0, 10.0, 14.0);
			Model->IntakePipeRadiusCm = 1.0;
			Model->OutletPipeRadiusCm = 1.0;
			break;
		default:
			break;
		}
		return Model;
	}

	/** A valid filter medium definition with Spec, rooted for the lifetime of the pointer. */
	inline TStrongObjectPtr<UAquariaFilterMediaDefinition> MakeMedium(const FAquariaMediaSlotSpec& Spec)
	{
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Medium(NewObject<UAquariaFilterMediaDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Medium->DisplayName = FText::FromString(Spec.MediaId.ToString().RightChop(6).Replace(TEXT("_"), TEXT(" ")));
		Medium->Description = FText::FromString(TEXT("A test medium."));
		Medium->CareNotes = FText::FromString(TEXT("Replace it when it is used up."));
		Medium->Spec = Spec;
		return Medium;
	}

	/** A chemical medium spec: activated carbon (dissolved organics) or zeolite (ammonia, capacity in mg N). */
	inline FAquariaMediaSlotSpec MakeChemicalSpec(FName MediaId, EAquariaChemicalTarget Target, double Capacity, double Efficiency = 0.5)
	{
		FAquariaMediaSlotSpec Spec;
		Spec.MediaId = MediaId;
		Spec.Process = EAquariaFilterProcess::Chemical;
		Spec.CaptureEfficiency = 0.0;
		Spec.ChemicalTarget = Target;
		Spec.ChemicalCapacity = Capacity;
		Spec.ChemicalEfficiency = Efficiency;
		return Spec;
	}

	/** MakeFilterModel's canister with a third slot of activated carbon (2000 mg, half per pass). */
	inline TStrongObjectPtr<UAquariaFilterModelDefinition> MakeFilterModelWithCarbon()
	{
		TStrongObjectPtr<UAquariaFilterModelDefinition> Model = MakeFilterModel();
		Model->Spec.MediaSlots.Add(MakeChemicalSpec(TEXT("media.carbon"), EAquariaChemicalTarget::DissolvedOrganics, 2000.0));
		return Model;
	}

	/**
	 * The test filters' media (MakeFilterModel's sponge and rings, MakeFilterModelWithCarbon's carbon),
	 * fine floss and zeolite to swap in, and a catalog of all five.
	 */
	struct FTestMedia
	{
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Sponge;
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Floss;
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Rings;
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Carbon;
		TStrongObjectPtr<UAquariaFilterMediaDefinition> Zeolite;
		TStrongObjectPtr<UAquariaFilterMediaCatalog> Catalog;

		FTestMedia()
		{
			const TArray<FAquariaMediaSlotSpec> Slots = MakeFilterModelWithCarbon()->Spec.MediaSlots;
			Sponge = MakeMedium(Slots[0]);
			Rings = MakeMedium(Slots[1]);
			Carbon = MakeMedium(Slots[2]);
			FAquariaMediaSlotSpec FlossSpec = Slots[0];
			FlossSpec.MediaId = TEXT("media.floss");
			FlossSpec.CaptureEfficiency = 0.9;
			FlossSpec.DebrisCapacityMg = 800.0;
			FlossSpec.BioCapacityMgNPerDay = 0.0;
			Floss = MakeMedium(FlossSpec);
			Zeolite = MakeMedium(MakeChemicalSpec(TEXT("media.zeolite"), EAquariaChemicalTarget::Ammonia, 300.0));
			Catalog.Reset(NewObject<UAquariaFilterMediaCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Media = { Sponge.Get(), Floss.Get(), Rings.Get(), Carbon.Get(), Zeolite.Get() };
		}
	};

	/** A valid heater definition (placeholder values: dial 18..32 degC, 0.5 degC band, 1440 h life), rooted for the lifetime of the pointer. Public, like MakeSpecies. */
	inline TStrongObjectPtr<UAquariaHeaterDefinition> MakeHeater(FName ModelId, double PowerW, double LengthCm, double DiameterCm, double MinTankVolumeL, double MaxTankVolumeL)
	{
		TStrongObjectPtr<UAquariaHeaterDefinition> Heater(NewObject<UAquariaHeaterDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Heater->Spec.ModelId = ModelId;
		Heater->Spec.PowerW = PowerW;
		Heater->Spec.LifeHours = 1440.0;
		Heater->DisplayName = FText::FromString(FString::Printf(TEXT("Test heater %g W"), PowerW));
		Heater->Description = FText::FromString(TEXT("A test heater."));
		Heater->CareNotes = FText::FromString(TEXT("Test notes."));
		Heater->MinTankVolumeL = MinTankVolumeL;
		Heater->MaxTankVolumeL = MaxTankVolumeL;
		Heater->LengthCm = LengthCm;
		Heater->DiameterCm = DiameterCm;
		return Heater;
	}

	/** A valid light definition (timer 10:00-20:00), rooted for the lifetime of the pointer. */
	inline TStrongObjectPtr<UAquariaLightDefinition> MakeLight(FName ModelId, double Intensity, double PowerW, double LengthCm, double MinTankVolumeL, double MaxTankVolumeL)
	{
		TStrongObjectPtr<UAquariaLightDefinition> Light(NewObject<UAquariaLightDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Light->Spec.ModelId = ModelId;
		Light->Spec.Intensity = Intensity;
		Light->Spec.PowerW = PowerW;
		Light->DisplayName = FText::FromString(FString::Printf(TEXT("Test light %g"), Intensity));
		Light->Description = FText::FromString(TEXT("A test light."));
		Light->CareNotes = FText::FromString(TEXT("Test notes."));
		Light->MinTankVolumeL = MinTankVolumeL;
		Light->MaxTankVolumeL = MaxTankVolumeL;
		Light->LengthCm = LengthCm;
		return Light;
	}

	/** A valid air pump definition (comes set to Off; 1440 h life), rooted for the lifetime of the pointer. */
	inline TStrongObjectPtr<UAquariaAirPumpDefinition> MakeAirPump(FName ModelId, double AirflowLph, double PowerW, double StoneLengthCm, double MinTankVolumeL, double MaxTankVolumeL)
	{
		TStrongObjectPtr<UAquariaAirPumpDefinition> Pump(NewObject<UAquariaAirPumpDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Pump->Spec.ModelId = ModelId;
		Pump->Spec.AirflowLph = AirflowLph;
		Pump->Spec.PowerW = PowerW;
		Pump->Spec.LifeHours = 1440.0;
		Pump->DisplayName = FText::FromString(FString::Printf(TEXT("Test air pump %g L/h"), AirflowLph));
		Pump->Description = FText::FromString(TEXT("A test air pump."));
		Pump->CareNotes = FText::FromString(TEXT("Test notes."));
		Pump->MinTankVolumeL = MinTankVolumeL;
		Pump->MaxTankVolumeL = MaxTankVolumeL;
		Pump->StoneLengthCm = StoneLengthCm;
		return Pump;
	}

	/**
	 * A valid automatic feeder definition (M15; its drum lasts 120 feedings; feeds at 11:00 and 18:00 when installed from a
	 * setup), rooted for the lifetime of the pointer. Its name: "Test feeder <hopper in g> g".
	 */
	inline TStrongObjectPtr<UAquariaFeederDefinition> MakeFeeder(FName ModelId, double HopperMg, double MinPortionMg, double MaxPortionMg, int32 MaxFeedings, double PortionMg,
		double DrumDiameterCm, double DrumLengthCm, double MinTankVolumeL, double MaxTankVolumeL)
	{
		TStrongObjectPtr<UAquariaFeederDefinition> Feeder(NewObject<UAquariaFeederDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Feeder->Spec.ModelId = ModelId;
		Feeder->Spec.HopperCapacityMg = HopperMg;
		Feeder->Spec.MinPortionMg = MinPortionMg;
		Feeder->Spec.MaxPortionMg = MaxPortionMg;
		Feeder->Spec.MaxFeedingsPerDay = MaxFeedings;
		Feeder->Spec.LifeFeedings = 120;
		Feeder->DefaultFeedingHours = { 11.0, 18.0 };
		Feeder->DefaultPortionMg = PortionMg;
		Feeder->DrumDiameterCm = DrumDiameterCm;
		Feeder->DrumLengthCm = DrumLengthCm;
		Feeder->DisplayName = FText::FromString(FString::Printf(TEXT("Test feeder %g g"), HopperMg / 1000.0));
		Feeder->Description = FText::FromString(TEXT("A test feeder."));
		Feeder->CareNotes = FText::FromString(TEXT("Test notes."));
		Feeder->MinTankVolumeL = MinTankVolumeL;
		Feeder->MaxTankVolumeL = MaxTankVolumeL;
		return Feeder;
	}

	/**
	 * Test equipment of the slice's sizes (Data/equipment.json): heaters of 50, 100, 200 and 300 W
	 * (20 to 35 cm long), lights of brightness 0.6, 1 and 1.6 (90 to 110 cm), air pumps of 60 and
	 * 150 L/h (stones of 4 and 8 cm), feeders of 10 and 30 g (drums 5 x 9 and 7 x 12 cm), and a
	 * catalog of them all. Large, Planted, Medium air pump and Compact feeder have the slice's
	 * sizes, so FSliceSwimSpace can rebuild the startup tank's obstacles.
	 */
	struct FTestEquipment
	{
		TStrongObjectPtr<UAquariaHeaterDefinition> Small = MakeHeater(TEXT("heater.test_50w"), 50.0, 20.0, 2.2, 20.0, 60.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Medium = MakeHeater(TEXT("heater.test_100w"), 100.0, 25.0, 2.5, 50.0, 150.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Large = MakeHeater(TEXT("heater.test_200w"), 200.0, 30.0, 2.5, 120.0, 300.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Long = MakeHeater(TEXT("heater.test_300w"), 300.0, 35.0, 2.8, 200.0, 500.0);
		TStrongObjectPtr<UAquariaLightDefinition> BasicLight = MakeLight(TEXT("light.test_basic"), 0.6, 12.0, 90.0, 40.0, 300.0);
		TStrongObjectPtr<UAquariaLightDefinition> PlantedLight = MakeLight(TEXT("light.test_planted"), 1.0, 20.0, 100.0, 60.0, 400.0);
		TStrongObjectPtr<UAquariaLightDefinition> HighLight = MakeLight(TEXT("light.test_high"), 1.6, 36.0, 110.0, 100.0, 500.0);
		TStrongObjectPtr<UAquariaAirPumpDefinition> SmallAirPump = MakeAirPump(TEXT("air_pump.test_small"), 60.0, 2.0, 4.0, 20.0, 150.0);
		TStrongObjectPtr<UAquariaAirPumpDefinition> MediumAirPump = MakeAirPump(TEXT("air_pump.test_medium"), 150.0, 4.0, 8.0, 80.0, 400.0);
		TStrongObjectPtr<UAquariaFeederDefinition> CompactFeeder = MakeFeeder(TEXT("feeder.test_compact"), 10000.0, 50.0, 600.0, 4, 300.0, 5.0, 9.0, 20.0, 300.0);
		TStrongObjectPtr<UAquariaFeederDefinition> LargeFeeder = MakeFeeder(TEXT("feeder.test_large"), 30000.0, 100.0, 1500.0, 6, 600.0, 7.0, 12.0, 100.0, 600.0);
		TStrongObjectPtr<UAquariaEquipmentCatalog> Catalog;

		FTestEquipment()
		{
			Catalog.Reset(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Equipment = { Small.Get(), Medium.Get(), Large.Get(), Long.Get(), BasicLight.Get(), PlantedLight.Get(), HighLight.Get(), SmallAirPump.Get(), MediumAirPump.Get(),
				CompactFeeder.Get(), LargeFeeder.Get() };
		}
	};

	/** A valid aquascape item definition, rooted for the lifetime of the pointer. Public, like MakeSpecies. */
	inline TStrongObjectPtr<UAquariaScapeItemDefinition> MakeScapeItem(FName ItemId, EAquariaScapeCategory Category, EAquariaScapeShape Shape, const FVector& BaseSizeCm,
		double SinkFraction, EAquariaPlantZone Zone = EAquariaPlantZone::None, double MinScale = 0.5, double MaxScale = 2.5)
	{
		TStrongObjectPtr<UAquariaScapeItemDefinition> Item(NewObject<UAquariaScapeItemDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Item->ItemId = ItemId;
		Item->DisplayName = FText::FromString(ItemId.ToString().RightChop(6).Replace(TEXT("_"), TEXT(" ")));
		Item->Description = FText::FromString(TEXT("A test item."));
		Item->Category = Category;
		Item->PlantZone = Zone;
		Item->Shape = Shape;
		Item->BaseSizeCm = BaseSizeCm;
		Item->SinkFraction = SinkFraction;
		Item->MinScale = MinScale;
		Item->MaxScale = MaxScale;
		return Item;
	}

	/**
	 * Test aquascape items and a catalog of all of them. Each has the shape, size and sink of one of
	 * the slice's items (Data/scape_items.json: river stone, slate slab, branch driftwood, Java fern,
	 * Vallisneria, dwarf carpet), so FSliceSwimSpace can rebuild the startup tank's obstacles; their
	 * names, scale ranges and colours are the tests' own.
	 */
	struct FTestScape
	{
		/** A rounded stone, 10 x 10 x 8.5 cm, a quarter in the substrate (the slice's river stone). */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Stone = MakeScapeItem(TEXT("scape.test_stone"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Rounded, FVector(10.0, 10.0, 8.5), 0.25);
		/** A flat slab, 16 deep, 24 wide, 4 tall. */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Slab = MakeScapeItem(TEXT("scape.test_slab"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Block, FVector(16.0, 24.0, 4.0), 0.25);
		/** A branch lying along its width: 6 thick, 30 long. */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Branch = MakeScapeItem(TEXT("scape.test_branch"), EAquariaScapeCategory::Driftwood, EAquariaScapeShape::Lying, FVector(6.0, 30.0, 6.0), 0.2);
		/** A bushy plant: a cone 12 across, 15 tall. */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Fern = MakeScapeItem(TEXT("scape.test_fern"), EAquariaScapeCategory::Plant, EAquariaScapeShape::Cone, FVector(12.0, 12.0, 15.0), 0.0, EAquariaPlantZone::Midground);
		/** A tall stem: 4 across, 30 tall. */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Grass = MakeScapeItem(TEXT("scape.test_grass"), EAquariaScapeCategory::Plant, EAquariaScapeShape::Upright, FVector(4.0, 4.0, 30.0), 0.1, EAquariaPlantZone::Background, 0.5, 2.0);
		/** A low carpet: 20 x 20, 2 tall. */
		TStrongObjectPtr<UAquariaScapeItemDefinition> Carpet = MakeScapeItem(TEXT("scape.test_carpet"), EAquariaScapeCategory::Plant, EAquariaScapeShape::Block, FVector(20.0, 20.0, 2.0), 0.0, EAquariaPlantZone::Foreground);
		TStrongObjectPtr<UAquariaScapeCatalog> Catalog;
		/** The test filters' media, so setups made from this fixture can swap them (MakeSetup assigns the catalog). */
		FTestMedia Media;
		/** The test equipment (MakeSetup installs the Large heater, the planted light, the medium air pump and the compact feeder, and assigns the catalog). */
		FTestEquipment Equipment;
		/**
		 * An empty objective catalog (M19; MakeSetup assigns it): tanks made from this fixture offer
		 * no objectives, so rewards never move the coins other tests count. Objective tests give
		 * their tank a catalog of their own (FTestObjectives).
		 */
		TStrongObjectPtr<UAquariaObjectiveCatalog> NoObjectives;

		FTestScape()
		{
			Catalog.Reset(NewObject<UAquariaScapeCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Items = { Stone.Get(), Slab.Get(), Branch.Get(), Fern.Get(), Grass.Get(), Carpet.Get() };
			NoObjectives.Reset(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		}

		/** An item state of Definition at (X, Y), resting on the slice tank's substrate. */
		FAquariaScapeItemState MakeItem(const UAquariaScapeItemDefinition& Definition, double X, double Y, double Scale = 1.0, double YawDeg = 0.0, const FGuid& ItemId = FGuid::NewGuid()) const
		{
			FAquariaScapeItemState Item;
			Item.ItemId = ItemId;
			Item.DefinitionId = Definition.ItemId;
			Item.PositionCm = FVector(X, Y, AquariaScapePlacement::GetRestingZ(FAquariaTankGeometry(), Definition, Scale));
			Item.YawDeg = YawDeg;
			Item.Scale = Scale;
			return Item;
		}
	};

	/**
	 * The slice tank's water (tank-local cm) with its aquascape, filter pipes and heater, what its fish
	 * swim in. The water, the pipes and the heater come from the game's own code (the default geometry
	 * is the slice's, the test canister has the slice's pipe sizes and the large test heater the slice
	 * heater's size); the aquascape is the slice's
	 * (items, positions, turns and scales from Data/tank_setup.json, in its order) and its obstacles
	 * come from the placement rules. Aquaria.Content.StartupMapHasConfiguredTank checks all of it
	 * against the startup tank, which the import builds from Data/tank_setup.json, scape_items.json,
	 * filter_models.json and equipment.json.
	 */
	struct FSliceSwimSpace
	{
		FBox Water = FAquariaTankGeometry().GetWaterBox();
		TArray<FAquariaSwimObstacle> Obstacles;

		FSliceSwimSpace()
		{
			const FTestScape Scape;
			struct FEntry
			{
				const UAquariaScapeItemDefinition* Item;
				double X;
				double Y;
				double YawDeg;
				double Scale;
			};
			const FEntry Entries[] = {
				{ Scape.Stone.Get(), 6.0, -22.0, 0.0, 2.2 },
				{ Scape.Stone.Get(), -5.0, -5.0, 0.0, 1.4 },
				{ Scape.Stone.Get(), -13.0, -31.0, 0.0, 0.9 },
				{ Scape.Branch.Get(), 3.0, 28.0, 20.0, 1.5 },
				{ Scape.Slab.Get(), -15.0, 9.0, 10.0, 0.6 },
				{ Scape.Grass.Get(), 19.0, -45.0, 0.0, 1.3 },
				{ Scape.Grass.Get(), 17.0, -39.0, 0.0, 1.1 },
				{ Scape.Grass.Get(), 19.0, -33.0, 0.0, 1.3 },
				{ Scape.Grass.Get(), 19.0, 0.0, 0.0, 1.2 },
				{ Scape.Grass.Get(), 18.0, 30.0, 0.0, 1.3 },
				{ Scape.Grass.Get(), 19.0, 37.0, 0.0, 1.1 },
				{ Scape.Grass.Get(), 17.0, 44.0, 0.0, 1.3 },
				{ Scape.Fern.Get(), -8.0, 24.0, 0.0, 1.0 },
				{ Scape.Fern.Get(), 12.0, -4.0, 30.0, 1.1 },
				{ Scape.Fern.Get(), -8.0, -45.0, 15.0, 0.9 },
				{ Scape.Carpet.Get(), -15.0, -51.0, 0.0, 0.7 },
				{ Scape.Carpet.Get(), -16.0, 46.0, 0.0, 0.6 },
			};
			for (const FEntry& Entry : Entries)
			{
				AquariaScapePlacement::AppendObstacles(*Entry.Item, Scape.MakeItem(*Entry.Item, Entry.X, Entry.Y, Entry.Scale, Entry.YawDeg), Obstacles);
			}
			Obstacles.Append(UAquariaFilterComponent::ComputeLayout(FAquariaTankGeometry(), MakeFilterModel().Get()).Obstacles);
			Obstacles.Append(AquariaHeaterLayout::Compute(FAquariaTankGeometry(), Scape.Equipment.Large.Get()).Obstacles);
			Obstacles.Append(AquariaAirPumpLayout::Compute(FAquariaTankGeometry(), Scape.Equipment.MediumAirPump.Get()).Obstacles);
		}
	};

	/**
	 * The slice geometry with two species (6 + 2 fish), the test catalog, one stone (scale 1.6 at
	 * (5, -30)), the slice's room (21 degC, +/- 2), the large test heater set to 25 degC, the
	 * planted test light on 10:00-20:00, the medium test air pump and the compact test feeder
	 * (11:00 and 18:00, 300 mg, its hopper full), both switched off (as the slice's).
	 */
	inline FAquariaTankSetup MakeSetup(UAquariaSpeciesDefinition* SmallFish, UAquariaSpeciesDefinition* LargeFish, const FTestScape& Scape)
	{
		FAquariaTankSetup Setup;
		Setup.Room.MeanTemperatureC = 21.0;
		Setup.Room.DailySwingC = 2.0;
		Setup.Room.WarmestHour = 16.0;
		Setup.HeaterModel = Scape.Equipment.Large.Get();
		Setup.HeaterSetpointC = 25.0;
		Setup.EquipmentCatalog = Scape.Equipment.Catalog.Get();
		Setup.LightModel = Scape.Equipment.PlantedLight.Get();
		Setup.LightOnHour = 10.0;
		Setup.LightOffHour = 20.0;
		Setup.AirPumpModel = Scape.Equipment.MediumAirPump.Get();
		Setup.AirPumpMode = EAquariaAirPumpMode::Off;
		Setup.FeederModel = Scape.Equipment.CompactFeeder.Get();
		Setup.bFeederPowered = false;
		Setup.Stocking.Add({ SmallFish, 6 });
		Setup.Stocking.Add({ LargeFish, 2 });
		Setup.ScapeCatalog = Scape.Catalog.Get();
		Setup.MediaCatalog = Scape.Media.Catalog.Get();
		Setup.ObjectiveCatalog = Scape.NoObjectives.Get();
		FAquariaScapePlacement Stone;
		Stone.Item = Scape.Stone.Get();
		Stone.PositionCm = FVector2D(5.0, -30.0);
		Stone.Scale = 1.6;
		Setup.Scape.Add(Stone);
		return Setup;
	}

	/**
	 * A manually ticked game world (with the project's game mode) for one test. Begin() creates it
	 * and begins play; End() ends play, destroys it, collects garbage and checks that nothing
	 * still references it. The destructor also tears it down if a test returns early.
	 */
	struct FWorld
	{
		FTestWorldWrapper Wrapper;
		bool bAlive = false;

		FWorld() = default;
		FWorld(const FWorld&) = delete;
		FWorld& operator=(const FWorld&) = delete;
		~FWorld()
		{
			if (bAlive)
			{
				Wrapper.DestroyTestWorld(true);
			}
		}

		bool Begin(FAutomationTestBase& Test, EWorldType::Type WorldType = EWorldType::Game)
		{
			bAlive = Wrapper.CreateTestWorld(WorldType);
			if (!bAlive || (WorldType == EWorldType::Game && !Wrapper.BeginPlayInTestWorld()))
			{
				Wrapper.ForwardErrorMessages(&Test);
				return false;
			}
			return true;
		}

		UWorld* Get() const { return Wrapper.GetTestWorld(); }

		/** Ticks Seconds of real time in frames of Dt. */
		void Tick(double Seconds, double Dt = 1.0 / 60.0)
		{
			const int32 Frames = FMath::Max(1, FMath::RoundToInt32(Seconds / Dt));
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Wrapper.TickTestWorld(static_cast<float>(Dt));
			}
		}

		void End(FAutomationTestBase& Test)
		{
			if (bAlive)
			{
				bAlive = false;
				Wrapper.DestroyTestWorld(true);
				Wrapper.ForwardErrorMessages(&Test);
			}
		}
	};
}

#endif // WITH_DEV_AUTOMATION_TESTS
