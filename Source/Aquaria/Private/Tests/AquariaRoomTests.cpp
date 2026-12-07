// M23 room tests: where bought tanks stand, buying them in a game world, and saving and loading
// a room with bought tanks.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCycling.h"
#include "AquariaEconomy.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "Camera/AquariaCameraPawn.h"
#include "Core/AquariaPlayerController.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Room/AquariaRoomLayout.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Save/AquariaSaveStorage.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Scape/AquariaConstructionComponent.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaHUD.h"
#include "UI/AquariaRoomView.h"
#include "UI/AquariaUnlockView.h"
#include <limits>

namespace AquariaRoomTests
{
	TStrongObjectPtr<UAquariaTankFormatDefinition> MakeFormat(FName FormatId, const TCHAR* Name, const FAquariaTankGeometry& Geometry, UAquariaFilterModelDefinition* Filter, int32 PriceCoins)
	{
		TStrongObjectPtr<UAquariaTankFormatDefinition> Format(NewObject<UAquariaTankFormatDefinition>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
		Format->FormatId = FormatId;
		Format->DisplayName = FText::FromString(Name);
		Format->Description = FText::FromString(TEXT("A test tank."));
		Format->CareNotes = FText::FromString(TEXT("Look after it."));
		Format->Geometry = Geometry;
		Format->StarterFilter = Filter;
		Format->PriceCoins = PriceCoins;
		return Format;
	}

	/** A 60 x 35 x 40 cm tank (69 L), 75 cm stand. */
	FAquariaTankGeometry SmallGeometry()
	{
		FAquariaTankGeometry Geometry;
		Geometry.InteriorWidthCm = 60.0;
		Geometry.InteriorDepthCm = 35.0;
		Geometry.InteriorHeightCm = 40.0;
		Geometry.WaterLevelCm = 37.0;
		Geometry.SubstrateDepthCm = 4.0;
		Geometry.GlassThicknessCm = 0.8;
		Geometry.StandHeightCm = 75.0;
		return Geometry;
	}

	/**
	 * Transient content for a room: the world tests' species, filters and scape fixture, and a
	 * catalog of three formats: a small tank with an internal filter (100 coins), the slice's size
	 * with the test canister (300 coins, the room tank's own format) and a locked one (reputation 90).
	 */
	struct FRoomContent
	{
		TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
		TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
		TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
		TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
		AquariaTest::FTestScape Scape;
		TStrongObjectPtr<UAquariaTankFormatDefinition> SmallFormat = MakeFormat(TEXT("tank.test_small"), TEXT("Test small"), SmallGeometry(), Internal.Get(), 100);
		TStrongObjectPtr<UAquariaTankFormatDefinition> LargeFormat = MakeFormat(TEXT("tank.test_large"), TEXT("Test large"), FAquariaTankGeometry(), Canister.Get(), 300);
		TStrongObjectPtr<UAquariaTankFormatDefinition> LockedFormat = MakeFormat(TEXT("tank.test_locked"), TEXT("Test locked"), SmallGeometry(), Internal.Get(), 50);
		TStrongObjectPtr<UAquariaTankFormatCatalog> Catalog;

		FRoomContent()
		{
			LockedFormat->Unlock.MinReputation = 90.0;
			Catalog.Reset(NewObject<UAquariaTankFormatCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
			Catalog->Formats = { SmallFormat.Get(), LargeFormat.Get(), LockedFormat.Get() };
		}
	};

	/** The room's own tank: the world tests' setup, of the large format, selling the catalog. */
	AAquariaTankActor* SpawnRoomTank(FAutomationTestBase& Test, UWorld* World, const FRoomContent& Content, const FTransform& Transform)
	{
		AAquariaTankActor* Tank = World->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
		if (!Test.TestNotNull(TEXT("The room's tank spawns"), Tank))
		{
			return nullptr;
		}
		Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
		Tank->Setup.TankFormat = Content.LargeFormat.Get();
		Tank->Setup.TankFormatCatalog = Content.Catalog.Get();
		Tank->GetFilter()->FilterModel = Content.Canister.Get();
		Tank->FinishSpawning(Transform);
		return Test.TestTrue(TEXT("The room's tank runs"), Tank->IsRunningInSimulation()) ? Tank : nullptr;
	}

	bool AnyContains(const TArray<FString>& Messages, const TCHAR* Fragment)
	{
		return Messages.ContainsByPredicate([Fragment](const FString& Message) { return Message.Contains(Fragment); });
	}

	/** Where the room puts a tank of Geometry in Slot beside Room. */
	FTransform SlotOf(const AAquariaTankActor& Room, const UAquariaTankFormatCatalog& Catalog, int32 Slot, const FAquariaTankGeometry& Geometry)
	{
		const double Spacing = AquariaRoom::GetSlotSpacingCm(Room.Setup.Geometry, Catalog.GetWidestOuterWidthCm());
		return AquariaRoom::GetSlotTransform(Room.GetActorTransform(), Room.Setup.Geometry, Spacing, Slot, Geometry);
	}
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomLayoutTest, "Aquaria.Room.Layout", AquariaTest::Flags)

bool FAquariaRoomLayoutTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	const FAquariaTankGeometry Room;
	TestEqual(TEXT("Slots are the room tank's width with its glass, 122 cm, and the gap apart"), AquariaRoom::GetSlotSpacingCm(Room, 0.0), 122.0 + AquariaRoom::TankGapCm, 1e-9);
	TestEqual(TEXT("...or the widest format's, when it sells a wider one"), AquariaRoom::GetSlotSpacingCm(Room, 162.0), 162.0 + AquariaRoom::TankGapCm, 1e-9);
	TestEqual(TEXT("...and a width that is not a number is ignored"), AquariaRoom::GetSlotSpacingCm(Room, std::numeric_limits<double>::quiet_NaN()), 122.0 + AquariaRoom::TankGapCm, 1e-9);

	const FAquariaTankGeometry Small = SmallGeometry();
	const FTransform RoomTank(FRotator(0.0, 90.0, 0.0), FVector(100.0, 50.0, 81.0));
	const double Spacing = AquariaRoom::GetSlotSpacingCm(Room, 0.0);
	const FTransform Slot0 = AquariaRoom::GetSlotTransform(RoomTank, Room, Spacing, 0, Room);
	TestTrue(TEXT("Slot 0 is the room tank's own place"), Slot0.GetLocation().Equals(RoomTank.GetLocation(), 1e-6) && Slot0.GetRotation().Equals(RoomTank.GetRotation(), 1e-9));
	const FTransform Slot2 = AquariaRoom::GetSlotTransform(RoomTank, Room, Spacing, 2, Small);
	TestTrue(TEXT("A tank stands turned like the room's"), Slot2.GetRotation().Equals(RoomTank.GetRotation(), 1e-9) && Slot2.GetScale3D().Equals(FVector::OneVector));
	const FVector Along = RoomTank.InverseTransformPositionNoScale(Slot2.GetLocation());
	TestEqual(TEXT("...two spacings along the room tank's width"), Along.Y, 2.0 * Spacing, 1e-6);
	TestEqual(TEXT("...its stand on the same floor"), Slot2.GetLocation().Z + Small.GetFloorZ(), RoomTank.GetLocation().Z + Room.GetFloorZ(), 1e-6);
	TestEqual(TEXT("...and its back glass in line with the room tank's"), Along.X + Small.GetOuterBox().Max.X, Room.GetOuterBox().Max.X, 1e-6);
	TestTrue(TEXT("...beside it, not overlapping"), Along.Y - 0.5 * (Small.InteriorWidthCm + 2.0 * Small.GlassThicknessCm) > 0.5 * (Room.InteriorWidthCm + 2.0 * Room.GlassThicknessCm));
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomBuyingTest, "Aquaria.World.Room.BuyingTanks", AquariaTest::Flags)

bool FAquariaRoomBuyingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = World.Get()->GetSubsystem<UAquariaSimulationSubsystem>();
	UAquariaRoomSubsystem* Room = World.Get()->GetSubsystem<UAquariaRoomSubsystem>();
	if (!TestNotNull(TEXT("The game world has the simulation"), Simulation) || !TestNotNull(TEXT("...and the room"), Room))
	{
		World.End(*this);
		return false;
	}
	const FRoomContent Content;
	FText Reason;
	TestNull(TEXT("A world with no tank has no room tank"), Room->GetRoomTank());
	TestTrue(TEXT("...and sells nothing"), Room->GetOffer(*Content.SmallFormat, Reason) == EAquariaTankOffer::NoRoom && Reason.ToString().Contains(TEXT("not running")));

