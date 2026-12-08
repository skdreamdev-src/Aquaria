// M2 world tests: the slice running in a real, manually ticked game world. The simulation
// subsystem's ownership and clock rules, a tank's start / feed / stop cycle, what happens with a
// missing filter or a duplicated tank id, tank identity (also through the editor's own copy, cut,
// paste, duplicate, undo and saves, across editor worlds and streaming sublevels), the camera
// pawn's framing and moves, the player controller's key bindings and debug HUD plumbing, and
// saving and loading the world (M4). Content comes from transient definitions.

#include "AquariaTestHelpers.h"
#include "GeneralProjectSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCarbonate.h"
#include "AquariaEconomy.h"
#include "AquariaSimUnits.h"
#include "AquariaStocking.h"
#include "AquariaWaterGuidance.h"
#include "AquariaTankState.h"
#include "AquariaTankSimulator.h"
#include "Camera/AquariaCameraPawn.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/ChildActorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/AquariaGameMode.h"
#include "Core/AquariaPlayerController.h"
#include "Diagnostics/AquariaSoak.h"
#include "Dom/JsonObject.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "Fish/AquariaFishBodyPlan.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "InputAction.h"
#include "Materials/Material.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/DataValidation.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Save/AquariaSaveCodec.h"
#include "Save/AquariaSaveStorage.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Scape/AquariaConstructionComponent.h"
#include "Settings/AquariaSettingsSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaHUD.h"
#include "Audio/AquariaSynthComponent.h"
#include "Components/DecalComponent.h"
#include "Effects/AquariaCaustics.h"
#include "Effects/AquariaSand.h"
#include "Engine/Texture2D.h"
#include "Tank/AquariaEquipmentLook.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "Effects/AquariaWaterEffectsComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "UI/AquariaPriceView.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"
#include <limits>

#if WITH_EDITOR
#include "ComponentReregisterContext.h"
#include "DiffUtils.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "EditorLevelUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Misc/PackagePath.h"
#include "Misc/Paths.h"
#include "PackageTools.h"
#include "Tank/AquariaTankIdentity.h"
#include "Templates/GuardValueAccessors.h"
#include "UObject/Package.h"
#include "UObject/PackageReload.h"
#include "UObject/UObjectGlobals.h"
#include "UnrealEdGlobals.h"
#endif

namespace AquariaWorldTests
{
	/** Moves a tank's water effects on by Seconds, as its ticks would (M27): the tests' worlds do not tick. */
	void AdvanceEffects(const AAquariaTankActor* Tank, double Seconds)
	{
		UAquariaWaterEffectsComponent* Effects = Tank ? Tank->GetWaterEffects() : nullptr;
		for (double Done = 0.0; Effects && Done < Seconds - 1e-9; Done += AquariaWaterMotion::MaxAdvanceSeconds)
		{
			Effects->Advance(AquariaWaterMotion::MaxAdvanceSeconds);
		}
	}

	/** Transient content for one test: two species and a filter model. */
	struct FContent
	{
		TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
		TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
		TStrongObjectPtr<UAquariaFilterModelDefinition> Filter = AquariaTest::MakeFilterModel();
		AquariaTest::FTestScape Scape;
	};

	bool ContainsText(const TArray<FString>& Messages, const TCHAR* Fragment)
	{
		return Messages.ContainsByPredicate([Fragment](const FString& Message) { return Message.Contains(Fragment); });
	}

	bool LinesContain(const TArray<FAquariaDebugLine>& Lines, const FString& Fragment)
	{
		return Lines.ContainsByPredicate([&Fragment](const FAquariaDebugLine& Line) { return Line.Text.Contains(Fragment); });
	}

	UAquariaSimulationSubsystem* GetSimulation(const UWorld* World)
	{
		return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	}

	/**
	 * Spawns a tank with the test content. Play has begun, so the tank starts at once. A valid
	 * ForcedTankId replaces the generated id before the tank starts (as a copy made outside the
	 * editor would).
	 */
	AAquariaTankActor* SpawnTank(FAutomationTestBase& Test, UWorld* World, const FContent& Content, const FTransform& Transform, bool bWithFilter = true, const FGuid& ForcedTankId = FGuid(),
		TSubclassOf<AAquariaTankActor> Class = nullptr)
	{
		AAquariaTankActor* Tank = World->SpawnActorDeferred<AAquariaTankActor>(Class ? Class.Get() : AAquariaTankActor::StaticClass(), Transform);
		if (!Test.TestNotNull(TEXT("The tank spawns"), Tank))
		{
			return nullptr;
		}
		Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
		Tank->GetFilter()->FilterModel = bWithFilter ? Content.Filter.Get() : nullptr;
		if (ForcedTankId.IsValid())
		{
			const FStructProperty* Property = FindFProperty<FStructProperty>(AAquariaTankActor::StaticClass(), TEXT("TankId"));
			if (Test.TestNotNull(TEXT("The tank has a TankId property"), Property))
			{
				*Property->ContainerPtrToValuePtr<FGuid>(Tank) = ForcedTankId;
			}
		}
		Tank->FinishSpawning(Transform);
		return Tank;
	}

	/** Sets the saved id directly, as importing pasted actor text does before PostEditImport. */
	void SetTankIdAsImportWould(FAutomationTestBase& Test, AAquariaTankActor& Tank, const FGuid& Id)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(AAquariaTankActor::StaticClass(), TEXT("TankId"));
		if (Test.TestNotNull(TEXT("The tank has a TankId property"), Property))
		{
			*Property->ContainerPtrToValuePtr<FGuid>(&Tank) = Id;
		}
	}

	/** The world's simulation as save text, with a fixed save time so two captures compare. */
	FString SimulationText(const UAquariaSimulationSubsystem& Simulation)
	{
		FAquariaSaveData Data = Simulation.CaptureSaveData();
		Data.SavedAtUtc = FDateTime(2000, 1, 1);
		return AquariaSaveCodec::ToJsonString(Data);
	}

	TSet<FGuid> FishIdsOf(const AAquariaTankActor& Tank)
	{
		TSet<FGuid> Ids;
		if (const FAquariaTankState* State = Tank.GetSimulationState())
		{
			for (const FAquariaFishState& Fish : State->Fish)
			{
				Ids.Add(Fish.FishId);
			}
		}
		return Ids;
	}
}

// ---------------------------------------------------------------------------------------------
// Simulation subsystem

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSubsystemWorldTypesTest, "Aquaria.World.SimulationSubsystemWorldTypes", AquariaTest::Flags)

bool FAquariaSubsystemWorldTypesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Game worlds simulate"), UAquariaSimulationSubsystem::SupportsWorldType(EWorldType::Game));
	TestTrue(TEXT("Play-in-editor worlds simulate"), UAquariaSimulationSubsystem::SupportsWorldType(EWorldType::PIE));
	for (const EWorldType::Type Other : { EWorldType::None, EWorldType::Editor, EWorldType::EditorPreview, EWorldType::GamePreview, EWorldType::GameRPC, EWorldType::Inactive })
	{
		TestFalse(FString::Printf(TEXT("World type %d does not simulate"), static_cast<int32>(Other)), UAquariaSimulationSubsystem::SupportsWorldType(Other));
	}

	{
		AquariaTest::FWorld Game;
		if (Game.Begin(*this))
		{
			TestNotNull(TEXT("A game world gets the subsystem"), AquariaWorldTests::GetSimulation(Game.Get()));
		}
		Game.End(*this);
	}
	{
		AquariaTest::FWorld Inactive;
		if (Inactive.Begin(*this, EWorldType::Inactive))
		{
			TestNull(TEXT("An inactive world gets no subsystem"), AquariaWorldTests::GetSimulation(Inactive.Get()));
		}
		Inactive.End(*this);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSubsystemOwnershipTest, "Aquaria.World.SimulationOwnershipAndClock", AquariaTest::Flags)

bool FAquariaSubsystemOwnershipTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AddExpectedMessagePlain(TEXT("AcquireTank needs a valid tank id and an owner"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("is already used by"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is not a positive amount"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("Ignored invalid simulation time scale"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	// Feeding, a water change and a media cleaning of an unknown tank.
	AddExpectedMessagePlain(TEXT("is not registered"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);
	AddExpectedMessagePlain(TEXT("is not a fraction within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("not found in tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	if (!TestNotNull(TEXT("The game world has the simulation subsystem"), Simulation))
	{
		World.End(*this);
		return false;
	}

	const FContent Content;
	const FAquariaTankSetup Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
	const FGuid Id(0x10, 0x20, 0x30, 0x40);
	int32 Built = 0;
	auto Make = [&]()
	{
		++Built;
		return AquariaTankSetup::BuildInitialState(Id, Setup, *Content.Filter);
	};
	TStrongObjectPtr<UObject> OwnerA(NewObject<UAquariaSpeciesDefinition>(GetTransientPackage()));
	TStrongObjectPtr<UObject> OwnerB(NewObject<UAquariaSpeciesDefinition>(GetTransientPackage()));

	TestNull(TEXT("An invalid tank id is refused"), Simulation->AcquireTank(FGuid(), OwnerA.Get(), Make));
	TestNull(TEXT("A missing owner is refused"), Simulation->AcquireTank(Id, nullptr, Make));
	TestNotNull(TEXT("The first owner gets a new state"), Simulation->AcquireTank(Id, OwnerA.Get(), Make));
	TestNotNull(TEXT("The same owner can acquire again"), Simulation->AcquireTank(Id, OwnerA.Get(), Make));
	TestEqual(TEXT("The starting state was built once"), Built, 1);
	TestNull(TEXT("A second owner of the same id is refused"), Simulation->AcquireTank(Id, OwnerB.Get(), Make));
	TestFalse(TEXT("Only the owner can release a tank"), Simulation->ReleaseTank(Id, OwnerB.Get(), true));
	TestTrue(TEXT("The owner releases the tank, keeping its state"), Simulation->ReleaseTank(Id, OwnerA.Get(), false));
	if (TestNotNull(TEXT("A released tank keeps its state"), Simulation->FindTank(Id)))
	{
		const double ReleasedAt = Simulation->FindTank(Id)->SimTimeSeconds;
		Simulation->RunSteps(2);
		TestEqual(TEXT("A released tank keeps simulating (two 60 s steps)"), Simulation->FindTank(Id)->SimTimeSeconds, ReleasedAt + 120.0, 1e-9);
	}
	TestNotNull(TEXT("A new owner takes over the existing state"), Simulation->AcquireTank(Id, OwnerB.Get(), Make));
	TestEqual(TEXT("Taking over does not rebuild the state"), Built, 1);
	TestTrue(TEXT("The new owner is recorded"), Simulation->FindTankOwner(Id) == OwnerB.Get());

	// An owner that disappears without releasing (e.g. garbage-collected) does not block the id.
	OwnerB.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestNotNull(TEXT("After its owner is gone, another owner can take the tank"), Simulation->AcquireTank(Id, OwnerA.Get(), Make));
	TestEqual(TEXT("Still the same state"), Built, 1);

	// Feeding.
	int32 FedEvents = 0;
	FAquariaFeedResult Broadcast;
	const FDelegateHandle FedHandle = Simulation->OnTankFed.AddLambda([&FedEvents, &Broadcast](const FGuid&, const FAquariaFeedResult& Result)
	{
		++FedEvents;
		Broadcast = Result;
	});
	FAquariaFeedResult Result;
	TestFalse(TEXT("Feeding nothing is refused"), Simulation->FeedTank(Id, 0.0, Result));
	TestFalse(TEXT("Feeding a non-number is refused"), Simulation->FeedTank(Id, std::numeric_limits<double>::quiet_NaN(), Result));
	TestFalse(TEXT("Feeding an unknown tank is refused"), Simulation->FeedTank(FGuid(9, 9, 9, 9), 50.0, Result));
	TestEqual(TEXT("Refused feedings broadcast nothing"), FedEvents, 0);
	TestTrue(TEXT("Feeding a registered tank works"), Simulation->FeedTank(Id, 50.0, Result));
	TestEqual(TEXT("One feeding, one broadcast"), FedEvents, 1);
	TestEqual(TEXT("The broadcast carries the feeding"), Broadcast.FoodMg, 50.0, 1e-12);
	TestEqual(TEXT("Food is either eaten or left over"), Result.EatenMg + Result.UneatenMg, 50.0, 1e-9);
	Simulation->OnTankFed.Remove(FedHandle);

	// Maintenance: water changes and media cleaning change the tank now and broadcast OnTankChanged.
	{
		int32 ChangedEvents = 0;
		const FDelegateHandle ChangedHandle = Simulation->OnTankChanged.AddLambda([&ChangedEvents, Id](const FGuid& ChangedId) { ChangedEvents += ChangedId == Id ? 1 : 0; });
		const double SolidsBefore = Simulation->FindTank(Id)->Water.GetSuspendedSolidsMg();
		TestTrue(TEXT("The leftover food clouds the water"), SolidsBefore > 0.0);
		TestFalse(TEXT("A water change of nothing is refused"), Simulation->ChangeWater(Id, 0.0));
		TestFalse(TEXT("A water change of more than everything is refused"), Simulation->ChangeWater(Id, 1.5));
		TestFalse(TEXT("A water change of an unknown tank is refused"), Simulation->ChangeWater(FGuid(9, 9, 9, 9), 0.5));
		TestEqual(TEXT("Refused water changes broadcast nothing"), ChangedEvents, 0);
		TestTrue(TEXT("A half water change works"), Simulation->ChangeWater(Id, 0.5));
		TestEqual(TEXT("...and broadcasts once"), ChangedEvents, 1);
		TestEqual(TEXT("...removing half of the particles"), Simulation->FindTank(Id)->Water.GetSuspendedSolidsMg(), 0.5 * SolidsBefore, 1e-9);

		const FAquariaFilterState& WorldFilter = Simulation->FindTank(Id)->Filters[0];
		const FGuid WorldFilterId = WorldFilter.FilterId;
		const FGuid WorldSlotId = WorldFilter.MediaSlots[0].SlotId;
		TestFalse(TEXT("Cleaning media of an unknown tank is refused"), Simulation->CleanFilterMedia(FGuid(9, 9, 9, 9), WorldFilterId, WorldSlotId, EAquariaMediaCleaning::Replace));
		TestFalse(TEXT("Cleaning an unknown medium is refused"), Simulation->CleanFilterMedia(Id, WorldFilterId, FGuid(9, 9, 9, 9), EAquariaMediaCleaning::Replace));
		TestEqual(TEXT("Refused cleanings broadcast nothing"), ChangedEvents, 1);
		TestTrue(TEXT("Replacing a medium works"), Simulation->CleanFilterMedia(Id, WorldFilterId, WorldSlotId, EAquariaMediaCleaning::Replace));
		TestEqual(TEXT("...and broadcasts once"), ChangedEvents, 2);
		const FAquariaMediaSlotState& Replaced = Simulation->FindTank(Id)->Filters[0].MediaSlots[0];
		TestTrue(TEXT("New media hold no debris and no bacteria"), Replaced.GetDebrisMg() == 0.0 && Replaced.AobMaturity == 0.0 && Replaced.NobMaturity == 0.0);
		Simulation->OnTankChanged.Remove(ChangedHandle);
	}

	// Clock: pause and speed belong to the simulation.
	int32 ClockEvents = 0;
	const FDelegateHandle ClockHandle = Simulation->OnClockChanged.AddLambda([&ClockEvents]() { ++ClockEvents; });
	Simulation->SetTimeScale(std::numeric_limits<double>::quiet_NaN());
	Simulation->SetTimeScale(-5.0);
	TestEqual(TEXT("Invalid speeds are ignored"), Simulation->GetTimeScale(), 60.0, 0.0);
	Simulation->SetTimeScale(600.0);
	Simulation->SetTimeScale(600.0);
	TestEqual(TEXT("Only real speed changes are broadcast"), ClockEvents, 1);
	Simulation->SetPaused(true);
	Simulation->SetPaused(true);
	TestEqual(TEXT("Pausing is broadcast once"), ClockEvents, 2);

	const double PausedAt = Simulation->FindTank(Id)->SimTimeSeconds;
	TestEqual(TEXT("No steps run while paused"), Simulation->AdvanceRealTime(1.0), 0);
	TestEqual(TEXT("Paused time does not pass"), Simulation->FindTank(Id)->SimTimeSeconds, PausedAt, 0.0);
	Simulation->RunSteps(3);
	TestEqual(TEXT("Explicit steps run even while paused (debug fast-forward)"), Simulation->FindTank(Id)->SimTimeSeconds, PausedAt + 180.0, 1e-9);
	Simulation->SetPaused(false);
	TestEqual(TEXT("Resuming is broadcast"), ClockEvents, 3);
	TestEqual(TEXT("At 600x, a tenth of a second is one 60 s step"), Simulation->AdvanceRealTime(0.1), 1);
	Simulation->OnClockChanged.Remove(ClockHandle);

	TestTrue(TEXT("Releasing with removal deletes the state"), Simulation->ReleaseTank(Id, OwnerA.Get(), true) && !Simulation->FindTank(Id));
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Tank actor

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankLifecycleTest, "Aquaria.World.TankRunsFeedsAndStops", AquariaTest::Flags)

bool FAquariaTankLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* Tank = Simulation ? SpawnTank(*this, World.Get(), Content, FTransform(FRotator(0.0, 30.0, 0.0), FVector(100.0, 200.0, 81.0))) : nullptr;
	if (!Tank)
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetTankId();

	TestTrue(TEXT("The tank has an id"), TankId.IsValid());
	TestTrue(TEXT("The tank runs in the simulation"), Tank->IsRunningInSimulation());
	TestEqual(TEXT("It runs under its own id"), Tank->GetActiveTankId(), TankId);
	TestEqual(TEXT("No configuration errors"), Tank->GetConfigurationErrors().Num(), 0);
	TestEqual(TEXT("No configuration warnings"), Tank->GetConfigurationWarnings().Num(), 0);
	TestTrue(TEXT("The subsystem records the tank as the owner of its state"), Simulation->FindTankOwner(TankId) == Tank);
	if (const FAquariaTankState* State = Tank->GetSimulationState())
	{
		TestEqual(TEXT("Water volume comes from the geometry"), State->Water.VolumeL, 226.8, 1e-9);
		TestEqual(TEXT("Every stocked fish is simulated"), State->Fish.Num(), 8);
		TestEqual(TEXT("The filter is installed"), State->Filters.Num(), 1);
	}
	else
	{
		AddError(TEXT("The running tank has no simulation state."));
	}

	UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	TestTrue(TEXT("The fish school runs"), School->IsRunning());
	TestEqual(TEXT("Every simulated fish swims"), School->GetSchool().GetFish().Num(), 8);
	if (TestEqual(TEXT("Both species are drawn"), School->GetSpeciesCount(), 2))
	{
		TestEqual(TEXT("Small fish: 6 bodies"), School->GetBodyInstances(0)->GetInstanceCount(), 6);
		TestEqual(TEXT("Small fish: 6 tails"), School->GetTailInstances(0)->GetInstanceCount(), 6);
		TestEqual(TEXT("Large fish: 2 bodies"), School->GetBodyInstances(1)->GetInstanceCount(), 2);
		TestEqual(TEXT("Large fish: 2 tails"), School->GetTailInstances(1)->GetInstanceCount(), 2);
	}

	// Every drawn part has a real material: none falls back to the engine's default (world grid).
	const UMaterial* DefaultMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	TArray<UPrimitiveComponent*> Primitives;
	Tank->GetComponents(Primitives);
	int32 SlotsChecked = 0;
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		for (int32 Index = 0; Index < Primitive->GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Material = Primitive->GetMaterial(Index);
			++SlotsChecked;
			if (!Material || Material->GetMaterial() == DefaultMaterial)
			{
				AddError(FString::Printf(TEXT("%s material slot %d uses %s."), *Primitive->GetName(), Index, *GetNameSafe(Material)));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("Materials were checked on the tank, filter and fish (%d components, %d slots)"), Primitives.Num(), SlotsChecked), Primitives.Num() >= 14 && SlotsChecked >= 14);

	// Time passes at the clock's rate (60 game seconds per real second by default), and fish move.
	TArray<FVector> StartPositions;
	for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
	{
		StartPositions.Add(Fish.Position);
	}
	World.Tick(3.0);
	if (const FAquariaTankState* State = Tank->GetSimulationState())
	{
		TestTrue(FString::Printf(TEXT("Three real seconds simulate about three game minutes (%.0f s)"), State->SimTimeSeconds), State->SimTimeSeconds >= 120.0 && State->SimTimeSeconds <= 240.0);
	}
	int32 Moved = 0;
	for (int32 Index = 0; Index < StartPositions.Num() && Index < School->GetSchool().GetFish().Num(); ++Index)
	{
		Moved += FVector::Dist(StartPositions[Index], School->GetSchool().GetFish()[Index].Position) > 1.0 ? 1 : 0;
	}
	TestEqual(TEXT("Every fish swims"), Moved, 8);
	TestEqual(TEXT("With no food, the pellet instances are never rewritten"), School->GetPelletInstanceUpdates(), int64(0));

	// Feeding: the simulation decides, the school shows it.
	int32 FedEvents = 0;
	FAquariaFeedResult Feeding;
	const FDelegateHandle FedHandle = Simulation->OnTankFed.AddLambda([&FedEvents, &Feeding](const FGuid&, const FAquariaFeedResult& Result)
	{
		++FedEvents;
		Feeding = Result;
	});
	const double Portion = Tank->GetFeedPortionMg();
	TestEqual(TEXT("A portion is a quarter of the fish's daily ration (at least 10 mg)"), Portion, FMath::Max(0.25 * Simulation->GetDailyRationMg(TankId), 10.0), 1e-9);
	TestTrue(TEXT("Feeding a running tank works"), Tank->Feed());
	TestEqual(TEXT("The feeding is broadcast once"), FedEvents, 1);
	TestEqual(TEXT("The whole portion is added"), Feeding.FoodMg, Portion, 1e-9);
	const int32 Pellets = School->GetSchool().GetPellets().Num();
	const int32 ExpectedPellets = FMath::Clamp(FMath::CeilToInt32(Portion / School->FoodMgPerPellet), 1, School->GetSchool().GetSettings().MaxPellets);
	TestEqual(TEXT("The portion is shown as pellets (5 mg each)"), Pellets, ExpectedPellets);
	TestEqual(TEXT("No pellet waits in the queue"), School->GetSchool().GetQueuedPelletCount(), 0);
	Simulation->OnTankFed.Remove(FedHandle);

	// The eaten share (rounded) is shown as meal pellets and the rest as waste. Each fish owns
	// (chases) the pellets of its own meal: its share of the eaten pellets, rounded down or up
	// (the tank's first feeding, so no rounding is carried over yet). Worked out here from the
	// feeding, not with MakeFeedingPellets.
	const int32 EatenPellets = FMath::Clamp(FMath::RoundToInt32(ExpectedPellets * Feeding.EatenMg / Feeding.FoodMg), 0, ExpectedPellets);
	double MealsMg = 0.0;
	for (const FAquariaFishMeal& Meal : Feeding.Meals)
	{
		MealsMg += Meal.EatenMg;
	}
	TestTrue(TEXT("Hungry fish eat part of the first feeding"), EatenPellets > 0 && MealsMg > 0.0);
	int32 MealPelletsInTank = 0;
	for (const FAquariaFishSchoolSim::FPellet& Pellet : School->GetSchool().GetPellets())
	{
		MealPelletsInTank += Pellet.bMeal ? 1 : 0;
	}
	TestEqual(TEXT("The eaten share is shown as meal pellets"), MealPelletsInTank, EatenPellets);
	int32 OwnedPellets = 0;
	for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
	{
		OwnedPellets += Fish.OwnedPellets;
	}
	TestEqual(TEXT("Every meal pellet has an owner"), OwnedPellets, EatenPellets);
	for (const FAquariaFishMeal& Meal : Feeding.Meals)
	{
		const int32 FishIndex = School->GetSchool().FindFishIndex(Meal.FishId);
		if (TestTrue(TEXT("Every fish that ate swims in the school"), FishIndex != INDEX_NONE) && MealsMg > 0.0)
		{
			const double Exact = EatenPellets * Meal.EatenMg / MealsMg;
			const int32 Floor = FMath::FloorToInt32(Exact + 1e-9);
			const int32 Owned = School->GetSchool().GetFish()[FishIndex].OwnedPellets;
			TestTrue(FString::Printf(TEXT("A fish that ate %.2f mg owns its share of the pellets (%d for a share of %.3f)"), Meal.EatenMg, Owned, Exact), Owned >= Floor && Owned <= Floor + 1);
		}
	}

	World.Tick(60.0);
	const FAquariaFishSchoolSim::FStats& Stats = School->GetSchool().GetStats();
	TestTrue(FString::Printf(TEXT("Hungry fish eat pellets (%lld eaten, %lld eaten unseen, %lld expired)"), Stats.PelletsEaten, Stats.PelletsEatenUnseen, Stats.PelletsExpired),
		Stats.PelletsEaten > 0);
	TestEqual(TEXT("A minute later every pellet is eaten or gone"), School->GetSchool().GetPellets().Num(), 0);
	TestEqual(TEXT("Fish never needed recovery from invalid values"), Stats.InvalidStateRecoveries, static_cast<int64>(0));
	const int64 InstanceUpdates = School->GetPelletInstanceUpdates();
	World.Tick(1.0);
	TestEqual(TEXT("Once the food is gone, the pellet instances are left alone"), School->GetPelletInstanceUpdates(), InstanceUpdates);

	// Feedings in one frame until there are more pellets than the tank shows at once (MaxPellets):
	// the rest wait in the queue and drop as room frees up. Every pellet is still shown and
	// accounted for: meal pellets are eaten (by their fish, or unseen), waste pellets fade. The
	// expected counts follow the documented rule (ceil(food / pellet size) pellets, at most
	// MaxPellets; the eaten share rounded, with the rounding carried from each feeding to the
	// next, starting with the first feeding above), not MakeFeedingPellets.
	const int32 MaxPellets = School->GetSchool().GetSettings().MaxPellets;
	const int32 FeedingsInOneFrame = MaxPellets / FMath::Max(ExpectedPellets, 1) + 1;
	TArray<FAquariaFeedResult> Feedings;
	const FDelegateHandle BurstHandle = Simulation->OnTankFed.AddLambda([&Feedings, TankId](const FGuid& FedTankId, const FAquariaFeedResult& Result)
	{
		if (FedTankId == TankId)
		{
			Feedings.Add(Result);
		}
	});
	const FAquariaFishSchoolSim::FStats Before = School->GetSchool().GetStats();
	for (int32 Index = 0; Index < FeedingsInOneFrame; ++Index)
	{
		TestTrue(TEXT("Feeding again in the same frame works"), Tank->Feed());
	}
	Simulation->OnTankFed.Remove(BurstHandle);
	int64 MealPellets = 0;
	int64 WastePellets = 0;
	// What the first feeding's rounding left owed (fish ate it, so its eaten pellets were all shown).
	double EatenCredit = ExpectedPellets * FMath::Clamp(Feeding.EatenMg / Feeding.FoodMg, 0.0, 1.0) - EatenPellets;
	for (const FAquariaFeedResult& Result : Feedings)
	{
		const int32 Total = FMath::Clamp(FMath::CeilToInt32(Result.FoodMg / School->FoodMgPerPellet), 1, MaxPellets);
		double ResultMealsMg = 0.0;
		for (const FAquariaFishMeal& Meal : Result.Meals)
		{
			ResultMealsMg += Meal.EatenMg;
		}
		// Eaten food is shown as meal pellets only if some fish ate; otherwise the carry stays.
		const double Owed = Total * FMath::Clamp(Result.EatenMg / Result.FoodMg, 0.0, 1.0) + EatenCredit;
		const int32 Rounded = FMath::Clamp(FMath::RoundToInt32(Owed), 0, Total);
		const bool bAnyoneAte = ResultMealsMg > 0.0;
		const int32 Eaten = bAnyoneAte ? Rounded : 0;
		EatenCredit = bAnyoneAte ? Owed - Rounded : EatenCredit;
		MealPellets += Eaten;
		WastePellets += Total - Eaten;
	}
	TestEqual(TEXT("Each feeding is broadcast"), Feedings.Num(), FeedingsInOneFrame);
	TestTrue(FString::Printf(TEXT("The feedings are more pellets than the tank shows at once (%lld of %d)"), MealPellets + WastePellets, MaxPellets), MealPellets + WastePellets > MaxPellets);
	TestTrue(TEXT("The pellets beyond the tank's limit wait in the queue"), School->GetSchool().GetQueuedPelletCount() > 0);
	int32 MostInTank = School->GetSchool().GetPellets().Num();
	for (int32 Second = 0; Second < 240 && (School->GetSchool().GetPellets().Num() > 0 || School->GetSchool().GetQueuedPelletCount() > 0); ++Second)
	{
		World.Tick(1.0);
		MostInTank = FMath::Max(MostInTank, School->GetSchool().GetPellets().Num());
	}
	TestTrue(FString::Printf(TEXT("The tank never holds more than MaxPellets pellets (most %d)"), MostInTank), MostInTank <= MaxPellets);
	const FAquariaFishSchoolSim::FStats& After = School->GetSchool().GetStats();
	TestEqual(TEXT("Every pellet of the feedings entered the tank"), After.PelletsDropped - Before.PelletsDropped, MealPellets + WastePellets);
	TestEqual(TEXT("Every meal pellet was eaten"), (After.PelletsEaten + After.PelletsEatenUnseen) - (Before.PelletsEaten + Before.PelletsEatenUnseen), MealPellets);
	TestEqual(TEXT("Every waste pellet faded"), (After.PelletsExpired + After.PelletsRecycled) - (Before.PelletsExpired + Before.PelletsRecycled), WastePellets);
	TestEqual(TEXT("No pellet was skipped"), After.PelletsSkipped - Before.PelletsSkipped, int64(0));
	TestEqual(TEXT("All the food is gone in the end"), School->GetSchool().GetPellets().Num() + School->GetSchool().GetQueuedPelletCount(), 0);
	AddInfo(FString::Printf(TEXT("%d feedings in one frame: %lld meal and %lld waste pellets (at most %d in the tank at once); %lld eaten in view, %lld eaten unseen, %lld waste pushed out by meal pellets"),
		FeedingsInOneFrame, MealPellets, WastePellets, MostInTank, After.PelletsEaten - Before.PelletsEaten, After.PelletsEatenUnseen - Before.PelletsEatenUnseen, After.PelletsRecycled - Before.PelletsRecycled));

	Tank->Destroy();
	TestNull(TEXT("Destroying the tank removes its state"), Simulation->FindTank(TankId));
	TestEqual(TEXT("No tanks remain"), Simulation->GetTankCount(), 0);
	World.End(*this);
	return true;
}

// A running school carries each fish's pellet rounding from one feeding to the next, and the
// rounding of how many pellets were eaten; a restart forgets both. Eight equally fed fish share
// 4 meal pellets a feeding: half a pellet each.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSchoolRoundingTest, "Aquaria.World.SchoolCarriesPelletRounding", AquariaTest::Flags)

bool FAquariaSchoolRoundingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	const FContent Content;
	AActor* Holder = World.Get()->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("The holder actor spawns"), Holder))
	{
		return false;
	}
	UAquariaFishSchoolComponent* School = NewObject<UAquariaFishSchoolComponent>(Holder, TEXT("School"));
	Holder->SetRootComponent(School);
	School->RegisterComponent();

	FAquariaFishSchoolSetup Setup;
	Setup.SwimBounds = FBox(FVector(-20.0, -50.0, 5.0), FVector(20.0, 50.0, 45.0));
	Setup.FoodArea = Setup.SwimBounds;
	Setup.Species.Add(Content.Small.Get());
	Setup.Seed = 11;
	TArray<FGuid> FishIds;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		FishIds.Add(FGuid(Index + 1, 0, 0, 12));
		Setup.Fish.Emplace(FishIds.Last(), 0);
	}
	// 40 mg is 8 pellets; half of it is eaten, so 4 meal pellets for 8 equal meals.
	FAquariaFeedResult Feeding;
	Feeding.FoodMg = 40.0;
	Feeding.EatenMg = 20.0;
	Feeding.UneatenMg = 20.0;
	for (const FGuid& FishId : FishIds)
	{
		FAquariaFishMeal& Meal = Feeding.Meals.AddDefaulted_GetRef();
		Meal.FishId = FishId;
		Meal.EatenMg = 2.5;
	}
	// The meal pellets each fish owns; nothing is eaten because the world does not tick.
	auto OwnedAre = [&School, &FishIds](std::initializer_list<int32> Expected, FString& OutOwned)
	{
		TArray<int32> Counts;
		for (const FGuid& FishId : FishIds)
		{
			const int32 FishIndex = School->GetSchool().FindFishIndex(FishId);
			Counts.Add(FishIndex != INDEX_NONE ? School->GetSchool().GetFish()[FishIndex].OwnedPellets : -1);
		}
		OutOwned = FString::JoinBy(Counts, TEXT(" "), [](int32 Count) { return FString::FromInt(Count); });
		return Counts == TArray<int32>(Expected);
	};
	const FVector DropPoint(0.0, 0.0, 44.0);
	FString Owned;

	School->StartSchool(Setup);
	TestEqual(TEXT("All eight fish swim"), School->GetSchool().GetFish().Num(), 8);
	School->ShowFeeding(Feeding, DropPoint);
	bool bAsExpected = OwnedAre({ 1, 1, 1, 1, 0, 0, 0, 0 }, Owned);
	TestTrue(FString::Printf(TEXT("A fresh school breaks the ties by order: the first four fish get a pellet (%s)"), *Owned), bAsExpected);

	// A restart forgets the rounding, so the first four fish win the ties again.
	School->StopSchool();
	School->StartSchool(Setup);
	School->ShowFeeding(Feeding, DropPoint);
	bAsExpected = OwnedAre({ 1, 1, 1, 1, 0, 0, 0, 0 }, Owned);
	TestTrue(FString::Printf(TEXT("After a restart the first four fish get a pellet again (%s)"), *Owned), bAsExpected);

	// The next feeding goes to the other four, so each fish has had one pellet.
	School->ShowFeeding(Feeding, DropPoint);
	bAsExpected = OwnedAre({ 1, 1, 1, 1, 1, 1, 1, 1 }, Owned);
	TestTrue(FString::Printf(TEXT("The second feeding goes to the other four fish (%s)"), *Owned), bAsExpected);

	// The eaten count's rounding carries over too. The fish eat a third of a pellet's worth of
	// each 8-pellet feeding: the first shows no meal pellet, the second shows one (so fish that
	// eat a little at every feeding are still seen eating). A restart forgets the carry.
	FAquariaFeedResult Nibble;
	Nibble.FoodMg = 40.0;
	Nibble.EatenMg = 5.0 / 3.0;
	Nibble.UneatenMg = Nibble.FoodMg - Nibble.EatenMg;
	for (const FGuid& FishId : FishIds)
	{
		FAquariaFishMeal& Meal = Nibble.Meals.AddDefaulted_GetRef();
		Meal.FishId = FishId;
		Meal.EatenMg = Nibble.EatenMg / FishIds.Num();
	}
	auto MealPelletsOwned = [&School]()
	{
		int32 Total = 0;
		for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
		{
			Total += Fish.OwnedPellets;
		}
		return Total;
	};
	for (int32 Start = 0; Start < 2; ++Start)
	{
		School->StopSchool();
		School->StartSchool(Setup);
		School->ShowFeeding(Nibble, DropPoint);
		TestEqual(FString::Printf(TEXT("Start %d: a third of a pellet eaten shows no meal pellet yet"), Start + 1), MealPelletsOwned(), 0);
		School->ShowFeeding(Nibble, DropPoint);
		TestEqual(FString::Printf(TEXT("Start %d: two thirds eaten over two feedings show one meal pellet"), Start + 1), MealPelletsOwned(), 1);
	}

	School->StopSchool();
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankWithoutFilterTest, "Aquaria.World.TankWithoutFilterDoesNotRun", AquariaTest::Flags)

bool FAquariaTankWithoutFilterTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AddExpectedMessagePlain(TEXT("No filter model is assigned; every tank needs a filter."), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("does not run in the simulation until these problems are fixed."), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("cannot be fed: it is not running in the simulation."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)), /*bWithFilter*/ false);
	if (Tank && Simulation)
	{
		TestFalse(TEXT("A tank without a filter does not run (filtration is mandatory)"), Tank->IsRunningInSimulation());
		TestTrue(TEXT("The missing filter is reported to the player"), ContainsText(Tank->GetConfigurationErrors(), TEXT("every tank needs a filter")));
		TestEqual(TEXT("The simulation has no tank"), Simulation->GetTankCount(), 0);
		TestNull(TEXT("The tank has no state"), Tank->GetSimulationState());
		TestFalse(TEXT("No fish are shown"), Tank->GetFishSchool()->IsRunning());
		TestFalse(TEXT("Feeding is refused"), Tank->Feed());
		World.Tick(0.5);
		TestEqual(TEXT("Ticking changes nothing"), Simulation->GetTankCount(), 0);
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDuplicateTankIdTest, "Aquaria.World.DuplicateTankIdRunsUnderTemporaryId", AquariaTest::Flags)

bool FAquariaDuplicateTankIdTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AddExpectedMessagePlain(TEXT("is already used by"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("runs under a temporary id this session and will not be saved"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* First = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaTankActor* Copy = First ? SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 400.0, 81.0)), true, First->GetTankId()) : nullptr;
	if (First && Copy && Simulation)
	{
		const FGuid SharedId = First->GetTankId();
		TestEqual(TEXT("The copy carries the duplicated id"), Copy->GetTankId(), SharedId);
		TestTrue(TEXT("The first tank keeps its id and state"), First->GetActiveTankId() == SharedId && Simulation->FindTankOwner(SharedId) == First);
		TestTrue(TEXT("The copy still runs"), Copy->IsRunningInSimulation());
		TestTrue(TEXT("The copy runs under a temporary id"), Copy->GetActiveTankId().IsValid() && Copy->GetActiveTankId() != SharedId);
		TestTrue(TEXT("The player is told"), ContainsText(Copy->GetConfigurationWarnings(), TEXT("temporary id")));
		TestEqual(TEXT("Both tanks are simulated"), Simulation->GetTankCount(), 2);
		TestEqual(TEXT("The two tanks share no fish ids"), FishIdsOf(*First).Intersect(FishIdsOf(*Copy)).Num(), 0);

		const FGuid TemporaryId = Copy->GetActiveTankId();
		Copy->Destroy();
		TestNull(TEXT("The temporary state goes with the copy"), Simulation->FindTank(TemporaryId));
		TestTrue(TEXT("The first tank is unaffected"), Simulation->FindTankOwner(SharedId) == First);
		First->Destroy();
		TestEqual(TEXT("No tanks remain"), Simulation->GetTankCount(), 0);
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankIdentityTest, "Aquaria.World.TankIdentity", AquariaTest::Flags)

bool FAquariaTankIdentityTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

#if WITH_EDITOR
	AddExpectedMessagePlain(TEXT("AssignTankIdFromData needs a valid id and a tank placed in an editor world."), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
#endif
	AddExpectedMessagePlain(TEXT("spawned by a Child Actor Component"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	TestFalse(TEXT("The class default object has no tank id"), GetDefault<AAquariaTankActor>()->GetTankId().IsValid());

	// The id is saved and travels with the actor's data everywhere (duplication, copy-paste
	// text); PostDuplicate and PostEditImport decide whether the result is the same tank.
	const FProperty* Property = FindFProperty<FProperty>(AAquariaTankActor::StaticClass(), TEXT("TankId"));
	if (TestNotNull(TEXT("TankId is a reflected property"), Property))
	{
		TestFalse(TEXT("TankId is saved (not transient)"), Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient));
		TestFalse(TEXT("Duplication copies the id (PostDuplicate decides)"), Property->HasAnyPropertyFlags(CPF_NonPIEDuplicateTransient));
		TestFalse(TEXT("Copy-paste text carries the id, so a cut-paste can keep it (PostEditImport decides)"), Property->HasAnyPropertyFlags(CPF_TextExportTransient));
		TestTrue(TEXT("Undo/redo does not change the id"), Property->HasAnyPropertyFlags(CPF_NonTransactional));
		TestFalse(TEXT("The id is not an editable property (editor commands that copy editable properties, such as Reset to Blueprint Default, would overwrite it)"),
			Property->HasAnyPropertyFlags(CPF_Edit));
	}

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	const FContent Content;
	AAquariaTankActor* A = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaTankActor* B = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 400.0, 81.0)));
	if (A && B)
	{
		TestTrue(TEXT("Spawned tanks get ids"), A->GetTankId().IsValid() && B->GetTankId().IsValid());
		TestTrue(TEXT("Every tank gets its own id"), A->GetTankId() != B->GetTankId());
		TestTrue(TEXT("Each fish id derives from its tank's id"),
			FishIdsOf(*A).Contains(AquariaTankSetup::MakeFishId(A->GetTankId(), TEXT("species.test_small"), 0)));

		// Each tank shows only its own feedings.
		TestTrue(TEXT("Feeding tank A works"), A->Feed());
		TestTrue(TEXT("Tank A shows the food"), A->GetFishSchool()->GetSchool().GetPellets().Num() > 0);
		TestEqual(TEXT("Tank B shows none of tank A's food"), B->GetFishSchool()->GetSchool().GetPellets().Num(), 0);
#if WITH_EDITOR
		const FGuid IdBefore = A->GetTankId();
		TestFalse(TEXT("Outside the editor the id cannot be assigned from data"), A->AssignTankIdFromData(FGuid(0xDA7A, 0, 0, 1)));
		TestEqual(TEXT("A refused assignment changes nothing"), A->GetTankId(), IdBefore);
#endif

		// Templates never carry an id: one made from a placed tank (as a Child Actor Component's
		// template harvested from it is), a duplicated one, or one imported from text.
		const FGuid TemplateId(0x7E, 1, 2, 3);
		AAquariaTankActor* Template = NewObject<AAquariaTankActor>(GetTransientPackage(), NAME_None, RF_ArchetypeObject | RF_Transient, A);
		TestFalse(TEXT("A template made from a tank has no id"), Template->GetTankId().IsValid());
		SetTankIdAsImportWould(*this, *Template, TemplateId);
		Template->PostDuplicate(EDuplicateMode::Normal);
		TestFalse(TEXT("A duplicated template has no id"), Template->GetTankId().IsValid());
#if WITH_EDITOR
		SetTankIdAsImportWould(*this, *Template, TemplateId);
		Template->PostEditImport();
		TestFalse(TEXT("A template imported from text has no id"), Template->GetTankId().IsValid());
#endif

		// A child actor (spawned by a Child Actor Component from its template, again whenever its
		// parent is rebuilt, loaded or played) gets a new id each time, even from a template that
		// carries one (copying properties into a template can bring one in), and is warned about.
		SetTankIdAsImportWould(*this, *Template, TemplateId);
		AActor* Parent = World.Get()->SpawnActor<AActor>();
		UChildActorComponent* ChildComponent = Parent ? NewObject<UChildActorComponent>(Parent) : nullptr;
		FActorSpawnParameters ChildParams;
		ChildParams.Template = Template;
		ChildParams.OverrideParentComponent = ChildComponent;
		const AAquariaTankActor* Child = ChildComponent ? World.Get()->SpawnActor<AAquariaTankActor>(AAquariaTankActor::StaticClass(), FTransform(FVector(0.0, 800.0, 81.0)), ChildParams) : nullptr;
		if (TestNotNull(TEXT("A tank spawns as a child actor"), Child))
		{
			TestTrue(TEXT("The tank is a child actor"), Child->IsChildActor());
			TestTrue(TEXT("A child actor tank gets its own id, not its template's"), Child->GetTankId().IsValid() && Child->GetTankId() != TemplateId && Child->GetTankId() != A->GetTankId());
			TestTrue(TEXT("A child actor tank is warned about"), ContainsText(Child->GetConfigurationWarnings(), TEXT("spawned by a Child Actor Component")));
		}
		Template->MarkAsGarbage();

		// A tank spawned with a live tank as its template copies that tank's properties, id
		// included: it is still a new tank.
		FActorSpawnParameters CloneParams;
		CloneParams.Template = A;
		const AAquariaTankActor* Clone = World.Get()->SpawnActor<AAquariaTankActor>(AAquariaTankActor::StaticClass(), FTransform(FVector(0.0, 1200.0, 81.0)), CloneParams);
		if (TestNotNull(TEXT("A tank spawns with a live tank as its template"), Clone))
		{
			TestTrue(TEXT("A tank spawned from a live tank gets its own id"), Clone->GetTankId().IsValid() && Clone->GetTankId() != A->GetTankId());
			TestTrue(TEXT("A tank spawned from a live tank runs under its own id"), Clone->IsRunningInSimulation() && Clone->GetActiveTankId() == Clone->GetTankId());
		}
	}
	World.End(*this);
	return true;
}

#if WITH_EDITOR
// Editor only: it drives the editor's own copy, cut, paste, undo and saves, and its Levels panel operations.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEditorTankIdentityTest, "Aquaria.World.TankIdentityInTheEditor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAquariaEditorTankIdentityTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	// The test clears the editor's undo history (see ClearUndoHistory), so it runs only headless
	// (Scripts/RunTests.ps1 runs unattended), never from an editor someone is working in.
	if (!FApp::IsUnattended())
	{
		AddWarning(TEXT("Skipped: this test clears the editor's undo history, so it runs only in unattended test runs (Scripts/RunTests.ps1)."));
		return true;
	}

	AddExpectedMessagePlain(TEXT("AssignTankIdFromData needs a valid id and a tank placed in an editor world."), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("is already used by another tank in this world."), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);

	if (!TestNotNull(TEXT("The editor engine runs"), GUnrealEd) || !TestNotNull(TEXT("The editor has an undo buffer"), GEditor->Trans.Get()))
	{
		return false;
	}

	// Two editor worlds, as when placing tanks in two levels (no play, so nothing simulates).
	AquariaTest::FWorld World;
	AquariaTest::FWorld OtherWorld;
	// The undo buffer keeps what the transactions below touched alive; it is cleared before the
	// worlds go, since the test worlds check that nothing references them. (This also clears the
	// editor's undo history, so the test runs only unattended, above.)
	auto ClearUndoHistory = []() { GEditor->ResetTransaction(FText::FromString(TEXT("Aquaria tank identity test"))); };
	ON_SCOPE_EXIT { ClearUndoHistory(); };
	if (!World.Begin(*this, EWorldType::Editor) || !OtherWorld.Begin(*this, EWorldType::Editor))
	{
		return false;
	}
	UWorld* Level = World.Get();
	UWorld* OtherLevel = OtherWorld.Get();
	const FContent Content;
	auto Place = [&](UWorld* Into, double Y) { return SpawnTank(*this, Into, Content, FTransform(FVector(0.0, Y, 81.0))); };

	// The editor's own operations, as the level editor runs them. Copy (Ctrl+C) writes the
	// actors' text; paste (Ctrl+V) imports it (spawn, apply the text, PostEditImport) and then
	// calls PostDuplicate on each pasted actor; Ctrl+D and Alt-drag copy and paste in one go.
	auto CopyText = [](UWorld* From, AAquariaTankActor* Tank)
	{
		FString Text;
		GUnrealEd->CopyActors(TArray<AActor*>{ Tank }, From, &Text);
		return Text;
	};
	auto Paste = [this](UWorld* Into, const FString& Text) -> AAquariaTankActor*
	{
		TArray<AActor*> Pasted;
		GUnrealEd->PasteActors(Pasted, Into, FVector::ZeroVector, /*bDuplicate*/ false, /*bWarnIfHidden*/ false, &Text);
		AAquariaTankActor* Tank = Pasted.Num() == 1 ? Cast<AAquariaTankActor>(Pasted[0]) : nullptr;
		TestNotNull(TEXT("The editor pastes one tank"), Tank);
		return Tank;
	};
	// Deletes, as the level editor's Delete and the second half of Cut do.
	auto Delete = [](UWorld* From, AAquariaTankActor* Tank) { return Tank && From->EditorDestroyActor(Tank, /*bShouldModifyLevel*/ true); };
	// Runs an action as one undoable transaction, as the level editor wraps each command.
	auto Transact = [](const TCHAR* Name, TFunctionRef<void()> Action)
	{
		GEditor->BeginTransaction(FText::FromString(Name));
		Action();
		GEditor->EndTransaction();
	};
	auto IsNewId = [](const AAquariaTankActor* Tank, const FGuid& OldId) { return Tank && Tank->GetTankId().IsValid() && Tank->GetTankId() != OldId; };

	AAquariaTankActor* Original = Place(Level, 0.0);
	if (!Original)
	{
		return false;
	}
	const FGuid OriginalId = Original->GetTankId();
	TestTrue(TEXT("A tank placed in the editor gets an id"), OriginalId.IsValid());
	TestFalse(TEXT("Nothing simulates in an editor world"), Original->IsRunningInSimulation());

	// Play-in-editor copies the level: the copy is the same tank. Any other duplication (for
	// example a duplicated level) makes a different tank.
	auto Duplicate = [this, Original](EDuplicateMode::Type Mode)
	{
		FObjectDuplicationParameters Duplication(Original, Original->GetOuter());
		Duplication.DuplicateMode = Mode;
		AAquariaTankActor* Copy = Cast<AAquariaTankActor>(StaticDuplicateObjectEx(Duplication));
		const FGuid CopyId = Copy ? Copy->GetTankId() : FGuid();
		if (Copy)
		{
			Copy->MarkAsGarbage(); // Never registered with the level; only its id matters here.
		}
		TestNotNull(TEXT("The tank duplicates"), Copy);
		return CopyId;
	};
	TestEqual(TEXT("A play-in-editor copy keeps the id (the same tank)"), Duplicate(EDuplicateMode::PIE), OriginalId);
	const FGuid PlainCopyId = Duplicate(EDuplicateMode::Normal);
	TestTrue(TEXT("A plain duplicate gets a new id"), PlainCopyId.IsValid() && PlainCopyId != OriginalId);
	const FGuid WorldCopyId = Duplicate(EDuplicateMode::World);
	TestTrue(TEXT("A tank in a duplicated level gets a new id"), WorldCopyId.IsValid() && WorldCopyId != OriginalId);

	// Reset Instance Changes to Blueprint Default copies the class default's editable properties
	// onto a tank (EditorUtilities::CopyActorProperties): the id is not one of them.
	if (AAquariaTankActor* Reset = Place(Level, -300.0))
	{
		const FGuid ResetId = Reset->GetTankId();
		EditorUtilities::CopyActorProperties(GetMutableDefault<AAquariaTankActor>(), Reset, EditorUtilities::FCopyOptions(EditorUtilities::ECopyOptions::OnlyCopyEditOrInterpProperties));
		TestTrue(TEXT("Resetting a tank to its class defaults keeps its id"), ResetId.IsValid() && Reset->GetTankId() == ResetId);
		Delete(Level, Reset);
	}

	// Copy-paste, Ctrl+D and Alt-drag make a copy while the original exists: a new tank.
	const FString OriginalText = CopyText(Level, Original);
	AAquariaTankActor* PastedCopy = Paste(Level, OriginalText);
	TestTrue(TEXT("A pasted copy of a tank that still exists gets a new id"), IsNewId(PastedCopy, OriginalId));
	TArray<AActor*> Duplicates;
	GUnrealEd->DuplicateActors(TArray<AActor*>{ Original }, Duplicates, Level->GetCurrentLevel(), FVector(0.0, 50.0, 0.0));
	TestTrue(TEXT("Ctrl+D (and Alt-drag) gives the duplicate a new id"), Duplicates.Num() == 1 && IsNewId(Cast<AAquariaTankActor>(Duplicates[0]), OriginalId));
	TestEqual(TEXT("The original keeps its id"), Original->GetTankId(), OriginalId);

	// Cut-paste and Move to Level copy the tank's text, delete the tank, then paste the text:
	// the same tank, moved. A second paste of the same text is a copy.
	AAquariaTankActor* Cut = Place(Level, 300.0);
	const FGuid CutId = Cut ? Cut->GetTankId() : FGuid();
	const FString CutText = Cut ? CopyText(Level, Cut) : FString();
	if (TestTrue(TEXT("A tank can be cut"), Delete(Level, Cut)))
	{
		const AAquariaTankActor* Moved = Paste(Level, CutText);
		TestTrue(TEXT("A tank pasted after a cut keeps its id (the same tank, moved)"), Moved && Moved->GetTankId() == CutId);
		TestTrue(TEXT("A second paste of a cut tank gets a new id"), IsNewId(Paste(Level, CutText), CutId));
	}

	// Cut from one level and pasted into another: moved too.
	AAquariaTankActor* Traveller = Place(Level, 600.0);
	const FGuid TravellerId = Traveller ? Traveller->GetTankId() : FGuid();
	const FString TravellerText = Traveller ? CopyText(Level, Traveller) : FString();
	if (TestTrue(TEXT("A tank can be cut from one level"), Delete(Level, Traveller)))
	{
		const AAquariaTankActor* Arrived = Paste(OtherLevel, TravellerText);
		TestTrue(TEXT("A tank cut from one level and pasted into another keeps its id"), Arrived && Arrived->GetTankId() == TravellerId);
	}

	// Undo brings a deleted tank back with its id. It exists again, so pasting a copy of it,
	// even into another level, makes a new tank.
	AAquariaTankActor* Restored = Place(Level, 900.0);
	const FGuid RestoredId = Restored ? Restored->GetTankId() : FGuid();
	const FString RestoredText = Restored ? CopyText(Level, Restored) : FString();
	Transact(TEXT("Delete tank"), [&] { Delete(Level, Restored); });
	TestFalse(TEXT("Delete removes the tank"), IsValid(Restored));
	TestTrue(TEXT("Undo of the delete works"), GEditor->UndoTransaction());
	if (TestTrue(TEXT("Undo brings the deleted tank back"), IsValid(Restored)))
	{
		TestEqual(TEXT("The tank undo brought back keeps its id"), Restored->GetTankId(), RestoredId);
		TestTrue(TEXT("A copy of a tank undo brought back gets a new id, even in another level"), IsNewId(Paste(OtherLevel, RestoredText), RestoredId));
	}

	// Undoing the paste of a cut tank removes it again: pasting it once more still moves it.
	AAquariaTankActor* Hesitant = Place(Level, 1200.0);
	const FGuid HesitantId = Hesitant ? Hesitant->GetTankId() : FGuid();
	const FString HesitantText = Hesitant ? CopyText(Level, Hesitant) : FString();
	if (TestTrue(TEXT("A tank can be cut"), Delete(Level, Hesitant)))
	{
		AAquariaTankActor* FirstPaste = nullptr;
		Transact(TEXT("Paste tank"), [&] { FirstPaste = Paste(Level, HesitantText); });
		TestTrue(TEXT("The cut tank is pasted with its id"), FirstPaste && FirstPaste->GetTankId() == HesitantId);
		TestTrue(TEXT("Undo of the paste works"), GEditor->UndoTransaction());
		TestFalse(TEXT("Undo removes the pasted tank"), IsValid(FirstPaste));
		const AAquariaTankActor* SecondPaste = Paste(Level, HesitantText);
		TestTrue(TEXT("Pasting the cut tank again after the undo still moves it (keeps its id)"), SecondPaste && SecondPaste->GetTankId() == HesitantId);
	}

	// A released id that a live tank in the target level still uses makes a copy. Here the other
	// level held a tank with the original's id (as a duplicated level file could) and it is
	// deleted there, which releases the id.
	AAquariaTankActor* Twin = Place(OtherLevel, 300.0);
	if (Twin)
	{
		SetTankIdAsImportWould(*this, *Twin, OriginalId);
		TestTrue(TEXT("The other level's tank with the same id can be deleted"), Delete(OtherLevel, Twin));
		TestTrue(TEXT("A copy pasted where a live tank uses its (released) id gets a new id"), IsNewId(Paste(Level, OriginalText), OriginalId));
		TestEqual(TEXT("The live tank keeps its id"), Original->GetTankId(), OriginalId);
	}

	// Reinstancing (a Blueprint compile, Live Coding) replaces a tank with a copy of itself and
	// then deletes the old one: the id lives on in the replacement, so it is not released.
	AAquariaTankActor* Old = Place(Level, 1500.0);
	AAquariaTankActor* Replacement = Place(Level, 1500.0);
	if (Old && Replacement)
	{
		const FGuid LivingId = Old->GetTankId();
		const FString OldText = CopyText(Level, Old);
		SetTankIdAsImportWould(*this, *Replacement, LivingId);
		TestTrue(TEXT("The replaced tank can be deleted"), Delete(Level, Old));
		TestTrue(TEXT("After reinstancing, a copy of the tank pasted into another level gets a new id"), IsNewId(Paste(OtherLevel, OldText), LivingId));
		TestEqual(TEXT("The replacement keeps the id"), Replacement->GetTankId(), LivingId);
	}

	// A Blueprint tank with a component added in the Blueprint (a construction-script component)
	// is restored by undo and redo through the other PostEditUndo overload (the one with a
	// transaction annotation). The same steps as above: undo of a delete, and undo then redo of the
	// paste of a cut tank, each followed by a paste into another level.
	const TStrongObjectPtr<UBlueprint> TankBlueprint(FKismetEditorUtilities::CreateBlueprint(AAquariaTankActor::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_AquariaTestTank")), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()));
	if (TestTrue(TEXT("A Blueprint tank class can be made"), TankBlueprint.IsValid() && TankBlueprint->SimpleConstructionScript != nullptr))
	{
		USimpleConstructionScript* Script = TankBlueprint->SimpleConstructionScript;
		Script->AddNode(Script->CreateNode(USceneComponent::StaticClass(), TEXT("Decoration")));
		FKismetEditorUtilities::CompileBlueprint(TankBlueprint.Get());
	}
	UClass* BlueprintClass = TankBlueprint.IsValid() ? TankBlueprint->GeneratedClass.Get() : nullptr;
	auto PlaceBlueprintTank = [&](UWorld* Into, double Y) { return SpawnTank(*this, Into, Content, FTransform(FVector(0.0, Y, 81.0)), true, FGuid(), BlueprintClass); };
	if (TestTrue(TEXT("The Blueprint tank class compiles"), BlueprintClass && BlueprintClass->IsChildOf(AAquariaTankActor::StaticClass())))
	{
		AAquariaTankActor* BlueprintRestored = PlaceBlueprintTank(Level, 2400.0);
		if (BlueprintRestored)
		{
			const FGuid Id = BlueprintRestored->GetTankId();
			const FString Text = CopyText(Level, BlueprintRestored);
			TestTrue(TEXT("Undo of a Blueprint tank reaches the annotated PostEditUndo (it has an undo annotation)"), BlueprintRestored->FindOrCreateTransactionAnnotation().IsValid());
			Transact(TEXT("Delete Blueprint tank"), [&] { Delete(Level, BlueprintRestored); });
			TestTrue(TEXT("Undo of the Blueprint tank's delete works"), GEditor->UndoTransaction());
			if (TestTrue(TEXT("Undo brings the deleted Blueprint tank back"), IsValid(BlueprintRestored)))
			{
				TestTrue(TEXT("The Blueprint tank undo brought back keeps its id and is not released"), BlueprintRestored->GetTankId() == Id && !AquariaTankIdentity::IsReleased(Id));
				TestTrue(TEXT("A copy of a Blueprint tank undo brought back gets a new id, even in another level"), IsNewId(Paste(OtherLevel, Text), Id));
			}
		}

		AAquariaTankActor* BlueprintHesitant = PlaceBlueprintTank(Level, 2700.0);
		const FGuid HesitantBlueprintId = BlueprintHesitant ? BlueprintHesitant->GetTankId() : FGuid();
		const FString HesitantBlueprintText = BlueprintHesitant ? CopyText(Level, BlueprintHesitant) : FString();
		if (TestTrue(TEXT("A Blueprint tank can be cut"), Delete(Level, BlueprintHesitant)))
		{
			AAquariaTankActor* Pasted = nullptr;
			Transact(TEXT("Paste Blueprint tank"), [&] { Pasted = Paste(Level, HesitantBlueprintText); });
			TestTrue(TEXT("The cut Blueprint tank is pasted with its id"), Pasted && Pasted->GetTankId() == HesitantBlueprintId);
			TestTrue(TEXT("Undo of the Blueprint tank's paste works"), GEditor->UndoTransaction());
			TestTrue(TEXT("Undo removes the pasted Blueprint tank and releases its id"), !IsValid(Pasted) && AquariaTankIdentity::IsReleased(HesitantBlueprintId));
			TestTrue(TEXT("Redo of the Blueprint tank's paste works"), GEditor->RedoTransaction());
			if (TestTrue(TEXT("Redo brings the pasted Blueprint tank back"), IsValid(Pasted)))
			{
				TestTrue(TEXT("The Blueprint tank redo brought back keeps its id and is not released"), Pasted->GetTankId() == HesitantBlueprintId && !AquariaTankIdentity::IsReleased(HesitantBlueprintId));
				TestTrue(TEXT("Once redo brought the Blueprint tank back, a paste into another level is a copy"), IsNewId(Paste(OtherLevel, HesitantBlueprintText), HesitantBlueprintId));
			}
		}
	}

	// The import script pins the startup tank's id from Data/tank_setup.json.
	if (PastedCopy)
	{
		TestFalse(TEXT("AssignTankIdFromData refuses an invalid id"), Original->AssignTankIdFromData(FGuid()));
		TestFalse(TEXT("AssignTankIdFromData refuses an id another tank uses"), PastedCopy->AssignTankIdFromData(OriginalId));
		TestNotEqual(TEXT("A refused assignment changes nothing"), PastedCopy->GetTankId(), OriginalId);
		const FGuid FromData(0xDA7A, 1, 2, 3);
		TestTrue(TEXT("AssignTankIdFromData sets a free id"), Original->AssignTankIdFromData(FromData) && Original->GetTankId() == FromData);
		TestTrue(TEXT("Assigning the id a tank already has succeeds"), Original->AssignTankIdFromData(FromData));
		TestFalse(TEXT("The class default object takes no id"), GetMutableDefault<AAquariaTankActor>()->AssignTankIdFromData(FGuid(1, 2, 3, 4)));

		// Data validation (the editor's Validate Data, and the import script) catches a shared id.
		FDataValidationContext Valid;
		TestEqual(TEXT("A tank with its own id and a valid setup passes data validation"), Original->IsDataValid(Valid), EDataValidationResult::Valid);
		SetTankIdAsImportWould(*this, *PastedCopy, FromData);
		FDataValidationContext Shared;
		TestEqual(TEXT("Two tanks with one id fail data validation"), PastedCopy->IsDataValid(Shared), EDataValidationResult::Invalid);
		TestTrue(TEXT("Data validation names the shared id"), Shared.GetIssues().ContainsByPredicate([](const FDataValidationContext::FIssue& Issue)
		{
			return Issue.Message.ToString().Contains(TEXT("Another tank in this world uses TankId"));
		}));
	}

	// A child actor (spawned by a Child Actor Component) is never pasted and gets a new id each time
	// it is spawned, so destroying it (when its parent is rebuilt or deleted) releases nothing.
	{
		AActor* ChildParent = Level->SpawnActor<AActor>();
		UChildActorComponent* ChildComponent = ChildParent ? NewObject<UChildActorComponent>(ChildParent) : nullptr;
		FActorSpawnParameters ChildParams;
		ChildParams.OverrideParentComponent = ChildComponent;
		AAquariaTankActor* ChildTank = ChildComponent ? Level->SpawnActor<AAquariaTankActor>(AAquariaTankActor::StaticClass(), FTransform(FVector(0.0, 4500.0, 81.0)), ChildParams) : nullptr;
		if (TestTrue(TEXT("A tank spawns as a child actor in an editor world"), ChildTank && ChildTank->IsChildActor()))
		{
			const FGuid ChildId = ChildTank->GetTankId();
			Level->DestroyActor(ChildTank);
			TestFalse(TEXT("Destroying a child actor tank does not release its id"), AquariaTankIdentity::IsReleased(ChildId));
		}
		if (ChildParent)
		{
			Level->EditorDestroyActor(ChildParent, /*bShouldModifyLevel*/ true);
		}
	}

	// Saves a level as the editor does (File > Save, Save Current Level): FEditorFileUtils runs the
	// editor's SavePackage command. The levels here are new, in packages under /Temp/, whose files
	// go in the project's Saved folder; the test deletes them at the end. Saving writes a package's
	// standalone objects, and the editor makes every map's world one (RF_Public | RF_Standalone: a
	// new map or level is created so, a loaded one made so by UWorld::PostLoad); the test worlds are
	// not created so, so Save sets the flags first.
	TArray<FString> SavedFiles;
	ON_SCOPE_EXIT
	{
		// Also removes the folders the files were saved in once empty (a tank's own package is
		// saved a few folders deep), up to the Saved folder.
		const FString SavedDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
		for (const FString& File : SavedFiles)
		{
			IFileManager::Get().Delete(*File, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
			for (FString Folder = FPaths::GetPath(FPaths::ConvertRelativePathToFull(File));
				Folder.Len() > SavedDir.Len() && Folder.StartsWith(SavedDir) && IFileManager::Get().DeleteDirectory(*Folder, /*RequireExists*/ true, /*Tree*/ false);
				Folder = FPaths::GetPath(Folder))
			{
			}
		}
	};
	auto FileOf = [](const ULevel* OfLevel) { return FPackageName::LongPackageNameToFilename(OfLevel->GetPackage()->GetName(), FPackageName::GetMapPackageExtension()); };
	// Saves a level's package into File with the SavePackage command's options (AUTOSAVING=,
	// KEEPDIRTY=). A file this run has not written yet is deleted first: a run that stopped early
	// can leave one behind, and a new package whose file exists counts as only partly loaded, which
	// the engine refuses to save.
	auto SaveInto = [&SavedFiles](ULevel* SavedLevel, const FString& IntoFile, const TCHAR* Options)
	{
		if (!SavedFiles.Contains(IntoFile))
		{
			IFileManager::Get().Delete(*IntoFile, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
		}
		SavedFiles.AddUnique(IntoFile);
		CastChecked<UWorld>(SavedLevel->GetOuter())->SetFlags(RF_Public | RF_Standalone);
		return GEditor->Exec(nullptr, *FString::Printf(TEXT("OBJ SAVEPACKAGE PACKAGE=\"%s\" FILE=\"%s\" SILENT=true %s"), *SavedLevel->GetPackage()->GetName(), *IntoFile, Options))
			&& IFileManager::Get().FileExists(*IntoFile);
	};
	auto Save = [&SaveInto, &FileOf](ULevel* SavedLevel)
	{
		return SaveInto(SavedLevel, FileOf(SavedLevel), TEXT("AUTOSAVING=false KEEPDIRTY=false")) && !SavedLevel->GetPackage()->IsDirty();
	};

	// A cut whose level leaves the editor (its map is closed) before the cut was saved is
	// discarded: the level's file still holds the tank, so its id is not free any more and a later
	// paste of its text makes a copy. So is one whose level was marked unchanged without being saved
	// (as reverting or reloading a level does): only a save counts. If the level was saved after the
	// cut, the cut stands: a paste into another map still moves the tank, even after other worlds
	// close.
	enum class EEnding { Unsaved, Saved, MarkedUnchanged };
	for (const EEnding Ending : { EEnding::Unsaved, EEnding::Saved, EEnding::MarkedUnchanged })
	{
		AquariaTest::FWorld Closing;
		if (!Closing.Begin(*this, EWorldType::Editor))
		{
			break;
		}
		AAquariaTankActor* Leaving = Place(Closing.Get(), 0.0);
		const FGuid LeavingId = Leaving ? Leaving->GetTankId() : FGuid();
		const FString LeavingText = Leaving ? CopyText(Closing.Get(), Leaving) : FString();
		TestTrue(TEXT("A tank can be cut from a level that is then closed"), Delete(Closing.Get(), Leaving) && AquariaTankIdentity::IsReleased(LeavingId));
		ULevel* ClosingLevel = Closing.Get()->PersistentLevel;
		if (Ending == EEnding::Saved)
		{
			TestTrue(TEXT("The level saves after the cut"), Save(ClosingLevel));
		}
		else if (Ending == EEnding::MarkedUnchanged)
		{
			ClosingLevel->GetPackage()->SetDirtyFlag(false);
		}
		Closing.End(*this);
		{
			AquariaTest::FWorld Unrelated;
			if (Unrelated.Begin(*this, EWorldType::Editor))
			{
				Unrelated.End(*this);
			}
		}
		const AAquariaTankActor* Arrived = Paste(OtherLevel, LeavingText);
		if (Ending == EEnding::Saved)
		{
			TestTrue(TEXT("A tank cut from a level that was then saved and closed keeps its id when pasted into another map (moved)"), Arrived && Arrived->GetTankId() == LeavingId);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("A tank cut from a level closed %s gets a new id when pasted (the cut was discarded)"),
				Ending == EEnding::Unsaved ? TEXT("without saving") : TEXT("after it was marked unchanged without a save")), IsNewId(Arrived, LeavingId));
		}
	}

	// Streaming sublevels, as the Levels panel adds them (Create New): a world of its own in an
	// unsaved package under /Temp/, never initialized as a world, added to the level as a streaming
	// level that is always loaded. Adding one makes it the current level, so tanks placed next go
	// into it. Removing one is the Levels panel's Remove Level; the undo history is cleared first,
	// since what it holds would keep the level loaded. Pasting the editor's Cut of tanks from two
	// levels pastes them all.
	auto AddSublevel = [&]() -> ULevel*
	{
		UWorld* SubWorld = UWorld::CreateWorld(EWorldType::Inactive, /*bInformEngineOfWorld*/ false, NAME_None, /*InWorldPackage*/ nullptr,
			/*bAddToRoot*/ false, ERHIFeatureLevel::Num, /*InIVS*/ nullptr, /*bInSkipInitWorld*/ true);
		const ULevelStreaming* Streaming = SubWorld ? UEditorLevelUtils::AddLevelToWorld(Level, *SubWorld->GetPackage()->GetName(), ULevelStreamingAlwaysLoaded::StaticClass()) : nullptr;
		ULevel* Added = Streaming ? Streaming->GetLoadedLevel() : nullptr;
		return TestTrue(TEXT("A sublevel can be added to the level (it becomes the current level)"), Added && Level->GetCurrentLevel() == Added) ? Added : nullptr;
	};
	auto RemoveSublevel = [&](ULevel* RemovedLevel)
	{
		const TWeakObjectPtr<ULevel> RemovedAlive(RemovedLevel);
		Level->SetCurrentLevel(Level->PersistentLevel);
		ClearUndoHistory();
		TestTrue(TEXT("The sublevel can be removed from its world"), UEditorLevelUtils::RemoveLevelFromWorld(RemovedLevel, /*bClearSelection*/ false, /*bResetTransBuffer*/ false));
		TestFalse(TEXT("The removed sublevel is gone"), RemovedAlive.IsValid());
	};
	// The live tank with an id in a level, if any.
	auto TankIn = [](const ULevel* InLevel, const FGuid& Id) -> AAquariaTankActor*
	{
		if (InLevel)
		{
			for (AActor* Actor : InLevel->Actors)
			{
				AAquariaTankActor* Tank = Cast<AAquariaTankActor>(Actor);
				if (IsValid(Tank) && Tank->GetTankId() == Id)
				{
					return Tank;
				}
			}
		}
		return nullptr;
	};
	auto PasteTanks = [](UWorld* Into, const FString& Text)
	{
		TArray<AActor*> Pasted;
		GUnrealEd->PasteActors(Pasted, Into, FVector::ZeroVector, /*bDuplicate*/ false, /*bWarnIfHidden*/ false, &Text);
		TArray<AAquariaTankActor*> Tanks;
		for (AActor* Actor : Pasted)
		{
			if (AAquariaTankActor* Tank = Cast<AAquariaTankActor>(Actor))
			{
				Tanks.Add(Tank);
			}
		}
		return Tanks;
	};

	// A cut from a sublevel. Hiding the level does not end the cut (the level is still in the
	// editor), and neither does another world closing. Removing the level from its world does, as
	// closing a map does: saved after the cut, the cut stands (a paste into another map moves the
	// tank); not saved, the level's file still holds the tank, so the cut is discarded and a paste
	// makes a copy. Each cut is made three ways: directly; with the editor's own Cut of a selection
	// that spans two levels (with a second tank in the persistent level), which passes the tanks
	// through the editor's move buffer (it deletes them, pastes them into a transient level, copies
	// them from there and deletes them again); and pasted into the persistent level with the paste
	// then undone, which releases the tank with both levels, so the sublevel still decides.
	UPackage* LevelPackage = Level->PersistentLevel->GetPackage();
	const bool bWasDirty = LevelPackage->IsDirty();
	enum class ERoute { Directly, ThroughBuffer, PasteUndone };
	for (const ERoute Route : { ERoute::Directly, ERoute::ThroughBuffer, ERoute::PasteUndone })
	{
		for (const bool bSaved : { false, true })
		{
			const TCHAR* How = Route == ERoute::Directly ? TEXT("cut directly")
				: Route == ERoute::ThroughBuffer ? TEXT("cut with a tank from another level (through the move buffer)")
				: TEXT("cut, pasted into the persistent level and the paste undone,");
			ULevel* Sub = AddSublevel();
			if (!Sub)
			{
				break;
			}
			AAquariaTankActor* Leaver = Place(Level, 3000.0);
			const FGuid LeaverId = Leaver ? Leaver->GetTankId() : FGuid();
			TestTrue(TEXT("A tank is placed in the sublevel"), Leaver && Leaver->GetLevel() == Sub);
			FString LeaverText;
			FGuid CompanionId;
			bool bCut = false;
			if (Leaver && Route == ERoute::ThroughBuffer)
			{
				Level->SetCurrentLevel(Level->PersistentLevel);
				AAquariaTankActor* Companion = Place(Level, 3300.0);
				CompanionId = Companion ? Companion->GetTankId() : FGuid();
				GEditor->SelectNone(/*bNoteSelectionChange*/ false, /*bDeselectBSPSurfs*/ true);
				GEditor->SelectActor(Leaver, /*bInSelected*/ true, /*bNotify*/ false);
				GEditor->SelectActor(Companion, /*bInSelected*/ true, /*bNotify*/ false);
				GEditor->CopySelectedActorsToClipboard(Level, /*bShouldCut*/ true, /*bIsMove*/ false, /*bWarnAboutReferences*/ false, &LeaverText);
				GEditor->SelectNone(/*bNoteSelectionChange*/ false, /*bDeselectBSPSurfs*/ true);
				bCut = Companion && !IsValid(Leaver) && !IsValid(Companion) && !LeaverText.IsEmpty();
				TestTrue(TEXT("The editor's Cut of tanks in two levels deletes both"), bCut);
				TestTrue(TEXT("The tank cut with it from the persistent level is released"), AquariaTankIdentity::IsReleased(CompanionId));
			}
			else if (Leaver)
			{
				LeaverText = CopyText(Level, Leaver);
				bCut = Delete(Level, Leaver);
				Level->SetCurrentLevel(Level->PersistentLevel);
				if (bCut && Route == ERoute::PasteUndone)
				{
					AAquariaTankActor* Pasted = nullptr;
					Transact(TEXT("Paste tank"), [&] { Pasted = Paste(Level, LeaverText); });
					TestTrue(TEXT("The tank cut from the sublevel is pasted into the persistent level with its id (moved)"),
						Pasted && Pasted->GetLevel() == Level->PersistentLevel && Pasted->GetTankId() == LeaverId);
					TestTrue(TEXT("Undo of the paste works"), GEditor->UndoTransaction());
					TestFalse(TEXT("Undo removes the pasted tank"), IsValid(Pasted));
				}
			}
			TestTrue(FString::Printf(TEXT("A tank %s is released"), How), bCut && AquariaTankIdentity::IsReleased(LeaverId));

			// Hidden, then shown again: the level never left the editor.
			UEditorLevelUtils::SetLevelVisibility(Sub, /*bShouldBeVisible*/ false, /*bForceLayersVisible*/ false);
			TestTrue(TEXT("The hidden sublevel stays in its world"), !Sub->bIsVisible && Level->ContainsLevel(Sub));
			TestTrue(FString::Printf(TEXT("Hiding the sublevel keeps a tank %s released"), How), AquariaTankIdentity::IsReleased(LeaverId));
			UEditorLevelUtils::SetLevelVisibility(Sub, /*bShouldBeVisible*/ true, /*bForceLayersVisible*/ false);
			{
				AquariaTest::FWorld Unrelated;
				if (Unrelated.Begin(*this, EWorldType::Editor))
				{
					Unrelated.End(*this);
				}
			}
			TestTrue(FString::Printf(TEXT("Another world closing keeps a tank %s released"), How), AquariaTankIdentity::IsReleased(LeaverId));

			// Saved after the cut or not, then removed from its world.
			if (bSaved)
			{
				TestTrue(TEXT("The sublevel saves after the cut"), Save(Sub));
			}
			RemoveSublevel(Sub);
			TArray<AAquariaTankActor*> Arrivals = PasteTanks(OtherLevel, LeaverText);
			if (Route == ERoute::ThroughBuffer)
			{
				const int32 CompanionIndex = Arrivals.IndexOfByPredicate([&CompanionId](const AAquariaTankActor* Tank) { return Tank->GetTankId() == CompanionId; });
				TestTrue(TEXT("The tank cut with it from the persistent level keeps its id when pasted (moved)"), CompanionId.IsValid() && CompanionIndex != INDEX_NONE);
				if (CompanionIndex != INDEX_NONE)
				{
					Arrivals.RemoveAt(CompanionIndex);
				}
			}
			const AAquariaTankActor* Arrived = Arrivals.Num() == 1 ? Arrivals[0] : nullptr;
			if (bSaved)
			{
				TestTrue(FString::Printf(TEXT("A tank %s from a sublevel that was saved and removed keeps its id when pasted (moved)"), How), Arrived && Arrived->GetTankId() == LeaverId);
			}
			else
			{
				TestTrue(FString::Printf(TEXT("A tank %s from a sublevel removed without saving gets a new id when pasted (the cut was discarded)"), How), IsNewId(Arrived, LeaverId));
			}
		}
	}

	// A tank moved out of a sublevel (cut there and pasted into the persistent level) and then cut
	// again: the sublevel's file may still hold it until the sublevel is saved. If it was saved, the
	// second cut releases the id as any cut does; if the sublevel was removed unsaved, its file
	// still holds the tank, so the second cut releases nothing and a paste makes a copy.
	for (const bool bSaved : { false, true })
	{
		ULevel* Sub = AddSublevel();
		if (!Sub)
		{
			break;
		}
		AAquariaTankActor* Mover = Place(Level, 3600.0);
		const FGuid MoverId = Mover ? Mover->GetTankId() : FGuid();
		const FString MoverText = Mover ? CopyText(Level, Mover) : FString();
		const bool bCutFromSub = Mover && Mover->GetLevel() == Sub && Delete(Level, Mover);
		TestTrue(TEXT("A tank placed in the sublevel can be cut"), bCutFromSub);
		Level->SetCurrentLevel(Level->PersistentLevel);
		AAquariaTankActor* MovedOut = bCutFromSub ? Paste(Level, MoverText) : nullptr;
		TestTrue(TEXT("The tank cut from the sublevel is pasted into the persistent level with its id (moved)"),
			MovedOut && MovedOut->GetLevel() == Level->PersistentLevel && MovedOut->GetTankId() == MoverId);
		if (bSaved)
		{
			TestTrue(TEXT("The sublevel saves after the move"), Save(Sub));
		}
		RemoveSublevel(Sub);
		const FString MovedOutText = MovedOut ? CopyText(Level, MovedOut) : FString();
		TestTrue(TEXT("The moved tank can be cut again"), Delete(Level, MovedOut));
		const bool bReleasedAgain = AquariaTankIdentity::IsReleased(MoverId);
		const AAquariaTankActor* Arrived = Paste(OtherLevel, MovedOutText);
		if (bSaved)
		{
			TestTrue(TEXT("A tank moved out of a sublevel that was then saved is released when cut again, and a paste moves it"), bReleasedAgain && Arrived && Arrived->GetTankId() == MoverId);
		}
		else
		{
			TestTrue(TEXT("A tank moved out of a sublevel removed unsaved is not released when cut again, and a paste makes a copy"), !bReleasedAgain && IsNewId(Arrived, MoverId));
		}
	}

	// A level can leave the editor and stay in memory for a while (a level instance or World
	// Partition unloads a level and collects it later): its leaving alone settles the cuts from it.
	// Here the leave is reported while the sublevel still exists (taken out of its world's levels, as
	// those do), for a tank cut from it and for one moved out of it.
	if (ULevel* Sub = AddSublevel())
	{
		AAquariaTankActor* CutTank = Place(Level, 4800.0);
		AAquariaTankActor* MovedTank = Place(Level, 5100.0);
		const FGuid CutTankId = CutTank ? CutTank->GetTankId() : FGuid();
		const FGuid MovedTankGuid = MovedTank ? MovedTank->GetTankId() : FGuid();
		const FString MovedTankText = MovedTank ? CopyText(Level, MovedTank) : FString();
		const bool bBothCut = CutTank && MovedTank && CutTank->GetLevel() == Sub && MovedTank->GetLevel() == Sub && Delete(Level, CutTank) && Delete(Level, MovedTank);
		Level->SetCurrentLevel(Level->PersistentLevel);
		AAquariaTankActor* MovedOut = bBothCut ? Paste(Level, MovedTankText) : nullptr;
		TestTrue(TEXT("Two tanks are cut from the sublevel, and one is pasted into the persistent level with its id (moved)"),
			MovedOut && MovedOut->GetTankId() == MovedTankGuid && AquariaTankIdentity::IsReleased(CutTankId));
		const TWeakObjectPtr<ULevel> SubAlive(Sub);
		Level->RemoveLevel(Sub);
		FWorldDelegates::LevelRemovedFromWorld.Broadcast(Sub, Level);
		TestTrue(TEXT("The sublevel that left its world is still in memory"), SubAlive.IsValid());
		TestFalse(TEXT("A level leaving unsaved forgets the id of a tank cut from it, even while the level is still in memory"), AquariaTankIdentity::IsReleased(CutTankId));
		const FString MovedOutText = MovedOut ? CopyText(Level, MovedOut) : FString();
		TestTrue(TEXT("The tank moved out of it can be cut again"), Delete(Level, MovedOut));
		TestFalse(TEXT("A tank moved out of a level that left unsaved is not released when cut again, even while the level is still in memory"), AquariaTankIdentity::IsReleased(MovedTankGuid));
		Level->AddLevel(Sub);
		RemoveSublevel(Sub);
	}

	// Reinstancing (here a real Blueprint compile) replaces a moved tank with a copy of itself: the
	// levels it was cut from follow its id to the replacement. Here the sublevel it came from is
	// removed unsaved, so cutting the replacement releases nothing and a paste makes a copy.
	if (BlueprintClass && TankBlueprint.IsValid())
	{
		if (ULevel* Sub = AddSublevel())
		{
			AAquariaTankActor* BlueprintMover = PlaceBlueprintTank(Level, 3900.0);
			const FGuid BlueprintMoverId = BlueprintMover ? BlueprintMover->GetTankId() : FGuid();
			const FString BlueprintMoverText = BlueprintMover ? CopyText(Level, BlueprintMover) : FString();
			const bool bCutFromSub = BlueprintMover && BlueprintMover->GetLevel() == Sub && Delete(Level, BlueprintMover);
			TestTrue(TEXT("A Blueprint tank placed in the sublevel can be cut"), bCutFromSub);
			Level->SetCurrentLevel(Level->PersistentLevel);
			AAquariaTankActor* MovedOut = bCutFromSub ? Paste(Level, BlueprintMoverText) : nullptr;
			TestTrue(TEXT("The Blueprint tank is pasted into the persistent level with its id (moved)"), MovedOut && MovedOut->GetTankId() == BlueprintMoverId);

			// Changing the Blueprint and compiling it replaces every tank made from it.
			const TWeakObjectPtr<AAquariaTankActor> MovedOutAlive(MovedOut);
			USimpleConstructionScript* Script = TankBlueprint->SimpleConstructionScript;
			Script->AddNode(Script->CreateNode(USceneComponent::StaticClass(), TEXT("MoreDecoration")));
			FKismetEditorUtilities::CompileBlueprint(TankBlueprint.Get());
			AAquariaTankActor* Reinstanced = nullptr;
			for (TActorIterator<AAquariaTankActor> It(Level); It; ++It)
			{
				if (*It != MovedOut && It->GetTankId() == BlueprintMoverId)
				{
					Reinstanced = *It;
				}
			}
			TestTrue(TEXT("Compiling the Blueprint replaces the moved tank with a copy that keeps its id"), MovedOut && !MovedOutAlive.IsValid() && Reinstanced);
			TestFalse(TEXT("Replacing a tank does not release its id"), AquariaTankIdentity::IsReleased(BlueprintMoverId));

			RemoveSublevel(Sub);
			const FString ReinstancedText = Reinstanced ? CopyText(Level, Reinstanced) : FString();
			TestTrue(TEXT("The replacement can be cut"), Delete(Level, Reinstanced));
			TestFalse(TEXT("The replacement of a tank moved out of a sublevel removed unsaved is not released when cut"), AquariaTankIdentity::IsReleased(BlueprintMoverId));
			TestTrue(TEXT("A paste of the replacement makes a copy"), IsNewId(Paste(OtherLevel, ReinstancedText), BlueprintMoverId));
		}
	}

	// A level file restored after a cut from it was saved (by a revision-control revert, say) holds
	// the tank again: once the level is loaded from it, the id is not free to move any more
	// (AAquariaTankActor::PostLoad), so a paste of the cut tank makes a copy.
	if (ULevel* Restorable = AddSublevel())
	{
		AAquariaTankActor* Kept = Place(Level, 4200.0);
		const FGuid KeptId = Kept ? Kept->GetTankId() : FGuid();
		const FString RestorablePackageName = Restorable->GetPackage()->GetName();
		const FString RestorableFile = FileOf(Restorable);
		const FString BackupFile = RestorableFile + TEXT(".backup");
		SavedFiles.Add(BackupFile);
		TestTrue(TEXT("The sublevel saves with its tank, and a copy of its file is kept"),
			Kept && Kept->GetLevel() == Restorable && Save(Restorable) && IFileManager::Get().Copy(*BackupFile, *RestorableFile) == COPY_OK);
		const FString KeptText = Kept ? CopyText(Level, Kept) : FString();
		TestTrue(TEXT("The tank can be cut, and the sublevel saved after the cut"), Delete(Level, Kept) && Save(Restorable));
		RemoveSublevel(Restorable);
		TestTrue(TEXT("A tank cut from a sublevel that was saved and removed is released"), AquariaTankIdentity::IsReleased(KeptId));

		TestTrue(TEXT("The sublevel's file can be restored from the copy"), IFileManager::Get().Copy(*RestorableFile, *BackupFile) == COPY_OK);
		const ULevelStreaming* Reloaded = UEditorLevelUtils::AddLevelToWorld(Level, *RestorablePackageName, ULevelStreamingAlwaysLoaded::StaticClass());
		ULevel* ReloadedLevel = Reloaded ? Reloaded->GetLoadedLevel() : nullptr;
		const bool bHoldsTank = ReloadedLevel && ReloadedLevel->Actors.ContainsByPredicate([&KeptId](const AActor* Actor)
		{
			const AAquariaTankActor* Tank = Cast<AAquariaTankActor>(Actor);
			return Tank && Tank->GetTankId() == KeptId;
		});
		TestTrue(TEXT("The sublevel loads again from its restored file, with the tank"), bHoldsTank);
		TestFalse(TEXT("Loading a level file that holds a cut tank takes its id back (not released)"), AquariaTankIdentity::IsReleased(KeptId));
		TestTrue(TEXT("Then a paste of the cut tank, even into another map, makes a copy"), IsNewId(Paste(OtherLevel, KeptText), KeptId));
		if (ReloadedLevel)
		{
			RemoveSublevel(ReloadedLevel);
		}
	}

	// A move discarded on its source's side: a tank cut from a saved sublevel and pasted into
	// another level, with the sublevel then removed unsaved, so its file still holds the tank.
	// Deleting the moved tank releases nothing. Loaded again from its file, the sublevel brings the
	// tank back; cut there, with the sublevel saved after the cut, it moves as any cut tank does.
	// Unless the level the moved tank was deleted from leaves unsaved first: it was saved with the
	// tank, so its file holds the tank too, and a paste makes a copy.
	for (const bool bDestinationLeaves : { false, true })
	{
		ULevel* DiscardSource = AddSublevel();
		if (!DiscardSource)
		{
			break;
		}
		AAquariaTankActor* Discarded = Place(Level, 5400.0);
		const FGuid DiscardedId = Discarded ? Discarded->GetTankId() : FGuid();
		const FString DiscardPackageName = DiscardSource->GetPackage()->GetName();
		TestTrue(TEXT("A tank is placed in a sublevel, which saves with it"), Discarded && Discarded->GetLevel() == DiscardSource && Save(DiscardSource));
		// The editor copies only actors in the current level, so the cut comes before the second
		// sublevel is added (adding one makes it the current level).
		const FString DiscardedText = Discarded ? CopyText(Level, Discarded) : FString();
		const bool bDiscardCut = Delete(Level, Discarded);
		ULevel* Destination = bDestinationLeaves ? AddSublevel() : Level->PersistentLevel.Get();
		Level->SetCurrentLevel(Destination ? Destination : Level->PersistentLevel.Get());
		AAquariaTankActor* MovedIn = bDiscardCut && Destination ? Paste(Level, DiscardedText) : nullptr;
		TestTrue(TEXT("The tank is cut from the sublevel and pasted into another level with its id (moved)"),
			MovedIn && MovedIn->GetLevel() == Destination && MovedIn->GetTankId() == DiscardedId);
		if (bDestinationLeaves && Destination)
		{
			TestTrue(TEXT("The sublevel the tank was moved into saves with it"), Save(Destination));
		}
		RemoveSublevel(DiscardSource);
		TestTrue(TEXT("The moved tank can be deleted"), Delete(Level, MovedIn));
		TestFalse(TEXT("Deleting a tank moved out of a sublevel that was then removed unsaved releases nothing"), AquariaTankIdentity::IsReleased(DiscardedId));

		const ULevelStreaming* DiscardStreaming = UEditorLevelUtils::AddLevelToWorld(Level, *DiscardPackageName, ULevelStreamingAlwaysLoaded::StaticClass());
		ULevel* DiscardReloaded = DiscardStreaming ? DiscardStreaming->GetLoadedLevel() : nullptr;
		AAquariaTankActor* Back = TankIn(DiscardReloaded, DiscardedId);
		TestTrue(TEXT("The sublevel loads again from its file, with the tank"), Back != nullptr);
		const FString BackText = Back ? CopyText(Level, Back) : FString();
		TestTrue(TEXT("The tank that came back can be cut, and the sublevel saved after the cut"), Back && Delete(Level, Back) && Save(DiscardReloaded));
		if (bDestinationLeaves)
		{
			TestTrue(TEXT("The tank that came back is released while the sublevel it had been moved into is still in the editor"), AquariaTankIdentity::IsReleased(DiscardedId));
			if (Destination)
			{
				RemoveSublevel(Destination);
			}
			TestTrue(TEXT("Once the sublevel the tank had been moved into (saved with it, not after its deletion) is removed, a paste of the tank makes a copy"),
				IsNewId(Paste(OtherLevel, BackText), DiscardedId));
		}
		else
		{
			const AAquariaTankActor* MovedAgain = Paste(OtherLevel, BackText);
			TestTrue(TEXT("A tank whose move was discarded (its sublevel removed unsaved) moves again once the sublevel is loaded again, the tank cut there and the sublevel saved"),
				MovedAgain && MovedAgain->GetTankId() == DiscardedId);
		}
		if (DiscardReloaded)
		{
			RemoveSublevel(DiscardReloaded);
		}
	}

	// The same discarded move, with the sublevel loaded again while the moved tank is still in the
	// persistent level: the sublevel's file brings back a second tank with the same id. Saved with
	// that tank in it, the sublevel's file still holds it, so once the sublevel is removed, a cut
	// and paste of the moved tank makes a copy.
	if (ULevel* EchoSource = AddSublevel())
	{
		AAquariaTankActor* Echoed = Place(Level, 5700.0);
		const FGuid EchoId = Echoed ? Echoed->GetTankId() : FGuid();
		const FString EchoPackageName = EchoSource->GetPackage()->GetName();
		TestTrue(TEXT("A tank is placed in a sublevel, which saves with it"), Echoed && Echoed->GetLevel() == EchoSource && Save(EchoSource));
		const FString EchoText = Echoed ? CopyText(Level, Echoed) : FString();
		const bool bEchoCut = Delete(Level, Echoed);
		Level->SetCurrentLevel(Level->PersistentLevel);
		AAquariaTankActor* EchoMoved = bEchoCut ? Paste(Level, EchoText) : nullptr;
		TestTrue(TEXT("The tank is cut from the sublevel and pasted into the persistent level with its id (moved)"), EchoMoved && EchoMoved->GetTankId() == EchoId);
		RemoveSublevel(EchoSource);
		const ULevelStreaming* EchoStreaming = UEditorLevelUtils::AddLevelToWorld(Level, *EchoPackageName, ULevelStreamingAlwaysLoaded::StaticClass());
		ULevel* EchoReloaded = EchoStreaming ? EchoStreaming->GetLoadedLevel() : nullptr;
		TestTrue(TEXT("The sublevel loads again with the tank its file holds, while the moved tank with the same id is in the persistent level"),
			TankIn(EchoReloaded, EchoId) && IsValid(EchoMoved));
		TestTrue(TEXT("The sublevel saves with that tank in it"), EchoReloaded && Save(EchoReloaded));
		if (EchoReloaded)
		{
			RemoveSublevel(EchoReloaded);
		}
		const FString EchoMovedText = EchoMoved ? CopyText(Level, EchoMoved) : FString();
		TestTrue(TEXT("The moved tank can be cut"), Delete(Level, EchoMoved));
		TestFalse(TEXT("A tank whose source sublevel was saved again holding a tank with its id is not released when cut"), AquariaTankIdentity::IsReleased(EchoId));
		TestTrue(TEXT("A paste of it makes a copy"), IsNewId(Paste(OtherLevel, EchoMovedText), EchoId));
	}

	// A revision-control diff loads an old revision of a level into a package of its own (flagged
	// for diffing), not the level's file. The revision may still hold a tank whose cut was saved
	// since: loading it changes nothing, so a paste of the cut tank still moves it.
	if (ULevel* Diffed = AddSublevel())
	{
		AAquariaTankActor* DiffTank = Place(Level, 6000.0);
		const FGuid DiffTankId = DiffTank ? DiffTank->GetTankId() : FGuid();
		const FString DiffedFile = FPaths::ConvertRelativePathToFull(FileOf(Diffed));
		const FString RevisionFile = FPaths::ConvertRelativePathToFull(FPaths::DiffDir() / FPaths::GetBaseFilename(DiffedFile) + TEXT("_Revision") + FPackageName::GetMapPackageExtension());
		SavedFiles.Add(RevisionFile);
		TestTrue(TEXT("The sublevel saves with its tank, and a copy of its file is kept as an old revision"),
			DiffTank && DiffTank->GetLevel() == Diffed && Save(Diffed) && IFileManager::Get().Copy(*RevisionFile, *DiffedFile) == COPY_OK);
		const FString DiffTankText = DiffTank ? CopyText(Level, DiffTank) : FString();
		TestTrue(TEXT("The tank can be cut, and the sublevel saved after the cut"), Delete(Level, DiffTank) && Save(Diffed));
		UPackage* RevisionPackage = DiffUtils::LoadPackageForDiff(FPackagePath::FromLocalPath(RevisionFile), FPackagePath::FromLocalPath(DiffedFile));
		const UWorld* RevisionWorld = RevisionPackage ? UWorld::FindWorldInPackage(RevisionPackage) : nullptr;
		TestTrue(TEXT("The old revision loads as a diff loads it, with the tank"),
			RevisionPackage && RevisionPackage->HasAnyPackageFlags(PKG_ForDiffing) && RevisionWorld && TankIn(RevisionWorld->PersistentLevel, DiffTankId));
		TestTrue(TEXT("Loading an old revision of a level for a diff keeps a saved cut from it"), AquariaTankIdentity::IsReleased(DiffTankId));
		if (RevisionPackage)
		{
			UPackageTools::UnloadPackages(TArray<UPackage*>{ RevisionPackage });
		}
		RemoveSublevel(Diffed);
		const AAquariaTankActor* DiffArrived = Paste(OtherLevel, DiffTankText);
		TestTrue(TEXT("Then a paste of the cut tank, even into another map, moves it"), DiffArrived && DiffArrived->GetTankId() == DiffTankId);
	}

	// Only the user's saves of a level into its own file count for a cut from it. An autosave does
	// not (the editor writes its autosaves elsewhere; this one is written into the level's own
	// file, so only the autosave flag tells it apart), and neither does a save of the level into
	// another file. Removed after either, the level leaves unsaved: a paste of the cut tank makes a
	// copy.
	for (const bool bAutosave : { true, false })
	{
		ULevel* Filtered = AddSublevel();
		if (!Filtered)
		{
			break;
		}
		AAquariaTankActor* FilteredTank = Place(Level, bAutosave ? 6300.0 : 6600.0);
		const FGuid FilteredId = FilteredTank ? FilteredTank->GetTankId() : FGuid();
		const FString FilteredText = FilteredTank ? CopyText(Level, FilteredTank) : FString();
		TestTrue(TEXT("A tank placed in a sublevel can be cut"), FilteredTank && FilteredTank->GetLevel() == Filtered && Delete(Level, FilteredTank));
		const FString OwnFile = FileOf(Filtered);
		const bool bWritten = bAutosave
			? SaveInto(Filtered, OwnFile, TEXT("AUTOSAVING=true KEEPDIRTY=true"))
			: SaveInto(Filtered, FPaths::GetPath(OwnFile) / FPaths::GetBaseFilename(OwnFile) + TEXT("_Elsewhere") + FPackageName::GetMapPackageExtension(), TEXT("AUTOSAVING=false KEEPDIRTY=false"));
		TestTrue(bAutosave ? TEXT("The sublevel autosaves into its own file after the cut") : TEXT("The sublevel saves into another file after the cut"), bWritten);
		TestTrue(TEXT("The cut tank stays released"), AquariaTankIdentity::IsReleased(FilteredId));
		RemoveSublevel(Filtered);
		TestTrue(bAutosave ? TEXT("An autosave does not save a cut: the sublevel removed after it leaves unsaved, and a paste of the tank makes a copy")
			: TEXT("A save of a level into another file does not save a cut: the sublevel removed after it leaves unsaved, and a paste of the tank makes a copy"),
			IsNewId(Paste(OtherLevel, FilteredText), FilteredId));
	}

	// A revision-control revert, or the Content Browser's Reload, reloads a level in place: the
	// editor takes the level out of its world, loads its package again from its file (the old
	// package is renamed and marked replaced first) and puts the new level in its place.
	// UPackageTools::ReloadPackages does that only for the editor's own world, so the test runs the
	// same steps on its world. A reload finds each object again by name, and a level the editor
	// saves is named after its file (UWorld::PostLoad names a loaded one so too), so the test names
	// this one so before saving it. Here the reload discards an unsaved cut, so the tank is back;
	// cut there again, with the level saved after the cut, it moves as any cut tank does.
	if (ULevel* Reverted = AddSublevel())
	{
		UWorld* RevertWorld = CastChecked<UWorld>(Reverted->GetOuter());
		TestTrue(TEXT("The sublevel is named after its file"), RevertWorld->Rename(*FPackageName::GetLongPackageAssetName(Reverted->GetPackage()->GetName()),
			nullptr, REN_NonTransactional | REN_DontCreateRedirectors));
		AAquariaTankActor* RevertTank = Place(Level, 6900.0);
		const FGuid RevertId = RevertTank ? RevertTank->GetTankId() : FGuid();
		TestTrue(TEXT("A tank is placed in a sublevel, which saves with it"), RevertTank && RevertTank->GetLevel() == Reverted && Save(Reverted));
		TestTrue(TEXT("The tank can be cut (the cut not saved)"), Delete(Level, RevertTank) && AquariaTankIdentity::IsReleased(RevertId));
		ULevelStreaming* RevertStreaming = nullptr;
		for (ULevelStreaming* Candidate : Level->GetStreamingLevels())
		{
			RevertStreaming = Candidate && Candidate->GetLoadedLevel() == Reverted ? Candidate : RevertStreaming;
		}
		ULevel* RevertedAgain = nullptr;
		if (TestNotNull(TEXT("The sublevel has a streaming level"), RevertStreaming))
		{
			const TWeakObjectPtr<ULevel> RevertedAlive(Reverted);
			Level->SetCurrentLevel(Level->PersistentLevel);
			ClearUndoHistory();
			TArray<UPackage*> ReloadedPackages;
			{
				TGuardValueAccessors<bool> EditorLoadingGuard(UE::GetIsEditorLoadingPackage, UE::SetIsEditorLoadingPackage, true);
				Reverted->ReleaseRenderingResources();
				Level->RemoveFromWorld(Reverted);
				RevertStreaming->RemoveLevelFromCollectionForReload();
				ULevelStreaming::RemoveLevelAnnotation(Reverted);
				{
					GEditor->ResetAllSelectionSets();
					FGlobalComponentReregisterContext ReregisterContext;
					TArray<FReloadPackageData> ToReload{ FReloadPackageData(Reverted->GetPackage(), LOAD_None) };
					::ReloadPackages(ToReload, ReloadedPackages, 500);
				}
				RevertedAgain = ReloadedPackages.Num() == 1 && ReloadedPackages[0] ? RevertStreaming->GetLoadedLevel() : nullptr;
				if (RevertedAgain && RevertedAgain->GetPackage() == ReloadedPackages[0])
				{
					ULevelStreaming::LevelAnnotations.AddAnnotation(RevertedAgain, ULevelStreaming::FLevelAnnotation(RevertStreaming));
					Level->AddToWorld(RevertedAgain, RevertStreaming->LevelTransform, false);
					RevertStreaming->AddLevelToCollectionAfterReload();
				}
				else
				{
					RevertedAgain = nullptr;
				}
			}
			if (!TestNotNull(TEXT("The sublevel's package reloads in place"), RevertedAgain))
			{
				// Leave no streaming level without its level (the world's teardown would trip on it).
				const TWeakObjectPtr<ULevelStreaming> RevertStreamingAlive(RevertStreaming);
				if (RevertedAlive.IsValid())
				{
					RemoveSublevel(RevertedAlive.Get());
				}
				if (RevertStreamingAlive.IsValid() && !RevertStreamingAlive->GetLoadedLevel())
				{
					Level->RemoveStreamingLevel(RevertStreamingAlive.Get());
				}
			}
		}
		AAquariaTankActor* RevertBack = TankIn(RevertedAgain, RevertId);
		TestTrue(TEXT("The sublevel reloaded in place holds the tank again"), RevertBack != nullptr);
		TestFalse(TEXT("Reloading the sublevel takes the cut tank's id back (not released)"), AquariaTankIdentity::IsReleased(RevertId));
		if (RevertedAgain)
		{
			Level->SetCurrentLevel(RevertedAgain);
		}
		const FString RevertText = RevertBack ? CopyText(Level, RevertBack) : FString();
		TestTrue(TEXT("The tank that came back can be cut, and the sublevel saved after the cut"), RevertBack && Delete(Level, RevertBack) && Save(RevertedAgain));
		TestTrue(TEXT("A tank cut again from a sublevel reloaded in place is released"), AquariaTankIdentity::IsReleased(RevertId));
		if (RevertedAgain)
		{
			RemoveSublevel(RevertedAgain);
		}
		const AAquariaTankActor* RevertArrived = Paste(OtherLevel, RevertText);
		TestTrue(TEXT("Then a paste of it, even into another map, moves it"), RevertArrived && RevertArrived->GetTankId() == RevertId);
	}

	// A level can be loaded only as an asset, outside any editor world (the local side of a
	// revision-control diff, changelist validation, a script). Its file may hold a tank whose move
	// was discarded, and the editor would not see that level leave, so it does not take the place
	// of the lost level: a cut and paste of the moved tank still makes a copy.
	if (ULevel* AssetSource = AddSublevel())
	{
		AAquariaTankActor* AssetTank = Place(Level, 7200.0);
		const FGuid AssetTankId = AssetTank ? AssetTank->GetTankId() : FGuid();
		const FString AssetPackageName = AssetSource->GetPackage()->GetName();
		TestTrue(TEXT("A tank is placed in a sublevel, which saves with it"), AssetTank && AssetTank->GetLevel() == AssetSource && Save(AssetSource));
		const FString AssetTankText = AssetTank ? CopyText(Level, AssetTank) : FString();
		const bool bAssetCut = Delete(Level, AssetTank);
		Level->SetCurrentLevel(Level->PersistentLevel);
		AAquariaTankActor* AssetMoved = bAssetCut ? Paste(Level, AssetTankText) : nullptr;
		TestTrue(TEXT("The tank is cut from the sublevel and pasted into the persistent level with its id (moved)"), AssetMoved && AssetMoved->GetTankId() == AssetTankId);
		RemoveSublevel(AssetSource);
		UPackage* AssetPackage = LoadPackage(nullptr, *AssetPackageName, LOAD_None);
		const UWorld* AssetWorld = AssetPackage ? UWorld::FindWorldInPackage(AssetPackage) : nullptr;
		TestTrue(TEXT("The sublevel's package loads as an asset, outside any editor world, with the tank"),
			AssetWorld && AssetWorld->WorldType != EWorldType::Editor && TankIn(AssetWorld->PersistentLevel, AssetTankId));
		const FString AssetMovedText = AssetMoved ? CopyText(Level, AssetMoved) : FString();
		TestTrue(TEXT("The moved tank can be cut"), Delete(Level, AssetMoved));
		TestFalse(TEXT("A level loaded only as an asset does not take the lost sublevel's place: the moved tank is not released when cut"), AquariaTankIdentity::IsReleased(AssetTankId));
		TestTrue(TEXT("A paste of it makes a copy"), IsNewId(Paste(OtherLevel, AssetMovedText), AssetTankId));
		if (AssetPackage)
		{
			UPackageTools::UnloadPackages(TArray<UPackage*>{ AssetPackage });
		}
	}

	// A tank moved twice, from one sublevel into a second (saved with it) and on into the
	// persistent level, with both sublevels then removed unsaved: both files still hold the tank.
	// Loading the first again and cutting the tank there settles only the first; the second's file
	// still holds it, so a paste makes a copy.
	if (ULevel* FirstSource = AddSublevel())
	{
		AAquariaTankActor* Wanderer = Place(Level, 7500.0);
		const FGuid WandererId = Wanderer ? Wanderer->GetTankId() : FGuid();
		const FString FirstSourcePackageName = FirstSource->GetPackage()->GetName();
		TestTrue(TEXT("A tank is placed in a sublevel, which saves with it"), Wanderer && Wanderer->GetLevel() == FirstSource && Save(FirstSource));
		const FString WandererText = Wanderer ? CopyText(Level, Wanderer) : FString();
		const bool bFirstCut = Delete(Level, Wanderer);
		ULevel* SecondSource = AddSublevel();
		AAquariaTankActor* InSecond = bFirstCut && SecondSource ? Paste(Level, WandererText) : nullptr;
		TestTrue(TEXT("The tank is moved into a second sublevel with its id, which saves with it"),
			InSecond && InSecond->GetLevel() == SecondSource && InSecond->GetTankId() == WandererId && Save(SecondSource));
		const FString SecondText = InSecond ? CopyText(Level, InSecond) : FString();
		const bool bSecondCut = Delete(Level, InSecond);
		Level->SetCurrentLevel(Level->PersistentLevel);
		AAquariaTankActor* InPersistent = bSecondCut ? Paste(Level, SecondText) : nullptr;
		TestTrue(TEXT("Then into the persistent level, with its id"), InPersistent && InPersistent->GetTankId() == WandererId);
		RemoveSublevel(FirstSource);
		if (SecondSource)
		{
			RemoveSublevel(SecondSource);
		}
		TestTrue(TEXT("The tank moved out of two sublevels removed unsaved can be deleted"), Delete(Level, InPersistent));
		const ULevelStreaming* FirstAgainStreaming = UEditorLevelUtils::AddLevelToWorld(Level, *FirstSourcePackageName, ULevelStreamingAlwaysLoaded::StaticClass());
		ULevel* FirstAgain = FirstAgainStreaming ? FirstAgainStreaming->GetLoadedLevel() : nullptr;
		AAquariaTankActor* WandererBack = TankIn(FirstAgain, WandererId);
		TestTrue(TEXT("The first sublevel loads again from its file, with the tank"), WandererBack != nullptr);
		if (FirstAgain)
		{
			Level->SetCurrentLevel(FirstAgain);
		}
		const FString WandererBackText = WandererBack ? CopyText(Level, WandererBack) : FString();
		TestTrue(TEXT("The tank that came back can be cut, and the first sublevel saved after the cut"), WandererBack && Delete(Level, WandererBack) && Save(FirstAgain));
		TestFalse(TEXT("Loading the first sublevel again does not settle the second: the tank is not released"), AquariaTankIdentity::IsReleased(WandererId));
		if (FirstAgain)
		{
			RemoveSublevel(FirstAgain);
		}
		TestTrue(TEXT("A paste of it makes a copy, since the second sublevel's file still holds the tank"), IsNewId(Paste(OtherLevel, WandererBackText), WandererId));
	}

	// With one file per actor (World Partition), a tank has a package of its own. Saving its level
	// writes the files of new and changed tanks, and deletes the file of a tank deleted from it,
	// reporting the deletion first (FEditorDelegates::OnPackageDeleted); a package that was never
	// written is dropped without either. A tank pasted into such a level gets a new package. The
	// test levels keep one file per level, so the test gives each tank a package of its own and
	// does what such a save does: it writes a tank's package into its own file with the editor's
	// SavePackage command, and broadcasts the deletion event and deletes the file. First a tank is
	// cut and pasted back into its level, the level is saved, and the pasted tank is cut and the
	// level saved again: the pasted tank does not keep the deleted tank's file. Then a tank is cut,
	// pasted back and cut again before the level is saved: the package it was pasted into was never
	// written, so no file holds it there.
	auto OwnFileOf = [](const UPackage* Package) { return Package ? FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()) : FString(); };
	auto WriteOwnFile = [&SavedFiles](UPackage* Package, const FString& File)
	{
		if (!Package || File.IsEmpty())
		{
			return false;
		}
		if (!SavedFiles.Contains(File))
		{
			IFileManager::Get().Delete(*File, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
		}
		SavedFiles.AddUnique(File);
		return GEditor->Exec(nullptr, *FString::Printf(TEXT("OBJ SAVEPACKAGE PACKAGE=\"%s\" FILE=\"%s\" SILENT=true AUTOSAVING=false KEEPDIRTY=false"), *Package->GetName(), *File))
			&& IFileManager::Get().FileExists(*File);
	};
	auto DeleteOwnFile = [](UPackage* Package, const FString& File)
	{
		if (!Package || !IFileManager::Get().FileExists(*File))
		{
			return false;
		}
		FEditorDelegates::OnPackageDeleted.Broadcast(Package);
		return IFileManager::Get().Delete(*File, /*RequireExists*/ true, /*EvenReadOnly*/ true, /*Quiet*/ true);
	};
	auto PasteIntoOwnPackage = [&](const FString& Text) -> AAquariaTankActor*
	{
		AAquariaTankActor* PastedOwn = Paste(Level, Text);
		if (PastedOwn)
		{
			PastedOwn->SetPackageExternal(true);
		}
		return PastedOwn;
	};
	if (ULevel* OwnFiles = AddSublevel())
	{
		AAquariaTankActor* Packaged = Place(Level, 7800.0);
		const FGuid PackagedId = Packaged ? Packaged->GetTankId() : FGuid();
		if (Packaged)
		{
			Packaged->SetPackageExternal(true);
		}
		TStrongObjectPtr<UPackage> TankPackage(Packaged ? Packaged->GetPackage() : nullptr);
		const FString TankFile = OwnFileOf(TankPackage.Get());
		TestTrue(TEXT("A tank in a sublevel is given a package of its own, saved into its own file"),
			Packaged && Packaged->GetLevel() == OwnFiles && Packaged->IsPackageExternal() && TankPackage.IsValid() && TankPackage.Get() != OwnFiles->GetPackage()
			&& WriteOwnFile(TankPackage.Get(), TankFile));
		const FString PackagedText = Packaged ? CopyText(Level, Packaged) : FString();
		const bool bPackagedCut = Delete(Level, Packaged);
		AAquariaTankActor* PastedBack = bPackagedCut ? PasteIntoOwnPackage(PackagedText) : nullptr;
		TStrongObjectPtr<UPackage> PastedPackage(PastedBack ? PastedBack->GetPackage() : nullptr);
		const FString PastedFile = OwnFileOf(PastedPackage.Get());
		TestTrue(TEXT("The tank is cut and pasted back into the same level with its id, in another package of its own"),
			PastedBack && PastedBack->GetLevel() == OwnFiles && PastedBack->GetTankId() == PackagedId && PastedBack->IsPackageExternal()
			&& PastedPackage.IsValid() && PastedPackage.Get() != TankPackage.Get() && PastedPackage.Get() != OwnFiles->GetPackage());
		TestTrue(TEXT("Saving the level deletes the cut tank's own file and writes the pasted tank's"),
			DeleteOwnFile(TankPackage.Get(), TankFile) && WriteOwnFile(PastedPackage.Get(), PastedFile) && Save(OwnFiles));
		TankPackage.Reset();
		const FString PastedBackText = PastedBack ? CopyText(Level, PastedBack) : FString();
		TestTrue(TEXT("The pasted tank can be cut, and the level saved after the cut (deleting its own file)"),
			PastedBack && Delete(Level, PastedBack) && DeleteOwnFile(PastedPackage.Get(), PastedFile) && Save(OwnFiles));
		PastedPackage.Reset();

		AAquariaTankActor* Unwritten = Place(Level, 8100.0);
		const FGuid UnwrittenId = Unwritten ? Unwritten->GetTankId() : FGuid();
		if (Unwritten)
		{
			Unwritten->SetPackageExternal(true);
		}
		TStrongObjectPtr<UPackage> UnwrittenPackage(Unwritten ? Unwritten->GetPackage() : nullptr);
		const FString UnwrittenFile = OwnFileOf(UnwrittenPackage.Get());
		TestTrue(TEXT("Another tank is given a package of its own, saved into its own file"),
			Unwritten && Unwritten->GetLevel() == OwnFiles && UnwrittenPackage.IsValid() && UnwrittenPackage.Get() != OwnFiles->GetPackage()
			&& WriteOwnFile(UnwrittenPackage.Get(), UnwrittenFile));
		const FString UnwrittenText = Unwritten ? CopyText(Level, Unwritten) : FString();
		const bool bUnwrittenCut = Delete(Level, Unwritten);
		AAquariaTankActor* UnwrittenBack = bUnwrittenCut ? PasteIntoOwnPackage(UnwrittenText) : nullptr;
		const FString UnwrittenBackText = UnwrittenBack ? CopyText(Level, UnwrittenBack) : FString();
		const FString UnwrittenBackFile = UnwrittenBack ? OwnFileOf(UnwrittenBack->GetPackage()) : FString();
		TestTrue(TEXT("It is cut, pasted back into a new package of its own and cut again before the level is saved"),
			UnwrittenBack && UnwrittenBack->GetTankId() == UnwrittenId && UnwrittenBack->IsPackageExternal() && UnwrittenBack->GetPackage() != UnwrittenPackage.Get()
			&& Delete(Level, UnwrittenBack));
		TestTrue(TEXT("Then saving the level deletes the first tank's own file; the package it was pasted into was never written"),
			DeleteOwnFile(UnwrittenPackage.Get(), UnwrittenFile) && Save(OwnFiles) && !UnwrittenBackFile.IsEmpty() && !IFileManager::Get().FileExists(*UnwrittenBackFile));
		UnwrittenPackage.Reset();
		RemoveSublevel(OwnFiles);
		const AAquariaTankActor* PackagedArrived = Paste(OtherLevel, PastedBackText);
		TestTrue(TEXT("Once saving the level has deleted the cut tank's own file, the tank pasted back into its level is not counted as holding it: after a saved cut, a paste moves it"),
			PackagedArrived && PackagedArrived->GetTankId() == PackagedId);
		const AAquariaTankActor* UnwrittenArrived = Paste(OtherLevel, UnwrittenBackText);
		TestTrue(TEXT("A tank cut from a package of its own that was never written leaves no file holding it: after the level is saved, a paste moves it"),
			UnwrittenArrived && UnwrittenArrived->GetTankId() == UnwrittenId);
	}
	LevelPackage->SetDirtyFlag(bWasDirty);

	ClearUndoHistory();
	OtherWorld.End(*this);
	World.End(*this);
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankStandTest, "Aquaria.World.TankStandReachesTheFloor", AquariaTest::Flags)

bool FAquariaTankStandTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	// An editor world: a placed tank draws its layout, and nothing simulates (so a stand too low
	// for the canister is still drawn, without the simulation refusing to start).
	AquariaTest::FWorld World;
	if (!World.Begin(*this, EWorldType::Editor))
	{
		return false;
	}
	const FContent Content;
	// Places a tank with the slice geometry (or Geometry) and the test filter (or Model).
	auto PlaceWith = [&](double Y, const FAquariaTankGeometry* Geometry, UAquariaFilterModelDefinition* Model) -> AAquariaTankActor*
	{
		const FTransform Transform(FVector(0.0, Y, 0.0));
		AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
		if (!TestNotNull(TEXT("The tank spawns"), Tank))
		{
			return nullptr;
		}
		Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
		if (Geometry)
		{
			Tank->Setup.Geometry = *Geometry;
		}
		Tank->GetFilter()->FilterModel = Model ? Model : Content.Filter.Get();
		Tank->FinishSpawning(Transform);
		return Tank;
	};
	auto Place = [&](double StandCm, double Y)
	{
		FAquariaTankGeometry Geometry;
		Geometry.StandHeightCm = StandCm;
		return PlaceWith(Y, &Geometry, nullptr);
	};
	// The stand's cubes, tank-local (the stand's instances are in the tank's frame).
	auto StandBoxes = [](const AAquariaTankActor& Tank)
	{
		TArray<FBox> Boxes;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Instanced(&Tank);
		for (const UInstancedStaticMeshComponent* Component : Instanced)
		{
			if (Component->GetFName() != FName(TEXT("Stand")))
			{
				continue;
			}
			for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index)
			{
				FTransform Transform;
				Component->GetInstanceTransform(Index, Transform, /*bWorldSpace*/ false);
				Boxes.Add(FBox::BuildAABB(Transform.GetLocation(), 0.5 * 100.0 * Transform.GetScale3D()));
			}
		}
		return Boxes;
	};
	// How the canister and pump head (upright cylinders, as the filter layout draws them) sit in the
	// drawn cabinet: how many cabinet parts cut into them, how many are upright, and whether the
	// canister stands on a drawn part (the shelf).
	struct FCanisterInCabinet
	{
		int32 Cuts = 0;
		int32 Upright = 0;
		bool bOnShelf = false;
	};
	auto CanisterInCabinet = [&StandBoxes](const AAquariaTankActor& Tank)
	{
		const TArray<FBox> Boxes = StandBoxes(Tank);
		const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Tank.Setup.Geometry, Tank.GetFilter()->FilterModel.Get());
		FCanisterInCabinet Result;
		double CanisterBottom = TNumericLimits<double>::Max();
		FVector CanisterAxis = FVector::ZeroVector;
		for (const FAquariaFilterPart& Part : Layout.Parts)
		{
			if (Part.Group != EAquariaFilterPartGroup::Canister)
			{
				continue;
			}
			Result.Upright += Part.Start.X == Part.End.X && Part.Start.Y == Part.End.Y ? 1 : 0;
			const double Bottom = FMath::Min(Part.Start.Z, Part.End.Z);
			const double Top = FMath::Max(Part.Start.Z, Part.End.Z);
			if (Bottom < CanisterBottom)
			{
				CanisterBottom = Bottom;
				CanisterAxis = Part.Start;
			}
			for (const FBox& Box : Boxes)
			{
				// An upright cylinder cuts into a box when their heights overlap and its disc reaches
				// into the box's footprint (the axis's distance to the footprint is under the radius).
				const double OverlapZ = FMath::Min(Top, Box.Max.Z) - FMath::Max(Bottom, Box.Min.Z);
				const double OffX = FMath::Max3(Box.Min.X - Part.Start.X, 0.0, Part.Start.X - Box.Max.X);
				const double OffY = FMath::Max3(Box.Min.Y - Part.Start.Y, 0.0, Part.Start.Y - Box.Max.Y);
				Result.Cuts += OverlapZ > 1e-6 && FMath::Sqrt(FMath::Square(OffX) + FMath::Square(OffY)) < Part.RadiusCm - 1e-6 ? 1 : 0;
			}
		}
		Result.bOnShelf = Boxes.ContainsByPredicate([CanisterBottom, &CanisterAxis](const FBox& Box)
		{
			return FMath::IsNearlyEqual(Box.Max.Z, CanisterBottom, 1e-6) && Box.Min.X <= CanisterAxis.X && CanisterAxis.X <= Box.Max.X && Box.Min.Y <= CanisterAxis.Y && CanisterAxis.Y <= Box.Max.Y;
		});
		return Result;
	};

	// No stand: the tank stands on the floor, and nothing is drawn under it.
	double Y = 0.0;
	if (const AAquariaTankActor* Tank = Place(0.0, Y))
	{
		TestTrue(TEXT("Without a stand nothing is drawn under the tank"), StandBoxes(*Tank).Num() == 0);
		TestEqual(TEXT("Without a stand the floor is under the bottom glass"), Tank->Setup.Geometry.GetFloorZ(), -Tank->Setup.Geometry.GlassThicknessCm, 1e-9);
		// The editor's preview keeps the engine's cylinders (M41): no part is drawn with its own mesh,
		// and no art mesh is made.
		int32 Parts = 0;
		bool bAllCylinders = true;
		for (int32 Drawing = 0; Drawing < static_cast<int32>(EAquariaEquipmentDrawing::Count); ++Drawing)
		{
			const TArray<EAquariaPartArt>& Arts = Tank->GetDrawnPartArts(static_cast<EAquariaEquipmentDrawing>(Drawing));
			Parts += Arts.Num();
			bAllCylinders &= !Arts.ContainsByPredicate([](EAquariaPartArt Art) { return Art != EAquariaPartArt::None; });
		}
		for (int32 Art = 1; Art < AquariaEquipmentArt::ArtCount; ++Art)
		{
			bAllCylinders &= Tank->GetEquipmentArtMesh(static_cast<EAquariaPartArt>(Art)) == nullptr;
		}
		TestTrue(FString::Printf(TEXT("The editor's preview draws the equipment (%d parts) as cylinders, with no art mesh"), Parts),
			Parts > 0 && Parts == Tank->CountDrawnParts(EAquariaEquipmentDrawing::Filter) + Tank->CountDrawnParts(EAquariaEquipmentDrawing::Heater)
				+ Tank->CountDrawnParts(EAquariaEquipmentDrawing::Light) + Tank->CountDrawnParts(EAquariaEquipmentDrawing::AirPump) + Tank->CountDrawnParts(EAquariaEquipmentDrawing::Feeder)
			&& bAllCylinders);
	}
	Y += 400.0;

	// Too low for a cabinet (shelf 6 cm + top board 3 cm): one solid plinth from the floor to the
	// tank's bottom glass, so the tank never floats.
	for (const double StandCm : { 6.0, 9.0 })
	{
		const AAquariaTankActor* Tank = Place(StandCm, Y);
		Y += 400.0;
		if (!Tank)
		{
			continue;
		}
		const FAquariaTankGeometry& Geometry = Tank->Setup.Geometry;
		const FBox Outer = Geometry.GetOuterBox();
		const FBox Plinth(FVector(Outer.Min.X, Outer.Min.Y, Geometry.GetFloorZ()), FVector(Outer.Max.X, Outer.Max.Y, -Geometry.GlassThicknessCm));
		const TArray<FBox> Boxes = StandBoxes(*Tank);
		TestTrue(FString::Printf(TEXT("A %g cm stand is one plinth from the floor to the bottom glass"), StandCm),
			Boxes.Num() == 1 && Boxes[0].Min.Equals(Plinth.Min, 1e-6) && Boxes[0].Max.Equals(Plinth.Max, 1e-6));
	}

	// Taller: the open-front cabinet (top board, shelf, two sides, back), from the floor up to the
	// bottom glass.
	for (const double StandCm : { 9.5, 80.0 })
	{
		const AAquariaTankActor* Tank = Place(StandCm, Y);
		Y += 400.0;
		if (!Tank)
		{
			continue;
		}
		const FAquariaTankGeometry& Geometry = Tank->Setup.Geometry;
		const FBox Outer = Geometry.GetOuterBox();
		const TArray<FBox> Boxes = StandBoxes(*Tank);
		FBox Extent(ForceInit);
		bool bPartsInPlace = true;
		for (const FBox& Box : Boxes)
		{
			Extent += Box;
			const FVector Size = Box.GetSize();
			bPartsInPlace &= Size.X > 0.0 && Size.Y > 0.0 && Size.Z > 0.0
				&& Box.Min.X >= Outer.Min.X - 1e-6 && Box.Max.X <= Outer.Max.X + 1e-6 && Box.Min.Y >= Outer.Min.Y - 1e-6 && Box.Max.Y <= Outer.Max.Y + 1e-6
				&& Box.Min.Z >= Geometry.GetFloorZ() - 1e-6 && Box.Max.Z <= -Geometry.GlassThicknessCm + 1e-6;
		}
		TestTrue(FString::Printf(TEXT("A %g cm stand is a cabinet of five parts from the floor to the bottom glass"), StandCm),
			Boxes.Num() == 5 && FMath::IsNearlyEqual(Extent.Min.Z, Geometry.GetFloorZ(), 1e-6) && FMath::IsNearlyEqual(Extent.Max.Z, -Geometry.GlassThicknessCm, 1e-6));
		TestTrue(FString::Printf(TEXT("Each part of the %g cm cabinet has a size and lies under the tank, above the floor"), StandCm), bPartsInPlace);

		// Where the canister fits (CheckFitsStand), the drawn canister and pump head (upright
		// cylinders) stand on a drawn part (the shelf) and cut into none.
		TArray<FString> Errors;
		if (!UAquariaFilterComponent::CheckFitsStand(Geometry, *Content.Filter, Errors))
		{
			continue;
		}
		const FCanisterInCabinet Fit = CanisterInCabinet(*Tank);
		TestEqual(FString::Printf(TEXT("The %g cm cabinet's canister and pump head are drawn upright"), StandCm), Fit.Upright, 2);
		TestTrue(FString::Printf(TEXT("The canister stands on the %g cm cabinet's drawn shelf"), StandCm), Fit.bOnShelf);
		TestEqual(FString::Printf(TEXT("No part of the %g cm cabinet cuts into the canister or its pump head"), StandCm), Fit.Cuts, 0);
	}

	// At each limit of CheckFitsStand (the widest canister for the tank's depth, the widest for its
	// width, the tallest for the stand), with thin and thick glass, the drawn cabinet just holds the
	// canister; 0.01 cm past the limit the check rejects it and a drawn part cuts into it.
	enum class ELimit { Depth, Width, Height };
	for (const double GlassCm : { 1.0, 3.0 })
	{
		for (const ELimit Limit : { ELimit::Depth, ELimit::Width, ELimit::Height })
		{
			for (const double PastCm : { 0.0, 0.01 })
			{
				using namespace AquariaStandLayout;
				// Tank sizes where only the limit tested binds: a shallow wide tank, a narrow deep one,
				// and the slice tank on a lower stand.
				FAquariaTankGeometry Geometry;
				Geometry.GlassThicknessCm = GlassCm;
				Geometry.InteriorWidthCm = Limit == ELimit::Width ? 40.0 : 120.0;
				Geometry.InteriorDepthCm = Limit == ELimit::Depth ? 30.0 : 45.0;
				Geometry.StandHeightCm = Limit == ELimit::Height ? 60.0 : 80.0;
				const double DepthLimit = Geometry.InteriorDepthCm + 2.0 * GlassCm - 2.0 * BackPanelCm;
				const double WidthLimit = Geometry.InteriorWidthCm + GlassCm - CanisterInsetFromRightCm - SidePanelCm;
				const double TallLimit = Geometry.StandHeightCm - ShelfCm - PumpHeadCm - TopBoardCm;
				const double Across = Limit == ELimit::Depth ? DepthLimit + PastCm : Limit == ELimit::Width ? WidthLimit + PastCm : 20.0;
				const double Tall = Limit == ELimit::Height ? TallLimit + PastCm : 30.0;
				const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
				Model->FootprintCm = FVector(Across, Across, Tall);
				TArray<FString> Errors;
				const bool bFits = UAquariaFilterComponent::CheckFitsStand(Geometry, *Model, Errors);
				const AAquariaTankActor* Tank = PlaceWith(Y, &Geometry, Model.Get());
				Y += 400.0;
				if (!Tank)
				{
					continue;
				}
				const FCanisterInCabinet Fit = CanisterInCabinet(*Tank);
				const TCHAR* LimitName = Limit == ELimit::Depth ? TEXT("depth") : Limit == ELimit::Width ? TEXT("width") : TEXT("stand height");
				const FString Case = FString::Printf(TEXT("A %g x %g cm canister in a %g x %g cm tank (glass %g cm) on a %g cm stand"),
					Across, Tall, Geometry.InteriorWidthCm, Geometry.InteriorDepthCm, GlassCm, Geometry.StandHeightCm);
				if (PastCm == 0.0)
				{
					TestTrue(FString::Printf(TEXT("%s, at the %s limit, fits and is drawn on the shelf with no cabinet part cutting into it [%s]"), *Case, LimitName, *FString::Join(Errors, TEXT(" | "))),
						bFits && Fit.Cuts == 0 && Fit.Upright == 2 && Fit.bOnShelf);
				}
				else
				{
					TestTrue(FString::Printf(TEXT("%s, 0.01 cm past the %s limit, is rejected and a drawn cabinet part cuts into it"), *Case, LimitName), !bFits && Fit.Cuts > 0);
				}
			}
		}
	}
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Camera, controller and HUD

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraPawnTest, "Aquaria.World.CameraPawnFramesTank", AquariaTest::Flags)

bool FAquariaCameraPawnTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AddExpectedMessagePlain(TEXT("no aquarium in the level to look at."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}

	// Without a tank the camera warns and stays usable.
	AAquariaCameraPawn* Lonely = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, 0.0, 170.0), FRotator::ZeroRotator);
	if (TestNotNull(TEXT("A camera pawn spawns"), Lonely))
	{
		TestNull(TEXT("With no tank, nothing is focused"), Lonely->GetFocusedTank());
		Lonely->Orbit(20.0, -5.0);
		Lonely->Zoom(2.0);
		Lonely->ResetView();
		World.Tick(0.2);
		TestFalse(TEXT("With no tank the camera stays finite"), Lonely->GetCamera()->GetComponentLocation().ContainsNaN());
		Lonely->Destroy();
	}

	// A tank turned 35 degrees, away from the world origin.
	const FContent Content;
	const double TankYaw = 35.0;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FRotator(0.0, TankYaw, 0.0), FVector(300.0, -200.0, 81.0)));
	AAquariaCameraPawn* Pawn = Tank ? World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, 0.0, 170.0), FRotator::ZeroRotator) : nullptr;
	if (!Tank || !TestNotNull(TEXT("A camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("At BeginPlay the camera focuses the nearest tank"), Pawn->GetFocusedTank() == Tank);
	World.Tick(0.1);

	const UCameraComponent* Camera = Pawn->GetCamera();
	const FVector CameraLocation = Camera->GetComponentLocation();
	const FVector Local = Tank->GetActorTransform().InverseTransformPosition(CameraLocation);
	const FBox Outer = Tank->Setup.Geometry.GetOuterBox();
	TestTrue(FString::Printf(TEXT("The camera starts in front of the tank (tank-local %s)"), *Local.ToString()), Local.X < Outer.Min.X - 10.0);
	TestTrue(TEXT("The camera starts within the tank's width"), FMath::Abs(Local.Y) < Outer.Max.Y);
	TestEqual(TEXT("The camera faces the tank's front"), FMath::FindDeltaAngleDegrees(Camera->GetComponentRotation().Yaw, TankYaw), 0.0, 1e-3);
	const FVector ToTank = (Tank->GetOuterBoxWorld().GetCenter() - CameraLocation).GetSafeNormal();
	TestTrue(TEXT("The tank is in the middle of the view"), FVector::DotProduct(ToTank, Camera->GetForwardVector()) > FMath::Cos(FMath::DegreesToRadians(10.0)));
	TestTrue(TEXT("The camera is above the room floor"), CameraLocation.Z > Tank->GetFloorZWorld() + 19.9);

	FMinimalViewInfo View;
	Pawn->GetCamera()->GetCameraView(0.0f, View);
	TestEqual(TEXT("Horizontal field of view is 55 degrees"), View.FOV, 55.0f, 1e-4f);
	TestTrue(TEXT("The horizontal field of view is kept for every window shape"), View.AspectRatioAxisConstraint.IsSet() && View.AspectRatioAxisConstraint.GetValue() == AspectRatio_MaintainXFOV);

	// Moving the view keeps the camera outside the glass and the drawn camera on the orbit state.
	Pawn->Orbit(60.0, -25.0);
	Pawn->Zoom(30.0);
	World.Tick(2.0);
	const FAquariaOrbitCamera& Orbit = Pawn->GetOrbitCamera();
	TestTrue(TEXT("After orbiting and zooming in, the view still satisfies the limits"), Orbit.SatisfiesLimits(Orbit.GetCurrent()));
	TestTrue(TEXT("The camera component follows the orbit state"), Camera->GetComponentLocation().Equals(Orbit.GetCurrent().GetCameraLocation(), 1e-3));
	const FVector LocalNow = Tank->GetActorTransform().InverseTransformPosition(Camera->GetComponentLocation());
	TestFalse(FString::Printf(TEXT("The camera stays 10 cm outside the glass (tank-local %s)"), *LocalNow.ToString()), Outer.ExpandBy(9.9).IsInside(LocalNow));

	Pawn->ResetView();
	World.Tick(0.1);
	TestEqual(TEXT("Reset returns to the front view"), FMath::FindDeltaAngleDegrees(Camera->GetComponentRotation().Yaw, TankYaw), 0.0, 1e-3);

	// Drags move the scene the way the mouse moves (X right, Y up, as Enhanced Input reports it),
	// so the focus moves the other way. Positive zoom steps move closer.
	const FVector RightAxis = FRotator(0.0, Orbit.GetGoal().YawDeg, 0.0).RotateVector(FVector::RightVector);
	FVector Focus = Orbit.GetGoal().Focus;
	Pawn->PanByPixels(FVector2D(20.0, 0.0), 1000.0);
	TestTrue(TEXT("Dragging right moves the focus left"), FVector::DotProduct(Orbit.GetGoal().Focus - Focus, RightAxis) < -1e-3);
	Focus = Orbit.GetGoal().Focus;
	Pawn->PanByPixels(FVector2D(0.0, 20.0), 1000.0);
	TestTrue(TEXT("Dragging up moves the focus down"), Orbit.GetGoal().Focus.Z < Focus.Z - 1e-3);
	Focus = Orbit.GetGoal().Focus;
	Pawn->PanByViewFraction(0.02, 0.0);
	TestTrue(TEXT("Panning right (keys) moves the focus right"), FVector::DotProduct(Orbit.GetGoal().Focus - Focus, RightAxis) > 1e-3);
	const double Arm = Orbit.GetGoal().ArmCm;
	Pawn->Zoom(1.0);
	TestTrue(TEXT("Zooming in moves the camera closer"), Orbit.GetGoal().ArmCm < Arm);
	const double CloseArm = Orbit.GetGoal().ArmCm;
	Pawn->Zoom(-1.0);
	TestTrue(TEXT("Zooming out moves the camera back"), Orbit.GetGoal().ArmCm > CloseArm);
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaControllerAndHudTest, "Aquaria.World.ControllerCommandsAndHud", AquariaTest::Flags)

bool FAquariaControllerAndHudTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	const AAquariaGameMode* GameMode = GetDefault<AAquariaGameMode>();
	TestTrue(TEXT("The game mode uses the camera pawn"), GameMode->DefaultPawnClass == AAquariaCameraPawn::StaticClass());
	TestTrue(TEXT("The game mode uses the Aquaria player controller"), GameMode->PlayerControllerClass == AAquariaPlayerController::StaticClass());
	TestTrue(TEXT("The game mode uses the Aquaria HUD (panels, with the debug overlay behind F3)"), GameMode->HUDClass == AAquariaHUD::StaticClass());

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	if (!Tank || !Simulation || !TestNotNull(TEXT("The player controller spawns"), Controller))
	{
		World.End(*this);
		return false;
	}
	// In UE 5.8 a controller in a world without a net driver is local only when it has a
	// ULocalPlayer. A test world has none, so BeginPlay skips the input mappings; the commands
	// below are called directly. (In the game the local player is set before BeginPlay.)
	TestFalse(TEXT("A controller without a local player is not local (no input mappings in tests)"), Controller->IsLocalController());

	Controller->ClientSetHUD(AAquariaDebugHUD::StaticClass());
	AAquariaDebugHUD* Hud = Cast<AAquariaDebugHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the debug HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("With no camera, the HUD says there is no aquarium in view"), LinesContain(Hud->GetLines(), TEXT("No aquarium in view.")));
	TestFalse(TEXT("With no camera, feeding does nothing"), Controller->FeedFocusedTank());

	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	TestTrue(TEXT("The controller sees the camera's tank"), Controller->GetFocusedTank() == Tank);
	TestTrue(TEXT("The HUD shows the viewed tank"), LinesContain(Hud->GetLines(), Tank->GetActorNameOrLabel()));
	TestTrue(TEXT("The HUD shows the fish"), LinesContain(Hud->GetLines(), TEXT("Fish 8")));
	TestTrue(TEXT("The HUD shows the filter"), LinesContain(Hud->GetLines(), TEXT("Filter filter.test_canister")));

	TestTrue(TEXT("Feeding through the controller works"), Controller->FeedFocusedTank());
	TestTrue(TEXT("The HUD shows the last feeding (rebuilt from the feeding event)"), LinesContain(Hud->GetLines(), TEXT("Last feeding")));

	Controller->TogglePause();
	TestTrue(TEXT("The controller pauses the simulation"), Simulation->IsPaused());
	TestTrue(TEXT("The HUD shows the pause (rebuilt from the clock event)"), LinesContain(Hud->GetLines(), TEXT("PAUSED")));
	Controller->TogglePause();
	TestFalse(TEXT("... and resumes it"), Simulation->IsPaused());

	for (int32 Index = 0; Index < FAquariaInputSet::NumTimeScalePresets; ++Index)
	{
		TestTrue(TEXT("Each speed key works"), Controller->SetTimeScalePreset(Index));
		TestEqual(TEXT("Each speed key sets its speed"), Simulation->GetTimeScale(), AAquariaPlayerController::TimeScalePresets[Index], 0.0);
	}
	TestFalse(TEXT("Speeds outside 1-4 are refused"), Controller->SetTimeScalePreset(FAquariaInputSet::NumTimeScalePresets) || Controller->SetTimeScalePreset(-1));
	TestTrue(TEXT("The HUD shows the speed"), LinesContain(Hud->GetLines(), TEXT("Speed 6 game h/s")));

	const bool bVisible = Hud->IsOverlayVisible();
	Controller->ToggleDebugOverlay();
	TestEqual(TEXT("F3 toggles the overlay"), Hud->IsOverlayVisible(), !bVisible);

	// The key bindings themselves: set up input as the game does for a local player, then fire
	// each action's Triggered binding.
	Controller->InitInputSystem();
	const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Controller->InputComponent);
	const FAquariaInputSet& Keys = Controller->GetInputSet();
	if (TestNotNull(TEXT("The controller binds its actions on an Enhanced Input component"), Input)
		&& TestTrue(TEXT("The controller's input set is complete"), Keys.IsComplete()))
	{
		// Fires an action's Triggered binding as Enhanced Input does: the instance reports the
		// action's value and the Triggered event (Enhanced Input fills these protected members).
		struct FTriggeredInstance : FInputActionInstance
		{
			FTriggeredInstance(const UInputAction* InAction, const FVector& InValue)
				: FInputActionInstance(InAction)
			{
				Value = FInputActionValue(InAction->ValueType, InValue);
				TriggerEvent = ETriggerEvent::Triggered;
			}
		};
		auto Fire = [Input](const UInputAction* Action, const FVector& Value = FVector::ZeroVector)
		{
			int32 Fired = 0;
			if (!Action)
			{
				return Fired;
			}
			const FTriggeredInstance Instance(Action, Value);
			for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
			{
				if (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Triggered)
				{
					Binding->Execute(Instance);
					++Fired;
				}
			}
			return Fired;
		};
		for (const UInputAction* Action : { Keys.OrbitDrag.Get(), Keys.PanDrag.Get(), Keys.Zoom.Get(), Keys.PanKeys.Get(), Keys.OrbitKeys.Get() })
		{
			int32 Bindings = 0;
			for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
			{
				Bindings += (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Triggered) ? 1 : 0;
			}
			TestEqual(FString::Printf(TEXT("%s has one binding"), *GetNameSafe(Action)), Bindings, 1);
		}

		int32 Fed = 0;
		const FDelegateHandle FedHandle = Simulation->OnTankFed.AddLambda([&Fed](const FGuid&, const FAquariaFeedResult&) { ++Fed; });
		TestTrue(TEXT("The feed key feeds the viewed tank"), Fire(Keys.Feed) == 1 && Fed == 1);
		Simulation->OnTankFed.Remove(FedHandle);

		TestTrue(TEXT("The pause key pauses"), Fire(Keys.TogglePause) == 1 && Simulation->IsPaused());
		TestTrue(TEXT("The pause key resumes"), Fire(Keys.TogglePause) == 1 && !Simulation->IsPaused());
		// From speed 1, so every key (4 down to 1) changes the speed.
		Controller->SetTimeScalePreset(0);
		for (int32 Index = FAquariaInputSet::NumTimeScalePresets - 1; Index >= 0; --Index)
		{
			const double SpeedBefore = Simulation->GetTimeScale();
			TestTrue(FString::Printf(TEXT("Speed key %d sets its speed"), Index + 1),
				Fire(Keys.TimeScalePresets[Index]) == 1 && Simulation->GetTimeScale() == AAquariaPlayerController::TimeScalePresets[Index] && SpeedBefore != Simulation->GetTimeScale());
		}
		const bool bOverlay = Hud->IsOverlayVisible();
		TestTrue(TEXT("The overlay key toggles the overlay"), Fire(Keys.ToggleOverlay) == 1 && Hud->IsOverlayVisible() != bOverlay);

		Pawn->Orbit(40.0, -10.0);
		const double FrontYaw = Pawn->GetOrbitCamera().GetScene().FrontYawDeg;
		TestTrue(TEXT("The view was turned away from the front"), FMath::Abs(FMath::FindDeltaAngleDegrees(Pawn->GetOrbitCamera().GetGoal().YawDeg, FrontYaw)) > 1.0);
		TestTrue(TEXT("The reset key returns to the front view"),
			Fire(Keys.ResetView) == 1 && FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(Pawn->GetOrbitCamera().GetGoal().YawDeg, FrontYaw), 0.0, 1e-6));

		// The camera actions move the view by the value Enhanced Input reports: drags by pixels
		// (X right, Y up), the wheel by notches, held keys by their rate times the frame time.
		const FAquariaOrbitCamera& Orbit = Pawn->GetOrbitCamera();
		auto VisibleWidth = [&Orbit]() { return 2.0 * Orbit.GetGoal().ArmCm * FMath::Tan(FMath::DegreesToRadians(0.5 * Orbit.GetSettings().HorizontalFovDeg)); };
		auto RightAxis = [&Orbit]() { return FRotator(0.0, Orbit.GetGoal().YawDeg, 0.0).RotateVector(FVector::RightVector); };
		// A test world has no game viewport, so drags are measured against the 1920 px fallback.
		// The viewport branch passes the viewport's size to WidthForViewportSize (checked here); that
		// the game's own viewport reaches it is checked by hand.
		const double ViewportWidth = Pawn->GetViewportWidthPixels();
		TestEqual(TEXT("Without a game viewport, drags are measured against 1920 px"), ViewportWidth, 1920.0);
		TestEqual(TEXT("A 1280 x 720 viewport measures drags against its width"), AAquariaCameraPawn::WidthForViewportSize(FVector2D(1280.0, 720.0)), 1280.0);
		TestEqual(TEXT("A viewport with no size falls back to 1920 px"), AAquariaCameraPawn::WidthForViewportSize(FVector2D(0.0, 720.0)), 1920.0);

		Pawn->ResetView();
		FAquariaOrbitCameraState Before = Orbit.GetGoal();
		TestEqual(TEXT("The orbit drag binding fires"), Fire(Keys.OrbitDrag, FVector(10.0, 5.0, 0.0)), 1);
		TestEqual(TEXT("A 10 px sideways drag turns the view 10 x OrbitDegreesPerPixel"), FMath::FindDeltaAngleDegrees(Before.YawDeg, Orbit.GetGoal().YawDeg), 10.0 * Controller->OrbitDegreesPerPixel, 1e-9);
		TestEqual(TEXT("A 5 px upward drag tilts the view 5 x OrbitDegreesPerPixel"), Orbit.GetGoal().PitchDeg - Before.PitchDeg, (Controller->bInvertOrbitPitch ? -5.0 : 5.0) * Controller->OrbitDegreesPerPixel, 1e-9);
		TestTrue(TEXT("Orbiting keeps the focus"), Orbit.GetGoal().Focus.Equals(Before.Focus, 1e-6));
		// The invert setting flips the tilt (this controller only; restored after).
		const bool bInvertedBefore = Controller->bInvertOrbitPitch;
		Controller->bInvertOrbitPitch = !bInvertedBefore;
		Pawn->ResetView();
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The orbit drag binding fires with the tilt inverted"), Fire(Keys.OrbitDrag, FVector(0.0, 5.0, 0.0)), 1);
		TestEqual(TEXT("With the tilt inverted, the same drag tilts the view the other way"), Orbit.GetGoal().PitchDeg - Before.PitchDeg, (bInvertedBefore ? 5.0 : -5.0) * Controller->OrbitDegreesPerPixel, 1e-9);
		Controller->bInvertOrbitPitch = bInvertedBefore;

		Pawn->ResetView();
		Before = Orbit.GetGoal();
		const double WidthBefore = VisibleWidth();
		TestEqual(TEXT("The pan drag binding fires"), Fire(Keys.PanDrag, FVector(20.0, 0.0, 0.0)), 1);
		FVector Moved = Orbit.GetGoal().Focus - Before.Focus;
		TestEqual(TEXT("A 20 px drag to the right moves the focus left by 20 px of the view's width"), FVector::DotProduct(Moved, RightAxis()), -20.0 / ViewportWidth * WidthBefore, 1e-6);
		TestEqual(TEXT("A sideways drag does not move the focus up or down"), Moved.Z, 0.0, 1e-6);
		TestEqual(TEXT("Panning keeps the view's direction"), FMath::FindDeltaAngleDegrees(Before.YawDeg, Orbit.GetGoal().YawDeg), 0.0, 1e-9);
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The pan drag binding fires again"), Fire(Keys.PanDrag, FVector(0.0, 20.0, 0.0)), 1);
		Moved = Orbit.GetGoal().Focus - Before.Focus;
		// Up and down follow the screen (M25): along the camera's up, not world Z.
		auto UpAxis = [&Orbit]() { return FRotationMatrix(Orbit.GetGoal().GetRotation()).GetUnitAxis(EAxis::Z); };
		TestEqual(TEXT("A 20 px upward drag moves the focus down the screen by 20 px of the view's width"), FVector::DotProduct(Moved, UpAxis()), -20.0 / ViewportWidth * VisibleWidth(), 1e-6);
		TestTrue(TEXT("...along the camera's up"), Moved.Equals(UpAxis() * FVector::DotProduct(Moved, UpAxis()), 1e-6));
		TestEqual(TEXT("An upward drag does not move the focus sideways"), FVector::DotProduct(Moved, RightAxis()), 0.0, 1e-6);

		// Two steps per notch (this controller only; restored after), so a notch that ignored the
		// setting would show.
		const double StepsBefore = Controller->ZoomStepsPerNotch;
		Controller->ZoomStepsPerNotch = 2.0;
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The zoom binding fires"), Fire(Keys.Zoom, FVector(1.0, 0.0, 0.0)), 1);
		TestEqual(TEXT("One wheel notch zooms ZoomStepsPerNotch steps (2: the arm shrinks by the step factor squared)"), Orbit.GetGoal().ArmCm, Before.ArmCm * FMath::Square(Orbit.GetSettings().ZoomStepFactor), 1e-6);
		Controller->ZoomStepsPerNotch = StepsBefore;

		// Held keys use the frame time (a tick sets it).
		World.Tick(1.0 / 60.0);
		const double FrameSeconds = World.Get()->GetDeltaSeconds();
		TestTrue(TEXT("The world reports a frame time"), FrameSeconds > 0.0 && FrameSeconds <= 0.25);
		const double KeyStep = Controller->KeyPanViewWidthsPerSec * FrameSeconds;
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The pan keys binding fires"), Fire(Keys.PanKeys, FVector(1.0, 0.0, 0.0)), 1);
		Moved = Orbit.GetGoal().Focus - Before.Focus;
		TestEqual(TEXT("Holding pan-right for a frame moves the focus right KeyPanViewWidthsPerSec x frame time view widths"), FVector::DotProduct(Moved, RightAxis()), KeyStep * VisibleWidth(), 1e-6);
		TestEqual(TEXT("Pan-right does not move the focus up or down"), Moved.Z, 0.0, 1e-6);
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The pan keys binding fires for pan-up"), Fire(Keys.PanKeys, FVector(0.0, 1.0, 0.0)), 1);
		Moved = Orbit.GetGoal().Focus - Before.Focus;
		TestEqual(TEXT("Holding pan-up for a frame moves the focus up the screen by the same step"), FVector::DotProduct(Moved, UpAxis()), KeyStep * VisibleWidth(), 1e-6);
		TestEqual(TEXT("Pan-up does not move the focus sideways"), FVector::DotProduct(Moved, RightAxis()), 0.0, 1e-6);
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The pan keys binding fires for a diagonal"), Fire(Keys.PanKeys, FVector(1.0, 1.0, 0.0)), 1);
		Moved = Orbit.GetGoal().Focus - Before.Focus;
		TestTrue(FString::Printf(TEXT("Holding right and up together pans no faster than one key (each way 1 / sqrt(2) of the step; moved %s)"), *Moved.ToString()),
			FMath::IsNearlyEqual(FVector::DotProduct(Moved, RightAxis()), UE_DOUBLE_INV_SQRT_2 * KeyStep * VisibleWidth(), 1e-6) && FMath::IsNearlyEqual(FVector::DotProduct(Moved, UpAxis()), UE_DOUBLE_INV_SQRT_2 * KeyStep * VisibleWidth(), 1e-6));
		Before = Orbit.GetGoal();
		TestEqual(TEXT("The orbit keys binding fires"), Fire(Keys.OrbitKeys, FVector(1.0, 0.0, 0.0)), 1);
		TestEqual(TEXT("Holding orbit for a frame turns the view KeyOrbitDegreesPerSec x frame time"), FMath::FindDeltaAngleDegrees(Before.YawDeg, Orbit.GetGoal().YawDeg), Controller->KeyOrbitDegreesPerSec * FrameSeconds, 1e-9);
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudPanelsTest, "Aquaria.World.HudPanelsAndPicking", AquariaTest::Flags)

bool FAquariaHudPanelsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AddExpectedMessagePlain(TEXT("is not a fraction within"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !Simulation || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	TestFalse(TEXT("The debug overlay is hidden behind F3"), Hud->IsOverlayVisible());
	TestTrue(TEXT("The Slate UI exists"), Hud->GetHudWidget().IsValid());
	TestFalse(TEXT("A test world has no game viewport to show it in"), Hud->IsWidgetInViewport());

	Hud->RefreshNow();
	TestFalse(TEXT("With no camera, there is no tank to show"), Hud->GetHudState().bHasTank);
	Controller->Possess(Pawn);
	Hud->RefreshNow();
	const FAquariaHudState* State = &Hud->GetHudState();
	TestTrue(TEXT("The viewed tank is shown"), State->bHasTank && State->TankName.ToString() == Tank->GetActorNameOrLabel());
	TestEqual(TEXT("Every fish is listed"), State->FishList.Num(), 8);
	TestEqual(TEXT("The filter is shown"), State->Filtration.Filters.Num(), 1);
	TestTrue(TEXT("The filter card uses the model's name"), State->Filtration.Filters.Num() == 1 && State->Filtration.Filters[0].Title.ToString() == TEXT("Test canister"));
	TestEqual(TEXT("One speed label per speed key"), State->SpeedLabels.Num(), FAquariaInputSet::NumTimeScalePresets);
	TestTrue(TEXT("The widget shows the same state"), Hud->GetHudWidget().IsValid() && Hud->GetHudWidget()->GetState().FishList.Num() == 8);

	// Panels: Tab cycles water, filtration, equipment, fish, plants, algae, finance, goals, species, none; H hides everything.
	TestTrue(TEXT("No panel is open at first"), Hud->GetPanel() == EAquariaHudPanel::None);
	Controller->CyclePanel();
	TestTrue(TEXT("Tab opens the water panel"), Hud->GetPanel() == EAquariaHudPanel::Water && Hud->GetHudState().Panel == EAquariaHudPanel::Water);
	Controller->CyclePanel();
	TestTrue(TEXT("...then filtration"), Hud->GetPanel() == EAquariaHudPanel::Filtration);
	Controller->CyclePanel();
	TestTrue(TEXT("...then equipment"), Hud->GetPanel() == EAquariaHudPanel::Equipment);
	Controller->CyclePanel();
	TestTrue(TEXT("...then fish"), Hud->GetPanel() == EAquariaHudPanel::Fish);
	Controller->CyclePanel();
	TestTrue(TEXT("...then plants"), Hud->GetPanel() == EAquariaHudPanel::Plants);
	Controller->CyclePanel();
	TestTrue(TEXT("...then algae"), Hud->GetPanel() == EAquariaHudPanel::Algae);
	Controller->CyclePanel();
	TestTrue(TEXT("...then finance"), Hud->GetPanel() == EAquariaHudPanel::Finance);
	TestTrue(TEXT("The finance panel shows the starting coins"), Hud->GetHudState().Finance.bHasEconomy && Hud->GetHudState().Finance.FundsCoins == 500);
	Controller->CyclePanel();
	TestTrue(TEXT("...then goals (M19)"), Hud->GetPanel() == EAquariaHudPanel::Goals);
	Controller->CyclePanel();
	TestTrue(TEXT("...then species (M20)"), Hud->GetPanel() == EAquariaHudPanel::Species);
	Controller->CyclePanel();
	TestTrue(TEXT("...then tanks (M23)"), Hud->GetPanel() == EAquariaHudPanel::Tanks);
	Controller->CyclePanel();
	TestTrue(TEXT("...then none"), Hud->GetPanel() == EAquariaHudPanel::None);
	Controller->ToggleUI();
	TestTrue(TEXT("H hides the UI"), Hud->IsUIHidden() && Hud->GetHudState().bHidden);
	Controller->ToggleUI();
	TestFalse(TEXT("H shows it again"), Hud->IsUIHidden());

	// Water changes and media cleaning from the panels reach the simulation and report back.
	const FGuid TankId = Tank->GetActiveTankId();
	FAquariaFeedResult Feeding;
	Simulation->FeedTank(TankId, 200.0, Feeding);
	const double SolidsBefore = Simulation->FindTank(TankId)->Water.GetSuspendedSolidsMg();
	Hud->RefreshNow();
	TestTrue(TEXT("The feeding is reported"), Hud->GetHudState().Feedback.ToString().StartsWith(TEXT("Fed 200 mg")));
	TestTrue(TEXT("A half water change works"), Hud->ChangeWater(0.5));
	TestEqual(TEXT("...on the viewed tank"), Simulation->FindTank(TankId)->Water.GetSuspendedSolidsMg(), 0.5 * SolidsBefore, 1e-9);
	TestTrue(TEXT("...and says what it did"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("Changed 50% of the water")));
	TestTrue(TEXT("...and where the KH is now"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("KH now")));
	TestFalse(TEXT("A water change of nothing is refused"), Hud->ChangeWater(0.0));

	// Buffer (M10): raises the KH and says by how much (the limit is checked in Aquaria.Sim.Carbonate).
	{
		const double KhBefore = Simulation->FindTank(TankId)->Water.GetKhDkh();
		TestTrue(TEXT("A buffer dose works"), Hud->AddBuffer());
		TestEqual(TEXT("...raising the viewed tank's KH by one dose"), Simulation->FindTank(TankId)->Water.GetKhDkh(), KhBefore + Simulation->GetTuning().BufferDoseDkh, 1e-9);
		TestTrue(TEXT("...and says what it did"), Hud->GetHudState().Feedback.ToString().StartsWith(TEXT("Added buffer: KH")));
		AddExpectedMessagePlain(TEXT("AddTankBuffer: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		TestEqual(TEXT("The subsystem refuses an unknown tank"), Simulation->AddBuffer(FGuid(9, 9, 9, 9)), static_cast<double>(INDEX_NONE));
	}

	const FAquariaFilterState& FilterState = Simulation->FindTank(TankId)->Filters[0];
	const FGuid FilterId = FilterState.FilterId;
	const FGuid SpongeId = FilterState.MediaSlots[0].SlotId;
	// The subsystem gives no write access to a tank's state; this test sets the bacteria directly so
	// the rinse's bacteria loss is visible (a new filter has almost none).
	FAquariaTankSimulator::SetBacterialMaturity(const_cast<FAquariaFilterState&>(FilterState), 0.8, 0.8);
	TestTrue(TEXT("Rinsing the sponge in tank water works"), Hud->CleanMedia(FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater));
	TestTrue(TEXT("...and explains its consequence"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("Rinse in tank water")) && Hud->GetHudState().Feedback.ToString().Contains(TEXT("10%")));
	TestEqual(TEXT("...with the tuned bacteria loss"), Simulation->FindTank(TankId)->Filters[0].MediaSlots[0].AobMaturity, 0.8 * (1.0 - Simulation->GetTuning().GentleRinseBacteriaLoss), 1e-9);
	TestFalse(TEXT("An unknown medium is refused"), Hud->CleanMedia(FilterId, FGuid(9, 9, 9, 9), EAquariaMediaCleaning::Replace));
	Hud->RefreshNow();
	TestTrue(TEXT("...with a message"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("not in the aquarium in view")));

	// Swapping media (M11): the panel offers the tank's catalog media of the slot's process.
	{
		const FAquariaFilterView* Card = Hud->GetHudState().Filtration.FindFilter(FilterId);
		TestTrue(TEXT("The panel offers floss for the sponge"), Card && Card->Media.Num() == 2 && Card->Media[0].Swaps.ContainsByPredicate([](const FAquariaMediaSwapView& Swap) { return Swap.MediaId == FName(TEXT("media.floss")); }));
		TestTrue(TEXT("Swapping the sponge for floss works"), Hud->ReplaceMedia(FilterId, SpongeId, TEXT("media.floss")));
		const FAquariaMediaSlotState& Swapped = Simulation->FindTank(TankId)->Filters[0].MediaSlots[0];
		TestTrue(TEXT("...the slot keeps its id and holds the floss, empty and without bacteria"), Swapped.SlotId == SpongeId && Swapped.MediaId == FName(TEXT("media.floss"))
			&& Swapped.CaptureEfficiency == 0.9 && Swapped.GetDebrisMg() == 0.0 && Swapped.AobMaturity == 0.0);
		TestTrue(TEXT("...and says what it did"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("The sponge was swapped for floss")));
		const FGuid RingsId = Simulation->FindTank(TankId)->Filters[0].MediaSlots[1].SlotId;
		TestFalse(TEXT("Floss does not fit the biological slot"), Hud->ReplaceMedia(FilterId, RingsId, TEXT("media.floss")));
		Hud->RefreshNow();
		TestTrue(TEXT("...and the player is told why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("that slot takes biological media")));
		TestFalse(TEXT("A medium the catalog does not have is refused"), Hud->ReplaceMedia(FilterId, SpongeId, TEXT("media.unobtainium")));
		TestTrue(TEXT("The sponge can be put back"), Hud->ReplaceMedia(FilterId, SpongeId, TEXT("media.sponge")));
		TestFalse(TEXT("A working sponge is not swapped for another sponge (the panel never offers it: its bacteria would go unconfirmed)"), Hud->ReplaceMedia(FilterId, SpongeId, TEXT("media.sponge")));
		Hud->RefreshNow();
		TestTrue(TEXT("...and the player is told it is not offered"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("is not offered for the sponge")));

		// New media come from the catalog as it is now, as a swap's do: a slot whose saved values
		// are out of date (the content changed since) gets the current ones.
		const_cast<FAquariaMediaSlotState&>(Simulation->FindTank(TankId)->Filters[0].MediaSlots[0]).DebrisCapacityMg = 123.0;
		TestTrue(TEXT("The sponge is replaced with new media"), Hud->CleanMedia(FilterId, SpongeId, EAquariaMediaCleaning::Replace));
		TestEqual(TEXT("...with the catalog's current values, not the slot's saved ones"), Simulation->FindTank(TankId)->Filters[0].MediaSlots[0].DebrisCapacityMg,
			Content.Scape.Media.Sponge->Spec.DebrisCapacityMg);
	}

	// Picking: a ray through a fish selects it and opens the fish panel.
	const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	if (TestTrue(TEXT("The school is swimming"), School && School->IsRunning() && School->GetSchool().GetFish().Num() > 0))
	{
		const FAquariaFishSchoolSim::FFish& Fish = School->GetSchool().GetFish()[0];
		const FVector FishWorld = School->GetComponentTransform().TransformPosition(Fish.Position);
		const FVector Direction = FVector(0.3, 1.0, -0.2).GetSafeNormal();
		TestFalse(TEXT("A ray that misses selects nothing"), Controller->SelectFishAlongRay(FishWorld + FVector(0.0, 0.0, 500.0), Direction));
		TestTrue(TEXT("A ray through the fish selects it"), Controller->SelectFishAlongRay(FishWorld - Direction * 150.0, Direction));
		const FGuid Picked = Hud->GetSelectedFish();
		TestTrue(TEXT("The picked fish is a fish of the tank (the nearest along the ray)"), Picked.IsValid() && School->GetSchool().FindFishIndex(Picked) != INDEX_NONE);
		TestTrue(TEXT("Picking opens the fish panel with its details"), Hud->GetPanel() == EAquariaHudPanel::Fish && Hud->GetHudState().FishDetail.bFound && Hud->GetHudState().FishDetail.FishId == Picked);
		const int32 LocalPick = School->GetSchool().FindFishAlongRay(
			School->GetComponentTransform().InverseTransformPosition(FishWorld - Direction * 150.0), School->GetComponentTransform().InverseTransformVector(Direction), 5000.0);
		if (TestTrue(TEXT("The school's own ray finds a fish"), School->GetSchool().GetFish().IsValidIndex(LocalPick)))
		{
			TestEqual(TEXT("The world ray matches the school's own ray"), Picked, School->GetSchool().GetFish()[LocalPick].FishId);
		}
	}

	// Trends: the HUD records the water as the simulation steps (one sample per 10 game minutes).
	Simulation->SetTimeScale(3600.0);
	const FText ClockBefore = Hud->GetHudState().Clock;
	World.Tick(2.0);
	const FAquariaWaterHistory* History = Hud->FindWaterHistory(TankId);
	TestTrue(TEXT("Two game hours give about 12 samples"), History && History->GetSamples().Num() >= 10 && History->GetSamples().Num() <= 14);
	TestFalse(TEXT("The refresh timer brought the clock up to date"), Hud->GetHudState().Clock.EqualTo(ClockBefore));

	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Save and load

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveAndLoadTest, "Aquaria.World.SaveAndLoad", AquariaTest::Flags)

bool FAquariaSaveAndLoadTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AddExpectedMessagePlain(TEXT("the latest save could not be used; its backup was loaded."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("Load of slot quick failed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Save to slot quick refused: no tank is running."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("runs under a temporary id in this world and cannot be loaded into."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is already used by"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("runs under a temporary id this session and will not be saved"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	// Before the HUD exists: it looks for a save when it starts.
	Saves->SetDirectoryOverride(Directory);
	TestEqual(TEXT("Saves go to the test folder"), Saves->GetDirectory(), Directory);
	const FAquariaSaveStorage Storage(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;
	auto Contents = [](const FString& Path)
	{
		FString Loaded;
		return FFileHelper::LoadFileToString(Loaded, *Path) ? Loaded : FString(TEXT("<no file>"));
	};

	// With no tank running, there is nothing to save, and nothing is written.
	{
		FAquariaSaveResult Empty;
		TestFalse(TEXT("A world with no running tank is not saved"), Saves->SaveGame(Slot, Empty));
		TestTrue(TEXT("...saying why"), ContainsText(Empty.Errors, TEXT("There is no running aquarium to save")));
		TestFalse(TEXT("...and no file is written"), Saves->HasSave(Slot));
	}

	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	const FGuid TankId = Tank->GetActiveTankId();
	auto Feedback = [&Hud]()
	{
		Hud->RefreshNow();
		return Hud->GetHudState().Feedback.ToString();
	};

	// No save yet.
	TestFalse(TEXT("With no save, the HUD offers none"), Feedback().Contains(TEXT("is available")));
	TestFalse(TEXT("Loading with no save does nothing"), Hud->LoadGame());
	TestTrue(TEXT("...and says to save first"), Feedback().Contains(TEXT("There is no saved aquarium yet")));
	TestFalse(TEXT("F9 with no save does nothing"), Controller->QuickLoad());
	TestTrue(TEXT("...and says to save first"), Feedback().Contains(TEXT("There is no saved aquarium yet")));

	// Live a little, then save (paused, at 600x, so the clock's state is not the default).
	FAquariaFeedResult Feeding;
	Simulation->SetTimeScale(3600.0);
	Simulation->FeedTank(TankId, 40.0, Feeding);
	World.Tick(2.0);
	Simulation->SetTimeScale(600.0);
	Simulation->SetPaused(true);
	const FString SavedText = SimulationText(*Simulation);
	TestTrue(TEXT("F5 saves"), Controller->QuickSave());
	TestTrue(TEXT("...and says when the aquarium was saved"), Feedback().Contains(TEXT("Saved the aquarium at")));
	TestTrue(TEXT("The save is on disk, with no backup yet"), Storage.HasMain(Slot) && !Storage.HasBackup(Slot));
	FString FirstFile;
	TArray<FString> Errors;
	TestTrue(TEXT("The save file reads"), Storage.Read(Slot, false, FirstFile, Errors));
	{
		FAquariaSaveData FileData;
		TArray<FString> Notes;
		TestTrue(TEXT("The file holds the viewed tank"), AquariaSaveCodec::FromJsonString(FirstFile, FAquariaSaveMigrator::MakeDefault(), FileData, Notes, Errors)
			&& FileData.Tanks.Num() == 1 && FileData.Tanks[0].TankId == TankId && FileData.bPaused && FileData.TimeScale == 600.0);
	}

	// Change everything the save covers: water, food, time, speed, pause.
	Simulation->SetPaused(false);
	Simulation->SetTimeScale(3600.0);
	TestTrue(TEXT("A water change works"), Hud->ChangeWater(0.5));
	World.Tick(1.0);
	Simulation->FeedTank(TankId, 60.0, Feeding);
	const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	TestTrue(TEXT("Food is in the water"), School && (School->GetSchool().GetPellets().Num() > 0 || School->GetSchool().GetQueuedPelletCount() > 0));
	const FAquariaTankState* State = Simulation->FindTank(TankId);
	const FGuid Selected = State && State->Fish.Num() > 0 ? State->Fish[0].FishId : FGuid();
	Hud->SelectFish(Selected);
	const FString ChangedText = SimulationText(*Simulation);
	TestNotEqual(TEXT("The aquarium has changed since the save"), ChangedText, SavedText);
	TestTrue(TEXT("The HUD has recorded readings"), Hud->FindWaterHistory(TankId) && Hud->FindWaterHistory(TankId)->GetSamples().Num() > 0);
	TestNotNull(TEXT("The simulation has a step report"), Simulation->FindLastReport(TankId));

	int32 Replaced = 0;
	const FDelegateHandle ReplacedHandle = Simulation->OnTankReplaced.AddLambda([&Replaced, TankId](const FGuid& Id) { Replaced += Id == TankId ? 1 : 0; });

	// F9 asks first; a key bounce does not confirm; a deliberate second press loads.
	TestFalse(TEXT("The first F9 only asks"), Controller->QuickLoad());
	TestTrue(TEXT("...naming what would be lost"), Feedback().Contains(TEXT("Press F9 again to load the aquarium saved at")));
	TestFalse(TEXT("A second F9 at once (a key bounce) does not load"), Controller->QuickLoad());
	TestEqual(TEXT("...and nothing changed"), SimulationText(*Simulation), ChangedText);
	FPlatformProcess::Sleep(0.45f);
	TestTrue(TEXT("A second F9 loads"), Controller->QuickLoad());
	TestEqual(TEXT("The aquarium is exactly as saved"), SimulationText(*Simulation), SavedText);
	TestTrue(TEXT("...with the saved speed and pause"), Simulation->IsPaused() && Simulation->GetTimeScale() == 600.0);
	TestEqual(TEXT("The tank was replaced once"), Replaced, 1);
	TestTrue(TEXT("The tank actor still owns it"), Simulation->FindTankOwner(TankId) == Tank && Tank->IsRunningInSimulation());
	TestNull(TEXT("The step report of the old state is gone"), Simulation->FindLastReport(TankId));
	TestTrue(TEXT("The trends start again"), !Hud->FindWaterHistory(TankId) || Hud->FindWaterHistory(TankId)->GetSamples().Num() <= 1);
	State = Simulation->FindTank(TankId);
	TestTrue(TEXT("The fish school restarted from the saved fish (the food dropped since is gone)"), School && State && School->IsRunning()
		&& School->GetSchool().GetPellets().Num() == 0 && School->GetSchool().GetQueuedPelletCount() == 0 && School->GetSchool().GetFish().Num() == State->Fish.Num());
	TestEqual(TEXT("The selected fish stays selected (it is in the save)"), Hud->GetSelectedFish(), Selected);
	TestTrue(TEXT("The player is told"), Feedback().Contains(TEXT("Loaded the aquarium saved at")));

	// A load to a later time, with one fish fewer: the trends start again, and the selected fish,
	// which is not in that save, is no longer selected.
	Simulation->SetTimeScale(3600.0);
	Simulation->SetPaused(false);
	World.Tick(2.0);
	TestTrue(TEXT("The trends have readings again"), Hud->FindWaterHistory(TankId) && Hud->FindWaterHistory(TankId)->GetSamples().Num() >= 2);
	{
		FAquariaSaveData Fewer = Simulation->CaptureSaveData();
		if (TestTrue(TEXT("The tank has fish"), Fewer.Tanks.Num() == 1 && Fewer.Tanks[0].Fish.Num() > 1))
		{
			Fewer.Tanks[0].SimTimeSeconds += 86400.0;
			const FGuid Dropped = Fewer.Tanks[0].Fish[0].FishId;
			Fewer.Tanks[0].Fish.RemoveAt(0);
			Hud->SelectFish(Dropped);
			TestEqual(TEXT("A fish is selected"), Hud->GetSelectedFish(), Dropped);
			Errors.Reset();
			TestTrue(TEXT("Write a later save with that fish missing"), Storage.Write(TEXT("fewer"), AquariaSaveCodec::ToJsonString(Fewer), [](const FString&) { return EAquariaSaveFileState::Usable; }, Errors));
			FAquariaLoadResult FewerResult;
			TestTrue(TEXT("It loads"), Saves->LoadGame(TEXT("fewer"), FewerResult));
			TestTrue(TEXT("The trends start again, though the loaded time is later"), !Hud->FindWaterHistory(TankId) || Hud->FindWaterHistory(TankId)->GetSamples().Num() <= 1);
			TestFalse(TEXT("The fish that is not in the save is no longer selected"), Hud->GetSelectedFish().IsValid());
			State = Simulation->FindTank(TankId);
			TestTrue(TEXT("The school shows the saved fish"), State && School && School->GetSchool().GetFish().Num() == State->Fish.Num() && School->GetSchool().FindFishIndex(Dropped) == INDEX_NONE);
		}
	}

	// A damaged latest save: the backup (the save before it) is loaded instead.
	Simulation->SetPaused(false);
	World.Tick(1.0);
	const FString SecondText = SimulationText(*Simulation);
	TestNotEqual(TEXT("Time has passed since the first save"), SecondText, SavedText);
	TestTrue(TEXT("A second save works"), Hud->SaveGame());
	TestTrue(TEXT("...and the first save becomes the backup"), Storage.HasBackup(Slot));
	TestTrue(TEXT("Damage the latest save"), FFileHelper::SaveStringToFile(TEXT("{ \"format\": \"aquaria.save\", "), *Storage.GetSlotPath(Slot)));
	TestTrue(TEXT("Loading falls back to the backup"), Hud->LoadGame());
	TestEqual(TEXT("...which is the first save"), SimulationText(*Simulation), SavedText);
	TestTrue(TEXT("...and the player is told"), Feedback().Contains(TEXT("(the backup: the latest save is damaged)")));

	// A save from a newer game over a good backup: the backup is loaded, the player is told why,
	// and the next save keeps the newer file apart instead of deleting it.
	const FString NewerFile = FirstFile.Replace(*FString::Printf(TEXT("\"schema_version\": %d"), AquariaSave::CurrentSchemaVersion), TEXT("\"schema_version\": 99"));
	TestNotEqual(TEXT("The version was raised"), NewerFile, FirstFile);
	TestTrue(TEXT("Write a newer game's save over the latest"), FFileHelper::SaveStringToFile(NewerFile, *Storage.GetSlotPath(Slot)));
	TestTrue(TEXT("Loading falls back to the backup"), Hud->LoadGame());
	TestEqual(TEXT("...which is the first save"), SimulationText(*Simulation), SavedText);
	TestTrue(TEXT("...saying the latest save is from a newer version"), Feedback().Contains(TEXT("(the backup: the latest save was made by a newer version of the game)")));
	TestTrue(TEXT("Saving works"), Hud->SaveGame());
	TestEqual(TEXT("...and keeps the newer game's save apart"), Contents(Storage.GetNewerPath(Slot)), NewerFile);
	TestEqual(TEXT("...with the backup unchanged"), Contents(Storage.GetBackupPath(Slot)), FirstFile);

	// A save from a newer game with no backup is refused, and nothing changes.
	TestTrue(TEXT("Write a save from a newer game, with no backup"), FFileHelper::SaveStringToFile(NewerFile, *Storage.GetSlotPath(Slot)) && IFileManager::Get().Delete(*Storage.GetBackupPath(Slot)));
	Simulation->SetPaused(false);
	World.Tick(1.0);
	const FString BeforeRefusal = SimulationText(*Simulation);
	TestFalse(TEXT("A save from a newer game is not loaded"), Hud->LoadGame());
	TestTrue(TEXT("...and the player is told why"), Feedback().Contains(TEXT("newer version of the game")));
	TestEqual(TEXT("...and nothing changed"), SimulationText(*Simulation), BeforeRefusal);

	// A tank running under a temporary id (a duplicated id) is neither saved nor loaded into.
	AAquariaTankActor* Copy = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 400.0, 81.0)), true, TankId);
	if (Copy)
	{
		const FGuid TemporaryId = Copy->GetActiveTankId();
		TestTrue(TEXT("The copy runs under a temporary id"), TemporaryId.IsValid() && TemporaryId != TankId && Simulation->FindTank(TemporaryId));
		TestFalse(TEXT("...which is not saved"), Simulation->IsTankSaved(TemporaryId));
		TestTrue(TEXT("Saving still works"), Hud->SaveGame());
		const FAquariaSaveData Data = Simulation->CaptureSaveData();
		TestTrue(TEXT("...and holds only the tank with its own id"), Data.Tanks.Num() == 1 && Data.Tanks[0].TankId == TankId);
		const double CopyTime = Simulation->FindTank(TemporaryId)->SimTimeSeconds;
		FAquariaLoadResult Result;
		TestTrue(TEXT("Loading works"), Saves->LoadGame(Slot, Result));
		TestTrue(TEXT("...and leaves the copy as it was"), Result.Report.KeptTanks.Contains(TemporaryId) && Result.Report.ReplacedTanks.Contains(TankId)
			&& Simulation->FindTank(TemporaryId) && Simulation->FindTank(TemporaryId)->SimTimeSeconds == CopyTime);
		// Only a hand-made file can name a temporary id; it is refused.
		FAquariaSaveData Crafted = Simulation->CaptureSaveData();
		Crafted.Tanks.Add(*Simulation->FindTank(TemporaryId));
		FAquariaLoadReport CraftedReport;
		TestFalse(TEXT("A save naming the temporary id is refused"), Simulation->ApplySaveData(Crafted, CraftedReport));
		TestTrue(TEXT("...saying why"), ContainsText(CraftedReport.Errors, TEXT("runs under a temporary id")));
		Copy->Destroy();
	}

	// A HUD starting with a save on disk offers it.
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* NewHud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (TestTrue(TEXT("A new HUD starts"), NewHud && NewHud != Hud))
	{
		Hud = NewHud;
		TestTrue(TEXT("...and offers the save"), Feedback().Contains(TEXT("is available: Load (F9).")));
	}

	Simulation->OnTankReplaced.Remove(ReplacedHandle);
	World.End(*this);

	// A new session: the save on disk holds progress this session has not seen, so saving over it
	// asks first.
	AquariaTest::FWorld Next;
	if (!Next.Begin(*this))
	{
		return false;
	}
	UAquariaSaveSubsystem* NextSaves = Next.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	AAquariaTankActor* NextTank = SpawnTank(*this, Next.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* NextController = Next.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* NextPawn = Next.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (TestNotNull(TEXT("The new world has the save subsystem"), NextSaves) && NextTank && TestNotNull(TEXT("The controller spawns"), NextController) && TestNotNull(TEXT("The pawn spawns"), NextPawn))
	{
		NextSaves->SetDirectoryOverride(Directory);
		NextController->ClientSetHUD(AAquariaHUD::StaticClass());
		Hud = Cast<AAquariaHUD>(NextController->GetHUD());
		NextController->Possess(NextPawn);
		if (TestNotNull(TEXT("The new session has the HUD"), Hud))
		{
			TestTrue(TEXT("The new session is offered the save"), Feedback().Contains(TEXT("is available: Load (F9).")));
			const FString Before = Contents(Storage.GetSlotPath(Slot));
			TestFalse(TEXT("The first save of a new session only asks"), NextController->QuickSave());
			TestTrue(TEXT("...saying the save on disk was not loaded"), Feedback().Contains(TEXT("was not loaded in this session")));
			TestFalse(TEXT("A second press at once (a key bounce) does not save"), NextController->QuickSave());
			TestEqual(TEXT("...and the save is unchanged"), Contents(Storage.GetSlotPath(Slot)), Before);
			FPlatformProcess::Sleep(0.45f);
			TestTrue(TEXT("A deliberate second press saves"), NextController->QuickSave());
			TestTrue(TEXT("...keeping the earlier save as the backup"), Contents(Storage.GetBackupPath(Slot)) == Before && Contents(Storage.GetSlotPath(Slot)) != Before);
			TestTrue(TEXT("Once this session has saved, saving does not ask"), NextController->QuickSave());

			// Showcase mode hides the UI, but not what saving and loading say.
			NextController->ToggleUI();
			TestFalse(TEXT("With the UI hidden, F9 still asks first"), NextController->QuickLoad());
			Hud->RefreshNow();
			TestTrue(TEXT("...and its question is shown, alone"), Hud->GetHudState().bHidden && Hud->GetHudWidget().IsValid()
				&& ContainsText(Hud->GetHudWidget()->CollectTexts(), TEXT("Press F9 again")) && !ContainsText(Hud->GetHudWidget()->CollectTexts(), TEXT("Hide UI")));
			TestTrue(TEXT("Feeding works with the UI hidden"), NextController->FeedFocusedTank());
			Hud->RefreshNow();
			TestFalse(TEXT("Other feedback stays hidden"), ContainsText(Hud->GetHudWidget()->CollectTexts(), TEXT("Fed ")));
			NextController->ToggleUI();
		}
	}
	Next.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAquascapeWorldTest, "Aquaria.World.Aquascape", AquariaTest::Flags)

bool FAquariaAquascapeWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AddExpectedMessagePlain(TEXT("1 aquascape items are not in this tank's catalog; they are kept in the save but not shown."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("could not undo an aquascape edit: the aquascape was changed outside its undo history."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("could not undo an aquascape edit: test stone would overlap test stone."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("RemoveScapeItem: item"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is already used in this simulation; a new aquascape item needs a new id."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto Items = [&]()
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		return State ? State->ScapeItems : TArray<FAquariaScapeItemState>();
	};
	auto Find = [&](const FGuid& ItemId)
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		const FAquariaScapeItemState* Found = State ? State->FindScapeItem(ItemId) : nullptr;
		return Found ? *Found : FAquariaScapeItemState();
	};
	auto Shown = [&]()
	{
		int32 Instances = 0;
		for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Tank->GetScapeItemMeshes())
		{
			Instances += Pair.Value ? Pair.Value->GetInstanceCount() : 0;
		}
		return Instances;
	};
	// The filter's pipes, the heater and the air stone, which the fish swim around as well.
	const int32 EquipmentObstacles = UAquariaFilterComponent::ComputeLayout(Tank->Setup.Geometry, Content.Filter.Get()).Obstacles.Num()
		+ AquariaHeaterLayout::Compute(Tank->Setup.Geometry, Tank->Setup.HeaterModel).Obstacles.Num()
		+ AquariaAirPumpLayout::Compute(Tank->Setup.Geometry, Tank->Setup.AirPumpModel).Obstacles.Num();
	auto SchoolObstacles = [&]() { return Tank->GetFishSchool()->GetSchool().GetObstacles().Num(); };
	auto FishClear = [&]()
	{
		const FAquariaFishSchoolSim& School = Tank->GetFishSchool()->GetSchool();
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			if (!School.IsValidFishPosition(Fish.ProfileIndex, Fish.Position))
			{
				return false;
			}
		}
		return School.GetFish().Num() > 0;
	};

	// The setup's starting aquascape is the state's, drawn and swum around.
	TestTrue(TEXT("The tank starts with its setup's aquascape"), Items() == AquariaTankSetup::BuildScapeItems(TankId, Tank->Setup));
	TestEqual(TEXT("One item is drawn"), Shown(), 1);
	TestEqual(TEXT("The fish swim around it, the filter's pipes, the heater and the air stone"), SchoolObstacles(), 1 + EquipmentObstacles);
	TestFalse(TEXT("Nothing to undo yet"), Tank->CanUndoScape() || Tank->CanRedoScape());
	const FAquariaScapeItemState SetupStone = Items().Num() == 1 ? Items()[0] : FAquariaScapeItemState();

	// Listeners of a change see the undo history as it is after the change.
	int32 ScapeBroadcasts = 0;
	bool bUndoSeenByListener = false;
	const FDelegateHandle Listener = Simulation->OnScapeChanged.AddLambda([&](const FGuid&)
	{
		++ScapeBroadcasts;
		bUndoSeenByListener = Tank->CanUndoScape();
	});

	// Placing a fern: it settles on the substrate, is drawn and swum around.
	FAquariaScapeItemState Fern = Scape.MakeItem(*Scape.Fern, -8.0, 30.0);
	Fern.PositionCm.Z = 20.0;
	FAquariaScapeCheck Check;
	TestTrue(TEXT("A fern is placed"), Tank->PlaceScapeItem(Fern, Check));
	TestTrue(TEXT("Listeners of the change see it in the undo history"), ScapeBroadcasts == 1 && bUndoSeenByListener);
	TestEqual(TEXT("The fern rests on the substrate"), Find(Fern.ItemId).PositionCm.Z, 5.0, 1e-12);
	TestEqual(TEXT("Two items are drawn"), Shown(), 2);
	TestEqual(TEXT("Each definition has its own coloured mesh"), Tank->GetScapeItemMeshes().Num(), 2);
	TestEqual(TEXT("The fish swim around the fern too"), SchoolObstacles(), 2 + EquipmentObstacles);
	TestTrue(TEXT("The placement can be undone"), Tank->CanUndoScape());
	TestTrue(TEXT("The fish are clear of the new obstacles"), FishClear());

	// A placement the rules refuse changes nothing.
	TestFalse(TEXT("A stone on the setup's stone is refused"), Tank->PlaceScapeItem(Scape.MakeItem(*Scape.Stone, 5.0, -25.0), Check));
	TestTrue(TEXT("...saying why"), Check.Has(EAquariaScapeProblem::OverlapsHardscape) && Check.OtherItemId == SetupStone.ItemId);
	TestEqual(TEXT("...and the aquascape is unchanged"), Items().Num(), 2);
	TestEqual(TEXT("...and there is nothing new to undo"), Tank->GetScapeHistory().GetUndoCount(), 1);
	FAquariaScapeItemState NoId = Scape.MakeItem(*Scape.Stone, -10.0, 0.0);
	NoId.ItemId.Invalidate();
	TestFalse(TEXT("An item without an id is refused"), Tank->PlaceScapeItem(NoId, Check));

	// Moving and turning the stone, then undo and redo.
	FAquariaScapeItemState Moved = SetupStone;
	Moved.PositionCm.X = -5.0;
	Moved.YawDeg = 45.0;
	TestTrue(TEXT("The stone moves"), Tank->PlaceScapeItem(Moved, Check));
	TestTrue(TEXT("...to where it was put"), Find(SetupStone.ItemId).PositionCm.X == -5.0 && Find(SetupStone.ItemId).YawDeg == 45.0 && Items().Num() == 2);
	TestTrue(TEXT("Undo puts the stone back"), Tank->UndoScape() && Find(SetupStone.ItemId) == SetupStone);
	TestTrue(TEXT("Redo moves it again"), Tank->RedoScape() && Find(SetupStone.ItemId).PositionCm.X == -5.0);
	TestFalse(TEXT("Nothing more to redo"), Tank->RedoScape());
	TestTrue(TEXT("Putting an item where it is changes nothing"), Tank->PlaceScapeItem(Find(SetupStone.ItemId), Check) && Tank->GetScapeHistory().GetUndoCount() == 2);

	// Removing the fern, then undo.
	const FAquariaScapeItemState PlacedFern = Find(Fern.ItemId);
	TestTrue(TEXT("The fern is removed"), Tank->RemoveScapeItem(Fern.ItemId) && Items().Num() == 1 && Shown() == 1 && SchoolObstacles() == 1 + EquipmentObstacles);
	TestFalse(TEXT("Removing an item that is not there fails"), Tank->RemoveScapeItem(FGuid::NewGuid()));
	TestTrue(TEXT("Undo brings the fern back as it was"), Tank->UndoScape() && Find(Fern.ItemId) == PlacedFern && Shown() == 2);
	TestTrue(TEXT("The fish are still clear"), FishClear());

	// A tall plant put right where a fish swims: the fish is moved out of it at once.
	FAquariaScapeItemState Grass;
	bool bFishInTheWay = false;
	for (const FAquariaFishSchoolSim::FFish& Fish : Tank->GetFishSchool()->GetSchool().GetFish())
	{
		const FAquariaScapeItemState Candidate = Scape.MakeItem(*Scape.Grass, Fish.Position.X, Fish.Position.Y, 1.4);
		const FAquariaScapeCheck GrassCheck = Tank->CheckScapeItem(Candidate);
		TArray<FAquariaSwimObstacle> Capsules;
		AquariaScapePlacement::AppendObstacles(*Scape.Grass, GrassCheck.Placed, Capsules);
		if (GrassCheck.IsValid() && Capsules.Num() == 1 && FMath::PointDistToSegment(Fish.Position, Capsules[0].PointA, Capsules[0].PointB) < Capsules[0].RadiusCm)
		{
			Grass = Candidate;
			bFishInTheWay = true;
			break;
		}
	}
	if (TestTrue(TEXT("A fish swims where a plant can be put"), bFishInTheWay))
	{
		TestTrue(TEXT("The plant is put over the fish"), Tank->PlaceScapeItem(Grass, Check));
		TestTrue(TEXT("...and every fish is clear of it at once"), FishClear());
		TestTrue(TEXT("The plant is removed again"), Tank->RemoveScapeItem(Grass.ItemId));
	}

	// Edits made without the tank's history: undo notices them instead of overwriting them unchecked.
	FAquariaScapeItemState StoneAway = Find(SetupStone.ItemId);
	StoneAway.PositionCm.Y = -10.0;
	TestTrue(TEXT("The stone is moved through the tank"), Tank->PlaceScapeItem(StoneAway, Check));
	FAquariaScapeItemState StoneElsewhere = Find(SetupStone.ItemId);
	StoneElsewhere.PositionCm.Y = 0.0;
	TestTrue(TEXT("...and then without it"), Simulation->PutScapeItem(TankId, StoneElsewhere, nullptr));
	TestFalse(TEXT("Undo then refuses"), Tank->UndoScape());
	TestTrue(TEXT("...leaving the stone where the other edit put it, and forgetting the history"), Find(SetupStone.ItemId) == StoneElsewhere && !Tank->CanUndoScape() && !Tank->CanRedoScape());
	FAquariaScapeItemState StoneBack = StoneElsewhere;
	StoneBack.PositionCm.Y = -20.0;
	TestTrue(TEXT("The stone is moved through the tank again"), Tank->PlaceScapeItem(StoneBack, Check));
	const FAquariaScapeItemState Intruder = Scape.MakeItem(*Scape.Stone, StoneElsewhere.PositionCm.X, 0.0);
	TestTrue(TEXT("...and another stone is put where it was, without the tank"), Simulation->PutScapeItem(TankId, Intruder, nullptr));
	TestFalse(TEXT("Undo then refuses to put the first stone into the second"), Tank->UndoScape());
	TestTrue(TEXT("...and forgets the history"), Find(SetupStone.ItemId).PositionCm.Y == -20.0 && !Tank->CanUndoScape());
	TestTrue(TEXT("The other stone is taken out again"), Simulation->RemoveScapeItem(TankId, Intruder.ItemId));

	// Refused edits change nothing and tell no one.
	const int32 BroadcastsBefore = ScapeBroadcasts;
	TestFalse(TEXT("The simulation refuses to remove an item that is not there"), Simulation->RemoveScapeItem(TankId, FGuid::NewGuid()));
	const FAquariaTankState* Running = Simulation->FindTank(TankId);
	FAquariaScapeItemState Reused = Scape.MakeItem(*Scape.Fern, 8.0, 10.0);
	Reused.ItemId = Running && Running->Fish.Num() > 0 ? Running->Fish[0].FishId : FGuid();
	TestFalse(TEXT("A new item may not take a fish's id"), Tank->PlaceScapeItem(Reused, Check));
	TestTrue(TEXT("...and the check says why"), Check.Has(EAquariaScapeProblem::NotApplied) && Check.Reasons.Num() == 1 && Check.Reasons[0].ToString().Contains(TEXT("refused the change")));
	TestTrue(TEXT("Refused edits broadcast nothing and leave nothing to undo"), ScapeBroadcasts == BroadcastsBefore && !Tank->CanUndoScape());
	Simulation->OnScapeChanged.Remove(Listener);

	// New driftwood (M11): it gets all its definition's tannins for its size, whatever the candidate
	// carried; resized, it keeps what it has left, scaled with the square of its size.
	{
		Scape.Branch->TanninMg = 1000.0;
		Scape.Branch->TanninReleasePerDay = 0.02;
		FAquariaScapeItemState Branch = Scape.MakeItem(*Scape.Branch, 8.0, 10.0);
		Branch.TanninRemainingMg = 5.0;
		const bool bPlaced = Tank->PlaceScapeItem(Branch, Check);
		TestTrue(FString::Printf(TEXT("New driftwood is placed (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
		const FAquariaScapeItemState Placed = Find(Branch.ItemId);
		TestTrue(FString::Printf(TEXT("...with all its tannins, 1000 mg released 2%% a day (has %g mg, %g)"), Placed.TanninRemainingMg, Placed.TanninReleasePerDay),
			Placed.TanninRemainingMg == 1000.0 && Placed.TanninReleasePerDay == 0.02);
		FAquariaScapeItemState Bigger = Placed;
		Bigger.Scale = 1.2;
		Bigger.TanninRemainingMg = 0.0;
		TestTrue(TEXT("The driftwood is made larger"), Tank->PlaceScapeItem(Bigger, Check));
		TestEqual(TEXT("...keeping its tannins, scaled with its size (1000 x 1.2^2)"), Find(Branch.ItemId).TanninRemainingMg, 1440.0, 1e-6);
		TestTrue(TEXT("...and their release rate"), Find(Branch.ItemId).TanninReleasePerDay == 0.02);
		// Weeks of leaching later (set directly: the subsystem gives no write access), undo takes
		// the resize back and redo makes it again: the wood keeps what it has left throughout.
		const_cast<FAquariaScapeItemState*>(Simulation->FindTank(TankId)->FindScapeItem(Branch.ItemId))->TanninRemainingMg = 600.0;
		TestTrue(TEXT("The resize is undone"), Tank->UndoScape());
		TestEqual(TEXT("...the wood keeping what it has left, scaled back (600 / 1.2^2)"), Find(Branch.ItemId).TanninRemainingMg, 600.0 / 1.44, 1e-6);
		TestTrue(TEXT("Undoing the placement takes the wood out"), Tank->UndoScape() && !Simulation->FindTank(TankId)->FindScapeItem(Branch.ItemId));
		TestTrue(TEXT("Redoing it puts the wood back"), Tank->RedoScape());
		TestEqual(TEXT("...as it was when taken out, not as new"), Find(Branch.ItemId).TanninRemainingMg, 600.0 / 1.44, 1e-6);
		TestTrue(TEXT("Redoing the resize"), Tank->RedoScape());
		TestEqual(TEXT("...scales it again"), Find(Branch.ItemId).TanninRemainingMg, 600.0, 1e-6);
		TestTrue(TEXT("The driftwood is taken out again"), Tank->RemoveScapeItem(Branch.ItemId));
		Scape.Branch->TanninMg = 0.0;
		Scape.Branch->TanninReleasePerDay = 0.0;
	}

	// Save, change, load: the saved aquascape comes back and the history is forgotten.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The aquascape is saved"), Saves->SaveGame(Slot, Saved));
	const TArray<FAquariaScapeItemState> SavedItems = Items();
	Tank->RemoveScapeItem(Fern.ItemId);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	TestTrue(TEXT("The saved aquascape is back"), Items() == SavedItems);
	TestTrue(TEXT("A load forgets the undo history"), !Tank->CanUndoScape() && !Tank->CanRedoScape());
	TestEqual(TEXT("The loaded aquascape is drawn"), Shown(), SavedItems.Num());
	TestEqual(TEXT("...and swum around"), SchoolObstacles(), SavedItems.Num() + EquipmentObstacles);

	// A save from before aquascapes were saved (version 1): the tank takes its setup's aquascape.
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	auto RewriteSave = [&](TFunctionRef<void(FJsonObject&)> Change)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			AddError(TEXT("The save could not be read back."));
			return;
		}
		Change(*Root);
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		FFileHelper::SaveStringToFile(Out, *Path);
	};
	RewriteSave([](FJsonObject& Root)
	{
		Root.SetNumberField(TEXT("schema_version"), 1);
		for (const TSharedPtr<FJsonValue>& TankValue : Root.GetArrayField(TEXT("tanks")))
		{
			TankValue->AsObject()->RemoveField(TEXT("scape"));
			TankValue->AsObject()->RemoveField(TEXT("scape_from_setup"));
		}
	});
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 1 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("Upgraded the save from version 1 to 2")));
	TestTrue(TEXT("...and the tank takes its setup's aquascape"), Items() == AquariaTankSetup::BuildScapeItems(TankId, Tank->Setup));
	const FAquariaTankState* AfterOld = Simulation->FindTank(TankId);
	TestTrue(TEXT("...which is now the tank's own"), AfterOld && !AfterOld->bScapeFromSetup);
	TestEqual(TEXT("...drawn"), Shown(), 1);
	TestTrue(TEXT("It can be edited at once"), Tank->PlaceScapeItem(Scape.MakeItem(*Scape.Carpet, -8.0, 30.0), Check) && Items().Num() == 2);

	// A save naming an item this tank's catalog lacks: kept (and saved again), not drawn, with a warning.
	TestTrue(TEXT("The edited aquascape is saved"), Saves->SaveGame(Slot, Saved));
	RewriteSave([](FJsonObject& Root)
	{
		const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
		if (Tanks.Num() > 0)
		{
			const TArray<TSharedPtr<FJsonValue>>& ScapeItems = Tanks[0]->AsObject()->GetArrayField(TEXT("scape"));
			if (ScapeItems.Num() > 0)
			{
				ScapeItems[0]->AsObject()->SetStringField(TEXT("definition_id"), TEXT("scape.from_a_mod"));
			}
		}
	});
	TestTrue(TEXT("A save with an unknown item loads"), Saves->LoadGame(Slot, Loaded));
	TestTrue(TEXT("...keeping the item"), Items().ContainsByPredicate([](const FAquariaScapeItemState& Item) { return Item.DefinitionId == TEXT("scape.from_a_mod"); }));
	TestEqual(TEXT("...not drawing it"), Shown(), Items().Num() - 1);
	TestTrue(TEXT("...and saying so"), ContainsText(Tank->GetConfigurationWarnings(), TEXT("1 aquascape items are not in this tank's catalog")));
	TestTrue(TEXT("Editing after it doesn't log the warning again"), Tank->PlaceScapeItem(Scape.MakeItem(*Scape.Fern, 8.0, 10.0), Check));
	TestTrue(TEXT("...while the tank still says so"), ContainsText(Tank->GetConfigurationWarnings(), TEXT("1 aquascape items are not in this tank's catalog")));

	World.End(*this);
	return true;
}

// M37: an item whose definition names art meshes draws the one its id picks, with the mesh's own
// material, where its placeholder shape would be; the construction ghost and the selection marker
// show the same mesh; a mesh that cannot be loaded leaves the placeholder shape, with one warning,
// and every item whose mesh is missing is drawn, whichever variant its id picks. A plant's markers
// are its shape (M38). (Aquaria.Art.ScapeMeshes checks the meshes themselves.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeArtWorldTest, "Aquaria.World.ScapeArt", AquariaTest::Flags)

bool FAquariaScapeArtWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	// The tank tries to load each missing mesh once (the engine says it failed), and says so once.
	for (const TCHAR* Missing : { TEXT("SM_Not_Made"), TEXT("SM_Never_Made") })
	{
		AddExpectedMessagePlain(FString::Printf(TEXT("%s could not be loaded; its placeholder shape is drawn."), Missing), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		AddExpectedMessagePlain(FString::Printf(TEXT("Failed to find object 'Object /Game/Aquaria/Art/Scape/%s.%s'"), Missing, Missing), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	}

	const TSoftObjectPtr<UStaticMesh> Art[] = {
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Driftwood_Branch_01.SM_Driftwood_Branch_01"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Driftwood_Branch_02.SM_Driftwood_Branch_02"))) };
	UStaticMesh* const Meshes[] = { Art[0].LoadSynchronous(), Art[1].LoadSynchronous() };
	const UStaticMesh* const Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!TestTrue(TEXT("The driftwood art is imported (Scripts/Editor/ImportArt.py)"), Meshes[0] && Meshes[1]) || !TestNotNull(TEXT("The engine sphere loads"), Sphere))
	{
		return false;
	}

	// The test branch draws the two driftwood meshes; the test stone names two meshes never made.
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	Scape.Branch->Meshes = { Art[0], Art[1] };
	// The test fern draws the Java fern's art (M38).
	Scape.Fern->Meshes = {
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Plant_JavaFern_01.SM_Plant_JavaFern_01"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Plant_JavaFern_02.SM_Plant_JavaFern_02"))) };
	Scape.Stone->Meshes = {
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Not_Made.SM_Not_Made"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Scape/SM_Never_Made.SM_Never_Made"))) };

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	AAquariaTankActor* Tank = Simulation ? SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0))) : nullptr;
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto Find = [&](const FGuid& ItemId)
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		const FAquariaScapeItemState* Found = State ? State->FindScapeItem(ItemId) : nullptr;
		return Found ? *Found : FAquariaScapeItemState();
	};
	auto Part = [&](const FName Key) -> const UInstancedStaticMeshComponent*
	{
		const TObjectPtr<UInstancedStaticMeshComponent>* Found = Tank->GetScapeItemMeshes().Find(Key);
		return Found ? Found->Get() : nullptr;
	};
	auto Instances = [&](const FName Key)
	{
		const UInstancedStaticMeshComponent* Component = Part(Key);
		return Component ? Component->GetInstanceCount() : 0;
	};
	// The parts the tank draws the branch with: one per variant.
	const FName BranchArt[] = { AAquariaTankActor::GetScapePartName(Scape.Branch->ItemId, 0), AAquariaTankActor::GetScapePartName(Scape.Branch->ItemId, 1) };
	TestEqual(TEXT("A part's name is the item's id and the variant"), BranchArt[1].ToString(), FString(TEXT("scape.test_branch#1")));
	TestNotEqual(TEXT("Ids that differ only in their closing number name different parts"),
		AAquariaTankActor::GetScapePartName(TEXT("scape.seiryu_45"), 1), AAquariaTankActor::GetScapePartName(TEXT("scape.seiryu_60"), 1));
	TestNotEqual(TEXT("...also against a placeholder's"), AAquariaTankActor::GetScapePartName(TEXT("scape.seiryu_1")), AAquariaTankActor::GetScapePartName(TEXT("scape.seiryu"), 0));

	// The setup's stone: its art cannot be loaded, so its placeholder sphere is drawn, coloured.
	const UInstancedStaticMeshComponent* Stones = Part(Scape.Stone->ItemId);
	TestTrue(TEXT("A stone whose mesh cannot be loaded is drawn as its placeholder shape"), Stones && Stones->GetStaticMesh() == Sphere && Stones->GetInstanceCount() == 1);
	TestTrue(TEXT("...in its colour"), Stones && Cast<UMaterialInstanceDynamic>(Stones->GetMaterial(0)) != nullptr);

	// Three branches: two whose ids pick the first mesh, one the second.
	auto IdOfVariant = [](int32 Variant, uint32 First) -> FGuid
	{
		for (uint32 A = First;; ++A)
		{
			const FGuid Id(A, 0x5EEDu, 0xB4A1Cu, 37u);
			if (AquariaScapePlacement::GetMeshVariant(Id, 2) == Variant)
			{
				return Id;
			}
		}
	};
	const FGuid FirstA = IdOfVariant(0, 1u);
	const FGuid FirstB = IdOfVariant(0, FirstA.A + 1u);
	const FGuid Second = IdOfVariant(1, 1u);
	const FAquariaScapeItemState Branches[] = {
		Scape.MakeItem(*Scape.Branch, -14.0, 22.0, 1.0, 0.0, FirstA),
		Scape.MakeItem(*Scape.Branch, -4.0, 22.0, 1.0, 0.0, Second),
		Scape.MakeItem(*Scape.Branch, 6.0, 22.0, 1.0, 0.0, FirstB) };
	FAquariaScapeCheck Check;
	for (const FAquariaScapeItemState& Branch : Branches)
	{
		const bool bPlaced = Tank->PlaceScapeItem(Branch, Check);
		TestTrue(FString::Printf(TEXT("A branch is placed at X %.0f (%s)"), Branch.PositionCm.X, *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
	}
	const UInstancedStaticMeshComponent* FirstPart = Part(BranchArt[0]);
	const UInstancedStaticMeshComponent* SecondPart = Part(BranchArt[1]);
	TestTrue(TEXT("The two branches whose ids pick the first mesh are drawn with it"), FirstPart && FirstPart->GetStaticMesh() == Meshes[0] && FirstPart->GetInstanceCount() == 2);
	TestTrue(TEXT("The third is drawn with the second mesh"), SecondPart && SecondPart->GetStaticMesh() == Meshes[1] && SecondPart->GetInstanceCount() == 1);
	TestNull(TEXT("No branch is drawn as a placeholder"), Part(Scape.Branch->ItemId));
	TestTrue(TEXT("The art draws with its own material, not a coloured placeholder one"), FirstPart && SecondPart
		&& FirstPart->GetNumOverrideMaterials() == 0 && FirstPart->GetMaterial(0) == Meshes[0]->GetMaterial(0)
		&& SecondPart->GetNumOverrideMaterials() == 0 && SecondPart->GetMaterial(0) == Meshes[1]->GetMaterial(0));
	if (SecondPart && SecondPart->GetInstanceCount() == 1)
	{
		// Sized and placed as the placeholder cylinder would be: the item's obstacles and picking
		// (which use its shape) are unchanged.
		FTransform Drawn;
		SecondPart->GetInstanceTransform(0, Drawn, /*bWorldSpace*/ false);
		const FTransform Expected = AquariaScapePlacement::GetShapeTransform(*Scape.Branch, Find(Second));
		TestTrue(FString::Printf(TEXT("The art is drawn where its shape would be (%s; expected %s)"), *Drawn.ToString(), *Expected.ToString()), Drawn.Equals(Expected, 1e-4));
	}

	// The ghost and the selection marker show the mesh the item is drawn with.
	Tank->ShowScapeGhost(Find(Second), true);
	TestTrue(TEXT("The ghost of a placed branch shows its mesh"), Tank->GetScapeGhostMesh() && Tank->GetScapeGhostMesh()->GetStaticMesh() == Meshes[1]);
	const FAquariaScapeItemState NewBranch = Scape.MakeItem(*Scape.Branch, 16.0, 22.0, 1.0, 0.0, IdOfVariant(0, Second.A + 1u));
	Tank->ShowScapeGhost(NewBranch, true);
	TestTrue(TEXT("The ghost of a new branch shows the mesh it will have"), Tank->GetScapeGhostMesh() && Tank->GetScapeGhostMesh()->GetStaticMesh() == Meshes[0]);
	Tank->HideScapeGhost();
	Tank->SetSelectedScapeItem(Second);
	TestTrue(TEXT("The selection marker shows the selected branch's mesh"), Tank->GetScapeSelectionMesh() && Tank->GetScapeSelectionMesh()->GetStaticMesh() == Meshes[1]);
	Tank->SetSelectedScapeItem(FGuid());

	// An item keeps its mesh when it is moved and turned, and after undo.
	FAquariaScapeItemState Moved = Find(Second);
	Moved.PositionCm.Y = -2.0;
	Moved.YawDeg = 4.0;
	const bool bMoved = Tank->PlaceScapeItem(Moved, Check);
	TestTrue(FString::Printf(TEXT("The branch is moved and turned (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bMoved);
	TestTrue(TEXT("...and keeps its mesh"), Instances(BranchArt[0]) == 2 && Instances(BranchArt[1]) == 1);
	TestTrue(TEXT("Removing it leaves the other mesh's branches"), Tank->RemoveScapeItem(Second) && Instances(BranchArt[0]) == 2 && Instances(BranchArt[1]) == 0);
	TestTrue(TEXT("Undo brings it back with its mesh"), Tank->UndoScape() && Instances(BranchArt[0]) == 2 && Instances(BranchArt[1]) == 1);

	// Stones whose ids pick each of the two missing meshes: every one is drawn as the placeholder
	// (one component for them all), and each missing mesh is reported once, not on every redraw
	// (the expected messages count them).
	const FAquariaScapeItemState MoreStones[] = {
		Scape.MakeItem(*Scape.Stone, -12.0, -30.0, 1.0, 0.0, IdOfVariant(0, 1000u)),
		Scape.MakeItem(*Scape.Stone, -12.0, -44.0, 1.0, 0.0, IdOfVariant(1, 1000u)) };
	for (const FAquariaScapeItemState& Stone : MoreStones)
	{
		const bool bPlaced = Tank->PlaceScapeItem(Stone, Check);
		TestTrue(FString::Printf(TEXT("A stone is placed at Y %.0f (%s)"), Stone.PositionCm.Y, *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
	}
	TestEqual(TEXT("All three stones are drawn as the placeholder"), Instances(Scape.Stone->ItemId), 3);
	TestTrue(TEXT("...by one component"), !Part(AAquariaTankActor::GetScapePartName(Scape.Stone->ItemId, 0)) && !Part(AAquariaTankActor::GetScapePartName(Scape.Stone->ItemId, 1)));
	TestTrue(TEXT("A redraw draws them all again"), Tank->UndoScape() && Tank->RedoScape() && Instances(Scape.Stone->ItemId) == 3);

	// A plant (M38) is drawn with its art, but its ghost and selection marker are its shape: its
	// leaves are single sheets, which the one-sided marker material would draw by halves, and a
	// still copy would cut through its swaying leaves.
	const FAquariaScapeItemState Fern = Scape.MakeItem(*Scape.Fern, 10.0, -8.0, 1.0, 0.0, IdOfVariant(1, 2000u));
	const bool bFernPlaced = Tank->PlaceScapeItem(Fern, Check);
	TestTrue(FString::Printf(TEXT("A fern is placed (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bFernPlaced);
	TestEqual(TEXT("...and drawn with its art"), Instances(AAquariaTankActor::GetScapePartName(Scape.Fern->ItemId, 1)), 1);
	const UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	Tank->ShowScapeGhost(Fern, true);
	TestTrue(TEXT("A plant's ghost is its shape"), Cone && Tank->GetScapeGhostMesh() && Tank->GetScapeGhostMesh()->GetStaticMesh() == Cone);
	Tank->HideScapeGhost();
	Tank->SetSelectedScapeItem(Fern.ItemId);
	TestTrue(TEXT("...and so is its selection marker"), Cone && Tank->GetScapeSelectionMesh() && Tank->GetScapeSelectionMesh()->GetStaticMesh() == Cone);
	Tank->SetSelectedScapeItem(FGuid());

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishArtWorldTest, "Aquaria.World.FishArt", AquariaTest::Flags)

bool FAquariaFishArtWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	using namespace AquariaFishBodyPlan;
	// The school tries to load the missing mesh once (the engine says it failed), and says so once.
	AddExpectedMessagePlain(TEXT("species.test_large's mesh /Game/Aquaria/Art/Fish/SM_Fish_NotMade.SM_Fish_NotMade could not be loaded; its placeholder is drawn."),
		ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Failed to find object 'Object /Game/Aquaria/Art/Fish/SM_Fish_NotMade.SM_Fish_NotMade'"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	const TSoftObjectPtr<UStaticMesh> NeonArt(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Fish/SM_Fish_NeonTetra.SM_Fish_NeonTetra")));
	const UStaticMesh* Neon = NeonArt.LoadSynchronous();
	const UMaterialInterface* FishMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Aquaria/Art/Materials/M_AquariaFish.M_AquariaFish"));
	const UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!TestNotNull(TEXT("The neon tetra's art is imported (Scripts/Editor/ImportArt.py)"), Neon) || !TestNotNull(TEXT("The fish material is imported"), FishMaterial)
		|| !TestNotNull(TEXT("The engine sphere loads"), Sphere))
	{
		return false;
	}

	// The small test fish are drawn with the neon tetra's art; the large ones name a mesh never made.
	const FContent Content;
	Content.Small->Mesh = NeonArt;
	Content.Large->Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Fish/SM_Fish_NotMade.SM_Fish_NotMade")));

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	AAquariaTankActor* Tank = Simulation ? SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0))) : nullptr;
	UAquariaFishSchoolComponent* School = Tank ? Tank->GetFishSchool() : nullptr;
	if (!School || !TestTrue(TEXT("The fish school runs"), School->IsRunning()) || !TestEqual(TEXT("Both species are drawn"), School->GetSpeciesCount(), 2))
	{
		World.End(*this);
		return false;
	}

	TestTrue(TEXT("The small fish are drawn with their art"), School->IsDrawnWithArt(0));
	const UInstancedStaticMeshComponent* Art = School->GetBodyInstances(0);
	TestTrue(TEXT("...one art mesh for each of the 6"), Art && Art->GetStaticMesh() == Neon && Art->GetInstanceCount() == 6);
	TestNull(TEXT("...and no tail fins of their own"), School->GetTailInstances(0));
	TestTrue(TEXT("...in the mesh's own material, the fish material"), Art && Art->GetNumOverrideMaterials() == 0 && Art->GetMaterial(0) == FishMaterial);
	TestTrue(FString::Printf(TEXT("...each instance with the bend's %d custom values"), ArtCustomDataCount), Art && Art->NumCustomDataFloats == ArtCustomDataCount);
	TestFalse(TEXT("The large fish's mesh does not load: they are drawn as the placeholder"), School->IsDrawnWithArt(1));
	TestTrue(TEXT("...a sphere body and a cone tail for each of the 2"), School->GetBodyInstances(1) && School->GetBodyInstances(1)->GetStaticMesh() == Sphere
		&& School->GetBodyInstances(1)->GetInstanceCount() == 2 && School->GetTailInstances(1) && School->GetTailInstances(1)->GetInstanceCount() == 2);
	if (!Art || Art->GetInstanceCount() != 6 || Art->NumCustomDataFloats != ArtCustomDataCount)
	{
		World.End(*this);
		return false;
	}

	// The small fish, in instance order (the school's order).
	TArray<int32> Members;
	for (int32 Index = 0; Index < School->GetSchool().GetFish().Num(); ++Index)
	{
		if (School->GetSchool().GetFish()[Index].ProfileIndex == 0)
		{
			Members.Add(Index);
		}
	}
	const FShape Shape = School->GetSchool().GetProfiles()[0].GetShape();
	// Every art fish drawn at its pose, scaled to its length, with its tail phase and swing (none
	// when dead) in its custom data and, for the motion vectors, the values it was drawn with at
	// the last frame.
	auto CheckDrawn = [&](const TCHAR* When, const TArray<float>& LastFrame)
	{
		const TArray<float>& Data = Art->PerInstanceSMCustomData;
		if (!TestEqual(FString::Printf(TEXT("%s: the custom data holds every fish"), When), Data.Num(), Members.Num() * ArtCustomDataCount))
		{
			return;
		}
		for (int32 Instance = 0; Instance < Members.Num(); ++Instance)
		{
			const FAquariaFishSchoolSim::FFish& Fish = School->GetSchool().GetFish()[Members[Instance]];
			FTransform Drawn;
			Art->GetInstanceTransform(Instance, Drawn, /*bWorldSpace*/ false);
			const double Size = GetIndividualSizeShare(Fish.FishId);
			const FTransform Expected = ComputeArtTransform(Shape, Fish.GetPose(), Size);
			TestTrue(FString::Printf(TEXT("%s: fish %d is drawn at its pose (%s; expected %s)"), When, Instance, *Drawn.ToString(), *Expected.ToString()), Drawn.Equals(Expected, 1e-3));
			TestTrue(FString::Printf(TEXT("%s: ...scaled to its own share (%.3f) of its species' length, %.1f cm (%s)"), When, Size, Shape.LengthCm, *Drawn.GetScale3D().ToString()),
				Fish.FishId.IsValid() && Size < 1.0 + 1e-12 && Drawn.GetScale3D().Equals(FVector(Size * Shape.LengthCm / ArtMeshLengthCm), 1e-6));
			const float* Values = &Data[Instance * ArtCustomDataCount];
			TestEqual(FString::Printf(TEXT("%s: ...in its own tone"), When), Values[ArtCustomDataTone], static_cast<float>(GetIndividualTone(Fish.FishId)));
			TestEqual(FString::Printf(TEXT("%s: ...its tail phase"), When), Values[ArtCustomDataPhase], static_cast<float>(Fish.TailPhaseRad));
			TestEqual(FString::Printf(TEXT("%s: ...its swing"), When), Values[ArtCustomDataSwing], static_cast<float>(GetArtSwingSine(Shape, Fish.bDead)));
			if (LastFrame.Num() == Data.Num())
			{
				TestEqual(FString::Printf(TEXT("%s: ...the last frame's phase"), When), Values[ArtCustomDataPreviousPhase], LastFrame[Instance * ArtCustomDataCount + ArtCustomDataPhase]);
				TestEqual(FString::Printf(TEXT("%s: ...the last frame's swing"), When), Values[ArtCustomDataPreviousSwing], LastFrame[Instance * ArtCustomDataCount + ArtCustomDataSwing]);
			}
		}
	};

	World.Tick(0.25);
	TArray<float> LastFrame = Art->PerInstanceSMCustomData;
	CheckDrawn(TEXT("Swimming"), TArray<float>());
	TestTrue(FString::Printf(TEXT("A living fish swings (%.3f)"), LastFrame[ArtCustomDataSwing]), LastFrame[ArtCustomDataSwing] > 0.1f);

	// The next frame: its values become the last frame's.
	World.Tick(1.0 / 60.0);
	CheckDrawn(TEXT("The next frame"), LastFrame);
	int32 Beating = 0;
	for (int32 Instance = 0; Instance < Members.Num(); ++Instance)
	{
		Beating += Art->PerInstanceSMCustomData[Instance * ArtCustomDataCount + ArtCustomDataPhase] != LastFrame[Instance * ArtCustomDataCount + ArtCustomDataPhase] ? 1 : 0;
	}
	TestEqual(TEXT("Every tail beats from one frame to the next"), Beating, Members.Num());

	// Drawn more than once in a frame (the fish moving in between): the values it was drawn with
	// at the last frame stay the last frame's. The test world counts a new frame after its tick,
	// so the first of these draws starts one; the second is in the same frame.
	LastFrame = Art->PerInstanceSMCustomData;
	for (int32 Draw = 0; Draw < 2; ++Draw)
	{
		School->GetMutableSchool().Tick(1.0 / 60.0);
		TestTrue(FString::Printf(TEXT("Draw %d in the frame works"), Draw + 1), School->UpdateInstanceTransforms());
	}
	CheckDrawn(TEXT("Drawn twice in a frame"), LastFrame);
	World.Tick(1.0 / 60.0);  // The world's tick is that frame's too; it ends it.

	// A fish that dies lies straight: no swing.
	const FGuid DyingId = School->GetSchool().GetFish()[Members[2]].FishId;
	TestTrue(TEXT("A small fish dies"), School->GetMutableSchool().SetFishDead(DyingId, /*bAtRest*/ true));
	LastFrame = Art->PerInstanceSMCustomData;
	World.Tick(1.0 / 60.0);
	CheckDrawn(TEXT("One dead"), LastFrame);
	TestEqual(TEXT("The dead fish does not swing"), Art->PerInstanceSMCustomData[2 * ArtCustomDataCount + ArtCustomDataSwing], 0.0f);
	TestTrue(TEXT("...the living ones still do"), Art->PerInstanceSMCustomData[1 * ArtCustomDataCount + ArtCustomDataSwing] > 0.1f);

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantsWorldTest, "Aquaria.World.Plants", AquariaTest::Flags)

bool FAquariaPlantsWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// A tank whose setup has a stone, a fern and a grass, its plants starting overgrown.
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	const FTransform Transform(FVector(0.0, 0.0, 81.0));
	AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
	if (!TestNotNull(TEXT("The tank spawns"), Tank))
	{
		World.End(*this);
		return false;
	}
	Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Scape);
	for (const TPair<const UAquariaScapeItemDefinition*, FVector2D>& Entry : { TPair<const UAquariaScapeItemDefinition*, FVector2D>(Scape.Fern.Get(), FVector2D(-8.0, 24.0)),
		TPair<const UAquariaScapeItemDefinition*, FVector2D>(Scape.Grass.Get(), FVector2D(19.0, 0.0)) })
	{
		FAquariaScapePlacement Placement;
		Placement.Item = const_cast<UAquariaScapeItemDefinition*>(Entry.Key);
		Placement.PositionCm = Entry.Value;
		Tank->Setup.Scape.Add(Placement);
	}
	Tank->Setup.InitialPlantFullness = 1.5;
	Tank->GetFilter()->FilterModel = Content.Filter.Get();
	Tank->FinishSpawning(Transform);
	if (!TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto State = [&]() { return Simulation->FindTank(TankId); };
	auto ItemOf = [&](const UAquariaScapeItemDefinition& Definition)
	{
		const FAquariaScapeItemState* Found = State() ? State()->ScapeItems.FindByPredicate([&Definition](const FAquariaScapeItemState& Item) { return Item.DefinitionId == Definition.ItemId; }) : nullptr;
		return Found ? *Found : FAquariaScapeItemState();
	};
	auto Fullness = [&](const FGuid& ItemId)
	{
		const FAquariaPlantState* Plant = State() ? State()->FindPlant(ItemId) : nullptr;
		return Plant ? Plant->GetFullness() : -1.0;
	};
	const FAquariaScapeItemState Fern = ItemOf(*Scape.Fern);
	const FAquariaScapeItemState Grass = ItemOf(*Scape.Grass);
	const FAquariaSimTuning& Tuning = Simulation->GetTuning();
	const FAquariaTankGeometry& Geometry = Tank->Setup.Geometry;

	// The setup's plant items are planted at its InitialPlantFullness; the stone is not a plant.
	TestEqual(TEXT("Each plant item of the setup is planted, the stone not"), State() ? State()->Plants.Num() : 0, 2);
	TestEqual(TEXT("...at the setup's starting fullness"), Fullness(Fern.ItemId), 1.5, 1e-9);
	const double OvergrownHeight = AquariaScapePlacement::GetGrowthHeightFactor(Geometry, *Scape.Fern, Fern, 1.5);
	TestTrue(TEXT("An overgrown plant is drawn taller than placed"), OvergrownHeight > 1.0);
	TestEqual(TEXT("...as tall as its growth makes it"), Tank->GetDrawnHeightFactor(Fern.ItemId), OvergrownHeight);
	TestEqual(TEXT("Anything not a plant is drawn as placed"), Tank->GetDrawnHeightFactor(ItemOf(*Scape.Stone).ItemId), 1.0);

	// A plant placed in construction starts young, and is drawn smaller.
	FAquariaScapeCheck Check;
	const FAquariaScapeItemState Carpet = Scape.MakeItem(*Scape.Carpet, -10.0, 45.0);
	TestTrue(TEXT("A plant is placed"), Tank->PlaceScapeItem(Carpet, Check));
	TestEqual(TEXT("...planted at the new-plant fullness"), Fullness(Carpet.ItemId), Tuning.NewPlantFullness, 1e-9);
	const double YoungHeight = AquariaScapePlacement::GetGrowthHeightFactor(Geometry, *Scape.Carpet, Carpet, Tuning.NewPlantFullness);
	TestTrue(TEXT("...and drawn smaller than placed"), YoungHeight < 1.0 && Tank->GetDrawnHeightFactor(Carpet.ItemId) == YoungHeight);
	TestTrue(TEXT("Removing it removes its plant"), Tank->RemoveScapeItem(Carpet.ItemId) && Fullness(Carpet.ItemId) < 0.0);
	TestTrue(TEXT("Undoing the removal plants it again, young"), Tank->UndoScape() && FMath::IsNearlyEqual(Fullness(Carpet.ItemId), Tuning.NewPlantFullness));

	// Trimming through the HUD.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Hud->OpenPanel(EAquariaHudPanel::Plants);
	const FAquariaPlantsView* View = &Hud->GetHudState().Plants;
	TestEqual(TEXT("The plants panel lists the tank's plants"), View->Plants.Num(), 3);
	TestTrue(TEXT("...named from the catalog, in the aquascape's order"), View->Plants.Num() == 3 && View->Plants[0].Name.ToString() == TEXT("test fern 1")
		&& View->Plants[1].Name.ToString() == TEXT("test grass 1") && View->Plants[2].Name.ToString() == TEXT("test carpet 1"));
	TestTrue(TEXT("...with the overgrown ones to trim"), View->bCanTrimAny && View->Plants.Num() == 3 && View->Plants[0].bCanTrim && !View->Plants[2].bCanTrim);
	TestTrue(TEXT("...and the light's schedule (the game starts at 09:00)"), View->Light.ToString() == TEXT("Light off until 10:00"));

	const double TrimmedBefore = State() ? State()->Ledger.RemovedByTrimmingMgN : 0.0;
	TestTrue(TEXT("Trimming the fern cuts it"), Hud->TrimPlant(Fern.ItemId));
	TestEqual(TEXT("...back to the trim target"), Fullness(Fern.ItemId), Tuning.TrimTargetFullness, 1e-9);
	TestTrue(TEXT("...its nitrogen leaving the tank with the cuttings"), State() && State()->Ledger.RemovedByTrimmingMgN > TrimmedBefore);
	TestTrue(TEXT("...said in the feedback"), Hud->GetHudState().Feedback.ToString().StartsWith(TEXT("Trimmed test fern 1 back to 80% of full size")));
	const double TrimmedHeight = AquariaScapePlacement::GetGrowthHeightFactor(Geometry, *Scape.Fern, Fern, Tuning.TrimTargetFullness);
	TestTrue(TEXT("...and it is drawn shorter at once"), TrimmedHeight < 1.0 && Tank->GetDrawnHeightFactor(Fern.ItemId) == TrimmedHeight);
	TestFalse(TEXT("A trimmed plant is not trimmed again"), Hud->TrimPlant(Fern.ItemId));
	Hud->RefreshNow();
	TestTrue(TEXT("...the feedback says why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("not large enough to trim")));
	TestFalse(TEXT("An item without a plant is not trimmed"), Hud->TrimPlant(ItemOf(*Scape.Stone).ItemId));
	TestEqual(TEXT("Trim all trims the grass, the only plant left to trim"), Hud->TrimAllPlants(), 1);
	TestEqual(TEXT("...back to the trim target"), Fullness(Grass.ItemId), Tuning.TrimTargetFullness, 1e-9);
	TestEqual(TEXT("Trim all again trims none"), Hud->TrimAllPlants(), 0);
	TestFalse(TEXT("...and the panel offers no trimming"), Hud->GetHudState().Plants.bCanTrimAny);

	// As the simulation runs, plants grow by day and shed leaves, and are drawn at their size.
	const double SizeBefore = Fullness(Fern.ItemId);
	Simulation->RunSteps(FMath::CeilToInt32(5.0 * AquariaUnits::SecondsPerDay / Simulation->GetClock().StepSeconds));
	AddInfo(FString::Printf(TEXT("The fern went from %.3f to %.3f of full size in five days."), SizeBefore, Fullness(Fern.ItemId)));
	TestNotEqual(TEXT("Over five days the fern's size changes"), Fullness(Fern.ItemId), SizeBefore);
	TestEqual(TEXT("...and it is drawn at its new size"), Tank->GetDrawnHeightFactor(Fern.ItemId),
		AquariaScapePlacement::GetGrowthHeightFactor(Geometry, *Scape.Fern, Fern, Fullness(Fern.ItemId)));

	// Algae (M8): a tank loaded with algae on 60% of its glass and a green tint is drawn so, and
	// scrubbing the glass through the HUD knocks the film loose into the water.
	{
		FAquariaSaveData Coated = Simulation->CaptureSaveData();
		FAquariaTankState* CoatedTank = Coated.Tanks.FindByPredicate([&TankId](const FAquariaTankState& Each) { return Each.TankId == TankId; });
		if (TestNotNull(TEXT("The tank is in the captured state"), CoatedTank))
		{
			CoatedTank->AlgaeFilmMg = 0.6 * FAquariaTankSimulator::GetAlgaeFilmCapacityMg(CoatedTank->Water, Tuning);
			CoatedTank->AlgaeFilmNMgN = CoatedTank->AlgaeFilmMg * Tuning.AlgaeNitrogenFraction;
			// Algae clarity 80%: 100 exp(-A / scale) = 80.
			CoatedTank->Water.SuspendedAlgaeMg = -FMath::Loge(0.8) * Tuning.ClarityAlgaeScaleMgPerL * CoatedTank->Water.VolumeL;
			CoatedTank->Water.SuspendedAlgaeNMgN = CoatedTank->Water.SuspendedAlgaeMg * Tuning.AlgaeNitrogenFraction;
			// Tint (M11): 70% of the light passes, exp(-C / scale) = 0.7.
			CoatedTank->Water.DissolvedOrganicsMg = -FMath::Loge(0.7) * Tuning.TintScaleMgPerL * CoatedTank->Water.VolumeL;
			FAquariaLoadReport CoatedReport;
			TestTrue(TEXT("A tank with algae loads"), Simulation->ApplySaveData(Coated, CoatedReport));
		}
		TestEqual(TEXT("...its glass drawn 60% coated"), Tank->GetDrawnGlassAlgae(), 0.6, 1e-9);
		TestEqual(TEXT("...and its water drawn with a fifth of the green"), Tank->GetDrawnGreenWater(), 0.2, 1e-9);
		TestEqual(TEXT("...and with 30% of the tannin tint"), Tank->GetDrawnTint(), 0.3, 1e-9);
		Hud->OpenPanel(EAquariaHudPanel::Algae);
		const FAquariaAlgaeView& AlgaeView = Hud->GetHudState().Algae;
		TestTrue(TEXT("The algae panel shows the coated glass"), AlgaeView.bHasTank && AlgaeView.Glass.Value.ToString() == TEXT("60% coated") && AlgaeView.bCanScrub);
		TestTrue(TEXT("...and the green water"), AlgaeView.Water.Value.ToString().StartsWith(TEXT("Green water")));

		const double FilmBefore = State() ? State()->AlgaeFilmMg : 0.0;
		const double DebrisBefore = State() ? State()->Water.SuspendedDegradableMg : 0.0;
		const double SystemNBefore = State() ? State()->GetSystemNitrogenMgN() : 0.0;
		TestTrue(TEXT("Scrubbing the glass through the HUD"), Hud->ScrubGlass());
		TestEqual(TEXT("...knocks most of the film off"), State() ? State()->AlgaeFilmMg : -1.0, FilmBefore * (1.0 - Tuning.AlgaeScrubRemovedFraction), 1e-9);
		TestEqual(TEXT("...into the water as loose debris"), State() ? State()->Water.SuspendedDegradableMg - DebrisBefore : 0.0, FilmBefore * Tuning.AlgaeScrubRemovedFraction, 1e-9);
		TestEqual(TEXT("...keeping its nitrogen in the tank"), State() ? State()->GetSystemNitrogenMgN() : 0.0, SystemNBefore, 1e-9);
		const FString ScrubFeedback = Hud->GetHudState().Feedback.ToString();
		AddInfo(ScrubFeedback);
		TestTrue(TEXT("...said in the feedback, with what becomes of the loose algae"), ScrubFeedback.StartsWith(TEXT("Scrubbed the glass:")) && ScrubFeedback.Contains(TEXT("rots into ammonia")));
		TestEqual(TEXT("...and the glass is drawn nearly clean at once"), Tank->GetDrawnGlassAlgae(), 0.06, 1e-9);
		TestTrue(TEXT("...the panel no longer flags the glass"), Hud->GetHudState().Algae.Glass.Band == EAquariaWaterBand::Safe);
	}

	// A save from before plants grew (version 2): the tank plants its plant items again on load.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (TestTrue(TEXT("The save reads back"), FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
		{
			Root->SetNumberField(TEXT("schema_version"), 2);
			for (const TSharedPtr<FJsonValue>& TankValue : Root->GetArrayField(TEXT("tanks")))
			{
				TankValue->AsObject()->RemoveField(TEXT("plants"));
				TankValue->AsObject()->RemoveField(TEXT("plant_litter_mg"));
				TankValue->AsObject()->RemoveField(TEXT("plant_litter_n_mg_n"));
				for (const TCHAR* Field : { TEXT("added_with_plants_mg_n"), TEXT("removed_with_plants_mg_n"), TEXT("removed_by_trimming_mg_n") })
				{
					TankValue->AsObject()->GetObjectField(TEXT("ledger"))->RemoveField(Field);
				}
			}
			FString Out;
			FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
			FFileHelper::SaveStringToFile(Out, *Path);
		}
	}
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 2 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("from version 2 to 3")));
	TestEqual(TEXT("...and every plant item is planted again"), State() ? State()->Plants.Num() : 0, 3);
	TestEqual(TEXT("...at the setup's starting fullness"), Fullness(Carpet.ItemId), 1.5, 1e-9);
	TestEqual(TEXT("...the ledger recording the nitrogen planted"), State() ? State()->Ledger.AddedWithPlantsMgN : 0.0,
		State() ? State()->Plants[0].NitrogenMgN + State()->Plants[1].NitrogenMgN + State()->Plants[2].NitrogenMgN : -1.0, 1e-9);
	TestEqual(TEXT("...and drawn at that size"), Tank->GetDrawnHeightFactor(Fern.ItemId), OvergrownHeight);

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaConstructionModeWorldTest, "Aquaria.World.ConstructionMode", AquariaTest::Flags)

bool FAquariaConstructionModeWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Simulation || !Tank || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	UAquariaConstructionComponent* Build = Controller->GetConstruction();
	if (!TestNotNull(TEXT("The controller has construction mode"), Build) || !TestTrue(TEXT("The controller sees the tank"), Controller->GetFocusedTank() == Tank))
	{
		World.End(*this);
		return false;
	}
	// The HUD shows construction mode, and what it says.
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Hud->OpenPanel(EAquariaHudPanel::Water);

	const FGuid TankId = Tank->GetActiveTankId();
	auto Items = [&]()
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		return State ? State->ScapeItems : TArray<FAquariaScapeItemState>();
	};
	auto Find = [&](const FGuid& ItemId)
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		const FAquariaScapeItemState* Found = State ? State->FindScapeItem(ItemId) : nullptr;
		return Found ? *Found : FAquariaScapeItemState();
	};
	auto Shown = [&]()
	{
		int32 Instances = 0;
		for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Tank->GetScapeItemMeshes())
		{
			Instances += Pair.Value ? Pair.Value->GetInstanceCount() : 0;
		}
		return Instances;
	};
	auto Visible = [](const UStaticMeshComponent* Mesh) { return Mesh && Mesh->IsVisible(); };
	const FTransform ToWorld = Tank->GetTankLocalToWorld();
	const double Floor = Tank->Setup.Geometry.SubstrateDepthCm;
	// The cursor's ray at a point of the floor: from the front and above, in world space.
	auto AimAt = [&](double X, double Y)
	{
		const FVector Point(X, Y, Floor);
		const FVector Origin = Point + FVector(-100.0, 0.0, 60.0);
		return Build->AimAlongRay(ToWorld.TransformPosition(Origin), ToWorld.TransformVector(Point - Origin));
	};
	auto ClickAt = [&](double X, double Y)
	{
		const FVector Point(X, Y, Floor);
		const FVector Origin = Point + FVector(-100.0, 0.0, 60.0);
		return Build->ClickAlongRay(ToWorld.TransformPosition(Origin), ToWorld.TransformVector(Point - Origin));
	};
	// A level click from the front at a height: picks what stands in its way.
	auto ClickLevel = [&](double Y, double Z)
	{
		return Build->ClickAlongRay(ToWorld.TransformPosition(FVector(-100.0, Y, Z)), ToWorld.TransformVector(FVector(1.0, 0.0, 0.0)));
	};

	TestFalse(TEXT("Construction mode needs a running tank"), Build->Begin(nullptr));
	TestTrue(TEXT("...and says so"), Build->GetLastMessage().ToString().Contains(TEXT("no running aquarium")));

	// B starts construction mode in the tank in view.
	TestFalse(TEXT("Construction mode is off at first"), Build->IsActive());
	TestTrue(TEXT("Construction mode starts in the tank in view"), Controller->ToggleConstruction() && Build->IsActive() && Build->GetTank() == Tank);
	TestTrue(TEXT("...with nothing in hand or selected"), Build->GetTool() == EAquariaBuildTool::Select && !Build->GetSelectedItem().IsValid());
	TestTrue(TEXT("...closing the open detail panel, so the construction panel shows"), Hud->GetPanel() == EAquariaHudPanel::None);
	Hud->RefreshNow();
	TestTrue(TEXT("The HUD shows construction mode's items"), Hud->GetHudState().Construction.bActive && Hud->GetHudState().Construction.Categories.Num() == 3);
	TestEqual(TEXT("...counting the setup's stone"), Hud->GetHudState().Construction.ItemCount.ToString(), FString(TEXT("1 of 48 items")));
	TestTrue(TEXT("...and what construction mode said"), Hud->GetHudState().Feedback.ToString().StartsWith(TEXT("Construction mode")));
	const TSharedPtr<SAquariaHud> Widget = Hud->GetHudWidget();
	if (TestTrue(TEXT("The HUD's widget exists"), Widget.IsValid()))
	{
		Widget->HandleAction(FAquariaHudAction::MakePlaceItem(Scape.Fern->ItemId));
		TestTrue(TEXT("An item card takes the item in hand"), Build->GetTool() == EAquariaBuildTool::Place && Build->GetGhost().DefinitionId == Scape.Fern->ItemId);
		TestTrue(TEXT("...and the HUD shows it at once"), Hud->GetHudState().Construction.Tool == EAquariaBuildTool::Place && Widget->GetState().Construction.bHasSubject);
		Widget->HandleAction(FAquariaHudAction::MakeBuildCommand(EAquariaBuildCommand::Cancel));
		TestTrue(TEXT("The construction toolbar's commands reach construction mode"), Build->GetTool() == EAquariaBuildTool::Select && !Widget->GetState().Construction.bHasSubject);
	}

	// Ferns: the ghost follows the floor point the cursor points at; a click places it.
	TestFalse(TEXT("An item the tank doesn't offer can't be taken"), Build->BeginPlacing(TEXT("scape.unknown")));
	TestTrue(TEXT("A fern is taken in hand"), Build->BeginPlacing(Scape.Fern->ItemId) && Build->GetTool() == EAquariaBuildTool::Place);
	TestFalse(TEXT("...shown only once the cursor points at the floor"), Build->IsGhostShown());
	TestTrue(TEXT("The cursor points at the floor"), AimAt(-8.0, 30.0));
	TestTrue(TEXT("...and the fern's ghost is there, where it may stand"), Build->IsGhostShown() && Build->GetGhost().PositionCm.X == -8.0 && Build->GetGhost().PositionCm.Y == 30.0
		&& Build->GetGhostCheck().IsValid() && Visible(Tank->GetScapeGhostMesh()));
	TestEqual(TEXT("...resting on the substrate"), Build->GetGhost().PositionCm.Z, Floor, 1e-9);
	const int32 Before = Items().Num();
	TestTrue(TEXT("A click places it"), ClickAt(-8.0, 30.0) && Items().Num() == Before + 1);
	const FAquariaScapeItemState FirstFern = Items().Last();
	TestTrue(TEXT("...where the ghost was"), FirstFern.DefinitionId == Scape.Fern->ItemId && FirstFern.PositionCm.X == -8.0 && FirstFern.PositionCm.Y == 30.0 && Shown() == Before + 1);
	TestTrue(TEXT("...and the next fern is in hand at once, with a new id"), Build->GetTool() == EAquariaBuildTool::Place && Build->GetGhost().ItemId != FirstFern.ItemId);
	TestTrue(TEXT("Plants may grow among plants"), Build->GetGhostCheck().IsValid());
	TestTrue(TEXT("The item in hand turns"), Build->Execute(EAquariaBuildCommand::TurnRight) && Build->GetGhost().YawDeg == 15.0);

	// A stone: refused on the setup's stone, with the reason; placed beside it, larger, turned like the fern.
	TestTrue(TEXT("A stone is taken in hand"), Build->BeginPlacing(Scape.Stone->ItemId));
	TestEqual(TEXT("...turned like the last item"), Build->GetGhost().YawDeg, 15.0);
	AimAt(5.0, -30.0);
	TestTrue(TEXT("On the setup's stone its ghost says it can't stand"), Build->IsGhostShown() && Build->GetGhostCheck().Has(EAquariaScapeProblem::OverlapsHardscape));
	TestFalse(TEXT("...and a click doesn't place it"), ClickAt(5.0, -30.0));
	TestTrue(TEXT("...saying why"), Build->GetLastMessage().ToString().Contains(TEXT("would overlap")) && Items().Num() == Before + 1);
	Hud->RefreshNow();
	TestTrue(TEXT("...which the HUD shows, and lists in the construction panel"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("would overlap"))
		&& Hud->GetHudState().Construction.Problems.ContainsByPredicate([](const FText& Reason) { return Reason.ToString().Contains(TEXT("would overlap")); }));
	TestTrue(TEXT("The item in hand grows a step"), Build->Execute(EAquariaBuildCommand::Larger) && FMath::IsNearlyEqual(Build->GetGhost().Scale, 1.1, 1e-9));
	TestTrue(TEXT("A stone beside it is placed"), ClickAt(-10.0, 0.0) && Items().Num() == Before + 2);
	const FAquariaScapeItemState Stone = Items().Last();
	TestTrue(TEXT("...as large and turned as its ghost"), FMath::IsNearlyEqual(Stone.Scale, 1.1, 1e-9) && Stone.YawDeg == 15.0);
	TestTrue(TEXT("Esc puts the next one away"), Build->Execute(EAquariaBuildCommand::Cancel) && Build->GetTool() == EAquariaBuildTool::Select && !Visible(Tank->GetScapeGhostMesh()));

	// Selecting with a click, then turning, nudging and sizing the selected stone: each an edit.
	const double StoneMiddle = Stone.PositionCm.Z + 0.5 * AquariaScapePlacement::GetSizeCm(*Scape.Stone, Stone.Scale).Z;
	TestTrue(TEXT("A click on the stone selects it"), ClickLevel(0.0, StoneMiddle) && Build->GetSelectedItem() == Stone.ItemId);
	TestTrue(TEXT("...and marks it"), Tank->GetSelectedScapeItem() == Stone.ItemId && Visible(Tank->GetScapeSelectionMesh()));
	TestTrue(TEXT("The selected stone turns"), Build->Execute(EAquariaBuildCommand::TurnLeft) && Find(Stone.ItemId).YawDeg == 0.0 && Tank->CanUndoScape());
	TestTrue(TEXT("...moves a step back"), Build->Execute(EAquariaBuildCommand::NudgeBack) && Find(Stone.ItemId).PositionCm.X == -9.0);
	TestTrue(TEXT("...and shrinks a step"), Build->Execute(EAquariaBuildCommand::Smaller) && FMath::IsNearlyEqual(Find(Stone.ItemId).Scale, 1.0, 1e-9));
	TestFalse(TEXT("A click on open water clears the selection"), ClickLevel(0.0, 40.0));
	TestFalse(TEXT("...so nothing is selected"), Build->GetSelectedItem().IsValid() || Visible(Tank->GetScapeSelectionMesh()));
	Build->SelectItem(Stone.ItemId);

	// Moving: the stone follows the cursor as a ghost, hidden where it stood, and a click puts it down.
	TestTrue(TEXT("M takes the selected stone in hand"), Build->Execute(EAquariaBuildCommand::Move) && Build->GetTool() == EAquariaBuildTool::Move && Tank->GetHiddenScapeItem() == Stone.ItemId);
	TestTrue(TEXT("...hiding it where it stands"), Shown() == Items().Num() - 1 && !Visible(Tank->GetScapeSelectionMesh()));
	TestTrue(TEXT("A click puts it down elsewhere"), ClickAt(-10.0, 12.0) && Find(Stone.ItemId).PositionCm.X == -10.0 && Find(Stone.ItemId).PositionCm.Y == 12.0);
	TestTrue(TEXT("...shown again and still selected"), Build->GetTool() == EAquariaBuildTool::Select && !Tank->GetHiddenScapeItem().IsValid() && Shown() == Items().Num() && Build->GetSelectedItem() == Stone.ItemId);

	// Undo and redo (Ctrl+Z and Ctrl+Y).
	TestTrue(TEXT("Undo puts the stone back"), Build->Execute(EAquariaBuildCommand::Undo) && Find(Stone.ItemId).PositionCm.Y == 0.0);
	TestTrue(TEXT("Redo moves it again"), Build->Execute(EAquariaBuildCommand::Redo) && Find(Stone.ItemId).PositionCm.Y == 12.0);
	TestFalse(TEXT("Nothing more to redo"), Build->Execute(EAquariaBuildCommand::Redo));
	TestTrue(TEXT("...it says"), Build->GetLastMessage().ToString().Contains(TEXT("Nothing to redo")));

	// A load while the stone is being moved puts it back as it was saved (its ghost held the state before the load).
	const FAquariaSaveData SavedState = Simulation->CaptureSaveData();
	TestTrue(TEXT("The stone is taken in hand again, and grows"), Build->Execute(EAquariaBuildCommand::Move) && Build->Execute(EAquariaBuildCommand::Larger));
	FAquariaLoadReport LoadReport;
	TestTrue(TEXT("A load replaces the tank's state"), Simulation->ApplySaveData(SavedState, LoadReport));
	TestTrue(TEXT("...putting back the stone being moved, and saying so"), Build->GetTool() == EAquariaBuildTool::Select && !Tank->GetHiddenScapeItem().IsValid()
		&& Build->GetLastMessage().ToString().Contains(TEXT("was loaded")));
	TestTrue(TEXT("...as it was saved, still selected"), FMath::IsNearlyEqual(Find(Stone.ItemId).Scale, 1.0, 1e-9) && Find(Stone.ItemId).PositionCm.Y == 12.0 && Build->GetSelectedItem() == Stone.ItemId);
	TestFalse(TEXT("The load cleared the undo history"), Tank->CanUndoScape());
	TestTrue(TEXT("The stone is taken in hand once more"), Build->Execute(EAquariaBuildCommand::Move));
	TestFalse(TEXT("Undo with nothing to undo does nothing"), Build->Execute(EAquariaBuildCommand::Undo));
	TestTrue(TEXT("...and leaves the stone in hand"), Build->GetTool() == EAquariaBuildTool::Move && Tank->GetHiddenScapeItem() == Stone.ItemId);
	TestTrue(TEXT("Esc puts it back"), Build->Execute(EAquariaBuildCommand::Cancel) && Build->GetTool() == EAquariaBuildTool::Select && Build->GetSelectedItem() == Stone.ItemId);

	// Removing, and undoing it.
	TestTrue(TEXT("Delete removes the selected stone"), Build->Execute(EAquariaBuildCommand::Delete) && !Find(Stone.ItemId).ItemId.IsValid() && !Build->GetSelectedItem().IsValid());
	TestTrue(TEXT("...saying how to get it back"), Build->GetLastMessage().ToString().Contains(TEXT("Ctrl+Z")));
	TestTrue(TEXT("Undo brings it back"), Build->Execute(EAquariaBuildCommand::Undo) && Find(Stone.ItemId).ItemId == Stone.ItemId);
	TestFalse(TEXT("Delete with nothing selected does nothing"), Build->Execute(EAquariaBuildCommand::Delete));

	// An item removed by other means stops being selected.
	TestTrue(TEXT("The stone is selected again"), Build->SelectItem(Stone.ItemId));
	TestTrue(TEXT("Removed through the tank, it is no longer selected"), Tank->RemoveScapeItem(Stone.ItemId) && !Build->GetSelectedItem().IsValid() && !Visible(Tank->GetScapeSelectionMesh()));

	// Snapping: on by default; off for fine placement.
	TestTrue(TEXT("Snapping is on by default"), Build->IsSnapping());
	TestTrue(TEXT("A fern is taken in hand again"), Build->BeginPlacing(Scape.Fern->ItemId));
	AimAt(-3.37, 10.41);
	TestTrue(TEXT("...and snaps to the 1 cm grid"), Build->GetGhost().PositionCm.X == -3.0 && Build->GetGhost().PositionCm.Y == 10.0);
	TestTrue(TEXT("G turns snapping off"), Build->Execute(EAquariaBuildCommand::ToggleSnap) && !Build->IsSnapping());
	AimAt(-3.37, 10.41);
	TestTrue(TEXT("...and the fern follows the cursor exactly"), FMath::IsNearlyEqual(Build->GetGhost().PositionCm.X, -3.37, 1e-6) && FMath::IsNearlyEqual(Build->GetGhost().PositionCm.Y, 10.41, 1e-6));
	TestTrue(TEXT("...and turns in fine steps"), Build->Execute(EAquariaBuildCommand::TurnRight) && FMath::IsNearlyEqual(Build->GetGhost().YawDeg, 16.0, 1e-9));
	Build->Execute(EAquariaBuildCommand::ToggleSnap);
	for (int32 Step = 0; Step < 40 && Build->Execute(EAquariaBuildCommand::Larger); ++Step)
	{
	}
	TestEqual(TEXT("Sizes stop at the item's largest"), Build->GetGhost().Scale, Scape.Fern->MaxScale);
	TestTrue(TEXT("...saying so"), Build->GetLastMessage().ToString().Contains(TEXT("largest size")));

	// Pointing at the back glass stands the item in front of it; a nudge with the cursor still is kept by the click.
	const FVector BackOrigin = ToWorld.TransformPosition(FVector(-100.0, 0.0, 30.0));
	const FVector BackDirection = ToWorld.TransformVector(FVector(1.0, 0.0, 0.0));
	const double FernRadius = 0.5 * AquariaScapePlacement::GetSizeCm(*Scape.Fern, Build->GetGhost().Scale).X;
	TestTrue(TEXT("A level ray at the back glass points at its foot"), Build->AimAlongRay(BackOrigin, BackDirection));
	TestTrue(TEXT("...and the fern stands in front of the glass, where it may"), FMath::IsNearlyEqual(Build->GetGhost().PositionCm.X, 22.0 - FernRadius, 1e-9)
		&& Build->GetGhost().PositionCm.Y == 0.0 && Build->GetGhostCheck().IsValid());
	TestTrue(TEXT("The arrow keys nudge the fern in hand"), Build->Execute(EAquariaBuildCommand::NudgeRight) && Build->GetGhost().PositionCm.Y == 1.0);
	const int32 BeforeNudged = Items().Num();
	TestTrue(TEXT("...and a click with the cursor unmoved places it there"), Build->ClickAlongRay(BackOrigin, BackDirection) && Items().Num() == BeforeNudged + 1 && Items().Last().PositionCm.Y == 1.0);
	TestTrue(TEXT("Undo takes it out again"), Build->Execute(EAquariaBuildCommand::Undo) && Items().Num() == BeforeNudged);

	// Pointing over the tank hides the ghost; a click there places nothing.
	const FVector OverOrigin = ToWorld.TransformPosition(FVector(-100.0, 0.0, 30.0));
	const FVector OverDirection = ToWorld.TransformVector(FVector(1.0, 0.0, 0.5));
	TestFalse(TEXT("A ray over the tank points at no floor"), Build->AimAlongRay(OverOrigin, OverDirection));
	TestFalse(TEXT("...and hides the ghost"), Build->IsGhostShown() || Visible(Tank->GetScapeGhostMesh()));
	const int32 BeforeMiss = Items().Num();
	TestFalse(TEXT("A click there places nothing"), Build->ClickAlongRay(OverOrigin, OverDirection) || Items().Num() != BeforeMiss);
	TestTrue(TEXT("...and says where to point"), Build->GetLastMessage().ToString().Contains(TEXT("Point at the tank's floor")));

	// Esc steps back: puts the item away, then clears the selection, then leaves.
	TestTrue(TEXT("Esc puts the fern away"), Build->Execute(EAquariaBuildCommand::Cancel) && Build->GetTool() == EAquariaBuildTool::Select);
	Build->SelectItem(FirstFern.ItemId);
	TestTrue(TEXT("Esc then clears the selection"), Build->Execute(EAquariaBuildCommand::Cancel) && !Build->GetSelectedItem().IsValid() && Build->IsActive());
	TestTrue(TEXT("...and then leaves construction mode"), Build->Execute(EAquariaBuildCommand::Cancel) && !Build->IsActive());
	TestTrue(TEXT("...hiding its markers"), !Visible(Tank->GetScapeGhostMesh()) && !Visible(Tank->GetScapeSelectionMesh()) && !Tank->GetHiddenScapeItem().IsValid());
	Hud->RefreshNow();
	TestFalse(TEXT("...and the HUD's construction panels"), Hud->GetHudState().Construction.bActive);

	// The keys: B toggles construction mode; its commands act only while it is on.
	Controller->InitInputSystem();
	const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Controller->InputComponent);
	const FAquariaInputSet& Keys = Controller->GetInputSet();
	if (TestNotNull(TEXT("The controller binds its actions"), Input) && TestTrue(TEXT("...all of them"), Keys.IsComplete()))
	{
		struct FTriggeredInstance : FInputActionInstance
		{
			FTriggeredInstance(const UInputAction* InAction)
				: FInputActionInstance(InAction)
			{
				Value = FInputActionValue(InAction->ValueType, FVector::ZeroVector);
				TriggerEvent = ETriggerEvent::Triggered;
			}
		};
		auto Fire = [Input](const UInputAction* Action)
		{
			int32 Fired = 0;
			if (Action)
			{
				const FTriggeredInstance Instance(Action);
				for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
				{
					if (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Triggered)
					{
						Binding->Execute(Instance);
						++Fired;
					}
				}
			}
			return Fired;
		};
		const bool bSnapBefore = Build->IsSnapping();
		TestTrue(TEXT("Outside construction mode its keys do nothing"), Fire(Keys.GetBuildCommand(EAquariaBuildCommand::ToggleSnap)) == 1 && Build->IsSnapping() == bSnapBefore);
		TestTrue(TEXT("B enters construction mode"), Fire(Keys.ToggleBuild) == 1 && Build->IsActive());
		TestTrue(TEXT("G toggles snapping"), Fire(Keys.GetBuildCommand(EAquariaBuildCommand::ToggleSnap)) == 1 && Build->IsSnapping() != bSnapBefore);
		TestTrue(TEXT("The Undo action (Ctrl+Z) undoes"), Fire(Keys.GetBuildCommand(EAquariaBuildCommand::Undo)) == 1 && Find(Stone.ItemId).ItemId == Stone.ItemId);
		TestTrue(TEXT("The stone is taken in hand"), Build->SelectItem(Stone.ItemId) && Build->Execute(EAquariaBuildCommand::Move) && Tank->GetHiddenScapeItem() == Stone.ItemId);
		TestTrue(TEXT("B leaves construction mode"), Fire(Keys.ToggleBuild) == 1 && !Build->IsActive());
		TestTrue(TEXT("...putting the stone back where it stands, and saying so"), !Tank->GetHiddenScapeItem().IsValid() && Shown() == Items().Num()
			&& Build->GetLastMessage().ToString() == TEXT("Left construction mode."));
	}

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishDeathWorldTest, "Aquaria.World.FishDeathAndRemoval", AquariaTest::Flags)

bool FAquariaFishDeathWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	const FGuid TankId = Tank->GetActiveTankId();
	const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	const FAquariaTankState* State = Simulation->FindTank(TankId);
	if (!TestNotNull(TEXT("The tank runs"), State) || !TestNotNull(TEXT("The tank has a fish school"), School) || !TestTrue(TEXT("The tank has fish"), State->Fish.Num() >= 2))
	{
		World.End(*this);
		return false;
	}

	// The tank's species table comes from the stocked species' definitions.
	TestEqual(TEXT("The species table lists both stocked species"), State->Species.Num(), 2);
	for (const UAquariaSpeciesDefinition* Definition : { Content.Small.Get(), Content.Large.Get() })
	{
		const FAquariaTankSpecies* Entry = State->FindSpecies(Definition->SpeciesId);
		const FAquariaTankSpecies Expected = Definition->MakeTankSpecies();
		TestTrue(FString::Printf(TEXT("%s is listed with its definition's needs"), *Definition->SpeciesId.ToString()), Entry
			&& Entry->Sim.TemperatureC.Min == Expected.Sim.TemperatureC.Min && Entry->Sim.TemperatureC.Max == Expected.Sim.TemperatureC.Max
			&& Entry->Sim.Ph.Min == Expected.Sim.Ph.Min && Entry->Sim.Ph.Max == Expected.Sim.Ph.Max
			&& Entry->SocialGroupMinimum == Expected.SocialGroupMinimum && Entry->AdultLengthCm == Expected.AdultLengthCm && Entry->Aggression == Expected.Aggression);
	}
	Hud->RefreshNow();
	TestEqual(TEXT("No fish is dead at first"), Hud->GetHudState().FishSummary.Dead, 0);
	TestFalse(TEXT("...so none can be taken out"), Hud->GetHudState().FishSummary.bCanRemoveDead);
	TestEqual(TEXT("Taking out dead fish with none does nothing"), Hud->RemoveDeadFish(), 0);
	TestTrue(TEXT("...and says so"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("no dead fish")));

	// One fish at the brink: badly stressed and with almost no health left. It dies at the next step.
	FAquariaSaveData Brink = Simulation->CaptureSaveData();
	if (!TestTrue(TEXT("The save data holds the tank"), Brink.Tanks.Num() == 1 && Brink.Tanks[0].Fish.Num() >= 2))
	{
		World.End(*this);
		return false;
	}
	const FGuid Victim = Brink.Tanks[0].Fish[0].FishId;
	Brink.Tanks[0].Fish[0].Health = 1e-4;
	Brink.Tanks[0].Fish[0].Stress = 1.0;
	FAquariaLoadReport BrinkReport;
	TestTrue(TEXT("The tank takes the fish at the brink"), Simulation->ApplySaveData(Brink, BrinkReport));
	Hud->SelectFish(Victim);
	const int32 FishBefore = Brink.Tanks[0].Fish.Num();
	Simulation->SetTimeScale(600.0);
	World.Tick(1.0);

	State = Simulation->FindTank(TankId);
	if (!TestNotNull(TEXT("The tank still runs"), State))
	{
		World.End(*this);
		return false;
	}
	const FAquariaDeadFish* Dead = State->FindDeadFish(Victim);
	TestTrue(TEXT("The fish died: it is no longer among the living..."), !State->FindFish(Victim) && State->Fish.Num() == FishBefore - 1);
	TestTrue(TEXT("...but its body is in the tank"), Dead != nullptr);
	TestTrue(TEXT("...and its nitrogen is in the ledger"), Dead && Dead->NitrogenMgN > 0.0 && State->Ledger.AddedByDeadFishMgN > 0.0);
	const int32 VictimIndex = School->GetSchool().FindFishIndex(Victim);
	if (TestTrue(TEXT("The school still holds the fish"), VictimIndex != INDEX_NONE))
	{
		const FAquariaFishSchoolSim::FFish& Shown = School->GetSchool().GetFish()[VictimIndex];
		TestTrue(TEXT("...shown dead, not swimming"), Shown.bDead && !Shown.bHidden);
		TestTrue(TEXT("...rolling onto its side"), Shown.RollDeg > 0.0);
	}
	TestEqual(TEXT("The others still swim"), School->GetSchool().GetSwimmingCount(), FishBefore - 1);
	Hud->RefreshNow();
	const FAquariaHudState& HudState = Hud->GetHudState();
	TestTrue(TEXT("The player is told a fish died, and of what"), HudState.Feedback.ToString().Contains(TEXT("A fish died")));
	TestEqual(TEXT("The fish chip counts the dead fish"), HudState.FishSummary.Dead, 1);
	TestTrue(TEXT("...which can be taken out"), HudState.FishSummary.bCanRemoveDead);
	TestTrue(TEXT("The dead fish stays selected, shown dead"), Hud->GetSelectedFish() == Victim && HudState.FishDetail.bFound && HudState.FishDetail.bDead);

	// Saved with its dead fish.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The aquarium saves with a dead fish in it"), Saves->SaveGame(TEXT("death"), Saved));
	const double RemovedBefore = State->Ledger.RemovedWithDeadFishMgN;

	// Taking it out.
	TestEqual(TEXT("One dead fish is taken out"), Hud->RemoveDeadFish(), 1);
	State = Simulation->FindTank(TankId);
	TestTrue(TEXT("Its body is gone from the tank"), State && !State->FindDeadFish(Victim));
	TestTrue(TEXT("...and its nitrogen left the tank with it"), State && State->Ledger.RemovedWithDeadFishMgN > RemovedBefore);
	TestTrue(TEXT("The player is told"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("Took out 1 dead fish")));
	TestEqual(TEXT("The chip counts no dead fish"), Hud->GetHudState().FishSummary.Dead, 0);
	TestFalse(TEXT("The taken-out fish is no longer selected"), Hud->GetSelectedFish().IsValid());
	if (VictimIndex != INDEX_NONE && School->GetSchool().GetFish().IsValidIndex(VictimIndex))
	{
		TestTrue(TEXT("The school hides it"), School->GetSchool().GetFish()[VictimIndex].bHidden);
	}
	TestEqual(TEXT("The others still swim"), School->GetSchool().GetSwimmingCount(), FishBefore - 1);

	// Loading the save brings the dead fish back, lying at rest.
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save with the dead fish loads"), Saves->LoadGame(TEXT("death"), Loaded));
	State = Simulation->FindTank(TankId);
	TestTrue(TEXT("The dead fish is back in the tank"), State && State->FindDeadFish(Victim) && !State->FindFish(Victim));
	const int32 LoadedIndex = School->GetSchool().FindFishIndex(Victim);
	if (TestTrue(TEXT("The restarted school holds it"), LoadedIndex != INDEX_NONE))
	{
		const FAquariaFishSchoolSim::FFish& Shown = School->GetSchool().GetFish()[LoadedIndex];
		const FVector2D Band = School->GetSchool().GetDeadBand(Shown.ProfileIndex);
		TestTrue(TEXT("...shown dead"), Shown.bDead && !Shown.bHidden);
		TestEqual(TEXT("...lying on its side at once"), Shown.RollDeg, School->GetSchool().GetSettings().DeadRollDeg, 1e-9);
		TestTrue(TEXT("...low in the tank"), Shown.Position.Z >= Band.X - 1e-6 && Shown.Position.Z <= Band.Y + 1e-6);
	}
	TestEqual(TEXT("The living fish swim"), School->GetSchool().GetSwimmingCount(), FishBefore - 1);
	Hud->RefreshNow();
	TestEqual(TEXT("The chip counts the dead fish again"), Hud->GetHudState().FishSummary.Dead, 1);

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeaterWorldTest, "Aquaria.World.Heater", AquariaTest::Flags)

bool FAquariaHeaterWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// The installed heater (the setup's, "heater.test_200w") is made thin (1 cm across), so a plant
	// can stand where every other heater of the catalog would go. The catalog also offers one too
	// long for the 42 cm of water.
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	const AquariaTest::FTestEquipment& Equipment = Scape.Equipment;
	Equipment.Large->DiameterCm = 1.0;
	const TStrongObjectPtr<UAquariaHeaterDefinition> TooLong = AquariaTest::MakeHeater(TEXT("heater.test_too_long"), 300.0, 45.0, 2.5, 200.0, 500.0);
	Equipment.Catalog->Equipment.Add(TooLong.Get());
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto State = [&]() { return Simulation->FindTank(TankId); };
	auto HeaterOf = [&]() { const FAquariaTankState* S = State(); return S && S->Heaters.Num() == 1 ? S->Heaters[0] : FAquariaHeaterState(); };
	auto SchoolObstacles = [&]() { return Tank->GetFishSchool()->GetSchool().GetObstacles(); };
	auto HeaterTopZ = [&]()
	{
		// The heater's body is the first obstacle after the aquascape's and the filter's.
		const TArray<FAquariaSwimObstacle> Obstacles = SchoolObstacles();
		const FVector Top = AquariaHeaterLayout::Compute(Tank->Setup.Geometry, Tank->GetInstalledHeaterModel()).Top;
		return Obstacles.ContainsByPredicate([&Top](const FAquariaSwimObstacle& O) { return O.PointB.Equals(Top, 1e-9); }) ? Top.Z : -1.0;
	};

	// The tank's heat comes from its setup: room, heat loss from its size, and the heater.
	const FAquariaTankState* Start = State();
	if (!TestNotNull(TEXT("The tank is registered"), Start))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("The room is the setup's"), Start->Room == Tank->Setup.Room);
	TestEqual(TEXT("The heat loss comes from the tank's size"), Start->HeatLossWPerK, AquariaTankSetup::GetHeatLossWPerK(Tank->Setup.Geometry, Simulation->GetTuning()), 1e-12);
	FAquariaHeaterState Heater = HeaterOf();
	const FGuid HeaterId = AquariaTankSetup::MakeHeaterId(TankId);
	TestTrue(TEXT("The setup's heater is installed, at its setpoint"), Heater.HeaterId == HeaterId && Heater.ModelId == FName(TEXT("heater.test_200w")) && Heater.SetpointC == 25.0 && Heater.bPowered);
	TestTrue(TEXT("The heater is drawn: tube, head and three cable runs"), Tank->CountDrawnParts(EAquariaEquipmentDrawing::Heater) == 5);
	TestTrue(TEXT("Fish swim around it"), FMath::IsNearlyEqual(HeaterTopZ(), 38.0, 1e-9));
	TestTrue(TEXT("It is the model drawn"), Tank->GetInstalledHeaterModel() == Equipment.Large.Get());

	// A plant beside the thin heater: 4.4 cm from its axis, 1.8 cm clear. Every 2.5 cm heater
	// would stand 3.5 cm from it, touching.
	FAquariaScapeCheck Check;
	const FAquariaScapeItemState Grass = Scape.MakeItem(*Scape.Grass, 10.5, -54.0);
	const bool bGrassPlaced = Tank->PlaceScapeItem(Grass, Check);
	TestTrue(FString::Printf(TEXT("A plant can stand beside the thin heater (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bGrassPlaced);
	FText Reason;
	TestFalse(TEXT("A wider heater would stand in the plant"), Tank->CanFitHeater(*Equipment.Medium, Reason));
	TestEqual(TEXT("...and the reason names both"), Reason.ToString(), FString(TEXT("test grass stands where Test heater 100 W would go (left side glass, near the back). Move it first.")));
	TestFalse(TEXT("So it is not swapped in"), Tank->ReplaceHeater(TEXT("heater.test_100w"), Reason));
	TestTrue(TEXT("...and nothing changed"), HeaterOf().ModelId == FName(TEXT("heater.test_200w")));
	TestFalse(TEXT("A heater too long for the water is refused"), Tank->ReplaceHeater(TEXT("heater.test_too_long"), Reason));
	TestEqual(TEXT("...saying how deep the water must be"), Reason.ToString(), FString(TEXT("Test heater 300 W is too long for this tank: it needs 50 cm of water above the substrate; the tank has 42 cm.")));
	TestFalse(TEXT("A heater the catalog does not offer is refused"), Tank->ReplaceHeater(TEXT("heater.nowhere"), Reason));
	TestEqual(TEXT("...saying so"), Reason.ToString(), FString(TEXT("That heater is not offered for this tank.")));

	// With the plant gone, the 300 W heater (35 cm long) fits and takes the heater's place.
	TestTrue(TEXT("The plant is removed"), Tank->RemoveScapeItem(Grass.ItemId));
	TestTrue(TEXT("The 300 W heater fits now"), Tank->CanFitHeater(*Equipment.Long, Reason));
	Simulation->SetHeaterSetpoint(TankId, HeaterId, 26.0);
	TestTrue(TEXT("It is swapped in"), Tank->ReplaceHeater(TEXT("heater.test_300w"), Reason));
	Heater = HeaterOf();
	TestTrue(TEXT("...keeping the heater's id, its switch and its setting"), Heater.HeaterId == HeaterId && Heater.ModelId == FName(TEXT("heater.test_300w")) && Heater.PowerW == 300.0
		&& Heater.SetpointC == 26.0 && Heater.bPowered && Heater.EnergyUsedWh == 0.0);
	TestTrue(TEXT("...drawn"), Tank->GetInstalledHeaterModel() == Equipment.Long.Get() && Tank->CountDrawnParts(EAquariaEquipmentDrawing::Heater) == 5);
	TestTrue(TEXT("...and swum around (its top is 5 cm higher)"), FMath::IsNearlyEqual(HeaterTopZ(), 43.0, 1e-9));
	FAquariaScapeCheck Blocked;
	TestFalse(TEXT("Construction now keeps clear of the new heater"), Tank->PlaceScapeItem(Scape.MakeItem(*Scape.Stone, 10.0, -52.0), Blocked));
	TestTrue(TEXT("...saying why"), Blocked.Problems.Contains(EAquariaScapeProblem::BlocksHeater));

	// Through the HUD: the equipment panel shows it, and its actions reach the simulation.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Hud->OpenPanel(EAquariaHudPanel::Equipment);
	const FAquariaEquipmentView* Panel = &Hud->GetHudState().Equipment;
	TestTrue(TEXT("The equipment panel shows the heater"), Panel->bHasTank && Panel->Heaters.Num() == 1 && Panel->Heaters[0].Title.ToString() == TEXT("Test heater 300 W"));
	TestTrue(TEXT("...the room and what holding the setting takes"), Panel->Room.ToString().Contains(TEXT("19 °C to 23 °C")) && Panel->Need.ToString().Contains(TEXT("Holding 26 °C takes about")));
	TestTrue(TEXT("Nothing stands against the heater"), Tank->GetItemsCrowdingHeater().IsEmpty() && Panel->Warnings.IsEmpty());
	{
		// An item against the heater, as an older save's aquascape can have one where the setup's
		// heater is installed on load (put straight into the state, past the placement rules).
		const FAquariaScapeItemState Crowding = Scape.MakeItem(*Scape.Stone, 10.0, -52.0);
		TestTrue(TEXT("An item is put against the heater, past the rules"), Simulation->PutScapeItem(TankId, Crowding, nullptr));
		const TArray<FText> Crowded = Tank->GetItemsCrowdingHeater();
		TestTrue(TEXT("...the tank names it"), Crowded.Num() == 1 && Crowded[0].ToString() == Scape.Stone->DisplayName.ToString());
		Hud->RefreshNow();
		Panel = &Hud->GetHudState().Equipment;
		TestTrue(TEXT("...and the equipment panel says to move it"), Panel->Band == EAquariaWaterBand::Caution
			&& Panel->Warnings.ContainsByPredicate([](const FText& Warning) { return Warning.ToString().Contains(TEXT("stands against the heater: move it at least 1 cm away")); }));
		TestTrue(TEXT("It is removed again"), Tank->RemoveScapeItem(Crowding.ItemId));
		Hud->RefreshNow();
		Panel = &Hud->GetHudState().Equipment;
	}
	if (Panel->Heaters.Num() == 1)
	{
		const FAquariaHeaterSwapView* LongSwap = Panel->Heaters[0].Swaps.FindByPredicate([](const FAquariaHeaterSwapView& S) { return S.ModelId == FName(TEXT("heater.test_too_long")); });
		const FAquariaHeaterSwapView* MediumSwap = Panel->Heaters[0].Swaps.FindByPredicate([](const FAquariaHeaterSwapView& S) { return S.ModelId == FName(TEXT("heater.test_100w")); });
		TestTrue(TEXT("...offering the heaters that fit, and greying out the one too long"), LongSwap && !LongSwap->bFits && LongSwap->Consequence.ToString().Contains(TEXT("too long"))
			&& MediumSwap && MediumSwap->bFits);
	}
	TestTrue(TEXT("Turning the heater down works"), Hud->SetHeaterSetpoint(HeaterId, 25.5) && HeaterOf().SetpointC == 25.5);
	TestTrue(TEXT("...and says so"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("Test heater 300 W set to 25.5 °C (was 26 °C).")));
	TestFalse(TEXT("A setting off the dial is refused, not clamped"), Hud->SetHeaterSetpoint(HeaterId, 40.0));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying the dial's range"), HeaterOf().SetpointC == 25.5 && Hud->GetHudState().Feedback.ToString().Contains(TEXT("can be set from 18 to 32 °C")));
	TestTrue(TEXT("A setting some fish do not tolerate is allowed, with a warning"), Hud->SetHeaterSetpoint(HeaterId, 29.0)
		&& Hud->GetHudState().Feedback.ToString().Contains(TEXT("Test fish tolerates 22 to 28 °C.")));
	TestTrue(TEXT("...which the panel keeps showing"), Hud->GetHudState().Equipment.Band == EAquariaWaterBand::Caution);
	Hud->SetHeaterSetpoint(HeaterId, 25.0);
	TestTrue(TEXT("Switching the heater off works"), Hud->ToggleHeater(HeaterId) && !HeaterOf().bPowered);
	TestTrue(TEXT("...says the water will cool"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("switched off: the water cools toward the room")));
	TestTrue(TEXT("...and the panel warns"), Hud->GetHudState().Equipment.Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("Switching it on again works"), Hud->ToggleHeater(HeaterId) && HeaterOf().bPowered);
	TestFalse(TEXT("A heater that is not in the tank is refused"), Hud->ToggleHeater(FGuid(1, 2, 3, 4)));
	TestFalse(TEXT("A swap to a heater too long is refused"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_too_long")));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("too long for this tank")));
	TestFalse(TEXT("A swap to the same heater is refused"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_300w")));
	TestTrue(TEXT("A swap back to the 200 W heater works"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_200w")) && HeaterOf().ModelId == FName(TEXT("heater.test_200w")));
	TestTrue(TEXT("...and says what was swapped"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("The test heater 300 W was swapped for the test heater 200 W, set to 25 °C.")));

	// Save and load: the heater, its setting and its switch come back, and are drawn.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	Tank->ReplaceHeater(TEXT("heater.test_300w"), Reason);
	Simulation->SetHeaterSetpoint(TankId, HeaterId, 20.0);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	Heater = HeaterOf();
	TestTrue(TEXT("The saved heater is back"), Heater.HeaterId == HeaterId && Heater.ModelId == FName(TEXT("heater.test_200w")) && Heater.SetpointC == 25.0);
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledHeaterModel() == Equipment.Large.Get() && FMath::IsNearlyEqual(HeaterTopZ(), 38.0, 1e-9));

	// A save from before heaters were saved (version 7): the tank takes its setup's heater and room.
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (TestTrue(TEXT("The save can be read back"), FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
	{
		Root->SetNumberField(TEXT("schema_version"), 7);
		for (const TSharedPtr<FJsonValue>& TankValue : Root->GetArrayField(TEXT("tanks")))
		{
			for (const TCHAR* Field : { TEXT("room"), TEXT("heat_loss_w_per_k"), TEXT("heaters_from_setup"), TEXT("heaters") })
			{
				TankValue->AsObject()->RemoveField(Field);
			}
		}
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		FFileHelper::SaveStringToFile(Out, *Path);
	}
	Tank->ReplaceHeater(TEXT("heater.test_300w"), Reason);
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 7 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("from version 7 to 8")));
	const FAquariaTankState* AfterOld = State();
	if (TestNotNull(TEXT("The tank is still registered"), AfterOld))
	{
		TestTrue(TEXT("...with the setup's room"), AfterOld->Room == Tank->Setup.Room);
		TestEqual(TEXT("...and its heat loss"), AfterOld->HeatLossWPerK, AquariaTankSetup::GetHeatLossWPerK(Tank->Setup.Geometry, Simulation->GetTuning()), 1e-12);
		TestTrue(TEXT("...and the setup's heater, its own now"), AfterOld->Heaters.Num() == 1 && AfterOld->Heaters[0].HeaterId == HeaterId
			&& AfterOld->Heaters[0].ModelId == FName(TEXT("heater.test_200w")) && AfterOld->Heaters[0].SetpointC == Tank->Setup.HeaterSetpointC && !AfterOld->bHeatersFromSetup);
		TestTrue(TEXT("...installed when the save was made"), AfterOld->Heaters.Num() == 1 && AfterOld->Heaters[0].InstalledAtSimSeconds == AfterOld->SimTimeSeconds);
	}
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledHeaterModel() == Equipment.Large.Get() && FMath::IsNearlyEqual(HeaterTopZ(), 38.0, 1e-9));
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAndAirWorldTest, "Aquaria.World.LightAndAir", AquariaTest::Flags)

bool FAquariaLightAndAirWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// The setup's light ("light.test_planted", 100 cm, 10:00-20:00) and air pump
	// ("air_pump.test_medium", 8 cm stone, off). The catalog also offers a light too long for the
	// 122 cm tank.
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	const AquariaTest::FTestEquipment& Equipment = Scape.Equipment;
	const TStrongObjectPtr<UAquariaLightDefinition> TooLong = AquariaTest::MakeLight(TEXT("light.test_too_long"), 1.0, 20.0, 150.0, 60.0, 400.0);
	Equipment.Catalog->Equipment.Add(TooLong.Get());
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto State = [&]() { return Simulation->FindTank(TankId); };
	auto LightOf = [&]() { const FAquariaTankState* S = State(); return S && S->Lights.Num() == 1 ? S->Lights[0] : FAquariaLightState(); };
	auto PumpOf = [&]() { const FAquariaTankState* S = State(); return S && S->AirPumps.Num() == 1 ? S->AirPumps[0] : FAquariaAirPumpState(); };
	auto StoneSwumAround = [&]()
	{
		const FAquariaAirPumpLayout Layout = AquariaAirPumpLayout::Compute(Tank->Setup.Geometry, Tank->GetInstalledAirPumpModel());
		const TArray<FAquariaSwimObstacle> Obstacles = Tank->GetFishSchool()->GetSchool().GetObstacles();
		return !Layout.Obstacles.IsEmpty() && Obstacles.ContainsByPredicate([&Layout](const FAquariaSwimObstacle& O)
		{
			return O.PointA.Equals(Layout.Obstacles[0].PointA, 1e-9) && O.PointB.Equals(Layout.Obstacles[0].PointB, 1e-9);
		});
	};
	auto PumpPartCount = [&]() { return AquariaAirPumpLayout::Compute(Tank->Setup.Geometry, Tank->GetInstalledAirPumpModel()).Parts.Num(); };

	const FGuid LightId = AquariaTankSetup::MakeLightId(TankId);
	const FGuid PumpId = AquariaTankSetup::MakeAirPumpId(TankId);
	FAquariaLightState Light = LightOf();
	FAquariaAirPumpState Pump = PumpOf();
	TestTrue(TEXT("The setup's light is installed, on its timer"), Light.LightId == LightId && Light.ModelId == FName(TEXT("light.test_planted")) && Light.OnHour == 10.0
		&& Light.OffHour == 20.0 && Light.bPowered);
	TestTrue(TEXT("The setup's air pump is installed, off"), Pump.AirPumpId == PumpId && Pump.ModelId == FName(TEXT("air_pump.test_medium")) && Pump.Mode == EAquariaAirPumpMode::Off);
	TestTrue(TEXT("The light bar and its two arms are drawn"), Tank->CountDrawnParts(EAquariaEquipmentDrawing::Light) == 3 && Tank->GetInstalledLightModel() == Equipment.PlantedLight.Get());
	TestTrue(FString::Printf(TEXT("The air pump, its airline and stone are drawn (%d parts)"), PumpPartCount()), PumpPartCount() >= 3
		&& Tank->CountDrawnParts(EAquariaEquipmentDrawing::AirPump) == PumpPartCount());
	TestTrue(TEXT("Fish swim around the stone"), StoneSwumAround());
	TestTrue(TEXT("At 09:00 the tank is dark, the light unseen and no bubbles rise"), Tank->GetDrawnLightLevel() == 0.0 && Tank->GetTankLight() && !Tank->GetTankLight()->IsVisible()
		&& Tank->GetBubblesMesh() && Tank->GetBubblesMesh()->GetInstanceCount() == 0);

	// At night the air pump runs and bubbles rise; once the light is on it rests.
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::LightsOff);
	TestTrue(TEXT("Set to run at night, it runs before the light is on: bubbles rise"), PumpOf().Mode == EAquariaAirPumpMode::LightsOff && Tank->GetBubblesMesh()->GetInstanceCount() > 0);
	Simulation->RunSteps(70); // 09:00 -> 10:10
	AdvanceEffects(Tank, 3.0);
	TestTrue(FString::Printf(TEXT("Once the light is on the tank is lit (level %.2f) and the bubbles stop (those rising reach the surface)"), Tank->GetDrawnLightLevel()),
		Tank->GetDrawnLightLevel() == 1.0 && Tank->GetTankLight()->IsVisible() && FMath::IsNearlyEqual(Tank->GetTankLight()->Intensity, 30.0f)
		&& Tank->GetBubblesMesh()->GetInstanceCount() == 0);
	TestTrue(TEXT("...and the light uses energy"), LightOf().EnergyUsedWh > 0.0 && PumpOf().EnergyUsedWh > 0.0);

	// Construction keeps clear of the air stone.
	FAquariaScapeCheck Blocked;
	TestFalse(TEXT("Grass on the air stone is refused"), Tank->PlaceScapeItem(Scape.MakeItem(*Scape.Grass, 17.0, 15.0), Blocked));
	TestTrue(TEXT("...saying why"), Blocked.Problems.Contains(EAquariaScapeProblem::BlocksAirStone));

	// Swaps: a light too long is refused, the others fit; the small air pump's stone fits too.
	FText Reason;
	TestFalse(TEXT("A light longer than the tank is wide does not fit"), Tank->CanFitLight(*TooLong, Reason));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Reason.ToString()), Reason.ToString().Contains(TEXT("is longer than this tank is wide")));
	TestFalse(TEXT("...and is not swapped in"), Tank->ReplaceLight(TEXT("light.test_too_long"), Reason));
	TestFalse(TEXT("A light the catalog does not offer is refused"), Tank->ReplaceLight(TEXT("light.nowhere"), Reason));
	TestEqual(TEXT("...saying so"), Reason.ToString(), FString(TEXT("That light is not offered for this tank.")));
	Simulation->SetLightSchedule(TankId, LightId, 9.0, 19.0);
	TestTrue(TEXT("The bright light is swapped in"), Tank->ReplaceLight(TEXT("light.test_high"), Reason));
	Light = LightOf();
	TestTrue(TEXT("...keeping the light's id, timer and switch"), Light.LightId == LightId && Light.ModelId == FName(TEXT("light.test_high")) && Light.Intensity == 1.6
		&& Light.OnHour == 9.0 && Light.OffHour == 19.0 && Light.bPowered && Light.EnergyUsedWh == 0.0);
	TestTrue(TEXT("...drawn, and as bright as it is"), Tank->GetInstalledLightModel() == Equipment.HighLight.Get() && FMath::IsNearlyEqual(Tank->GetDrawnLightLevel(), 1.6, 1e-9));
	TestTrue(TEXT("The small air pump fits"), Tank->CanFitAirPump(*Equipment.SmallAirPump, Reason));
	TestTrue(TEXT("...and is swapped in"), Tank->ReplaceAirPump(TEXT("air_pump.test_small"), Reason));
	Pump = PumpOf();
	TestTrue(TEXT("...keeping the air pump's id and mode"), Pump.AirPumpId == PumpId && Pump.ModelId == FName(TEXT("air_pump.test_small")) && Pump.AirflowLph == 60.0
		&& Pump.Mode == EAquariaAirPumpMode::LightsOff);
	TestTrue(TEXT("...drawn and swum around"), Tank->GetInstalledAirPumpModel() == Equipment.SmallAirPump.Get() && Tank->CountDrawnParts(EAquariaEquipmentDrawing::AirPump) == PumpPartCount() && StoneSwumAround());
	{
		// Grass where the small stone (4 cm) leaves room, but the medium one (8 cm) would not.
		const FAquariaScapeItemState Grass = Scape.MakeItem(*Scape.Grass, 19.0, 21.5);
		FAquariaScapeCheck Check;
		const bool bPlaced = Tank->PlaceScapeItem(Grass, Check);
		TestTrue(FString::Printf(TEXT("Grass can stand beside the small stone (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
		TestFalse(TEXT("...where the medium pump's stone would not fit"), Tank->CanFitAirPump(*Equipment.MediumAirPump, Reason));
		TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Reason.ToString()), Reason.ToString().Contains(TEXT("stands where Test air pump 150 L/h's air stone would go")));
		TestTrue(TEXT("The grass is removed"), !bPlaced || Tank->RemoveScapeItem(Grass.ItemId));
	}

	// Through the HUD.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Hud->OpenPanel(EAquariaHudPanel::Equipment);
	const FAquariaEquipmentView* Panel = &Hud->GetHudState().Equipment;
	TestTrue(TEXT("The equipment panel shows the light and the air pump"), Panel->Lights.Num() == 1 && Panel->Lights[0].Title.ToString() == TEXT("Test light 1.6")
		&& Panel->AirPumps.Num() == 1 && Panel->AirPumps[0].Title.ToString() == TEXT("Test air pump 60 L/h"));
	if (Panel->Lights.Num() == 1 && Panel->AirPumps.Num() == 1)
	{
		const FAquariaEquipmentSwapView* LongSwap = Panel->Lights[0].Swaps.FindByPredicate([](const FAquariaEquipmentSwapView& S) { return S.ModelId == FName(TEXT("light.test_too_long")); });
		TestTrue(TEXT("...greying out the light too long"), LongSwap && !LongSwap->bFits && LongSwap->Consequence.ToString().Contains(TEXT("longer than this tank is wide")));
		TestTrue(TEXT("...and offering the other air pump"), Panel->AirPumps[0].Swaps.Num() == 1 && Panel->AirPumps[0].Swaps[0].bFits);
	}
	TestTrue(TEXT("Setting the timer works"), Hud->SetLightTimer(LightId, 10.0, 18.0) && LightOf().OnHour == 10.0 && LightOf().OffHour == 18.0);
	TestTrue(FString::Printf(TEXT("...and says so (%s)"), *Hud->GetHudState().Feedback.ToString()),
		Hud->GetHudState().Feedback.ToString().Contains(TEXT("Test light 1.6 now lights the tank from 10:00 to 18:00: 8 hours a day (was 10).")));
	TestTrue(TEXT("A long day is allowed, with a caution"), Hud->SetLightTimer(LightId, 7.0, 21.0) && Hud->GetHudState().Feedback.ToString().Contains(TEXT("Days over 10 hours feed algae")));
	TestTrue(TEXT("...which the panel keeps showing"), Hud->GetHudState().Equipment.Band == EAquariaWaterBand::Caution);
	TestFalse(TEXT("On and off at the same hour is refused"), Hud->SetLightTimer(LightId, 12.0, 12.0));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying to switch it off instead"), LightOf().OnHour == 7.0 && Hud->GetHudState().Feedback.ToString().Contains(TEXT("To darken it, switch it off.")));
	TestFalse(TEXT("24:00 and 00:00 are the same hour, so that is refused too"), Hud->SetLightTimer(LightId, 24.0, 0.0));
	TestFalse(TEXT("An hour off the clock is refused"), Hud->SetLightTimer(LightId, 10.0, 25.0));
	TestFalse(TEXT("...as is an invalid one"), Hud->SetLightTimer(LightId, std::numeric_limits<double>::quiet_NaN(), 18.0));
	Hud->RefreshNow();
	TestTrue(TEXT("...the timer unchanged"), LightOf().OnHour == 7.0 && LightOf().OffHour == 21.0);
	Hud->SetLightTimer(LightId, 10.0, 20.0);
	TestTrue(TEXT("Switching the light off works"), Hud->ToggleLight(LightId) && !LightOf().bPowered);
	TestTrue(TEXT("...says plants stop growing"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("switched off: plants and algae stop growing")));
	TestTrue(TEXT("...the tank goes dark"), Tank->GetDrawnLightLevel() == 0.0 && !Tank->GetTankLight()->IsVisible());
	TestTrue(TEXT("...and the air pump, set to run at night, starts"), Tank->GetBubblesMesh()->GetInstanceCount() > 0);
	TestTrue(TEXT("Switching it on again works"), Hud->ToggleLight(LightId) && LightOf().bPowered && Tank->GetDrawnLightLevel() > 0.0);
	TestFalse(TEXT("A light that is not on the tank is refused"), Hud->ToggleLight(FGuid(1, 2, 3, 4)));
	TestTrue(TEXT("Setting the air pump to run all the time works"), Hud->SetAirPumpMode(PumpId, EAquariaAirPumpMode::Always) && PumpOf().Mode == EAquariaAirPumpMode::Always);
	TestTrue(TEXT("...says what it does"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("now runs all the time")) && Tank->GetBubblesMesh()->GetInstanceCount() > 0);
	TestFalse(TEXT("The same mode again is refused"), Hud->SetAirPumpMode(PumpId, EAquariaAirPumpMode::Always));
	TestFalse(TEXT("An unknown mode is refused"), Hud->SetAirPumpMode(PumpId, static_cast<EAquariaAirPumpMode>(9)));
	TestTrue(TEXT("Switching the air pump off works"), Hud->SetAirPumpMode(PumpId, EAquariaAirPumpMode::Off) && PumpOf().Mode == EAquariaAirPumpMode::Off);
	AdvanceEffects(Tank, 3.0);
	TestEqual(TEXT("...its last bubbles reach the surface"), Tank->GetBubblesMesh()->GetInstanceCount(), 0);
	TestFalse(TEXT("A swap to a light too long is refused"), Hud->ReplaceLight(LightId, TEXT("light.test_too_long")));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("longer than this tank is wide")));
	TestFalse(TEXT("A swap to the same light is refused"), Hud->ReplaceLight(LightId, TEXT("light.test_high")));
	TestTrue(TEXT("A swap back to the planted light works"), Hud->ReplaceLight(LightId, TEXT("light.test_planted")) && LightOf().ModelId == FName(TEXT("light.test_planted")));
	TestTrue(TEXT("...and says what was swapped"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("The test light 1.6 was swapped for the test light 1, on the same timer.")));
	TestTrue(TEXT("A swap back to the medium air pump works"), Hud->ReplaceAirPump(PumpId, TEXT("air_pump.test_medium")) && PumpOf().ModelId == FName(TEXT("air_pump.test_medium")));
	TestTrue(TEXT("...and says what was swapped"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("was swapped for the test air pump 150 L/h, in the same mode.")));
	TestFalse(TEXT("An air pump that is not in the tank is refused"), Hud->ReplaceAirPump(FGuid(1, 2, 3, 4), TEXT("air_pump.test_small")));

	// Save and load: the light and the air pump, their timer and mode, come back, and are drawn.
	Simulation->SetLightSchedule(TankId, LightId, 11.0, 19.0);
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::LightsOff);
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	Tank->ReplaceLight(TEXT("light.test_basic"), Reason);
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Always);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	Light = LightOf();
	Pump = PumpOf();
	TestTrue(TEXT("The saved light is back, on its timer"), Light.LightId == LightId && Light.ModelId == FName(TEXT("light.test_planted")) && Light.OnHour == 11.0 && Light.OffHour == 19.0);
	TestTrue(TEXT("The saved air pump is back, in its mode"), Pump.AirPumpId == PumpId && Pump.Mode == EAquariaAirPumpMode::LightsOff);
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledLightModel() == Equipment.PlantedLight.Get() && Tank->GetInstalledAirPumpModel() == Equipment.MediumAirPump.Get() && StoneSwumAround());

	// A save from before lights were equipment (version 8): the tank takes its setup's light and air pump.
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (TestTrue(TEXT("The save can be read back"), FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
	{
		Root->SetNumberField(TEXT("schema_version"), 8);
		for (const TSharedPtr<FJsonValue>& TankValue : Root->GetArrayField(TEXT("tanks")))
		{
			for (const TCHAR* Field : { TEXT("lights_from_setup"), TEXT("lights"), TEXT("air_pumps_from_setup"), TEXT("air_pumps") })
			{
				TankValue->AsObject()->RemoveField(Field);
			}
		}
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		FFileHelper::SaveStringToFile(Out, *Path);
	}
	Tank->ReplaceLight(TEXT("light.test_basic"), Reason);
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 8 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("from version 8 to 9")));
	const FAquariaTankState* AfterOld = State();
	if (TestNotNull(TEXT("The tank is still registered"), AfterOld))
	{
		TestTrue(TEXT("...with the setup's light, its own now"), AfterOld->Lights.Num() == 1 && AfterOld->Lights[0].LightId == LightId && AfterOld->Lights[0].ModelId == FName(TEXT("light.test_planted"))
			&& AfterOld->Lights[0].OnHour == Tank->Setup.LightOnHour && AfterOld->Lights[0].OffHour == Tank->Setup.LightOffHour && !AfterOld->bLightsFromSetup);
		TestTrue(TEXT("...and its air pump, in the setup's mode"), AfterOld->AirPumps.Num() == 1 && AfterOld->AirPumps[0].AirPumpId == PumpId
			&& AfterOld->AirPumps[0].Mode == Tank->Setup.AirPumpMode && !AfterOld->bAirPumpsFromSetup);
	}
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledLightModel() == Equipment.PlantedLight.Get() && Tank->CountDrawnParts(EAquariaEquipmentDrawing::Light) == 3 && StoneSwumAround());
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederWorldTest, "Aquaria.World.Feeder", AquariaTest::Flags)

bool FAquariaFeederWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// The setup's feeder ("feeder.test_compact": 10 g, 300 mg at 11:00 and 18:00, off). The catalog
	// also offers the large test feeder and a tiny one that holds a single 100 mg portion.
	const FContent Content;
	const AquariaTest::FTestEquipment& Equipment = Content.Scape.Equipment;
	const TStrongObjectPtr<UAquariaFeederDefinition> Tiny = AquariaTest::MakeFeeder(TEXT("feeder.test_tiny"), 100.0, 50.0, 100.0, 2, 100.0, 4.0, 6.0, 20.0, 300.0);
	Equipment.Catalog->Equipment.Add(Tiny.Get());
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	const FGuid FeederId = AquariaTankSetup::MakeFeederId(TankId);
	auto FeederOf = [&]() { const FAquariaTankState* S = Simulation->FindTank(TankId); return S && S->Feeders.Num() == 1 ? S->Feeders[0] : FAquariaFeederState(); };
	auto DrawnParts = [&]() { return Tank->CountDrawnParts(EAquariaEquipmentDrawing::Feeder); };

	FAquariaFeederState Feeder = FeederOf();
	TestTrue(TEXT("The setup's feeder is installed: off, full, on its default times and portion"), Feeder.FeederId == FeederId && Feeder.ModelId == FName(TEXT("feeder.test_compact"))
		&& !Feeder.bPowered && Feeder.FoodInHopperMg == 10000.0 && Feeder.FeedingHours == TArray<double>({ 11.0, 18.0 }) && Feeder.PortionMg == 300.0);
	TestTrue(TEXT("It is drawn: its drum and its clamp"), Tank->GetInstalledFeederModel() == Equipment.CompactFeeder.Get() && DrawnParts() == 3);
	const FVector DropPoint = Tank->GetFeederDropPointLocal();
	TestTrue(TEXT("Its food falls on the water under its drum"), DropPoint.Equals(AquariaFeederLayout::Compute(Tank->Setup.Geometry, Equipment.CompactFeeder.Get()).DropPoint, 1e-9));

	// Through the HUD.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	Hud->OpenPanel(EAquariaHudPanel::Equipment);
	{
		const FAquariaEquipmentView& Panel = Hud->GetHudState().Equipment;
		if (TestEqual(TEXT("The equipment panel shows the feeder"), Panel.Feeders.Num(), 1))
		{
			TestTrue(TEXT("...switched off"), Panel.Feeders[0].Title.ToString() == TEXT("Test feeder 10 g") && Panel.Feeders[0].Status.ToString() == TEXT("Switched off: it does not feed."));
			TestTrue(TEXT("...offering the two other feeders, which fit"), Panel.Feeders[0].Swaps.Num() == 2 && Panel.Feeders[0].Swaps[0].bFits && Panel.Feeders[0].Swaps[1].bFits);
		}
	}
	TestTrue(TEXT("Switching it on works"), Hud->ToggleFeeder(FeederId) && FeederOf().bPowered);
	TestTrue(FString::Printf(TEXT("...and says when it feeds next (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g switched on: its next feeding is at 11:00.")));
	TestTrue(TEXT("Moving the morning feeding an hour earlier works"), Hud->MoveFeedingTime(FeederId, 0, -1.0) && FeederOf().FeedingHours == TArray<double>({ 10.0, 18.0 }));
	TestTrue(FString::Printf(TEXT("...and says so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g now feeds at 10:00 and 18:00 (the 11:00 feeding moved to 10:00).")));
	TestFalse(TEXT("Moving the evening feeding onto the morning one is refused"), Hud->MoveFeedingTime(FeederId, 1, -8.0));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("cannot feed at 10:00: its feedings must be at least 1 h apart.")));
	TestFalse(TEXT("A feeding that is not there is refused"), Hud->MoveFeedingTime(FeederId, 5, 1.0) || Hud->RemoveFeedingTime(FeederId, 5));
	TestFalse(TEXT("...as is a feeder that is not"), Hud->ToggleFeeder(FGuid(1, 2, 3, 4)) || Hud->AddFeedingTime(FGuid(1, 2, 3, 4)));
	TestTrue(TEXT("Adding a feeding works: at 14:00, farthest from the others"), Hud->AddFeedingTime(FeederId) && FeederOf().FeedingHours == TArray<double>({ 10.0, 14.0, 18.0 }));
	TestTrue(FString::Printf(TEXT("...and says what it drops a day (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g now also feeds at 14:00: 900 mg a day in 3 feedings.")));
	TestTrue(TEXT("Removing it works"), Hud->RemoveFeedingTime(FeederId, 1) && FeederOf().FeedingHours == TArray<double>({ 10.0, 18.0 }));
	TestTrue(FString::Printf(TEXT("...and says so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g no longer feeds at 14:00: it feeds at 10:00 and 18:00.")));
	TestTrue(TEXT("Removing every feeding works"), Hud->RemoveFeedingTime(FeederId, 1) && Hud->RemoveFeedingTime(FeederId, 0) && FeederOf().FeedingHours.IsEmpty());
	TestTrue(FString::Printf(TEXT("...and says it does not feed (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g no longer feeds at 10:00 and has no feeding times left")));
	TestTrue(TEXT("Adding a feeding to none works: at 11:00"), Hud->AddFeedingTime(FeederId) && FeederOf().FeedingHours == TArray<double>({ 11.0 }));
	TestTrue(FString::Printf(TEXT("...and says so, not \"also\" (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g now feeds at 11:00: 300 mg a day.")));
	TestTrue(TEXT("The times are set back"), Simulation->SetFeederSchedule(TankId, FeederId, { 10.0, 18.0 }) && FeederOf().FeedingHours == TArray<double>({ 10.0, 18.0 }));
	TestFalse(TEXT("A portion off the feeder's range is refused"), Hud->SetFeederPortion(FeederId, 700.0));
	TestTrue(FString::Printf(TEXT("...saying its range (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g drops from 50 mg to 600 mg a feeding.")));
	TestFalse(TEXT("The same portion again is refused"), Hud->SetFeederPortion(FeederId, 300.0));
	TestTrue(TEXT("The most it drops works, and is said to be more than the fish eat"), Hud->SetFeederPortion(FeederId, 600.0) && FeederOf().PortionMg == 600.0
		&& Feedback().Contains(TEXT("Test feeder 10 g now drops 600 mg a feeding (was 300 mg). That is 1.2 g a day, more than the fish eat")));
	TestTrue(TEXT("A small portion works"), Hud->SetFeederPortion(FeederId, 100.0) && FeederOf().PortionMg == 100.0 && !Feedback().Contains(TEXT("more than the fish eat")));
	// Switched off, it feeds nothing: as on the panel, a large portion is not said to be too much.
	TestTrue(TEXT("Switched off, a large portion works"), Hud->ToggleFeeder(FeederId) && !FeederOf().bPowered && Hud->SetFeederPortion(FeederId, 600.0));
	TestFalse(FString::Printf(TEXT("...without the overfeeding warning (%s)"), *Feedback()), Feedback().Contains(TEXT("more than the fish eat")));
	TestTrue(TEXT("...and back to the small portion, switched on"), Hud->SetFeederPortion(FeederId, 100.0) && Hud->ToggleFeeder(FeederId) && FeederOf().bPowered && FeederOf().PortionMg == 100.0);
	TestFalse(TEXT("A full hopper is not refilled"), Hud->RefillFeeder(FeederId));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g's hopper is already full.")));

	// It feeds at its times, and the fish get the food under its drum.
	const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	Simulation->RunSteps(61); // 09:00 -> 10:01
	Feeder = FeederOf();
	TestTrue(TEXT("At 10:00 it fed 100 mg"), Feeder.FeedingsGiven == 1 && Feeder.FeedingsMissed == 0 && Feeder.FoodDispensedMg == 100.0 && Feeder.FoodInHopperMg == 9900.0);
	const TArray<FAquariaFishSchoolSim::FPellet>& Pellets = School->GetSchool().GetPellets();
	TestEqual(TEXT("Its food is shown as pellets (5 mg each)"), Pellets.Num() + School->GetSchool().GetQueuedPelletCount(), 20);
	TestTrue(TEXT("...dropped under the drum, not at the hand-feeding point"), !Pellets.IsEmpty() && !Pellets.ContainsByPredicate([&](const FAquariaFishSchoolSim::FPellet& Pellet)
	{
		return FMath::Abs(Pellet.Position.Y - DropPoint.Y) > School->FoodSpreadCm + 1e-6;
	}));
	TestTrue(FString::Printf(TEXT("The HUD says what it fed (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g fed 100 mg at 10:00:")));
	TestTrue(TEXT("...and the panel counts it"), Hud->GetHudState().Equipment.Feeders.Num() == 1 && Hud->GetHudState().Equipment.Feeders[0].Record.ToString() == TEXT("Given 1 feeding (100 mg)."));
	TestTrue(TEXT("Refilling works"), Hud->RefillFeeder(FeederId) && FeederOf().FoodInHopperMg == 10000.0);
	TestTrue(FString::Printf(TEXT("...and says what was added (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 10 g's hopper refilled: 100 mg of food added, 10 g in all.")));

	// Swapped for the tiny feeder: the same id, times, switch; its own hopper, full; the portion within its range.
	TestTrue(TEXT("The tiny feeder is swapped in"), Hud->ReplaceFeeder(FeederId, TEXT("feeder.test_tiny")));
	Feeder = FeederOf();
	TestTrue(TEXT("...keeping the feeder's id, times and switch"), Feeder.FeederId == FeederId && Feeder.ModelId == FName(TEXT("feeder.test_tiny")) && Feeder.bPowered
		&& Feeder.FeedingHours == TArray<double>({ 10.0, 18.0 }) && Feeder.PortionMg == 100.0 && Feeder.FoodInHopperMg == 100.0 && Feeder.FeedingsGiven == 0);
	TestTrue(FString::Printf(TEXT("...saying what was swapped (%s)"), *Feedback()), Feedback().Contains(TEXT("The test feeder 10 g was swapped for the test feeder 0.1 g, full, on the same times where it can.")));
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledFeederModel() == Tiny.Get() && DrawnParts() == 3);
	TestFalse(TEXT("A swap to the same feeder is refused"), Hud->ReplaceFeeder(FeederId, TEXT("feeder.test_tiny")));
	TestFalse(TEXT("A feeder the catalog does not offer is refused"), Hud->ReplaceFeeder(FeederId, TEXT("feeder.nowhere")));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().Contains(TEXT("is not among this aquarium's equipment.")));

	// Its one portion goes at 18:00; the next morning's feeding is missed, and the HUD says so.
	Simulation->RunSteps(8 * 60); // 10:01 -> 18:01
	TestTrue(TEXT("At 18:00 it dropped its one portion"), FeederOf().FeedingsGiven == 1 && FeederOf().FoodInHopperMg == 0.0);
	Simulation->RunSteps(16 * 60); // 18:01 -> 10:01
	TestTrue(TEXT("At 10:00 the next day it missed its feeding"), FeederOf().FeedingsGiven == 1 && FeederOf().FeedingsMissed == 1);
	TestTrue(FString::Printf(TEXT("...and the HUD says so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test feeder 0.1 g missed its 10:00 feeding: its hopper is empty.")));
	TestTrue(TEXT("...as the panel does"), Hud->GetHudState().Equipment.Warnings.ContainsByPredicate([](const FText& Warning)
	{
		return Warning.ToString() == TEXT("Test feeder 0.1 g's hopper is empty: it misses its feedings. Refill it.");
	}));

	// Save and load: the feeder, its times, portion, hopper and record come back, and are drawn.
	TestTrue(TEXT("It is refilled"), Hud->RefillFeeder(FeederId));
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	FText Reason;
	Simulation->SetFeederPowered(TankId, FeederId, false);
	Tank->ReplaceFeeder(TEXT("feeder.test_compact"), Reason);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	Feeder = FeederOf();
	TestTrue(TEXT("The saved feeder is back: its model, times, portion, switch, hopper and record"), Feeder.FeederId == FeederId && Feeder.ModelId == FName(TEXT("feeder.test_tiny"))
		&& Feeder.bPowered && Feeder.FeedingHours == TArray<double>({ 10.0, 18.0 }) && Feeder.PortionMg == 100.0 && Feeder.FoodInHopperMg == 100.0
		&& Feeder.FeedingsGiven == 1 && Feeder.FeedingsMissed == 1 && Feeder.FoodDispensedMg == 100.0);
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledFeederModel() == Tiny.Get() && DrawnParts() == 3);

	// A save from before feeders (version 10): the tank takes its setup's feeder.
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	const auto MakeVersion10 = [this, &Path]()
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (TestTrue(TEXT("The save can be read back"), FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
		{
			Root->SetNumberField(TEXT("schema_version"), 10);
			for (const TSharedPtr<FJsonValue>& TankValue : Root->GetArrayField(TEXT("tanks")))
			{
				TankValue->AsObject()->RemoveField(TEXT("feeders_from_setup"));
				TankValue->AsObject()->RemoveField(TEXT("feeders"));
			}
			FString Out;
			FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
			FFileHelper::SaveStringToFile(Out, *Path);
		}
	};
	MakeVersion10();
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 10 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("from version 10 to 11")));
	if (const FAquariaTankState* AfterOld = Simulation->FindTank(TankId); TestNotNull(TEXT("The tank is still registered"), AfterOld))
	{
		TestTrue(TEXT("...with the setup's feeder, its own now: off, full, on its default times"), AfterOld->Feeders.Num() == 1 && AfterOld->Feeders[0].FeederId == FeederId
			&& AfterOld->Feeders[0].ModelId == FName(TEXT("feeder.test_compact")) && !AfterOld->Feeders[0].bPowered && AfterOld->Feeders[0].FoodInHopperMg == 10000.0
			&& AfterOld->Feeders[0].FeedingHours == TArray<double>({ 11.0, 18.0 }) && !AfterOld->bFeedersFromSetup);
	}
	TestTrue(TEXT("...and drawn"), Tank->GetInstalledFeederModel() == Equipment.CompactFeeder.Get() && DrawnParts() == 3);

	// Other equipment keeps clear of the feeder, and the feeder of it. On a tank 60 cm wide (no
	// light, no aquascape) a feeder with a 21.5 cm drum ends at Y 3.25: 2 cm short of the small air
	// pump's airline over the rim (Y 5.5), but the medium pump's longer stone puts it at Y 3.5. A
	// 24 cm drum (to Y 4.5) is too close to the small pump's airline too.
	const TStrongObjectPtr<UAquariaFeederDefinition> Wide = AquariaTest::MakeFeeder(TEXT("feeder.test_wide"), 20000.0, 50.0, 600.0, 4, 300.0, 5.0, 21.5, 20.0, 300.0);
	const TStrongObjectPtr<UAquariaFeederDefinition> Wider = AquariaTest::MakeFeeder(TEXT("feeder.test_wider"), 20000.0, 50.0, 600.0, 4, 300.0, 5.0, 24.0, 20.0, 300.0);
	// The narrow tank (113 L) has no light, so it says it is dark.
	AddExpectedMessagePlain(TEXT("No light (LightModel) is assigned"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Equipment.Catalog->Equipment.Add(Wide.Get());
	Equipment.Catalog->Equipment.Add(Wider.Get());
	const FTransform NarrowAt(FVector(0.0, 400.0, 81.0));
	AAquariaTankActor* Narrow = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), NarrowAt);
	if (TestNotNull(TEXT("The narrow tank spawns"), Narrow))
	{
		Narrow->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
		Narrow->Setup.Geometry.InteriorWidthCm = 60.0;
		Narrow->Setup.Scape.Reset();
		Narrow->Setup.LightModel = nullptr;
		Narrow->Setup.HeaterModel = Equipment.Medium.Get();
		Narrow->Setup.AirPumpModel = Equipment.SmallAirPump.Get();
		Narrow->Setup.FeederModel = Wide.Get();
		Narrow->GetFilter()->FilterModel = Content.Filter.Get();
		Narrow->FinishSpawning(NarrowAt);
		TestTrue(FString::Printf(TEXT("It runs with the long feeder beside the small air pump (%s)"), *FString::Join(Narrow->GetConfigurationErrors(), TEXT(" | "))),
			Narrow->IsRunningInSimulation() && Narrow->GetInstalledFeederModel() == Wide.Get());
		TestFalse(TEXT("The medium air pump is refused"), Narrow->CanFitAirPump(*Equipment.MediumAirPump, Reason));
		TestTrue(FString::Printf(TEXT("...its airline in the feeder's way (%s)"), *Reason.ToString()), Reason.ToString() == TEXT("Test air pump 150 L/h's airline would run against the feeder on the back rim."));
		TestFalse(TEXT("...and not swapped in"), Narrow->ReplaceAirPump(TEXT("air_pump.test_medium"), Reason));
		TestFalse(TEXT("A feeder with a drum longer still is refused"), Narrow->CanFitFeeder(*Wider, Reason));
		TestTrue(FString::Printf(TEXT("...the airline in its way (%s)"), *Reason.ToString()), Reason.ToString() == TEXT("Test feeder 20 g would stand against the air pump's airline."));
		TestFalse(TEXT("...and not swapped in"), Narrow->ReplaceFeeder(TEXT("feeder.test_wider"), Reason) || Narrow->GetInstalledFeederModel() != Wide.Get());

		// A version 10 save whose tank had swapped in the medium air pump (no feeder was in its way
		// then): the setup's feeder would stand against its airline, so the tank takes none.
		const FGuid NarrowId = Narrow->GetActiveTankId();
		const FAquariaTankState* NarrowState = Simulation->FindTank(NarrowId);
		if (TestTrue(TEXT("The narrow tank has its air pump"), NarrowState && NarrowState->AirPumps.Num() == 1))
		{
			TestTrue(TEXT("...the medium one goes in, in the simulation"), Simulation->ReplaceAirPump(NarrowId, NarrowState->AirPumps[0].AirPumpId, Equipment.MediumAirPump->Spec));
			FAquariaSaveResult NarrowSaved;
			TestTrue(TEXT("Both tanks are saved"), Saves->SaveGame(Slot, NarrowSaved));
			MakeVersion10();
			AddExpectedMessagePlain(TEXT("the setup's feeder does not fit beside its equipment now (Test feeder 20 g would stand against the air pump's airline.)"),
				ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
			FAquariaLoadResult NarrowLoaded;
			TestTrue(TEXT("The version 10 save loads"), Saves->LoadGame(Slot, NarrowLoaded));
			const FAquariaTankState* NarrowAfter = Simulation->FindTank(NarrowId);
			TestTrue(TEXT("...the narrow tank has no feeder, and no longer waits for one"), NarrowAfter && NarrowAfter->Feeders.IsEmpty() && !NarrowAfter->bFeedersFromSetup
				&& NarrowAfter->AirPumps.Num() == 1 && NarrowAfter->AirPumps[0].ModelId == Equipment.MediumAirPump->Spec.ModelId && Narrow->GetInstalledFeederModel() == nullptr);
			const FAquariaTankState* MainAfter = Simulation->FindTank(TankId);
			TestTrue(TEXT("...while the slice tank takes its setup's feeder"), MainAfter && MainAfter->Feeders.Num() == 1 && Tank->GetInstalledFeederModel() == Equipment.CompactFeeder.Get());
		}
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentWearWorldTest, "Aquaria.World.EquipmentWear", AquariaTest::Flags)

bool FAquariaEquipmentWearWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// The setup's heater (the 200 W test heater) wears out in 2 h switched on, so it fails here.
	const FContent Content;
	const AquariaTest::FTestEquipment& Equipment = Content.Scape.Equipment;
	Equipment.Large->Spec.LifeHours = 2.0;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	const FGuid FilterId = AquariaTankSetup::MakeFilterId(TankId);
	const FGuid HeaterId = AquariaTankSetup::MakeHeaterId(TankId);
	const FGuid LightId = AquariaTankSetup::MakeLightId(TankId);
	auto HeaterOf = [&]() { const FAquariaTankState* S = Simulation->FindTank(TankId); return S && S->Heaters.Num() == 1 ? S->Heaters[0] : FAquariaHeaterState(); };
	if (const FAquariaTankState* State = Simulation->FindTank(TankId); TestNotNull(TEXT("The tank is registered"), State))
	{
		TestTrue(TEXT("Each part has its model's life, as new"), State->Filters.Num() == 1 && State->Filters[0].PumpLifeHours == 2160.0 && State->Filters[0].PumpCondition == 1.0
			&& State->Heaters.Num() == 1 && State->Heaters[0].LifeHours == 2.0 && State->Heaters[0].Condition == 1.0 && State->Heaters[0].bPowered
			&& State->AirPumps.Num() == 1 && State->AirPumps[0].LifeHours == 1440.0 && State->Feeders.Num() == 1 && State->Feeders[0].LifeFeedings == 120
			&& !State->bLivesFromModels);
	}

	// Through the HUD.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	Hud->OpenPanel(EAquariaHudPanel::Equipment);
	TestFalse(TEXT("A part as new is not serviced"), Hud->ServiceEquipment(FilterId));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test canister is as new: there is nothing to service yet.")));
	TestFalse(TEXT("A light does not wear"), Hud->ServiceEquipment(LightId));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().Contains(TEXT("does not wear: there is nothing to service.")));
	TestFalse(TEXT("Equipment the tank does not have is refused"), Hud->ServiceEquipment(FGuid(1, 2, 3, 4)));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().Contains(TEXT("That equipment is not in the aquarium in view.")));

	// Switched on, the heater wears: past the service point it says so, then it fails.
	Simulation->RunSteps(100); // 1 h 40 min of its 2 h
	TestTrue(TEXT("The heater is worn"), HeaterOf().Condition > 0.0 && HeaterOf().Condition < AquariaWear::ServiceSoonCondition);
	TestTrue(FString::Printf(TEXT("The HUD says to replace it soon (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 200 W is wearing out: replace it soon (Equipment panel)")));
	{
		const FAquariaEquipmentView& Panel = Hud->GetHudState().Equipment;
		TestTrue(TEXT("...and its card shows the wear"), Panel.Heaters.Num() == 1 && Panel.Heaters[0].Wear.Band == EAquariaWaterBand::Caution && Panel.Heaters[0].Wear.bCanService);
	}
	Simulation->RunSteps(20); // its 2 h are used up
	TestTrue(TEXT("The heater has failed"), HeaterOf().HasFailed() && HeaterOf().bPowered);
	TestTrue(FString::Printf(TEXT("The HUD says so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 200 W has failed: its thermostat wore out, so it no longer heats.")));
	Simulation->RunSteps(10);
	TestFalse(TEXT("...and it does not heat"), HeaterOf().bHeating);
	{
		const FAquariaEquipmentView& Panel = Hud->GetHudState().Equipment;
		TestTrue(TEXT("The panel is a danger, the card saying it failed"), Panel.Band == EAquariaWaterBand::Danger && Panel.Heaters.Num() == 1
			&& Panel.Heaters[0].Status.ToString().Contains(TEXT("Failed: its thermostat wore out")));
	}
	TestTrue(TEXT("Replacing it works"), Hud->ServiceEquipment(HeaterId));
	TestTrue(FString::Printf(TEXT("...and says so (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 200 W replaced with a new one, set the same: it heats again.")));
	TestTrue(TEXT("...as new, set and switched as it was"), HeaterOf().Condition == 1.0 && HeaterOf().SetpointC == 25.0 && HeaterOf().bPowered && HeaterOf().LifeHours == 2.0);
	TestFalse(TEXT("...and not again while as new"), Hud->ServiceEquipment(HeaterId));
	// A failed heater the player switched off: replaced, it says to switch it on, as off it does nothing.
	Simulation->RunSteps(120);
	TestTrue(TEXT("The new heater fails in its turn"), HeaterOf().HasFailed());
	Simulation->SetHeaterPowered(TankId, HeaterId, false);
	TestTrue(TEXT("Replacing it while it is switched off works"), Hud->ServiceEquipment(HeaterId));
	TestTrue(FString::Printf(TEXT("...and says to switch it on (%s)"), *Feedback()),
		Feedback().Contains(TEXT("Test heater 200 W replaced with a new one, set the same. It is switched off: switch it on to heat.")));
	Simulation->SetHeaterPowered(TankId, HeaterId, true);

	// A save from before wear (version 11): every part loads as new, with its model's life.
	Simulation->RunSteps(30);
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	const FString Path = FAquariaSaveStorage(Directory).GetSlotPath(Slot);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (TestTrue(TEXT("The save can be read back"), FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
	{
		Root->SetNumberField(TEXT("schema_version"), 11);
		for (const TSharedPtr<FJsonValue>& TankValue : Root->GetArrayField(TEXT("tanks")))
		{
			FJsonObject& Saved11 = *TankValue->AsObject();
			Saved11.RemoveField(TEXT("lives_from_models"));
			for (const TSharedPtr<FJsonValue>& Filter : Saved11.GetArrayField(TEXT("filters")))
			{
				Filter->AsObject()->RemoveField(TEXT("pump_life_hours"));
			}
			for (const TCHAR* List : { TEXT("heaters"), TEXT("air_pumps"), TEXT("feeders") })
			{
				for (const TSharedPtr<FJsonValue>& Part : Saved11.GetArrayField(List))
				{
					Part->AsObject()->RemoveField(TEXT("life_hours"));
					Part->AsObject()->RemoveField(TEXT("life_feedings"));
					Part->AsObject()->RemoveField(TEXT("condition"));
				}
			}
		}
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		FFileHelper::SaveStringToFile(Out, *Path);
	}
	TestTrue(TEXT("The heater was worn when saved"), HeaterOf().Condition < 1.0);
	FAquariaLoadResult Old;
	TestTrue(TEXT("A version 11 save loads"), Saves->LoadGame(Slot, Old));
	TestTrue(TEXT("...upgraded"), ContainsText(Old.Notes, TEXT("from version 11 to 12")));
	if (const FAquariaTankState* After = Simulation->FindTank(TankId); TestNotNull(TEXT("The tank is still registered"), After))
	{
		TestTrue(TEXT("...each part as new, with its model's life, and the tank no longer waits for them"), !After->bLivesFromModels
			&& After->Filters.Num() == 1 && After->Filters[0].PumpLifeHours == 2160.0
			&& After->Heaters.Num() == 1 && After->Heaters[0].LifeHours == 2.0 && After->Heaters[0].Condition == 1.0
			&& After->AirPumps.Num() == 1 && After->AirPumps[0].LifeHours == 1440.0 && After->AirPumps[0].Condition == 1.0
			&& After->Feeders.Num() == 1 && After->Feeders[0].LifeFeedings == 120 && After->Feeders[0].Condition == 1.0);
		TestTrue(TEXT("...the filter's pump keeping the wear version 11 saved"), After->Filters[0].PumpCondition < 1.0);
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterTypesWorldTest, "Aquaria.World.FilterTypes", AquariaTest::Flags)

bool FAquariaFilterTypesWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// The test canister, and the catalog's filters (M14): it, one of each other type, and an
	// internal filter too tall for the slice tank's 42 cm of water.
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::HangOnBack);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> TooTall = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	TooTall->Spec.ModelId = TEXT("filter.test_too_tall");
	TooTall->DisplayName = FText::FromString(TEXT("Tall internal filter"));
	TooTall->FootprintCm = FVector(7.0, 9.0, 45.0);
	Scape.Equipment.Catalog->Filters = { Content.Filter.Get(), Internal.Get(), HangOnBack.Get(), SpongeFilter.Get(), TooTall.Get() };
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	TestEqual(FString::Printf(TEXT("A catalog that offers the starting filter gives no warning (%s)"), *FString::Join(Tank->GetConfigurationWarnings(), TEXT(" | "))),
		Tank->GetConfigurationWarnings().Num(), 0);
	const FGuid TankId = Tank->GetActiveTankId();
	const FGuid FilterId = AquariaTankSetup::MakeFilterId(TankId);
	auto FilterOf = [&]() { const FAquariaTankState* S = Simulation->FindTank(TankId); return S && S->Filters.Num() == 1 ? S->Filters[0] : FAquariaFilterState(); };
	auto Swims = [&](const FAquariaSwimObstacle& Expected)
	{
		return Tank->GetFishSchool()->GetSchool().GetObstacles().ContainsByPredicate([&Expected](const FAquariaSwimObstacle& O)
		{
			return O.PointA.Equals(Expected.PointA, 1e-9) && O.PointB.Equals(Expected.PointB, 1e-9) && O.RadiusCm == Expected.RadiusCm;
		});
	};
	// The installed model is drawn part for part, and fish swim around all of it.
	auto DrawnAndSwumAround = [&](const UAquariaFilterModelDefinition* Expected)
	{
		const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Tank->Setup.Geometry, Expected);
		return Tank->GetInstalledFilterModel() == Expected && Tank->CountDrawnParts(EAquariaEquipmentDrawing::Filter) == Layout.Parts.Num()
			&& !Layout.Obstacles.IsEmpty() && !Layout.Obstacles.ContainsByPredicate([&Swims](const FAquariaSwimObstacle& O) { return !Swims(O); });
	};
	const FAquariaFilterLayout CanisterLayout = UAquariaFilterComponent::ComputeLayout(Tank->Setup.Geometry, Content.Filter.Get());
	const FAquariaSwimObstacle StoneObstacle = AquariaAirPumpLayout::Compute(Tank->Setup.Geometry, Scape.Equipment.MediumAirPump.Get()).Obstacles[0];

	TestTrue(TEXT("The canister is installed, drawn and swum around"), FilterOf().FilterId == FilterId && DrawnAndSwumAround(Content.Filter.Get()));
	TestTrue(TEXT("...and fish swim around the air stone"), Swims(StoneObstacle) && !Tank->GetAirPumpLayout().bDrivesFilter);

	// Refusals: a filter not offered, and one too tall for the water.
	FText Reason;
	TestFalse(TEXT("A filter the catalog does not offer is refused"), Tank->ReplaceFilter(TEXT("filter.nowhere"), Reason));
	TestEqual(TEXT("...saying so"), Reason.ToString(), FString(TEXT("That filter is not offered for this tank.")));
	TestFalse(TEXT("A filter too tall for the water does not fit"), Tank->CanFitFilter(*TooTall, Reason));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Reason.ToString()), Reason.ToString() == TEXT("Tall internal filter needs 49 cm of water above the substrate; the tank has 42 cm."));
	TestFalse(TEXT("...and is not swapped in"), Tank->ReplaceFilter(TooTall->GetModelId(), Reason));
	TestTrue(TEXT("The other three fit"), Tank->CanFitFilter(*Internal, Reason) && Tank->CanFitFilter(*HangOnBack, Reason) && Tank->CanFitFilter(*SpongeFilter, Reason));

	// The sponge filter swapped in: same filter id, its own media, drawn and swum around; the
	// canister's pipes leave the fish's way, and the air pump now drives it (no stone).
	TestTrue(TEXT("The sponge filter is swapped in"), Tank->ReplaceFilter(SpongeFilter->GetModelId(), Reason));
	FAquariaFilterState Filter = FilterOf();
	TestTrue(TEXT("...keeping the filter's id, with the new model's media"), Filter.FilterId == FilterId && Filter.ModelId == SpongeFilter->GetModelId() && Filter.IsAirDriven()
		&& Filter.MediaSlots.Num() == 1);
	TestTrue(TEXT("...drawn and swum around"), DrawnAndSwumAround(SpongeFilter.Get()));
	TestFalse(TEXT("...the canister's pipes are gone from the fish's way"), Swims(CanisterLayout.Obstacles[1]));
	const FAquariaAirPumpLayout Driving = Tank->GetAirPumpLayout();
	TestTrue(TEXT("The air pump drives it: its airline goes into the lift tube, and there is no stone"), Driving.bDrivesFilter && Driving.Obstacles.IsEmpty() && !Swims(StoneObstacle)
		&& Tank->CountDrawnParts(EAquariaEquipmentDrawing::AirPump) == Driving.Parts.Num());
	TestTrue(TEXT("With the pump off, it does not flow"), Filter.DrivingAirLph == 0.0 && Filter.CurrentFlowLph == 0.0);
	Simulation->SetAirPumpMode(TankId, AquariaTankSetup::MakeAirPumpId(TankId), EAquariaAirPumpMode::Always);
	Filter = FilterOf();
	TestTrue(FString::Printf(TEXT("With the pump running, its air lifts water through it (%.0f L/h)"), Filter.CurrentFlowLph), Filter.DrivingAirLph == 150.0 && Filter.CurrentFlowLph > 0.0);
	Simulation->RunSteps(30);
	TestTrue(TEXT("...and keeps flowing as the tank runs"), FilterOf().CurrentFlowLph > 0.0);

	// Grass where the canister's return would stand (back left) is fine beside the sponge filter,
	// but then the canister cannot go back until it is moved.
	{
		const FAquariaScapeItemState Grass = Scape.MakeItem(*Scape.Grass, 17.0, -52.0, 1.4);
		FAquariaScapeCheck Check;
		const bool bPlaced = Tank->PlaceScapeItem(Grass, Check);
		TestTrue(FString::Printf(TEXT("Grass can stand at the back left beside the sponge filter (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
		TestFalse(TEXT("...where the canister's return would go"), Tank->CanFitFilter(*Content.Filter, Reason));
		TestTrue(FString::Printf(TEXT("...saying which item, and where (%s)"), *Reason.ToString()), Reason.ToString().Contains(TEXT("stands where Test canister would go (back left). Move it first.")));
		TestFalse(TEXT("...and the canister is not swapped in"), Tank->ReplaceFilter(Content.Filter->GetModelId(), Reason));
		TestTrue(TEXT("The grass is removed"), !bPlaced || Tank->RemoveScapeItem(Grass.ItemId));
		TestTrue(TEXT("...and the canister fits again"), Tank->CanFitFilter(*Content.Filter, Reason));
	}

	// Grass where the air stone would stand is fine beside the sponge filter (the pump feeds no
	// stone), but a filter without an air lift would give the pump its stone back: not until the
	// grass is moved.
	{
		const FAquariaScapeItemState Grass = Scape.MakeItem(*Scape.Grass, 17.0, 0.5 * (StoneObstacle.PointA.Y + StoneObstacle.PointB.Y), 1.4);
		FAquariaScapeCheck Check;
		const bool bPlaced = Tank->PlaceScapeItem(Grass, Check);
		TestTrue(FString::Printf(TEXT("Grass can stand where the air stone would go, beside the sponge filter (%s)"), *FText::Join(FText::FromString(TEXT(" ")), Check.Reasons).ToString()), bPlaced);
		TestFalse(TEXT("...but then a filter without an air lift does not fit"), Tank->CanFitFilter(*Internal, Reason));
		TestTrue(FString::Printf(TEXT("...saying the stone would come back, and that the grass is in its way (%s)"), *Reason.ToString()),
			Reason.ToString().Contains(TEXT("has no air lift, so")) && Reason.ToString().Contains(TEXT("would feed its air stone again"))
			&& Reason.ToString().Contains(TEXT("stands where the stone goes (back glass, right of the middle). Move it first.")));
		TestTrue(TEXT("...while an air-driven filter still fits"), Tank->CanFitFilter(*SpongeFilter, Reason));
		TestTrue(TEXT("The grass is removed"), !bPlaced || Tank->RemoveScapeItem(Grass.ItemId));
		TestTrue(TEXT("...and the internal filter fits again"), Tank->CanFitFilter(*Internal, Reason));
	}

	// Through the HUD.
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Hud->OpenPanel(EAquariaHudPanel::Filtration);
	const FAquariaFiltrationView* Panel = &Hud->GetHudState().Filtration;
	if (TestEqual(TEXT("The filtration panel shows the filter"), Panel->Filters.Num(), 1))
	{
		const FAquariaFilterView& Card = Panel->Filters[0];
		TestTrue(FString::Printf(TEXT("...the sponge filter, driven by the air (%s)"), *Card.Drive.ToString()), Card.Title.ToString() == TEXT("Test sponge filter") && Card.Drive.ToString().Contains(TEXT("150 L/h of air")));
		const FAquariaFilterSwapView* Tall = Card.Swaps.FindByPredicate([&TooTall](const FAquariaFilterSwapView& S) { return S.ModelId == TooTall->GetModelId(); });
		TestTrue(TEXT("...offering the four others"), Card.Swaps.Num() == 4);
		TestTrue(TEXT("...greying out the one too tall, saying why"), Tall && !Tall->bFits && Tall->Consequence.ToString().Contains(TEXT("needs 49 cm of water")));
	}
	// The air pump's modes, through the HUD, say what they do to the sponge filter it drives.
	const FGuid PumpId = AquariaTankSetup::MakeAirPumpId(TankId);
	TestTrue(TEXT("Night-only air is set through the HUD"), Hud->SetAirPumpMode(PumpId, EAquariaAirPumpMode::LightsOff));
	TestTrue(FString::Printf(TEXT("...which says the sponge filter stops by day (%s)"), *Hud->GetHudState().Feedback.ToString()),
		Hud->GetHudState().Feedback.ToString().Contains(TEXT("the sponge filter it drives stops by day, and its bacteria starve without flow")));
	TestTrue(TEXT("Air all the time again"), Hud->SetAirPumpMode(PumpId, EAquariaAirPumpMode::Always));
	TestTrue(FString::Printf(TEXT("...which says the sponge filter flows day and night (%s)"), *Hud->GetHudState().Feedback.ToString()),
		Hud->GetHudState().Feedback.ToString().Contains(TEXT("the sponge filter it drives flows day and night")));
	TestTrue(TEXT("The hang-on-back is swapped in through the HUD"), Hud->ReplaceFilter(FilterId, HangOnBack->GetModelId()) && FilterOf().ModelId == HangOnBack->GetModelId());
	TestTrue(FString::Printf(TEXT("...which says what was swapped (%s)"), *Hud->GetHudState().Feedback.ToString()),
		Hud->GetHudState().Feedback.ToString().StartsWith(TEXT("The test sponge filter was swapped for the test hang-on-back filter, with new media.")));
	TestTrue(TEXT("...drawn and swum around"), DrawnAndSwumAround(HangOnBack.Get()));
	TestTrue(TEXT("...and the air pump feeds its stone again"), !Tank->GetAirPumpLayout().bDrivesFilter && Swims(StoneObstacle));
	TestFalse(TEXT("The same filter again is refused"), Hud->ReplaceFilter(FilterId, HangOnBack->GetModelId()));
	TestFalse(TEXT("A filter not in the tank is refused"), Hud->ReplaceFilter(FGuid(1, 2, 3, 4), Internal->GetModelId()));
	TestFalse(TEXT("A model the catalog does not offer is refused"), Hud->ReplaceFilter(FilterId, TEXT("filter.nowhere")));
	TestFalse(TEXT("A model that does not fit is refused"), Hud->ReplaceFilter(FilterId, TooTall->GetModelId()));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("needs 49 cm of water")));

	// Save and load: the swapped model comes back, and is drawn.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The tank is saved"), Saves->SaveGame(Slot, Saved));
	TestTrue(TEXT("The canister is swapped back in"), Tank->ReplaceFilter(Content.Filter->GetModelId(), Reason) && DrawnAndSwumAround(Content.Filter.Get()));
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	TestTrue(TEXT("The hang-on-back is back"), FilterOf().FilterId == FilterId && FilterOf().ModelId == HangOnBack->GetModelId());
	TestTrue(TEXT("...and drawn and swum around"), DrawnAndSwumAround(HangOnBack.Get()));
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEconomyWorldTest, "Aquaria.World.Economy", AquariaTest::Flags)

bool FAquariaEconomyWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	TestEqual(TEXT("A new game starts with the starting coins"), Simulation->GetEconomy().Funds, AquariaEconomy::StartingFunds);
	TestEqual(TEXT("...and reputation"), Simulation->GetEconomy().Reputation, AquariaEconomy::StartingReputation);

	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	Hud->OpenPanel(EAquariaHudPanel::Finance);

	// The first day ends at midnight, 15 h after the game starts at 09:00.
	const int32 StepsToMidnight = FMath::RoundToInt32(AquariaUnits::DayEndSeconds(1) / Simulation->GetClock().StepSeconds);
	Simulation->RunSteps(StepsToMidnight - 1);
	TestEqual(TEXT("Nothing is paid before midnight"), Simulation->GetEconomy().History.Num(), 0);
	Hud->RefreshNow();
	{
		const FAquariaFinanceView& Panel = Hud->GetHudState().Finance;
		TestTrue(TEXT("The finance panel shows today's care so far"), Panel.bHasTank && Panel.Band != EAquariaWaterBand::Unknown && Panel.Earned.ToString().Contains(TEXT("Today so far is worth")));
	}
	Simulation->RunSteps(1);
	const FAquariaEconomyState& Economy = Simulation->GetEconomy();
	if (!TestEqual(TEXT("The day is paid at midnight"), Economy.History.Num(), 1))
	{
		World.End(*this);
		return false;
	}
	const FAquariaCareDay Paid = Economy.History[0];
	TestTrue(TEXT("For this tank's first day"), Paid.TankId == TankId && Paid.Day == 1);
	TestTrue(TEXT("A stocked tank earns"), Paid.Income > 0.0);
	TestEqual(TEXT("Into the funds"), Economy.Funds, AquariaEconomy::StartingFunds + Paid.Income);
	TestTrue(FString::Printf(TEXT("The HUD says what the day paid (%s)"), *Feedback()), Feedback().Contains(FString::Printf(TEXT("Day 1 is over: the tank earned %d coins"), FMath::RoundToInt32(Paid.Income))));
	{
		const FAquariaFinanceView& Panel = Hud->GetHudState().Finance;
		TestEqual(TEXT("The panel shows the new funds"), Panel.FundsCoins, static_cast<int64>(Economy.Funds));
		TestTrue(TEXT("...and the day"), Panel.Days.Num() == 1 && Panel.Days[0].Label.ToString() == TEXT("Day 1"));
		TestEqual(TEXT("...and today is day 2"), Panel.TodayTitle.ToString(), FString(TEXT("Today (day 2) so far")));
	}

	// Saved and loaded: the coins, the reputation, the records and the day's tally come back.
	Simulation->RunSteps(60);
	const FAquariaEconomyState SavedEconomy = Economy;
	const FAquariaCareTally SavedTally = Simulation->FindTank(TankId)->Care;
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The game is saved"), Saves->SaveGame(Slot, Saved));
	Simulation->RunSteps(StepsToMidnight + 24 * 60);
	TestTrue(TEXT("Another day is paid"), Simulation->GetEconomy().History.Num() == 2);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	const FAquariaEconomyState& Restored = Simulation->GetEconomy();
	TestEqual(TEXT("The funds come back"), Restored.Funds, SavedEconomy.Funds);
	TestEqual(TEXT("...the reputation"), Restored.Reputation, SavedEconomy.Reputation);
	TestTrue(TEXT("...the record"), Restored.History.Num() == 1 && Restored.Transactions.Num() == SavedEconomy.Transactions.Num()
		&& Restored.Transactions.Last().Label == SavedEconomy.Transactions.Last().Label);
	if (const FAquariaTankState* After = Simulation->FindTank(TankId); TestNotNull(TEXT("The tank is registered"), After))
	{
		TestTrue(TEXT("...and the day's tally"), After->Care.Day == SavedTally.Day && After->Care.SampledSeconds == SavedTally.SampledSeconds
			&& After->Care.WaterScoreSeconds == SavedTally.WaterScoreSeconds && After->Care.FishScoreSeconds == SavedTally.FishScoreSeconds);
	}
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSpendingWorldTest, "Aquaria.World.Spending", AquariaTest::Flags)

bool FAquariaSpendingWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	if (!TestNotNull(TEXT("The game world has the simulation"), Simulation))
	{
		World.End(*this);
		return false;
	}

	// Prices (M18) on the test content. The setup's 200 W heater is free to buy, costs 40 to replace
	// and wears out in 2 h; the 300 W costs 50, the 100 W 30; food 0.4 coins a gram, buffer 3 a dose.
	const FContent Content;
	const AquariaTest::FTestEquipment& Equipment = Content.Scape.Equipment;
	Equipment.Long->PriceCoins = 50;
	Equipment.Medium->PriceCoins = 30;
	Equipment.Large->ServiceCoins = 40;
	Equipment.Large->Spec.LifeHours = 2.0;
	Equipment.Catalog->FoodCoinsPerGram = 0.4;
	Equipment.Catalog->BufferDoseCoins = 3;
	Content.Scape.Media.Sponge->PriceCoins = 6;
	Content.Scape.Media.Floss->PriceCoins = 3;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	const FGuid HeaterId = AquariaTankSetup::MakeHeaterId(TankId);
	const FGuid FilterId = AquariaTankSetup::MakeFilterId(TankId);
	const FGuid FeederId = AquariaTankSetup::MakeFeederId(TankId);

	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	auto Funds = [&]() { return Simulation->GetEconomy().Funds; };
	auto Records = [&]() { return Simulation->GetEconomy().Transactions.Num(); };
	auto LastRecord = [&]() { return Simulation->GetEconomy().Transactions.IsEmpty() ? FAquariaTransaction() : Simulation->GetEconomy().Transactions.Last(); };
	auto TankState = [&]() { return Simulation->FindTank(TankId); };
	auto HeaterModel = [&]() { const FAquariaTankState* S = TankState(); return S && S->Heaters.Num() == 1 ? S->Heaters[0].ModelId : FName(); };
	Hud->OpenPanel(EAquariaHudPanel::Equipment);
	TestEqual(TEXT("A new game's funds"), Funds(), AquariaEconomy::StartingFunds);

	// A swap is paid for at the new model's full price, on the record as a purchase.
	TestTrue(TEXT("A heater the funds cover is swapped in"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_300w")) && HeaterModel() == FName(TEXT("heater.test_300w")));
	TestEqual(TEXT("...and paid for"), Funds(), AquariaEconomy::StartingFunds - 50.0);
	TestTrue(FString::Printf(TEXT("...on the record (%s)"), *LastRecord().Label), Records() == 1 && LastRecord().Kind == EAquariaTransactionKind::Purchase && LastRecord().Amount == -50.0
		&& LastRecord().Label == TEXT("Test heater 300 W") && LastRecord().TankId == TankId && LastRecord().Day == 1);
	TestTrue(FString::Printf(TEXT("...and the HUD says what was paid (%s)"), *Feedback()), Feedback().EndsWith(TEXT("Paid 50 coins.")));
	TestTrue(TEXT("A free model is swapped in for nothing, with nothing recorded"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_200w")) && Funds() == 450.0 && Records() == 1
		&& !Feedback().Contains(TEXT("Paid")));

	// A worn-out heater's replacement is a paid service.
	Simulation->RunSteps(130);
	TestTrue(TEXT("The 200 W heater has failed"), TankState() && TankState()->Heaters[0].HasFailed());
	TestTrue(TEXT("Replacing it is paid for"), Hud->ServiceEquipment(HeaterId) && Funds() == 410.0 && TankState()->Heaters[0].Condition == 1.0);
	TestTrue(FString::Printf(TEXT("...as a service (%s)"), *LastRecord().Label), LastRecord().Kind == EAquariaTransactionKind::Service && LastRecord().Amount == -40.0
		&& LastRecord().Label == TEXT("Service: Test heater 200 W"));
	TestTrue(FString::Printf(TEXT("...said (%s)"), *Feedback()), Feedback().Contains(TEXT("replaced with a new one")) && Feedback().EndsWith(TEXT("Paid 40 coins.")));

	// Supplies: a dose of buffer and the food a refill adds.
	TestTrue(TEXT("A dose of buffer costs 3 coins"), Hud->AddBuffer() && Funds() == 407.0 && LastRecord().Kind == EAquariaTransactionKind::Supplies && LastRecord().Label == TEXT("Buffer dose"));
	Simulation->SetFeederPowered(TankId, FeederId, true);
	for (int32 Chunk = 0; Chunk < 70 && TankState() && TankState()->Feeders[0].FoodInHopperMg >= TankState()->Feeders[0].HopperCapacityMg; ++Chunk)
	{
		Simulation->RunSteps(10);
	}
	const FAquariaFeederState Feeder = TankState() ? TankState()->Feeders[0] : FAquariaFeederState();
	const double MissingMg = Feeder.HopperCapacityMg - Feeder.FoodInHopperMg;
	if (TestTrue(TEXT("The feeder has fed from its hopper"), MissingMg > 0.0))
	{
		const double Food = Equipment.Catalog->GetRefillCoins(MissingMg);
		const double Before = Funds();
		TestEqual(TEXT("Food at 0.4 coins a gram, rounded up to whole coins"), Food, FMath::CeilToDouble(MissingMg / 1000.0 * 0.4 - 1e-9));
		TestTrue(FString::Printf(TEXT("A refill pays for the food it adds (%.0f mg, %.0f coins)"), MissingMg, Food), Hud->RefillFeeder(FeederId) && Funds() == Before - Food
			&& LastRecord().Kind == EAquariaTransactionKind::Supplies && LastRecord().Label == TEXT("Feeder food") && LastRecord().Amount == -Food);
		TestTrue(TEXT("...and fills it"), TankState()->Feeders[0].FoodInHopperMg == Feeder.HopperCapacityMg);
	}

	// Fresh media are paid for; rinsing is free.
	const FGuid SpongeSlot = TankState()->Filters[0].MediaSlots[0].SlotId;
	TestEqual(TEXT("The first slot holds the sponge"), TankState()->Filters[0].MediaSlots[0].MediaId, Content.Scape.Media.Sponge->Spec.MediaId);
	double Before = Funds();
	int32 RecordsBefore = Records();
	TestTrue(TEXT("Rinsing the sponge is free"), Hud->CleanMedia(FilterId, SpongeSlot, EAquariaMediaCleaning::GentleRinseInTankWater) && Funds() == Before && Records() == RecordsBefore);
	TestTrue(FString::Printf(TEXT("A fresh sponge costs 6 coins (%s)"), *Feedback()), Hud->CleanMedia(FilterId, SpongeSlot, EAquariaMediaCleaning::Replace) && Funds() == Before - 6.0
		&& LastRecord().Kind == EAquariaTransactionKind::Purchase && LastRecord().Label == TEXT("sponge") && Feedback().EndsWith(TEXT("Paid 6 coins.")));
	TestTrue(TEXT("Floss in its place costs 3"), Hud->ReplaceMedia(FilterId, SpongeSlot, TEXT("media.floss")) && Funds() == Before - 9.0 && LastRecord().Label == TEXT("floss"));

	// Short of coins: what costs more than the funds is refused, and nothing changes.
	TestTrue(TEXT("Spending down to 10 coins"), Simulation->Buy(AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, FText::FromString(TEXT("Test spend")), Funds() - 10.0, TankId),
		[]() { return true; }) == EAquariaPurchaseResult::Done && Funds() == 10.0);
	RecordsBefore = Records();
	TestFalse(TEXT("A heater the funds do not cover is refused"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_100w")));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 100 W costs 30 coins: you have 10 coins.")));
	TestTrue(TEXT("...and nothing changes"), HeaterModel() == FName(TEXT("heater.test_200w")) && Funds() == 10.0 && Records() == RecordsBefore);
	FText Reason;
	TestFalse(TEXT("The tank refuses it too"), Tank->ReplaceHeater(TEXT("heater.test_100w"), Reason));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Reason.ToString()), Reason.ToString().Contains(TEXT("costs 30 coins: you have 10 coins.")));
	{
		Hud->RefreshNow();
		const FAquariaEquipmentView& Panel = Hud->GetHudState().Equipment;
		const FAquariaHeaterSwapView* Dear = Panel.Heaters.IsEmpty() ? nullptr : Panel.Heaters[0].Swaps.FindByPredicate([](const FAquariaHeaterSwapView& Swap) { return Swap.ModelId == FName(TEXT("heater.test_100w")); });
		const FAquariaHeaterSwapView* Free = Panel.Heaters.IsEmpty() ? nullptr : Panel.Heaters[0].Swaps.FindByPredicate([](const FAquariaHeaterSwapView& Swap) { return Swap.ModelId == FName(TEXT("heater.test_50w")); });
		TestTrue(TEXT("The panel greys out what the funds do not cover, and offers what is free"), Dear && !Dear->Price.bAffordable && Dear->Label.ToString().Contains(TEXT("(30 coins)"))
			&& Free && Free->Price.bAffordable);
	}
	Simulation->RunSteps(130);
	TestTrue(TEXT("The new heater fails in its turn"), TankState() && TankState()->Heaters[0].HasFailed());
	TestFalse(TEXT("Its replacement is refused"), Hud->ServiceEquipment(HeaterId));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 200 W's service costs 40 coins: you have 10 coins.")));
	TestTrue(TEXT("...and it stays failed"), TankState()->Heaters[0].HasFailed() && Funds() == 10.0 && Records() == RecordsBefore);
	TestTrue(TEXT("Spending down to 2 coins"), Simulation->Buy(AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, FText::FromString(TEXT("Test spend")), 8.0, TankId),
		[]() { return true; }) == EAquariaPurchaseResult::Done && Funds() == 2.0);
	RecordsBefore = Records();
	const double KhBefore = TankState()->Water.GetKhDkh();
	TestFalse(TEXT("A dose of buffer is refused"), Hud->AddBuffer());
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("A dose of buffer costs 3 coins: you have 2 coins.")));
	TestTrue(TEXT("...and the water is unchanged"), TankState()->Water.GetKhDkh() == KhBefore);
	for (int32 Dose = 0; Dose < 100 && TankState()->Water.GetKhDkh() < AquariaCarbonate::MaxBufferedKhDkh; ++Dose)
	{
		Simulation->AddBuffer(TankId); // the subsystem's own call is free: up to the limit
	}
	TestFalse(TEXT("At the KH limit buffer is refused"), Hud->AddBuffer());
	TestTrue(FString::Printf(TEXT("...saying a dose would add nothing, not its price (%s)"), *Feedback()), Feedback().Contains(TEXT("as high as dosing takes it")) && !Feedback().Contains(TEXT("coins")));
	TestFalse(TEXT("Fresh floss is refused"), Hud->CleanMedia(FilterId, SpongeSlot, EAquariaMediaCleaning::Replace));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("Fresh floss costs 3 coins: you have 2 coins.")));

	// Free actions stay free with no coins to spare.
	TestTrue(TEXT("A water change is free"), Hud->ChangeWater(0.25));
	TestTrue(TEXT("Rinsing is free"), Hud->CleanMedia(FilterId, SpongeSlot, EAquariaMediaCleaning::GentleRinseInTankWater));
	TestTrue(TEXT("A free heater is swapped in"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_50w")));
	TestTrue(TEXT("...and none of them took a coin"), Funds() == 2.0 && Records() == RecordsBefore);

	// A service is priced from the model the panel shows, also when it is the setup's starting model
	// and the catalog does not offer it (after the review): the panel and the charge agree.
	Equipment.CompactFeeder->ServiceCoins = 5;
	Equipment.Catalog->Equipment.Remove(Equipment.CompactFeeder.Get());
	TestEqual(TEXT("The starting feeder's service price, outside the catalog"), Tank->GetServiceCoins(FeederId), 5);
	Hud->RefreshNow();
	TestTrue(TEXT("...is the price its card shows"), Hud->GetHudState().Equipment.Feeders.Num() == 1 && Hud->GetHudState().Equipment.Feeders[0].Wear.ServicePrice.Coins == 5.0);
	TestEqual(TEXT("A part the tank does not have costs nothing"), Tank->GetServiceCoins(FGuid(1, 2, 3, 4)), 0);
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// M19: objectives. The tank sends its catalog's objectives to the simulation; they complete in
// the steps, pay their rewards once, show in the Goals panel and come back from a save.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesWorldTest, "Aquaria.World.Objectives", AquariaTest::Flags)

bool FAquariaObjectivesWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;

	// Three goals: one met from the start (the starting reputation), one at the first midnight and
	// one that opens after it.
	FAquariaObjectiveSpec Known;
	Known.ObjectiveId = TEXT("objective.test.known");
	Known.Kind = EAquariaObjectiveKind::Reputation;
	Known.MinReputation = AquariaEconomy::StartingReputation;
	Known.RewardCoins = 25;
	Known.RewardReputation = 1.0;
	Known.RewardLabel = TEXT("Goal: A known keeper");
	FAquariaObjectiveSpec FirstDay;
	FirstDay.ObjectiveId = TEXT("objective.test.first_day");
	FirstDay.Kind = EAquariaObjectiveKind::CareDays;
	FirstDay.Days = 1;
	FirstDay.RewardCoins = 40;
	FirstDay.RewardLabel = TEXT("Goal: A first day");
	FAquariaObjectiveSpec Week = FirstDay;
	Week.ObjectiveId = TEXT("objective.test.week");
	Week.Days = 7;
	Week.Requires = { FirstDay.ObjectiveId };
	Week.RewardCoins = 150;
	Week.RewardLabel = TEXT("Goal: A week");
	const TStrongObjectPtr<UAquariaObjectiveDefinition> Definitions[] = {
		AquariaTest::MakeObjective(Known, TEXT("A known keeper")), AquariaTest::MakeObjective(FirstDay, TEXT("A first day")), AquariaTest::MakeObjective(Week, TEXT("A week")) };
	const TStrongObjectPtr<UAquariaObjectiveCatalog> Catalog(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	for (const TStrongObjectPtr<UAquariaObjectiveDefinition>& Definition : Definitions)
	{
		Catalog->Objectives.Add(Definition.Get());
	}

	const FContent Content;
	const FTransform Transform(FVector(0.0, 0.0, 81.0));
	AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
	if (!TestNotNull(TEXT("The tank spawns"), Tank))
	{
		World.End(*this);
		return false;
	}
	Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
	Tank->Setup.ObjectiveCatalog = Catalog.Get();
	Tank->GetFilter()->FilterModel = Content.Filter.Get();
	Tank->FinishSpawning(Transform);
	if (!TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	TestTrue(TEXT("The tank sends its catalog's objectives to the simulation, in order"), Simulation->GetObjectives().Num() == 3
		&& Simulation->GetObjectives()[0].ObjectiveId == Known.ObjectiveId && Simulation->GetObjectives()[2].ObjectiveId == Week.ObjectiveId);
	TestTrue(TEXT("...and the subsystem keeps the catalog for their words, whichever tank is in view"), Simulation->GetObjectiveCatalog() == Catalog.Get());
	TestEqual(TEXT("Nothing is complete in a new game"), Simulation->GetProgression().Completed.Num(), 0);

	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	Hud->OpenPanel(EAquariaHudPanel::Goals);

	// A goal already met completes on the first step and pays once.
	Simulation->RunSteps(1);
	const FAquariaProgressionState& Progression = Simulation->GetProgression();
	const FAquariaEconomyState& Economy = Simulation->GetEconomy();
	if (!TestEqual(TEXT("A goal already met completes on the first step"), Progression.Completed.Num(), 1))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("...for this tank, on day 1"), Progression.Completed[0].ObjectiveId == Known.ObjectiveId && Progression.Completed[0].TankId == TankId && Progression.Completed[0].Day == 1);
	TestEqual(TEXT("Its coins are paid"), Economy.Funds, AquariaEconomy::StartingFunds + 25.0);
	TestEqual(TEXT("...and its reputation"), Economy.Reputation, AquariaEconomy::StartingReputation + 1.0);
	TestTrue(TEXT("...recorded as a reward under its label"), !Economy.Transactions.IsEmpty() && Economy.Transactions.Last().Kind == EAquariaTransactionKind::Reward
		&& Economy.Transactions.Last().Label == Known.RewardLabel && Economy.Transactions.Last().Amount == 25.0);
	TestTrue(FString::Printf(TEXT("The HUD says the goal is done (%s)"), *Feedback()), Feedback().Contains(TEXT("Goal done: A known keeper. You earned 25 coins and 1 reputation")));
	{
		const FAquariaObjectivesView& Goals = Hud->GetHudState().Objectives;
		TestTrue(TEXT("The Goals panel has the catalog and the tank"), Goals.bHasObjectives && Goals.bHasTank);
		TestEqual(TEXT("...counts one of three done"), Goals.Chip.ToString(), FString(TEXT("Goals 1/3")));
		TestTrue(TEXT("...the first day open"), Goals.Open.Num() == 1 && Goals.Open[0].ObjectiveId == FirstDay.ObjectiveId);
		TestTrue(TEXT("...the week waiting for it"), Goals.Locked.Num() == 1 && Goals.Locked[0].ObjectiveId == Week.ObjectiveId);
		TestTrue(TEXT("...and the known keeper done"), Goals.Completed.Num() == 1 && Goals.Completed[0].ObjectiveId == Known.ObjectiveId);
	}
	Simulation->RunSteps(1);
	TestEqual(TEXT("A completed goal does not pay again"), Economy.Funds, AquariaEconomy::StartingFunds + 25.0);

	// The first day completes when the day closes, at midnight; the week opens then.
	const int32 StepsToMidnight = FMath::RoundToInt32(AquariaUnits::DayEndSeconds(1) / Simulation->GetClock().StepSeconds);
	Simulation->RunSteps(StepsToMidnight - 3);
	TestEqual(TEXT("The first day is not done before midnight"), Progression.Completed.Num(), 1);
	Simulation->RunSteps(1);
	if (!TestEqual(TEXT("The first day is done at midnight"), Progression.Completed.Num(), 2) || !TestEqual(TEXT("...with the day paid"), Economy.History.Num(), 1))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("...the first day's goal"), Progression.Completed[1].ObjectiveId == FirstDay.ObjectiveId && Progression.Completed[1].TankId == TankId);
	TestEqual(TEXT("The funds hold both rewards and the day's income"), Economy.Funds, AquariaEconomy::StartingFunds + 25.0 + Economy.History[0].Income + 40.0, 1e-9);
	TestTrue(FString::Printf(TEXT("The HUD says the goal is done (%s)"), *Feedback()), Feedback().Contains(TEXT("Goal done: A first day")));
	{
		const FAquariaObjectivesView& Goals = Hud->GetHudState().Objectives;
		TestEqual(TEXT("The panel counts two of three done"), Goals.Chip.ToString(), FString(TEXT("Goals 2/3")));
		TestTrue(TEXT("...the week open now"), Goals.Open.Num() == 1 && Goals.Open[0].ObjectiveId == Week.ObjectiveId && Goals.Locked.IsEmpty());
		TestTrue(TEXT("...newest done first"), Goals.Completed.Num() == 2 && Goals.Completed[0].ObjectiveId == FirstDay.ObjectiveId);
	}

	// Saved and loaded: what is done, and the tank's streaks toward the rest, come back.
	Simulation->RunSteps(24 * 60);
	const FAquariaProgressionState SavedProgression = Progression;
	const TArray<FAquariaObjectiveStreak> SavedStreaks = Simulation->FindTank(TankId)->ObjectiveStreaks;
	const double SavedFunds = Economy.Funds;
	TestTrue(TEXT("The tank keeps a streak toward the week"), SavedStreaks.Num() == 1 && SavedStreaks[0].ObjectiveId == Week.ObjectiveId && SavedStreaks[0].DaysInRow >= 1);
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The game is saved"), Saves->SaveGame(Slot, Saved));
	Simulation->RunSteps(24 * 60);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(Slot, Loaded));
	const FAquariaProgressionState& Restored = Simulation->GetProgression();
	bool bSameCompleted = Restored.Completed.Num() == SavedProgression.Completed.Num();
	for (int32 Index = 0; bSameCompleted && Index < Restored.Completed.Num(); ++Index)
	{
		const FAquariaObjectiveCompletion& A = Restored.Completed[Index];
		const FAquariaObjectiveCompletion& B = SavedProgression.Completed[Index];
		bSameCompleted = A.ObjectiveId == B.ObjectiveId && A.TankId == B.TankId && A.SimSeconds == B.SimSeconds && A.Day == B.Day && A.RewardCoins == B.RewardCoins
			&& A.RewardReputation == B.RewardReputation;
	}
	TestTrue(TEXT("The completed goals come back"), bSameCompleted);
	if (const FAquariaTankState* After = Simulation->FindTank(TankId); TestNotNull(TEXT("The tank is registered"), After))
	{
		const TArray<FAquariaObjectiveStreak>& Streaks = After->ObjectiveStreaks;
		TestTrue(TEXT("...and the tank's streak"), Streaks.Num() == SavedStreaks.Num() && (Streaks.IsEmpty() || (Streaks[0].ObjectiveId == SavedStreaks[0].ObjectiveId
			&& Streaks[0].HeldSeconds == SavedStreaks[0].HeldSeconds && Streaks[0].DaysInRow == SavedStreaks[0].DaysInRow && Streaks[0].ClogFilterId == SavedStreaks[0].ClogFilterId)));
	}
	TestEqual(TEXT("The objectives stay set after a load"), Simulation->GetObjectives().Num(), 3);
	Simulation->RunSteps(1);
	TestTrue(TEXT("...and nothing completes again"), Simulation->GetProgression().Completed.Num() == 2 && Simulation->GetEconomy().Funds == SavedFunds);
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// M20: unlocks. Content asks for reputation or goals; the tank, the HUD and construction mode
// refuse what is locked, saying what unlocks it; the HUD says what a step unlocked, the Species
// panel lists the catalog, and a load is not news.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlocksWorldTest, "Aquaria.World.Unlocks", AquariaTest::Flags)

bool FAquariaUnlocksWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);

	// One goal, the first day, whose 20 reputation lifts a new game's 20 past 30.
	FAquariaObjectiveSpec FirstDay;
	FirstDay.ObjectiveId = TEXT("objective.test.first_day");
	FirstDay.Kind = EAquariaObjectiveKind::CareDays;
	FirstDay.Days = 1;
	FirstDay.RewardReputation = 20.0;
	FirstDay.RewardLabel = TEXT("Goal: A first day");
	const TStrongObjectPtr<UAquariaObjectiveDefinition> Goal = AquariaTest::MakeObjective(FirstDay, TEXT("A first day"));
	const TStrongObjectPtr<UAquariaObjectiveCatalog> Catalog(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Catalog->Objectives.Add(Goal.Get());

	// Locked content: the 300 W heater, floss and a rare fish at reputation 30; the carpet after the
	// first day; the sponge, the medium installed, at 90 (a fresh one of it is always sold).
	const FContent Content;
	const AquariaTest::FTestScape& Scape = Content.Scape;
	Scape.Equipment.Long->Unlock.MinReputation = 30.0;
	Scape.Media.Floss->Unlock.MinReputation = 30.0;
	Scape.Media.Sponge->Unlock.MinReputation = 90.0;
	Scape.Carpet->Unlock.RequiredObjectives = { FirstDay.ObjectiveId };
	// A setup that starts with locked content is allowed, with a warning for its designer.
	AddExpectedMessagePlain(TEXT("The tank starts with media.sponge, which a new game has not unlocked yet."), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Rare = AquariaTest::MakeSpecies(TEXT("species.test_rare"), 5.0, 2.0, 0.3, 0.7);
	Rare->CommonName = FText::FromString(TEXT("Rare fish"));
	Rare->Unlock.MinReputation = 30.0;
	const TStrongObjectPtr<UAquariaSpeciesCatalog> Species(NewObject<UAquariaSpeciesCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Species->Species = { Content.Small.Get(), Content.Large.Get(), Rare.Get() };

	const FTransform Transform(FVector(0.0, 0.0, 81.0));
	AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
	if (!TestNotNull(TEXT("The tank spawns"), Tank))
	{
		World.End(*this);
		return false;
	}
	Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
	Tank->Setup.ObjectiveCatalog = Catalog.Get();
	Tank->Setup.SpeciesCatalog = Species.Get();
	Tank->GetFilter()->FilterModel = Content.Filter.Get();
	Tank->FinishSpawning(Transform);
	if (!TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	TestTrue(FString::Printf(TEXT("The setup is sound: every goal an unlock needs is in the catalog (%s)"), *FString::Join(Tank->GetConfigurationErrors(), TEXT(" | "))),
		Tank->GetConfigurationErrors().IsEmpty());
	const FGuid TankId = Tank->GetActiveTankId();
	const FGuid HeaterId = AquariaTankSetup::MakeHeaterId(TankId);
	const FGuid FilterId = AquariaTankSetup::MakeFilterId(TankId);

	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	UAquariaConstructionComponent* Build = Controller->GetConstruction();
	if (!TestNotNull(TEXT("The controller has construction mode"), Build))
	{
		World.End(*this);
		return false;
	}
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	auto TankState = [&]() { return Simulation->FindTank(TankId); };
	auto HeaterModel = [&]() { const FAquariaTankState* State = TankState(); return State && State->Heaters.Num() == 1 ? State->Heaters[0].ModelId : FName(); };
	const FGuid SpongeSlot = TankState()->Filters[0].MediaSlots[0].SlotId;
	const double StartingFunds = Simulation->GetEconomy().Funds;

	// Locked: refused by the HUD, the tank and construction mode, each saying what unlocks it.
	TestFalse(TEXT("A locked heater is not swapped in"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_300w")));
	TestTrue(FString::Printf(TEXT("...saying what unlocks it (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 300 W is locked. Unlocks at reputation 30 (your best so far: 20).")));
	TestTrue(TEXT("...and nothing changes"), HeaterModel() == Scape.Equipment.Large->Spec.ModelId && Simulation->GetEconomy().Funds == StartingFunds
		&& Simulation->GetEconomy().Transactions.IsEmpty());
	FText Reason;
	TestFalse(TEXT("The tank refuses it too"), Tank->ReplaceHeater(TEXT("heater.test_300w"), Reason));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Reason.ToString()), Reason.ToString().Contains(TEXT("is locked. Unlocks at reputation 30")));
	TestFalse(TEXT("A locked medium is not swapped in"), Hud->ReplaceMedia(FilterId, SpongeSlot, TEXT("media.floss")));
	TestTrue(FString::Printf(TEXT("...saying what unlocks it (%s)"), *Feedback()), Feedback().Contains(TEXT("is locked. Unlocks at reputation 30 (your best so far: 20).")));
	TestTrue(TEXT("A fresh sponge is sold though the sponge asks for more reputation"), Hud->CleanMedia(FilterId, SpongeSlot, EAquariaMediaCleaning::Replace)
		&& TankState()->Filters[0].MediaSlots[0].MediaId == Scape.Media.Sponge->Spec.MediaId);
	Hud->RefreshNow();
	{
		const FAquariaHudState& State = Hud->GetHudState();
		const FAquariaHeaterSwapView* Long = State.Equipment.Heaters.IsEmpty() ? nullptr
			: State.Equipment.Heaters[0].Swaps.FindByPredicate([](const FAquariaHeaterSwapView& Swap) { return Swap.ModelId == FName(TEXT("heater.test_300w")); });
		TestTrue(TEXT("The equipment panel shows the heater locked"), Long && Long->bLocked);
		const FAquariaMediaSwapView* Floss = State.Filtration.Filters.IsEmpty() || State.Filtration.Filters[0].Media.IsEmpty() ? nullptr
			: State.Filtration.Filters[0].Media[0].Swaps.FindByPredicate([](const FAquariaMediaSwapView& Swap) { return Swap.MediaId == FName(TEXT("media.floss")); });
		TestTrue(TEXT("...and the filtration panel the floss"), Floss && Floss->bLocked);
		const FAquariaEncyclopediaView& Encyclopedia = State.Encyclopedia;
		TestTrue(TEXT("The encyclopedia lists the species catalog, the rare fish locked"), Encyclopedia.TotalCount == 3 && Encyclopedia.UnlockedCount == 2 && Encyclopedia.Entries.Num() == 3
			&& Encyclopedia.Entries[2].SpeciesId == Rare->SpeciesId && !Encyclopedia.Entries[2].bUnlocked);
		TestTrue(TEXT("...each judged against this tank"), Encyclopedia.bHasTank && Encyclopedia.Entries[0].InTank == 6 && !Encyclopedia.Entries[0].FitFacts.IsEmpty());
	}
	TestTrue(TEXT("Construction mode starts"), Controller->ToggleConstruction() && Build->IsActive());
	TestFalse(TEXT("A locked plant is not taken in hand"), Build->BeginPlacing(Scape.Carpet->ItemId));
	TestTrue(FString::Printf(TEXT("...saying what unlocks it (%s)"), *Build->GetLastMessage().ToString()), Build->GetLastMessage().ToString() == TEXT("test carpet is locked. Unlocks with the goal A first day.")
		&& Build->GetTool() == EAquariaBuildTool::Select);
	Hud->RefreshNow();
	{
		const FAquariaScapeCardView* Card = nullptr;
		for (const FAquariaScapeCategoryView& Category : Hud->GetHudState().Construction.Categories)
		{
			Card = Card ? Card : Category.Items.FindByPredicate([&Scape](const FAquariaScapeCardView& Item) { return Item.DefinitionId == Scape.Carpet->ItemId; });
		}
		TestTrue(TEXT("...and its card says so"), Card && Card->bLocked);
	}
	TestTrue(TEXT("Construction mode ends"), !Controller->ToggleConstruction() && !Build->IsActive());

	// The Species panel: picking a species opens it; picking it again hides its facts; filters narrow the list.
	Hud->SelectSpecies(Rare->SpeciesId);
	TestTrue(TEXT("Picking a species opens the Species panel"), Hud->GetPanel() == EAquariaHudPanel::Species && Hud->GetSelectedSpecies() == Rare->SpeciesId);
	TestTrue(TEXT("...showing its facts"), Hud->GetHudState().Encyclopedia.Entries.Num() == 3 && Hud->GetHudState().Encyclopedia.Entries[2].bSelected
		&& !Hud->GetHudState().Encyclopedia.Entries[2].Facts.IsEmpty());
	Hud->SelectSpecies(Rare->SpeciesId);
	TestTrue(TEXT("Picking it again hides them"), Hud->GetSelectedSpecies().IsNone() && !Hud->GetHudState().Encyclopedia.Entries[2].bSelected);
	FAquariaEncyclopediaFilter UnlockedOnly;
	UnlockedOnly.bUnlockedOnly = true;
	Hud->SetSpeciesFilter(UnlockedOnly);
	TestTrue(TEXT("A filter narrows the list"), Hud->GetSpeciesFilter().bUnlockedOnly && Hud->GetHudState().Encyclopedia.Filter.bUnlockedOnly && Hud->GetHudState().Encyclopedia.Entries.Num() == 2);
	Hud->SetSpeciesFilter(FAquariaEncyclopediaFilter());
	Hud->OpenPanel(EAquariaHudPanel::None);

	// Saved before the first day closes: nothing unlocked yet.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The game is saved before the first day closes"), Saves->SaveGame(TEXT("unlocks_before"), Saved));

	// The first day: its reward lifts the reputation past 30, so the heater, floss and rare fish
	// unlock with the carpet, and the HUD says so after the goal.
	const int32 StepsToMidnight = FMath::RoundToInt32(AquariaUnits::DayEndSeconds(1) / Simulation->GetClock().StepSeconds);
	Simulation->RunSteps(StepsToMidnight - 1);
	TestTrue(TEXT("Nothing unlocks before midnight"), Simulation->GetProgression().Completed.IsEmpty() && !Feedback().Contains(TEXT("Unlocked")));
	Simulation->RunSteps(1);
	TestTrue(FString::Printf(TEXT("The first day is done, the highest reputation past 30 (%.2f)"), Simulation->GetProgression().PeakReputation),
		Simulation->GetProgression().IsCompleted(FirstDay.ObjectiveId) && Simulation->GetProgression().PeakReputation >= 30.0);
	const FString Said = Feedback();
	TestTrue(FString::Printf(TEXT("The HUD says the goal is done, then what it unlocked (%s)"), *Said), Said.Contains(TEXT("Goal done: A first day"))
		&& Said.EndsWith(TEXT("\nUnlocked: Rare fish, Test heater 300 W, floss and 1 more.")));
	TestTrue(TEXT("The heater is swapped in now"), Hud->ReplaceHeater(HeaterId, TEXT("heater.test_300w")) && HeaterModel() == FName(TEXT("heater.test_300w")));
	TestTrue(TEXT("...and the floss"), Hud->ReplaceMedia(FilterId, SpongeSlot, TEXT("media.floss")) && TankState()->Filters[0].MediaSlots[0].MediaId == FName(TEXT("media.floss")));
	TestTrue(TEXT("...and the carpet is taken in hand"), Controller->ToggleConstruction() && Build->BeginPlacing(Scape.Carpet->ItemId) && Build->GetTool() == EAquariaBuildTool::Place);
	Build->Execute(EAquariaBuildCommand::Cancel);
	Controller->ToggleConstruction();
	Hud->RefreshNow();
	TestEqual(TEXT("The encyclopedia counts every species unlocked"), Hud->GetHudState().Encyclopedia.UnlockedCount, 3);
	TestTrue(TEXT("The game is saved with them unlocked"), Saves->SaveGame(TEXT("unlocks_after"), Saved));
	Simulation->RunSteps(1);
	TestFalse(TEXT("Nothing more unlocks"), Feedback().Contains(TEXT("Unlocked")));

	// Loading the earlier game locks them again in it, and puts away the carpet in hand (after the
	// review: placing it would otherwise go on); loading the later one again is not news.
	TestTrue(TEXT("The carpet is in hand again"), Controller->ToggleConstruction() && Build->BeginPlacing(Scape.Carpet->ItemId) && Build->GetTool() == EAquariaBuildTool::Place);
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The earlier game loads"), Saves->LoadGame(TEXT("unlocks_before"), Loaded));
	TestTrue(FString::Printf(TEXT("...putting away the carpet it has not unlocked (%s)"), *Build->GetLastMessage().ToString()), Build->GetTool() == EAquariaBuildTool::Select
		&& Build->GetLastMessage().ToString() == TEXT("The aquarium was loaded: test carpet is locked in it and was put away. Unlocks with the goal A first day."));
	TestFalse(TEXT("...and it cannot be taken in hand again"), Build->BeginPlacing(Scape.Carpet->ItemId));
	Controller->ToggleConstruction();
	TestTrue(TEXT("...its highest reputation a new game's"), Simulation->GetProgression().PeakReputation < 30.0 && Simulation->GetProgression().Completed.IsEmpty());
	Simulation->RunSteps(1);
	Hud->RefreshNow();
	TestTrue(FString::Printf(TEXT("...the rare fish locked again, and nothing announced (%s)"), *Feedback()), Hud->GetHudState().Encyclopedia.UnlockedCount == 2 && !Feedback().Contains(TEXT("Unlocked")));
	TestTrue(TEXT("The later game loads"), Saves->LoadGame(TEXT("unlocks_after"), Loaded));
	Simulation->RunSteps(1);
	TestFalse(FString::Printf(TEXT("...what it had unlocked is not announced as new (%s)"), *Feedback()), Feedback().Contains(TEXT("Unlocked")));
	TestEqual(TEXT("...and it is unlocked"), Hud->GetHudState().Encyclopedia.UnlockedCount, 3);
	World.End(*this);
	return true;
}

// M20, after the review: with two tanks, the unlocks are said in the call of the tank in view,
// after its own day message, even when the other tank is stepped (and reported) first.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlocksTwoTanksWorldTest, "Aquaria.World.UnlocksWithTwoTanks", AquariaTest::Flags)

bool FAquariaUnlocksTwoTanksWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	if (!Simulation)
	{
		World.End(*this);
		return false;
	}
	FAquariaObjectiveSpec FirstDay;
	FirstDay.ObjectiveId = TEXT("objective.test.first_day");
	FirstDay.Kind = EAquariaObjectiveKind::CareDays;
	FirstDay.Days = 1;
	FirstDay.RewardReputation = 20.0;
	FirstDay.RewardLabel = TEXT("Goal: A first day");
	const TStrongObjectPtr<UAquariaObjectiveDefinition> Goal = AquariaTest::MakeObjective(FirstDay, TEXT("A first day"));
	const TStrongObjectPtr<UAquariaObjectiveCatalog> Catalog(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Catalog->Objectives.Add(Goal.Get());
	const FContent Content;
	Content.Scape.Equipment.Long->Unlock.MinReputation = 30.0;

	// The tank in view sorts after the other one, so the other's call comes first in each step.
	auto Spawn = [&](const FGuid& Id, double Y)
	{
		const FTransform Transform(FVector(0.0, Y, 81.0));
		AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
		if (Tank)
		{
			Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
			Tank->Setup.ObjectiveCatalog = Catalog.Get();
			Tank->GetFilter()->FilterModel = Content.Filter.Get();
			SetTankIdAsImportWould(*this, *Tank, Id);
			Tank->FinishSpawning(Transform);
		}
		return Tank;
	};
	AAquariaTankActor* Viewed = Spawn(FGuid(0xF0000000, 0, 0, 1), 0.0);
	AAquariaTankActor* Other = Spawn(FGuid(0x10000000, 0, 0, 1), 400.0);
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("Both tanks run"), Viewed && Other && Viewed->IsRunningInSimulation() && Other->IsRunningInSimulation() && Simulation->GetTankCount() == 2)
		|| !TestTrue(TEXT("The other tank is stepped first"), Other->GetActiveTankId() < Viewed->GetActiveTankId())
		|| !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	Controller->Possess(Pawn);
	Pawn->FocusOnTank(Viewed);
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud) || !TestTrue(TEXT("The first tank is in view"), Controller->GetFocusedTank() == Viewed))
	{
		World.End(*this);
		return false;
	}
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	// Only the viewed aquarium's room light is on (after 1.1.0), and it follows the view.
	auto RoomLightOn = [](const AAquariaTankActor* Tank) { return Tank->GetRoomLight() && Tank->GetRoomLight()->IsVisible(); };
	TestTrue(TEXT("Only the viewed aquarium's room light is on"), RoomLightOn(Viewed) && !RoomLightOn(Other));
	Pawn->FocusOnTank(Other);
	TestTrue(TEXT("...and it follows the view"), !RoomLightOn(Viewed) && RoomLightOn(Other));
	Pawn->FocusOnTank(nullptr);
	TestTrue(TEXT("...with none in view, all are on"), RoomLightOn(Viewed) && RoomLightOn(Other));
	Pawn->FocusOnTank(Viewed);

	// The first day's goal lifts the reputation past 30 at midnight, in the step both tanks' days close.
	const int32 StepsToMidnight = FMath::RoundToInt32(AquariaUnits::DayEndSeconds(1) / Simulation->GetClock().StepSeconds);
	Simulation->RunSteps(StepsToMidnight - 1);
	TestFalse(TEXT("Nothing unlocks before midnight"), Feedback().Contains(TEXT("Unlocked")));
	Simulation->RunSteps(1);
	TestTrue(TEXT("The highest reputation is past 30"), Simulation->GetProgression().PeakReputation >= 30.0);
	const FString Said = Feedback();
	TestTrue(FString::Printf(TEXT("The HUD says what unlocked, after the tank in view's day (%s)"), *Said), Said.EndsWith(TEXT("Unlocked: Test heater 300 W.")) && Said.Contains(TEXT("\n")));
	Simulation->RunSteps(1);
	TestFalse(TEXT("...once"), Feedback().Contains(TEXT("Unlocked")) && Feedback() != Said);
	World.End(*this);
	return true;
}

// M21: buying fish for the tank in view, and rehoming them. Purchases are refused while a species
// is locked, unaffordable or not offered, or the tank has no room (64 fish); bought fish join the
// school where they swim, and a school with no room left is started again.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBuyingFishWorldTest, "Aquaria.World.BuyingFish", AquariaTest::Flags)

bool FAquariaBuyingFishWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);

	// The species catalog: the two stocked species (2 and 10 coins), a rare fish at reputation 30,
	// and a fish no new game can pay for.
	const FContent Content;
	Content.Small->CommonName = FText::FromString(TEXT("Small fish"));
	Content.Small->PriceCoins = 2;
	Content.Large->CommonName = FText::FromString(TEXT("Large fish"));
	Content.Large->PriceCoins = 10;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Rare = AquariaTest::MakeSpecies(TEXT("species.test_rare"), 5.0, 2.0, 0.3, 0.7);
	Rare->CommonName = FText::FromString(TEXT("Rare fish"));
	Rare->Unlock.MinReputation = 30.0;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Pricey = AquariaTest::MakeSpecies(TEXT("species.test_pricey"), 6.0, 3.0, 0.3, 0.7);
	Pricey->CommonName = FText::FromString(TEXT("Pricey fish"));
	Pricey->PriceCoins = 100000;
	const TStrongObjectPtr<UAquariaSpeciesCatalog> Species(NewObject<UAquariaSpeciesCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Species->Species = { Content.Small.Get(), Content.Large.Get(), Rare.Get(), Pricey.Get() };

	const FTransform Transform(FVector(0.0, 0.0, 81.0));
	AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
	if (!TestNotNull(TEXT("The tank spawns"), Tank))
	{
		World.End(*this);
		return false;
	}
	Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
	Tank->Setup.SpeciesCatalog = Species.Get();
	Tank->GetFilter()->FilterModel = Content.Filter.Get();
	Tank->FinishSpawning(Transform);
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()) || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	Controller->Possess(Pawn);
	UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud) || !TestTrue(TEXT("The fish school runs"), School && School->IsRunning()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	auto TankState = [&]() { return Simulation->FindTank(TankId); };
	auto Visible = [&]()
	{
		int32 Count = 0;
		for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
		{
			Count += Fish.bHidden ? 0 : 1;
		}
		return Count;
	};
	auto FindEntry = [&](FName SpeciesId) -> const FAquariaSpeciesEntryView*
	{
		Hud->RefreshNow();
		return Hud->GetHudState().Encyclopedia.Entries.FindByPredicate([SpeciesId](const FAquariaSpeciesEntryView& Entry) { return Entry.SpeciesId == SpeciesId; });
	};
	TestEqual(TEXT("The school draws the catalog's species too, so fish of any can join it"), School->GetSpeciesCount(), 4);
	TestEqual(TEXT("...and swims the eight stocked"), Visible(), 8);
	const double StartingFunds = Simulation->GetEconomy().Funds;

	// Two small fish: paid for, in the tank, swimming.
	const TSet<FGuid> Before = [&]() { TSet<FGuid> Ids; for (const FAquariaFishState& Fish : TankState()->Fish) { Ids.Add(Fish.FishId); } return Ids; }();
	TestTrue(TEXT("Two small fish are bought"), Hud->BuyFish(Content.Small->SpeciesId, 2));
	TestEqual(TEXT("...said, with what was paid"), Feedback(), FString(TEXT("Bought: Small fish x 2. More fish make more waste: watch the ammonia while the filter's bacteria catch up. Paid 4 coins.")));
	TestEqual(TEXT("...for 2 x 2 coins"), Simulation->GetEconomy().Funds, StartingFunds - 4.0, 1e-9);
	TestTrue(TEXT("...a purchase in the ledger"), !Simulation->GetEconomy().Transactions.IsEmpty() && Simulation->GetEconomy().Transactions.Last().Kind == EAquariaTransactionKind::Purchase
		&& Simulation->GetEconomy().Transactions.Last().Label == TEXT("Small fish x 2"));
	TArray<FGuid> Bought;
	for (const FAquariaFishState& Fish : TankState()->Fish)
	{
		if (!Before.Contains(Fish.FishId))
		{
			Bought.Add(Fish.FishId);
			TestTrue(TEXT("...each a small fish at its adult mass, half hungry"), Fish.SpeciesId == Content.Small->SpeciesId && Fish.BodyMassG == Content.Small->Sim.AdultBodyMassG && Fish.Hunger == 0.5);
		}
	}
	if (!TestEqual(TEXT("...two new fish with their own ids"), Bought.Num(), 2))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("...joining the school where it swims"), Visible() == 10 && School->GetSchool().FindFishIndex(Bought[0]) != INDEX_NONE && School->GetSchool().FindFishIndex(Bought[1]) != INDEX_NONE);
	TestEqual(TEXT("...each with a body of its species"), School->GetBodyInstances(0)->GetInstanceCount(), 8);
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(Content.Small->SpeciesId);
		TestTrue(TEXT("The encyclopedia counts them, and offers one more at 2 coins"), Entry && Entry->InTank == 8 && !Entry->Buys.IsEmpty() && Entry->Buys[0].bEnabled
			&& Entry->Buys[0].Label.ToString() == TEXT("Buy one (2 coins)"));
		const FAquariaSpeciesEntryView* Expensive = FindEntry(Pricey->SpeciesId);
		TestTrue(TEXT("...and knows what the player can pay"), Expensive && !Expensive->Buys.IsEmpty() && !Expensive->Buys[0].bEnabled && !Expensive->Buys[0].Price.bAffordable);
	}

	// Refused: locked, unaffordable, not offered, none, each saying why and changing nothing.
	const int32 Transactions = Simulation->GetEconomy().Transactions.Num();
	TestFalse(TEXT("A locked species is not sold"), Hud->BuyFish(Rare->SpeciesId, 1));
	TestTrue(FString::Printf(TEXT("...saying what unlocks it (%s)"), *Feedback()), Feedback() == TEXT("Rare fish x 1 is locked. Unlocks at reputation 30 (your best so far: 20)."));
	TestFalse(TEXT("Nor one the player cannot pay for"), Hud->BuyFish(Pricey->SpeciesId, 1));
	TestTrue(FString::Printf(TEXT("...saying so (%s)"), *Feedback()), Feedback().StartsWith(TEXT("Pricey fish x 1 costs 100,000 coins: you have")));
	TestFalse(TEXT("Nor one the tank does not offer"), Hud->BuyFish(TEXT("species.test_unknown"), 1));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("species.test_unknown is not a species this aquarium offers.")));
	TestFalse(TEXT("Nor none"), Hud->BuyFish(Content.Small->SpeciesId, 0));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("Choose how many Small fish to buy.")));
	TestTrue(TEXT("Nothing was charged or added"), Simulation->GetEconomy().Transactions.Num() == Transactions && TankState()->Fish.Num() == 10 && Visible() == 10);

	// Saved with the bought fish.
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The game is saved"), Saves->SaveGame(TEXT("bought"), Saved));

	// Rehoming one: it leaves the tank and the school, with nothing back.
	Hud->SelectFish(Bought[0]);
	const double FundsBefore = Simulation->GetEconomy().Funds;
	TestTrue(TEXT("A bought fish is rehomed"), Hud->RehomeFish(Bought[0]));
	TestEqual(TEXT("...said"), Feedback(), FString(TEXT("The small fish left for a new home. Fewer fish make less waste; what is already in the water stays.")));
	TestTrue(TEXT("...it is gone from the tank, unselected, with no refund"), !TankState()->FindFish(Bought[0]) && TankState()->Fish.Num() == 9 && !Hud->GetSelectedFish().IsValid()
		&& Simulation->GetEconomy().Funds == FundsBefore && Simulation->GetEconomy().Transactions.Num() == Transactions);
	{
		const int32 Index = School->GetSchool().FindFishIndex(Bought[0]);
		TestTrue(TEXT("...and no longer swims"), Index != INDEX_NONE && School->GetSchool().GetFish()[Index].bHidden && Visible() == 9);
	}
	TestFalse(TEXT("A fish not in the tank is not rehomed"), Hud->RehomeFish(Bought[0]));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("That fish is not in this aquarium.")));

	// Loading the save brings it back, swimming.
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save loads"), Saves->LoadGame(TEXT("bought"), Loaded));
	TestTrue(TEXT("...with both bought fish"), TankState() && TankState()->Fish.Num() == 10 && TankState()->FindFish(Bought[0]) && TankState()->FindFish(Bought[1]));
	TestTrue(TEXT("...each swimming"), Visible() == 10 && School->GetSchool().FindFishIndex(Bought[0]) != INDEX_NONE);

	// After the review: a sick fish is not rehomed (it would spare the day's care its death), and a dead one is taken out instead.
	auto SetHealth = [&](const FGuid& FishId, double Health, double Stress)
	{
		FAquariaSaveData Data = Simulation->CaptureSaveData();
		FAquariaFishState* Fish = Data.Tanks.Num() == 1 ? Data.Tanks[0].Fish.FindByPredicate([&FishId](const FAquariaFishState& Each) { return Each.FishId == FishId; }) : nullptr;
		if (!Fish)
		{
			return false;
		}
		Fish->Health = Health;
		Fish->Stress = Stress;
		FAquariaLoadReport Report;
		return Simulation->ApplySaveData(Data, Report);
	};
	TestTrue(TEXT("A bought fish falls sick"), SetHealth(Bought[1], 0.5, 0.0));
	TestFalse(TEXT("A sick fish is not rehomed"), Hud->RehomeFish(Bought[1]));
	TestEqual(TEXT("...saying why"), Feedback(), FString(TEXT("That fish is too weak to move: only a fish at 80% health or more can be rehomed. Nurse it back first.")));
	Hud->SelectFish(Bought[1]);
	TestTrue(TEXT("...its card's Rehome disabled"), Hud->GetHudState().FishDetail.bCanRehome && !Hud->GetHudState().FishDetail.bRehomeEnabled && TankState()->FindFish(Bought[1]));
	TestTrue(TEXT("It is brought to the brink"), SetHealth(Bought[1], 1e-4, 1.0));
	Simulation->SetTimeScale(600.0);
	World.Tick(1.0);
	TestTrue(TEXT("...and dies"), TankState()->FindDeadFish(Bought[1]) != nullptr);
	TestFalse(TEXT("A dead fish is not rehomed"), Hud->RehomeFish(Bought[1]));
	TestEqual(TEXT("...saying what to do"), Feedback(), FString(TEXT("That fish has died: take the dead fish out instead.")));
	TestEqual(TEXT("It is taken out"), Hud->RemoveDeadFish(), 1);

	// Room: 64 fish at most. The school, with a place for each fish, is started again when it has no room left.
	TestTrue(TEXT("A bought fish is rehomed again"), Hud->RehomeFish(Bought[0]) && Visible() == 8);
	const int32 Room = AquariaFishLimits::MaxFishPerTank - TankState()->Fish.Num() - TankState()->DeadFish.Num();
	TestFalse(TEXT("More fish than the tank has room for are not sold"), Hud->BuyFish(Content.Small->SpeciesId, Room + 1));
	TestEqual(TEXT("...saying how many it has room for"), Feedback(), FString::Printf(TEXT("This aquarium holds at most 64 fish, living and dead: it has room for %d more."), Room));
	TestTrue(TEXT("As many as it has room for are"), Hud->BuyFish(Content.Small->SpeciesId, Room) && TankState()->Fish.Num() == AquariaFishLimits::MaxFishPerTank);
	TestTrue(FString::Printf(TEXT("...all swimming: the school started again, without the rehomed fish's place (%d of %d)"), Visible(), School->GetSchool().GetFish().Num()),
		Visible() == AquariaFishLimits::MaxFishPerTank && School->GetSchool().GetFish().Num() == AquariaFishLimits::MaxFishPerTank);
	TestFalse(TEXT("A full tank takes no more"), Hud->BuyFish(Content.Large->SpeciesId, 1));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("This aquarium holds at most 64 fish, living and dead, and is full.")));
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(Content.Large->SpeciesId);
		TestTrue(TEXT("...and the encyclopedia's buy button says so too"), Entry && !Entry->Buys.IsEmpty() && !Entry->Buys[0].bEnabled
			&& Entry->Buys[0].Tooltip.ToString().StartsWith(TEXT("This aquarium holds at most 64 fish, living and dead, and is full.")));
	}
	World.End(*this);
	return true;
}

// M22: taking parts out and buying new ones through the HUD, as the tank draws them and as a save keeps them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaInstallingEquipmentWorldTest, "Aquaria.World.InstallingEquipment", AquariaTest::Flags)

bool FAquariaInstallingEquipmentWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);

	// The test catalog: the 100 W heater costs 40 coins, the 300 W one asks for reputation 50, and
	// the small air pump comes set to run at night.
	const FContent Content;
	const AquariaTest::FTestEquipment& Equipment = Content.Scape.Equipment;
	Equipment.Medium->PriceCoins = 40;
	Equipment.Long->Unlock.MinReputation = 50.0;
	Equipment.SmallAirPump->DefaultMode = EAquariaAirPumpMode::LightsOff;

	const FTransform Transform(FVector(0.0, 0.0, 81.0));
	AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
	if (!TestNotNull(TEXT("The tank spawns"), Tank))
	{
		World.End(*this);
		return false;
	}
	Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
	Tank->GetFilter()->FilterModel = Content.Filter.Get();
	Tank->FinishSpawning(Transform);
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()) || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	Controller->Possess(Pawn);
	UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud) || !TestTrue(TEXT("The fish school runs"), School && School->IsRunning()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };
	auto TankState = [&]() { return Simulation->FindTank(TankId); };
	auto Drawn = [&](EAquariaEquipmentDrawing Drawing) { return Tank->CountDrawnParts(Drawing); };
	const FAquariaTankState* Start = TankState();
	if (!TestTrue(TEXT("The setup gives the tank one of each part"), Start && Start->Filters.Num() == 1 && Start->Heaters.Num() == 1 && Start->Lights.Num() == 1
		&& Start->AirPumps.Num() == 1 && Start->Feeders.Num() == 1))
	{
		World.End(*this);
		return false;
	}
	const FGuid FilterId = Start->Filters[0].FilterId;
	const FGuid HeaterId = Start->Heaters[0].HeaterId;
	const FGuid LightId = Start->Lights[0].LightId;
	const FGuid PumpId = Start->AirPumps[0].AirPumpId;
	const FGuid FeederId = Start->Feeders[0].FeederId;
	TestTrue(TEXT("...each drawn"), Drawn(EAquariaEquipmentDrawing::Heater) == 5 && Drawn(EAquariaEquipmentDrawing::Light) == 3 && Drawn(EAquariaEquipmentDrawing::AirPump) > 0 && Drawn(EAquariaEquipmentDrawing::Feeder) > 0);

	// Refused: a second part of a kind, a filter either way, each saying why.
	TestFalse(TEXT("A second heater is not installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Heater, Equipment.Medium->GetEquipmentId()));
	TestEqual(TEXT("...saying to swap instead"), Feedback(), FString(TEXT("This tank already has a heater: swap it for another model instead.")));
	TestFalse(TEXT("A filter is not installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Filter, Content.Filter->GetModelId()));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("A filter is not added: every tank keeps its one filter. Swap it for another model instead.")));
	TestFalse(TEXT("The filter is not removed"), Hud->RemoveEquipment(FilterId));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("The filter stays: every tank needs one. Swap it for another model instead.")));
	TestFalse(TEXT("An unknown part is not removed"), Hud->RemoveEquipment(FGuid::NewGuid()));
	TestEqual(TEXT("...saying so"), Feedback(), FString(TEXT("That part is not in the aquarium in view.")));

	// The heater taken out: free, gone from the tank, the view and the fish's way.
	const double StartingFunds = Simulation->GetEconomy().Funds;
	const int32 Transactions = Simulation->GetEconomy().Transactions.Num();
	const int32 Obstacles = School->GetSchool().GetObstacles().Num();
	TestTrue(TEXT("The heater is taken out"), Hud->RemoveEquipment(HeaterId));
	TestEqual(TEXT("...said, with what follows"), Feedback(), FString(TEXT("The test heater 200 W was taken out. The water now drifts toward the room's temperature.")));
	TestTrue(TEXT("...gone from the tank, with nothing paid or refunded"), TankState()->Heaters.IsEmpty() && Simulation->GetEconomy().Funds == StartingFunds
		&& Simulation->GetEconomy().Transactions.Num() == Transactions);
	TestTrue(TEXT("...no longer drawn, nor in the fish's way"), Drawn(EAquariaEquipmentDrawing::Heater) == 0 && Tank->GetInstalledHeaterModel() == nullptr
		&& School->GetSchool().GetObstacles().Num() < Obstacles);
	{
		const FAquariaEquipmentView& Panel = Hud->GetHudState().Equipment;
		const FAquariaEquipmentSwapView* Offer = Panel.HeaterInstalls.FindByPredicate([&Equipment](const FAquariaEquipmentSwapView& Each) { return Each.ModelId == Equipment.Medium->GetEquipmentId(); });
		TestTrue(TEXT("The equipment panel offers the catalog's heaters to install"), Panel.HeaterInstalls.Num() == 4 && Offer && Offer->bFits
			&& Offer->Label.ToString() == TEXT("Install: Test heater 100 W (40 coins)"));
	}

	// A locked heater is not sold; the 100 W one is: paid, set to its default, drawn.
	TestFalse(TEXT("A locked heater is not installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Heater, Equipment.Long->GetEquipmentId()));
	TestEqual(TEXT("...saying what unlocks it"), Feedback(), FString(TEXT("Test heater 300 W is locked. Unlocks at reputation 50 (your best so far: 20).")));
	TestTrue(TEXT("The 100 W heater is installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Heater, Equipment.Medium->GetEquipmentId()));
	TestEqual(TEXT("...said, with how it came and what was paid"), Feedback(), FString(TEXT("The test heater 100 W was installed, set to 25 °C. A test heater. Paid 40 coins.")));
	const FAquariaHeaterState* NewHeater = TankState()->Heaters.Num() == 1 ? &TankState()->Heaters[0] : nullptr;
	TestTrue(TEXT("...a new heater of its model, at its default setpoint, switched on"), NewHeater && NewHeater->ModelId == Equipment.Medium->GetEquipmentId()
		&& NewHeater->SetpointC == Equipment.Medium->DefaultSetpointC && NewHeater->bPowered && NewHeater->HeaterId != HeaterId && NewHeater->Condition == 1.0);
	TestTrue(TEXT("...paid for: a purchase in the ledger"), Simulation->GetEconomy().Funds == StartingFunds - 40.0 && Simulation->GetEconomy().Transactions.Last().Kind == EAquariaTransactionKind::Purchase
		&& Simulation->GetEconomy().Transactions.Last().Label == TEXT("Test heater 100 W"));
	TestTrue(TEXT("...drawn, and in the fish's way again"), Drawn(EAquariaEquipmentDrawing::Heater) == 5 && Tank->GetInstalledHeaterModel() == Equipment.Medium.Get()
		&& School->GetSchool().GetObstacles().Num() == Obstacles);

	// The light: the tank goes dark; another comes on its default timer.
	TestTrue(TEXT("The light is taken out"), Hud->RemoveEquipment(LightId));
	TestEqual(TEXT("...said"), Feedback(), FString(TEXT("The test light 1 was taken out. The tank is dark: algae stop growing, and plants slowly shrink, shedding leaves that rot into ammonia.")));
	TestTrue(TEXT("...not drawn, and nothing lights the tank"), Drawn(EAquariaEquipmentDrawing::Light) == 0 && TankState()->Lights.IsEmpty() && FAquariaTankSimulator::GetLightHoursPerDay(*TankState()) == 0.0);
	TestTrue(TEXT("The basic light is installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Light, Equipment.BasicLight->GetEquipmentId()));
	TestEqual(TEXT("...on its timer"), Feedback(), FString(TEXT("The test light 0.6 was installed, on its timer from 10:00 to 20:00. A test light.")));
	TestTrue(TEXT("...drawn"), Drawn(EAquariaEquipmentDrawing::Light) == 3 && Tank->GetInstalledLightModel() == Equipment.BasicLight.Get());

	// The air pump: a new one comes in its model's mode.
	TestTrue(TEXT("The air pump is taken out"), Hud->RemoveEquipment(PumpId) && TankState()->AirPumps.IsEmpty() && Drawn(EAquariaEquipmentDrawing::AirPump) == 0);
	TestEqual(TEXT("...said"), Feedback(), FString(TEXT("The test air pump 150 L/h was taken out.")));
	TestTrue(TEXT("The small air pump is installed"), Hud->InstallEquipment(EAquariaEquipmentKind::AirPump, Equipment.SmallAirPump->GetEquipmentId()));
	TestTrue(FString::Printf(TEXT("...set to run at night, as its model comes (%s)"), *Feedback()), Feedback().StartsWith(TEXT("The test air pump 60 L/h was installed, set to run while the lights are off."))
		&& TankState()->AirPumps.Num() == 1 && TankState()->AirPumps[0].Mode == EAquariaAirPumpMode::LightsOff && Drawn(EAquariaEquipmentDrawing::AirPump) > 0);

	// The feeder: its food goes with it, and the system's nitrogen is unchanged.
	const double SystemN = TankState()->GetSystemNitrogenMgN();
	TestTrue(TEXT("The feeder is taken out"), Hud->RemoveEquipment(FeederId));
	TestEqual(TEXT("...said"), Feedback(), FString(TEXT("The test feeder 10 g was taken out. Feed the fish by hand.")));
	TestTrue(TEXT("...gone and not drawn; food by hand falls where it always did"), TankState()->Feeders.IsEmpty() && Drawn(EAquariaEquipmentDrawing::Feeder) == 0
		&& Tank->GetFeederDropPointLocal().Equals(Tank->GetFeedingPointLocal()));
	TestEqual(TEXT("...the system's nitrogen unchanged (hopper food is dry food outside the water)"), TankState()->GetSystemNitrogenMgN(), SystemN, 1e-9);

	// Saved without a feeder: the save keeps it so (the setup's is not given back).
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The game is saved"), Saves->SaveGame(TEXT("no_feeder"), Saved));
	TestTrue(TEXT("The large feeder is installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Feeder, Equipment.LargeFeeder->GetEquipmentId()));
	TestEqual(TEXT("...full and switched off"), Feedback(), FString(TEXT("The test feeder 30 g was installed, full and switched off: check its times, then switch it on. A test feeder.")));
	const FAquariaFeederState* NewFeeder = TankState()->Feeders.Num() == 1 ? &TankState()->Feeders[0] : nullptr;
	TestTrue(TEXT("...full, off, at its default times and portion"), NewFeeder && NewFeeder->FoodInHopperMg == 30000.0 && !NewFeeder->bPowered
		&& NewFeeder->FeedingHours == TArray<double>({ 11.0, 18.0 }) && NewFeeder->PortionMg == 600.0 && Drawn(EAquariaEquipmentDrawing::Feeder) > 0);
	const FGuid NewFeederId = NewFeeder ? NewFeeder->FeederId : FGuid();
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save without a feeder loads"), Saves->LoadGame(TEXT("no_feeder"), Loaded));
	TestTrue(TEXT("...and the tank has none, drawn so"), TankState() && TankState()->Feeders.IsEmpty() && !TankState()->bFeedersFromSetup && Drawn(EAquariaEquipmentDrawing::Feeder) == 0);
	TestTrue(TEXT("...with the parts bought before it was saved"), TankState() && TankState()->Heaters.Num() == 1 && TankState()->Heaters[0].ModelId == Equipment.Medium->GetEquipmentId()
		&& TankState()->Lights.Num() == 1 && TankState()->Lights[0].ModelId == Equipment.BasicLight->GetEquipmentId() && Drawn(EAquariaEquipmentDrawing::Heater) == 5);
	TestTrue(TEXT("A feeder is installed again"), Hud->InstallEquipment(EAquariaEquipmentKind::Feeder, Equipment.LargeFeeder->GetEquipmentId()));
	const FGuid AgainId = TankState()->Feeders.Num() == 1 ? TankState()->Feeders[0].FeederId : FGuid();
	TestTrue(TEXT("The game is saved with it"), Saves->SaveGame(TEXT("with_feeder"), Saved));
	TestTrue(TEXT("...and loads with it"), Saves->LoadGame(TEXT("with_feeder"), Loaded) && TankState()->Feeders.Num() == 1 && TankState()->Feeders[0].FeederId == AgainId
		&& AgainId != NewFeederId && Drawn(EAquariaEquipmentDrawing::Feeder) > 0);

	// Beside a sponge filter: taking out its only air pump stops it, and a new pump comes set to run
	// all the time (though the small one's model comes set for the night), so the filter flows again.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	Equipment.Catalog->Filters.Add(SpongeFilter.Get());
	FText Reason;
	TestTrue(FString::Printf(TEXT("The sponge filter is swapped in (%s)"), *Reason.ToString()), Tank->ReplaceFilter(SpongeFilter->GetModelId(), Reason) && TankState()->Filters[0].IsAirDriven());
	TestTrue(TEXT("The air pump driving it is taken out"), TankState()->AirPumps.Num() == 1 && Hud->RemoveEquipment(TankState()->AirPumps[0].AirPumpId));
	TestEqual(TEXT("...saying the filter stopped"), Feedback(), FString(TEXT("The test air pump 60 L/h was taken out. The sponge filter it drove has stopped: install an air pump or swap the filter.")));
	TestEqual(TEXT("...which it has"), TankState()->Filters[0].CurrentFlowLph, 0.0);
	{
		Hud->RefreshNow();
		const FAquariaFilterView* Card = Hud->GetHudState().Filtration.FindFilter(FilterId);
		TestTrue(FString::Printf(TEXT("The filter's card says to install an air pump (%s)"), Card ? *Card->Maintenance.ToString() : TEXT("missing")),
			Card && Card->Maintenance.ToString().Contains(TEXT("install an air pump (Equipment panel)")));
		const FAquariaEquipmentSwapView* Offer = Hud->GetHudState().Equipment.AirPumpInstalls.FindByPredicate([&](const FAquariaEquipmentSwapView& View) { return View.ModelId == Equipment.SmallAirPump->GetEquipmentId(); });
		TestTrue(TEXT("...and the equipment panel offers one that fits beside the sponge"), Offer && Offer->bFits && Offer->Price.bAffordable && !Offer->bLocked);
	}
	TestTrue(TEXT("A new air pump is installed"), Hud->InstallEquipment(EAquariaEquipmentKind::AirPump, Equipment.SmallAirPump->GetEquipmentId()));
	TestTrue(FString::Printf(TEXT("...set to run all the time (%s)"), *Feedback()), Feedback().StartsWith(TEXT("The test air pump 60 L/h was installed, set to run all the time."))
		&& TankState()->AirPumps.Num() == 1 && TankState()->AirPumps[0].Mode == EAquariaAirPumpMode::Always);
	TestTrue(FString::Printf(TEXT("...and the sponge filter flows again (%.1f L/h)"), TankState()->Filters[0].CurrentFlowLph), TankState()->Filters[0].CurrentFlowLph > 0.0);

	// Short of coins: an install the funds do not cover is refused, and nothing changes.
	TestTrue(TEXT("The heater is taken out again"), TankState()->Heaters.Num() == 1 && Hud->RemoveEquipment(TankState()->Heaters[0].HeaterId));
	TestTrue(TEXT("Spending down to 10 coins"), Simulation->Buy(AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, FText::FromString(TEXT("Test spend")), Simulation->GetEconomy().Funds - 10.0, TankId),
		[]() { return true; }) == EAquariaPurchaseResult::Done && Simulation->GetEconomy().Funds == 10.0);
	{
		Hud->RefreshNow();
		const FAquariaEquipmentSwapView* Offer = Hud->GetHudState().Equipment.HeaterInstalls.FindByPredicate([&](const FAquariaEquipmentSwapView& View) { return View.ModelId == Equipment.Medium->GetEquipmentId(); });
		TestTrue(TEXT("The panel shows the 40-coin heater as unaffordable"), Offer && !Offer->Price.bAffordable);
	}
	TestFalse(TEXT("A heater the funds do not cover is not installed"), Hud->InstallEquipment(EAquariaEquipmentKind::Heater, Equipment.Medium->GetEquipmentId()));
	TestTrue(FString::Printf(TEXT("...saying why (%s)"), *Feedback()), Feedback().Contains(TEXT("Test heater 100 W costs 40 coins: you have 10 coins.")));
	TestTrue(TEXT("...and nothing changes"), TankState()->Heaters.IsEmpty() && Simulation->GetEconomy().Funds == 10.0 && Drawn(EAquariaEquipmentDrawing::Heater) == 0
		&& Simulation->GetEconomy().Transactions.Last().Label == TEXT("Test spend"));
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsWorldTest, "Aquaria.World.Settings", AquariaTest::Flags)

bool FAquariaSettingsWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSettingsSubsystem* Settings = UAquariaSettingsSubsystem::Find(World.Get());
	if (!Simulation || !TestNotNull(TEXT("The game instance keeps the settings"), Settings))
	{
		World.End(*this);
		return false;
	}
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Pawn->FocusOnTank(Tank);
	auto Feedback = [&]() { Hud->RefreshNow(); return Hud->GetHudState().Feedback.ToString(); };

	TestEqual(TEXT("Messages stay the default 8 s"), Hud->FeedbackSeconds, 8.0f);
	TestTrue(TEXT("The camera runs at its normal speed, gliding"), Controller->GetCameraSpeedScale() == 1.0 && !Pawn->IsReducedMotion() && !Controller->bInvertOrbitPitch);
	Hud->RefreshNow();
	TestTrue(TEXT("The HUD shows the settings"), Hud->GetHudState().Settings.Sections.Num() == 5 && !Hud->GetHudState().Settings.bCanReset);
	TestTrue(TEXT("...and, the graphics not being applied here (tests, the editor), says so (M28)"), Hud->GetHudState().Settings.Notes.ContainsByPredicate(
		[](const FText& Note) { return Note.ToString().Contains(TEXT("in the editor")); }));

	// The settings key.
	Controller->InitInputSystem();
	const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Controller->InputComponent);
	const FAquariaInputSet& Keys = Controller->GetInputSet();
	struct FTriggeredInstance : FInputActionInstance
	{
		FTriggeredInstance(const UInputAction* InAction, const FVector& InValue)
			: FInputActionInstance(InAction)
		{
			Value = FInputActionValue(InAction->ValueType, InValue);
			TriggerEvent = ETriggerEvent::Triggered;
		}
	};
	auto Fire = [Input](const UInputAction* Action, const FVector& Value = FVector::ZeroVector)
	{
		int32 Fired = 0;
		if (!Input || !Action)
		{
			return Fired;
		}
		const FTriggeredInstance Instance(Action, Value);
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
		{
			if (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Triggered)
			{
				Binding->Execute(Instance);
				++Fired;
			}
		}
		return Fired;
	};
	if (!TestNotNull(TEXT("The controller binds its actions"), Input) || !TestTrue(TEXT("...all of them"), Keys.IsComplete()))
	{
		World.End(*this);
		return false;
	}
	Hud->SetUIHidden(true);
	TestTrue(TEXT("O opens the settings, showing a hidden UI"), Fire(Keys.ToggleSettings) == 1 && Hud->GetPanel() == EAquariaHudPanel::Settings && !Hud->IsUIHidden());
	TestTrue(TEXT("O again closes them"), Fire(Keys.ToggleSettings) == 1 && Hud->GetPanel() == EAquariaHudPanel::None);
	Hud->OpenPanel(EAquariaHudPanel::Settings);
	Hud->CyclePanel();
	TestEqual(TEXT("Tab from the settings closes the panel (they are not in the cycle)"), Hud->GetPanel(), EAquariaHudPanel::None);

	// The help (M35): F1, the panel's content, and the player guide.
	Hud->SetUIHidden(true);
	TestTrue(TEXT("F1 opens the help, showing a hidden UI"), Fire(Keys.ToggleHelp) == 1 && Hud->GetPanel() == EAquariaHudPanel::Help && !Hud->IsUIHidden());
	TestTrue(TEXT("...with how to begin and the controls"), Hud->GetHudState().Help.bAvailable && Hud->GetHudState().Help.Sections.Num() == 7);
	TestTrue(FString::Printf(TEXT("...and the player guide, from Docs in the editor (%s)"), *Hud->GetHelpView().GuidePath),
		Hud->GetHelpView().GuidePath.EndsWith(TEXT("Docs/PLAYER_GUIDE.md")) && FPaths::FileExists(Hud->GetHelpView().GuidePath));
	TestTrue(TEXT("The HUD's hint names F1"), Hud->GetHudState().ControlsHint.ToString().Contains(TEXT("F1 help")));
	TestEqual(TEXT("The help ends with the version in DefaultGame.ini (M36)"), Hud->GetHelpView().Version.ToString(),
		TEXT("AQUARIA ") + GetDefault<UGeneralProjectSettings>()->ProjectVersion);
	Fire(Keys.ToggleSettings);
	TestEqual(TEXT("O from the help opens the settings"), Hud->GetPanel(), EAquariaHudPanel::Settings);
	TestTrue(TEXT("F1 again opens the help"), Fire(Keys.ToggleHelp) == 1 && Hud->GetPanel() == EAquariaHudPanel::Help);
	TestTrue(TEXT("...and once more closes it"), Fire(Keys.ToggleHelp) == 1 && Hud->GetPanel() == EAquariaHudPanel::None);
	Hud->OpenPanel(EAquariaHudPanel::Help);
	Hud->CyclePanel();
	TestEqual(TEXT("Tab from the help closes the panel (it is not in the cycle)"), Hud->GetPanel(), EAquariaHudPanel::None);
	{
		// Tests never start a text editor: the guide is opened through a stand-in.
		const FString RealGuide = Hud->GetHelpView().GuidePath;
		FString Opened;
		Hud->SetGuideForTest(RealGuide, [&Opened](const FString& Path) { Opened = Path; return true; });
		TestTrue(TEXT("The guide is opened"), Hud->OpenGuide() && Opened == RealGuide);
		TestTrue(TEXT("...and the player told"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("opens in your text editor")));
		Hud->SetGuideForTest(RealGuide, [](const FString&) { return false; });
		TestFalse(TEXT("A guide no program opens"), Hud->OpenGuide());
		TestTrue(TEXT("...says where it is"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("No program here opens the player guide; it is ")));
		Opened.Reset();
		Hud->SetGuideForTest(FString(), [&Opened](const FString& Path) { Opened = Path; return true; });
		TestTrue(TEXT("Without a guide nothing is opened"), !Hud->OpenGuide() && Opened.IsEmpty());
		TestTrue(TEXT("...and the player told"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("is not with this copy of the game")));
		// Without a stand-in, a test still opens nothing, and the log says so.
		AddExpectedMessagePlain(TEXT("[AQUARIA] Help: not opening"), ELogVerbosity::Display, EAutomationExpectedMessageFlags::Contains, 1);
		Hud->SetGuideForTest(RealGuide, nullptr);
		TestFalse(TEXT("Under automated tests the system's editor is never started"), Hud->OpenGuide());
	}

	// Message time.
	TestTrue(TEXT("A longer message time is set"), Hud->ChangeSetting(EAquariaSetting::MessageSeconds, 1));
	TestEqual(TEXT("...and the HUD's messages follow"), Hud->FeedbackSeconds, 12.0f);
	TestTrue(TEXT("...shown in the panel"), Hud->GetHudState().Settings.bCanReset);

	// Camera speed: drags and the wheel scale with it.
	const FAquariaOrbitCamera& Orbit = Pawn->GetOrbitCamera();
	Pawn->ResetView();
	FAquariaOrbitCameraState Before = Orbit.GetGoal();
	Fire(Keys.OrbitDrag, FVector(10.0, 0.0, 0.0));
	const double NormalYaw = FMath::FindDeltaAngleDegrees(Before.YawDeg, Orbit.GetGoal().YawDeg);
	TestEqual(TEXT("At normal speed a 10 px drag turns the view 10 x OrbitDegreesPerPixel"), NormalYaw, 10.0 * Controller->OrbitDegreesPerPixel, 1e-9);
	TestTrue(TEXT("The camera is sped up"), Hud->ChangeSetting(EAquariaSetting::CameraSpeed, 1) && Hud->ChangeSetting(EAquariaSetting::CameraSpeed, 1));
	TestEqual(TEXT("...to 150%"), Controller->GetCameraSpeedScale(), 1.5, 1e-9);
	Pawn->ResetView();
	Before = Orbit.GetGoal();
	Fire(Keys.OrbitDrag, FVector(10.0, 0.0, 0.0));
	TestEqual(TEXT("...so the same drag turns it half as far again"), FMath::FindDeltaAngleDegrees(Before.YawDeg, Orbit.GetGoal().YawDeg), 1.5 * NormalYaw, 1e-9);
	Pawn->ResetView();
	Before = Orbit.GetGoal();
	Fire(Keys.Zoom, FVector(-1.0, 0.0, 0.0));
	TestEqual(TEXT("...and a wheel notch zooms 1.5 steps"), Orbit.GetGoal().ArmCm / Before.ArmCm,
		FMath::Pow(Orbit.GetSettings().ZoomStepFactor, -1.5 * Controller->ZoomStepsPerNotch), 1e-9);
	Pawn->ResetView();
	Before = Orbit.GetGoal();
	Fire(Keys.PanDrag, FVector(20.0, 0.0, 0.0));
	const double PanMoved = (Orbit.GetGoal().Focus - Before.Focus).Size();
	const double ExpectedPan = 20.0 / Pawn->GetViewportWidthPixels() * 2.0 * Before.ArmCm * FMath::Tan(FMath::DegreesToRadians(0.5 * Orbit.GetSettings().HorizontalFovDeg));
	TestEqual(TEXT("...while a middle-button drag still follows the mouse"), PanMoved, ExpectedPan, 1e-6);

	// Inverted tilt.
	Pawn->ResetView();
	Before = Orbit.GetGoal();
	Fire(Keys.OrbitDrag, FVector(0.0, 5.0, 0.0));
	const double NormalPitch = Orbit.GetGoal().PitchDeg - Before.PitchDeg;
	TestTrue(TEXT("Up and down are inverted"), Hud->ChangeSetting(EAquariaSetting::InvertCameraY, 1) && Controller->bInvertOrbitPitch);
	Pawn->ResetView();
	Before = Orbit.GetGoal();
	Fire(Keys.OrbitDrag, FVector(0.0, 5.0, 0.0));
	TestTrue(FString::Printf(TEXT("...so the same drag tilts the other way (%.3f, was %.3f)"), Orbit.GetGoal().PitchDeg - Before.PitchDeg, NormalPitch),
		NormalPitch != 0.0 && FMath::IsNearlyEqual(Orbit.GetGoal().PitchDeg - Before.PitchDeg, -NormalPitch, 1e-9));

	// Reduced motion: the view jumps instead of gliding.
	Pawn->ResetView();
	Pawn->Orbit(20.0, 0.0);
	Pawn->Tick(1.0f / 60.0f);
	TestTrue(TEXT("Normally the view glides towards a turn"), FMath::Abs(FMath::FindDeltaAngleDegrees(Orbit.GetCurrent().YawDeg, Orbit.GetGoal().YawDeg)) > 1.0);
	TestTrue(TEXT("Reduced motion is turned on"), Hud->ChangeSetting(EAquariaSetting::ReducedMotion, 1) && Pawn->IsReducedMotion() && Controller->IsReducedMotion());
	Pawn->Orbit(20.0, 0.0);
	Pawn->Tick(1.0f / 60.0f);
	TestTrue(TEXT("...and the view is where it was sent after one frame"), FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(Orbit.GetCurrent().YawDeg, Orbit.GetGoal().YawDeg), 0.0, 1e-6)
		&& FMath::IsNearlyEqual(Orbit.GetCurrent().ArmCm, Orbit.GetGoal().ArmCm, 1e-6));
	Pawn->FocusOnTank(Tank);
	TestTrue(TEXT("...also after the camera turns to a tank"), Orbit.GetSettings().bInstant);
	AAquariaCameraPawn* Other = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (TestNotNull(TEXT("Another camera spawns"), Other))
	{
		Controller->Possess(Other);
		TestTrue(TEXT("...and a camera taken over gets it too"), Other->IsReducedMotion());
		Controller->Possess(Pawn);
	}

	// A problem stays on screen: a report the player did not ask for waits until it has been seen.
	Hud->FeedbackSeconds = 3600.0f; // real seconds: long enough for any machine running the test
	const double StepSeconds = Simulation->GetClock().StepSeconds;
	const int32 StepsToMidnight = FMath::RoundToInt32(AquariaUnits::DayEndSeconds(1) / StepSeconds);
	{
		FAquariaSaveData Brink = Simulation->CaptureSaveData();
		FAquariaLoadReport BrinkReport;
		if (TestTrue(TEXT("The tank has fish"), Brink.Tanks.Num() == 1 && !Brink.Tanks[0].Fish.IsEmpty()))
		{
			Brink.Tanks[0].Fish[0].Health = 1e-4;
			Brink.Tanks[0].Fish[0].Stress = 1.0;
			TestTrue(TEXT("...one of them at the brink"), Simulation->ApplySaveData(Brink, BrinkReport));
		}
	}
	Simulation->RunSteps(2);
	TestTrue(FString::Printf(TEXT("The fish's death is said (%s)"), *Feedback()), Feedback().Contains(TEXT("A fish died")));
	Simulation->RunSteps(StepsToMidnight - 2);
	TestEqual(TEXT("The day is paid at midnight"), Simulation->GetEconomy().History.Num(), 1);
	TestTrue(FString::Printf(TEXT("...but the death stays on screen, not replaced by the day's pay (%s)"), *Feedback()),
		Feedback().Contains(TEXT("A fish died")) && !Feedback().Contains(TEXT("Day 1 is over")));
	TestTrue(TEXT("Taking the dead fish out is said at once"), Hud->RemoveDeadFish() == 1 && Feedback().Contains(TEXT("Took out 1 dead fish")));

	// A day report the player turned off: the day is still paid and kept, but not said.
	TestTrue(TEXT("Day reports are turned off"), Hud->ChangeSetting(EAquariaSetting::DayReports, 1) && !Hud->GetSettings().bDayReports);
	Simulation->RunSteps(FMath::RoundToInt32(AquariaUnits::DayEndSeconds(2) / StepSeconds) - StepsToMidnight);
	TestEqual(TEXT("The next day is paid"), Simulation->GetEconomy().History.Num(), 2);
	TestFalse(FString::Printf(TEXT("...without a message (%s)"), *Feedback()), Feedback().Contains(TEXT("Day 2 is over")));
	Hud->OpenPanel(EAquariaHudPanel::Finance);
	TestEqual(TEXT("...and the Finance panel keeps it"), Hud->GetHudState().Finance.Days.Num(), 2);

	// High contrast and sizes reach the HUD's display.
	TestTrue(TEXT("High contrast is turned on"), Hud->ChangeSetting(EAquariaSetting::HighContrast, 1) && Hud->ChangeSetting(EAquariaSetting::TextSize, 1)
		&& Hud->ChangeSetting(EAquariaSetting::UiScale, 1));
	Hud->RefreshNow();
	const FAquariaHudDisplay& Display = Hud->GetHudState().Display;
	TestTrue(TEXT("...and the HUD draws with it, larger"), Display.bHighContrast && Display.TextScale == AquariaSettings::GetTextScale(EAquariaTextSize::Large)
		&& FMath::IsNearlyEqual(Display.UiScale, 1.1, 1e-9));

	// Reset brings everything back.
	TestTrue(TEXT("Reset puts every setting back"), Hud->ResetSettings() && Settings->GetSettings() == FAquariaSettings());
	TestEqual(TEXT("...and says so"), Feedback(), FString(TEXT("Every setting is back to its default.")));
	TestTrue(TEXT("...the camera too"), Controller->GetCameraSpeedScale() == 1.0 && !Controller->bInvertOrbitPitch && !Pawn->IsReducedMotion() && !Orbit.GetSettings().bInstant);
	TestTrue(TEXT("...and the messages"), Hud->FeedbackSeconds == 8.0f && !Hud->GetHudState().Display.bHighContrast);
	TestFalse(TEXT("A second reset has nothing to do"), Hud->ResetSettings());
	TestEqual(TEXT("...and says so"), Feedback(), FString(TEXT("Every setting is already at its default.")));
	TestFalse(TEXT("A setting that cannot step further does not change"), Hud->ChangeSetting(EAquariaSetting::TextSize, 1) && Hud->ChangeSetting(EAquariaSetting::TextSize, 1)
		&& Hud->ChangeSetting(EAquariaSetting::TextSize, 1));

	// The display (M31), through test hooks in place of the window: a change waits to be kept.
	TestFalse(TEXT("Keep with nothing waiting does nothing"), Hud->KeepDisplay());
	TestEqual(TEXT("...and says so"), Feedback(), FString(TEXT("No display change is waiting to be kept.")));
	TArray<FAquariaDisplayPlan> Applied;
	double Now = 50.0;
	FAquariaDisplayTestHooks Hooks;
	Hooks.Apply = [&Applied](const FAquariaDisplayPlan& Plan, AquariaDisplay::EApply) { Applied.Add(Plan); };
	Hooks.Now = [&Now]() { return Now; };
	Settings->SetDisplayTestHooks(Hooks);
	Hud->OpenPanel(EAquariaHudPanel::Settings);
	TestTrue(TEXT("Fullscreen is chosen in the panel"), Hud->ChangeSetting(EAquariaSetting::WindowMode, 1) && Applied.Num() == 1);
	TestTrue(TEXT("...and the panel asks to keep it"), Hud->GetHudState().Settings.bDisplayPending
		&& Hud->GetHudState().Settings.DisplayQuestion.ToString().Contains(TEXT("goes back to Borderless, 1920 × 1080 in 15 s")));
	Now += 3.2;
	Hud->RefreshNow();
	TestTrue(TEXT("...counting down"), Hud->GetHudState().Settings.DisplayQuestion.ToString().Contains(TEXT("in 12 s")));
	TestTrue(TEXT("Keep keeps it"), Hud->KeepDisplay() && !Hud->GetHudState().Settings.bDisplayPending);
	TestEqual(TEXT("...and says so"), Feedback(), FString(TEXT("The display is kept: Fullscreen, 1920 × 1080.")));
	TestTrue(TEXT("Windowed is chosen, then Go back"), Hud->ChangeSetting(EAquariaSetting::WindowMode, 1) && Hud->RevertDisplay()
		&& Hud->GetSettings().WindowMode == EAquariaWindowMode::Fullscreen);
	TestEqual(TEXT("...which says where it went"), Feedback(), FString(TEXT("The display is back to Fullscreen, 1920 × 1080.")));
	TestTrue(TEXT("Windowed is chosen and left"), Hud->ChangeSetting(EAquariaSetting::WindowMode, 1));
	Now += AquariaDisplay::ConfirmSeconds;
	TestTrue(TEXT("...going back when its time is up"), Settings->CheckDisplayConfirm() && Hud->GetSettings().WindowMode == EAquariaWindowMode::Fullscreen);
	TestEqual(TEXT("...which the HUD says"), Feedback(), FString(TEXT("The display went back to Fullscreen, 1920 × 1080: it was not kept within 15 seconds.")));
	TestTrue(TEXT("...with Applied each time"), Applied.Num() == 5);
	Settings->SetDisplayTestHooks({});
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraViewsWorldTest, "Aquaria.World.CameraViews", AquariaTest::Flags)

bool FAquariaCameraViewsWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	const FContent Content;
	AAquariaTankActor* Tank = GetSimulation(World.Get()) ? SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0))) : nullptr;
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Pawn->FocusOnTank(Tank);
	int32 ModeChanges = 0;
	const FDelegateHandle Counter = Pawn->OnCameraModeChanged.AddLambda([&ModeChanges]() { ++ModeChanges; });
	TestTrue(TEXT("The controller listens to its camera"), Pawn->OnCameraModeChanged.IsBoundToObject(Controller));
	auto Refreshed = [Hud]() -> const FAquariaHudState& { Hud->RefreshNow(); return Hud->GetHudState(); };
	TestEqual(TEXT("The camera starts at the front"), Pawn->GetView(), EAquariaCameraView::Front);
	TestEqual(TEXT("...so the View button offers the top view next"), Refreshed().NextCameraView.ToString(), FString(TEXT("top")));
	TestFalse(TEXT("...and nothing drifts"), Refreshed().bCameraDrifting);

	Controller->InitInputSystem();
	const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Controller->InputComponent);
	const FAquariaInputSet& Keys = Controller->GetInputSet();
	struct FTriggeredInstance : FInputActionInstance
	{
		FTriggeredInstance(const UInputAction* InAction, const FVector& InValue)
			: FInputActionInstance(InAction)
		{
			Value = FInputActionValue(InAction->ValueType, InValue);
			TriggerEvent = ETriggerEvent::Triggered;
		}
	};
	auto Fire = [Input](const UInputAction* Action, const FVector& Value = FVector::ZeroVector)
	{
		int32 Fired = 0;
		if (!Input || !Action)
		{
			return Fired;
		}
		const FTriggeredInstance Instance(Action, Value);
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
		{
			if (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Triggered)
			{
				Binding->Execute(Instance);
				++Fired;
			}
		}
		return Fired;
	};
	if (!TestNotNull(TEXT("The controller binds its actions"), Input) || !TestTrue(TEXT("...all of them"), Keys.IsComplete()))
	{
		Pawn->OnCameraModeChanged.Remove(Counter);
		World.End(*this);
		return false;
	}

	// C goes through the views, saying each.
	const FAquariaOrbitCamera& Orbit = Pawn->GetOrbitCamera();
	TestTrue(TEXT("C turns the camera to the top view"), Fire(Keys.NextView) == 1 && Pawn->GetView() == EAquariaCameraView::Top);
	TestTrue(TEXT("...gliding there"), Orbit.GetGoal().PitchDeg == Orbit.GetSettings().MinPitchDeg && Orbit.GetCurrent().PitchDeg > Orbit.GetGoal().PitchDeg);
	TestTrue(TEXT("...saying so"), Refreshed().Feedback.ToString().StartsWith(TEXT("Top view")));
	TestEqual(TEXT("...and the View button now offers the left side"), Refreshed().NextCameraView.ToString(), FString(TEXT("left side")));
	World.Tick(5.0);
	TestTrue(TEXT("The drawn camera reaches the view"), Orbit.SatisfiesLimits(Orbit.GetCurrent()) && FMath::IsNearlyEqual(Orbit.GetCurrent().PitchDeg, Orbit.GetGoal().PitchDeg, 1e-3)
		&& Pawn->GetCamera()->GetComponentLocation().Equals(Orbit.GetCurrent().GetCameraLocation(), 1e-3));
	TestTrue(TEXT("C again: the left side"), Fire(Keys.NextView) == 1 && Pawn->GetView() == EAquariaCameraView::Left && Refreshed().Feedback.ToString().StartsWith(TEXT("Left side view")));
	TestTrue(TEXT("...the right side"), Fire(Keys.NextView) == 1 && Pawn->GetView() == EAquariaCameraView::Right);
	TestTrue(TEXT("...and the front again"), Fire(Keys.NextView) == 1 && Pawn->GetView() == EAquariaCameraView::Front && Refreshed().Feedback.ToString() == TEXT("Front view."));
	TestEqual(TEXT("Each view told the HUD"), ModeChanges, 4);

	// The toolbar's View button does what C does.
	TSharedPtr<SAquariaHud> Widget = Hud->GetHudWidget();
	if (TestTrue(TEXT("The Slate UI exists"), Widget.IsValid()))
	{
		const TArray<FString> Texts = Widget->CollectTexts();
		TestTrue(TEXT("The toolbar shows View and Drift"), Texts.Contains(TEXT("View")) && Texts.Contains(TEXT("Drift")));
		FAquariaHudAction NextView;
		NextView.Kind = FAquariaHudAction::EKind::NextCameraView;
		TestTrue(TEXT("The View button turns the camera to the top view"), Widget->HandleAction(NextView) && Pawn->GetView() == EAquariaCameraView::Top);
	}

	// V: the drift, which any camera move stops.
	ModeChanges = 0;
	TestTrue(TEXT("V starts the drift"), Fire(Keys.ToggleDrift) == 1 && Pawn->IsDrifting());
	TestTrue(TEXT("...saying how it stops"), Refreshed().Feedback.ToString().StartsWith(TEXT("Drift:")) && Refreshed().bCameraDrifting);
	const double YawBefore = Orbit.GetGoal().YawDeg;
	World.Tick(2.0);
	TestTrue(TEXT("...and the camera sways"), !FMath::IsNearlyEqual(Orbit.GetGoal().YawDeg, YawBefore, 1e-3) && Orbit.SatisfiesLimits(Orbit.GetCurrent()));
	TestTrue(TEXT("Orbiting with Q/E stops it"), Fire(Keys.OrbitKeys, FVector(1.0, 0.0, 0.0)) == 1 && !Pawn->IsDrifting());
	TestFalse(TEXT("...which the toolbar shows"), Refreshed().bCameraDrifting);
	TestEqual(TEXT("Starting and stopping each told the HUD"), ModeChanges, 2);
	TestTrue(TEXT("V again starts it"), Fire(Keys.ToggleDrift) == 1 && Pawn->IsDrifting());
	TestTrue(TEXT("...and V stops it, saying so"), Fire(Keys.ToggleDrift) == 1 && !Pawn->IsDrifting() && Refreshed().Feedback.ToString() == TEXT("Drift stopped."));
	TestTrue(TEXT("A drift carries on round the next aquarium in view"), (Pawn->SetDrifting(true), Pawn->FocusOnTank(Tank), Pawn->IsDrifting()));
	TestTrue(TEXT("R (reset) stops it"), Fire(Keys.ResetView) == 1 && !Pawn->IsDrifting());
	if (Widget.IsValid())
	{
		FAquariaHudAction Drift;
		Drift.Kind = FAquariaHudAction::EKind::ToggleCameraDrift;
		TestTrue(TEXT("The Drift button starts it"), Widget->HandleAction(Drift) && Pawn->IsDrifting());
		Hud->RefreshNow();
		TestTrue(TEXT("...and is lit while it runs"), Widget->GetState().bCameraDrifting);
		TestTrue(TEXT("...and stops it"), Widget->HandleAction(Drift) && !Pawn->IsDrifting());

		// Enter: the HUD's buttons by keyboard (M25), reaching the controller as clicks do.
		Hud->OpenPanel(EAquariaHudPanel::Water);
		TestTrue(TEXT("Enter gives the keyboard to the HUD"), Fire(Keys.FocusHud) == 1 && Widget->IsKeyboardNavigating());
		TestTrue(TEXT("...on the open panel"), Widget->GetFocusedControlId().StartsWith(TEXT("panel:")));
		const FKeyEvent Tab(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0);
		for (int32 Step = 0; Step < 200 && Widget->GetFocusedControlLabel().ToString() != TEXT("Drift"); ++Step)
		{
			Widget->HandleNavigationKey(Tab);
		}
		TestEqual(TEXT("Tab reaches the toolbar's Drift"), Widget->GetFocusedControlLabel().ToString(), FString(TEXT("Drift")));
		TestTrue(TEXT("...and Enter starts the drift"), Widget->HandleNavigationKey(FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0)) && Pawn->IsDrifting());
		TestTrue(TEXT("...keeping the keyboard on it through the HUD's refresh"), (Hud->RefreshNow(), Widget->GetFocusedControlLabel().ToString() == TEXT("Drift")));
		Pawn->SetDrifting(false);
		Hud->SetUIHidden(true);
		TestFalse(TEXT("Hiding the UI ends keyboard navigation"), Widget->IsKeyboardNavigating());
		TestTrue(TEXT("Enter with the UI hidden says how to show it"), Fire(Keys.FocusHud) == 1 && !Widget->IsKeyboardNavigating()
			&& Refreshed().Feedback.ToString() == TEXT("The interface is hidden: H shows it."));
		Hud->SetUIHidden(false);
	}
	Pawn->OnCameraModeChanged.Remove(Counter);
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSoundWorldTest, "Aquaria.World.Sound", AquariaTest::Flags)

bool FAquariaSoundWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSettingsSubsystem* SoundSettings = UAquariaSettingsSubsystem::Find(World.Get());
	if (!Simulation || !TestNotNull(TEXT("The game instance keeps the settings"), SoundSettings))
	{
		World.End(*this);
		return false;
	}
	// The filter's pump wears out in 4 h of running, so it fails here (M16).
	const FContent Content;
	Content.Filter->Spec.PumpLifeHours = 4.0;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()) || !TestNotNull(TEXT("The player controller spawns"), Controller)
		|| !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud))
	{
		World.End(*this);
		return false;
	}
	Controller->Possess(Pawn);
	Pawn->FocusOnTank(Tank);
	const FGuid TankId = Tank->GetActiveTankId();
	auto State = [&]() { return Simulation->FindTank(TankId); };

	// The aquarium's sources.
	UAquariaTankSoundscape* Sounds = Tank->GetSounds();
	if (!TestNotNull(TEXT("A running aquarium has its sound"), Sounds))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("...started, attached to the tank"), Sounds->IsStarted() && Sounds->IsRegistered() && Sounds->GetAttachParent() == Tank->GetRootComponent()
		&& Sounds->GetRelativeTransform().Equals(FTransform::Identity));
	auto Voice = [Sounds](EAquariaTankVoice Which) { return Sounds->GetVoice(Which); };
	bool bVoices = true;
	for (int32 Index = 0; Index < static_cast<int32>(EAquariaTankVoice::Count); ++Index)
	{
		const UAquariaSynthComponent* Each = Voice(static_cast<EAquariaTankVoice>(Index));
		bVoices &= Each && Each->IsRegistered() && Each->GetAttachParent() == Sounds && Each->bAllowSpatialization && !Each->bIsUISound && Each->bOverrideAttenuation
			&& Each->AttenuationOverrides.bAttenuate && Each->AttenuationOverrides.bSpatialize
			&& Each->AttenuationOverrides.AttenuationShapeExtents.X == AquariaTankSounds::InnerRadiusCm && Each->AttenuationOverrides.FalloffDistance == AquariaTankSounds::FalloffCm;
	}
	TestTrue(TEXT("...four sources, each spatialized, heard in full within 3 m and fading over 9 m more"), bVoices);
	const FAquariaTankSoundPlaces Places = Tank->GetSoundPlaces();
	TestTrue(TEXT("The water is heard from its centre, the filter from its body, the bubbles from the stone and the feeder from its drum"),
		Places.Water.Equals(Tank->Setup.Geometry.GetWaterBox().GetCenter()) && Places.Filter.Equals(Tank->GetFilterLayout().CanisterCenter)
		&& Places.Air.Equals(Tank->GetAirPumpLayout().Stone) && Places.Feeder.Equals(Tank->GetFeederLayout().DrumCenter) && !Places.Filter.Equals(Places.Water, 1.0));
	bool bPlaced = true;
	for (int32 Index = 0; Index < static_cast<int32>(EAquariaTankVoice::Count); ++Index)
	{
		const EAquariaTankVoice Which = static_cast<EAquariaTankVoice>(Index);
		bPlaced &= Voice(Which) && Voice(Which)->GetRelativeLocation().Equals(Places.Get(Which));
	}
	TestTrue(TEXT("...each source placed there"), bPlaced);

	// The levels follow the state.
	Simulation->RunSteps(5);
	const FAquariaTankSoundLevels Running = Sounds->GetLevels();
	TestTrue(TEXT("Once it steps, the filter's motor hums and its water runs back"), Running.Hum == 1.0f && Running.Trickle > 0.0f && Running.Water > AquariaTankSounds::StillWater);
	TestTrue(TEXT("...the levels its state gives"), State() && Running == AquariaTankSounds::ComputeLevels(*State()));
	TestTrue(TEXT("...passed to its sources"), Voice(EAquariaTankVoice::Filter)->GetLevel(EAquariaSynthParam::Hum) == 1.0f
		&& Voice(EAquariaTankVoice::Filter)->GetLevel(EAquariaSynthParam::Trickle) == Running.Trickle
		&& Voice(EAquariaTankVoice::Water)->GetLevel(EAquariaSynthParam::Water) == Running.Water);
	TestEqual(TEXT("The setup's air pump is off: no bubbles"), Voice(EAquariaTankVoice::Air)->GetLevel(EAquariaSynthParam::BubbleRate), 0.0f);
	const FGuid PumpId = AquariaTankSetup::MakeAirPumpId(TankId);
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Always);
	const double Airflow = State() && State()->AirPumps.Num() == 1 ? State()->AirPumps[0].GetEffectiveAirflowLph() : 0.0;
	TestTrue(FString::Printf(TEXT("Switched on, its bubbles are heard at once, as they are drawn (%.0f L/h)"), Airflow), Airflow > 0.0
		&& Voice(EAquariaTankVoice::Air)->GetLevel(EAquariaSynthParam::BubbleRate) == static_cast<float>(Airflow * AquariaTankSounds::BubblesPerLph)
		&& Tank->GetBubblesMesh() && Tank->GetBubblesMesh()->GetInstanceCount() > 0);
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Off);
	TestEqual(TEXT("...and stop when it is off"), Voice(EAquariaTankVoice::Air)->GetLevel(EAquariaSynthParam::BubbleRate), 0.0f);

	// Feedings.
	const int32 Plops = Voice(EAquariaTankVoice::Water)->GetCueCount(EAquariaSynthCue::Plop);
	FAquariaFeedResult Fed;
	TestTrue(TEXT("Food from the hand lands on the water: three pieces are heard"), Simulation->FeedTank(TankId, 20.0, Fed) && Fed.FoodMg > 0.0
		&& Voice(EAquariaTankVoice::Water)->GetCueCount(EAquariaSynthCue::Plop) == Plops + 3);
	UAquariaSynthComponent* Ui = Hud->GetUiSound();
	if (!TestNotNull(TEXT("The HUD has the interface's sound"), Ui))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("...not spatialized, heard while paused"), Ui->IsRegistered() && Ui->bIsUISound && !Ui->bAllowSpatialization);
	const int32 Reports = Ui->GetCueCount(EAquariaSynthCue::Report);
	TestTrue(TEXT("The setup's feeder is switched on"), Simulation->SetFeederPowered(TankId, AquariaTankSetup::MakeFeederId(TankId), true));
	Simulation->RunSteps(130); // 09:05 -> 11:15, past its 11:00 feeding
	TestEqual(TEXT("The feeder's drum is heard turning once"), Voice(EAquariaTankVoice::Feeder)->GetCueCount(EAquariaSynthCue::FeederTick), 1);
	TestEqual(TEXT("...and the feeding's report chimes, once"), Ui->GetCueCount(EAquariaSynthCue::Report), Reports + 1);
	// A message the player cannot see does not chime.
	const FGuid FeederId = AquariaTankSetup::MakeFeederId(TankId);
	Hud->SetUIHidden(true);
	TestTrue(TEXT("The feeder is set to feed at 11:30"), Simulation->SetFeederSchedule(TankId, FeederId, { 11.5 }));
	Simulation->RunSteps(30); // -> 11:45
	TestEqual(TEXT("With the interface hidden, the feeder is heard"), Voice(EAquariaTankVoice::Feeder)->GetCueCount(EAquariaSynthCue::FeederTick), 2);
	TestEqual(TEXT("...and its report, not shown, does not chime"), Ui->GetCueCount(EAquariaSynthCue::Report), Reports + 1);
	Hud->SetUIHidden(false);

	// The volumes.
	auto VolumeOf = [](const UAquariaSynthComponent* Each) { return Each ? Each->GetLevel(EAquariaSynthParam::Volume) : -1.0f; };
	TestTrue(TEXT("At the defaults every source plays at the master volume, 80%"), VolumeOf(Voice(EAquariaTankVoice::Water)) == 0.8f && VolumeOf(Voice(EAquariaTankVoice::Filter)) == 0.8f
		&& VolumeOf(Ui) == 0.8f);
	TestTrue(TEXT("The volume is turned down to 70%"), Hud->ChangeSetting(EAquariaSetting::MasterVolume, -1));
	TestTrue(TEXT("...and the equipment's to 90%"), Hud->ChangeSetting(EAquariaSetting::EquipmentVolume, -1));
	TestTrue(TEXT("...and the interface's to 50%"), Hud->ChangeSetting(EAquariaSetting::InterfaceVolume, -1) && Hud->ChangeSetting(EAquariaSetting::InterfaceVolume, -1)
		&& Hud->ChangeSetting(EAquariaSetting::InterfaceVolume, -1) && Hud->ChangeSetting(EAquariaSetting::InterfaceVolume, -1) && Hud->ChangeSetting(EAquariaSetting::InterfaceVolume, -1));
	AddInfo(FString::Printf(TEXT("Volumes: water %.3f, bubbles %.3f, filter %.3f, feeder %.3f, interface %.3f"), VolumeOf(Voice(EAquariaTankVoice::Water)),
		VolumeOf(Voice(EAquariaTankVoice::Air)), VolumeOf(Voice(EAquariaTankVoice::Filter)), VolumeOf(Voice(EAquariaTankVoice::Feeder)), VolumeOf(Ui)));
	TestTrue(TEXT("The water and bubbles follow at once: 70%"), FMath::IsNearlyEqual(VolumeOf(Voice(EAquariaTankVoice::Water)), 0.7f, 1e-5f)
		&& FMath::IsNearlyEqual(VolumeOf(Voice(EAquariaTankVoice::Air)), 0.7f, 1e-5f));
	TestTrue(TEXT("...the filter and feeder: 63%"), FMath::IsNearlyEqual(VolumeOf(Voice(EAquariaTankVoice::Filter)), 0.63f, 1e-5f)
		&& FMath::IsNearlyEqual(VolumeOf(Voice(EAquariaTankVoice::Feeder)), 0.63f, 1e-5f));
	TestTrue(TEXT("...the interface: 35%"), FMath::IsNearlyEqual(VolumeOf(Ui), 0.35f, 1e-5f));
	TestTrue(TEXT("Mute silences every source"), Hud->ChangeSetting(EAquariaSetting::Mute, 1) && VolumeOf(Voice(EAquariaTankVoice::Water)) == 0.0f
		&& VolumeOf(Voice(EAquariaTankVoice::Feeder)) == 0.0f && VolumeOf(Ui) == 0.0f);
	TestTrue(TEXT("...and unmuting brings the volumes back"), Hud->ChangeSetting(EAquariaSetting::Mute, 1) && FMath::IsNearlyEqual(VolumeOf(Voice(EAquariaTankVoice::Filter)), 0.63f, 1e-5f)
		&& FMath::IsNearlyEqual(VolumeOf(Ui), 0.35f, 1e-5f));

	// The interface's buttons.
	const TSharedPtr<SAquariaHud> Widget = Hud->GetHudWidget();
	if (TestTrue(TEXT("The HUD widget is up"), Widget.IsValid()))
	{
		const int32 Clicks = Ui->GetCueCount(EAquariaSynthCue::Click);
		const int32 Arms = Ui->GetCueCount(EAquariaSynthCue::Arm);
		Widget->HandleAction(FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel::Water));
		TestTrue(TEXT("A button used clicks"), Ui->GetCueCount(EAquariaSynthCue::Click) == Clicks + 1 && Hud->GetPanel() == EAquariaHudPanel::Water);
		FAquariaHudAction Close = FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel::None);
		Close.bNeedsConfirmation = true;
		Widget->HandleAction(Close);
		TestTrue(TEXT("One that asks to be confirmed sounds armed, not clicked"), Ui->GetCueCount(EAquariaSynthCue::Arm) == Arms + 1
			&& Ui->GetCueCount(EAquariaSynthCue::Click) == Clicks + 1 && Hud->GetPanel() == EAquariaHudPanel::Water);
		Widget->HandleAction(Close);
		TestTrue(TEXT("...not again for a double-click's second half, which leaves it armed"), Ui->GetCueCount(EAquariaSynthCue::Arm) == Arms + 1
			&& Ui->GetCueCount(EAquariaSynthCue::Click) == Clicks + 1 && Hud->GetPanel() == EAquariaHudPanel::Water);
		FPlatformProcess::Sleep(0.45f);
		Widget->HandleAction(Close);
		TestTrue(TEXT("...and clicks when confirmed"), Ui->GetCueCount(EAquariaSynthCue::Click) == Clicks + 2 && Ui->GetCueCount(EAquariaSynthCue::Arm) == Arms + 1
			&& Hud->GetPanel() == EAquariaHudPanel::None);
	}

	// The pump wears: it sounds rough, then falls silent when it fails, and the failure chimes.
	const double Condition = State() && State()->Filters.Num() == 1 ? State()->Filters[0].PumpCondition : -1.0;
	const float Rough = Voice(EAquariaTankVoice::Filter)->GetLevel(EAquariaSynthParam::Roughness);
	AddInfo(FString::Printf(TEXT("After 2.75 h the pump's condition is %.3f and it sounds %.3f rough"), Condition, Rough));
	TestTrue(TEXT("Past half its life, the pump sounds worn"), Condition > 0.0 && Condition < AquariaTankSounds::RoughBelowCondition && Rough > 0.0f
		&& Rough == AquariaTankSounds::ComputeLevels(*State()).Roughness);
	const int32 Problems = Ui->GetCueCount(EAquariaSynthCue::Problem);
	const int32 ReportsBeforeFailure = Ui->GetCueCount(EAquariaSynthCue::Report);
	// The feeder feeds at 13:30 in the same steps as the pump fails (13:00): its report is said, then the failure.
	TestTrue(TEXT("The feeder is set to feed at 13:30"), Simulation->SetFeederSchedule(TankId, FeederId, { 13.5 }));
	Simulation->RunSteps(150); // 11:50 -> 14:20
	const FAquariaTankSoundLevels Failed = Sounds->GetLevels();
	TestTrue(TEXT("Once it fails the motor is silent, nothing runs back and the water is still"), State() && State()->Filters.Num() == 1 && State()->Filters[0].HasPumpFailed()
		&& Failed.Hum == 0.0f && Failed.Trickle == 0.0f && Failed.Water == AquariaTankSounds::StillWater
		&& Voice(EAquariaTankVoice::Filter)->GetLevel(EAquariaSynthParam::Hum) == 0.0f);
	TestEqual(TEXT("The feeder fed in those steps"), Voice(EAquariaTankVoice::Feeder)->GetCueCount(EAquariaSynthCue::FeederTick), 3);
	TestTrue(TEXT("...and the failure chimes, once, for the problem shown: not for the report it replaced"), Ui->GetCueCount(EAquariaSynthCue::Problem) == Problems + 1
		&& Ui->GetCueCount(EAquariaSynthCue::Report) == ReportsBeforeFailure);

	// A tank taken away stops its sound.
	TestTrue(TEXT("A running aquarium's sound follows the settings"), SoundSettings->OnSettingsChanged.IsBoundToObject(Sounds));
	const TWeakObjectPtr<UAquariaTankSoundscape> WeakSounds = Sounds;
	Tank->Destroy();
	const UAquariaTankSoundscape* After = WeakSounds.Get(true);
	TestTrue(TEXT("An aquarium taken away stops its sound, and no longer follows the settings"), (!After || !After->IsStarted())
		&& !SoundSettings->OnSettingsChanged.IsBoundToObject(Sounds));

	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWaterEffectsWorldTest, "Aquaria.World.WaterEffects", AquariaTest::Flags)

bool FAquariaWaterEffectsWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	UAquariaSettingsSubsystem* Settings = UAquariaSettingsSubsystem::Find(World.Get());
	if (!Simulation || !TestNotNull(TEXT("The game instance keeps the settings"), Settings))
	{
		World.End(*this);
		return false;
	}
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();
	auto State = [&]() { return Simulation->FindTank(TankId); };
	auto Expected = [&]() { return State() ? AquariaWaterEffects::ComputeEffects(*State(), Simulation->GetTuning()) : FAquariaWaterEffectLevels(); };
	UAquariaWaterEffectsComponent* Effects = Tank->GetWaterEffects();
	const UDecalComponent* Decal = Tank->GetCausticsDecal();
	if (!TestNotNull(TEXT("The tank has its water effects"), Effects) || !TestNotNull(TEXT("...and its ripples' decal"), Decal) || !TestNotNull(TEXT("...and its specks"), Tank->GetMotesMesh()))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("They start with the tank"), Effects->IsStarted());

	// Where they are.
	const FAquariaWaterEffectsPlaces Places = Tank->GetWaterEffectsPlaces();
	const FBox Water = Tank->Setup.Geometry.GetWaterBox();
	TestTrue(TEXT("In the water, with the air stone's place"), Places.Water.Equals(Water) && Places.bHasStone && Places.Stone.Equals(Tank->GetAirPumpLayout().Stone)
		&& !Places.bStoneInTube && Effects->GetPlaces() == Places);
	const double FilterY = Tank->GetFilterLayout().CanisterCenter.Y;
	AddInfo(FString::Printf(TEXT("The filter is at Y %.1f cm, the water %.1f to %.1f"), FilterY, Water.Min.Y, Water.Max.Y));
	TestTrue(TEXT("The filter sits towards one end of the tank's length"), FMath::Abs(FilterY - Water.GetCenter().Y) > 0.25 * Water.GetSize().Y);
	TestEqual(TEXT("...and its flow runs along the top away from that end"), Places.TopFlowDirection, FilterY > Water.GetCenter().Y ? -1.0 : 1.0);
	const FVector DecalAxis = Decal->GetRelativeRotation().RotateVector(FVector::ForwardVector);
	TestTrue(TEXT("The ripples are projected straight down onto the bottom, over the water's floor, inside the glass"),
		DecalAxis.Equals(FVector(0.0, 0.0, -1.0), 1e-6) && FMath::IsNearlyEqual(Decal->DecalSize.Z, 0.5 * Water.GetSize().X - 0.5, 1e-6)
		&& FMath::IsNearlyEqual(Decal->DecalSize.Y, 0.5 * Water.GetSize().Y - 0.5, 1e-6)
		&& Decal->GetRelativeLocation().Z - Decal->DecalSize.X < Water.Min.Z && Decal->GetRelativeLocation().Z + Decal->DecalSize.X >= Water.Max.Z - 1e-6);

	// The levels follow the state.
	Simulation->RunSteps(5); // 09:00 -> 09:05
	FAquariaWaterEffectLevels Levels = Effects->GetLevels();
	TestTrue(TEXT("Once it steps, its levels are its state's"), Levels == Expected());
	TestTrue(TEXT("...the filter turning the water"), Levels.Circulation > 0.0f && Effects->GetMotes().GetShare() == Levels.Circulation);
	const FVector TopFlow = Effects->GetMotes().GetFlowVelocity(FVector(Water.GetCenter().X, Water.GetCenter().Y, Water.Max.Z));
	TestTrue(FString::Printf(TEXT("...along the top at the middle, away from the filter along the tank's length (%.2f cm/s)"), TopFlow.Y),
		TopFlow.Y * (FilterY > Water.GetCenter().Y ? -1.0 : 1.0) > 0.0 && TopFlow.X == 0.0);
	TestTrue(FString::Printf(TEXT("...%d specks in its water, drawn"), Levels.Motes), Levels.Motes > 0 && Effects->GetMotes().GetMotes().Num() == Levels.Motes
		&& Tank->GetMotesMesh()->GetInstanceCount() == Levels.Motes);
	TestTrue(TEXT("At 09:05 its light is off: no ripples"), Levels.Caustics == 0.0f && Effects->GetCausticsStrength() == 0.0f && !Decal->IsVisible());
	TestTrue(TEXT("The specks move by the component's tick"), Effects->IsComponentTickEnabled());
	const FVector Before = Effects->GetMotes().GetMotes()[0].Position;
	AdvanceEffects(Tank, 1.0);
	Effects->Advance(0.5 * AquariaWaterMotion::StepSeconds);
	FTransform Drawn;
	Tank->GetMotesMesh()->GetInstanceTransform(0, Drawn, /*bWorldSpace*/ false);
	const FAquariaMoteField::FMote& First = Effects->GetMotes().GetMotes()[0];
	TestTrue(TEXT("...each advance moving them on and redrawing them, grown in, between their last two steps"), !First.Position.Equals(Before, 1e-6)
		&& FMath::IsNearlyEqual(Effects->GetMotes().GetBlend(), 0.5, 1e-9) && Drawn.GetLocation().Equals(FMath::Lerp(First.Previous, First.Position, 0.5), 1e-3)
		&& !First.Previous.Equals(First.Position, 1e-6) && Drawn.GetScale3D().X > 0.0);
	FTransform DrawnBefore = Drawn;
	Effects->Advance(0.25 * AquariaWaterMotion::StepSeconds);
	FTransform DrawnPrevious;
	Tank->GetMotesMesh()->GetInstanceTransform(0, Drawn, /*bWorldSpace*/ false);
	TestTrue(TEXT("...and a frame later the renderer has where each was drawn before: their motion"),
		Tank->GetMotesMesh()->GetInstancePrevTransform(0, DrawnPrevious, /*bWorldSpace*/ false) && DrawnPrevious.GetLocation().Equals(DrawnBefore.GetLocation(), 1e-3)
		&& !Drawn.GetLocation().Equals(DrawnBefore.GetLocation(), 1e-6));

	// Bubbles, at the rate heard.
	const FGuid PumpId = AquariaTankSetup::MakeAirPumpId(TankId);
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Always);
	const int32 Rising = Tank->GetBubblesMesh()->GetInstanceCount();
	TestTrue(FString::Printf(TEXT("An air pump switched on: %d bubbles rise at once, at the rate heard (%.1f a second)"), Rising, Effects->GetBubbles().GetRate()),
		Rising > 0 && Rising == Effects->GetBubbles().GetBubbles().Num() && Tank->GetSounds()
		&& Effects->GetBubbles().GetRate() == Tank->GetSounds()->GetLevels().BubbleRate && Effects->GetBubbles().GetRate() > 0.0);
	{
		FAquariaWaterEffectLevels Resting = Effects->GetLevels();
		Resting.BubbleRate = 0.0f;
		FAquariaWaterEffectsPlaces Moved = Places;
		Moved.Stone += FVector(0.0, 5.0, 0.0);
		Effects->PlaceEffects(Moved, Resting);
		TestTrue(TEXT("Its stone moved with a pump that does not run now: no column of bubbles"), Effects->GetBubbles().GetBubbles().IsEmpty()
			&& Effects->GetBubbles().GetRate() == 0.0 && Tank->GetBubblesMesh()->GetInstanceCount() == 0);
		Effects->PlaceEffects(Places, Expected());
		TestTrue(TEXT("...moved back with it running: the column at once"), Tank->GetBubblesMesh()->GetInstanceCount() > 0);
	}
	Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Off);
	TestTrue(TEXT("Switched off, those rising carry on"), Tank->GetBubblesMesh()->GetInstanceCount() > 0 && Effects->GetBubbles().GetRate() == 0.0);
	AdvanceEffects(Tank, 3.0);
	TestEqual(TEXT("...until they reach the surface"), Tank->GetBubblesMesh()->GetInstanceCount(), 0);

	// Cloudy water shows more specks.
	{
		FAquariaSaveData Cloudy = Simulation->CaptureSaveData();
		FAquariaTankState* CloudyTank = Cloudy.Tanks.FindByPredicate([&TankId](const FAquariaTankState& Each) { return Each.TankId == TankId; });
		if (TestNotNull(TEXT("The tank is in the captured state"), CloudyTank))
		{
			// Particle clarity e^-1.
			CloudyTank->Water.SuspendedInertMg += Simulation->GetTuning().ClaritySolidsScaleMgPerL * CloudyTank->Water.VolumeL;
			FAquariaLoadReport Report;
			TestTrue(TEXT("A tank with cloudy water loads"), Simulation->ApplySaveData(Cloudy, Report));
		}
	}
	const int32 CloudyMotes = Effects->GetLevels().Motes;
	AddInfo(FString::Printf(TEXT("Specks: %d in the starting water, %d at the particle clarity's e^-1"), Levels.Motes, CloudyMotes));
	TestTrue(TEXT("Loaded with cloudy water, it shows more specks"), CloudyMotes > 2 * Levels.Motes && Effects->GetLevels() == Expected()
		&& Effects->GetMotes().GetMotes().Num() == CloudyMotes);

	// The ripples, once the light is on.
	Simulation->RunSteps(70); // -> past 10:00
	Levels = Effects->GetLevels();
	const UMaterialInstanceDynamic* Ripples = Effects->GetCausticsInstance();
	if (TestNotNull(TEXT("The ripples' material is loaded (Scripts/Editor/BuildEffects.py)"), Ripples))
	{
		float Strength = -1.0f;
		float Speed = -1.0f;
		FLinearColor Tiles;
		FLinearColor Tint;
		UTexture* Pattern = nullptr;
		Ripples->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Strength")), Strength);
		Ripples->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Speed")), Speed);
		Ripples->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tiles")), Tiles);
		Ripples->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), Tint);
		Ripples->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Pattern")), Pattern);
		AddInfo(FString::Printf(TEXT("Lit: ripples %.3f (opacity %.3f), drifting %.4f tiles a second, %.2f x %.2f tiles"), Levels.Caustics, Strength, Speed, Tiles.R, Tiles.G));
		TestTrue(TEXT("Lit, the ripples show, as bright as the water is clear"), Levels.Caustics > 0.0f && Levels == Expected() && Decal->IsVisible()
			&& FMath::IsNearlyEqual(Strength, UAquariaWaterEffectsComponent::CausticsOpacity * Levels.Caustics, 1e-6f));
		TestTrue(TEXT("...drifting with the surface's motion"), FMath::IsNearlyEqual(Speed, UAquariaWaterEffectsComponent::CausticsDriftCmPerS * Levels.SurfaceMotion / UAquariaWaterEffectsComponent::CausticsTileCm, 1e-6f));
		TestTrue(TEXT("...repeating every CausticsTileCm along the tank and across it"), FMath::IsNearlyEqual(Tiles.R, static_cast<float>(2.0 * Decal->DecalSize.Z / UAquariaWaterEffectsComponent::CausticsTileCm), 1e-4f)
			&& FMath::IsNearlyEqual(Tiles.G, static_cast<float>(2.0 * Decal->DecalSize.Y / UAquariaWaterEffectsComponent::CausticsTileCm), 1e-4f));
		TestTrue(TEXT("...the pattern made in code, tinted as the light"), Pattern && Pattern == Effects->GetCausticsPattern() && Effects->GetCausticsPattern()->GetSizeX() == AquariaCaustics::PatternSize
			&& Tint.Equals(UAquariaWaterEffectsComponent::CausticsTint));
		TestTrue(TEXT("...with its mips down to 1 x 1, blended between, so it does not shimmer from afar"), Effects->GetCausticsPattern()->GetNumMips() == FMath::FloorLog2(AquariaCaustics::PatternSize) + 1
			&& Effects->GetCausticsPattern()->Filter == TF_Trilinear);
		FLinearColor Ways;
		Ripples->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Ways")), Ways);
		TestTrue(TEXT("...its two copies drifting the ways the drift is worked out with (GetCausticsDrift)"), FMath::IsNearlyEqual(Ways.R, static_cast<float>(UAquariaWaterEffectsComponent::CausticsFirstWay.X))
			&& FMath::IsNearlyEqual(Ways.G, static_cast<float>(UAquariaWaterEffectsComponent::CausticsFirstWay.Y)) && FMath::IsNearlyEqual(Ways.B, static_cast<float>(UAquariaWaterEffectsComponent::CausticsSecondWay.X))
			&& FMath::IsNearlyEqual(Ways.A, static_cast<float>(UAquariaWaterEffectsComponent::CausticsSecondWay.Y)));

		// The material drifts them by the world's time: a new speed must not jump them.
		auto SameTile = [](const FVector4& A, const FVector4& B)
		{
			bool bSame = true;
			for (int32 Axis = 0; Axis < 4; ++Axis)
			{
				const double Difference = A[Axis] - B[Axis];
				bSame &= FMath::Abs(Difference - FMath::RoundToDouble(Difference)) < 1e-6;
			}
			return bSame;
		};
		auto OffsetSet = [Ripples, Effects]()
		{
			FLinearColor Offset;
			Ripples->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Offset")), Offset);
			const FVector4& Expected = Effects->GetCausticsOffset();
			return FMath::IsNearlyEqual(Offset.R, static_cast<float>(Expected.X)) && FMath::IsNearlyEqual(Offset.G, static_cast<float>(Expected.Y))
				&& FMath::IsNearlyEqual(Offset.B, static_cast<float>(Expected.Z)) && FMath::IsNearlyEqual(Offset.A, static_cast<float>(Expected.W));
		};
		const double MotesTime = Effects->GetMotes().GetTime();
		World.Tick(2.0);
		const double Now = World.Get()->GetTimeSeconds();
		TestTrue(FString::Printf(TEXT("The world's ticks move the specks on (%.2f s in 2 s of frames)"), Effects->GetMotes().GetTime() - MotesTime),
			Effects->GetMotes().GetTime() - MotesTime > 1.9);
		const FVector4 Drifted = Effects->GetCausticsDrift(Now);

		FAquariaSettings Reduced = Settings->GetSettings();
		Reduced.bReducedMotion = true;
		TestTrue(TEXT("Reduced motion is set"), Settings->SetSettings(Reduced));
		Ripples->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Speed")), Speed);
		Ripples->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Strength")), Strength);
		TestTrue(TEXT("Reduced motion stills the ripples, and leaves them shown"), Effects->IsMotionReduced() && Speed == 0.0f && Strength > 0.0f && Decal->IsVisible());
		AddInfo(FString::Printf(TEXT("At world time %.2f s the ripples had drifted %.3f, %.3f tiles; stilled, the offset is %.3f, %.3f"), Now, Drifted.X, Drifted.Y,
			Effects->GetCausticsOffset().X, Effects->GetCausticsOffset().Y));
		TestTrue(TEXT("...stilled where they had drifted to, not jumped back (the Offset parameter carries the drift)"), Now > 1.0
			&& SameTile(Effects->GetCausticsDrift(Now), Drifted) && SameTile(Effects->GetCausticsDrift(Now + 30.0), Drifted) && OffsetSet());
		Reduced.bReducedMotion = false;
		Settings->SetSettings(Reduced);
		Ripples->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Speed")), Speed);
		TestTrue(TEXT("...and turned back off they drift again, from there"), !Effects->IsMotionReduced() && Speed > 0.0f
			&& SameTile(Effects->GetCausticsDrift(Now), Drifted) && !SameTile(Effects->GetCausticsDrift(Now + 1.0), Drifted) && OffsetSet());
	}

	// The plants' sway (M38): the world's motion collection's Sway, which the plant material
	// multiplies its sway by. Reduced motion sets it to 0, and back off to 1.
	{
		const UMaterialParameterCollection* Motion = Effects->MotionCollection.LoadSynchronous();
		const UMaterialParameterCollectionInstance* MotionValues = Motion ? World.Get()->GetParameterCollectionInstance(Motion) : nullptr;
		auto PlantSway = [MotionValues]()
		{
			float Value = -1.0f;
			return MotionValues && MotionValues->GetScalarParameterValue(UAquariaWaterEffectsComponent::SwayParameter, Value) ? Value : -1.0f;
		};
		if (TestNotNull(TEXT("The world has the plants' motion values (MPC_AquariaMotion, Scripts/Editor/ImportArt.py)"), MotionValues))
		{
			TestTrue(FString::Printf(TEXT("The plants sway while motion is not reduced (Sway %.2f)"), PlantSway()), !Effects->IsMotionReduced() && Effects->GetPlantSway() == 1.0f && PlantSway() == 1.0f);
			FAquariaSettings Reduced = Settings->GetSettings();
			Reduced.bReducedMotion = true;
			Settings->SetSettings(Reduced);
			TestTrue(FString::Printf(TEXT("Reduced motion stills the plants (Sway %.2f)"), PlantSway()), Effects->GetPlantSway() == 0.0f && PlantSway() == 0.0f);
			Reduced.bReducedMotion = false;
			Settings->SetSettings(Reduced);
			TestTrue(FString::Printf(TEXT("...and turned back off they sway again (Sway %.2f)"), PlantSway()), Effects->GetPlantSway() == 1.0f && PlantSway() == 1.0f);
		}
	}

	// A tank taken away stops its effects.
	TestTrue(TEXT("A running aquarium's effects follow the settings"), Settings->OnSettingsChanged.IsBoundToObject(Effects));
	Tank->Destroy();
	TestTrue(TEXT("An aquarium taken away stops its effects, which no longer follow the settings"), !Effects->IsStarted() && !Effects->IsComponentTickEnabled()
		&& !Settings->OnSettingsChanged.IsBoundToObject(Effects));

	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
// The soak's keeper (M32)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSoakKeeperWorldTest, "Aquaria.World.SoakKeeper", AquariaTest::Flags)

bool FAquariaSoakKeeperWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	FContent Content;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform::Identity);
	if (!TestNotNull(TEXT("The world simulates"), Simulation) || !Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid TankId = Tank->GetActiveTankId();

	// A second tank, bare as one bought (M23): no heater, no light, no fish; its filter established.
	AAquariaTankActor* Bare = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 400.0, 0.0)));
	if (!Bare || !TestTrue(TEXT("The second tank runs"), Bare->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid BareId = Bare->GetActiveTankId();
	{
		const FAquariaTankState BareState = *Simulation->FindTank(BareId);
		for (const FAquariaHeaterState& Heater : BareState.Heaters)
		{
			Simulation->RemoveEquipment(BareId, Heater.HeaterId);
		}
		for (const FAquariaLightState& Light : BareState.Lights)
		{
			Simulation->RemoveEquipment(BareId, Light.LightId);
		}
		for (const FAquariaFishState& Fish : BareState.Fish)
		{
			Simulation->RemoveTankFish(BareId, Fish.FishId);
		}
		const FAquariaTankState* Stripped = Simulation->FindTank(BareId);
		TestTrue(TEXT("The second tank is bare"), Stripped && Stripped->Heaters.IsEmpty() && Stripped->Lights.IsEmpty() && Stripped->Fish.IsEmpty());
	}

	// Through a save, as a long run would leave it: the heater worn, the sponge 60% full of debris
	// (inert, so its nitrogen is unchanged), and one fish about to die of ammonia.
	FGuid HeaterId;
	FGuid SpongeId;
	FGuid DyingFishId;
	{
		FAquariaSaveData Data = Simulation->CaptureSaveData();
		FAquariaTankState* State = Data.Tanks.FindByPredicate([&TankId](const FAquariaTankState& Each) { return Each.TankId == TankId; });
		// (Iterated in place: "State ? State->Filters : TArray()" would iterate, and change, a copy.)
		FAquariaMediaSlotState* Sponge = nullptr;
		for (int32 FilterIndex = 0; State && FilterIndex < State->Filters.Num(); ++FilterIndex)
		{
			for (FAquariaMediaSlotState& Slot : State->Filters[FilterIndex].MediaSlots)
			{
				Sponge = !Sponge && Slot.Process != EAquariaFilterProcess::Chemical && Slot.DebrisCapacityMg > 0.0 ? &Slot : Sponge;
			}
		}
		if (!TestNotNull(TEXT("The tank is in the save"), State) || !TestTrue(TEXT("It has a heater and fish"), !State->Heaters.IsEmpty() && !State->Fish.IsEmpty())
			|| !TestNotNull(TEXT("...and a medium that holds debris"), Sponge))
		{
			World.End(*this);
			return false;
		}
		HeaterId = State->Heaters[0].HeaterId;
		State->Heaters[0].Condition = 0.1;
		SpongeId = Sponge->SlotId;
		Sponge->DebrisInertMg = 0.6 * Sponge->DebrisCapacityMg - Sponge->DebrisDegradableMg;
		DyingFishId = State->Fish[0].FishId;
		State->Fish[0].Health = 1e-9;
		State->Fish[0].Stress = 1.0;
		State->Fish[0].HarmCause = EAquariaStressor::Ammonia;
		// The bare tank's KH nearly used up (0.2 dKH), as a long cycle without water changes leaves it.
		FAquariaTankState* BareSaved = Data.Tanks.FindByPredicate([&BareId](const FAquariaTankState& Each) { return Each.TankId == BareId; });
		if (!TestNotNull(TEXT("The bare tank is in the save"), BareSaved) || !TestTrue(TEXT("...with some KH"), BareSaved->Water.GetKhDkh() > 0.2))
		{
			World.End(*this);
			return false;
		}
		BareSaved->Water.AlkalinityMgCaCO3 *= 0.2 / BareSaved->Water.GetKhDkh();
		FAquariaLoadReport Report;
		if (!TestTrue(FString::Printf(TEXT("The changed save loads (%s)"), *FString::Join(Report.Errors, TEXT("; "))), Simulation->ApplySaveData(Data, Report)))
		{
			World.End(*this);
			return false;
		}
	}
	const FAquariaSoakTankStart Start = AquariaSoak::StartOf(*Simulation->FindTank(TankId));
	const FAquariaSoakTankStart BareStart = AquariaSoak::StartOf(*Simulation->FindTank(BareId));
	const int32 FishAtStart = Simulation->FindTank(TankId)->Fish.Num();
	FAquariaSoakKeeper BareKeeper;
	BareKeeper.Look(*Bare, *Simulation);
	TestEqual(TEXT("The keeper furnishes the bare tank at once: a heater and a light"), BareKeeper.GetCounts().Installed, 2);
	TestTrue(TEXT("...which it holds now"), !Simulation->FindTank(BareId)->Heaters.IsEmpty() && !Simulation->FindTank(BareId)->Lights.IsEmpty());
	TestEqual(TEXT("Without fish it feeds the food that cycles a filter (M33): 60 mg a day, 6 portions of 10 mg spread over its hours"), BareKeeper.GetDailyPortions(BareId), 6);
	TestEqual(TEXT("...the 08:00 one now"), BareKeeper.GetCounts().Feedings, 1);
	TestTrue(TEXT("Its KH reads below the caution level"), FAquariaWaterGuidance::GetTestKitKhDkh(Simulation->FindTank(BareId)->Water) < Simulation->GetWaterGuidance().KhCautionDkh);

	// 09:00 on day 1: the 08:00 feeding is still due, once.
	FAquariaSoakKeeper Keeper;
	Keeper.Look(*Tank, *Simulation);
	TestEqual(TEXT("At 09:00 on day 1 the keeper feeds the 08:00 portion"), Keeper.GetCounts().Feedings, 1);
	Keeper.Look(*Tank, *Simulation);
	TestEqual(TEXT("...once"), Keeper.GetCounts().Feedings, 1);
	const int32 Portions = Keeper.GetDailyPortions(TankId);
	const double RationMg = Simulation->GetDailyRationMg(TankId);
	TestTrue(FString::Printf(TEXT("It feeds %d portion(s) of %.1f mg a day: the daily ration of %.1f mg, at most 4"), Portions, Tank->GetFeedPortionMg(), RationMg),
		Portions >= 1 && Portions <= 4 && (Portions == 4 || Portions * Tank->GetFeedPortionMg() >= RationMg - 1e-6));

	// Fifteen days, looked at every 10 game minutes, as frames at the game's fastest are.
	const int32 StepsPerLook = FMath::RoundToInt32(600.0 / Simulation->GetClock().StepSeconds);
	const int32 Looks = FMath::RoundToInt32(15.0 * AquariaUnits::SecondsPerDay / 600.0);
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		Simulation->RunSteps(StepsPerLook);
		Keeper.Look(*Tank, *Simulation);
		BareKeeper.Look(*Bare, *Simulation);
	}
	const FAquariaSoakKeeper::FCounts& Counts = Keeper.GetCounts();
	const FAquariaTankState* State = Simulation->FindTank(TankId);
	if (!TestNotNull(TEXT("The tank still runs"), State))
	{
		World.End(*this);
		return false;
	}
	AddInfo(FString::Printf(TEXT("15 days: %d feedings, %d water changes, %d media rinsed, %d replaced, %d plants trimmed, %d scrubs, %d services, %d refills; %d not affordable, %d failed; %d of %d fish alive"),
		Counts.Feedings, Counts.WaterChanges, Counts.MediaRinsed, Counts.MediaReplaced, Counts.PlantsTrimmed, Counts.GlassScrubs, Counts.Services, Counts.Refills, Counts.Unaffordable, Counts.Failed,
		State->Fish.Num(), FishAtStart));
	// Day 1 from 09:00 to day 16 at 09:00: the 08:00 feeding on 16 days, the others on 15. A death
	// lowers the ration, so the portions may have changed since.
	const int32 PortionsAfter = Keeper.GetDailyPortions(TankId);
	const int32 FewestPortions = FMath::Min(Portions, PortionsAfter);
	const int32 MostPortions = FMath::Max(Portions, PortionsAfter);
	TestTrue(FString::Printf(TEXT("It fed its portions at their hours every day: %d feedings, %d to %d a day"), Counts.Feedings, FewestPortions, MostPortions),
		FewestPortions >= 1 && Counts.Feedings >= 15 * FewestPortions + 1 && Counts.Feedings <= 15 * MostPortions + 1);
	TestEqual(TEXT("A week begins on days 8 and 15: two water changes"), Counts.WaterChanges, 2);
	TestEqual(TEXT("...and two scrubs of the glass"), Counts.GlassScrubs, 2);
	TestTrue(TEXT("The sponge, 60% full, was rinsed at the first week's care"), Counts.MediaRinsed >= 1);
	const FAquariaMediaSlotState* Sponge = nullptr;
	for (const FAquariaFilterState& Filter : State->Filters)
	{
		Sponge = Sponge ? Sponge : Filter.MediaSlots.FindByPredicate([&SpongeId](const FAquariaMediaSlotState& Slot) { return Slot.SlotId == SpongeId; });
	}
	TestTrue(TEXT("...and holds less than half its debris now"), Sponge && Sponge->GetDebrisMg() < FAquariaSoakKeeper::RinseAtDebrisFraction * Sponge->DebrisCapacityMg);
	TestTrue(TEXT("The worn heater was serviced at the first day's end"), Counts.Services >= 1 && State->FindHeater(HeaterId) && State->FindHeater(HeaterId)->Condition > AquariaWear::ServiceSoonCondition);
	TestEqual(TEXT("The fish about to die died of ammonia, and was seen"), Keeper.GetDeaths().FindRef(TEXT("Ammonia")), 1);
	TestFalse(TEXT("...and taken out"), State->FindDeadFish(DyingFishId) != nullptr);
	TestTrue(TEXT("...the day after"), Counts.DeadRemoved >= 1);
	TestEqual(TEXT("Nothing due was refused or unaffordable"), Counts.Failed + Counts.Unaffordable, 0);
	TArray<FString> Problems;
	const bool bHealthy = AquariaSoak::CheckTank(*State, Start, TEXT("the tank"), Problems);
	TestTrue(FString::Printf(TEXT("The tank's state is valid and its nitrogen balances (%s)"), *FString::Join(Problems, TEXT("; "))), bHealthy && Problems.IsEmpty());

	// The bare tank, its filter established, was stocked the next day with the species most kept.
	const FAquariaTankState* BareNow = Simulation->FindTank(BareId);
	const FAquariaSoakKeeper::FCounts& BareCounts = BareKeeper.GetCounts();
	AddInfo(FString::Printf(TEXT("The bare tank: %d installed, %d fish bought in %d stocking(s), %d feedings, %d buffer doses (KH %.2f dKH now), %d of them alive; %d not affordable, %d failed"),
		BareCounts.Installed, BareCounts.FishBought, BareCounts.Stockings, BareCounts.Feedings, BareCounts.BufferDoses, BareNow ? FAquariaWaterGuidance::GetTestKitKhDkh(BareNow->Water) : 0.0,
		BareNow ? BareNow->Fish.Num() : 0, BareCounts.Unaffordable, BareCounts.Failed));
	TestTrue(TEXT("Its low KH was dosed with buffer at the first day's care"), BareCounts.BufferDoses >= 1);
	TestTrue(TEXT("...and has not fallen to the danger level since"), BareNow && FAquariaWaterGuidance::GetTestKitKhDkh(BareNow->Water) >= Simulation->GetWaterGuidance().KhDangerDkh);
	TestTrue(TEXT("The bare tank was stocked once, with the small species (6 of the first tank's 8)"), BareCounts.Stockings == 1 && BareCounts.FishBought > 0 && BareNow
		&& BareNow->Fish.Num() == BareCounts.FishBought && BareNow->Fish[0].SpeciesId == Content.Small->SpeciesId);
	TestTrue(TEXT("...to the comfortable load at most"), BareNow && AquariaStocking::GetLoad(*BareNow, Simulation->GetTuning()) <= AquariaStocking::ComfortableLoad + 1e-9);
	TestEqual(TEXT("...and nothing was refused"), BareCounts.Failed + BareCounts.Unaffordable, 0);
	Problems.Reset();
	const bool bBareHealthy = BareNow && AquariaSoak::CheckTank(*BareNow, BareStart, TEXT("the bare tank"), Problems);
	TestTrue(FString::Printf(TEXT("Its state is valid and its nitrogen balances (%s)"), *FString::Join(Problems, TEXT("; "))), bBareHealthy);

	// Watching alone notes no fish twice.
	Keeper.Watch(*Tank, *Simulation);
	TestEqual(TEXT("A fish is counted dead once"), Keeper.GetDeathCount(), FishAtStart - State->Fish.Num());
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankSettingWorldTest, "Aquaria.World.TankSetting", AquariaTest::Flags)

bool FAquariaTankSettingWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaWorldTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = GetSimulation(World.Get());
	const FContent Content;
	AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Simulation || !Tank || !TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FAquariaTankGeometry& Geometry = Tank->Setup.Geometry;
	auto Instance = [](const UPrimitiveComponent* Component) { return Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr; };
	auto From = [](const UMaterialInstanceDynamic* Material, const TCHAR* Name) { return Material && Material->Parent && Material->Parent->GetName() == Name; };
	auto Scalar = [](const UMaterialInstanceDynamic* Material, const TCHAR* Name)
	{
		float Value = -1.0f;
		return Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value) ? Value : -1.0f;
	};

	// The sand: the shared tile, repeated AquariaSand::TileCm to a tile.
	const UMaterialInstanceDynamic* Sand = Instance(Tank->GetSubstrateMesh());
	UTexture2D* SandColors = nullptr;
	UTexture2D* SandNormals = nullptr;
	UTexture* Albedo = nullptr;
	UTexture* Normal = nullptr;
	TestTrue(TEXT("The substrate is drawn in the sand's material"), From(Sand, TEXT("M_AquariaSubstrate")));
	TestTrue(TEXT("...with the shared sand's colours and normals"), AquariaSand::GetSharedTextures(SandColors, SandNormals) && Sand
		&& Sand->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Albedo")), Albedo) && Albedo == SandColors
		&& Sand->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Normal")), Normal) && Normal == SandNormals);
	TestTrue(FString::Printf(TEXT("...a tile every %g cm"), AquariaSand::TileCm), FMath::IsNearlyEqual(static_cast<double>(Scalar(Sand, TEXT("TileCm"))), AquariaSand::TileCm));

	// The backdrop, the bubbles and the fill light, dark at 09:00.
	const UMaterialInstanceDynamic* Backdrop = Instance(Tank->GetBackPanelMesh());
	const UMaterialInstanceDynamic* Bubbles = Instance(Tank->GetBubblesMesh());
	const URectLightComponent* Fill = Tank->GetTankFillLight();
	TestTrue(TEXT("The back glass is drawn in the backdrop's material"), From(Backdrop, TEXT("M_AquariaBackdrop")));
	FLinearColor Surface = FLinearColor::Black;
	FLinearColor GlowColor = FLinearColor::Black;
	TestTrue(TEXT("...glowing, behind clean glass, in its own colour"), Backdrop && Backdrop->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Surface)
		&& Backdrop->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("GlowColor")), GlowColor) && GlowColor.Equals(Surface, 1e-6f) && GlowColor.GetLuminance() > 0.0f);
	TestTrue(TEXT("The bubbles are drawn in theirs"), From(Bubbles, TEXT("M_AquariaBubble")));
	if (!TestNotNull(TEXT("The tank has a fill light"), Fill))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("At 09:00 the tank is dark: the fill light is off, the backdrop and the sand's sides do not glow and the bubbles show faintly"),
		Tank->GetDrawnLightLevel() == 0.0 && !Fill->IsVisible() && Scalar(Backdrop, TEXT("Glow")) == 0.0f && Scalar(Sand, TEXT("SideGlow")) == 0.0f
		&& FMath::IsNearlyEqual(Scalar(Bubbles, TEXT("Brightness")), AAquariaTankActor::BubbleBrightnessInDark));
	TestTrue(TEXT("...but the room's light is on, so the aquarium is still seen"), Tank->GetRoomLight() && Tank->GetRoomLight()->IsVisible()
		&& FMath::IsNearlyEqual(Tank->GetRoomLight()->Intensity, AAquariaTankActor::RoomLightCandelas, 1e-3f));
	TestTrue(TEXT("The fill light casts no shadows and leaves the glass alone"), !Fill->CastShadows && !Fill->bAffectTranslucentLighting);
	const FVector FillAt = Fill->GetRelativeLocation();
	TestTrue(FString::Printf(TEXT("It runs along the top of the front glass, inside (%s)"), *FillAt.ToString()),
		FMath::IsNearlyEqual(FillAt.X, -0.5 * Geometry.InteriorDepthCm + 1.0) && FMath::IsNearlyZero(FillAt.Y) && FMath::IsNearlyEqual(FillAt.Z, Geometry.InteriorHeightCm - 1.0)
		&& FMath::IsNearlyEqual(static_cast<double>(Fill->SourceWidth), Geometry.InteriorWidthCm - 2.0));
	const FVector Shines = Fill->GetRelativeRotation().Vector();
	const FVector BackOfFloor(0.5 * Geometry.InteriorDepthCm - 1.0, 0.0, Geometry.SubstrateDepthCm);
	TestTrue(FString::Printf(TEXT("...shining back and down at the back of the floor (%s)"), *Shines.ToString()),
		Shines.Equals((BackOfFloor - FillAt).GetSafeNormal(), 1e-4) && Shines.X > 0.0 && Shines.Z < 0.0);
	const FVector FarCorner(0.5 * Geometry.InteriorDepthCm, 0.5 * Geometry.InteriorWidthCm, Geometry.SubstrateDepthCm);
	TestTrue(FString::Printf(TEXT("...reaching the floor's far corners (%.0f cm away; its reach %.0f cm)"), (FarCorner - FillAt).Size(), Fill->AttenuationRadius),
		Fill->AttenuationRadius > (FarCorner - FillAt).Size());

	// Lit: the fill light with the tank's light, the backdrop glowing and the bubbles catching it.
	Simulation->RunSteps(70); // 09:00 -> 10:10
	const double Level = Tank->GetDrawnLightLevel();
	const URectLightComponent* Main = Tank->GetTankLight();
	TestTrue(FString::Printf(TEXT("At 10:10 the light is on (level %.2f)"), Level), Level > 0.0 && Main && Main->IsVisible());
	TestTrue(FString::Printf(TEXT("...and the fill light, %.0f%% as bright, in its colour"), 100.0f * AAquariaTankActor::TankFillShare),
		Fill->IsVisible() && Main && FMath::IsNearlyEqual(Fill->Intensity, AAquariaTankActor::TankFillShare * Main->Intensity, 1e-3f) && Fill->GetLightColor() == Main->GetLightColor());
	// The stand takes none of the tank's light (M42): it would reach into the open cabinet through the
	// tank's floor, as the fill light casts no shadows and at Low nothing does.
	auto SharesChannel = [](const FLightingChannels& A, const FLightingChannels& B)
	{
		return (A.bChannel0 && B.bChannel0) || (A.bChannel1 && B.bChannel1) || (A.bChannel2 && B.bChannel2);
	};
	const UInstancedStaticMeshComponent* Stand = nullptr;
	TInlineComponentArray<UInstancedStaticMeshComponent*> Instanced(Tank);
	for (const UInstancedStaticMeshComponent* Component : Instanced)
	{
		Stand = Component->GetFName() == FName(TEXT("Stand")) ? Component : Stand;
	}
	TestTrue(TEXT("The stand is on none of the tank's lights' channels, so its cabinet is not lit through the floor"),
		Stand && Main && Stand->GetInstanceCount() > 0 && !SharesChannel(Stand->LightingChannels, Main->LightingChannels) && !SharesChannel(Stand->LightingChannels, Fill->LightingChannels));
	TestTrue(TEXT("...while the sand is on theirs"),
		Main && Tank->GetSubstrateMesh() && SharesChannel(Tank->GetSubstrateMesh()->LightingChannels, Main->LightingChannels) && SharesChannel(Tank->GetSubstrateMesh()->LightingChannels, Fill->LightingChannels));
	// The room's light (after 1.1.0): soft and warm, in front of the aquarium and above, shining at its
	// front; always on, without shadows, reaching the stand and the tank alike.
	const USpotLightComponent* Room = Tank->GetRoomLight();
	if (TestNotNull(TEXT("The aquarium has the room's light"), Room))
	{
		const FBox Outer = Geometry.GetOuterBox();
		const FVector Where = Room->GetRelativeLocation();
		const FVector Facing = Room->GetRelativeRotation().Vector();
		TestTrue(FString::Printf(TEXT("...on, at %.0f cd, warm, without shadows or much glare"), AAquariaTankActor::RoomLightCandelas),
			Room->IsVisible() && FMath::IsNearlyEqual(Room->Intensity, AAquariaTankActor::RoomLightCandelas, 1e-3f) && Room->bUseTemperature && Room->Temperature < 4000.0f
			&& !Room->CastShadows && Room->SpecularScale < 0.5f);
		TestTrue(FString::Printf(TEXT("...in front of the glass and above the rim (%s), shining down at the front (%s)"), *Where.ToString(), *Facing.ToString()),
			Where.X < Outer.Min.X && Where.Z > Outer.Max.Z && Facing.X > 0.0 && Facing.Z < 0.0);
		// Its cone takes in the whole front, from the rim's corners to the stand's feet.
		bool bFrontInCone = true;
		for (const FVector Corner : { FVector(Outer.Min.X, Outer.Min.Y, Outer.Max.Z), FVector(Outer.Min.X, Outer.Max.Y, Outer.Max.Z),
			FVector(Outer.Min.X, Outer.Min.Y, Geometry.GetFloorZ()), FVector(Outer.Min.X, Outer.Max.Y, Geometry.GetFloorZ()) })
		{
			const double Degrees = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Facing, (Corner - Where).GetSafeNormal())));
			bFrontInCone &= Degrees < Room->OuterConeAngle && FVector::Dist(Corner, Where) < Room->AttenuationRadius;
		}
		TestTrue(TEXT("...its cone and reach take in the whole front, from the rim to the stand's feet"), bFrontInCone);
		TestTrue(TEXT("...lighting the stand and the sand"), Stand && Tank->GetSubstrateMesh()
			&& SharesChannel(Stand->LightingChannels, Room->LightingChannels) && SharesChannel(Tank->GetSubstrateMesh()->LightingChannels, Room->LightingChannels));
	}
	// The room's wall behind it (after 1.1.0): what the room light shows around the aquarium.
	const UStaticMeshComponent* Wall = Tank->GetRoomWallMesh();
	if (TestNotNull(TEXT("The aquarium has the room's wall behind it"), Wall))
	{
		const FBox Outer = Geometry.GetOuterBox();
		const FTransform WallTransform = Wall->GetRelativeTransform();
		const FBox WallBox = Wall->Bounds.GetBox().TransformBy(Tank->GetActorTransform().Inverse());
		TestTrue(FString::Printf(TEXT("...behind the glass, facing the front, from the floor up and wider than the aquarium (%s)"), *WallBox.ToString()),
			Wall->IsVisible() && Wall->GetStaticMesh() != nullptr && WallBox.Min.X > Outer.Max.X
			&& WallTransform.GetUnitAxis(EAxis::Z).X < -0.99 && FMath::IsNearlyEqual(WallBox.Min.Z, Geometry.GetFloorZ(), 1.0)
			&& WallBox.Max.Z > Outer.Max.Z + 50.0 && WallBox.Max.Y - WallBox.Min.Y > Outer.Max.Y - Outer.Min.Y);
		TestTrue(TEXT("...lit by the room's light, not by the tank's"), Room && Main
			&& SharesChannel(Wall->LightingChannels, Room->LightingChannels) && !SharesChannel(Wall->LightingChannels, Main->LightingChannels)
			&& !SharesChannel(Wall->LightingChannels, Fill->LightingChannels) && !Wall->CastShadow);
		const UStaticMeshComponent* Floor = Tank->GetRoomFloorMesh();
		const FBox FloorBox = Floor ? Floor->Bounds.GetBox().TransformBy(Tank->GetActorTransform().Inverse()) : FBox(ForceInit);
		TestTrue(FString::Printf(TEXT("...and the room's floor, from the wall to well in front of the glass, at the stand's foot (%s)"), *FloorBox.ToString()),
			Floor && Floor->IsVisible() && Floor->GetStaticMesh() != nullptr && Floor->GetRelativeTransform().GetUnitAxis(EAxis::Z).Z > 0.99
			&& FMath::IsNearlyEqual(FloorBox.Max.X, WallBox.Min.X, 1.0) && FloorBox.Min.X < Outer.Min.X - 200.0
			&& FMath::Abs(FloorBox.Min.Z - Geometry.GetFloorZ()) <= 2.0 && FMath::IsNearlyEqual(FloorBox.Max.Y - FloorBox.Min.Y, WallBox.Max.Y - WallBox.Min.Y, 1.0)
			&& SharesChannel(Floor->LightingChannels, Room->LightingChannels) && !SharesChannel(Floor->LightingChannels, Main->LightingChannels));
	}
	TestTrue(FString::Printf(TEXT("...the backdrop glows (%.0f per level)"), AAquariaTankActor::BackdropGlowPerLevel),
		FMath::IsNearlyEqual(Scalar(Backdrop, TEXT("Glow")), static_cast<float>(AAquariaTankActor::BackdropGlowPerLevel * Level), 1e-3f));
	TestTrue(FString::Printf(TEXT("...the sand's sides glow (%.0f per level)"), AAquariaTankActor::SandSideGlowPerLevel),
		FMath::IsNearlyEqual(Scalar(Sand, TEXT("SideGlow")), static_cast<float>(AAquariaTankActor::SandSideGlowPerLevel * Level), 1e-3f));
	TestTrue(TEXT("...and the bubbles catch the light"),
		FMath::IsNearlyEqual(Scalar(Bubbles, TEXT("Brightness")), static_cast<float>(AAquariaTankActor::BubbleBrightnessInDark + AAquariaTankActor::BubbleBrightnessPerLevel * Level), 1e-3f));

	// Each piece of equipment drawn in the equipment material, each part in its look.
	const UAquariaFilterModelDefinition* FilterModel = Tank->GetInstalledFilterModel();
	const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, FilterModel);
	// Each part drawn with its own mesh where it has one (M41; the art is imported), the rest with
	// the drawing's cylinders: in the drawing's order, each mesh's instances in turn.
	auto CheckLooks = [&](const TCHAR* What, EAquariaEquipmentDrawing Drawing, const UInstancedStaticMeshComponent* Cylinders,
		const TArray<FAquariaPartLook>& Expected, const TArray<EAquariaPartArt>& ExpectedArts, const TArray<FTransform>& ExpectedTransforms)
	{
		const TArray<EAquariaPartArt>& Drawn = Tank->GetDrawnPartArts(Drawing);
		if (!TestTrue(FString::Printf(TEXT("The %s is drawn (%d parts)"), What, Expected.Num()),
			!Expected.IsEmpty() && Drawn.Num() == Expected.Num() && Tank->CountDrawnParts(Drawing) == Expected.Num()))
		{
			return;
		}
		TestTrue(FString::Printf(TEXT("...each of the %s's parts with its own mesh where it has one"), What), Drawn == ExpectedArts);
		TMap<const UInstancedStaticMeshComponent*, int32> Next;
		bool bAllMaterials = true;
		bool bAllLooks = true;
		bool bAllMeshes = true;
		FString Misplaced;
		for (int32 Index = 0; bAllLooks && Index < Drawn.Num(); ++Index)
		{
			const UInstancedStaticMeshComponent* Parts = Drawn[Index] == EAquariaPartArt::None ? Cylinders : Tank->GetEquipmentArtMesh(Drawn[Index]);
			if (!Parts)
			{
				bAllLooks = false;
				break;
			}
			const UMaterialInterface* Material = Parts->GetMaterial(0);
			bAllMaterials &= Material && Material->GetName() == TEXT("M_AquariaEquipment");
			if (Drawn[Index] != EAquariaPartArt::None)
			{
				const UStaticMesh* Mesh = Parts->GetStaticMesh();
				bAllMeshes &= Mesh && FSoftObjectPath(Mesh) == AquariaEquipmentArt::GetMeshPath(Drawn[Index]);
			}
			int32& Instance = Next.FindOrAdd(Parts);
			// Where the cylinder it replaces would be: the part's transform in the cylinders' frame.
			FTransform Placed;
			const FTransform Wanted = ExpectedTransforms.IsValidIndex(Index) ? ExpectedTransforms[Index] * Cylinders->GetComponentTransform() : FTransform::Identity;
			if (Misplaced.IsEmpty() && (!ExpectedTransforms.IsValidIndex(Index) || !Parts->GetInstanceTransform(Instance, Placed, /*bWorldSpace=*/true) || !Placed.Equals(Wanted, 1e-3)))
			{
				Misplaced = FString::Printf(TEXT("part %d: %s, not %s"), Index, *Placed.ToString(), *Wanted.ToString());
			}
			bAllLooks &= Parts->NumCustomDataFloats == AquariaEquipmentLook::CustomDataCount
				&& Parts->PerInstanceSMCustomData.Num() >= (Instance + 1) * AquariaEquipmentLook::CustomDataCount;
			const TArray<float> Look = AquariaEquipmentLook::ToCustomData(Expected[Index]);
			for (int32 Value = 0; bAllLooks && Value < Look.Num(); ++Value)
			{
				bAllLooks &= Parts->PerInstanceSMCustomData[Instance * AquariaEquipmentLook::CustomDataCount + Value] == Look[Value];
			}
			++Instance;
		}
		for (const TPair<const UInstancedStaticMeshComponent*, int32>& Used : Next)
		{
			bAllLooks &= Used.Key->GetInstanceCount() == Used.Value;
		}
		TestTrue(FString::Printf(TEXT("...the %s in the equipment material"), What), bAllMaterials);
		TestTrue(FString::Printf(TEXT("...each of the %s's parts in its look"), What), bAllLooks);
		TestTrue(FString::Printf(TEXT("...each of the %s's own meshes the one made for it"), What), bAllMeshes);
		TestTrue(FString::Printf(TEXT("...each of the %s's parts where its layout puts it (%s)"), What, Misplaced.IsEmpty() ? TEXT("all") : *Misplaced), Misplaced.IsEmpty());
	};
	TArray<FTransform> Transforms;
	TArray<EAquariaPartArt> Arts;
	TArray<FAquariaPartLook> Expected;
	for (const FAquariaFilterPart& Part : FilterLayout.Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForFilter(FilterModel ? FilterModel->FilterType : EAquariaFilterType::Canister, Part.Group, FilterModel ? FilterModel->BodyColor : FLinearColor::Black));
		Arts.Add(Part.Art);
		Transforms.Add(Part.ToCylinderTransform());
	}
	TestTrue(TEXT("The filter has parts with their own meshes"), Arts.ContainsByPredicate([](EAquariaPartArt Art) { return Art != EAquariaPartArt::None; }));
	CheckLooks(TEXT("filter"), EAquariaEquipmentDrawing::Filter, Tank->GetFilterPartsMesh(), Expected, Arts, Transforms);
	Expected.Reset();
	Arts.Reset();
	Transforms.Reset();
	const UAquariaHeaterDefinition* Heater = Tank->GetInstalledHeaterModel();
	for (const FAquariaHeaterPart& Part : AquariaHeaterLayout::Compute(Geometry, Heater).Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForHeater(Part.Kind, Heater ? Heater->BodyColor : FLinearColor::Black));
		Arts.Add(AquariaEquipmentArt::ForHeater(Part.Kind));
		Transforms.Add(Part.ToCylinderTransform());
	}
	CheckLooks(TEXT("heater"), EAquariaEquipmentDrawing::Heater, Tank->GetHeaterPartsMesh(), Expected, Arts, Transforms);
	Expected.Reset();
	Arts.Reset();
	Transforms.Reset();
	const UAquariaLightDefinition* Light = Tank->GetInstalledLightModel();
	for (const FAquariaLightAirPart& Part : AquariaLightLayout::Compute(Geometry, Light).Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForLightAir(Part.Kind, Light ? Light->BodyColor : FLinearColor::Black));
		Arts.Add(AquariaEquipmentArt::ForLightAir(Part.Kind));
		Transforms.Add(Part.ToCylinderTransform());
	}
	CheckLooks(TEXT("light bar"), EAquariaEquipmentDrawing::Light, Tank->GetLightPartsMesh(), Expected, Arts, Transforms);
	Expected.Reset();
	Arts.Reset();
	Transforms.Reset();
	const UAquariaAirPumpDefinition* Pump = Tank->GetInstalledAirPumpModel();
	for (const FAquariaLightAirPart& Part : AquariaAirPumpLayout::Compute(Geometry, Pump, &FilterLayout).Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForLightAir(Part.Kind, Pump ? Pump->BodyColor : FLinearColor::Black));
		Arts.Add(AquariaEquipmentArt::ForLightAir(Part.Kind));
		Transforms.Add(Part.ToCylinderTransform());
	}
	CheckLooks(TEXT("air pump"), EAquariaEquipmentDrawing::AirPump, Tank->GetAirPumpPartsMesh(), Expected, Arts, Transforms);
	Expected.Reset();
	Arts.Reset();
	Transforms.Reset();
	const UAquariaFeederDefinition* Feeder = Tank->GetInstalledFeederModel();
	for (const FAquariaFeederPart& Part : AquariaFeederLayout::Compute(Geometry, Feeder).Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForFeeder(Part.Kind, Feeder ? Feeder->BodyColor : FLinearColor::Black));
		Arts.Add(AquariaEquipmentArt::ForFeeder(Part.Kind));
		Transforms.Add(Part.ToCylinderTransform());
	}
	CheckLooks(TEXT("feeder"), EAquariaEquipmentDrawing::Feeder, Tank->GetFeederPartsMesh(), Expected, Arts, Transforms);

	// A light swapped in is drawn in its own look.
	UAquariaLightDefinition* Bright = Content.Scape.Equipment.HighLight.Get();
	Bright->BodyColor = FLinearColor(0.3f, 0.2f, 0.1f);
	FText Reason;
	TestTrue(TEXT("The bright light is swapped in"), Tank->ReplaceLight(TEXT("light.test_high"), Reason) && Tank->GetInstalledLightModel() == Bright);
	Expected.Reset();
	Arts.Reset();
	Transforms.Reset();
	for (const FAquariaLightAirPart& Part : AquariaLightLayout::Compute(Geometry, Bright).Parts)
	{
		Expected.Add(AquariaEquipmentLook::ForLightAir(Part.Kind, Bright->BodyColor));
		Arts.Add(AquariaEquipmentArt::ForLightAir(Part.Kind));
		Transforms.Add(Part.ToCylinderTransform());
	}
	CheckLooks(TEXT("swapped light bar"), EAquariaEquipmentDrawing::Light, Tank->GetLightPartsMesh(), Expected, Arts, Transforms);

	World.End(*this);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
