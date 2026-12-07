// M34 tests: keeping the player's progress. Setting a slot's saves aside, when the game saves by
// itself, the Settings card and messages, and the whole round in game worlds: a first start, saves
// on the timer and on quitting, going on from the save, a new aquarium, and a save that cannot be
// loaded.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Save/AquariaAutoSaveSubsystem.h"
#include "Save/AquariaSaveCodec.h"
#include "Save/AquariaSaveStorage.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaDebugText.h"
#include "UI/AquariaProgressView.h"

namespace AquariaAutoSaveTests
{
	FString MakeDirectory()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("AutoSaveTests"), FGuid::NewGuid().ToString());
	}

	FString ReadText(const FString& Path)
	{
		FString Text;
		return FFileHelper::LoadFileToString(Text, *Path) ? Text : FString(TEXT("<no file>"));
	}

	/** The game time a save file holds (its first tank's), or -1 if it does not read. */
	double SavedSimTime(const FString& Path)
	{
		FAquariaSaveData Data;
		TArray<FString> Notes;
		TArray<FString> Errors;
		if (!AquariaSaveCodec::FromJsonString(ReadText(Path), FAquariaSaveMigrator::MakeDefault(), Data, Notes, Errors))
		{
			return -1.0;
		}
		return AquariaSaveCodec::Summarize(Data, TEXT("quick"), false).SimTimeSeconds;
	}

	struct FContent
	{
		TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
		TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
		TStrongObjectPtr<UAquariaFilterModelDefinition> Filter = AquariaTest::MakeFilterModel();
		AquariaTest::FTestScape Scape;
	};

	/** A running tank with the id TankId, so a later world's tank takes the same saved state. */
	AAquariaTankActor* SpawnTank(FAutomationTestBase& Test, UWorld* World, const FContent& Content, const FGuid& TankId)
	{
		const FTransform Where(FVector(0.0, 0.0, 81.0));
		AAquariaTankActor* Tank = World->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Where);
		if (!Test.TestNotNull(TEXT("The tank spawns"), Tank))
		{
			return nullptr;
		}
		Tank->Setup = AquariaTest::MakeSetup(Content.Small.Get(), Content.Large.Get(), Content.Scape);
		Tank->GetFilter()->FilterModel = Content.Filter.Get();
		if (const FStructProperty* Property = FindFProperty<FStructProperty>(AAquariaTankActor::StaticClass(), TEXT("TankId")))
		{
			*Property->ContainerPtrToValuePtr<FGuid>(Tank) = TankId;
		}
		Tank->FinishSpawning(Where);
		return Test.TestTrue(TEXT("The tank runs"), Tank->IsRunningInSimulation()) && Test.TestEqual(TEXT("...with the id given"), Tank->GetActiveTankId(), TankId) ? Tank : nullptr;
	}

	/** A world's simulation, saves and automatic saving, the saves sent to Directory and the events recorded. */
	struct FRound
	{
		UAquariaSimulationSubsystem* Simulation = nullptr;
		UAquariaSaveSubsystem* Saves = nullptr;
		UAquariaAutoSaveSubsystem* AutoSave = nullptr;
		TSharedRef<TArray<FAquariaAutoSaveEvent>> Events = MakeShared<TArray<FAquariaAutoSaveEvent>>();

		bool Bind(FAutomationTestBase& Test, UWorld* World, const FString& Directory)
		{
			Simulation = World->GetSubsystem<UAquariaSimulationSubsystem>();
			Saves = World->GetSubsystem<UAquariaSaveSubsystem>();
			AutoSave = World->GetSubsystem<UAquariaAutoSaveSubsystem>();
			if (!Test.TestNotNull(TEXT("The game world has the simulation"), Simulation) || !Test.TestNotNull(TEXT("...the saves"), Saves)
				|| !Test.TestNotNull(TEXT("...and the automatic saving"), AutoSave))
			{
				return false;
			}
			Saves->SetDirectoryOverride(Directory);
			TSharedRef<TArray<FAquariaAutoSaveEvent>> Recorded = Events;
			AutoSave->OnAutoSave.AddLambda([Recorded](const FAquariaAutoSaveEvent& Event) { Recorded->Add(Event); });
			return true;
		}

		int32 Count(EAquariaAutoSaveEvent Kind, bool bOnQuit = false) const
		{
			return Events->FilterByPredicate([Kind, bOnQuit](const FAquariaAutoSaveEvent& Event) { return Event.Kind == Kind && Event.bOnQuit == bOnQuit; }).Num();
		}
	};
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveSetAsideTest, "Aquaria.Save.SetAside", AquariaTest::Flags)

bool FAquariaSaveSetAsideTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAutoSaveTests;
	const FString Directory = MakeDirectory();
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FAquariaSaveStorage Storage(Directory);
	const FString Slot = TEXT("quick");
	auto Put = [](const FString& Path, const TCHAR* Text) { return FFileHelper::SaveStringToFile(FString(Text), *Path); };
	auto At = [&Directory](const TCHAR* Name) { return FPaths::Combine(Directory, Name); };

	{
		TArray<FString> Paths;
		TArray<FString> Errors;
		TestTrue(TEXT("An empty slot is set aside at once"), Storage.SetAside(Slot, Paths, Errors));
		TestTrue(TEXT("...moving nothing"), Paths.IsEmpty() && Errors.IsEmpty());
		TestFalse(TEXT("An invalid slot name is refused"), Storage.SetAside(TEXT("a/b"), Paths, Errors));
		TestFalse(TEXT("...saying why"), Errors.IsEmpty());
	}

	// A save and its backup go aside as a pair, contents unchanged.
	Put(Storage.GetSlotPath(Slot), TEXT("latest one"));
	Put(Storage.GetBackupPath(Slot), TEXT("backup one"));
	{
		TArray<FString> Paths;
		TArray<FString> Errors;
		TestTrue(TEXT("A save and its backup are set aside"), Storage.SetAside(Slot, Paths, Errors));
		TestEqual(TEXT("...the latest first, then the backup"), Paths, TArray<FString>{ At(TEXT("quick.set-aside.json")), At(TEXT("quick.set-aside.backup.json")) });
		TestFalse(TEXT("...leaving the slot empty"), Storage.HasMain(Slot) || Storage.HasBackup(Slot));
		TestEqual(TEXT("...the latest save unchanged"), ReadText(At(TEXT("quick.set-aside.json"))), FString(TEXT("latest one")));
		TestEqual(TEXT("...and its backup"), ReadText(At(TEXT("quick.set-aside.backup.json"))), FString(TEXT("backup one")));
	}
	// The next pair takes the next number free for both; a lone backup keeps that number too.
	Put(Storage.GetSlotPath(Slot), TEXT("latest two"));
	{
		TArray<FString> Paths;
		TArray<FString> Errors;
		TestTrue(TEXT("A save with no backup is set aside"), Storage.SetAside(Slot, Paths, Errors));
		TestEqual(TEXT("...as the second"), Paths, TArray<FString>{ At(TEXT("quick.set-aside-2.json")) });
	}
	Put(At(TEXT("quick.set-aside-3.backup.json")), TEXT("in the way"));
	Put(Storage.GetBackupPath(Slot), TEXT("backup three"));
	{
		TArray<FString> Paths;
		TArray<FString> Errors;
		TestTrue(TEXT("A lone backup is set aside"), Storage.SetAside(Slot, Paths, Errors));
		TestEqual(TEXT("...past a number half taken"), Paths, TArray<FString>{ At(TEXT("quick.set-aside-4.backup.json")) });
		TestEqual(TEXT("...and the file in the way is untouched"), ReadText(At(TEXT("quick.set-aside-3.backup.json"))), FString(TEXT("in the way")));
	}

	// Deleting the slot takes every set-aside file, and no other file.
	Put(At(TEXT("quick.set-asideX.json")), TEXT("not the slot's"));
	Put(At(TEXT("quick.set-aside-x.json")), TEXT("not the slot's"));
	Put(At(TEXT("quick.damaged.backup.json")), TEXT("not a name the slot makes"));
	TestTrue(TEXT("The slot is deleted"), Storage.DeleteSlot(Slot));
	for (const TCHAR* Gone : { TEXT("quick.set-aside.json"), TEXT("quick.set-aside.backup.json"), TEXT("quick.set-aside-2.json"), TEXT("quick.set-aside-3.backup.json"), TEXT("quick.set-aside-4.backup.json") })
	{
		TestFalse(FString::Printf(TEXT("%s is deleted"), Gone), IFileManager::Get().FileExists(*At(Gone)));
	}
	for (const TCHAR* Kept : { TEXT("quick.set-asideX.json"), TEXT("quick.set-aside-x.json"), TEXT("quick.damaged.backup.json") })
	{
		TestTrue(FString::Printf(TEXT("%s is kept"), Kept), IFileManager::Get().FileExists(*At(Kept)));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAutoSavePolicyTest, "Aquaria.Save.AutoSavePolicy", AquariaTest::Flags)

