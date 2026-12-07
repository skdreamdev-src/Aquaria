#include "Settings/AquariaSettingsSubsystem.h"

#include "Aquaria.h"
#include "Diagnostics/AquariaCaptureSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Settings/AquariaGraphics.h"
#include "UnrealClient.h"

void UAquariaSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
	ApplyGraphics();
	// The engine opens the game's window after the game instance starts, from its own user
	// settings: the display applies once the window exists.
	if (AppliesGraphics())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		if (GameInstance && GameInstance->GetGameViewportClient())
		{
			HandleViewportCreated();
		}
		else
		{
			ViewportCreatedHandle = UGameViewportClient::OnViewportCreated().AddUObject(this, &UAquariaSettingsSubsystem::HandleViewportCreated);
		}
	}
}

void UAquariaSettingsSubsystem::Deinitialize()
{
	StopDisplayTicker();
	if (ViewportCreatedHandle.IsValid())
	{
		UGameViewportClient::OnViewportCreated().Remove(ViewportCreatedHandle);
		ViewportCreatedHandle.Reset();
	}
	if (UGameViewportClient* Viewport = BoundViewport.Get())
	{
		Viewport->OnToggleFullscreen().Remove(ToggleFullscreenHandle);
	}
	BoundViewport.Reset();
	ToggleFullscreenHandle.Reset();
	Super::Deinitialize();
}

void UAquariaSettingsSubsystem::HandleViewportCreated()
{
	const UGameInstance* GameInstance = GetGameInstance();
	UGameViewportClient* Viewport = GameInstance ? GameInstance->GetGameViewportClient() : nullptr;
	if (!Viewport)
	{
		// Another game instance's viewport: this one's is still to come.
		return;
	}
	if (ViewportCreatedHandle.IsValid())
	{
		UGameViewportClient::OnViewportCreated().Remove(ViewportCreatedHandle);
		ViewportCreatedHandle.Reset();
	}
	BoundViewport = Viewport;
	ToggleFullscreenHandle = Viewport->OnToggleFullscreen().AddUObject(this, &UAquariaSettingsSubsystem::HandleToggleFullscreen);
	Screen = AquariaDisplay::QueryScreen();
	bWindowReady = true;
	UE_LOG(LogAquaria, Log, TEXT("Display: the screen is %s, %d resolutions listed."), *AquariaDisplay::FormatSize(Screen.Desktop).ToString(), Screen.Modes.Num());
	ApplyDisplay(AquariaDisplay::EApply::Start);
}

void UAquariaSettingsSubsystem::HandleToggleFullscreen(bool bFullscreen)
{
	const TOptional<FAquariaDisplayPlan> Engine = AquariaDisplay::GetEngineDisplay();
	if (!Engine.IsSet() || !AppliesDisplay())
	{
		return;
	}
	// The player switched on purpose, and the engine has kept it: so do the settings. A switch to
	// Fullscreen goes to the screen's own resolution, as the engine's does: a resolution chosen for
	// a window is not tried in Fullscreen without asking. Borderless is the screen's own anyway, and
	// a window keeps its size (the engine picks one of its own), which always fits: the resolution
	// stays for the next switch back.
	StopDisplayTicker();
	DisplayConfirm.Clear();
	const FAquariaSettings Before = Settings;
	Settings.WindowMode = Engine->Mode;
	if (Engine->Mode == EAquariaWindowMode::Fullscreen)
	{
		Settings.Resolution = FIntPoint::ZeroValue;
	}
	ApplyDisplay(AquariaDisplay::EApply::Try);
	if (!DisplayHooks.IsSet())
	{
		AquariaDisplay::KeepInEngine(AquariaDisplay::Resolve(Settings, GetScreen()));
	}
	Write();
	UE_LOG(LogAquaria, Log, TEXT("Display: switched with Alt+Enter or F11 to %s, kept."), *AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings, GetScreen())).ToString());
	if (Settings != Before)
	{
		OnSettingsChanged.Broadcast(Settings);
	}
}

