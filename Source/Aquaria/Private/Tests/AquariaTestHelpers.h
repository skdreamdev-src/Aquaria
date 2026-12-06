#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Tank/AquariaFilterComponent.h"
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

	/**
	 * The slice tank's water (tank-local cm) with its rocks and filter pipes, what its fish swim
	 * in. The water and the pipes come from the game's own code (the default geometry is the
	 * slice's, and the test canister has the slice's pipe sizes) and the rocks are the slice's.
	 * Aquaria.Content.StartupMapHasConfiguredTank checks all of it against the startup tank, which
	 * the import builds from Data/tank_setup.json and Data/filter_models.json.
	 */
	struct FSliceSwimSpace
	{
		FBox Water = FAquariaTankGeometry().GetWaterBox();
		TArray<FAquariaSwimObstacle> Obstacles;

		FSliceSwimSpace()
		{
			auto Sphere = [this](const FVector& Center, double Radius) { Obstacles.Add({ Center, Center, Radius }); };
			Sphere(FVector(8.0, -32.0, 10.0), 10.0);
			Sphere(FVector(10.0, 30.0, 8.0), 8.0);
			Sphere(FVector(-6.0, 8.0, 6.0), 5.0);
			Obstacles.Append(UAquariaFilterComponent::ComputeLayout(FAquariaTankGeometry(), MakeFilterModel().Get()).Obstacles);
		}
	};

	/** The slice geometry with two species (6 + 2 fish) and one rock. */
	inline FAquariaTankSetup MakeSetup(UAquariaSpeciesDefinition* SmallFish, UAquariaSpeciesDefinition* LargeFish)
	{
		FAquariaTankSetup Setup;
		Setup.Stocking.Add({ SmallFish, 6 });
		Setup.Stocking.Add({ LargeFish, 2 });
		Setup.Rocks.Add({ FVector(5.0, -30.0, 10.0), 8.0 });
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
