#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/EngineTypes.h"
#include "Save/AquariaSaveData.h"
#include "Subsystems/WorldSubsystem.h"
#include "AquariaAutoSaveSubsystem.generated.h"

struct FURL;
class UAquariaRoomSubsystem;
class UAquariaSaveSubsystem;
class UAquariaSimulationSubsystem;

/** Why the game does not keep the player's progress by itself (M34). */
enum class EAquariaAutoSaveOff : uint8
{
	/** It does: it continues the last save at start, and saves every few minutes and on quitting. */
	None,
	/** Not a game started on its own: the editor's Play leaves saving to F5 and F9. */
	NotAGame,
	/** An automated test runs (a test turns it on with a folder of its own). */
	Testing,
	/** A soak or capture run, which keeps saves of its own or none. */
	Diagnostics,
	/** -AquariaNoAutoSave on the command line (the scripts' runs of a package). */
	CommandLine,
	/**
	 * A save was there at start but could not be loaded, nor set aside under a name of its own.
	 * Nothing is saved by itself until the player saves by hand (F5), so it is never replaced
	 * unasked. (A save that cannot be loaded is set aside, and saving goes on.)
	 */
	SaveNotLoaded,
	/**
	 * Another copy of the game holds the save folder (AquariaAutoSave::TryLockSaveFolder): this one
	 * neither goes on from the save nor saves by itself, so the two never save over each other.
	 */
	AnotherCopy
};

/** What the automatic saving did (M34): the HUD tells the player. */
enum class EAquariaAutoSaveEvent : uint8
{
	/** The save was loaded at start: the player goes on where they left off. */
	Continued,
	/**
	 * A save was there at start but could not be loaded: a new aquarium runs. The save is set aside
	 * (SetAsideName) and saving goes on; if it could not be, Off is SaveNotLoaded.
	 */
	NotContinued,
	/** A new aquarium started: on a first start (no save), or because the player asked for one. */
	StartedNew,
	/** Saved by itself: on the timer or on quitting. */
	Saved,
	/** Saving by itself failed; the save before it is unchanged. */
	SaveFailed,
	/** At start: another copy of the game holds the save folder (Off is AnotherCopy); a new aquarium runs. */
	AnotherCopy,
	/** The map did not open again for a new aquarium: this one goes on (its save was set aside as SetAsideName). */
	NewFailed
};

struct AQUARIA_API FAquariaAutoSaveEvent
{
	EAquariaAutoSaveEvent Kind = EAquariaAutoSaveEvent::Saved;
	/** Continued, Saved: what the save holds. */
	FAquariaSaveSummary Summary;
	/** NotContinued, SaveFailed, NewFailed: why. */
	TArray<FString> Errors;
	/** NotContinued: why the latest save could not be used, when the file says (Damaged or FromNewerGame). */
	EAquariaSaveFileState LatestState = EAquariaSaveFileState::Usable;
	/** StartedNew: true when the player asked for it (the map was opened again), false on a first start. */
	bool bOnRequest = false;
	/**
	 * StartedNew on request, NewFailed: the name of the file the aquarium before was set aside as;
	 * NotContinued: the save that could not be loaded. Empty if there was none.
	 */
	FString SetAsideName;
	/** Saved, SaveFailed: on quitting rather than on the timer. */
	bool bOnQuit = false;
	/** Whether the game saves by itself after this (set by the subsystem as it reports). */
	bool bSavesByItself = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnAutoSave, const FAquariaAutoSaveEvent& /*Event*/);

namespace AquariaAutoSave
{
	/** How often the game saves by itself while anything changes, real seconds. */
	constexpr double DefaultIntervalSeconds = 300.0;
	/** The shortest interval -AquariaAutoSaveSeconds= may set (development builds, for checks). */
	constexpr double MinIntervalSeconds = 5.0;

	/** The command-line switch that turns it off: -AquariaNoAutoSave. */
	AQUARIA_API const TCHAR* GetOffSwitch();