bool FAquariaAutoSavePolicyTest::RunTest(const FString& Parameters)
{
	using AquariaAutoSave::WhyOff;
	TestTrue(TEXT("A game saves by itself"), WhyOff(EWorldType::Game, false, false, false) == EAquariaAutoSaveOff::None);
	TestTrue(TEXT("The editor's Play does not"), WhyOff(EWorldType::PIE, false, false, false) == EAquariaAutoSaveOff::NotAGame);
	TestTrue(TEXT("...nor the editor's world"), WhyOff(EWorldType::Editor, false, false, false) == EAquariaAutoSaveOff::NotAGame);
	TestTrue(TEXT("...nor a game while tests run"), WhyOff(EWorldType::Game, true, true, true) == EAquariaAutoSaveOff::Testing);
	TestTrue(TEXT("...nor a soak or capture run"), WhyOff(EWorldType::Game, false, true, true) == EAquariaAutoSaveOff::Diagnostics);
	TestTrue(TEXT("...nor one started with the off switch"), WhyOff(EWorldType::Game, false, false, true) == EAquariaAutoSaveOff::CommandLine);

	TArray<FString> Errors;
	TestEqual(TEXT("It saves every 5 minutes"), AquariaAutoSave::ParseInterval(TEXT("-game"), Errors), 300.0, 0.0);
#if !UE_BUILD_SHIPPING
	TestEqual(TEXT("...or as a development build is told"), AquariaAutoSave::ParseInterval(TEXT("-AquariaAutoSaveSeconds=12"), Errors), 12.0, 0.0);
	TestEqual(TEXT("...never more often than every 5 s"), AquariaAutoSave::ParseInterval(TEXT("-AquariaAutoSaveSeconds=1"), Errors), 5.0, 0.0);
	TestTrue(TEXT("...with no note so far"), Errors.IsEmpty());
	TestEqual(TEXT("A value that is not a number keeps 5 minutes"), AquariaAutoSave::ParseInterval(TEXT("-AquariaAutoSaveSeconds=soon"), Errors), 300.0, 0.0);
	TestEqual(TEXT("...noting it"), Errors.Num(), 1);
#endif
	TestEqual(TEXT("The off switch"), FString(AquariaAutoSave::GetOffSwitch()), FString(TEXT("AquariaNoAutoSave")));

	// Two copies of the game: the save folder's lock is held by one process at a time.
	const FString LockDir = AquariaAutoSaveTests::MakeDirectory();
	ON_SCOPE_EXIT
	{
		AquariaAutoSave::UnlockSaveFolderForTest(LockDir);
		IFileManager::Get().DeleteDirectory(*LockDir, false, true);
	};
	const FString LockFile = FPaths::Combine(LockDir, AquariaAutoSave::GetLockFileName());
	FString LockPath;
	{
		// Another copy holds it as the game does: open for writing, shared for reading only.
		TUniquePtr<FArchive> Other(IFileManager::Get().CreateFileWriter(*LockFile, FILEWRITE_AllowRead | FILEWRITE_Silent));
		TestNotNull(TEXT("Another copy holds the folder's lock"), Other.Get());
		TestFalse(TEXT("...so this one does not get it"), AquariaAutoSave::TryLockSaveFolder(LockDir, LockPath));
		TestEqual(TEXT("...naming it"), LockPath, FPaths::ConvertRelativePathToFull(LockFile));
	}
	TestTrue(TEXT("Once the other lets it go, this one takes it"), AquariaAutoSave::TryLockSaveFolder(LockDir, LockPath));
	TestTrue(TEXT("...and keeps it (each world of this process asks again)"), AquariaAutoSave::TryLockSaveFolder(LockDir, LockPath));
	{
		TUniquePtr<FArchive> Other(IFileManager::Get().CreateFileWriter(*LockFile, FILEWRITE_AllowRead | FILEWRITE_Silent));
		TestNull(TEXT("...so another copy cannot"), Other.Get());
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaProgressViewTest, "Aquaria.UI.Panels.ProgressView", AquariaTest::Flags)

bool FAquariaProgressViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaProgressView;
	TestEqual(TEXT("Minutes"), IntervalText(300.0).ToString(), FString(TEXT("every 5 minutes")));
	TestEqual(TEXT("Seconds"), IntervalText(30.0).ToString(), FString(TEXT("every 30 seconds")));
	TestEqual(TEXT("One second"), IntervalText(1.0).ToString(), FString(TEXT("every 1 second")));

	const FDateTime NowUtc(2026, 12, 7, 15, 0, 0);
	const FTimespan Offset = FTimespan::FromHours(1.0);
	FAquariaAutoSaveStatus Status;
	Status.Off = EAquariaAutoSaveOff::None;
	Status.bStarted = true;
	Status.Directory = TEXT("C:/Saves/Aquaria");
	FAquariaProgressView View = Build(Status, NowUtc, Offset);
	TestTrue(TEXT("The card is shown"), View.bAvailable);
	TestTrue(TEXT("It says how often the aquarium is saved"), View.Summary.ToString().Contains(TEXT("Saved by itself every 5 minutes")) && View.Summary.ToString().Contains(TEXT("when you quit")));
	TestEqual(TEXT("A new aquarium is not saved yet"), View.LastSaved.ToString(), FString(TEXT("Not saved yet: this aquarium is new.")));
	TestTrue(TEXT("It names the folder"), View.Folder.ToString().Contains(TEXT("C:/Saves/Aquaria")));
	TestTrue(TEXT("A new aquarium can be started"), View.bCanStartNew && View.StartNewTooltip.ToString().Contains(TEXT("never deleted")));
	TestTrue(TEXT("No problem"), View.Problem.IsEmpty());

	Status.bHasSaved = true;
	Status.LastSaved.SimTimeSeconds = 2.0 * 86400.0 + 14.0 * 3600.0;
	Status.LastSaved.SavedAtUtc = FDateTime(2026, 12, 7, 14, 42, 0);
	const FString GameTime = AquariaDebugText::FormatGameTime(Status.LastSaved.SimTimeSeconds);
	View = Build(Status, NowUtc, Offset);
	TestEqual(TEXT("The last save, at the player's clock"), View.LastSaved.ToString(), FString::Printf(TEXT("Last saved: the aquarium of %s, at 15:42."), *GameTime));
	Status.bUnsaved = true;
	TestTrue(TEXT("...saying it changed since"), Build(Status, NowUtc, Offset).LastSaved.ToString().EndsWith(TEXT("It has changed since.")));
	TestTrue(TEXT("...with the date on another day"), Build(Status, NowUtc + FTimespan::FromDays(1.0), Offset).LastSaved.ToString().Contains(TEXT("on 2026-12-07 at 15:42")));
	Status.LastErrors = { TEXT("The disk is full.") };
	TestTrue(TEXT("A failed save is shown"), Build(Status, NowUtc, Offset).Problem.ToString().Contains(TEXT("The last save failed: The disk is full.")));

	Status.Off = EAquariaAutoSaveOff::SaveNotLoaded;
	TestTrue(TEXT("A save not loaded: save by hand"), Build(Status, NowUtc, Offset).Summary.ToString().Contains(TEXT("could not be loaded")) && Build(Status, NowUtc, Offset).Summary.ToString().Contains(TEXT("F5")));
	Status.Off = EAquariaAutoSaveOff::NotAGame;
	TestTrue(TEXT("The editor's Play saves with F5"), Build(Status, NowUtc, Offset).Summary.ToString().Contains(TEXT("editor's Play")));
	Status.Off = EAquariaAutoSaveOff::CommandLine;
	TestTrue(TEXT("The off switch is named"), Build(Status, NowUtc, Offset).Summary.ToString().Contains(TEXT("-AquariaNoAutoSave")));
	TestTrue(TEXT("...and a new aquarium can be started"), Build(Status, NowUtc, Offset).bCanStartNew);
	Status.Off = EAquariaAutoSaveOff::AnotherCopy;
	View = Build(Status, NowUtc, Offset);
	TestTrue(TEXT("Another copy of the game is named"), View.Summary.ToString().Contains(TEXT("another copy of the game")));
	TestTrue(TEXT("...and no new aquarium can be started meanwhile"), !View.bCanStartNew && View.StartNewTooltip.ToString().Contains(TEXT("another copy")));

	// Messages.
	bool bProblem = true;
	FAquariaAutoSaveEvent Event;
	Event.Kind = EAquariaAutoSaveEvent::Continued;
	Event.Summary.SimTimeSeconds = Status.LastSaved.SimTimeSeconds;
	TestEqual(TEXT("Going on from the save"), Message(Event, bProblem).ToString(), FString::Printf(TEXT("Welcome back: your aquarium goes on from %s, where it was saved."), *GameTime));
	TestFalse(TEXT("...is no problem"), bProblem);
	Event.Summary.bFromBackup = true;
	TestTrue(TEXT("...or from its backup"), Message(Event, bProblem).ToString().Contains(TEXT("its backup save")));

	Event = FAquariaAutoSaveEvent();
	Event.Kind = EAquariaAutoSaveEvent::NotContinued;
	Event.LatestState = EAquariaSaveFileState::FromNewerGame;
	TestTrue(TEXT("A save from a newer game"), Message(Event, bProblem).ToString().Contains(TEXT("made by a newer version of the game")) && Message(Event, bProblem).ToString().Contains(TEXT("not deleted")));
	TestTrue(TEXT("...is a problem"), bProblem);
	Event.LatestState = EAquariaSaveFileState::Usable;
	Event.Errors = { TEXT("The save's room cannot be set up here.") };
	TestTrue(TEXT("...or what kept it from loading"), Message(Event, bProblem).ToString().Contains(TEXT("The save's room cannot be set up here.")));
	TestTrue(TEXT("...saying nothing is saved by itself when it could not be set aside"), Message(Event, bProblem).ToString().Contains(TEXT("Nothing is saved by itself until you save (F5)")));
	Event.SetAsideName = TEXT("quick.set-aside-1.json");
	TestTrue(TEXT("Set aside, it names the file, and saving goes on"), Message(Event, bProblem).ToString().Contains(TEXT("kept in the save folder as quick.set-aside-1.json, not deleted"))
		&& Message(Event, bProblem).ToString().Contains(TEXT("is saved by itself")));

	Event = FAquariaAutoSaveEvent();
	Event.Kind = EAquariaAutoSaveEvent::AnotherCopy;
	TestTrue(TEXT("Another copy of the game is said"), Message(Event, bProblem).ToString().Contains(TEXT("Another copy of the game is running")));
	TestTrue(TEXT("...as a problem"), bProblem);
	Event.Kind = EAquariaAutoSaveEvent::NewFailed;
	Event.Errors = { TEXT("The map is missing.") };
	Event.SetAsideName = TEXT("quick.set-aside-2.json");
	TestTrue(TEXT("A new aquarium whose map did not open is said, with why"), Message(Event, bProblem).ToString().Contains(TEXT("could not be opened: The map is missing. This aquarium goes on"))
		&& Message(Event, bProblem).ToString().Contains(TEXT("quick.set-aside-2.json")));
	TestTrue(TEXT("...as a problem"), bProblem);

	Event = FAquariaAutoSaveEvent();
	Event.Kind = EAquariaAutoSaveEvent::StartedNew;
	TestTrue(TEXT("A first start"), Message(Event, bProblem).ToString().StartsWith(TEXT("A new aquarium. It is saved by itself")));
	TestFalse(TEXT("...is no problem"), bProblem);
	Event.bOnRequest = true;
	Event.bSavesByItself = true;
	TestTrue(TEXT("A new one asked for, with nothing set aside, is saved by itself"), Message(Event, bProblem).ToString().Contains(TEXT("It is saved by itself")));
	Event.bSavesByItself = false;
	TestTrue(TEXT("...or, where nothing is, says to save with F5"), Message(Event, bProblem).ToString().Contains(TEXT("Nothing is saved by itself here: save with F5")));
	Event.SetAsideName = TEXT("quick.set-aside.json");
	TestTrue(TEXT("A new one asked for names the one set aside"), Message(Event, bProblem).ToString().Contains(TEXT("kept in the save folder as quick.set-aside.json, not deleted")));

	Event = FAquariaAutoSaveEvent();
	Event.Kind = EAquariaAutoSaveEvent::Saved;
	TestTrue(TEXT("A save made by itself is not told"), Message(Event, bProblem).IsEmpty());
	Event.Kind = EAquariaAutoSaveEvent::SaveFailed;
	Event.Errors = { TEXT("The disk is full.") };
	TestTrue(TEXT("A failed one is"), Message(Event, bProblem).ToString().Contains(TEXT("Saving by itself failed: The disk is full.")));
	TestTrue(TEXT("...as a problem"), bProblem);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAutoSaveWorldTest, "Aquaria.World.AutoSave", AquariaTest::Flags)

bool FAquariaAutoSaveWorldTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAutoSaveTests;
	AddExpectedMessagePlain(TEXT("Load of slot quick failed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Load of slot quick refused"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("AutoSave: the save could not be loaded"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("AutoSave: the new aquarium did not open"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	const FString Directory = MakeDirectory();
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	const FAquariaSaveStorage Storage(Directory);
	const FString Slot = UAquariaSaveSubsystem::QuickSlot;
	const FContent Content;
	const FGuid TankId = FGuid::NewGuid();
	double SavedOnQuit = -1.0;

	// 1. A first start: no save, so a new aquarium. It saves on the timer while anything changes,
	//    and on quitting.
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory))
		{
			World.End(*this);
			return false;
		}
		TestTrue(TEXT("While tests run it is off"), Round.AutoSave->GetStatus().Off == EAquariaAutoSaveOff::Testing);
		AAquariaTankActor* Tank = SpawnTank(*this, World.Get(), Content, TankId);
		if (!Tank)
		{
			World.End(*this);
			return false;
		}
		TestFalse(TEXT("...so it does not start by itself"), Round.AutoSave->StartSession());
		World.Tick(1.0);
		TestFalse(TEXT("...nor on its timers"), Round.AutoSave->GetStatus().bStarted);

		Round.AutoSave->EnableForTest(10.0);
		TestTrue(TEXT("A test turns it on"), Round.AutoSave->IsActive());
		Round.Simulation->SetTimeScale(3600.0);
		World.Tick(0.5);
		FAquariaAutoSaveStatus Status = Round.AutoSave->GetStatus();
		TestTrue(TEXT("Once an aquarium runs, the start is done"), Status.bStarted);
		TestFalse(TEXT("...not going on from a save, as there is none"), Status.bContinued);
		TestEqual(TEXT("...a new aquarium, said once"), Round.Count(EAquariaAutoSaveEvent::StartedNew), 1);
		TestEqual(TEXT("The status names the save folder"), Status.Directory, Directory);
		TestFalse(TEXT("Nothing is saved yet"), Storage.HasMain(Slot));

		World.Tick(10.0);
		Status = Round.AutoSave->GetStatus();
		TestTrue(TEXT("After the interval it saved"), Storage.HasMain(Slot));
		TestEqual(TEXT("...once, by itself"), Status.SaveCount, 1);
		TestEqual(TEXT("...said as a save on the timer"), Round.Count(EAquariaAutoSaveEvent::Saved), 1);
		TestTrue(TEXT("...and its status holds the save"), Status.bHasSaved && Status.LastSaved.SimTimeSeconds > 0.0);

		// Paused, nothing changes after the pause itself: one save for it, then none.
		Round.Simulation->SetPaused(true);
		World.Tick(10.0);
		TestEqual(TEXT("Pausing is a change, saved"), Round.AutoSave->GetStatus().SaveCount, 2);
		TestFalse(TEXT("...and nothing is unsaved then"), Round.AutoSave->GetStatus().bUnsaved);
		World.Tick(10.0);
		TestEqual(TEXT("Nothing changed: no save"), Round.AutoSave->GetStatus().SaveCount, 2);
		TestFalse(TEXT("Nothing to save: SaveIfChanged does nothing"), Round.AutoSave->SaveIfChanged(false));

		// A save by hand counts as a save: nothing is left unsaved.
		Round.Simulation->SetPaused(false);
		World.Tick(1.0);
		TestTrue(TEXT("Running again, it has changes"), Round.AutoSave->GetStatus().bUnsaved);
		FAquariaSaveResult ByHand;
		TestTrue(TEXT("The player saves"), Round.Saves->SaveGame(Slot, ByHand));
		TestFalse(TEXT("...which leaves nothing unsaved"), Round.AutoSave->GetStatus().bUnsaved);
		TestTrue(TEXT("The previous save is the backup"), Storage.HasBackup(Slot));

		World.Tick(2.0);
		const FAquariaTankState* State = Round.Simulation->FindTank(TankId);
		SavedOnQuit = State ? State->SimTimeSeconds : -1.0;
		TestTrue(TEXT("The aquarium ran on after the last save"), SavedOnQuit > ByHand.Summary.SimTimeSeconds);
		World.End(*this);
		TestEqual(TEXT("Quitting saved the aquarium as it was"), SavedSimTime(Storage.GetSlotPath(Slot)), SavedOnQuit, 1e-6);
	}

	// 2. The next start goes on from that save. Then a new aquarium sets the saves aside.
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		Round.AutoSave->EnableForTest(10.0);
		TestTrue(TEXT("The start is done at once when an aquarium runs"), Round.AutoSave->StartSession());
		TestTrue(TEXT("...going on from the save"), Round.AutoSave->GetStatus().bContinued);
		TestEqual(TEXT("...said once"), Round.Count(EAquariaAutoSaveEvent::Continued), 1);
		const FAquariaAutoSaveEvent* Continued = Round.Events->FindByPredicate([](const FAquariaAutoSaveEvent& Event) { return Event.Kind == EAquariaAutoSaveEvent::Continued; });
		TestTrue(TEXT("...from the save made on quitting"), Continued && FMath::IsNearlyEqual(Continued->Summary.SimTimeSeconds, SavedOnQuit, 1e-6));
		const FAquariaTankState* State = Round.Simulation->FindTank(TankId);
		TestTrue(TEXT("The tank holds the saved state"), State && FMath::IsNearlyEqual(State->SimTimeSeconds, SavedOnQuit, 1e-6));
		TestTrue(TEXT("...which is this session's: F5 saves at once"), Round.Saves->IsSlotFromThisSession(Slot));
		TestTrue(TEXT("A second start does nothing more"), Round.AutoSave->StartSession() && Round.Events->Num() == 1);

		World.Tick(1.0);
		const FString LatestBefore = ReadText(Storage.GetSlotPath(Slot));
		FString Options;
		Round.AutoSave->SetReopenForTest([&Options](const FString& InOptions) { Options = InOptions; });
		TArray<FString> Errors;
		TestTrue(TEXT("A new aquarium is started"), Round.AutoSave->StartNewAquarium(Errors));
		TestEqual(TEXT("...opening the map again, naming the file set aside"), Options, FString(TEXT("AquariaNew=quick.set-aside.json")));
		{
			// The map opened with those options is read as a new aquarium; an ordinary one is not.
			FString Name;
			TestTrue(TEXT("The map's options say it is a new aquarium"), AquariaAutoSave::FindNewAquariumOption(FURL(nullptr, *(TEXT("/Game/Aquaria/Maps/L_Aquarium?") + Options), TRAVEL_Absolute), Name));
			TestEqual(TEXT("...naming the file set aside"), Name, FString(TEXT("quick.set-aside.json")));
			TestFalse(TEXT("An ordinary map's do not"), AquariaAutoSave::FindNewAquariumOption(FURL(nullptr, TEXT("/Game/Aquaria/Maps/L_Aquarium?game=x"), TRAVEL_Absolute), Name));
		}
		TestFalse(TEXT("The slot is empty"), Round.Saves->HasSave(Slot));
		const FString AsideLatest = FPaths::Combine(Directory, TEXT("quick.set-aside.json"));
		const FString AsideBackup = FPaths::Combine(Directory, TEXT("quick.set-aside.backup.json"));
		TestTrue(TEXT("The aquarium and the save before it are set aside"), IFileManager::Get().FileExists(*AsideLatest) && IFileManager::Get().FileExists(*AsideBackup));
		TestEqual(TEXT("...the backup being the save there was"), ReadText(AsideBackup), LatestBefore);
		TestTrue(TEXT("...and the latest the aquarium as it was, saved first"), SavedSimTime(AsideLatest) > SavedOnQuit);
		TestFalse(TEXT("A second request while it starts is refused"), Round.AutoSave->StartNewAquarium(Errors));
		World.Tick(11.0);
		World.End(*this);
		TestFalse(TEXT("Nothing is saved over the slot on the way out"), Storage.HasMain(Slot));
	}

	// 3. A world opened as that new aquarium starts new, naming the file set aside.
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		Round.AutoSave->BeginAsNewForTest(TEXT("quick.set-aside.json"));
		World.Tick(0.5);
		const FAquariaAutoSaveStatus Status = Round.AutoSave->GetStatus();
		TestTrue(TEXT("Opened as a new aquarium, it starts even while tests run"), Status.bStarted && Status.bStartedNew && !Status.bContinued);
		const FAquariaAutoSaveEvent* Started = Round.Events->FindByPredicate([](const FAquariaAutoSaveEvent& Event) { return Event.Kind == EAquariaAutoSaveEvent::StartedNew; });
		TestTrue(TEXT("...said as asked for, naming the file set aside"), Started && Started->bOnRequest && Started->SetAsideName == TEXT("quick.set-aside.json"));
		TestEqual(TEXT("...its status naming it too"), Status.SetAsideName, FString(TEXT("quick.set-aside.json")));
		World.End(*this);
		TestFalse(TEXT("...and, off while tests run, it saved nothing"), Storage.HasMain(Slot));
	}

	// 4. A damaged save cannot be loaded: it is set aside under a name of its own, a new aquarium
	//    runs, and it is saved by itself.
	FFileHelper::SaveStringToFile(FString(TEXT("{ not a save")), *Storage.GetSlotPath(Slot));
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		Round.AutoSave->EnableForTest(10.0);
		Round.Simulation->SetTimeScale(3600.0);
		World.Tick(0.5);
		const FAquariaAutoSaveEvent* NotLoaded = Round.Events->FindByPredicate([](const FAquariaAutoSaveEvent& Event) { return Event.Kind == EAquariaAutoSaveEvent::NotContinued; });
		TestTrue(TEXT("A damaged save is said, naming it set aside"), NotLoaded && NotLoaded->SetAsideName == TEXT("quick.set-aside-2.json") && NotLoaded->bSavesByItself);
		TestTrue(TEXT("...and the saving by itself goes on"), Round.AutoSave->IsActive());
		TestEqual(TEXT("The file is kept as it was"), ReadText(FPaths::Combine(Directory, TEXT("quick.set-aside-2.json"))), FString(TEXT("{ not a save")));
		TestFalse(TEXT("...out of the slot"), Round.Saves->HasSave(Slot));
		World.Tick(10.5);
		TestEqual(TEXT("The new aquarium is saved on the timer"), Round.AutoSave->GetStatus().SaveCount, 1);
		World.End(*this);
		TestEqual(TEXT("...and on quitting"), Round.Count(EAquariaAutoSaveEvent::Saved, true), 1);
		TestEqual(TEXT("The damaged file is still there"), ReadText(FPaths::Combine(Directory, TEXT("quick.set-aside-2.json"))), FString(TEXT("{ not a save")));
	}

	// 5. A save that reads but cannot be loaded (a room that no longer sells one of its tanks, as
	//    after a content change) is set aside too: saving over it would make it the backup, and
	//    the next save would delete it.
	FString BadLatest;
	FString BadBackup;
	{
		auto NotSold = [](const FString& Text)
		{
			TSharedPtr<FJsonObject> Root;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
			const TArray<TSharedPtr<FJsonValue>>* Tanks = nullptr;
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("tanks"), Tanks) || Tanks->IsEmpty() || !(*Tanks)[0]->AsObject().IsValid())
			{
				return FString();
			}
			// The save's tank, as a tank bought for the room in a format the room does not sell.
			TSharedRef<FJsonObject> Bought = MakeShared<FJsonObject>();
			Bought->SetStringField(TEXT("tank_id"), (*Tanks)[0]->AsObject()->GetStringField(TEXT("tank_id")));
			Bought->SetStringField(TEXT("format"), TEXT("tank.not_sold"));
			Bought->SetNumberField(TEXT("slot"), 1);
			Root->SetArrayField(TEXT("bought_tanks"), { MakeShared<FJsonValueObject>(Bought) });
			FString Out;
			const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
			return FJsonSerializer::Serialize(Root.ToSharedRef(), Writer) ? Out : FString();
		};
		BadLatest = NotSold(ReadText(Storage.GetSlotPath(Slot)));
		BadBackup = NotSold(ReadText(Storage.GetBackupPath(Slot)));
		if (!TestFalse(TEXT("The test makes a save with a tank the room does not sell"), BadLatest.IsEmpty() || BadBackup.IsEmpty()))
		{
			return false;
		}
		FFileHelper::SaveStringToFile(BadLatest, *Storage.GetSlotPath(Slot), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FFileHelper::SaveStringToFile(BadBackup, *Storage.GetBackupPath(Slot), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		TestTrue(TEXT("...which the game reads as usable"), AquariaSaveCodec::Classify(BadLatest, FAquariaSaveMigrator::MakeDefault()) == EAquariaSaveFileState::Usable);
	}
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		Round.AutoSave->EnableForTest(10.0);
		Round.Simulation->SetTimeScale(3600.0);
		World.Tick(0.5);
		const FAquariaAutoSaveEvent* NotLoaded = Round.Events->FindByPredicate([](const FAquariaAutoSaveEvent& Event) { return Event.Kind == EAquariaAutoSaveEvent::NotContinued; });
		TestTrue(TEXT("A save that reads but cannot be loaded is said, with why"), NotLoaded && !NotLoaded->Errors.IsEmpty());
		TestTrue(TEXT("...naming it set aside"), NotLoaded && NotLoaded->SetAsideName == TEXT("quick.set-aside-3.json"));
		TestTrue(TEXT("The saving by itself goes on"), Round.AutoSave->IsActive());
		World.Tick(10.5);
		World.Tick(10.5);
		World.End(*this);
		TestTrue(TEXT("Saved on the timer and on quitting"), Round.Count(EAquariaAutoSaveEvent::Saved) >= 1 && Round.Count(EAquariaAutoSaveEvent::Saved, true) == 1);
		TestEqual(TEXT("The save that could not be loaded is kept"), ReadText(FPaths::Combine(Directory, TEXT("quick.set-aside-3.json"))), BadLatest);
		TestEqual(TEXT("...and its backup"), ReadText(FPaths::Combine(Directory, TEXT("quick.set-aside-3.backup.json"))), BadBackup);
	}

	// 6. A world opened as a new aquarium while the slot holds a save (the option outlives its
	//    travel) goes on from the save. A new aquarium whose map does not open: this one goes on.
	{
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		Round.AutoSave->EnableForTest(10.0);
		Round.AutoSave->BeginAsNewForTest(TEXT("quick.set-aside.json"));
		World.Tick(0.5);
		TestEqual(TEXT("An old new-aquarium option with a save in the slot: it goes on from the save"), Round.Count(EAquariaAutoSaveEvent::Continued), 1);
		TestEqual(TEXT("...and is not a new aquarium"), Round.Count(EAquariaAutoSaveEvent::StartedNew), 0);
		TestTrue(TEXT("...naming no file set aside"), Round.AutoSave->GetStatus().SetAsideName.IsEmpty() && !Round.AutoSave->GetStatus().bStartedNew);

		Round.AutoSave->SetReopenForTest([](const FString&) {});
		TArray<FString> Errors;
		TestTrue(TEXT("A new aquarium is started"), Round.AutoSave->StartNewAquarium(Errors));
		const int32 SavesBefore = Round.AutoSave->GetStatus().SaveCount;
		Round.AutoSave->HandleTravelFailure(World.Get(), ETravelFailure::PackageMissing, TEXT("The map is missing."));
		const FAquariaAutoSaveEvent* Failed = Round.Events->FindByPredicate([](const FAquariaAutoSaveEvent& Event) { return Event.Kind == EAquariaAutoSaveEvent::NewFailed; });
		TestTrue(TEXT("...but its map does not open: said, with why and what was set aside"), Failed && Failed->Errors.Contains(TEXT("The map is missing.")) && Failed->SetAsideName.StartsWith(TEXT("quick.set-aside-")));
		World.Tick(11.0);
		TestEqual(TEXT("This aquarium goes on, saved by itself again"), Round.AutoSave->GetStatus().SaveCount, SavesBefore + 1);
		TestTrue(TEXT("...into the slot"), Storage.HasMain(Slot));
		World.End(*this);
	}

	// 7. A new aquarium where the slot holds a save this session never loaded (the editor's Play):
	//    that save and its backup are set aside first, so nothing is rotated out and deleted.
	{
		const FString ForeignLatest = ReadText(Storage.GetSlotPath(Slot));
		const FString ForeignBackup = ReadText(Storage.GetBackupPath(Slot));
		AquariaTest::FWorld World;
		if (!World.Begin(*this))
		{
			return false;
		}
		FRound Round;
		if (!Round.Bind(*this, World.Get(), Directory) || !SpawnTank(*this, World.Get(), Content, TankId))
		{
			World.End(*this);
			return false;
		}
		TestFalse(TEXT("The slot is not this session's"), Round.Saves->IsSlotFromThisSession(Slot));
		Round.AutoSave->SetReopenForTest([](const FString&) {});
		TArray<FString> Errors;
		TestTrue(TEXT("A new aquarium is started"), Round.AutoSave->StartNewAquarium(Errors));
		TestFalse(TEXT("The slot is empty"), Round.Saves->HasSave(Slot));
		TArray<FString> Aside;
		IFileManager::Get().FindFiles(Aside, *FPaths::Combine(Directory, TEXT("quick.set-aside*.json")), true, false);
		TArray<FString> Texts;
		for (const FString& Name : Aside)
		{
			Texts.Add(ReadText(FPaths::Combine(Directory, Name)));
		}
		TestTrue(TEXT("The save that was there is kept"), Texts.Contains(ForeignLatest));
		TestTrue(TEXT("...and its backup"), Texts.Contains(ForeignBackup));
		TestTrue(TEXT("...and this aquarium, saved first"), Texts.ContainsByPredicate([&ForeignLatest, &ForeignBackup](const FString& Text)
		{
			return Text != ForeignLatest && Text != ForeignBackup && Text != TEXT("{ not a save") && Text.Contains(TEXT("\"tanks\""));
		}));
		World.End(*this);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
