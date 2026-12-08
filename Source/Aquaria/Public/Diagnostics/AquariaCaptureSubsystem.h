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
	/**
	 * How fast the simulation runs while each level is measured, game seconds a real second (M29,
	 * -AquariaCaptureSpeed=): 0, the default, keeps it paused, so every level shows the same
	 * picture; up to 21600, the game's fastest speed (6 game hours a second), to measure what the
	 * simulation costs and to run the game's events (a day passes every 4 s). It stays paused while
	 * settling, shooting and profiling, so a long shader compile does not run it for days. The
	 * picture changes with the time of day, so the GPU's times are not comparable between levels.
	 */
	double SimSpeed = 0.0;
	/**
	 * Runs every aquarium's air pumps throughout (M40, -AquariaCaptureAir=1), so the bubbles show in
	 * the screenshots: by default each keeps its mode, and the starter's rests while its light is on.
	 */
	bool bAirOn = false;

	/**
	 * Records a video after the measuring and the views (-AquariaCaptureVideo=<seconds>, 0..120; 0,
	 * the default, records none): the front view of the room's aquarium with the camera drifting,
	 * the interface hidden and the simulation running at the speed asked (paused without one). Each
	 * frame goes to video/frame_00000.png and on, and the game's clock steps 1/VideoFps of a second
	 * a frame however long a frame takes to draw and write, so the video plays smoothly at VideoFps
	 * even where the game itself would not (Scripts/Capture.ps1 -Video makes them video.mp4).
	 */
	double VideoSeconds = 0.0;
	/** The video's frames a second of game time. */
	static constexpr int32 VideoFps = 30;

	bool IsActive() const { return !OutDir.IsEmpty(); }

	/** Reads the options from a command line. Values out of range are clamped; a value that is not a number, or a bad list or method, keeps the default, and OutErrors says so. */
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
	/** Game seconds the simulation ran while measuring (0 when paused; less than speed x seconds when frames exceed the clock's longest step). */
	double SimulatedSeconds = 0.0;
	/** Fish alive in every aquarium when the measuring ended. */
	int32 FishAlive = 0;
	/** The renderer's settings at this level (AquariaCaptureImpl::RecordedCVars), name and value. */
	TArray<TPair<FString, FString>> Renderer;
};

/**
 * A capture and profiling run (M28), for development builds: active only in a game world started
 * with -AquariaCapture=<dir> (never in shipping builds). It sets the room up (midday, the
 * simulation paused so nothing changes, as many aquariums as asked), then for each quality level
 * waits until no shader compiles and nothing streams, measures the frame, game, render, RHI and
 * GPU times (with the simulation running while it measures, if a speed was asked), takes a screenshot and logs the GPU's passes (ProfileGPU); then screenshots of the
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
		Video,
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
	/** Runs the simulation at the speed asked (no speed: leaves it paused), or pauses it. */
	void RunSimulation(bool bRun);
	/** The room tank's game time, in seconds (0 without one). */
	double GetRoomSimSeconds() const;
	/** Fish alive in every aquarium. */
	int32 CountFish() const;

	FAquariaCaptureOptions Options;
	EStage Stage = EStage::WaitForRoom;
	double RunSeconds = 0.0;
	double StageSeconds = 0.0;
	double QuietSeconds = 0.0;
	int32 LevelIndex = 0;
	int32 ViewIndex = 0;
	int32 FramesSinceRequest = 0;
	double MeasureStartSimSeconds = 0.0;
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
	/** The video's frames: asked (0 until it starts), asked for so far, and found written at its end. */
	int32 VideoFrames = 0;
	int32 VideoFrame = 0;
	int32 VideoFramesWritten = 0;
};
