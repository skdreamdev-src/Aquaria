#include "Diagnostics/AquariaCaptureSubsystem.h"

#include "AquariaSimUnits.h"
#include "Camera/AquariaCameraPawn.h"
#include "ContentStreaming.h"
#include "Core/AquariaPlayerController.h"
#include "Diagnostics/AquariaRunSetup.h"
#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "RHICommandList.h"
#include "RHIGlobals.h"
#include "RHIStrings.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Scalability.h"
#include "Settings/AquariaGraphics.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShaderCompiler.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaHUD.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogAquariaCapture, Log, All);

namespace AquariaCaptureImpl
{
	/** The views shot at the end, in order, and their files. */
	struct FViewShot
	{
		EAquariaCameraView View;
		const TCHAR* Name;
	};
	constexpr FViewShot ViewShots[] = {
		{ EAquariaCameraView::Front, TEXT("view_front") },
		{ EAquariaCameraView::Top, TEXT("view_top") },
		{ EAquariaCameraView::Left, TEXT("view_left") },
		{ EAquariaCameraView::Right, TEXT("view_right") } };
	/** A view is shot this long after it is asked for: the camera glides there. */
	constexpr double ViewGlideSeconds = 3.0;
	/** A screenshot not written within this many frames is given up. */
	constexpr int32 ShotFrames = 120;
	/** The room tank must run within this long of the world starting. */
	constexpr double RoomSeconds = 120.0;
	/** The hour the capture shows: the lights on. */
	constexpr double CaptureHour = 12.0;
	/** The video's frames, in the run's folder. */
	const TCHAR* const VideoFolder = TEXT("video");
	FString VideoFrameName(int32 Index)
	{
		return FString::Printf(TEXT("frame_%05d.png"), Index);
	}
	/** The renderer's settings recorded at each level. */
	const TCHAR* const RecordedCVars[] = {
		TEXT("r.ScreenPercentage"), TEXT("r.AntiAliasingMethod"), TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("r.ReflectionMethod"),
		TEXT("r.Shadow.Virtual.Enable"), TEXT("r.PostProcessAAQuality"), TEXT("r.Lumen.DiffuseIndirect.Allow") };

	TSharedRef<FJsonObject> StatsJson(const FAquariaFrameStats& Stats)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("count"), Stats.Count);
		Json->SetNumberField(TEXT("mean"), Stats.Mean);
		Json->SetNumberField(TEXT("median"), Stats.Median);
		Json->SetNumberField(TEXT("p95"), Stats.P95);
		Json->SetNumberField(TEXT("p99"), Stats.P99);
		Json->SetNumberField(TEXT("max"), Stats.Max);
		return Json;
	}

	FString CVarText(const TCHAR* Name)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetString() : FString(TEXT("(none)"));
	}
}