bool UAquariaSettingsSubsystem::AppliesDisplay() const
{
	return DisplayHooks.IsSet() || AppliesGraphics();
}

const FAquariaScreen& UAquariaSettingsSubsystem::GetScreen() const
{
	return DisplayHooks.IsSet() ? DisplayHooks->Screen : Screen;
}

double UAquariaSettingsSubsystem::GetNowSeconds() const
{
	return DisplayHooks.IsSet() && DisplayHooks->Now ? DisplayHooks->Now() : FPlatformTime::Seconds();
}

int32 UAquariaSettingsSubsystem::GetDisplaySecondsLeft() const
{
	return DisplayConfirm.GetSecondsLeft(GetNowSeconds());
}

FAquariaDisplayPlan UAquariaSettingsSubsystem::GetKeptDisplay() const
{
	return AquariaDisplay::Resolve(DisplayConfirm.IsPending() ? DisplayConfirm.GetKept() : Settings, GetScreen());
}

void UAquariaSettingsSubsystem::ApplyDisplay(AquariaDisplay::EApply How)
{
	// In a game, only once the window exists (HandleViewportCreated); in a test, through its hooks.
	if (!AppliesDisplay() || (!DisplayHooks.IsSet() && !bWindowReady))
	{
		return;
	}
	const FAquariaDisplayPlan Plan = AquariaDisplay::Resolve(Settings, GetScreen());
	if (How == AquariaDisplay::EApply::Try && AppliedDisplay.IsSet() && AppliedDisplay.GetValue() == Plan)
	{
		return;
	}
	bool bApplied = true;
	if (DisplayHooks.IsSet())
	{
		if (DisplayHooks->Apply)
		{
			DisplayHooks->Apply(Plan, How);
		}
	}
	else
	{
		// Not at a start whose window the command line sets: the window is not the plan's then.
		bApplied = AquariaDisplay::Apply(Plan, How);
	}
	if (bApplied)
	{
		AppliedDisplay = Plan;
	}
	else
	{
		AppliedDisplay.Reset();
	}
}

bool UAquariaSettingsSubsystem::KeepDisplay()
{
	if (!DisplayConfirm.IsPending())
	{
		return false;
	}
	StopDisplayTicker();
	DisplayConfirm.Clear();
	if (!DisplayHooks.IsSet())
	{
		AquariaDisplay::KeepInEngine(AquariaDisplay::Resolve(Settings, GetScreen()));
	}
	Write();
	UE_LOG(LogAquaria, Log, TEXT("Display: %s kept."), *AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings, GetScreen())).ToString());
	// The settings are the same; the panel's question goes.
	OnSettingsChanged.Broadcast(Settings);
	return true;
}

bool UAquariaSettingsSubsystem::RevertDisplay()
{
	if (!DisplayConfirm.IsPending())
	{
		return false;
	}
	StopDisplayTicker();
	AquariaDisplay::CopyDisplay(DisplayConfirm.GetKept(), Settings);
	DisplayConfirm.Clear();
	Write();
	ApplyDisplay(AquariaDisplay::EApply::Try);
	UE_LOG(LogAquaria, Log, TEXT("Display: back to %s."), *AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings, GetScreen())).ToString());
	OnSettingsChanged.Broadcast(Settings);
	return true;
}

bool UAquariaSettingsSubsystem::CheckDisplayConfirm()
{
	if (!DisplayConfirm.HasExpired(GetNowSeconds()))
	{
		return false;
	}
	const FAquariaDisplayPlan Kept = GetKeptDisplay();
	UE_LOG(LogAquaria, Log, TEXT("Display: not kept within %.0f s."), AquariaDisplay::ConfirmSeconds);
	RevertDisplay();
	OnDisplayReverted.Broadcast(Kept);
	return true;
}

bool UAquariaSettingsSubsystem::TickDisplayConfirm(float DeltaSeconds)
{
	CheckDisplayConfirm();
	if (!DisplayConfirm.IsPending())
	{
		DisplayTicker.Reset();
		return false;
	}
	return true;
}

