#pragma once

#include "CoreMinimal.h"
#include "Diagnostics/AquariaFrameStats.h"
#include "Settings/AquariaSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "AquariaCaptureSubsystem.generated.h"

class AAquariaTankActor;

/** What a capture run does (M28), from the command line (Scripts/Capture.ps1 passes them). */
struct AQUARIA_API FAquariaCaptureOptions
{
	/** Where the report and the screenshots go (-AquariaCapture=<dir>). Empty: no capture. */
	FString OutDir;
	/** How many aquariums the room holds while measuring, 1..4 (-AquariaCaptureTanks=). More are bought, with coins and reputation given. */
	int32 Tanks = 1;
	/** The quality levels measured, in order, each 0 (Low) .. 3 (Epic) (-AquariaCaptureQuality=0,1,2,3). */
	TArray<int32> Qualities = { 0, 1, 2, 3 };
	/** How long each level is measured (-AquariaCaptureSeconds=), 1..120 s. */
	double MeasureSeconds = 10.0;
	/** How long nothing may compile or stream before measuring (-AquariaCaptureSettle=), 1..60 s. */
	double SettleSeconds = 3.0;
	/** The longest a run may take before it gives up (-AquariaCaptureTimeout=), 60..7200 s: the first run compiles every shader. */
	double TimeoutSeconds = 2400.0;
	/** Screenshots of the four views at the last level (-AquariaCaptureViews=0 leaves them out). */
	bool bViews = true;
	/**
	 * How edges are smoothed (-AquariaCaptureAA=auto, tsr, taa, fxaa or off). Auto is what the
	 * game's Auto picks for this computer's graphics card, whatever the player's own settings.
	 */
	EAquariaAntiAliasing AntiAliasing = EAquariaAntiAliasing::Auto;

	bool IsActive() const { return !OutDir.IsEmpty(); }

	/** Reads the options from a command line. Values out of range are clamped; a bad quality list keeps the default, and OutErrors says so. */
	static FAquariaCaptureOptions Parse(const TCHAR* CommandLine, TArray<FString>& OutErrors);
};

/** What was measured at one quality level. */
struct AQUARIA_API FAquariaCaptureLevel
{
	int32 Quality = 0;
	FAquariaFrameStats Frame;
	FAquariaFrameStats Game;
	FAquariaFrameStats Render;
	FAquariaFrameStats Rhi;
	FAquariaFrameStats Gpu;
	/** Seconds waited for shaders and streaming before measuring. */
	double SettledAfterSeconds = 0.0;
	/** The renderer's settings at this level (AquariaCaptureImpl::RecordedCVars), name and value. */
	TArray<TPair<FString, FString>> Renderer;
};

/**
 * A capture and profiling run (M28), for development builds: active only in a game world started
 * with -AquariaCapture=<dir> (never in shipping builds). It sets the room up (midday, the
 * simulation paused so nothing changes, as many aquariums as asked), then for each quality level
 * waits until no shader compiles and nothing streams, measures the frame, game, render, RHI and
 * GPU times, takes a screenshot and logs the GPU's passes (ProfileGPU); then screenshots of the
 * views. It writes report.json, logs "[AQUARIA] Capture OK" (or FAILED) and quits the game.
 */
UCLASS()
class AQUARIA_API UAquariaCaptureSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Whether this game was started for a capture run (-AquariaCapture=<dir>; never in a shipping build). */
	static bool IsRequested();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	/** Logs the run's start, in the world that plays (the engine's first, empty world never begins play). */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	const FAquariaCaptureOptions& GetOptions() const { return Options; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EStage : uint8
	{
		WaitForRoom,
		Settle,
		Measure,
		Shoot,
		ProfileGpu,
		NextLevel,
		Views,
		Finish,
		Done
	};

	bool SetUpRoom();
	void ApplyQuality(int32 Quality);
	bool IsSettled() const;
	void Shoot(const FString& Name, bool bShowUI);
	bool ShotWritten() const;
	void Finish(bool bSucceeded, const FString& Why);
	void WriteReport(bool bSucceeded, const FString& Why) const;
	AAquariaTankActor* GetRoomTank() const;

	FAquariaCaptureOptions Options;
	EStage Stage = EStage::WaitForRoom;
	double RunSeconds = 0.0;
	double StageSeconds = 0.0;
	double QuietSeconds = 0.0;
	int32 LevelIndex = 0;
	int32 ViewIndex = 0;
	int32 FramesSinceRequest = 0;
	FString PendingShot;
	TArray<double> FrameMs;
	TArray<double> GameMs;
	TArray<double> RenderMs;
	TArray<double> RhiMs;
	TArray<double> GpuMs;
	TArray<FAquariaCaptureLevel> Levels;
	TArray<FString> Shots;
	TArray<FString> Notes;
	int32 TanksInRoom = 0;
};