FAquariaCaptureOptions FAquariaCaptureOptions::Parse(const TCHAR* CommandLine, TArray<FString>& OutErrors)
{
	FAquariaCaptureOptions Options;
	if (!CommandLine)
	{
		return Options;
	}
	// Up to a space (or the closing quote of a quoted folder), not to a ',' or ')': a folder may have them.
	FParse::Value(CommandLine, TEXT("AquariaCapture="), Options.OutDir, /*bShouldStopOnSeparator*/ false);
	Options.OutDir.TrimStartAndEndInline();
	using AquariaRunSetup::ParseNumber;
	double Number = 0.0;
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureTanks="), Number, OutErrors))
	{
		Options.Tanks = FMath::TruncToInt32(FMath::Clamp(Number, 1.0, 4.0));
	}
	FString Qualities;
	if (FParse::Value(CommandLine, TEXT("AquariaCaptureQuality="), Qualities, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Parts;
		Qualities.ParseIntoArray(Parts, TEXT(","));
		TArray<int32> Levels;
		bool bValid = !Parts.IsEmpty();
		for (FString& Part : Parts)
		{
			Part.TrimStartAndEndInline();
			bValid &= Part.IsNumeric() && !Part.Contains(TEXT(".")) && FCString::Atoi(*Part) >= 0 && FCString::Atoi(*Part) <= 3;
			Levels.Add(FCString::Atoi(*Part));
		}
		if (bValid)
		{
			Options.Qualities = Levels;
		}
		else
		{
			OutErrors.Add(FString::Printf(TEXT("-AquariaCaptureQuality=%s is not a list of levels 0..3; measuring 0,1,2,3."), *Qualities));
		}
	}
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureSeconds="), Number, OutErrors))
	{
		Options.MeasureSeconds = FMath::Clamp(Number, 1.0, 120.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureSettle="), Number, OutErrors))
	{
		Options.SettleSeconds = FMath::Clamp(Number, 1.0, 60.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureTimeout="), Number, OutErrors))
	{
		Options.TimeoutSeconds = FMath::Clamp(Number, 60.0, 7200.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureVideo="), Number, OutErrors))
	{
		Options.VideoSeconds = FMath::Clamp(Number, 0.0, 120.0);
	}
	if (ParseNumber(CommandLine, TEXT("AquariaCaptureSpeed="), Number, OutErrors))
	{
		Options.SimSpeed = FMath::Clamp(Number, 0.0, 21600.0);
	}
	int32 Views = 1;
	if (FParse::Value(CommandLine, TEXT("AquariaCaptureViews="), Views))
	{
		Options.bViews = Views != 0;
	}
	int32 Air = 0;
	if (FParse::Value(CommandLine, TEXT("AquariaCaptureAir="), Air))
	{
		Options.bAirOn = Air != 0;
	}
	FString AntiAliasing;
	if (FParse::Value(CommandLine, TEXT("AquariaCaptureAA="), AntiAliasing))
	{
		AntiAliasing.TrimStartAndEndInline();
		bool bKnown = false;
		for (const EAquariaAntiAliasing Method : { EAquariaAntiAliasing::Auto, EAquariaAntiAliasing::Tsr, EAquariaAntiAliasing::Taa, EAquariaAntiAliasing::Fxaa, EAquariaAntiAliasing::Off })
		{
			if (AntiAliasing.Equals(AquariaSettings::GetAntiAliasingName(Method).ToString(), ESearchCase::IgnoreCase))
			{
				Options.AntiAliasing = Method;
				bKnown = true;
			}
		}
		if (!bKnown)
		{
			OutErrors.Add(FString::Printf(TEXT("-AquariaCaptureAA=%s is not auto, tsr, taa, fxaa or off; measuring auto."), *AntiAliasing));
		}
	}
	return Options;
}

bool UAquariaCaptureSubsystem::IsRequested()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	TArray<FString> Errors;
	return FAquariaCaptureOptions::Parse(FCommandLine::Get(), Errors).IsActive();
#endif
}

bool UAquariaCaptureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRequested() && Super::ShouldCreateSubsystem(Outer);
}

bool UAquariaCaptureSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAquariaCaptureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TArray<FString> Errors;
	Options = FAquariaCaptureOptions::Parse(FCommandLine::Get(), Errors);
	Options.OutDir = FPaths::ConvertRelativePathToFull(Options.OutDir);
	Notes.Append(Errors);
	IFileManager::Get().MakeDirectory(*Options.OutDir, /*Tree*/ true);
	// Measure the frames as fast as they come: no vertical sync and no cap.
	if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
	{
		VSync->Set(0, ECVF_SetByCode);
	}
	if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		MaxFps->Set(0, ECVF_SetByCode);
	}
	// ProfileGPU logs its table only: its viewer window would be drawn every frame after the first
	// request, costing GPU time at the later levels and breaking the engine's render-thread timer
	// (which measures from one window's present to the next).
	if (IConsoleVariable* ShowProfileUI = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ProfileGPU.ShowUI")))
	{
		ShowProfileUI->Set(false, ECVF_SetByCode);
	}
}

void UAquariaCaptureSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	for (const FString& Note : Notes)
	{
		UE_LOG(LogAquariaCapture, Warning, TEXT("%s"), *Note);
	}
	UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture starts: %d aquarium(s), quality levels %s, %.0f s each, the simulation %s, into %s"),
		Options.Tanks, *FString::JoinBy(Options.Qualities, TEXT(","), [](int32 Level) { return FString::FromInt(Level); }), Options.MeasureSeconds,
		Options.SimSpeed > 0.0 ? *FString::Printf(TEXT("running at %g game seconds a second while measuring"), Options.SimSpeed) : TEXT("paused"), *Options.OutDir);
}

TStatId UAquariaCaptureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAquariaCaptureSubsystem, STATGROUP_Tickables);
}

