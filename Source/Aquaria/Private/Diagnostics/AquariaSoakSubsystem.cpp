#include "Diagnostics/AquariaSoakSubsystem.h"

#include "AquariaEconomy.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "Camera/AquariaCameraPawn.h"
#include "Core/AquariaPlayerController.h"
#include "Diagnostics/AquariaRunSetup.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIGlobals.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaHUD.h"
#include "UObject/UObjectArray.h"

DEFINE_LOG_CATEGORY_STATIC(LogAquariaSoak, Log, All);

const FString UAquariaSoakSubsystem::SaveSlot = TEXT("soak");

namespace AquariaSoakRunImpl
{
	/** The room's aquarium must run within this long of the world starting. */
	constexpr double RoomSeconds = 120.0;
	/** It looks at another aquarium, from another view, every this many samples. */
	constexpr int32 SamplesPerView = 4;
	constexpr double BytesPerMb = 1024.0 * 1024.0;

	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> Json;
		for (const FString& Value : Values)
		{
			Json.Add(MakeShared<FJsonValueString>(Value));
		}
		return Json;
	}
}

bool UAquariaSoakSubsystem::IsRequested()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	TArray<FString> Errors;
	return FAquariaSoakOptions::Parse(FCommandLine::Get(), Errors).IsActive();
#endif
}

bool UAquariaSoakSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRequested() && Super::ShouldCreateSubsystem(Outer);
}

bool UAquariaSoakSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAquariaSoakSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TArray<FString> Errors;
	Options = FAquariaSoakOptions::Parse(FCommandLine::Get(), Errors);
	Options.OutDir = FPaths::ConvertRelativePathToFull(Options.OutDir);
	Notes.Append(Errors);
	// Every warning and error from now on is counted, whichever thread logs it.
	Tally = MakeUnique<FAquariaLogTally>();
	if (GLog)
	{
		// Scripts/Soak.ps1 judges the log's lines outside this line and the "stopped counting" one.
		// The tally listens before this line and until after that one, so a line another thread
		// logs at either edge is judged twice rather than by neither.
		GLog->AddOutputDevice(Tally.Get());
		bListening = true;
		UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: counting warnings and errors (world %s)"), GetWorld() ? *GetWorld()->GetName() : TEXT("?"));
	}
}

void UAquariaSoakSubsystem::Deinitialize()
{
	StopListening();
	Super::Deinitialize();
}

void UAquariaSoakSubsystem::StopListening()
{
	if (bListening && GLog)
	{
		UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: stopped counting warnings and errors"));
		GLog->RemoveOutputDevice(Tally.Get());
	}
	bListening = false;
}

void UAquariaSoakSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	for (const FString& Note : Notes)
	{
		UE_LOG(LogAquariaSoak, Warning, TEXT("%s"), *Note);
	}
	UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak starts: %.0f min, %d aquarium(s), %g game seconds a real second, a sample every %.0f s, saving and loading every %d game day(s), %s, into %s"),
		Options.Minutes, Options.Tanks, Options.SimSpeed, Options.SampleSeconds, Options.SaveDays, Options.bCare ? TEXT("looked after") : TEXT("left alone"), *Options.OutDir);
}

TStatId UAquariaSoakSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAquariaSoakSubsystem, STATGROUP_Tickables);
}

UAquariaSimulationSubsystem* UAquariaSoakSubsystem::GetSimulation() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

TArray<AAquariaTankActor*> UAquariaSoakSubsystem::GetTanks() const
{
	const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
	return Room ? Room->GetTanks() : TArray<AAquariaTankActor*>();
}

double UAquariaSoakSubsystem::GetGameDays() const
{
	const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
	const AAquariaTankActor* RoomTank = Room ? Room->GetRoomTank() : nullptr;
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const FAquariaTankState* State = Simulation && RoomTank ? Simulation->FindTank(RoomTank->GetActiveTankId()) : nullptr;
	return State ? State->SimTimeSeconds / AquariaUnits::SecondsPerDay : 0.0;
}

