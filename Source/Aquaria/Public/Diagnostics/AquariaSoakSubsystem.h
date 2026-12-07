#pragma once

#include "CoreMinimal.h"
#include "Diagnostics/AquariaSoak.h"
#include "Subsystems/WorldSubsystem.h"
#include "AquariaSoakSubsystem.generated.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;

/**
 * A soak run (M32), for development builds: active only in a game world started with
 * -AquariaSoak=<dir> (never in a shipping build). It fills the room with aquariums and runs the
 * simulation fast for the real minutes asked. Meanwhile it looks after the aquariums
 * (FAquariaSoakKeeper), moves through the panels, the aquariums and the views, saves and loads
 * every few game days (into <dir>/Saves, never the player's saves), and at each sample takes the
 * memory, the objects, the frame rate and the fish, and checks every aquarium's state
 * (AquariaSoak::CheckTank). It counts every warning and error logged meanwhile (FAquariaLogTally).
 * At the end it judges the run (AquariaSoak::Evaluate), writes report.json, logs
 * "[AQUARIA] Soak OK" (or FAILED) and quits the game. Scripts/Soak.ps1 runs it.
 */
UCLASS()
class AQUARIA_API UAquariaSoakSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The slot the run saves in, in its own folder. */
	static const FString SaveSlot;

	/** Whether this game was started for a soak run (-AquariaSoak=<dir>; never in a shipping build). */
	static bool IsRequested();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	/** Logs the run's start, in the world that plays (the engine's first, empty world never begins play). */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	const FAquariaSoakOptions& GetOptions() const { return Options; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EStage : uint8
	{
		WaitForRoom,
		Run,
		Done
	};

	bool SetUp();
	/** Runs the simulation at the speed asked. */
	void RunSimulation();
	void Sample();
	void SaveAndLoad();
	void CheckTanks();
	/** Opens the next panel; every few samples, looks at the next aquarium from the next view. */
	void MoveView();
	/** Ends the run: judges it, unless it could not run (Why says why), writes the report and quits. */
	void Finish(const FString& Why);
	void WriteReport(const FAquariaSoakVerdict& Verdict) const;
	void StopListening();
	UAquariaSimulationSubsystem* GetSimulation() const;
	TArray<AAquariaTankActor*> GetTanks() const;
	/** Game days the room's first aquarium has run (0 without one). */
	double GetGameDays() const;

	FAquariaSoakOptions Options;
	EStage Stage = EStage::WaitForRoom;
	TUniquePtr<FAquariaLogTally> Tally;
	bool bListening = false;
	FAquariaSoakKeeper Keeper;
	FAquariaSoakFindings Findings;
	TMap<FGuid, FAquariaSoakTankStart> TankStarts;
	TArray<FString> Notes;
	/** Real seconds waiting for the room, then running. */
	double StageSeconds = 0.0;
	double RunSeconds = 0.0;
	double SinceSample = 0.0;
	int32 FramesSinceSample = 0;
	double SlowestFrameSeconds = 0.0;
	bool bFoundPausedSinceSample = false;
	int32 TimesFoundPaused = 0;
	double NextSaveDay = 0.0;
	double StartGameDays = 0.0;
	int32 SampleCount = 0;
	int32 TanksInRoom = 0;
};