	AAquariaTankActor* Own = SpawnRoomTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Own)
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("The placed tank is the room's"), Room->GetRoomTank() == Own);
	TestTrue(TEXT("...its catalog is what the room sells"), Room->GetFormatCatalog() == Content.Catalog.Get());
	TestTrue(TEXT("...and its format is its setup's"), Room->FindFormatOf(*Own) == Content.LargeFormat.Get());
	TestTrue(TEXT("The room holds its own tank only"), Room->GetTanks() == TArray<AAquariaTankActor*>{ Own } && Room->GetBoughtTanks().IsEmpty());
	TestTrue(TEXT("A format that unlocks later is among the offers announced when it unlocks"),
		AquariaUnlockView::Gather(Own->Setup).ContainsByPredicate([](const FAquariaUnlockable& Offer) { return Offer.Id == TEXT("tank.test_locked"); }));
	World.Tick(10.0);
	const FGuid OwnId = Own->GetActiveTankId();
	TestTrue(TEXT("The room's tank has run for a while"), Simulation->FindTank(OwnId)->SimTimeSeconds > 0.0);

	// What is not offered is not bought.
	const double StartFunds = Simulation->GetEconomy().Funds;
	TestTrue(TEXT("A locked format is not offered"), Room->GetOffer(*Content.LockedFormat, Reason) == EAquariaTankOffer::Locked
		&& Reason.ToString().Contains(TEXT("Test locked is locked")) && Reason.ToString().Contains(TEXT("90")));
	TestNull(TEXT("...nor bought"), Room->BuyTank(TEXT("tank.test_locked"), Reason));
	TestNull(TEXT("A format the room does not sell is not bought"), Room->BuyTank(TEXT("tank.none"), Reason));
	TestTrue(TEXT("...saying so"), Reason.ToString().Contains(TEXT("does not sell")));
	TestEqual(TEXT("...and nothing is paid"), Simulation->GetEconomy().Funds, StartFunds, 0.0);

	// A small tank: new, empty and in step with the room.
	TestTrue(TEXT("The small format is offered"), Room->GetOffer(*Content.SmallFormat, Reason) == EAquariaTankOffer::Available && Reason.IsEmpty());
	AAquariaTankActor* Small = Room->BuyTank(TEXT("tank.test_small"), Reason);
	if (!TestNotNull(FString::Printf(TEXT("The small tank is bought (%s)"), *Reason.ToString()), Small) || !TestTrue(TEXT("...and runs"), Small->IsRunningInSimulation()))
	{
		World.End(*this);
		return false;
	}
	const FGuid SmallId = Small->GetActiveTankId();
	TestTrue(TEXT("...under the id it was bought with"), SmallId == Small->GetTankId() && SmallId != OwnId);
	TestEqual(TEXT("...for its price"), Simulation->GetEconomy().Funds, StartFunds - 100.0, 0.0);
	const TArray<FAquariaTransaction>& Transactions = Simulation->GetEconomy().Transactions;
	TestTrue(TEXT("...recorded for the new tank"), !Transactions.IsEmpty() && Transactions.Last().TankId == SmallId && Transactions.Last().Label == TEXT("Test small")
		&& Transactions.Last().Amount == -100.0);
	const FAquariaBoughtTank* Record = Room->FindBoughtTank(SmallId);
	TestTrue(TEXT("...in the first slot, of its format"), Record && Record->Slot == 1 && Record->FormatId == TEXT("tank.test_small"));
	TestTrue(TEXT("...which the room knows it by"), Room->FindFormatOf(*Small) == Content.SmallFormat.Get());
	TestTrue(TEXT("...standing beside the room's tank"), Small->GetActorTransform().Equals(SlotOf(*Own, *Content.Catalog, 1, SmallGeometry()), 1e-6));
	TestTrue(TEXT("...with its format's size and filter"), Small->Setup.Geometry.InteriorWidthCm == 60.0 && Small->Setup.TankFormat == Content.SmallFormat.Get()
		&& Small->GetFilter()->FilterModel == Content.Internal.Get());
	TestTrue(TEXT("...telling the player it has no heater or light (logged, not warned: it is empty by design)"),
		AnyContains(Small->GetConfigurationWarnings(), TEXT("No heater")) && AnyContains(Small->GetConfigurationWarnings(), TEXT("No light")));
	const FAquariaTankState* SmallState = Simulation->FindTank(SmallId);
	const FAquariaTankState* OwnState = Simulation->FindTank(OwnId);
	if (TestTrue(TEXT("Both tanks are in the simulation"), SmallState && OwnState))
	{
		TestEqual(TEXT("The new tank starts at the room's time"), SmallState->SimTimeSeconds, OwnState->SimTimeSeconds, 0.0);
		TestEqual(TEXT("...holding its format's water"), SmallState->Water.VolumeL, SmallGeometry().GetWaterVolumeL(), 1e-6);
		TestEqual(TEXT("...at the room's temperature"), SmallState->Water.TemperatureC, 21.0, 1e-9);
		TestTrue(TEXT("...with no fish and no aquascape"), SmallState->Fish.IsEmpty() && SmallState->ScapeItems.IsEmpty() && SmallState->Plants.IsEmpty());
		TestTrue(TEXT("...no heater, light, air pump or feeder"), SmallState->Heaters.IsEmpty() && SmallState->Lights.IsEmpty() && SmallState->AirPumps.IsEmpty() && SmallState->Feeders.IsEmpty());
		bool bUnseeded = SmallState->Filters.Num() == 1 && SmallState->Filters[0].ModelId == Content.Internal->GetModelId();
		for (const FAquariaMediaSlotState& Slot : bUnseeded ? SmallState->Filters[0].MediaSlots : TArray<FAquariaMediaSlotState>())
		{
			bUnseeded = bUnseeded && Slot.AobMaturity == 0.0 && Slot.NobMaturity == 0.0;
		}
		TestTrue(TEXT("...and its starter filter, new: its bacteria have to grow"), bUnseeded);
	}
	TestTrue(TEXT("The room lists its own tank, then the bought one"), Room->GetTanks() == TArray<AAquariaTankActor*>{ Own, Small });
	World.Tick(5.0);
	SmallState = Simulation->FindTank(SmallId);
	OwnState = Simulation->FindTank(OwnId);
	TestTrue(TEXT("Both tanks run in step"), SmallState && OwnState && SmallState->SimTimeSeconds == OwnState->SimTimeSeconds && SmallState->SimTimeSeconds > 0.0);

	// The large one, then the funds run short, then the room is full.
	AAquariaTankActor* Large = Room->BuyTank(TEXT("tank.test_large"), Reason);
	TestTrue(TEXT("The large tank is bought into the second slot"), Large && Room->FindBoughtTank(Large->GetTankId()) && Room->FindBoughtTank(Large->GetTankId())->Slot == 2);
	TestEqual(TEXT("...the funds pay for it"), Simulation->GetEconomy().Funds, StartFunds - 400.0, 0.0);
	TestTrue(TEXT("Another large tank is more than the funds"), Room->GetOffer(*Content.LargeFormat, Reason) == EAquariaTankOffer::CannotAfford && Reason.ToString().Contains(TEXT("Test large")));
	TestNull(TEXT("...so it is not bought"), Room->BuyTank(TEXT("tank.test_large"), Reason));
	AAquariaTankActor* Third = Room->BuyTank(TEXT("tank.test_small"), Reason);
	TestTrue(TEXT("A small one fills the last slot"), Third && Room->FindBoughtTank(Third->GetTankId()) && Room->FindBoughtTank(Third->GetTankId())->Slot == 3);
	TestEqual(TEXT("...spending the last coins"), Simulation->GetEconomy().Funds, StartFunds - 500.0, 0.0);
	TestTrue(TEXT("The room is full (which it says before the funds)"), Room->GetOffer(*Content.SmallFormat, Reason) == EAquariaTankOffer::RoomFull && Reason.ToString().Contains(TEXT("full")));
	TestNull(TEXT("...so nothing more is bought"), Room->BuyTank(TEXT("tank.test_small"), Reason));
	TestEqual(TEXT("The room holds four tanks"), Room->GetTanks().Num(), 4);
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomSaveLoadTest, "Aquaria.World.Room.SaveAndLoad", AquariaTest::Flags)

bool FAquariaRoomSaveLoadTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	AddExpectedMessagePlain(TEXT("Load of slot gone refused"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = World.Get()->GetSubsystem<UAquariaSimulationSubsystem>();
	UAquariaRoomSubsystem* Room = World.Get()->GetSubsystem<UAquariaRoomSubsystem>();
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	if (!Simulation || !Room || !TestNotNull(TEXT("The game world has the save subsystem"), Saves))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	const FAquariaSaveStorage Storage(Directory);
	auto Contents = [&Storage](const FString& Slot)
	{
		FString Loaded;
		return FFileHelper::LoadFileToString(Loaded, *Storage.GetSlotPath(Slot)) ? Loaded : FString();
	};
	const FRoomContent Content;
	AAquariaTankActor* Own = SpawnRoomTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Own)
	{
		World.End(*this);
		return false;
	}
	World.Tick(5.0);
	const double StartFunds = Simulation->GetEconomy().Funds;
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The room before any purchase is saved"), Saves->SaveGame(TEXT("before"), Saved));
	TestTrue(TEXT("...with no bought tank"), Contents(TEXT("before")).Contains(TEXT("\"bought_tanks\": []")));

	FText Reason;
	AAquariaTankActor* Small = Room->BuyTank(TEXT("tank.test_small"), Reason);
	if (!TestNotNull(TEXT("The small tank is bought"), Small))
	{
		World.End(*this);
		return false;
	}
	const FGuid SmallId = Small->GetTankId();
	World.Tick(5.0);
	TestTrue(TEXT("The room with its bought tank is saved"), Saves->SaveGame(TEXT("after"), Saved));
	TestTrue(TEXT("...naming its format and slot"), Contents(TEXT("after")).Contains(TEXT("\"format\": \"tank.test_small\"")) && Contents(TEXT("after")).Contains(TEXT("\"slot\": 1")));
	const double SavedTime = Simulation->FindTank(SmallId)->SimTimeSeconds;
	const double SavedFunds = Simulation->GetEconomy().Funds;
	TestEqual(TEXT("...having paid for it"), SavedFunds, StartFunds - 100.0, 0.0);

	AAquariaTankActor* Large = Room->BuyTank(TEXT("tank.test_large"), Reason);
	if (!TestNotNull(TEXT("The large tank is bought after the save"), Large))
	{
		World.End(*this);
		return false;
	}
	const FGuid LargeId = Large->GetTankId();
	World.Tick(5.0);

	// Loading the save takes away the tank bought after it, its state and its cost with it.
	FAquariaLoadResult Loaded;
	if (TestTrue(TEXT("The save loads"), Saves->LoadGame(TEXT("after"), Loaded)))
	{
		TestTrue(TEXT("...saying the later tank was taken away"), AnyContains(Loaded.Notes, TEXT("1 tank(s) bought after the save were taken away.")));
		TestFalse(TEXT("...not that it keeps its state"), AnyContains(Loaded.Notes, *LargeId.ToString()));
		TestFalse(TEXT("...its actor gone"), IsValid(Large));
		TestNull(TEXT("...and its state"), Simulation->FindTank(LargeId));
		TestTrue(TEXT("The tank the save holds stays, the same actor"), IsValid(Small) && Room->GetTanks() == TArray<AAquariaTankActor*>{ Own, Small });
		TestEqual(TEXT("...back at the saved time"), Simulation->FindTank(SmallId)->SimTimeSeconds, SavedTime, 0.0);
		TestEqual(TEXT("The funds are the save's: the later purchase is undone"), Simulation->GetEconomy().Funds, SavedFunds, 0.0);
	}

	// Loading the earlier save takes the bought tank away; loading the later one brings it back.
	if (TestTrue(TEXT("The save from before the purchase loads"), Saves->LoadGame(TEXT("before"), Loaded)))
	{
		TestFalse(TEXT("...taking the bought tank away"), IsValid(Small));
		TestNull(TEXT("...with its state"), Simulation->FindTank(SmallId));
		TestTrue(TEXT("...leaving the room's own"), Room->GetTanks() == TArray<AAquariaTankActor*>{ Own } && Room->GetBoughtTanks().IsEmpty());
		TestEqual(TEXT("...and the funds before it"), Simulation->GetEconomy().Funds, StartFunds, 0.0);
	}
	if (TestTrue(TEXT("The save with the bought tank loads again"), Saves->LoadGame(TEXT("after"), Loaded)))
	{
		TestTrue(TEXT("...setting it up again"), AnyContains(Loaded.Notes, TEXT("1 bought tank(s) of the save were set up in the room.")));
		TestFalse(TEXT("...not that its state waits for a tank"), AnyContains(Loaded.Notes, *SmallId.ToString()));
		const TArray<AAquariaTankActor*> Tanks = Room->GetTanks();
		AAquariaTankActor* Again = Tanks.Num() == 2 ? Tanks[1] : nullptr;
		if (TestNotNull(TEXT("...a new actor for it"), Again))
		{
			TestTrue(TEXT("...with its id, running"), Again->GetTankId() == SmallId && Again->GetActiveTankId() == SmallId && Again->IsRunningInSimulation());
			TestTrue(TEXT("...in its slot"), Again->GetActorTransform().Equals(SlotOf(*Own, *Content.Catalog, 1, SmallGeometry()), 1e-6));
			TestTrue(TEXT("...with its format's size and filter"), Again->Setup.TankFormat == Content.SmallFormat.Get() && Again->GetFilter()->FilterModel == Content.Internal.Get());
			const FAquariaTankState* State = Simulation->FindTank(SmallId);
			TestTrue(TEXT("...and its saved state"), State && State->SimTimeSeconds == SavedTime && State->Water.VolumeL == SmallGeometry().GetWaterVolumeL());
		}
	}

	// A save the room cannot set up is refused, changing nothing.
	FAquariaSaveData Data = Simulation->CaptureSaveData();
	Data.BoughtTanks = Room->GetBoughtTanks();
	TArray<FString> Errors;
	TestTrue(TEXT("The room's own state can be loaded"), Room->CheckLoad(Data, Errors) && Errors.IsEmpty());
	Data.BoughtTanks[0].FormatId = TEXT("tank.gone");
	TestFalse(TEXT("A bought tank of a format the room does not sell cannot"), Room->CheckLoad(Data, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("a tank format this room does not sell")));
	Errors.Reset();
	Data.BoughtTanks[0] = { Own->GetTankId(), TEXT("tank.test_small"), 2 };
	TestFalse(TEXT("Nor a bought tank with a placed tank's id"), Room->CheckLoad(Data, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("has the id of a tank placed in the map")));
	Errors.Reset();
	Data.BoughtTanks[0] = { SmallId, TEXT("tank.test_small"), 2 };
	TestFalse(TEXT("Nor the room's bought tank standing elsewhere"), Room->CheckLoad(Data, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("stands in place 1 as a tank.test_small here, but the save has it in place 2")));
	Errors.Reset();
	Data.BoughtTanks[0] = { SmallId, TEXT("tank.test_large"), 1 };
	TestFalse(TEXT("...or as another format"), Room->CheckLoad(Data, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("in place 1 as a tank.test_large")));
	const FString Gone = Contents(TEXT("after")).Replace(TEXT("tank.test_small"), TEXT("tank.test_gone"));
	TestTrue(TEXT("A save naming an unsold format is written"), FFileHelper::SaveStringToFile(Gone, *Storage.GetSlotPath(TEXT("gone"))));
	const TArray<AAquariaTankActor*> Before = Room->GetTanks();
	TestFalse(TEXT("...and does not load"), Saves->LoadGame(TEXT("gone"), Loaded));
	TestTrue(TEXT("...saying why"), AnyContains(Loaded.Errors, TEXT("a tank format this room does not sell")));
	TestTrue(TEXT("...and the room is as it was"), Room->GetTanks() == Before);
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomBrokenContentTest, "Aquaria.World.Room.BrokenFormatsAndOrphanedTanks", AquariaTest::Flags)

bool FAquariaRoomBrokenContentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	// The room's tank warns of the broken format it sells; the orphaned tank's errors are logged.
	AddExpectedMessagePlain(TEXT("StarterFilter must be set"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("does not sell a tank format whose data has problems"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("the simulation holds no state for it"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("does not run in the simulation until these problems are fixed"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = World.Get()->GetSubsystem<UAquariaSimulationSubsystem>();
	UAquariaRoomSubsystem* Room = World.Get()->GetSubsystem<UAquariaRoomSubsystem>();
	if (!TestNotNull(TEXT("The game world has the simulation"), Simulation) || !TestNotNull(TEXT("...and the room"), Room))
	{
		World.End(*this);
		return false;
	}

	// The catalog sells a format whose data is broken: it has no starter filter.
	FRoomContent Content;
	const TStrongObjectPtr<UAquariaTankFormatDefinition> Broken = MakeFormat(TEXT("tank.test_broken"), TEXT("Test broken"), SmallGeometry(), nullptr, 10);
	Content.Catalog->Formats.Add(Broken.Get());
	AAquariaTankActor* Own = SpawnRoomTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0)));
	if (!Own)
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("The room's tank runs, warning of the broken format"), AnyContains(Own->GetConfigurationWarnings(), TEXT("StarterFilter must be set"))
		&& AnyContains(Own->GetConfigurationWarnings(), TEXT("does not sell a tank format whose data has problems")));
	FText Reason;
	const double Funds = Simulation->GetEconomy().Funds;
	TestTrue(TEXT("The broken format is not offered"), Room->GetOffer(*Broken, Reason) == EAquariaTankOffer::Invalid && Reason.ToString().Contains(TEXT("Test broken is not sold")));
	TestNull(TEXT("...nor bought"), Room->BuyTank(TEXT("tank.test_broken"), Reason));
	TestTrue(TEXT("...saying why"), Reason.ToString().Contains(TEXT("not sold")));
	TestTrue(TEXT("...with nothing paid or set up"), Simulation->GetEconomy().Funds == Funds && Room->GetBoughtTanks().IsEmpty() && Room->GetTanks().Num() == 1);
	TestTrue(TEXT("The sound formats still are"), Room->GetOffer(*Content.SmallFormat, Reason) == EAquariaTankOffer::Available);
	TestNull(TEXT("...and the room finds no sold format by the broken one's id"), Room->FindSoldFormat(TEXT("tank.test_broken")));
	FAquariaSaveData Data = Simulation->CaptureSaveData();
	Data.BoughtTanks = { { FGuid::NewGuid(), TEXT("tank.test_broken"), 1 } };
	TArray<FString> Errors;
	TestFalse(TEXT("A save with a tank of the broken format is refused"), Room->CheckLoad(Data, Errors));
	TestTrue(TEXT("...saying why"), AnyContains(Errors, TEXT("whose data is not valid")));

	// A tank the room spawns whose state was never bought or loaded does not run: a fresh state would be out of step.
	const int32 TankCount = Simulation->GetTankCount();
	const FTransform Where(FVector(500.0, 0.0, 81.0));
	AAquariaTankActor* Orphan = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Where);
	if (TestNotNull(TEXT("A tank is spawned as the room spawns one"), Orphan))
	{
		const FGuid OrphanId = FGuid::NewGuid();
		TestTrue(TEXT("...given a bought tank's id"), Orphan->AssignSpawnedTankId(OrphanId));
		Orphan->Setup = UAquariaRoomSubsystem::MakeBoughtSetup(Own->Setup, *Content.SmallFormat);
		Orphan->Setup.TankFormatCatalog = nullptr;
		Orphan->GetFilter()->FilterModel = Content.Internal.Get();
		Orphan->FinishSpawning(Where);
		TestFalse(TEXT("With no state for it in the simulation, it does not run"), Orphan->IsRunningInSimulation());
		TestTrue(TEXT("...saying why"), AnyContains(Orphan->GetConfigurationErrors(), TEXT("holds no state for it")));
		TestTrue(TEXT("...and builds none, under its id or a temporary one"), !Simulation->FindTank(OrphanId) && Simulation->GetTankCount() == TankCount);
		Orphan->Destroy();
	}
	World.End(*this);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomViewTest, "Aquaria.UI.RoomView", AquariaTest::Flags)