void UAquariaSoakSubsystem::RunSimulation()
{
	if (UAquariaSimulationSubsystem* Simulation = GetSimulation())
	{
		Simulation->SetTimeScale(Options.SimSpeed);
		Simulation->SetPaused(false);
	}
}

bool UAquariaSoakSubsystem::SetUp()
{
	UWorld* World = GetWorld();
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	UAquariaSaveSubsystem* Saves = World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	if (!World || !Simulation || !Saves)
	{
		return false;
	}
	// The run's saves go to its own folder: the player's are never touched.
	IFileManager::Get().MakeDirectory(*Options.OutDir, /*Tree*/ true);
	Saves->SetDirectoryOverride(FPaths::Combine(Options.OutDir, TEXT("Saves")));
	TanksInRoom = AquariaRunSetup::FillRoom(*World, Options.Tanks, Notes);
	for (const FGuid& TankId : Simulation->GetTankIds())
	{
		if (const FAquariaTankState* State = Simulation->FindTank(TankId))
		{
			TankStarts.Add(TankId, AquariaSoak::StartOf(*State));
		}
	}
	RunSimulation();
	StartGameDays = GetGameDays();
	NextSaveDay = StartGameDays + Options.SaveDays;
	UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: running with %d aquarium(s), after %.1f game days"), TanksInRoom, StartGameDays);
	return true;
}

void UAquariaSoakSubsystem::Tick(float DeltaTime)
{
	using namespace AquariaSoakRunImpl;
	Super::Tick(DeltaTime);
	if (Stage == EStage::Done)
	{
		return;
	}
	// Real time, whatever the world's time does.
	const double Seconds = FApp::GetDeltaTime();
	StageSeconds += Seconds;
	if (Stage == EStage::WaitForRoom)
	{
		const UAquariaRoomSubsystem* Room = GetWorld()->GetSubsystem<UAquariaRoomSubsystem>();
		const AAquariaTankActor* RoomTank = Room ? Room->GetRoomTank() : nullptr;
		if (RoomTank && RoomTank->IsRunningInSimulation() && GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->GetPawn())
		{
			if (!SetUp())
			{
				Finish(TEXT("the room could not be set up"));
				return;
			}
			Stage = EStage::Run;
		}
		else if (StageSeconds > RoomSeconds)
		{
			Finish(TEXT("the room's aquarium did not start"));
		}
		return;
	}

	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation)
	{
		Finish(TEXT("the simulation went away"));
		return;
	}
	RunSeconds += Seconds;
	SinceSample += Seconds;
	++FramesSinceSample;
	SlowestFrameSeconds = FMath::Max(SlowestFrameSeconds, Seconds);
	if (Simulation->IsPaused())
	{
		// Nothing in the game pauses by itself: say so, and run on.
		bFoundPausedSinceSample = true;
		++TimesFoundPaused;
		RunSimulation();
	}
	for (AAquariaTankActor* Tank : GetTanks())
	{
		if (Tank && Options.bCare)
		{
			Keeper.Look(*Tank, *Simulation);
		}
		else if (Tank)
		{
			Keeper.Watch(*Tank, *Simulation);
		}
	}
	if (Options.SaveDays > 0 && GetGameDays() >= NextSaveDay)
	{
		SaveAndLoad();
		while (NextSaveDay <= GetGameDays())
		{
			NextSaveDay += Options.SaveDays;
		}
	}
	if (SinceSample >= Options.SampleSeconds)
	{
		Sample();
		CheckTanks();
		MoveView();
	}
	if (RunSeconds >= Options.Minutes * 60.0)
	{
		// The end: a last sample, a last save and load, and the state after them.
		if (SinceSample > 0.0 && FramesSinceSample > 0)
		{
			Sample();
		}
		SaveAndLoad();
		CheckTanks();
		Finish(FString());
	}
}