AAquariaTankActor* UAquariaCaptureSubsystem::GetRoomTank() const
{
	const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
	return Room ? Room->GetRoomTank() : nullptr;
}

void UAquariaCaptureSubsystem::RunSimulation(bool bRun)
{
	UAquariaSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	if (!Simulation)
	{
		return;
	}
	if (bRun && Options.SimSpeed > 0.0)
	{
		Simulation->SetTimeScale(Options.SimSpeed);
		Simulation->SetPaused(false);
	}
	else
	{
		Simulation->SetPaused(true);
	}
}

double UAquariaCaptureSubsystem::GetRoomSimSeconds() const
{
	const UAquariaSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	const AAquariaTankActor* RoomTank = GetRoomTank();
	const FAquariaTankState* State = Simulation && RoomTank ? Simulation->FindTank(RoomTank->GetActiveTankId()) : nullptr;
	return State ? State->SimTimeSeconds : 0.0;
}

int32 UAquariaCaptureSubsystem::CountFish() const
{
	const UAquariaSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	int32 Count = 0;
	for (const FGuid& TankId : Simulation ? Simulation->GetTankIds() : TArray<FGuid>())
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		Count += State ? State->Fish.Num() : 0;
	}
	return Count;
}

bool UAquariaCaptureSubsystem::SetUpRoom()
{
	using namespace AquariaCaptureImpl;
	UWorld* World = GetWorld();
	UAquariaSimulationSubsystem* Simulation = World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	AAquariaTankActor* RoomTank = GetRoomTank();
	if (!Simulation || !RoomTank)
	{
		return false;
	}
	// More aquariums: bought, with the coins and reputation given.
	TanksInRoom = AquariaRunSetup::FillRoom(*World, Options.Tanks, Notes);
	// Midday, with the lights on, and the simulation paused so nothing changes (with a speed asked,
	// it runs only while each level is measured).
	if (const FAquariaTankState* State = Simulation->FindTank(RoomTank->GetActiveTankId()))
	{
		const double Hour = AquariaUnits::HourOfDay(State->SimTimeSeconds);
		if (Hour < CaptureHour)
		{
			Simulation->RunSteps(FMath::CeilToInt32((CaptureHour - Hour) * AquariaUnits::SecondsPerHour / Simulation->GetClock().StepSeconds));
		}
	}
	Simulation->SetPaused(true);
	// The air pumps run throughout, if asked, so the bubbles show.
	if (Options.bAirOn)
	{
		for (const FGuid& TankId : Simulation->GetTankIds())
		{
			const FAquariaTankState* State = Simulation->FindTank(TankId);
			TArray<FGuid> Pumps;
			for (const FAquariaAirPumpState& Pump : State ? State->AirPumps : TArray<FAquariaAirPumpState>())
			{
				Pumps.Add(Pump.AirPumpId);
			}
			for (const FGuid& PumpId : Pumps)
			{
				if (!Simulation->SetAirPumpMode(TankId, PumpId, EAquariaAirPumpMode::Always))
				{
					Notes.Add(FString::Printf(TEXT("Air pump %s in aquarium %s could not be set to run."), *PumpId.ToString(), *TankId.ToString()));
				}
			}
		}
	}
	if (AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(World->GetFirstPlayerController()))
	{
		Controller->FocusTank(RoomTank);
		if (AAquariaCameraPawn* Pawn = Cast<AAquariaCameraPawn>(Controller->GetPawn()))
		{
			Pawn->SetView(EAquariaCameraView::Front);
		}
	}
	return true;
}