bool FAquariaRoomViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	FAquariaRoomViewInput Input;
	FAquariaRoomView View = AquariaRoomView::Build(Input);
	TestTrue(TEXT("Without its own aquarium the room lists and sells nothing"), !View.bHasRoom && View.Tanks.IsEmpty() && View.Formats.IsEmpty() && View.Chip.IsEmpty()
		&& View.Summary.ToString().Contains(TEXT("not running")));

	// The room's own tank, stocked and its filter established; a bought one, empty and new.
	const FRoomContent Content;
	FAquariaTankState Own;
	Own.Fish.AddDefaulted(2);
	Own.Plants.AddDefaulted(1);
	FAquariaMediaSlotState& OwnSlot = Own.Filters.AddDefaulted_GetRef().MediaSlots.AddDefaulted_GetRef();
	OwnSlot.BioCapacityMgNPerDay = 100.0;
	OwnSlot.AobMaturity = 1.0;
	OwnSlot.NobMaturity = 0.9;
	Own.Filters[0].CurrentFlowLph = 500.0;
	FAquariaTankState New = Own;
	New.Fish.Reset();
	New.Plants.Reset();
	New.Filters[0].MediaSlots[0].AobMaturity = 0.2;
	New.Filters[0].MediaSlots[0].NobMaturity = 0.1;
	Input.bHasRoom = true;
	Input.FreeSlots = 1;
	FAquariaRoomViewInput::FTank& OwnEntry = Input.Tanks.AddDefaulted_GetRef();
	OwnEntry.TankId = FGuid::NewGuid();
	OwnEntry.Name = FText::FromString(TEXT("Placed"));
	OwnEntry.State = &Own;
	FAquariaRoomViewInput::FTank& NewEntry = Input.Tanks.AddDefaulted_GetRef();
	NewEntry.TankId = FGuid::NewGuid();
	NewEntry.Name = FText::FromString(TEXT("Spawned"));
	NewEntry.Format = Content.SmallFormat.Get();
	NewEntry.Geometry = SmallGeometry();
	NewEntry.State = &New;
	NewEntry.Slot = 2;
	FAquariaRoomViewInput::FTank& Stopped = Input.Tanks.AddDefaulted_GetRef();
	Stopped.TankId = FGuid::NewGuid();
	Stopped.Format = Content.LargeFormat.Get();
	Stopped.Slot = 3;
	Input.ViewedTankId = NewEntry.TankId;
	View = AquariaRoomView::Build(Input);
	if (!TestEqual(TEXT("Every tank of the room is listed"), View.Tanks.Num(), 3))
	{
		return false;
	}
	const FAquariaRoomTankView& A = View.Tanks[0];
	const FAquariaRoomTankView& B = View.Tanks[1];
	TestTrue(TEXT("A tank with no format goes by its own name; a bought one by its format's"), A.Name.ToString() == TEXT("Placed") && B.Name.ToString() == TEXT("Test small"));
	TestEqual(TEXT("...its inside size and water"), B.Size.ToString(), FString::Printf(TEXT("60 × 35 × 40 cm · %lld L"), FMath::RoundToInt64(SmallGeometry().GetWaterVolumeL())));
	TestEqual(TEXT("...what it holds"), A.Contents.ToString(), FString(TEXT("2 fish · 1 plant")));
	TestEqual(TEXT("...or that it is empty"), B.Contents.ToString(), FString(TEXT("Empty: no fish or plants yet.")));
	// Its cycle (M33): 100 mg N a day of media needs 20 of each group; this one has 20 and 10.
	TestTrue(TEXT("A cycled, stocked aquarium is not mentioned"), A.Cycling.IsEmpty());
	const FString Nitrite = B.Cycling.ToString();
	TestTrue(FString::Printf(TEXT("A new one is cycling: how far, the stage and how to go on (%s)"), *Nitrite), Nitrite.Contains(TEXT("Cycling (50% of the way)"))
		&& Nitrite.Contains(TEXT("those that turn nitrite into nitrate follow")) && Nitrite.Contains(TEXT("about 60 mg of food a day")));
	auto CyclingOfNew = [&Input]() { return AquariaRoomView::Build(Input).Tanks[1].Cycling.ToString(); };
	New.Filters[0].MediaSlots[0].AobMaturity = 0.05;
	const FString Ammonia = CyclingOfNew();
	TestTrue(FString::Printf(TEXT("...earlier, how to cycle an empty one (%s)"), *Ammonia), Ammonia.Contains(TEXT("Cycling (25% of the way)"))
		&& Ammonia.Contains(TEXT("Feed it about 60 mg of food a day, as if it held fish")) && Ammonia.Contains(TEXT("the bacteria live on")));
	New.Fish.AddDefaulted();
	TestTrue(FString::Printf(TEXT("...or, with fish already in, what to watch (%s)"), *CyclingOfNew()), CyclingOfNew().StartsWith(TEXT("Its filter is still cycling ("))
		&& CyclingOfNew().Contains(TEXT("watch ammonia and nitrite")));
	New.Fish.Reset();
	New.Filters[0].bPowered = false;
	TestTrue(TEXT("A filter that is not running is named, whatever the stage"), CyclingOfNew().StartsWith(TEXT("Its filter is not running")));
	New.Filters[0].bPowered = true;
	New.Filters[0].MediaSlots[0].AobMaturity = 0.3;
	New.Filters[0].MediaSlots[0].NobMaturity = 0.3;
	TestTrue(TEXT("Grown, with clean water: cycled, and fish can go in"), CyclingOfNew().StartsWith(TEXT("Cycled:")) && CyclingOfNew().Contains(TEXT("Add fish a few at a time")));
	New.Water.AmmoniaMgN = 0.5 / AquariaUnits::NitrogenToAmmoniaNH3 * New.Water.VolumeL;
	TestTrue(TEXT("Grown, with ammonia up: nearly cycled"), CyclingOfNew().StartsWith(TEXT("Nearly cycled")) && CyclingOfNew().Contains(TEXT("add fish once both read safe")));
	New.Fish.AddDefaulted();
	TestTrue(TEXT("...and with fish in, the bacteria catching up"), CyclingOfNew().Contains(TEXT("catching up with more waste")));
	New.Fish.Reset();
	New.Water.AmmoniaMgN = 0.0;
	New.Filters[0].MediaSlots[0].BioCapacityMgNPerDay = 0.0;
	TestTrue(TEXT("Without media for bacteria nothing is said of a cycle"), CyclingOfNew().IsEmpty());
	New.Filters[0].MediaSlots[0].BioCapacityMgNPerDay = 100.0;
	New.Filters[0].MediaSlots[0].AobMaturity = 0.2;
	New.Filters[0].MediaSlots[0].NobMaturity = 0.1;

	// The HUD's notice when a tank has just cycled: from the ammonia or nitrite stage to cycled only.
	{
		FAquariaCycleStatus Cycled;
		Cycled.Stage = EAquariaCycleStage::Cycled;
		FAquariaCycleStatus Cycling;
		Cycling.Stage = EAquariaCycleStage::Nitrite;
		const EAquariaCycleStage WasAmmonia = EAquariaCycleStage::Ammonia;
		const EAquariaCycleStage WasNitrite = EAquariaCycleStage::Nitrite;
		const EAquariaCycleStage WasCatchingUp = EAquariaCycleStage::CatchingUp;
		const EAquariaCycleStage WasCycled = EAquariaCycleStage::Cycled;
		TestTrue(TEXT("From cycling to cycled is news: fish can go in"), AquariaRoomView::CycledNotice(&WasNitrite, Cycled, false).ToString().Contains(TEXT("Add fish a few at a time")));
		TestTrue(TEXT("...with fish in, that the bacteria keep up"), AquariaRoomView::CycledNotice(&WasAmmonia, Cycled, true).ToString().Contains(TEXT("keep up with the fish's waste")));
		TestTrue(TEXT("A first look is not"), AquariaRoomView::CycledNotice(nullptr, Cycled, false).IsEmpty());
		TestTrue(TEXT("...nor a return from catching up"), AquariaRoomView::CycledNotice(&WasCatchingUp, Cycled, false).IsEmpty());
		TestTrue(TEXT("...nor staying cycled"), AquariaRoomView::CycledNotice(&WasCycled, Cycled, false).IsEmpty());
		TestTrue(TEXT("...nor progress short of it"), AquariaRoomView::CycledNotice(&WasAmmonia, Cycling, false).IsEmpty());

		// What the HUD notes: catching up on the way to cycled stays cycling, so the notice still comes.
		using AquariaRoomView::NotedStage;
		TestTrue(TEXT("Catching up while cycling is noted as cycling"), NotedStage(&WasNitrite, EAquariaCycleStage::CatchingUp) == EAquariaCycleStage::Nitrite
			&& NotedStage(&WasAmmonia, EAquariaCycleStage::CatchingUp) == EAquariaCycleStage::Ammonia);
		const EAquariaCycleStage NotedNitrite = NotedStage(&WasNitrite, EAquariaCycleStage::CatchingUp);
		TestFalse(TEXT("...so cycled after it is news"), AquariaRoomView::CycledNotice(&NotedNitrite, Cycled, false).IsEmpty());
		TestTrue(TEXT("Catching up after cycled, or first seen, is noted as it is"), NotedStage(&WasCycled, EAquariaCycleStage::CatchingUp) == EAquariaCycleStage::CatchingUp
			&& NotedStage(nullptr, EAquariaCycleStage::CatchingUp) == EAquariaCycleStage::CatchingUp);
		TestTrue(TEXT("Every other stage is noted as it is"), NotedStage(&WasNitrite, EAquariaCycleStage::Cycled) == EAquariaCycleStage::Cycled
			&& NotedStage(&WasCycled, EAquariaCycleStage::Nitrite) == EAquariaCycleStage::Nitrite && NotedStage(&WasAmmonia, EAquariaCycleStage::NoMedia) == EAquariaCycleStage::NoMedia);
	}
	TestTrue(TEXT("Where each stands"), A.Place.ToString() == TEXT("The room's own aquarium.") && B.Place.ToString().Contains(TEXT("place 2")));
	TestTrue(TEXT("A tank that is not running says so"), View.Tanks[2].Contents.ToString() == TEXT("Not running.") && View.Tanks[2].Name.ToString() == TEXT("Test large"));
	TestTrue(TEXT("The one in view is marked"), !A.bViewed && B.bViewed && !View.Tanks[2].bViewed);
	TestEqual(TEXT("The room counts its aquariums and the space left"), View.Summary.ToString(), FString(TEXT("3 aquariums in the room; space for 1 more.")));
	TestEqual(TEXT("The chip names the one in view, of how many"), View.Chip.ToString(), FString(TEXT("Test small · 2 of 3")));
	TestTrue(TEXT("...its tooltip how to switch"), View.ChipTooltip.ToString().Contains(TEXT("Page Up and Page Down")));
	Input.FreeSlots = 0;
	TestEqual(TEXT("A full room says so"), AquariaRoomView::Build(Input).Summary.ToString(), FString(TEXT("3 aquariums in the room; it has no space for more.")));
	Input.ViewedTankId.Invalidate();
	TestTrue(TEXT("With none in view there is no chip"), AquariaRoomView::Build(Input).Chip.IsEmpty());

	// What it sells.
	Input.Tanks.SetNum(1);
	Input.ViewedTankId = OwnEntry.TankId;
	Input.FreeSlots = 3;
	TestTrue(TEXT("One aquarium and none to buy: no choice, so no chip"), AquariaRoomView::Build(Input).Chip.IsEmpty());
	Input.Offers.Add({ Content.SmallFormat.Get(), EAquariaTankOffer::Available, FText::GetEmpty() });
	Input.Offers.Add({ nullptr, EAquariaTankOffer::Available, FText::GetEmpty() });
	Input.Offers.Add({ Content.LockedFormat.Get(), EAquariaTankOffer::Locked, FText::FromString(TEXT("Test locked is locked. Reach reputation 90.")) });
	View = AquariaRoomView::Build(Input);
	TestEqual(TEXT("With some to buy, the chip names the lone aquarium"), View.Chip.ToString(), FString(TEXT("Placed")));
	TestTrue(TEXT("...its tooltip where to buy more"), View.ChipTooltip.ToString().Contains(TEXT("The Tanks panel sells more")));
	if (TestEqual(TEXT("Each format sold is offered (a missing one skipped)"), View.Formats.Num(), 2))
	{
		const FAquariaRoomFormatView& Small = View.Formats[0];
		const FAquariaRoomFormatView& Locked = View.Formats[1];
		TestTrue(TEXT("The small one can be bought"), Small.bCanBuy && Small.Offer == EAquariaTankOffer::Available && Small.Reason.IsEmpty());
		TestEqual(TEXT("...for its price"), Small.BuyLabel.ToString(), FString(TEXT("Buy · 100 coins")));
		TestTrue(TEXT("...saying what comes with it and what does not"), Small.BuyTooltip.ToString().Contains(TEXT("no heater, light, fish or plants")) && Small.BuyTooltip.ToString().Contains(TEXT("no refund")));
		TestTrue(TEXT("...its filter, new"), Small.Filter.ToString().Contains(TEXT("internal filter")) && Small.Filter.ToString().Contains(TEXT("its bacteria have to grow")));
		TestTrue(TEXT("...its size, description and care"), Small.Size.ToString().StartsWith(TEXT("60 × 35 × 40 cm")) && Small.Description.ToString() == TEXT("A test tank.")
			&& Small.CareNotes.ToString() == TEXT("Look after it."));
		TestTrue(TEXT("The locked one cannot, saying why"), !Locked.bCanBuy && Locked.Reason.ToString().Contains(TEXT("reputation 90")) && Locked.BuyTooltip.EqualTo(Locked.Reason));
	}
	TestEqual(TEXT("The panel says what to know"), View.Notes.Num(), 3);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaRoomTanksPanelTest, "Aquaria.World.Room.ViewingAndBuyingFromTheHud", AquariaTest::Flags)