void UAquariaSoakSubsystem::Sample()
{
	using namespace AquariaSoakRunImpl;
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	FAquariaSoakSample& Sample = Findings.Samples.AddDefaulted_GetRef();
	Sample.RealSeconds = RunSeconds;
	Sample.GameDays = GetGameDays();
	Sample.Fps = SinceSample > 0.0 ? FramesSinceSample / SinceSample : 0.0;
	Sample.SlowestFrameMs = 1000.0 * SlowestFrameSeconds;
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	Sample.PhysicalMb = Memory.UsedPhysical / BytesPerMb;
	Sample.CommittedMb = Memory.UsedVirtual / BytesPerMb;
	Sample.Objects = GUObjectArray.GetObjectArrayNumMinusAvailable();
	Sample.Actors = GetWorld() ? GetWorld()->GetActorCount() : 0;
	for (const FGuid& TankId : Simulation ? Simulation->GetTankIds() : TArray<FGuid>())
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		Sample.FishAlive += State ? State->Fish.Num() : 0;
	}
	Sample.Deaths = Keeper.GetDeathCount();
	Sample.Funds = Simulation ? Simulation->GetEconomy().Funds : 0.0;
	Sample.bFoundPaused = bFoundPausedSinceSample;
	++SampleCount;
	UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: %.0f s, %.1f game days: %.1f FPS (slowest frame %.0f ms); %.0f MB committed, %.0f MB in RAM; %d objects, %d actors; %d fish alive, %d died; %.0f coins"),
		Sample.RealSeconds, Sample.GameDays, Sample.Fps, Sample.SlowestFrameMs, Sample.CommittedMb, Sample.PhysicalMb, Sample.Objects, Sample.Actors, Sample.FishAlive, Sample.Deaths, Sample.Funds);
	SinceSample = 0.0;
	FramesSinceSample = 0;
	SlowestFrameSeconds = 0.0;
	bFoundPausedSinceSample = false;
}

void UAquariaSoakSubsystem::CheckTanks()
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	TArray<FString> Problems;
	for (const FGuid& TankId : Simulation ? Simulation->GetTankIds() : TArray<FGuid>())
	{
		const FAquariaTankState* State = Simulation->FindTank(TankId);
		if (!State)
		{
			continue;
		}
		const FAquariaSoakTankStart* Start = TankStarts.Find(TankId);
		if (!Start)
		{
			// An aquarium that appeared during the run is checked from now.
			Start = &TankStarts.Add(TankId, AquariaSoak::StartOf(*State));
		}
		AquariaSoak::CheckTank(*State, *Start, FString::Printf(TEXT("aquarium %s after %.1f game days"), *TankId.ToString(), State->SimTimeSeconds / AquariaUnits::SecondsPerDay), Problems);
	}
	TArray<FString> EconomyErrors;
	if (Simulation && !AquariaEconomy::Validate(Simulation->GetEconomy(), EconomyErrors))
	{
		for (const FString& Error : EconomyErrors)
		{
			Problems.Add(FString::Printf(TEXT("the economy: %s"), *Error));
		}
	}
	Findings.StateProblemCount += Problems.Num();
	for (const FString& Problem : Problems)
	{
		if (Findings.StateProblems.Num() < AquariaSoak::MaxListed)
		{
			Findings.StateProblems.Add(Problem);
		}
	}
}

void UAquariaSoakSubsystem::SaveAndLoad()
{
	UAquariaSaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	FAquariaSoakSave& Save = Findings.Saves.AddDefaulted_GetRef();
	Save.RealSeconds = RunSeconds;
	Save.GameDays = GetGameDays();
	if (!Saves)
	{
		Save.Problems.Add(TEXT("this world has no saves"));
		return;
	}
	double Start = FPlatformTime::Seconds();
	FAquariaSaveResult Saved;
	Save.bSaved = Saves->SaveGame(SaveSlot, Saved);
	Save.SaveMs = 1000.0 * (FPlatformTime::Seconds() - Start);
	if (!Save.bSaved)
	{
		Save.Problems.Append(Saved.Errors);
		return;
	}
	Save.Bytes = FMath::Max<int64>(IFileManager::Get().FileSize(*Saved.Path), 0);
	Start = FPlatformTime::Seconds();
	FAquariaLoadResult Loaded;
	Save.bLoaded = Saves->LoadGame(SaveSlot, Loaded);
	Save.LoadMs = 1000.0 * (FPlatformTime::Seconds() - Start);
	if (!Save.bLoaded)
	{
		Save.Problems.Append(Loaded.Errors);
	}
	// What the load noted (a save it could not read, a tank it did not know) is worth reading, once.
	for (const FString& Note : Loaded.Notes)
	{
		const FString Text = FString::Printf(TEXT("loading noted: %s"), *Note);
		if (Notes.Num() < AquariaSoak::MaxListed)
		{
			Notes.AddUnique(Text);
		}
	}
	// A load restores the saved speed; the run's own is set again.
	RunSimulation();
	UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: after %.1f game days: saved %lld bytes in %.0f ms, %s in %.0f ms"),
		Save.GameDays, Save.Bytes, Save.SaveMs, Save.bLoaded ? TEXT("loaded") : TEXT("NOT loaded"), Save.LoadMs);
}

