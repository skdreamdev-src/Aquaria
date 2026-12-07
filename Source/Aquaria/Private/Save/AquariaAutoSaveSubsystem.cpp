#include "Save/AquariaAutoSaveSubsystem.h"

#include "Aquaria.h"
#include "Diagnostics/AquariaCaptureSubsystem.h"
#include "Diagnostics/AquariaRunSetup.h"
#include "Diagnostics/AquariaSoakSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Save/AquariaSaveStorage.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "TimerManager.h"
#include "UI/AquariaDebugText.h"
#include "UObject/Package.h"

namespace AquariaAutoSaveImpl
{
	/** How often the start looks for a running aquarium, real seconds. */
	constexpr float StartPollSeconds = 0.25f;

	FString Join(const TArray<FString>& Lines)
	{
		return FString::Join(Lines, TEXT(" "));
	}

	/** The lock files this process holds open, by full folder path. */
	TMap<FString, TUniquePtr<FArchive>>& HeldLocks()
	{
		static TMap<FString, TUniquePtr<FArchive>> Locks;
		return Locks;
	}

	FString LockKey(const FString& Directory)
	{
		FString Full = FPaths::ConvertRelativePathToFull(Directory);
		FPaths::NormalizeDirectoryName(Full);
		return Full.ToLower();
	}
}

const TCHAR* AquariaAutoSave::GetOffSwitch()
{
	return TEXT("AquariaNoAutoSave");
}

const TCHAR* AquariaAutoSave::GetLockFileName()
{
	return TEXT("autosave.lock");
}

bool AquariaAutoSave::TryLockSaveFolder(const FString& Directory, FString& OutLockPath)
{
	OutLockPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(Directory, GetLockFileName()));
	const FString Key = AquariaAutoSaveImpl::LockKey(Directory);
	if (AquariaAutoSaveImpl::HeldLocks().Contains(Key))
	{
		return true;
	}
	IFileManager::Get().MakeDirectory(*Directory, true);
	// Opened for writing and shared for reading only: a second copy's open for writing fails.
	TUniquePtr<FArchive> Lock(IFileManager::Get().CreateFileWriter(*OutLockPath, FILEWRITE_AllowRead | FILEWRITE_Silent));
	if (!Lock)
	{
		return false;
	}
	AquariaAutoSaveImpl::HeldLocks().Add(Key, MoveTemp(Lock));
	return true;
}

void AquariaAutoSave::UnlockSaveFolderForTest(const FString& Directory)
{
	AquariaAutoSaveImpl::HeldLocks().Remove(AquariaAutoSaveImpl::LockKey(Directory));
}

const TCHAR* AquariaAutoSave::GetNewAquariumOption()
{
	return TEXT("AquariaNew");
}

bool AquariaAutoSave::FindNewAquariumOption(const FURL& URL, FString& OutSetAsideName)
{
	if (!URL.HasOption(GetNewAquariumOption()))
	{
		return false;
	}
	OutSetAsideName = URL.GetOption(*FString::Printf(TEXT("%s="), GetNewAquariumOption()), TEXT(""));
	return true;
}

EAquariaAutoSaveOff AquariaAutoSave::WhyOff(EWorldType::Type WorldType, bool bAutomationTesting, bool bDiagnosticsRun, bool bOffSwitch)
{
	if (WorldType != EWorldType::Game)
	{
		return EAquariaAutoSaveOff::NotAGame;
	}
	if (bAutomationTesting)
	{
		return EAquariaAutoSaveOff::Testing;
	}
	if (bDiagnosticsRun)
	{
		return EAquariaAutoSaveOff::Diagnostics;
	}
	if (bOffSwitch)
	{
		return EAquariaAutoSaveOff::CommandLine;
	}
	return EAquariaAutoSaveOff::None;
}

double AquariaAutoSave::ParseInterval(const TCHAR* CommandLine, TArray<FString>& OutErrors)
{
	double Seconds = DefaultIntervalSeconds;
#if !UE_BUILD_SHIPPING
	if (AquariaRunSetup::ParseNumber(CommandLine, TEXT("AquariaAutoSaveSeconds="), Seconds, OutErrors))
	{
		Seconds = FMath::Max(Seconds, MinIntervalSeconds);
	}
#endif
	return Seconds;
}