void UAquariaSettingsSubsystem::StopDisplayTicker()
{
	if (DisplayTicker.IsValid())
	{
		FTSTicker::RemoveTicker(DisplayTicker);
		DisplayTicker.Reset();
	}
}

void UAquariaSettingsSubsystem::SetDisplayTestHooks(const TOptional<FAquariaDisplayTestHooks>& Hooks)
{
	StopDisplayTicker();
	DisplayConfirm.Clear();
	DisplayHooks = Hooks;
	AppliedDisplay.Reset();
}

bool UAquariaSettingsSubsystem::AppliesGraphics()
{
	return !GIsEditor && !IsRunningCommandlet() && !GIsAutomationTesting && !UAquariaCaptureSubsystem::IsRequested();
}

void UAquariaSettingsSubsystem::ApplyGraphics()
{
	if (!AppliesGraphics())
	{
		return;
	}
	const FAquariaGraphicsPlan Plan = AquariaGraphics::Resolve(Settings, AquariaGraphics::IsIntegratedGpu());
	if (!AppliedGraphics.IsSet() || AppliedGraphics.GetValue() != Plan)
	{
		AquariaGraphics::Apply(Plan);
		AppliedGraphics = Plan;
	}
}

UAquariaSettingsSubsystem* UAquariaSettingsSubsystem::Find(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UAquariaSettingsSubsystem>() : nullptr;
}

FString UAquariaSettingsSubsystem::GetDirectory() const
{
	return DirectoryOverride.IsEmpty() ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Settings")) : DirectoryOverride;
}

FString UAquariaSettingsSubsystem::GetFilePath() const
{
	return FPaths::Combine(GetDirectory(), TEXT("settings.json"));
}

FString UAquariaSettingsSubsystem::GetTemporaryPath() const
{
	return GetFilePath() + TEXT(".tmp");
}

bool UAquariaSettingsSubsystem::UsesFile() const
{
	// Tests must neither see nor change the player's settings, whenever the subsystem was made.
	return !DirectoryOverride.IsEmpty() || !GIsAutomationTesting;
}

void UAquariaSettingsSubsystem::Load()
{
	Settings = FAquariaSettings();
	LoadNotes.Reset();
	if (!UsesFile())
	{
		return;
	}
	FString Path = GetFilePath();
	if (!IFileManager::Get().FileExists(*Path))
	{
		// A write whose move failed after the old file was deleted leaves only the .tmp, complete.
		const FString Temporary = GetTemporaryPath();
		if (!IFileManager::Get().FileExists(*Temporary))
		{
			return;
		}
		UE_LOG(LogAquaria, Log, TEXT("Settings: %s is missing; reading %s, left by an interrupted write."), *Path, *Temporary);
		Path = Temporary;
	}
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		LoadNotes.Add(TEXT("The settings file could not be read: the default settings are used."));
	}
	else if (AquariaSettings::FromJson(Json, Settings, LoadNotes))
	{
		for (const FString& Note : LoadNotes)
		{
			UE_LOG(LogAquaria, Log, TEXT("Settings (%s): %s"), *Path, *Note);
		}
		return;
	}
	// Left as it is: it is written over only when the player changes a setting.
	for (const FString& Note : LoadNotes)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Settings (%s): %s"), *Path, *Note);
	}
}