void UAquariaSoakSubsystem::MoveView()
{
	using namespace AquariaSoakRunImpl;
	const UWorld* World = GetWorld();
	AAquariaPlayerController* Controller = World ? Cast<AAquariaPlayerController>(World->GetFirstPlayerController()) : nullptr;
	if (!Controller)
	{
		return;
	}
	if (AAquariaHUD* Hud = Cast<AAquariaHUD>(Controller->GetHUD()))
	{
		Hud->CyclePanel();
	}
	if (SampleCount % SamplesPerView == 0)
	{
		const TArray<AAquariaTankActor*> Tanks = GetTanks();
		if (!Tanks.IsEmpty())
		{
			Controller->FocusTank(Tanks[(SampleCount / SamplesPerView) % Tanks.Num()]);
		}
		if (AAquariaCameraPawn* Pawn = Cast<AAquariaCameraPawn>(Controller->GetPawn()))
		{
			Pawn->CycleView();
		}
	}
}

void UAquariaSoakSubsystem::Finish(const FString& Why)
{
	Stage = EStage::Done;
	StopListening();
	Findings.Logged = Tally ? Tally->GetKinds() : TArray<FAquariaLogTally::FKind>();
	Findings.OtherLogged = Tally ? Tally->GetOtherCount() : 0;
	Findings.TanksAsked = Options.Tanks;
	Findings.TanksInRoom = TanksInRoom;
	Findings.ExpectedGameDays = RunSeconds * Options.SimSpeed / AquariaUnits::SecondsPerDay;
	Findings.GameDaysRun = (Findings.Samples.IsEmpty() ? StartGameDays : Findings.Samples.Last().GameDays) - StartGameDays;
	Findings.TimesFoundPaused = TimesFoundPaused;
	FAquariaSoakVerdict Verdict = AquariaSoak::Evaluate(Findings, AquariaSoak::GetAllowedWarnings());
	if (!Why.IsEmpty())
	{
		Verdict.bPassed = false;
		Verdict.Failures.Insert(Why, 0);
	}
	Verdict.Notes.Append(Notes);
	for (const FString& Refusal : Keeper.GetRefusals())
	{
		Verdict.Notes.Add(FString::Printf(TEXT("the keeper was refused: %s"), *Refusal));
	}
	WriteReport(Verdict);
	const FAquariaSoakSample* Last = Findings.Samples.IsEmpty() ? nullptr : &Findings.Samples.Last();
	if (Verdict.bPassed)
	{
		UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak OK: %.0f s, from %.1f to %.1f game days, %d sample(s), %d save(s) and load(s); report in %s"),
			RunSeconds, StartGameDays, Last ? Last->GameDays : StartGameDays, Findings.Samples.Num(), Findings.Saves.Num(), *Options.OutDir);
	}
	else
	{
		for (const FString& Failure : Verdict.Failures)
		{
			UE_LOG(LogAquariaSoak, Display, TEXT("[AQUARIA] Soak: failed: %s"), *Failure);
		}
		UE_LOG(LogAquariaSoak, Error, TEXT("[AQUARIA] Soak FAILED: %d problem(s), the first: %s"), Verdict.Failures.Num(), Verdict.Failures.IsEmpty() ? TEXT("?") : *Verdict.Failures[0]);
	}
	RequestEngineExit(TEXT("AQUARIA soak finished"));
}