void UAquariaCaptureSubsystem::ApplyQuality(int32 Quality)
{
	// The game's own graphics settings at this level, set above the player's (which are a game
	// override): the resolution scale the level's own, no frame limit, no vertical sync.
	FAquariaSettings Wanted;
	Wanted.GraphicsQuality = static_cast<EAquariaGraphicsQuality>(FMath::Clamp(Quality, 0, 3) + 1);
	Wanted.AntiAliasing = Options.AntiAliasing;
	Wanted.ResolutionScale = 0;
	Wanted.FrameRateLimit = 0;
	Wanted.bVSync = false;
	const FAquariaGraphicsPlan Plan = AquariaGraphics::Resolve(Wanted, AquariaGraphics::IsIntegratedGpu());
	AquariaGraphics::Apply(Plan, EAquariaGraphicsApply::Override);
	UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: quality %d, anti-aliasing %s"), Quality, *AquariaSettings::GetAntiAliasingName(Plan.ChosenAntiAliasing).ToString());
}

bool UAquariaCaptureSubsystem::IsSettled() const
{
	const bool bCompiling = GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0;
	const bool bStreaming = IStreamingManager::Get().GetNumWantingResources() > 0;
	return !bCompiling && !bStreaming;
}

void UAquariaCaptureSubsystem::Shoot(const FString& Name, bool bShowUI)
{
	PendingShot = FPaths::Combine(Options.OutDir, Name + TEXT(".png"));
	IFileManager::Get().Delete(*PendingShot, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
	if (const UWorld* World = GetWorld())
	{
		if (AAquariaHUD* Hud = World->GetFirstPlayerController() ? Cast<AAquariaHUD>(World->GetFirstPlayerController()->GetHUD()) : nullptr)
		{
			Hud->SetUIHidden(!bShowUI);
		}
	}
	FScreenshotRequest::RequestScreenshot(PendingShot, bShowUI, /*bAddFilenameSuffix*/ false);
	FramesSinceRequest = 0;
}

bool UAquariaCaptureSubsystem::ShotWritten() const
{
	return !PendingShot.IsEmpty() && IFileManager::Get().FileSize(*PendingShot) > 0;
}

void UAquariaCaptureSubsystem::Tick(float DeltaTime)
{
	using namespace AquariaCaptureImpl;
	Super::Tick(DeltaTime);
	if (Stage == EStage::Done)
	{
		return;
	}
	// Real time, whatever the world's time does.
	const double Seconds = FApp::GetDeltaTime();
	RunSeconds += Seconds;
	StageSeconds += Seconds;
	if (RunSeconds > Options.TimeoutSeconds)
	{
		// Say where it stopped and what it waited for (shaders compiling and textures streaming are
		// what settling waits on).
		Finish(false, FString::Printf(TEXT("timed out after %.0f s, %.0f s into stage %d (level %d of %d); %d shader job(s) still to compile, %d streaming request(s) waiting"),
			RunSeconds, StageSeconds, static_cast<int32>(Stage), FMath::Min(LevelIndex + 1, Options.Qualities.Num()), Options.Qualities.Num(),
			GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0, IStreamingManager::Get().GetNumWantingResources()));
		return;
	}
	auto Enter = [this](EStage Next)
	{
		Stage = Next;
		StageSeconds = 0.0;
		QuietSeconds = 0.0;
	};
	switch (Stage)
	{
	case EStage::WaitForRoom:
	{
		const AAquariaTankActor* RoomTank = GetRoomTank();
		if (RoomTank && RoomTank->IsRunningInSimulation() && GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->GetPawn())
		{
			if (!SetUpRoom())
			{
				Finish(false, TEXT("the room could not be set up"));
				return;
			}
			if (Options.Qualities.IsEmpty())
			{
				Finish(false, TEXT("no quality level to measure"));
				return;
			}
			ApplyQuality(Options.Qualities[0]);
			Enter(EStage::Settle);
		}
		else if (StageSeconds > RoomSeconds)
		{
			Finish(false, TEXT("the room's aquarium did not start"));
		}
		break;
	}
	case EStage::Settle:
		QuietSeconds = IsSettled() ? QuietSeconds + Seconds : 0.0;
		if (QuietSeconds >= Options.SettleSeconds)
		{
			FAquariaCaptureLevel& Level = Levels.AddDefaulted_GetRef();
			Level.Quality = Options.Qualities[LevelIndex];
			Level.SettledAfterSeconds = StageSeconds;
			for (const TCHAR* Name : RecordedCVars)
			{
				Level.Renderer.Emplace(Name, CVarText(Name));
			}
			FrameMs.Reset();
			GameMs.Reset();
			RenderMs.Reset();
			RhiMs.Reset();
			GpuMs.Reset();
			UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: quality %d settled after %.1f s; measuring"), Level.Quality, StageSeconds);
			MeasureStartSimSeconds = GetRoomSimSeconds();
			RunSimulation(true);
			Enter(EStage::Measure);
		}
		break;
	case EStage::Measure:
		if (StageSeconds > Seconds)
		{
			// The engine's figures are the last frame's, in cycles. The render thread's is its critical
			// path: its own work and its waits on the tasks it hands work to, not its waits for the GPU.
			// (GRenderThreadTime leaves out every wait, and reads near 0 when the renderer's work runs
			// in tasks.)
			FrameMs.Add(1000.0 * Seconds);
			GameMs.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
			RenderMs.Add(FPlatformTime::ToMilliseconds(GRenderThreadTimeCriticalPath));
			RhiMs.Add(FPlatformTime::ToMilliseconds(GRHIThreadTime));
			GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		}
		if (StageSeconds >= Options.MeasureSeconds)
		{
			RunSimulation(false);
			FAquariaCaptureLevel& Level = Levels.Last();
			Level.SimulatedSeconds = GetRoomSimSeconds() - MeasureStartSimSeconds;
			Level.FishAlive = CountFish();
			Level.Frame = AquariaFrameStats::Summarize(FrameMs);
			Level.Game = AquariaFrameStats::Summarize(GameMs);
			Level.Render = AquariaFrameStats::Summarize(RenderMs);
			Level.Rhi = AquariaFrameStats::Summarize(RhiMs);
			Level.Gpu = AquariaFrameStats::Summarize(GpuMs);
			UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: quality %d: frame %.2f ms (%.1f FPS), p95 %.2f; game %.2f, render %.2f, GPU %.2f ms; limited by the %s"),
				Level.Quality, Level.Frame.Mean, Level.Frame.Mean > 0.0 ? 1000.0 / Level.Frame.Mean : 0.0, Level.Frame.P95, Level.Game.Mean, Level.Render.Mean, Level.Gpu.Mean,
				AquariaFrameStats::LimitName(Level.Game.Mean, Level.Render.Mean, Level.Gpu.Mean));
			if (Options.SimSpeed > 0.0)
			{
				UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: quality %d: the simulation ran %.1f game hours while measuring; %d fish alive"),
					Level.Quality, Level.SimulatedSeconds / AquariaUnits::SecondsPerHour, Level.FishAlive);
			}
			Shoot(FString::Printf(TEXT("quality%d_front"), Level.Quality), /*bShowUI*/ true);
			Enter(EStage::Shoot);
		}
		break;
	case EStage::Shoot:
		if (++FramesSinceRequest > 2 && ShotWritten())
		{
			Shots.Add(FPaths::GetCleanFilename(PendingShot));
			PendingShot.Reset();
			Enter(ViewIndex > 0 || LevelIndex >= Options.Qualities.Num() ? EStage::Views : EStage::ProfileGpu);
		}
		else if (FramesSinceRequest > ShotFrames)
		{
			Notes.Add(FString::Printf(TEXT("The screenshot %s was not written."), *FPaths::GetCleanFilename(PendingShot)));
			PendingShot.Reset();
			Enter(ViewIndex > 0 || LevelIndex >= Options.Qualities.Num() ? EStage::Views : EStage::ProfileGpu);
		}
		break;
	case EStage::ProfileGpu:
		if (StageSeconds <= Seconds)
		{
			// The GPU's passes, timed for one frame, go to the log.
			UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: ProfileGPU at quality %d"), Options.Qualities[LevelIndex]);
			GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
		}
		else if (StageSeconds >= 1.0)
		{
			Enter(EStage::NextLevel);
		}
		break;
	case EStage::NextLevel:
		if (++LevelIndex < Options.Qualities.Num())
		{
			ApplyQuality(Options.Qualities[LevelIndex]);
			Enter(EStage::Settle);
		}
		else
		{
			Enter(Options.bViews ? EStage::Views : Options.VideoSeconds > 0.0 ? EStage::Video : EStage::Finish);
		}
		break;
	case EStage::Views:
		if (ViewIndex >= UE_ARRAY_COUNT(ViewShots))
		{
			Enter(Options.VideoSeconds > 0.0 ? EStage::Video : EStage::Finish);
		}
		else if (StageSeconds <= Seconds)
		{
			if (const AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(GetWorld()->GetFirstPlayerController()))
			{
				if (AAquariaCameraPawn* Pawn = Cast<AAquariaCameraPawn>(Controller->GetPawn()))
				{
					Pawn->SetView(ViewShots[ViewIndex].View);
				}
			}
		}
		else if (StageSeconds >= ViewGlideSeconds && IsSettled())
		{
			Shoot(ViewShots[ViewIndex].Name, /*bShowUI*/ false);
			++ViewIndex;
			Enter(EStage::Shoot);
		}
		break;
	case EStage::Video:
	{
		const FString VideoDir = FPaths::Combine(Options.OutDir, VideoFolder);
		if (VideoFrames == 0)
		{
			// The front view, drifting, the interface hidden and the simulation running. From the next
			// frame on the clock steps one video frame a frame, whatever the frame takes.
			VideoFrames = FMath::Max(1, FMath::RoundToInt32(Options.VideoSeconds * FAquariaCaptureOptions::VideoFps));
			IFileManager::Get().MakeDirectory(*VideoDir, /*Tree*/ true);
			// An earlier run's frames into the same folder would be read as this video's.
			TArray<FString> OldFrames;
			IFileManager::Get().FindFiles(OldFrames, *FPaths::Combine(VideoDir, TEXT("frame_*.png")), /*Files*/ true, /*Directories*/ false);
			for (const FString& OldFrame : OldFrames)
			{
				IFileManager::Get().Delete(*FPaths::Combine(VideoDir, OldFrame), /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
			}
			if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
			{
				if (AAquariaCameraPawn* Pawn = Cast<AAquariaCameraPawn>(Controller->GetPawn()))
				{
					Pawn->SetView(EAquariaCameraView::Front);
					Pawn->SetDrifting(true);
				}
				if (AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD()))
				{
					Hud->SetUIHidden(true);
				}
			}
			FApp::SetFixedDeltaTime(1.0 / FAquariaCaptureOptions::VideoFps);
			FApp::SetUseFixedTimeStep(true);
			RunSimulation(true);
			UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: recording the video, %d frames at %d a second, into %s"), VideoFrames, FAquariaCaptureOptions::VideoFps, *VideoDir);
		}
		else if (VideoFrame < VideoFrames)
		{
			// Taken and saved as this frame is drawn, after the tick.
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(VideoDir, VideoFrameName(VideoFrame)), /*bShowUI*/ false, /*bAddFilenameSuffix*/ false);
			++VideoFrame;
		}
		else
		{
			// The last frame was drawn and written in the frame before this one.
			RunSimulation(false);
			FApp::SetUseFixedTimeStep(false);
			VideoFramesWritten = 0;
			for (int32 Index = 0; Index < VideoFrames; ++Index)
			{
				VideoFramesWritten += IFileManager::Get().FileSize(*FPaths::Combine(VideoDir, VideoFrameName(Index))) > 0 ? 1 : 0;
			}
			UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture: the video's frames written: %d of %d"), VideoFramesWritten, VideoFrames);
			if (VideoFramesWritten < VideoFrames)
			{
				Finish(false, FString::Printf(TEXT("only %d of the video's %d frames were written"), VideoFramesWritten, VideoFrames));
				return;
			}
			Enter(EStage::Finish);
		}
		break;
	}
	case EStage::Finish:
		Finish(true, FString());
		break;
	default:
		break;
	}
}

