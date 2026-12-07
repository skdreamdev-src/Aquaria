#include "Save/AquariaSaveSubsystem.h"

#include "Aquaria.h"
#include "Engine/World.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Save/AquariaSaveCodec.h"
#include "Save/AquariaSaveStorage.h"
#include "Simulation/AquariaSimulationSubsystem.h"

const FString UAquariaSaveSubsystem::QuickSlot = TEXT("quick");

bool UAquariaSaveSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return UAquariaSimulationSubsystem::SupportsWorldType(WorldType);
}

UAquariaSimulationSubsystem* UAquariaSaveSubsystem::GetSimulation() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

FString UAquariaSaveSubsystem::GetDirectory() const
{
	return DirectoryOverride.IsEmpty() ? FAquariaSaveStorage::GetDefaultDirectory() : DirectoryOverride;
}

bool UAquariaSaveSubsystem::HasSave(const FString& Slot) const
{
	const FAquariaSaveStorage Storage(GetDirectory());
	return Storage.HasMain(Slot) || Storage.HasBackup(Slot);
}

bool UAquariaSaveSubsystem::SaveGame(const FString& Slot, FAquariaSaveResult& OutResult)
{
	OutResult = FAquariaSaveResult();
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation)
	{
		OutResult.Errors.Add(TEXT("This world has no simulation to save."));
		return false;
	}

	FAquariaSaveData Data = Simulation->CaptureSaveData();
	// The tanks bought for the room (M23): a load spawns them again from their formats.
	if (const UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr)
	{
		Data.BoughtTanks = Room->GetBoughtTanks();
	}
	if (Data.Tanks.IsEmpty())
	{
		// An empty save would push the last real save into the backup, and a second one would
		// lose it.
		OutResult.Errors.Add(TEXT("There is no running aquarium to save (a tank whose setup has problems does not run). The previous save is unchanged."));
		UE_LOG(LogAquaria, Warning, TEXT("Save to slot %s refused: no tank is running."), *Slot);
		return false;
	}
	const FString Text = AquariaSaveCodec::ToJsonString(Data);

	// Never write a save the game could not load again: check it the way a load would.
	const FAquariaSaveMigrator Migrator = FAquariaSaveMigrator::MakeDefault();
	{
		FAquariaSaveData Check;
		TArray<FString> Notes;
		if (!AquariaSaveCodec::FromJsonString(Text, Migrator, Check, Notes, OutResult.Errors))
		{
			OutResult.Errors.Insert(TEXT("The simulation state is not valid, so it was not saved (the previous save is unchanged):"), 0);
			UE_LOG(LogAquaria, Error, TEXT("Save to slot %s refused:\n  %s"), *Slot, *FString::Join(OutResult.Errors, TEXT("\n  ")));
			return false;
		}
	}

	const FAquariaSaveStorage Storage(GetDirectory());
	auto Classify = [&Migrator](const FString& Previous) { return AquariaSaveCodec::Classify(Previous, Migrator); };
	if (!Storage.Write(Slot, Text, Classify, OutResult.Errors))
	{
		UE_LOG(LogAquaria, Error, TEXT("Save to slot %s failed:\n  %s"), *Slot, *FString::Join(OutResult.Errors, TEXT("\n  ")));
		return false;
	}
	OutResult.bSaved = true;
	SessionSlots.Add(Slot);
	OutResult.Path = Storage.GetSlotPath(Slot);
	OutResult.Summary = AquariaSaveCodec::Summarize(Data, Slot, false);
	UE_LOG(LogAquaria, Log, TEXT("Saved %d tank(s) to %s."), Data.Tanks.Num(), *OutResult.Path);
	OnSlotWritten.Broadcast(Slot, OutResult.Summary);
	return true;
}

bool UAquariaSaveSubsystem::SetAside(const FString& Slot, TArray<FString>& OutPaths, TArray<FString>& OutErrors)
{
	const FAquariaSaveStorage Storage(GetDirectory());
	if (!Storage.SetAside(Slot, OutPaths, OutErrors))
	{
		UE_LOG(LogAquaria, Warning, TEXT("Could not set slot %s aside:\n  %s"), *Slot, *FString::Join(OutErrors, TEXT("\n  ")));
		return false;
	}
	SessionSlots.Remove(Slot);
	for (const FString& Path : OutPaths)
	{
		UE_LOG(LogAquaria, Log, TEXT("Set slot %s aside as %s."), *Slot, *Path);
	}
	return true;
}

bool UAquariaSaveSubsystem::ReadSave(const FString& Slot, FAquariaSaveData& OutData, bool& bOutFromBackup, EAquariaSaveFileState& OutLatestState, TArray<FString>& OutNotes, TArray<FString>& OutErrors) const
{
	bOutFromBackup = false;
	OutLatestState = EAquariaSaveFileState::Usable;
	const FAquariaSaveStorage Storage(GetDirectory());
	const FAquariaSaveMigrator Migrator = FAquariaSaveMigrator::MakeDefault();

	TArray<FString> MainErrors;
	FString Text;
	if (Storage.Read(Slot, false, Text, MainErrors))
	{
		TArray<FString> Notes;
		if (AquariaSaveCodec::FromJsonString(Text, Migrator, OutData, Notes, MainErrors))
		{
			OutNotes.Append(Notes);
			return true;
		}
		OutLatestState = AquariaSaveCodec::Classify(Text, Migrator);
	}
	else
	{
		OutLatestState = EAquariaSaveFileState::Damaged;
	}
	if (!Storage.HasBackup(Slot))
	{
		OutErrors.Append(MainErrors);
		return false;
	}

	TArray<FString> BackupErrors;
	FString BackupText;
	TArray<FString> BackupNotes;
	if (Storage.Read(Slot, true, BackupText, BackupErrors) && AquariaSaveCodec::FromJsonString(BackupText, Migrator, OutData, BackupNotes, BackupErrors))
	{
		bOutFromBackup = true;
		OutNotes.Add(OutLatestState == EAquariaSaveFileState::FromNewerGame
			? TEXT("The latest save was made by a newer version of the game, so the backup (the save before it) was loaded:")
			: TEXT("The latest save could not be used, so the backup (the save before it) was loaded:"));
		for (const FString& Error : MainErrors)
		{
			OutNotes.Add(TEXT("  ") + Error);
		}
		OutNotes.Append(BackupNotes);
		return true;
	}
	OutErrors.Add(TEXT("The latest save could not be used:"));
	for (const FString& Error : MainErrors)
	{
		OutErrors.Add(TEXT("  ") + Error);
	}
	OutErrors.Add(TEXT("Nor could its backup:"));
	for (const FString& Error : BackupErrors)
	{
		OutErrors.Add(TEXT("  ") + Error);
	}
	return false;
}