bool UAquariaAutoSaveSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return UAquariaSimulationSubsystem::SupportsWorldType(WorldType);
}

void UAquariaAutoSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UAquariaSaveSubsystem>();
	Collection.InitializeDependency<UAquariaSimulationSubsystem>();
	const UWorld* World = GetWorld();
	const TCHAR* CommandLine = FCommandLine::Get();
	Status.Off = AquariaAutoSave::WhyOff(World ? World->WorldType.GetValue() : EWorldType::None, GIsAutomationTesting,
		UAquariaSoakSubsystem::IsRequested() || UAquariaCaptureSubsystem::IsRequested(), FParse::Param(CommandLine, AquariaAutoSave::GetOffSwitch()));
	TArray<FString> Errors;
	Status.IntervalSeconds = AquariaAutoSave::ParseInterval(CommandLine, Errors);
	for (const FString& Error : Errors)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Automatic saving: %s"), *Error);
	}
	// Two copies of the game saving into one folder would save over each other's aquarium.
	if (IsActive())
	{
		const UAquariaSaveSubsystem* Saves = GetSaves();
		const FString Directory = Saves ? Saves->GetDirectory() : FAquariaSaveStorage::GetDefaultDirectory();
		FString LockPath;
		if (!AquariaAutoSave::TryLockSaveFolder(Directory, LockPath))
		{
			Status.Off = EAquariaAutoSaveOff::AnotherCopy;
			static bool bSaid = false;
			if (!bSaid)
			{
				bSaid = true;
				UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: off: another copy of the game saves to %s (it holds %s)."), *Directory, *LockPath);
			}
		}
	}
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UAquariaAutoSaveSubsystem::HandleWorldTearDown);
	if (GEngine)
	{
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UAquariaAutoSaveSubsystem::HandleTravelFailure);
	}
}

void UAquariaAutoSaveSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
	TearDownHandle.Reset();
	if (GEngine)
	{
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	TravelFailureHandle.Reset();
	UnbindWorld();
	Super::Deinitialize();
}

void UAquariaAutoSaveSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bOpenedAsNew = AquariaAutoSave::FindNewAquariumOption(InWorld.URL, Status.SetAsideName);
	BindWorld();
	if (IsActive() || bOpenedAsNew || Status.Off == EAquariaAutoSaveOff::AnotherCopy)
	{
		// The tanks begin play after the world's subsystems: the start waits for one to run.
		StartTimers();
	}
}

UAquariaSaveSubsystem* UAquariaAutoSaveSubsystem::GetSaves() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
}

UAquariaSimulationSubsystem* UAquariaAutoSaveSubsystem::GetSimulation() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

bool UAquariaAutoSaveSubsystem::HasRunningAquarium() const
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	return Simulation && Simulation->GetTankCount() > 0;
}

FAquariaAutoSaveStatus UAquariaAutoSaveSubsystem::GetStatus() const
{
	FAquariaAutoSaveStatus Result = Status;
	if (const UAquariaSaveSubsystem* Saves = GetSaves())
	{
		Result.Directory = Saves->GetDirectory();
	}
	return Result;
}

void UAquariaAutoSaveSubsystem::BindWorld()
{
	if (bBound)
	{
		return;
	}
	bBound = true;
	if (UAquariaSimulationSubsystem* Simulation = GetSimulation())
	{
		BoundSimulation = Simulation;
		SteppedHandle = Simulation->OnTankStepped.AddWeakLambda(this, [this](const FGuid&, const FAquariaStepReport&) { MarkUnsaved(); });
		ChangedHandle = Simulation->OnTankChanged.AddWeakLambda(this, [this](const FGuid&) { MarkUnsaved(); });
		FedHandle = Simulation->OnTankFed.AddWeakLambda(this, [this](const FGuid&, const FAquariaFeedResult&) { MarkUnsaved(); });
		ClockHandle = Simulation->OnClockChanged.AddUObject(this, &UAquariaAutoSaveSubsystem::MarkUnsaved);
		ReplacedHandle = Simulation->OnTankReplaced.AddWeakLambda(this, [this](const FGuid&) { MarkUnsaved(); });
		ScapeHandle = Simulation->OnScapeChanged.AddWeakLambda(this, [this](const FGuid&) { MarkUnsaved(); });
	}
	if (UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr)
	{
		BoundRoom = Room;
		RoomHandle = Room->OnRoomChanged.AddUObject(this, &UAquariaAutoSaveSubsystem::MarkUnsaved);
	}
	if (UAquariaSaveSubsystem* Saves = GetSaves())
	{
		BoundSaves = Saves;
		WrittenHandle = Saves->OnSlotWritten.AddUObject(this, &UAquariaAutoSaveSubsystem::HandleSlotWritten);
		LoadedHandle = Saves->OnSlotLoaded.AddUObject(this, &UAquariaAutoSaveSubsystem::HandleSlotLoaded);
	}
}