bool UAquariaSettingsSubsystem::Write()
{
	if (!UsesFile())
	{
		return true;
	}
	IFileManager& Files = IFileManager::Get();
	const FString Path = GetFilePath();
	const FString Temporary = GetTemporaryPath();
	// A display change not yet kept is not written: a game closed meanwhile starts with the last
	// display kept, which is known to show.
	FAquariaSettings ToWrite = Settings;
	if (DisplayConfirm.IsPending())
	{
		AquariaDisplay::CopyDisplay(DisplayConfirm.GetKept(), ToWrite);
	}
	// Written beside it, then moved over it, so a write cut short never leaves half a settings.json.
	// The move deletes the old file before moving the new one in: if it fails after that, the .tmp
	// is all that holds the settings and is kept for Load. No retries: a file held by another
	// program must not stall the game.
	const bool bSaved = FFileHelper::SaveStringToFile(AquariaSettings::ToJson(ToWrite), *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	const bool bMoved = bSaved && Files.Move(*Path, *Temporary, /*Replace*/ true, /*EvenIfReadOnly*/ true, /*Attributes*/ false, /*bDoNotRetryOrError*/ true);
	bLastWriteFailed = !bMoved;
	if (bLastWriteFailed)
	{
		if (!bSaved || Files.FileExists(*Path))
		{
			Files.Delete(*Temporary, false, true, true);
		}
		UE_LOG(LogAquaria, Warning, TEXT("Settings: could not write %s; the settings apply for this session only."), *Path);
		return false;
	}
	// The file now holds these settings: what the last read found wrong with it no longer applies.
	LoadNotes.Reset();
	return true;
}

bool UAquariaSettingsSubsystem::SetSettings(const FAquariaSettings& New)
{
	FAquariaSettings Sanitized = New;
	AquariaSettings::Sanitize(Sanitized);
	if (Sanitized == Settings)
	{
		return false;
	}
	const FAquariaSettings Before = Settings;
	Settings = Sanitized;
	// A display that comes out different waits to be kept; back at the one kept, nothing waits.
	const FAquariaScreen& OnScreen = GetScreen();
	if (AppliesDisplay() && AquariaDisplay::Resolve(Before, OnScreen) != AquariaDisplay::Resolve(Settings, OnScreen))
	{
		DisplayConfirm.Start(Before, GetNowSeconds());
		if (AquariaDisplay::Resolve(DisplayConfirm.GetKept(), OnScreen) == AquariaDisplay::Resolve(Settings, OnScreen))
		{
			StopDisplayTicker();
			DisplayConfirm.Clear();
		}
		else if (!DisplayTicker.IsValid())
		{
			DisplayTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UAquariaSettingsSubsystem::TickDisplayConfirm), 0.25f);
		}
	}
	Write();
	ApplyGraphics();
	ApplyDisplay(AquariaDisplay::EApply::Try);
	OnSettingsChanged.Broadcast(Settings);
	return true;
}

bool UAquariaSettingsSubsystem::StepSetting(EAquariaSetting Setting, int32 Direction)
{
	FAquariaSettings New = Settings;
	return AquariaSettings::Step(New, Setting, Direction, GetScreen()) && SetSettings(New);
}

bool UAquariaSettingsSubsystem::ResetToDefaults()
{
	return SetSettings(FAquariaSettings());
}

void UAquariaSettingsSubsystem::SetDirectoryOverride(const FString& Directory)
{
	const FAquariaSettings Before = Settings;
	DirectoryOverride = Directory;
	bLastWriteFailed = false;
	// Another file's settings are its own: a display change waiting to be kept ends with the old file.
	StopDisplayTicker();
	DisplayConfirm.Clear();
	Load();
	if (Settings != Before)
	{
		ApplyGraphics();
		ApplyDisplay(AquariaDisplay::EApply::Try);
		OnSettingsChanged.Broadcast(Settings);
	}
}

