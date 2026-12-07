#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Save/AquariaSaveData.h"
#include "AquariaSaveSubsystem.generated.h"

class UAquariaSimulationSubsystem;

/** The outcome of saving. */
struct AQUARIA_API FAquariaSaveResult
{
	bool bSaved = false;
	/** The file written. */
	FString Path;
	FAquariaSaveSummary Summary;
	TArray<FString> Errors;
};

/** The outcome of loading. */
struct AQUARIA_API FAquariaLoadResult
{
	bool bLoaded = false;
	/** True when the latest save could not be read and its backup was loaded instead. */
	bool bFromBackup = false;
	FAquariaSaveSummary Summary;
	FAquariaLoadReport Report;
	/** Migrations run, the problems of a latest save that was skipped for its backup, and warnings. */
	TArray<FString> Notes;
	/** Why nothing was loaded. */
	TArray<FString> Errors;
};

/** A slot was written or loaded (M34): the slot and what it holds. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FAquariaOnSaveSlot, const FString& /*Slot*/, const FAquariaSaveSummary& /*Summary*/);

/**
 * Saves and loads a world's simulation in named slots (JSON files, see FAquariaSaveStorage and
 * AquariaSaveCodec). Game and PIE worlds only.
 *
 * Loading reads the latest save of the slot; if it is damaged or invalid, the backup (the save
 * before it) is loaded instead and the result says so. A save from a newer game version is
 * refused. Nothing in the world changes unless a whole save is valid.
 */
UCLASS()
class AQUARIA_API UAquariaSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The slot the quick save and quick load keys (and the toolbar) use. */
	static const FString QuickSlot;

	/** Writes the world's simulation into Slot. */
	bool SaveGame(const FString& Slot, FAquariaSaveResult& OutResult);

	/** Loads Slot into the world's simulation. */
	bool LoadGame(const FString& Slot, FAquariaLoadResult& OutResult);

	/**
	 * Reads Slot without loading it (the latest save, or its backup if the latest cannot be used).
	 * OutSummary.LatestState says why the latest save was not used, also when this fails.
	 */
	bool PeekSave(const FString& Slot, FAquariaSaveSummary& OutSummary, TArray<FString>& OutErrors) const;

	/** True when Slot has a save or a backup on disk. */
	bool HasSave(const FString& Slot) const;

	/**
	 * Moves Slot's save and backup aside, never deleting them (FAquariaSaveStorage::SetAside; M34,
	 * starting a new aquarium). OutPaths gets where they went. The slot then holds nothing, and no
	 * longer counts as this session's.
	 */
	bool SetAside(const FString& Slot, TArray<FString>& OutPaths, TArray<FString>& OutErrors);

	/** After a save is written, with the slot and what it holds. */
	FAquariaOnSaveSlot OnSlotWritten;
	/** After a save is loaded (the world then holds it), with the slot and what it held. */
	FAquariaOnSaveSlot OnSlotLoaded;

	/**
	 * True when this world saved into Slot or loaded it. A save on disk that is not (left by an
	 * earlier session) holds progress this session has not seen, so the HUD asks before saving over it.
	 */
	bool IsSlotFromThisSession(const FString& Slot) const { return SessionSlots.Contains(Slot); }

	/** The folder saves go to: FAquariaSaveStorage::GetDefaultDirectory() unless overridden. */
	FString GetDirectory() const;

	/** Sends saves to another folder (tests); an empty string restores the default. */
	void SetDirectoryOverride(const FString& Directory) { DirectoryOverride = Directory; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UAquariaSimulationSubsystem* GetSimulation() const;

	/**
	 * Reads, upgrades and decodes the latest save of Slot, falling back to its backup.
	 * OutLatestState says why the latest save was not used when the backup was.
	 */
	bool ReadSave(const FString& Slot, FAquariaSaveData& OutData, bool& bOutFromBackup, EAquariaSaveFileState& OutLatestState, TArray<FString>& OutNotes, TArray<FString>& OutErrors) const;

	FString DirectoryOverride;

	/** Slots this world saved into or loaded. */
	TSet<FString> SessionSlots;
};
