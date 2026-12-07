#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Misc/OutputDevice.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;
struct FAquariaTankState;
enum class EAquariaPurchaseResult : uint8;

/** What a soak run does (M32), from the command line (Scripts/Soak.ps1 passes them). */
struct AQUARIA_API FAquariaSoakOptions
{
	/** Where the report and the run's saves go (-AquariaSoak=<dir>). Empty: no soak. */
	FString OutDir;
	/** How long it runs, real minutes (-AquariaSoakMinutes=), 1..1440. */
	double Minutes = 60.0;
	/** How many aquariums the room holds, 1..4 (-AquariaSoakTanks=). More are bought, with coins and reputation given. */
	int32 Tanks = 4;
	/** How fast the simulation runs, game seconds a real second (-AquariaSoakSpeed=), 1..21600, the game's fastest (6 game hours a second). */
	double SimSpeed = 21600.0;
	/** Real seconds between samples (-AquariaSoakSampleSeconds=), 5..300. */
	double SampleSeconds = 15.0;
	/** Game days between one save and load and the next (-AquariaSoakSaveDays=), 0..365; 0 saves and loads only at the end. */
	int32 SaveDays = 30;
	/** Whether the aquariums are looked after (FAquariaSoakKeeper); -AquariaSoakCare=0 leaves them alone. */
	bool bCare = true;

	bool IsActive() const { return !OutDir.IsEmpty(); }

	/** Reads the options from a command line. Values out of range are clamped; a value that is not a number keeps the default, and OutErrors says so. */
	static FAquariaSoakOptions Parse(const TCHAR* CommandLine, TArray<FString>& OutErrors);
};

/**
 * Counts the warnings and errors logged while it listens (M32), by category, severity and message.
 * Messages that differ only in their numbers ("took 44 ms", "took 51 ms") are one kind. Any thread
 * may log. At most MaxKinds kinds are kept apart; messages of further kinds are only counted.
 */
class AQUARIA_API FAquariaLogTally : public FOutputDevice
{
public:
	struct FKind
	{
		FName Category;
		/** Warning, Error or Fatal. */
		ELogVerbosity::Type Verbosity = ELogVerbosity::Warning;
		/** The first message of this kind, as logged (cut to MaxMessageLength characters). */
		FString Example;
		/** The message with each run of digits as one '#': what tells kinds apart. */
		FString Key;
		int32 Count = 0;
	};

	static constexpr int32 MaxKinds = 200;
	static constexpr int32 MaxMessageLength = 400;

	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

	TArray<FKind> GetKinds() const;
	/** Messages of kinds past MaxKinds. */
	int32 GetOtherCount() const;

	/** Message with each run of digits as one '#', cut to MaxMessageLength characters. */
	static FString MakeKey(const TCHAR* Message);

private:
	mutable FCriticalSection Lock;
	TArray<FKind> Kinds;
	int32 OtherCount = 0;
};

/** One look at the running game (M32). */
struct AQUARIA_API FAquariaSoakSample
{
	double RealSeconds = 0.0;
	/** Game days the room's first aquarium has run. */
	double GameDays = 0.0;
	/** Frames a second since the last sample, and the slowest of those frames, ms. */
	double Fps = 0.0;
	double SlowestFrameMs = 0.0;
	/** The process's memory, MB: in RAM (its working set) and committed (FPlatformMemoryStats::UsedVirtual). */
	double PhysicalMb = 0.0;
	double CommittedMb = 0.0;
	/** Objects alive (UObjects) and actors in the world. */
	int32 Objects = 0;
	int32 Actors = 0;
	int32 FishAlive = 0;
	/** Fish that have died since the run began. */
	int32 Deaths = 0;
	double Funds = 0.0;
	/** Whether the simulation was found paused (and run again). */
	bool bFoundPaused = false;
};

/** One save, and the load of it straight after (M32). */
struct AQUARIA_API FAquariaSoakSave
{
	double RealSeconds = 0.0;
	double GameDays = 0.0;
	bool bSaved = false;
	bool bLoaded = false;
	/** The save file's size, bytes (0 when it was not saved). */
	int64 Bytes = 0;
	/** Real milliseconds saving and loading took. */
	double SaveMs = 0.0;
	double LoadMs = 0.0;
	/** Why either failed. */
	TArray<FString> Problems;
};

/** A warning a soak expects and accepts, and why (AquariaSoak::GetAllowedWarnings). */
struct AQUARIA_API FAquariaSoakAllowance
{
	const TCHAR* Category = TEXT("");
	/** Part of the message. */
	const TCHAR* Contains = TEXT("");
	/** How many may be logged in a run: more is spam. */
	int32 MaxCount = 1;
	const TCHAR* Reason = TEXT("");
};

/** Where an aquarium's nitrogen and corrections stood when the soak first saw it (AquariaSoak::CheckTank). */
struct AQUARIA_API FAquariaSoakTankStart
{
	double SystemMgN = 0.0;
	double NetAddedMgN = 0.0;
	double ThroughputMgN = 0.0;
	double SanitizeCorrectionMgN = 0.0;
	int32 InvalidValueCorrections = 0;
};