void UAquariaAutoSaveSubsystem::UnbindWorld()
{
	if (UAquariaSimulationSubsystem* Simulation = BoundSimulation.Get())
	{
		Simulation->OnTankStepped.Remove(SteppedHandle);
		Simulation->OnTankChanged.Remove(ChangedHandle);
		Simulation->OnTankFed.Remove(FedHandle);
		Simulation->OnClockChanged.Remove(ClockHandle);
		Simulation->OnTankReplaced.Remove(ReplacedHandle);
		Simulation->OnScapeChanged.Remove(ScapeHandle);
	}
	if (UAquariaRoomSubsystem* Room = BoundRoom.Get())
	{
		Room->OnRoomChanged.Remove(RoomHandle);
	}
	if (UAquariaSaveSubsystem* Saves = BoundSaves.Get())
	{
		Saves->OnSlotWritten.Remove(WrittenHandle);
		Saves->OnSlotLoaded.Remove(LoadedHandle);
	}
	BoundSimulation.Reset();
	BoundRoom.Reset();
	BoundSaves.Reset();
	bBound = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StartTimer);
		World->GetTimerManager().ClearTimer(IntervalTimer);
	}
}

void UAquariaAutoSaveSubsystem::StartTimers()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!Status.bStarted && !Timers.IsTimerActive(StartTimer))
	{
		Timers.SetTimer(StartTimer, FTimerDelegate::CreateUObject(this, &UAquariaAutoSaveSubsystem::HandleStartTimer), AquariaAutoSaveImpl::StartPollSeconds, true);
	}
	if (IsActive() && !Timers.IsTimerActive(IntervalTimer))
	{
		Timers.SetTimer(IntervalTimer, FTimerDelegate::CreateUObject(this, &UAquariaAutoSaveSubsystem::HandleIntervalTimer), static_cast<float>(Status.IntervalSeconds), true);
	}
}

void UAquariaAutoSaveSubsystem::HandleStartTimer()
{
	// Done once the start is, or once an aquarium runs with nothing to start (a stale new-aquarium
	// option in a world that does not save by itself).
	if (StartSession() || Status.bStarted || (HasRunningAquarium() && !IsActive() && !bOpenedAsNew))
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(StartTimer);
		}
	}
}

void UAquariaAutoSaveSubsystem::HandleIntervalTimer()
{
	SaveIfChanged(false);
}