void UAquariaCaptureSubsystem::Finish(bool bSucceeded, const FString& Why)
{
	Stage = EStage::Done;
	WriteReport(bSucceeded, Why);
	if (bSucceeded)
	{
		UE_LOG(LogAquariaCapture, Display, TEXT("[AQUARIA] Capture OK: %d level(s), %d screenshot(s), report in %s"), Levels.Num(), Shots.Num(), *Options.OutDir);
	}
	else
	{
		UE_LOG(LogAquariaCapture, Error, TEXT("[AQUARIA] Capture FAILED: %s"), *Why);
	}
	RequestEngineExit(TEXT("AQUARIA capture finished"));
}

void UAquariaCaptureSubsystem::WriteReport(bool bSucceeded, const FString& Why) const
{
	using namespace AquariaCaptureImpl;
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetBoolField(TEXT("succeeded"), bSucceeded);
	if (!bSucceeded)
	{
		Root->SetStringField(TEXT("failure"), Why);
	}
	Root->SetStringField(TEXT("written_utc"), FDateTime::UtcNow().ToIso8601());
	Root->SetStringField(TEXT("build"), LexToString(FApp::GetBuildConfiguration()));
	Root->SetBoolField(TEXT("editor_binary"), GIsEditor || WITH_EDITOR);

	TSharedRef<FJsonObject> Machine = MakeShared<FJsonObject>();
	Machine->SetStringField(TEXT("cpu"), FPlatformMisc::GetCPUBrand().TrimStartAndEnd());
	Machine->SetNumberField(TEXT("cores"), FPlatformMisc::NumberOfCores());
	Machine->SetNumberField(TEXT("threads"), FPlatformMisc::NumberOfCoresIncludingHyperthreads());
	Machine->SetNumberField(TEXT("ram_gb"), FPlatformMemory::GetConstants().TotalPhysicalGB);
	Machine->SetStringField(TEXT("gpu"), GRHIAdapterName);
	Machine->SetStringField(TEXT("gpu_driver"), GRHIAdapterUserDriverVersion);
	Machine->SetStringField(TEXT("rhi"), FApp::GetGraphicsRHI());
	FString FeatureLevel;
	GetFeatureLevelName(GMaxRHIFeatureLevel, FeatureLevel);
	Machine->SetStringField(TEXT("feature_level"), FeatureLevel);
	Machine->SetBoolField(TEXT("integrated_gpu"), AquariaGraphics::IsIntegratedGpu());
	Root->SetObjectField(TEXT("machine"), Machine);

	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Size = GEngine->GameViewport->Viewport->GetSizeXY();
	}
	Root->SetStringField(TEXT("resolution"), FString::Printf(TEXT("%dx%d"), Size.X, Size.Y));
	{
		FAquariaSettings Asked;
		Asked.AntiAliasing = Options.AntiAliasing;
		Root->SetStringField(TEXT("anti_aliasing"), FString::Printf(TEXT("%s%s"), *AquariaSettings::GetAntiAliasingName(AquariaGraphics::Resolve(Asked, AquariaGraphics::IsIntegratedGpu()).ChosenAntiAliasing).ToString(),
			Options.AntiAliasing == EAquariaAntiAliasing::Auto ? TEXT(" (auto)") : TEXT("")));
	}
	Root->SetNumberField(TEXT("aquariums"), TanksInRoom);
	Root->SetNumberField(TEXT("measure_seconds"), Options.MeasureSeconds);
	Root->SetNumberField(TEXT("simulation_speed"), Options.SimSpeed);
	Root->SetBoolField(TEXT("air_pumps_running"), Options.bAirOn);
	if (Options.VideoSeconds > 0.0)
	{
		TSharedRef<FJsonObject> Video = MakeShared<FJsonObject>();
		Video->SetStringField(TEXT("folder"), VideoFolder);
		Video->SetNumberField(TEXT("fps"), FAquariaCaptureOptions::VideoFps);
		Video->SetNumberField(TEXT("frames"), VideoFrames);
		Video->SetNumberField(TEXT("frames_written"), VideoFramesWritten);
		Root->SetObjectField(TEXT("video"), Video);
	}
	Root->SetNumberField(TEXT("run_seconds"), RunSeconds);

	TArray<TSharedPtr<FJsonValue>> LevelValues;
	for (const FAquariaCaptureLevel& Level : Levels)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("quality"), Level.Quality);
		Json->SetNumberField(TEXT("settled_after_seconds"), Level.SettledAfterSeconds);
		Json->SetNumberField(TEXT("simulated_game_seconds"), Level.SimulatedSeconds);
		Json->SetNumberField(TEXT("fish_alive"), Level.FishAlive);
		Json->SetNumberField(TEXT("fps_mean"), Level.Frame.Mean > 0.0 ? 1000.0 / Level.Frame.Mean : 0.0);
		Json->SetStringField(TEXT("limited_by"), AquariaFrameStats::LimitName(Level.Game.Mean, Level.Render.Mean, Level.Gpu.Mean));
		Json->SetObjectField(TEXT("frame_ms"), StatsJson(Level.Frame));
		Json->SetObjectField(TEXT("game_thread_ms"), StatsJson(Level.Game));
		Json->SetObjectField(TEXT("render_thread_ms"), StatsJson(Level.Render));
		// The engine times the RHI thread only when there is one; without, its work is the render thread's.
		if (IsRunningRHIInSeparateThread())
		{
			Json->SetObjectField(TEXT("rhi_thread_ms"), StatsJson(Level.Rhi));
		}
		else
		{
			Json->SetField(TEXT("rhi_thread_ms"), MakeShared<FJsonValueNull>());
		}
		Json->SetObjectField(TEXT("gpu_ms"), StatsJson(Level.Gpu));
		TSharedRef<FJsonObject> Renderer = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& Setting : Level.Renderer)
		{
			Renderer->SetStringField(Setting.Key, Setting.Value);
		}
		Json->SetObjectField(TEXT("renderer"), Renderer);
		LevelValues.Add(MakeShared<FJsonValueObject>(Json));
	}
	Root->SetArrayField(TEXT("levels"), LevelValues);

	TArray<TSharedPtr<FJsonValue>> ShotValues;
	for (const FString& Shot : Shots)
	{
		ShotValues.Add(MakeShared<FJsonValueString>(Shot));
	}
	Root->SetArrayField(TEXT("screenshots"), ShotValues);
	TArray<TSharedPtr<FJsonValue>> NoteValues;
	for (const FString& Note : Notes)
	{
		NoteValues.Add(MakeShared<FJsonValueString>(Note));
	}
	Root->SetArrayField(TEXT("notes"), NoteValues);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	const FString Path = FPaths::Combine(Options.OutDir, TEXT("report.json"));
	if (!FFileHelper::SaveStringToFile(Text, *Path))
	{
		UE_LOG(LogAquariaCapture, Error, TEXT("[AQUARIA] Capture: could not write %s"), *Path);
	}
}