	/** The lock file in the save folder a copy of the game holds while it saves by itself. */
	AQUARIA_API const TCHAR* GetLockFileName();

	/**
	 * Holds Directory's lock file open for writing, shared for reading only, until this process ends
	 * (the system lets it go even on a crash). Returns true if this process holds it (now or
	 * already), false if another process does or it cannot be made; OutLockPath gets its path.
	 * Not FPlatformProcess::IsFirstInstance: every Unreal program shares that one.
	 */
	AQUARIA_API bool TryLockSaveFolder(const FString& Directory, FString& OutLockPath);

	/** Tests: lets Directory's lock go, so its folder can be removed. */
	AQUARIA_API void UnlockSaveFolderForTest(const FString& Directory);

	/** The map's URL option of a new aquarium opened on request; its value is the set-aside file's name. */
	AQUARIA_API const TCHAR* GetNewAquariumOption();

	/** True when URL opens a new aquarium on request; OutSetAsideName gets the option's value. */
	AQUARIA_API bool FindNewAquariumOption(const FURL& URL, FString& OutSetAsideName);

	/**
	 * Why it is off, in this order: a world other than a game (the editor's Play), an automated
	 * test, a soak or capture run, the off switch; None when it runs.
	 */
	AQUARIA_API EAquariaAutoSaveOff WhyOff(EWorldType::Type WorldType, bool bAutomationTesting, bool bDiagnosticsRun, bool bOffSwitch);

	/**
	 * The interval: DefaultIntervalSeconds, or -AquariaAutoSaveSeconds=N (at least
	 * MinIntervalSeconds) in a development build. OutErrors notes a value that is not a number.
	 */
	AQUARIA_API double ParseInterval(const TCHAR* CommandLine, TArray<FString>& OutErrors);
}

/** What the automatic saving is doing, for the Settings panel (M34). */
struct AQUARIA_API FAquariaAutoSaveStatus
{
	EAquariaAutoSaveOff Off = EAquariaAutoSaveOff::NotAGame;
	double IntervalSeconds = AquariaAutoSave::DefaultIntervalSeconds;
	/** An aquarium runs and the start is done (continued, or new). */
	bool bStarted = false;
	/** The save was loaded at start. */
	bool bContinued = false;
	/** This aquarium was started new on the player's request. */
	bool bStartedNew = false;
	/** With bStartedNew: the file the aquarium before was set aside as. */
	FString SetAsideName;
	/** The quick slot was saved or loaded this session (by the game or the player): LastSaved says what it holds. */
	bool bHasSaved = false;
	FAquariaSaveSummary LastSaved;
	/** The saves it made by itself this session. */
	int32 SaveCount = 0;
	/** Why the last save it tried failed; empty once one succeeds. */
	TArray<FString> LastErrors;
	/** The aquarium changed since the last save or load. */
	bool bUnsaved = false;
	/** The folder the saves are in. */
	FString Directory;
};

/**
 * Keeps the player's progress without being asked (M34), in the quick slot F5 and F9 use:
 * - At start, once an aquarium runs, it loads the slot's save (the player continues where they
 *   left off), or starts a new aquarium when there is none. A save it cannot load is left as it
 *   is, and nothing is saved by itself until the player saves by hand (EAquariaAutoSaveOff::SaveNotLoaded).
 * - It saves every IntervalSeconds (real time) when anything changed since the last save or load,
 *   and when the world begins tearing down (quitting, or a map opened), before the tanks stop.
 * - StartNewAquarium sets the slot's save and backup aside (never deleting them) and opens the
 *   map again, where the start finds no save.
 * Off in the editor's Play, in automated tests (EnableForTest), in soak and capture runs, and
 * with -AquariaNoAutoSave; GetStatus says why.
 */