bool UAquariaAutoSaveSubsystem::StartSession()
{
	if (Status.bStarted)
	{
		return true;
	}
	if (!HasRunningAquarium())
	{
		return false;
	}
	UAquariaSaveSubsystem* Saves = GetSaves();
	FAquariaAutoSaveEvent Event;
	if (Status.Off == EAquariaAutoSaveOff::AnotherCopy)
	{
		// The other copy goes on from the save: this one leaves it alone, and says why.
		Status.bStarted = true;
		Event.Kind = EAquariaAutoSaveEvent::AnotherCopy;
		Report(Event);
		return true;
	}
	// The option stays in the world's last URL, so a later "open" of the map brings it back: it
	// stands only while the slot is empty, as setting it aside left it.
	if (bOpenedAsNew && Saves && Saves->HasSave(UAquariaSaveSubsystem::QuickSlot))
	{
		bOpenedAsNew = false;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: the map was opened as a new aquarium (set aside %s), but the slot holds a save: it is not a new aquarium."),
			Status.SetAsideName.IsEmpty() ? TEXT("nothing") : *Status.SetAsideName);
		Status.SetAsideName.Reset();
	}
	if (!IsActive() && !bOpenedAsNew)
	{
		return false;
	}
	Status.bStarted = true;
	if (bOpenedAsNew)
	{
		// The player asked for a new aquarium: the slot was set aside before the map was opened.
		Status.bStartedNew = true;
		Status.bUnsaved = true;
		Event.Kind = EAquariaAutoSaveEvent::StartedNew;
		Event.bOnRequest = true;
		Event.SetAsideName = Status.SetAsideName;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: started a new aquarium on request (the one before set aside as %s)."),
			Status.SetAsideName.IsEmpty() ? TEXT("nothing: there was none") : *Status.SetAsideName);
		Report(Event);
		return true;
	}
	if (!Saves || !Saves->HasSave(UAquariaSaveSubsystem::QuickSlot))
	{
		Status.bUnsaved = true;
		Event.Kind = EAquariaAutoSaveEvent::StartedNew;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: started a new aquarium (no save in %s)."), Saves ? *Saves->GetDirectory() : TEXT("this world"));
		Report(Event);
		return true;
	}
	FAquariaLoadResult Loaded;
	if (Saves->LoadGame(UAquariaSaveSubsystem::QuickSlot, Loaded))
	{
		Status.bContinued = true;
		Event.Kind = EAquariaAutoSaveEvent::Continued;
		Event.Summary = Loaded.Summary;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: continued the save from %s (%.0f game seconds)%s."),
			*AquariaDebugText::FormatGameTime(Loaded.Summary.SimTimeSeconds), Loaded.Summary.SimTimeSeconds, Loaded.bFromBackup ? TEXT(", its backup") : TEXT(""));
	}
	else
	{
		Status.bUnsaved = true;
		Event.Kind = EAquariaAutoSaveEvent::NotContinued;
		Event.Errors = Loaded.Errors;
		Event.LatestState = Loaded.Summary.LatestState;
		// Set aside under names of their own, so no save made from now on replaces them: a file
		// this game reads but cannot load (a room that no longer sells its tanks) would otherwise
		// become the backup and then be deleted, as backups are.
		TArray<FString> Kept;
		TArray<FString> KeepErrors;
		if (Saves->SetAside(UAquariaSaveSubsystem::QuickSlot, Kept, KeepErrors))
		{
			Event.SetAsideName = Kept.IsEmpty() ? FString() : FPaths::GetCleanFilename(Kept[0]);
			UE_LOG(LogAquaria, Warning, TEXT("[AQUARIA] AutoSave: the save could not be loaded, so a new aquarium runs; the save is set aside as %s: %s"),
				*FString::Join(Kept, TEXT(" and ")), *AquariaAutoSaveImpl::Join(Loaded.Errors));
		}
		else
		{
			// Left as it is: nothing is saved by itself until the player saves by hand.
			Status.Off = EAquariaAutoSaveOff::SaveNotLoaded;
			Event.Errors.Append(KeepErrors);
			UE_LOG(LogAquaria, Warning, TEXT("[AQUARIA] AutoSave: the save could not be loaded, nor set aside, so a new aquarium runs and nothing is saved by itself until the player saves: %s"),
				*AquariaAutoSaveImpl::Join(Event.Errors));
		}
	}
	Report(Event);
	return true;
}