/** What a soak run found, for AquariaSoak::Evaluate. */
struct AQUARIA_API FAquariaSoakFindings
{
	TArray<FAquariaSoakSample> Samples;
	TArray<FAquariaSoakSave> Saves;
	TArray<FAquariaLogTally::FKind> Logged;
	int32 OtherLogged = 0;
	/** The first problems in the aquariums' state (AquariaSoak::CheckTank), and how many there were. */
	TArray<FString> StateProblems;
	int32 StateProblemCount = 0;
	/** The aquariums asked for, and those the room held when the run began. */
	int32 TanksAsked = 0;
	int32 TanksInRoom = 0;
	/** The game days the run's real time asks for at the speed asked (0: not checked), and those the clock ran. */
	double ExpectedGameDays = 0.0;
	double GameDaysRun = 0.0;
	/** How often the simulation was found paused, and run again: nothing in the game pauses it by itself. */
	int32 TimesFoundPaused = 0;
};

/** Whether a soak run passed, and why not. */
struct AQUARIA_API FAquariaSoakVerdict
{
	bool bPassed = true;
	TArray<FString> Failures;
	/** What did not fail it but is worth reading. */
	TArray<FString> Notes;
};

namespace AquariaSoak
{
	/** The fewest samples (and saves) a growth check needs: it compares the second quarter of them with the last. */
	inline constexpr int32 MinSamplesForGrowth = 8;
	/** Committed memory may grow by this much from the second quarter of the run to the last, MB, or by MemoryGrowthFraction, whichever is more. */
	inline constexpr double MemoryGrowthMb = 64.0;
	inline constexpr double MemoryGrowthFraction = 0.05;
	/** Objects alive may grow by this many, or by ObjectGrowthFraction, whichever is more. */
	inline constexpr double ObjectGrowth = 1000.0;
	inline constexpr double ObjectGrowthFraction = 0.05;
	/** A save may grow by this much, bytes, or by SaveGrowthFraction, whichever is more. */
	inline constexpr double SaveGrowthBytes = 64.0 * 1024.0;
	inline constexpr double SaveGrowthFraction = 0.10;
	/** Nitrogen must balance to this share of what passed through the aquarium (as the slice's scenario tests). */
	inline constexpr double NitrogenTolerance = 1e-6;
	/** How many problems of each list the report keeps. */
	inline constexpr int32 MaxListed = 20;
	/** The share of the expected game days the clock must run: a slow frame loses some, as the clock bounds each frame's step. */
	inline constexpr double MinClockShare = 0.25;
	/** Below this share, a note says the clock fell behind. */
	inline constexpr double NoteClockShare = 0.95;

	/** The warnings a soak accepts (none of the game's own). */
	AQUARIA_API TConstArrayView<FAquariaSoakAllowance> GetAllowedWarnings();

	/** The allowance Kind falls under, or null. Only warnings are ever allowed. */
	AQUARIA_API const FAquariaSoakAllowance* FindAllowance(const FAquariaLogTally::FKind& Kind, TConstArrayView<FAquariaSoakAllowance> Allowed);

	/** The medians of Values' second quarter and of its last, in OutFrom and OutTo; false with fewer than MinSamplesForGrowth values. */
	AQUARIA_API bool MeasureGrowth(TConstArrayView<double> Values, double& OutFrom, double& OutTo);

	/** Where Tank stands now, to check it against later. */
	AQUARIA_API FAquariaSoakTankStart StartOf(const FAquariaTankState& Tank);

	/**
	 * Checks Tank: it passes AquariaStateValidation::ValidateTank, no value has been corrected and
	 * no nitrogen created by clamping since Start, and its nitrogen balances (what it holds has
	 * changed by what its ledger says came in and went out, within NitrogenTolerance of what passed
	 * through). Appends one message per problem, each starting with Where; true when there is none.
	 */
	AQUARIA_API bool CheckTank(const FAquariaTankState& Tank, const FAquariaSoakTankStart& Start, const FString& Where, TArray<FString>& OutProblems);

	/**
	 * Whether a run passed. It fails on: any error logged; a warning not allowed, or logged more
	 * often than allowed; committed memory or objects alive growing from the second quarter of the
	 * run to the last by more than the limits above; a save growing so, across the saves; a save or
	 * load failing; a problem in an aquarium's state; a run with no samples; fewer aquariums than
	 * asked for; a clock that ran less than MinClockShare of the game days expected; and a
	 * simulation found paused. With too few samples or saves to measure growth, a note says so.
	 */
	AQUARIA_API FAquariaSoakVerdict Evaluate(const FAquariaSoakFindings& Findings, TConstArrayView<FAquariaSoakAllowance> Allowed);
}