UCLASS()
class AQUARIA_API UAquariaAutoSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** The status, with the save folder filled in. */
	FAquariaAutoSaveStatus GetStatus() const;

	/** True when it saves by itself. */
	bool IsActive() const { return Status.Off == EAquariaAutoSaveOff::None; }

	/**
	 * The start: when it is active and an aquarium runs, loads the quick slot's save, or starts a
	 * new aquarium. Returns true once the start is done. Called by itself after play begins, until
	 * an aquarium runs; tests call it.
	 */
	bool StartSession();

	/**
	 * Saves the quick slot if it is active, the start is done, an aquarium runs and anything
	 * changed since the last save or load. Returns true if it saved. bOnQuit: the world is going.
	 */
	bool SaveIfChanged(bool bOnQuit);

	/**
	 * Starts a new aquarium on the player's request, deleting nothing: a save in the quick slot this
	 * session neither wrote nor loaded is set aside first; then the aquarium as it is is saved (when
	 * one runs) and set aside with its backup, and the map opens again; nothing is saved over them
	 * on the way out. Returns false, with OutErrors, when a save or setting aside failed: the
	 * aquarium goes on then. Works whether or not it saves by itself; refused while another copy
	 * of the game holds the saves.
	 */
	bool StartNewAquarium(TArray<FString>& OutErrors);

	/**
	 * Bound to GEngine->OnTravelFailure: when the map did not open again for a new aquarium, this
	 * one goes on, and is saved by itself again (tests call it).
	 */
	void HandleTravelFailure(UWorld* FailedWorld, ETravelFailure::Type FailureType, const FString& Error);

	/** Tests: turns it on in this world, saving every IntervalSeconds (the test sets the save folder). */
	void EnableForTest(double IntervalSeconds);

	/**
	 * Tests: this world begins as a new aquarium opened on request, as its map's URL option says in
	 * a game (a test world's URL is replaced as it begins play). Like the option, it is ignored when
	 * the quick slot holds a save: the option outlives its travel (a later "open" keeps it).
	 */
	void BeginAsNewForTest(const FString& SetAsideName);

	/** Tests: what opening the map again as a new aquarium does instead (it receives the URL options). */
	void SetReopenForTest(TFunction<void(const FString& /*Options*/)> Reopen);

	/** What it did. */
	FAquariaOnAutoSave OnAutoSave;
	/** The status changed: saved, failed, started, turned on or off, changes made. */
	FSimpleMulticastDelegate OnStatusChanged;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UAquariaSaveSubsystem* GetSaves() const;
	UAquariaSimulationSubsystem* GetSimulation() const;
	bool HasRunningAquarium() const;
	void BindWorld();
	void UnbindWorld();
	void StartTimers();
	void HandleStartTimer();
	void HandleIntervalTimer();
	void HandleWorldTearDown(UWorld* TornDown);
	void HandleSlotWritten(const FString& Slot, const FAquariaSaveSummary& Summary);
	void HandleSlotLoaded(const FString& Slot, const FAquariaSaveSummary& Summary);
	void MarkUnsaved();
	void Report(const FAquariaAutoSaveEvent& Event);

	FAquariaAutoSaveStatus Status;
	/** The world was opened as a new aquarium on request (the map's URL option). */
	bool bOpenedAsNew = false;
	/** The slot was set aside for a new aquarium: nothing is saved on the way out. */
	bool bStartingNew = false;
	bool bBound = false;
	FTimerHandle StartTimer;
	FTimerHandle IntervalTimer;
	TFunction<void(const FString&)> ReopenOverride;

	FDelegateHandle TearDownHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle SteppedHandle;
	FDelegateHandle ChangedHandle;
	FDelegateHandle FedHandle;
	FDelegateHandle ClockHandle;
	FDelegateHandle ReplacedHandle;
	FDelegateHandle ScapeHandle;
	FDelegateHandle RoomHandle;
	FDelegateHandle WrittenHandle;
	FDelegateHandle LoadedHandle;
	TWeakObjectPtr<UAquariaSimulationSubsystem> BoundSimulation;
	TWeakObjectPtr<UAquariaRoomSubsystem> BoundRoom;
	TWeakObjectPtr<UAquariaSaveSubsystem> BoundSaves;
};