void UAquariaSoakSubsystem::WriteReport(const FAquariaSoakVerdict& Verdict) const
{
	using namespace AquariaSoakRunImpl;
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetBoolField(TEXT("succeeded"), Verdict.bPassed);
	Root->SetArrayField(TEXT("failures"), Strings(Verdict.Failures));
	Root->SetArrayField(TEXT("notes"), Strings(Verdict.Notes));
	Root->SetStringField(TEXT("written_utc"), FDateTime::UtcNow().ToIso8601());
	Root->SetStringField(TEXT("build"), LexToString(FApp::GetBuildConfiguration()));
	Root->SetBoolField(TEXT("editor_binary"), GIsEditor || WITH_EDITOR);

	TSharedRef<FJsonObject> Machine = MakeShared<FJsonObject>();
	Machine->SetStringField(TEXT("cpu"), FPlatformMisc::GetCPUBrand().TrimStartAndEnd());
	Machine->SetNumberField(TEXT("cores"), FPlatformMisc::NumberOfCores());
	Machine->SetNumberField(TEXT("ram_gb"), FPlatformMemory::GetConstants().TotalPhysicalGB);
	Machine->SetStringField(TEXT("gpu"), GRHIAdapterName);
	Machine->SetStringField(TEXT("gpu_driver"), GRHIAdapterUserDriverVersion);
	Machine->SetStringField(TEXT("rhi"), FApp::GetGraphicsRHI());
	Root->SetObjectField(TEXT("machine"), Machine);

	TSharedRef<FJsonObject> Asked = MakeShared<FJsonObject>();
	Asked->SetNumberField(TEXT("minutes"), Options.Minutes);
	Asked->SetNumberField(TEXT("aquariums"), Options.Tanks);
	Asked->SetNumberField(TEXT("simulation_speed"), Options.SimSpeed);
	Asked->SetNumberField(TEXT("sample_seconds"), Options.SampleSeconds);
	Asked->SetNumberField(TEXT("save_days"), Options.SaveDays);
	Asked->SetBoolField(TEXT("care"), Options.bCare);
	Root->SetObjectField(TEXT("options"), Asked);
	Root->SetNumberField(TEXT("aquariums"), TanksInRoom);
	Root->SetNumberField(TEXT("run_seconds"), RunSeconds);
	Root->SetNumberField(TEXT("start_game_day"), StartGameDays);
	Root->SetNumberField(TEXT("end_game_day"), Findings.Samples.IsEmpty() ? StartGameDays : Findings.Samples.Last().GameDays);
	Root->SetNumberField(TEXT("expected_game_days"), Findings.ExpectedGameDays);
	Root->SetNumberField(TEXT("times_found_paused"), Findings.TimesFoundPaused);

	const FAquariaSoakKeeper::FCounts& Counts = Keeper.GetCounts();
	TSharedRef<FJsonObject> Care = MakeShared<FJsonObject>();
	Care->SetNumberField(TEXT("feedings"), Counts.Feedings);
	Care->SetNumberField(TEXT("dead_fish_removed"), Counts.DeadRemoved);
	Care->SetNumberField(TEXT("water_changes"), Counts.WaterChanges);
	Care->SetNumberField(TEXT("media_rinsed"), Counts.MediaRinsed);
	Care->SetNumberField(TEXT("media_replaced"), Counts.MediaReplaced);
	Care->SetNumberField(TEXT("plants_trimmed"), Counts.PlantsTrimmed);
	Care->SetNumberField(TEXT("glass_scrubs"), Counts.GlassScrubs);
	Care->SetNumberField(TEXT("services"), Counts.Services);
	Care->SetNumberField(TEXT("feeder_refills"), Counts.Refills);
	Care->SetNumberField(TEXT("buffer_doses"), Counts.BufferDoses);
	Care->SetNumberField(TEXT("installed"), Counts.Installed);
	Care->SetNumberField(TEXT("fish_bought"), Counts.FishBought);
	Care->SetNumberField(TEXT("stockings"), Counts.Stockings);
	Care->SetNumberField(TEXT("not_affordable"), Counts.Unaffordable);
	Care->SetNumberField(TEXT("failed"), Counts.Failed);
	Root->SetObjectField(TEXT("care"), Care);
	TSharedRef<FJsonObject> Deaths = MakeShared<FJsonObject>();
	for (const TPair<FString, int32>& Pair : Keeper.GetDeaths())
	{
		Deaths->SetNumberField(Pair.Key, Pair.Value);
	}
	Root->SetObjectField(TEXT("deaths_by_cause"), Deaths);

	TArray<TSharedPtr<FJsonValue>> SampleValues;
	for (const FAquariaSoakSample& Sample : Findings.Samples)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("real_seconds"), Sample.RealSeconds);
		Json->SetNumberField(TEXT("game_days"), Sample.GameDays);
		Json->SetNumberField(TEXT("fps"), Sample.Fps);
		Json->SetNumberField(TEXT("slowest_frame_ms"), Sample.SlowestFrameMs);
		Json->SetNumberField(TEXT("committed_mb"), Sample.CommittedMb);
		Json->SetNumberField(TEXT("physical_mb"), Sample.PhysicalMb);
		Json->SetNumberField(TEXT("objects"), Sample.Objects);
		Json->SetNumberField(TEXT("actors"), Sample.Actors);
		Json->SetNumberField(TEXT("fish_alive"), Sample.FishAlive);
		Json->SetNumberField(TEXT("deaths"), Sample.Deaths);
		Json->SetNumberField(TEXT("funds"), Sample.Funds);
		Json->SetBoolField(TEXT("found_paused"), Sample.bFoundPaused);
		SampleValues.Add(MakeShared<FJsonValueObject>(Json));
	}
	Root->SetArrayField(TEXT("samples"), SampleValues);

	TArray<TSharedPtr<FJsonValue>> SaveValues;
	for (const FAquariaSoakSave& Save : Findings.Saves)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("real_seconds"), Save.RealSeconds);
		Json->SetNumberField(TEXT("game_days"), Save.GameDays);
		Json->SetBoolField(TEXT("saved"), Save.bSaved);
		Json->SetBoolField(TEXT("loaded"), Save.bLoaded);
		Json->SetNumberField(TEXT("bytes"), static_cast<double>(Save.Bytes));
		Json->SetNumberField(TEXT("save_ms"), Save.SaveMs);
		Json->SetNumberField(TEXT("load_ms"), Save.LoadMs);
		Json->SetArrayField(TEXT("problems"), Strings(Save.Problems));
		SaveValues.Add(MakeShared<FJsonValueObject>(Json));
	}
	Root->SetArrayField(TEXT("saves"), SaveValues);

	TArray<TSharedPtr<FJsonValue>> LoggedValues;
	for (const FAquariaLogTally::FKind& Kind : Findings.Logged)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("category"), Kind.Category.ToString());
		Json->SetStringField(TEXT("severity"), ToString(Kind.Verbosity));
		Json->SetNumberField(TEXT("count"), Kind.Count);
		Json->SetStringField(TEXT("example"), Kind.Example);
		const FAquariaSoakAllowance* Allowance = AquariaSoak::FindAllowance(Kind, AquariaSoak::GetAllowedWarnings());
		Json->SetStringField(TEXT("allowed_because"), Allowance ? Allowance->Reason : TEXT(""));
		LoggedValues.Add(MakeShared<FJsonValueObject>(Json));
	}
	Root->SetArrayField(TEXT("logged"), LoggedValues);
	Root->SetNumberField(TEXT("logged_other"), Findings.OtherLogged);
	Root->SetNumberField(TEXT("state_problem_count"), Findings.StateProblemCount);
	Root->SetArrayField(TEXT("state_problems"), Strings(Findings.StateProblems));

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	const FString Path = FPaths::Combine(Options.OutDir, TEXT("report.json"));
	IFileManager::Get().MakeDirectory(*Options.OutDir, /*Tree*/ true);
	if (!FFileHelper::SaveStringToFile(Text, *Path))
	{
		UE_LOG(LogAquariaSoak, Error, TEXT("[AQUARIA] Soak: could not write %s"), *Path);
	}
}