#if !UE_BUILD_SHIPPING
namespace AquariaSettingsSubsystemImpl
{
	void LogDisplayStatus(const UAquariaSettingsSubsystem& Subsystem)
	{
		const FAquariaSettings& Settings = Subsystem.GetSettings();
		const FAquariaScreen& Screen = Subsystem.GetScreen();
		const TOptional<FAquariaDisplayPlan> Engine = AquariaDisplay::GetEngineDisplay();
		const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		auto Join = [](const TArray<FIntPoint>& Sizes)
		{
			TArray<FString> Parts;
			for (const FIntPoint Size : Sizes)
			{
				Parts.Add(AquariaDisplay::ToText(Size));
			}
			return FString::Join(Parts, TEXT(" "));
		};
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] Display status: settings %s (resolution %s); %s; engine %s; viewport %s; screen %s, %d listed; fullscreen choices: %s; windowed choices: %s"),
			*AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings, Screen)).ToString(), *AquariaDisplay::ToText(Settings.Resolution),
			Subsystem.IsDisplayPending() ? *FString::Printf(TEXT("waiting %d s to be kept, else back to %s"), Subsystem.GetDisplaySecondsLeft(), *AquariaDisplay::Describe(Subsystem.GetKeptDisplay()).ToString())
				: TEXT("kept"),
			Engine.IsSet() ? *AquariaDisplay::Describe(Engine.GetValue()).ToString() : TEXT("none"),
			Viewport ? *FString::Printf(TEXT("%dx%d"), Viewport->GetSizeXY().X, Viewport->GetSizeXY().Y) : TEXT("none"),
			*AquariaDisplay::ToText(Screen.Desktop), Screen.Modes.Num(),
			*Join(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, Screen)), *Join(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Screen)));
	}

	/**
	 * Aquaria.Display (development builds): the display settings from the console, to check them in
	 * a game (M31). No argument (or status) logs them; keep and revert answer a waiting change;
	 * borderless, fullscreen or windowed, with WIDTHxHEIGHT or largest, changes them as the
	 * Settings panel does (it then waits to be kept).
	 */
	void DisplayCommand(const TArray<FString>& Args, UWorld* World)
	{
		UAquariaSettingsSubsystem* Subsystem = UAquariaSettingsSubsystem::Find(World);
		if (!Subsystem)
		{
			UE_LOG(LogAquaria, Warning, TEXT("Aquaria.Display: this world has no game instance to keep settings."));
			return;
		}
		// Each action runs before it is logged: a log line's arguments are not evaluated when its
		// category is quiet, or in a build without logging.
		const FString Command = Args.IsEmpty() ? FString(TEXT("status")) : Args[0].ToLower();
		if (Command == TEXT("keep"))
		{
			const bool bKept = Subsystem->KeepDisplay();
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] Display keep: %s"), bKept ? TEXT("kept") : TEXT("nothing waits"));
		}
		else if (Command == TEXT("revert"))
		{
			const bool bWentBack = Subsystem->RevertDisplay();
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] Display revert: %s"), bWentBack ? TEXT("went back") : TEXT("nothing waits"));
		}
		else if (Command != TEXT("status"))
		{
			FAquariaSettings New = Subsystem->GetSettings();
			const TMap<FString, EAquariaWindowMode> Modes = {
				{ TEXT("borderless"), EAquariaWindowMode::Borderless }, { TEXT("fullscreen"), EAquariaWindowMode::Fullscreen }, { TEXT("windowed"), EAquariaWindowMode::Windowed } };
			const EAquariaWindowMode* Mode = Modes.Find(Command);
			FIntPoint Resolution = New.Resolution;
			if (!Mode || (Args.Num() > 1 && !AquariaDisplay::ParseText(Args[1], Resolution)))
			{
				UE_LOG(LogAquaria, Warning, TEXT("Aquaria.Display: use status, keep, revert, or borderless, fullscreen or windowed with WIDTHxHEIGHT or largest."));
				return;
			}
			New.WindowMode = *Mode;
			New.Resolution = Resolution;
			const bool bChanged = Subsystem->SetSettings(New);
			UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] Display set %s %s: %s"), *Command, *AquariaDisplay::ToText(Resolution), bChanged ? TEXT("changed") : TEXT("unchanged"));
		}
		LogDisplayStatus(*Subsystem);
	}

	FAutoConsoleCommandWithWorldAndArgs DisplayCommandRegistration(TEXT("Aquaria.Display"),
		TEXT("The display settings (development builds): no argument or status logs them; keep, revert; borderless|fullscreen|windowed [WIDTHxHEIGHT|largest] changes them."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DisplayCommand));
}
#endif // !UE_BUILD_SHIPPING
