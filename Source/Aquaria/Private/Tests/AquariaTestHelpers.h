#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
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

	/** A valid compact canister (the slice's placeholder values). Public, like MakeSpecies. */
	inline TStrongObjectPtr<UAquariaFilterModelDefinition> MakeFilterModel()
	{
		TStrongObjectPtr<UAquariaFilterModelDefinition> Model(NewObject<UAquariaFilterModelDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Model->DisplayName = FText::FromString(TEXT("Test canister"));
		Model->MaintenanceNotes = FText::FromString(TEXT("Rinse the sponge in tank water."));
		Model->Spec.ModelId = TEXT("filter.test_canister");
		Model->Spec.NominalFlowLph = 700.0;
		Model->Spec.PowerW = 10.0;
		Model->Spec.RatedTankVolumeL = 250.0;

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

	/** A valid heater definition (placeholder values: dial 18..32 degC, 0.5 degC band), rooted for the lifetime of the pointer. Public, like MakeSpecies. */
	inline TStrongObjectPtr<UAquariaHeaterDefinition> MakeHeater(FName ModelId, double PowerW, double LengthCm, double DiameterCm, double MinTankVolumeL, double MaxTankVolumeL)
	{
		TStrongObjectPtr<UAquariaHeaterDefinition> Heater(NewObject<UAquariaHeaterDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Heater->Spec.ModelId = ModelId;
		Heater->Spec.PowerW = PowerW;
		Heater->DisplayName = FText::FromString(FString::Printf(TEXT("Test heater %g W"), PowerW));
		Heater->Description = FText::FromString(TEXT("A test heater."));
		Heater->CareNotes = FText::FromString(TEXT("Test notes."));
		Heater->MinTankVolumeL = MinTankVolumeL;
		Heater->MaxTankVolumeL = MaxTankVolumeL;
		Heater->LengthCm = LengthCm;
		Heater->DiameterCm = DiameterCm;
		return Heater;
	}

	/**
	 * Test heaters of the slice's sizes (Data/equipment.json: 50, 100, 200 and 300 W, 20 to 35 cm
	 * long) and a catalog of all four. Large has the slice heater's size, so FSliceSwimSpace can
	 * rebuild the startup tank's obstacles.
	 */
	struct FTestEquipment
	{
		TStrongObjectPtr<UAquariaHeaterDefinition> Small = MakeHeater(TEXT("heater.test_50w"), 50.0, 20.0, 2.2, 20.0, 60.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Medium = MakeHeater(TEXT("heater.test_100w"), 100.0, 25.0, 2.5, 50.0, 150.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Large = MakeHeater(TEXT("heater.test_200w"), 200.0, 30.0, 2.5, 120.0, 300.0);
		TStrongObjectPtr<UAquariaHeaterDefinition> Long = MakeHeater(TEXT("heater.test_300w"), 300.0, 35.0, 2.8, 200.0, 500.0);
		TStrongObjectPtr<UAquariaEquipmentCatalog> Catalog;

		FTestEquipment()
		{
			Catalog.Reset(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Equipment = { Small.Get(), Medium.Get(), Large.Get(), Long.Get() };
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
		/** The test heaters (MakeSetup installs Large and assigns the catalog). */
		FTestEquipment Equipment;

		FTestScape()
		{
			Catalog.Reset(NewObject<UAquariaScapeCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Items = { Stone.Get(), Slab.Get(), Branch.Get(), Fern.Get(), Grass.Get(), Carpet.Get() };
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
		}
	};

	/**
	 * The slice geometry with two species (6 + 2 fish), the test catalog, one stone (scale 1.6 at
	 * (5, -30)), the slice's room (21 degC, +/- 2) and the large test heater set to 25 degC.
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
		Setup.Stocking.Add({ SmallFish, 6 });
		Setup.Stocking.Add({ LargeFish, 2 });
		Setup.ScapeCatalog = Scape.Catalog.Get();
		Setup.MediaCatalog = Scape.Media.Catalog.Get();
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