/**
 * Looks after aquariums as a careful player would (M32), so that a soak runs the game as it is
 * played, for hundreds of game days. A simplified routine at fixed hours, not a player's judgement:
 *  - Furnishes an aquarium the first time it sees it: one bought bare (M23) gets a heater and a
 *    light, the first of the catalog's that is rated for its water and fits
 *    (AAquariaTankActor::InstallEquipment); a model that is refused is reported only when none fit.
 *  - Feeds by hand at 08, 12, 16 and 20 h, one portion each (AAquariaTankActor::Feed), as many as
 *    make up the daily ration with what a working feeder gives. An aquarium without fish is fed
 *    the food a day the panels advise for cycling (FAquariaSimTuning::CyclingFoodMgPerDay) in
 *    portions spread over those hours, and its water is not changed: the food rots to the ammonia
 *    that grows its filter's bacteria (fishless cycling).
 *  - Daily: takes dead fish out, refills a working feeder's hopper below RefillBelowFraction,
 *    services equipment worn below AquariaWear::ServiceSoonCondition or failed, and adds a dose
 *    of buffer when the KH reads below the water panel's caution level
 *    (FAquariaWaterGuidance::KhCautionDkh), as the panel advises: the bacteria use the KH up,
 *    above all in an aquarium cycling without water changes, and the pH then crashes. An aquarium
 *    without fish that has cycled (M33, AquariaCycling) is stocked with the species most kept in
 *    the other aquariums (else the smallest offered), as the player buys fish
 *    (AAquariaTankActor::BuyFish): as many as AquariaStocking::ComfortableLoad allows and its
 *    bacteria take now (AquariaCycling::GetRoomForFish), as the Species panel advises.
 *  - Weekly: changes WeeklyWaterChange of the water (of an aquarium with fish), rinses media (in tank water) holding
 *    RinseAtDebrisFraction of the debris they can, replaces chemical media ReplaceAtSaturation
 *    saturated, trims the plants and scrubs the glass.
 * It pays as the player does (equipment, fish, service, refills, new media) and counts what it
 * could not afford or was refused.
 */
class AQUARIA_API FAquariaSoakKeeper
{
public:
	static constexpr double FeedingHours[] = { 8.0, 12.0, 16.0, 20.0 };
	static constexpr double RinseAtDebrisFraction = 0.5;
	static constexpr double ReplaceAtSaturation = 0.9;
	static constexpr double RefillBelowFraction = 0.25;
	static constexpr double WeeklyWaterChange = 0.25;

	struct FCounts
	{
		int32 Feedings = 0;
		int32 DeadRemoved = 0;
		int32 WaterChanges = 0;
		int32 MediaRinsed = 0;
		int32 MediaReplaced = 0;
		int32 PlantsTrimmed = 0;
		int32 GlassScrubs = 0;
		int32 Services = 0;
		int32 Refills = 0;
		/** Doses of buffer added when the KH ran low. */
		int32 BufferDoses = 0;
		/** Heaters and lights installed in bare aquariums. */
		int32 Installed = 0;
		/** Fish bought for empty aquariums, and how many times. */
		int32 FishBought = 0;
		int32 Stockings = 0;
		/** Care that was due but not done: not affordable, or refused. */
		int32 Unaffordable = 0;
		int32 Failed = 0;
	};

	/** Does what is due for Tank since it last looked (nothing when it does not run), after Watch. */
	void Look(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation);

	/** Only notes the fish that have died in Tank since it last looked (for a run without care). */
	void Watch(const AAquariaTankActor& Tank, const UAquariaSimulationSubsystem& Simulation);

	const FCounts& GetCounts() const { return Counts; }

	/** Fish seen dead, by cause of death (EAquariaStressor's name). */
	const TMap<FString, int32>& GetDeaths() const { return Deaths; }
	int32 GetDeathCount() const;

	/** How many portions it feeds Tank a day now (an aquarium cycling may get more than one an hour). */
	int32 GetDailyPortions(const FGuid& TankId) const;

	/** Why the game refused what it tried (an install, fish), the first few, each once. */
	const TArray<FString>& GetRefusals() const { return Refusals; }

private:
	struct FTankCare
	{
		int32 Day = 0;
		int32 Week = 0;
		/** The last feeding hour passed: day x 4 + its index. */
		int64 FeedSlot = 0;
		/** Portions a day (CountPortions). */
		int32 Portions = 0;
		/** It has no fish: its portions are spread over the feeding hours to cycle it. */
		bool bCycling = false;
	};

	void Furnish(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation);
	void Stock(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation);
	void DailyCare(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation, FTankCare& Care);
	void WeeklyCare(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation);
	void ServiceWorn(AAquariaTankActor& Tank, UAquariaSimulationSubsystem& Simulation);
	int32 CountPortions(const AAquariaTankActor& Tank, const UAquariaSimulationSubsystem& Simulation) const;
	/** The portions due at feeding hour Index (0..3): one at each of the first Portions hours, or a cycling tank's spread evenly. */
	static int32 PortionsAt(int32 Index, const FTankCare& TankCare);
	/** Counts a paid action's result: in OutDone when done. */
	bool Count(EAquariaPurchaseResult Result, int32& OutDone);
	void Refused(const AAquariaTankActor& Tank, const FString& What, const FText& Reason);

	TMap<FGuid, FTankCare> Care;
	TSet<FGuid> SeenDead;
	TMap<FString, int32> Deaths;
	TArray<FString> Refusals;
	FCounts Counts;
};