bool UAquariaSaveSubsystem::PeekSave(const FString& Slot, FAquariaSaveSummary& OutSummary, TArray<FString>& OutErrors) const
{
	FAquariaSaveData Data;
	bool bFromBackup = false;
	EAquariaSaveFileState LatestState = EAquariaSaveFileState::Usable;
	TArray<FString> Notes;
	if (!ReadSave(Slot, Data, bFromBackup, LatestState, Notes, OutErrors))
	{
		OutSummary = FAquariaSaveSummary();
		OutSummary.Slot = Slot;
		OutSummary.LatestState = LatestState;
		return false;
	}
	OutSummary = AquariaSaveCodec::Summarize(Data, Slot, bFromBackup, LatestState);
	return true;
}

bool UAquariaSaveSubsystem::LoadGame(const FString& Slot, FAquariaLoadResult& OutResult)
{
	OutResult = FAquariaLoadResult();
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation)
	{
		OutResult.Errors.Add(TEXT("This world has no simulation to load into."));
		return false;
	}

	FAquariaSaveData Data;
	EAquariaSaveFileState LatestState = EAquariaSaveFileState::Usable;
	if (!ReadSave(Slot, Data, OutResult.bFromBackup, LatestState, OutResult.Notes, OutResult.Errors))
	{
		OutResult.Summary.Slot = Slot;
		OutResult.Summary.LatestState = LatestState;
		UE_LOG(LogAquaria, Warning, TEXT("Load of slot %s failed:\n  %s"), *Slot, *FString::Join(OutResult.Errors, TEXT("\n  ")));
		return false;
	}

	const UWorld* World = GetWorld();
	const FString MapName = World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
	if (!Data.MapName.IsEmpty() && !MapName.IsEmpty() && Data.MapName != MapName)
	{
		OutResult.Notes.Add(FString::Printf(TEXT("The save was made in %s; this is %s. Tanks are matched by their ids."), *Data.MapName, *MapName));
	}

	// The room must be able to set up the save's bought tanks (M23) before anything changes.
	UAquariaRoomSubsystem* Room = World ? World->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
	if (Room && !Room->CheckLoad(Data, OutResult.Errors))
	{
		OutResult.Errors.Insert(TEXT("The save's room cannot be set up here, so nothing was loaded:"), 0);
		UE_LOG(LogAquaria, Warning, TEXT("Load of slot %s refused:\n  %s"), *Slot, *FString::Join(OutResult.Errors, TEXT("\n  ")));
		return false;
	}
	if (!Room && !Data.BoughtTanks.IsEmpty())
	{
		OutResult.Errors.Add(TEXT("The save holds tanks bought for the room, and this world has no room to set them up in."));
		return false;
	}

	if (!Simulation->ApplySaveData(Data, OutResult.Report))
	{
		OutResult.Errors.Append(OutResult.Report.Errors);
		return false;
	}
	OutResult.Notes.Append(OutResult.Report.Notes);
	// Then the room holds the save's tanks: those bought after it go, its own come back.
	if (Room)
	{
		Room->ApplyLoad(Data, OutResult.Notes);
	}
	// The other tanks the save and the world do not share. The room's notes tell of its bought
	// tanks: one it set up is not waiting for a tank, and one it took away kept nothing.
	for (const FGuid& TankId : OutResult.Report.AddedTanks)
	{
		if (!Room || !Room->FindBoughtTank(TankId))
		{
			OutResult.Notes.Add(FString::Printf(TEXT("Tank %s from the save has no tank in this world; its state is kept, and simulated, for when one uses it."), *TankId.ToString()));
		}
	}
	for (const FGuid& TankId : OutResult.Report.KeptTanks)
	{
		if (Simulation->FindTank(TankId))
		{
			OutResult.Notes.Add(FString::Printf(TEXT("Tank %s is not in the save; it keeps its current state."), *TankId.ToString()));
		}
	}
	OutResult.bLoaded = true;
	SessionSlots.Add(Slot);
	OutResult.Summary = AquariaSaveCodec::Summarize(Data, Slot, OutResult.bFromBackup, LatestState);
	for (const FString& Note : OutResult.Notes)
	{
		UE_LOG(LogAquaria, Log, TEXT("Load of slot %s: %s"), *Slot, *Note);
	}
	if (OutResult.bFromBackup)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Slot %s: the latest save could not be used; its backup was loaded."), *Slot);
	}
	OnSlotLoaded.Broadcast(Slot, OutResult.Summary);
	return true;
}