bool UAquariaAutoSaveSubsystem::SaveIfChanged(bool bOnQuit)
{
	if (!IsActive() || !Status.bStarted || bStartingNew || !Status.bUnsaved || !HasRunningAquarium())
	{
		return false;
	}
	UAquariaSaveSubsystem* Saves = GetSaves();
	if (!Saves)
	{
		return false;
	}
	FAquariaSaveResult Saved;
	FAquariaAutoSaveEvent Event;
	Event.bOnQuit = bOnQuit;
	if (Saves->SaveGame(UAquariaSaveSubsystem::QuickSlot, Saved))
	{
		++Status.SaveCount;
		Event.Kind = EAquariaAutoSaveEvent::Saved;
		Event.Summary = Saved.Summary;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: saved %s, at %s (%.0f game seconds)."),
			bOnQuit ? TEXT("on quitting") : *FString::Printf(TEXT("after %.0f s"), Status.IntervalSeconds),
			*AquariaDebugText::FormatGameTime(Saved.Summary.SimTimeSeconds), Saved.Summary.SimTimeSeconds);
		Report(Event);
		return true;
	}
	Status.LastErrors = Saved.Errors;
	Event.Kind = EAquariaAutoSaveEvent::SaveFailed;
	Event.Errors = Saved.Errors;
	UE_LOG(LogAquaria, Warning, TEXT("[AQUARIA] AutoSave: saving %s failed: %s"), bOnQuit ? TEXT("on quitting") : TEXT("on the timer"), *AquariaAutoSaveImpl::Join(Saved.Errors));
	Report(Event);
	return false;
}

bool UAquariaAutoSaveSubsystem::StartNewAquarium(TArray<FString>& OutErrors)
{
	UWorld* World = GetWorld();
	UAquariaSaveSubsystem* Saves = GetSaves();
	if (!World || !Saves)
	{
		OutErrors.Add(TEXT("This world has no saves."));
		return false;
	}
	if (bStartingNew)
	{
		OutErrors.Add(TEXT("A new aquarium is already being started."));
		return false;
	}
	if (Status.Off == EAquariaAutoSaveOff::AnotherCopy)
	{
		OutErrors.Add(TEXT("Another copy of the game is running and saving to the same folder: close it first."));
		return false;
	}
	const FString& Slot = UAquariaSaveSubsystem::QuickSlot;
	// A save this session neither wrote nor loaded is another aquarium (the editor's Play, or a
	// save that could not be loaded): it goes aside first, so saving this one rotates nothing out.
	TArray<FString> Earlier;
	if (Saves->HasSave(Slot) && !Saves->IsSlotFromThisSession(Slot) && !Saves->SetAside(Slot, Earlier, OutErrors))
	{
		return false;
	}
	// The aquarium as it is goes aside with the others: nothing since the last save is lost.
	if (HasRunningAquarium())
	{
		FAquariaSaveResult Saved;
		if (!Saves->SaveGame(Slot, Saved))
		{
			OutErrors.Append(Saved.Errors);
			if (!Earlier.IsEmpty())
			{
				OutErrors.Add(FString::Printf(TEXT("The save that was in the slot is kept as %s."), *FPaths::GetCleanFilename(Earlier[0])));
			}
			return false;
		}
	}
	TArray<FString> Paths;
	if (!Saves->SetAside(Slot, Paths, OutErrors))
	{
		return false;
	}
	bStartingNew = true;
	const FString& Named = !Paths.IsEmpty() ? Paths[0] : !Earlier.IsEmpty() ? Earlier[0] : FString();
	Status.SetAsideName = FPaths::GetCleanFilename(Named);
	const FString Options = FString::Printf(TEXT("%s=%s"), AquariaAutoSave::GetNewAquariumOption(), *Status.SetAsideName);
	Paths.Append(Earlier);
	UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: starting a new aquarium; set aside %s."), Paths.IsEmpty() ? TEXT("nothing (no save)") : *FString::Join(Paths, TEXT(" and ")));
	if (ReopenOverride)
	{
		ReopenOverride(Options);
	}
	else
	{
		// By its full name: the short one depends on the packaged game finding it.
		UGameplayStatics::OpenLevel(World, FName(*UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())), true, Options);
	}
	OnStatusChanged.Broadcast();
	return true;
}

void UAquariaAutoSaveSubsystem::HandleTravelFailure(UWorld* FailedWorld, ETravelFailure::Type FailureType, const FString& Error)
{
	if (!bStartingNew || (FailedWorld && FailedWorld != GetWorld()))
	{
		return;
	}
	// The map did not open: this aquarium goes on, into the empty slot, saved by itself again.
	bStartingNew = false;
	Status.bUnsaved = true;
	FAquariaAutoSaveEvent Event;
	Event.Kind = EAquariaAutoSaveEvent::NewFailed;
	Event.SetAsideName = Status.SetAsideName;
	Event.Errors.Add(Error.IsEmpty() ? FString(ETravelFailure::ToString(FailureType)) : Error);
	Status.LastErrors = Event.Errors;
	UE_LOG(LogAquaria, Warning, TEXT("[AQUARIA] AutoSave: the new aquarium did not open (%s: %s); this one goes on."), ETravelFailure::ToString(FailureType), *Error);
	Report(Event);
}

