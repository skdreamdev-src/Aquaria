#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Save/AquariaSaveData.h"

/**
 * Save files on disk, one JSON file per slot, with a backup of the previous save:
 *   <Directory>/<slot>.json          the latest save
 *   <Directory>/<slot>.backup.json   the save before it
 *   <Directory>/<slot>.damaged.json  a save that could not be read, kept apart for diagnosis
 *   <Directory>/<slot>.newer.json    a save from a newer game version, kept apart for that game
 *   <Directory>/<slot>.set-aside.json and <slot>.set-aside.backup.json
 *                                    a save and its backup set aside when the player starts a new
 *                                    aquarium (M34)
 * A file kept apart never overwrites another: later ones are named <slot>.damaged-2.json,
 * <slot>.set-aside-2.json and so on.
 *
 * A save is written to a temporary file and checked before it replaces anything, so a crash or
 * a full disk while saving never leaves a half-written save in place of a good one. Saving never
 * deletes a file it cannot read: it is kept apart instead.
 */
class AQUARIA_API FAquariaSaveStorage
{
public:
	explicit FAquariaSaveStorage(FString InDirectory);

	/**
	 * SaveGames/Aquaria in the project's Saved folder. A packaged game keeps Saved beside the game
	 * unless it runs as installed or with -SaveToUserDir, which moves it to the user's local app
	 * data (FPaths::ShouldSaveToUserDir); packaging (Phase 6) decides which.
	 */
	static FString GetDefaultDirectory();

	/**
	 * Slot names are 1-32 letters, digits, '_' or '-', and not a name Windows reserves for a device
	 * (CON, PRN, AUX, NUL, COM1-9, LPT1-9), so they are always safe file names.
	 */
	static bool IsValidSlotName(const FString& Slot, FString* OutReason = nullptr);

	const FString& GetDirectory() const { return Directory; }
	FString GetSlotPath(const FString& Slot) const;
	FString GetBackupPath(const FString& Slot) const;
	/** The first name a damaged file of the slot is kept apart under. */
	FString GetDamagedPath(const FString& Slot) const;
	/** The first name a file of the slot from a newer game version is kept apart under. */
	FString GetNewerPath(const FString& Slot) const;

	bool HasMain(const FString& Slot) const;
	bool HasBackup(const FString& Slot) const;

	/**
	 * Writes Text as the slot's latest save.
	 * - The previous latest save becomes the backup if Classify says it is Usable. The backup it
	 *   replaces is overwritten only if it is Usable too; otherwise it is kept apart.
	 * - A previous latest save that is not Usable is kept apart, and the backup (the last good
	 *   save) stays.
	 * Returns false, with messages, if the slot name is invalid or a file operation fails; the
	 * latest save and the backup are then as they were, except when the last step fails (the
	 * message says where the new save was left).
	 */
	bool Write(const FString& Slot, const FString& Text, TFunctionRef<EAquariaSaveFileState(const FString&)> Classify, TArray<FString>& OutErrors) const;

	/** Reads the latest save (bBackup false) or the backup. Returns false, with a message, if there is none or it cannot be read. */
	bool Read(const FString& Slot, bool bBackup, FString& OutText, TArray<FString>& OutErrors) const;

	/**
	 * Moves the slot's latest save and its backup aside (M34: the player starts a new aquarium), as
	 * <slot>.set-aside[-N].json and <slot>.set-aside[-N].backup.json, with the first N free for
	 * both, so the slot is empty and nothing is deleted. OutPaths gets where each file went, the
	 * latest save first. A slot with neither file returns true and moves nothing. Returns false,
	 * with messages, if the slot name is invalid or a file could not be moved: a latest save moved
	 * before the backup failed is put back.
	 */
	bool SetAside(const FString& Slot, TArray<FString>& OutPaths, TArray<FString>& OutErrors) const;

	/** Deletes every file of the slot, those kept apart and set aside included (tests and "delete save"). Returns false if one could not be deleted. */
	bool DeleteSlot(const FString& Slot) const;

private:
	/** A free name to keep a file of the given state apart under, or an empty string if none is free. */
	FString FindKeptApartPath(const FString& Slot, EAquariaSaveFileState State) const;

	FString Directory;
};