bool FAquariaRoomTanksPanelTest::RunTest(const FString& Parameters)
{
	using namespace AquariaRoomTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSimulationSubsystem* Simulation = World.Get()->GetSubsystem<UAquariaSimulationSubsystem>();
	UAquariaRoomSubsystem* Room = World.Get()->GetSubsystem<UAquariaRoomSubsystem>();
	UAquariaSaveSubsystem* Saves = World.Get()->GetSubsystem<UAquariaSaveSubsystem>();
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	const FRoomContent Content;
	AAquariaTankActor* Own = Simulation && Room && Saves ? SpawnRoomTank(*this, World.Get(), Content, FTransform(FVector(0.0, 0.0, 81.0))) : nullptr;
	AAquariaPlayerController* Controller = World.Get()->SpawnActor<AAquariaPlayerController>();
	AAquariaCameraPawn* Pawn = World.Get()->SpawnActor<AAquariaCameraPawn>(FVector(0.0, -300.0, 150.0), FRotator::ZeroRotator);
	if (!Own || !TestNotNull(TEXT("The player controller spawns"), Controller) || !TestNotNull(TEXT("The camera pawn spawns"), Pawn))
	{
		World.End(*this);
		return false;
	}
	Saves->SetDirectoryOverride(Directory);
	Controller->ClientSetHUD(AAquariaHUD::StaticClass());
	Controller->Possess(Pawn);
	AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD());
	if (!TestNotNull(TEXT("The controller gets the Aquaria HUD"), Hud) || !TestTrue(TEXT("The camera frames the room's aquarium"), Controller->GetFocusedTank() == Own))
	{
		World.End(*this);
		return false;
	}
	const FGuid OwnId = Own->GetActiveTankId();
	Hud->RefreshNow();
	const FAquariaRoomView* View = &Hud->GetHudState().Room;
	TestTrue(TEXT("The HUD shows the room: its aquarium and what it sells"), View->bHasRoom && View->Tanks.Num() == 1 && View->Formats.Num() == 3 && View->Tanks[0].bViewed);
	TestEqual(TEXT("...the chip naming the one in view"), View->Chip.ToString(), FString(TEXT("Test large")));
	FAquariaSaveResult Saved;
	TestTrue(TEXT("The room is saved before any purchase"), Saves->SaveGame(TEXT("before"), Saved));

	// The Tanks panel's Buy asks for confirmation first.
	Hud->OpenPanel(EAquariaHudPanel::Tanks);
	TSharedPtr<SAquariaHud> Widget = Hud->GetHudWidget();
	if (TestTrue(TEXT("The Slate UI exists"), Widget.IsValid()))
	{
		TestFalse(TEXT("The first click on Buy only arms it"), Widget->HandleAction(FAquariaHudAction::MakeBuyTank(TEXT("tank.test_small"))));
		TestTrue(TEXT("...buying nothing yet"), Room->GetBoughtTanks().IsEmpty());
	}

	// Buying: the camera turns to the new aquarium, and the HUD says what comes next.
	const double Funds = Simulation->GetEconomy().Funds;
	TestFalse(TEXT("A locked aquarium is not bought"), Hud->BuyTank(TEXT("tank.test_locked")));
	Hud->RefreshNow();
	TestTrue(TEXT("...saying why"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("Test locked is locked")));
	TestTrue(TEXT("The small aquarium is bought"), Hud->BuyTank(TEXT("tank.test_small")));
	AAquariaTankActor* Small = Room->GetTanks().Num() == 2 ? Room->GetTanks()[1] : nullptr;
	if (!TestNotNull(TEXT("...and set up in the room"), Small))
	{
		World.End(*this);
		return false;
	}
	const FGuid SmallId = Small->GetActiveTankId();
	TestEqual(TEXT("...paid for"), Simulation->GetEconomy().Funds, Funds - 100.0, 0.0);
	TestTrue(TEXT("...and in view"), Controller->GetFocusedTank() == Small && Hud->GetHudState().TankId == SmallId);
	const FString Said = Hud->GetHudState().Feedback.ToString();
	TestTrue(TEXT("The HUD says it was set up, what to do next and what it cost"), Said.Contains(TEXT("The Test small is set up")) && Said.Contains(TEXT("install a heater and a light"))
		&& Said.Contains(TEXT("Paid 100 coins")));
	View = &Hud->GetHudState().Room;
	TestTrue(TEXT("The panel lists both, the new one in view and cycling"), View->Tanks.Num() == 2 && View->Tanks[1].bViewed && !View->Tanks[1].Cycling.IsEmpty());
	TestEqual(TEXT("...the chip naming it"), View->Chip.ToString(), FString(TEXT("Test small · 2 of 2")));

	// The new aquarium cycling (M33): the HUD says when it has cycled, by the way it usually goes (its
	// nitrite converters grown while nitrite still reads high: catching up), and a load is not news.
	{
		Simulation->RunSteps(1);
		const FAquariaSaveData Base = Simulation->CaptureSaveData();
		const FAquariaTankState* BaseSmall = Base.Tanks.FindByPredicate([SmallId](const FAquariaTankState& Tank) { return Tank.TankId == SmallId; });
		const FAquariaCycleStatus New = BaseSmall ? AquariaCycling::Assess(*BaseSmall, Simulation->GetTuning(), Simulation->GetWaterGuidance()) : FAquariaCycleStatus();
		if (TestTrue(TEXT("The new aquarium is cycling, and the HUD has seen it so"), BaseSmall && New.Stage == EAquariaCycleStage::Ammonia && New.CapacityMgNPerDay > 0.0))
		{
			// Loads the bought aquarium with each group of bacteria at a share of what counts as cycled,
			// no ammonia, and nitrite at a reading (mg/L).
			const double NeededMaturity = New.NeededMgNPerDay / New.CapacityMgNPerDay;
			auto LoadSmall = [&](double AobShare, double NobShare, double NitriteMgPerL)
			{
				FAquariaSaveData Data = Base;
				FAquariaTankState* State = Data.Tanks.FindByPredicate([SmallId](const FAquariaTankState& Tank) { return Tank.TankId == SmallId; });
				for (FAquariaFilterState& Filter : State->Filters)
				{
					for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
					{
						Slot.AobMaturity = Slot.BioCapacityMgNPerDay > 0.0 ? FMath::Min(1.0, NeededMaturity * AobShare) : 0.0;
						Slot.NobMaturity = Slot.BioCapacityMgNPerDay > 0.0 ? FMath::Min(1.0, NeededMaturity * NobShare) : 0.0;
					}
				}
				State->Water.AmmoniaMgN = 0.0;
				State->Water.NitriteMgN = NitriteMgPerL / AquariaUnits::NitrogenToNitriteNO2 * State->Water.VolumeL;
				FAquariaLoadReport Report;
				return Simulation->ApplySaveData(Data, Report);
			};
			auto StageOfSmall = [&]() { return AquariaCycling::Assess(*Simulation->FindTank(SmallId), Simulation->GetTuning(), Simulation->GetWaterGuidance()).Stage; };

			// Loaded cycled while the HUD had it cycling: not news, even a step later.
			TestTrue(TEXT("Loaded cycled"), LoadSmall(1.5, 1.5, 0.0) && StageOfSmall() == EAquariaCycleStage::Cycled);
			Simulation->RunSteps(1);
			Hud->RefreshNow();
			TestFalse(TEXT("A load says nothing of a cycle"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("has cycled")));

			// Its nitrite converters a hair short, with nitrite above Caution to grow on: they grow past
			// what is needed at once, and nitrite falls to Safe over the hours after.
			TestTrue(TEXT("Loaded at the nitrite stage"), LoadSmall(1.5, 1.0 - 1e-6, 0.3) && StageOfSmall() == EAquariaCycleStage::Nitrite);
			bool bCaughtUp = false;
			int32 Steps = 0;
			while (Steps < 4000 && StageOfSmall() != EAquariaCycleStage::Cycled)
			{
				Simulation->RunSteps(1);
				++Steps;
				bCaughtUp |= StageOfSmall() == EAquariaCycleStage::CatchingUp;
			}
			Hud->RefreshNow();
			const FString Cycled = Hud->GetHudState().Feedback.ToString();
			TestTrue(FString::Printf(TEXT("Cycled after %d steps, catching up on the way"), Steps), Steps < 4000 && bCaughtUp);
			TestTrue(FString::Printf(TEXT("...the HUD says so, and that fish can come (%s)"), *Cycled), Cycled.Contains(TEXT("The filter has cycled")) && Cycled.Contains(TEXT("Add fish a few at a time")));
			TestTrue(TEXT("...and the Tanks panel too"), Hud->GetHudState().Room.Tanks.Num() == 2 && Hud->GetHudState().Room.Tanks[1].Cycling.ToString().StartsWith(TEXT("Cycled:")));
		}
	}

	// Switching: the keys cycle in the room's order; View turns to one.
	TestTrue(TEXT("Page Down goes on to the next, wrapping round to the room's own"), Controller->CycleTank(1) && Controller->GetFocusedTank() == Own);
	TestTrue(TEXT("...and the HUD shows it"), Hud->GetHudState().TankId == OwnId && Hud->GetHudState().Room.Chip.ToString() == TEXT("Test large · 1 of 2"));
	TestTrue(TEXT("Page Up goes back"), Controller->CycleTank(-1) && Controller->GetFocusedTank() == Small);
	TestTrue(TEXT("View turns to an aquarium of the room"), Hud->ViewTank(OwnId) && Controller->GetFocusedTank() == Own);
	TestFalse(TEXT("...but not to one that is not there"), Hud->ViewTank(FGuid::NewGuid()));
	TestTrue(TEXT("...saying so"), Hud->GetHudState().Feedback.ToString().Contains(TEXT("not in the room")));

	// A problem in an aquarium not in view is said all the same, naming the aquarium (M24).
	TestTrue(TEXT("The new aquarium is viewed"), Controller->FocusTank(Small));
	{
		FAquariaSaveData Brink = Simulation->CaptureSaveData();
		FAquariaTankState* OwnState = Brink.Tanks.FindByPredicate([OwnId](const FAquariaTankState& Tank) { return Tank.TankId == OwnId; });
		FAquariaLoadReport BrinkReport;
		if (TestTrue(TEXT("The room's own aquarium has fish"), OwnState && !OwnState->Fish.IsEmpty()))
		{
			OwnState->Fish[0].Health = 1e-4;
			OwnState->Fish[0].Stress = 1.0;
			TestTrue(TEXT("...one of them at the brink"), Simulation->ApplySaveData(Brink, BrinkReport));
			Simulation->RunSteps(2);
			Hud->RefreshNow();
			const FString Elsewhere = Hud->GetHudState().Feedback.ToString();
			TestTrue(FString::Printf(TEXT("Its death is said, naming the aquarium (%s)"), *Elsewhere), Elsewhere.StartsWith(TEXT("In Test large (not in view): A fish died")));
			TestTrue(TEXT("...while the one in view stays in view"), Controller->GetFocusedTank() == Small);
		}
	}

	// Construction mode works in one aquarium: switching leaves it.
	TestTrue(TEXT("The new aquarium is viewed"), Controller->FocusTank(Small));
	TestTrue(TEXT("...and can be aquascaped"), Controller->ToggleConstruction() && Controller->GetConstruction()->GetTank() == Small);
	TestTrue(TEXT("Switching to another"), Controller->CycleTank(1) && Controller->GetFocusedTank() == Own);
	TestFalse(TEXT("...leaves construction mode"), Controller->GetConstruction()->IsActive());

	// A load that takes the aquarium in view away turns the camera to the room's own.
	TestTrue(TEXT("The new aquarium is viewed again"), Controller->FocusTank(Small));
	FAquariaLoadResult Loaded;
	TestTrue(TEXT("The save from before it was bought loads"), Saves->LoadGame(TEXT("before"), Loaded));
	TestFalse(TEXT("...taking it away"), IsValid(Small));
	TestTrue(TEXT("...and the camera turns to the room's own"), Controller->GetFocusedTank() == Own);
	Hud->RefreshNow();
	TestTrue(TEXT("...which the HUD shows"), Hud->GetHudState().bHasTank && Hud->GetHudState().TankId == OwnId && Hud->GetHudState().Room.Tanks.Num() == 1);
	TestFalse(TEXT("With one aquarium left, Page Down has nowhere to go"), Controller->CycleTank(1));

	// The camera keeps clear of the room's other aquariums (M25): the room says when one comes or goes.
	const FAquariaOrbitCamera& Orbit = Pawn->GetOrbitCamera();
	TestEqual(TEXT("With the bought aquarium gone, the camera has nothing to keep clear of"), Orbit.GetScene().Obstacles.Num(), 0);
	FText BuyReason;
	AAquariaTankActor* Beside = Room->BuyTank(TEXT("tank.test_small"), BuyReason);
	if (TestNotNull(TEXT("An aquarium is bought while the room's own is in view"), Beside))
	{
		TestTrue(TEXT("...which stays in view"), Controller->GetFocusedTank() == Own);
		TestEqual(TEXT("...and the camera learns that the new one stands beside it"), Orbit.GetScene().Obstacles.Num(), 1);
		FBox BesideBox = Beside->Setup.Geometry.GetOuterBox();
		BesideBox.Min.Z = Beside->Setup.Geometry.GetFloorZ();
		const FBox BesideWorld = BesideBox.TransformBy(Beside->GetActorTransform()).ExpandBy(Orbit.GetSettings().KeepOutMarginCm - 1e-3);
		const FVector OwnRight = FRotator(0.0, Own->GetFrontYawDeg(), 0.0).RotateVector(FVector::RightVector);
		const bool bOnTheRight = FVector::DotProduct(Beside->GetActorLocation() - Own->GetActorLocation(), OwnRight) > 0.0;
		Pawn->SetView(bOnTheRight ? EAquariaCameraView::Right : EAquariaCameraView::Left);
		const FAquariaOrbitCameraState Toward = Orbit.GetGoal();
		TestTrue(TEXT("The side view towards it satisfies every limit"), Orbit.SatisfiesLimits(Toward));
		TestFalse(TEXT("...standing outside it, with the margin"), BesideWorld.IsInside(Toward.GetCameraLocation()));
		TestTrue(TEXT("...with nothing of it between the camera and the focus"),
			FAquariaOrbitCamera::RayEntryDistance(BesideWorld, Toward.Focus, -Toward.GetRotation().Vector()) >= Toward.ArmCm - 1e-3);
	}
	World.End(*this);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