void UAquariaAutoSaveSubsystem::EnableForTest(double IntervalSeconds)
{
	Status.Off = EAquariaAutoSaveOff::None;
	Status.IntervalSeconds = FMath::Max(IntervalSeconds, 0.01);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IntervalTimer);
		if (World->HasBegunPlay())
		{
			BindWorld();
			StartTimers();
		}
	}
	OnStatusChanged.Broadcast();
}

void UAquariaAutoSaveSubsystem::BeginAsNewForTest(const FString& SetAsideName)
{
	bOpenedAsNew = true;
	Status.SetAsideName = SetAsideName;
	BindWorld();
	StartTimers();
}

void UAquariaAutoSaveSubsystem::SetReopenForTest(TFunction<void(const FString&)> Reopen)
{
	ReopenOverride = MoveTemp(Reopen);
}

void UAquariaAutoSaveSubsystem::HandleWorldTearDown(UWorld* TornDown)
{
	if (TornDown && TornDown == GetWorld())
	{
		// Before the tanks stop: their actors release their states in EndPlay, which comes next.
		SaveIfChanged(true);
		UnbindWorld();
	}
}

void UAquariaAutoSaveSubsystem::HandleSlotWritten(const FString& Slot, const FAquariaSaveSummary& Summary)
{
	if (Slot != UAquariaSaveSubsystem::QuickSlot)
	{
		return;
	}
	Status.bHasSaved = true;
	Status.LastSaved = Summary;
	Status.bUnsaved = false;
	Status.LastErrors.Reset();
	if (Status.Off == EAquariaAutoSaveOff::SaveNotLoaded)
	{
		// The player saved by hand: the file that could not be loaded is kept apart.
		Status.Off = EAquariaAutoSaveOff::None;
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave: on again, as the player saved."));
		StartTimers();
	}
	OnStatusChanged.Broadcast();
}

void UAquariaAutoSaveSubsystem::HandleSlotLoaded(const FString& Slot, const FAquariaSaveSummary& Summary)
{
	if (Slot != UAquariaSaveSubsystem::QuickSlot)
	{
		return;
	}
	Status.bHasSaved = true;
	Status.LastSaved = Summary;
	Status.bUnsaved = false;
	if (Status.Off == EAquariaAutoSaveOff::SaveNotLoaded)
	{
		// The player loaded a save after all: it is this session's now.
		Status.Off = EAquariaAutoSaveOff::None;
		StartTimers();
	}
	OnStatusChanged.Broadcast();
}

void UAquariaAutoSaveSubsystem::MarkUnsaved()
{
	if (!Status.bUnsaved)
	{
		Status.bUnsaved = true;
		OnStatusChanged.Broadcast();
	}
}

void UAquariaAutoSaveSubsystem::Report(const FAquariaAutoSaveEvent& Event)
{
	FAquariaAutoSaveEvent Told = Event;
	Told.bSavesByItself = IsActive();
	OnAutoSave.Broadcast(Told);
	OnStatusChanged.Broadcast();
}

#if !UE_BUILD_SHIPPING
namespace AquariaAutoSaveImpl
{
	const TCHAR* OffName(EAquariaAutoSaveOff Off)
	{
		switch (Off)
		{
		case EAquariaAutoSaveOff::None: return TEXT("on");
		case EAquariaAutoSaveOff::NotAGame: return TEXT("off (not a game)");
		case EAquariaAutoSaveOff::Testing: return TEXT("off (testing)");
		case EAquariaAutoSaveOff::Diagnostics: return TEXT("off (soak or capture run)");
		case EAquariaAutoSaveOff::CommandLine: return TEXT("off (-AquariaNoAutoSave)");
		case EAquariaAutoSaveOff::SaveNotLoaded: return TEXT("off (the save could not be loaded)");
		case EAquariaAutoSaveOff::AnotherCopy: return TEXT("off (another copy of the game)");
		default: return TEXT("?");
		}
	}

