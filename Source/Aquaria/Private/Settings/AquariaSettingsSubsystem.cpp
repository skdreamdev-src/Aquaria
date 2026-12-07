#include "Settings/AquariaSettingsSubsystem.h"

#include "Aquaria.h"
#include "Diagnostics/AquariaCaptureSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Settings/AquariaGraphics.h"

void UAquariaSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
	ApplyGraphics();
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
	// Written beside it, then moved over it, so a write cut short never leaves half a settings.json.
	// The move deletes the old file before moving the new one in: if it fails after that, the .tmp
	// is all that holds the settings and is kept for Load. No retries: a file held by another
	// program must not stall the game.
	const bool bSaved = FFileHelper::SaveStringToFile(AquariaSettings::ToJson(Settings), *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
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
	Settings = Sanitized;
	Write();
	ApplyGraphics();
	OnSettingsChanged.Broadcast(Settings);
	return true;
}

bool UAquariaSettingsSubsystem::StepSetting(EAquariaSetting Setting, int32 Direction)
{
	FAquariaSettings New = Settings;
	return AquariaSettings::Step(New, Setting, Direction) && SetSettings(New);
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
	Load();
	if (Settings != Before)
	{
		ApplyGraphics();
		OnSettingsChanged.Broadcast(Settings);
	}
}