	void LogStatus(const UAquariaAutoSaveSubsystem& AutoSave)
	{
		const FAquariaAutoSaveStatus Status = AutoSave.GetStatus();
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave status: %s; every %.0f s; started %s; continued %s; new on request %s; saved by itself %d time(s); unsaved changes %s; last save %s; folder %s"),
			OffName(Status.Off), Status.IntervalSeconds, Status.bStarted ? TEXT("yes") : TEXT("no"), Status.bContinued ? TEXT("yes") : TEXT("no"),
			Status.bStartedNew ? TEXT("yes") : TEXT("no"), Status.SaveCount, Status.bUnsaved ? TEXT("yes") : TEXT("no"),
			Status.bHasSaved ? *AquariaDebugText::FormatGameTime(Status.LastSaved.SimTimeSeconds) : TEXT("none"), *Status.Directory);
	}

	/** Runs one of the console command's actions now (they are checked before). */
	void RunAutoSaveAction(const FString& Action, UWorld* World)
	{
		UAquariaAutoSaveSubsystem* AutoSave = World ? World->GetSubsystem<UAquariaAutoSaveSubsystem>() : nullptr;
		if (!AutoSave)
		{
			UE_LOG(LogAquaria, Warning, TEXT("Aquaria.AutoSave: this world has no automatic saving."));
			return;
		}
		if (Action == TEXT("save"))
		{
			const bool bSaved = AutoSave->SaveIfChanged(false);
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave save: %s"), bSaved ? TEXT("saved") : TEXT("not saved (off, not started, or nothing changed)"));
		}
		else if (Action == TEXT("new"))
		{
			TArray<FString> Errors;
			const bool bStarted = AutoSave->StartNewAquarium(Errors);
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave new: %s"), bStarted ? TEXT("opening the map again") : *FString::Printf(TEXT("refused: %s"), *Join(Errors)));
		}
		else if (Action == TEXT("quit"))
		{
			// As closing the window does: the engine ends the world, which saves first.
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave quit: quitting."));
			LogStatus(*AutoSave);
			if (GEngine)
			{
				GEngine->Exec(World, TEXT("quit"));
			}
			return;
		}
		LogStatus(*AutoSave);
	}

	/**
	 * Aquaria.AutoSave (development builds): the automatic saving from the console, to check it in a
	 * game (M34). status (or no argument) logs it; save saves now if anything changed; new starts a
	 * new aquarium; quit quits the game normally, as closing its window does. With SECONDS after
	 * it, the action waits that long (in the world it was asked in), so a run's commands, all given
	 * at its start, can follow one another.
	 */
	void AutoSaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		const FString Action = Args.IsEmpty() ? FString(TEXT("status")) : Args[0].ToLower();
		if (Action != TEXT("status") && Action != TEXT("save") && Action != TEXT("new") && Action != TEXT("quit"))
		{
			UE_LOG(LogAquaria, Warning, TEXT("Aquaria.AutoSave: use status, save, new or quit, each with SECONDS to wait first."));
			return;
		}
		const double Seconds = Args.Num() > 1 && Args[1].IsNumeric() ? FMath::Max(0.0, FCString::Atod(*Args[1])) : 0.0;
		if (Seconds <= 0.0 || !World)
		{
			RunAutoSaveAction(Action, World);
			return;
		}
		TWeakObjectPtr<UWorld> WeakWorld = World;
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, Action]()
		{
			if (WeakWorld.IsValid())
			{
				RunAutoSaveAction(Action, WeakWorld.Get());
			}
		}), static_cast<float>(Seconds), false);
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] AutoSave %s in %.0f s."), *Action, Seconds);
	}

	FAutoConsoleCommandWithWorldAndArgs AutoSaveCommandRegistration(TEXT("Aquaria.AutoSave"),
		TEXT("The automatic saving (development builds): status (or nothing) logs it; save; new (a new aquarium); quit. SECONDS after one waits that long first."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AutoSaveCommand));
}
#endif // !UE_BUILD_SHIPPING
