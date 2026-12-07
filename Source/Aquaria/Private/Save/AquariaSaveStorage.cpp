#include "Save/AquariaSaveStorage.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FAquariaSaveStorage::FAquariaSaveStorage(FString InDirectory)
	: Directory(MoveTemp(InDirectory))
{
}

FString FAquariaSaveStorage::GetDefaultDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), TEXT("Aquaria"));
}

bool FAquariaSaveStorage::IsValidSlotName(const FString& Slot, FString* OutReason)
{
	auto Fail = [OutReason](const FString& Reason)
	{
		if (OutReason)
		{
			*OutReason = Reason;
		}
		return false;
	};
	if (Slot.IsEmpty() || Slot.Len() > 32)
	{
		return Fail(FString::Printf(TEXT("A save slot name must be 1 to 32 characters long (\"%s\" has %d)."), *Slot, Slot.Len()));
	}
	for (const TCHAR Char : Slot)
	{
		const bool bAllowed = (Char >= TEXT('a') && Char <= TEXT('z')) || (Char >= TEXT('A') && Char <= TEXT('Z'))
			|| (Char >= TEXT('0') && Char <= TEXT('9')) || Char == TEXT('_') || Char == TEXT('-');
		if (!bAllowed)
		{
			return Fail(FString::Printf(TEXT("A save slot name may only hold letters, digits, '_' and '-' (\"%s\")."), *Slot));
		}
	}
	// Windows treats these names as devices, with any extension.
	static const TCHAR* const Reserved[] = { TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL") };
	bool bReserved = false;
	for (const TCHAR* Name : Reserved)
	{
		bReserved |= Slot.Equals(Name, ESearchCase::IgnoreCase);
	}
	if (Slot.Len() == 4 && FChar::IsDigit(Slot[3]) && Slot[3] != TEXT('0')
		&& (Slot.Left(3).Equals(TEXT("COM"), ESearchCase::IgnoreCase) || Slot.Left(3).Equals(TEXT("LPT"), ESearchCase::IgnoreCase)))
	{
		bReserved = true;
	}
	if (bReserved)
	{
		return Fail(FString::Printf(TEXT("\"%s\" is a name Windows reserves for a device and cannot be a save slot name."), *Slot));
	}
	return true;
}

FString FAquariaSaveStorage::GetSlotPath(const FString& Slot) const
{
	return FPaths::Combine(Directory, Slot + TEXT(".json"));
}

FString FAquariaSaveStorage::GetBackupPath(const FString& Slot) const
{
	return FPaths::Combine(Directory, Slot + TEXT(".backup.json"));
}

FString FAquariaSaveStorage::GetDamagedPath(const FString& Slot) const
{
	return FPaths::Combine(Directory, Slot + TEXT(".damaged.json"));
}

FString FAquariaSaveStorage::GetNewerPath(const FString& Slot) const
{
	return FPaths::Combine(Directory, Slot + TEXT(".newer.json"));
}

FString FAquariaSaveStorage::FindKeptApartPath(const FString& Slot, EAquariaSaveFileState State) const
{
	const TCHAR* Kind = State == EAquariaSaveFileState::FromNewerGame ? TEXT("newer") : TEXT("damaged");
	for (int32 Number = 1; Number <= 999; ++Number)
	{
		const FString Name = Number == 1 ? FString::Printf(TEXT("%s.%s.json"), *Slot, Kind) : FString::Printf(TEXT("%s.%s-%d.json"), *Slot, Kind, Number);
		const FString Path = FPaths::Combine(Directory, Name);
		if (!IFileManager::Get().FileExists(*Path))
		{
			return Path;
		}
	}
	return FString();
}

bool FAquariaSaveStorage::HasMain(const FString& Slot) const
{
	return IsValidSlotName(Slot) && IFileManager::Get().FileExists(*GetSlotPath(Slot));
}

bool FAquariaSaveStorage::HasBackup(const FString& Slot) const
{
	return IsValidSlotName(Slot) && IFileManager::Get().FileExists(*GetBackupPath(Slot));
}

bool FAquariaSaveStorage::Write(const FString& Slot, const FString& Text, TFunctionRef<EAquariaSaveFileState(const FString&)> Classify, TArray<FString>& OutErrors) const
{
	FString Reason;
	if (!IsValidSlotName(Slot, &Reason))
	{
		OutErrors.Add(Reason);
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	if (!Files.MakeDirectory(*Directory, true))
	{
		OutErrors.Add(FString::Printf(TEXT("Could not create the save folder %s."), *Directory));
		return false;
	}

	// 1. Write the new save beside the old one and read it back: nothing is replaced unless the
	//    new file holds exactly what was meant to be saved.
	const FString Main = GetSlotPath(Slot);
	const FString Temporary = Main + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Text, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutErrors.Add(FString::Printf(TEXT("Could not write %s (is the disk full or the folder read-only?)."), *Temporary));
		Files.Delete(*Temporary, false, true, true);
		return false;
	}
	FString WrittenBack;
	if (!FFileHelper::LoadFileToString(WrittenBack, *Temporary) || !WrittenBack.Equals(Text, ESearchCase::CaseSensitive))
	{
		OutErrors.Add(FString::Printf(TEXT("%s did not read back as written; the previous save is unchanged."), *Temporary));
		Files.Delete(*Temporary, false, true, true);
		return false;
	}

	// 2. The previous save becomes the backup, unless this game cannot use it: then it is kept
	//    apart, and the backup (the last good save) stays. Nothing this game cannot read is ever
	//    overwritten: a backup that is not usable is kept apart before it would be replaced.
	auto StateOf = [&Classify](const FString& Path)
	{
		FString Contents;
		return FFileHelper::LoadFileToString(Contents, *Path) ? Classify(Contents) : EAquariaSaveFileState::Damaged;
	};
	auto KeepApart = [this, &Files, &Slot, &OutErrors](const FString& Path, EAquariaSaveFileState State)
	{
		const FString Destination = FindKeptApartPath(Slot, State);
		if (Destination.IsEmpty() || !Files.Move(*Destination, *Path, false, true, false, true))
		{
			OutErrors.Add(FString::Printf(TEXT("Could not keep %s apart (as %s); the previous save is unchanged."), *Path, Destination.IsEmpty() ? TEXT("no free name") : *Destination));
			return false;
		}
		return true;
	};
	if (Files.FileExists(*Main))
	{
		const EAquariaSaveFileState PreviousState = StateOf(Main);
		if (PreviousState == EAquariaSaveFileState::Usable)
		{
			const FString Backup = GetBackupPath(Slot);
			// Move's replace deletes the destination before renaming, so the old backup is first
			// renamed aside and put back if the previous save cannot take its place.
			const FString OldBackup = Backup + TEXT(".old");
			bool bBackupAside = false;
			if (Files.FileExists(*Backup))
			{
				const EAquariaSaveFileState BackupState = StateOf(Backup);
				if (BackupState != EAquariaSaveFileState::Usable)
				{
					if (!KeepApart(Backup, BackupState))
					{
						Files.Delete(*Temporary, false, true, true);
						return false;
					}
				}
				else if (Files.Move(*OldBackup, *Backup, true, true, false, true))
				{
					bBackupAside = true;
				}
				else
				{
					OutErrors.Add(FString::Printf(TEXT("Could not move the backup %s aside; the previous save is unchanged."), *Backup));
					Files.Delete(*Temporary, false, true, true);
					return false;
				}
			}
			if (!Files.Move(*Backup, *Main, true, true, false, true))
			{
				const bool bRestored = !bBackupAside || Files.Move(*Backup, *OldBackup, true, true, false, true);
				OutErrors.Add(bRestored
					? FString::Printf(TEXT("Could not move the previous save to %s; the previous save and its backup are unchanged."), *Backup)
					: FString::Printf(TEXT("Could not move the previous save to %s, nor put the old backup back; it is in %s."), *Backup, *OldBackup));
				Files.Delete(*Temporary, false, true, true);
				return false;
			}
			if (bBackupAside)
			{
				Files.Delete(*OldBackup, false, true, true);
			}
		}
		else if (!KeepApart(Main, PreviousState))
		{
			Files.Delete(*Temporary, false, true, true);
			return false;
		}
	}

	// 3. The new save takes its place.
	if (!Files.Move(*Main, *Temporary, true, true, false, true))
	{
		OutErrors.Add(FString::Printf(TEXT("Could not move %s to %s. The new save is left in %s; the previous one is the backup."), *Temporary, *Main, *Temporary));
		return false;
	}
	return true;
}

bool FAquariaSaveStorage::Read(const FString& Slot, bool bBackup, FString& OutText, TArray<FString>& OutErrors) const
{
	FString Reason;
	if (!IsValidSlotName(Slot, &Reason))
	{
		OutErrors.Add(Reason);
		return false;
	}
	const FString Path = bBackup ? GetBackupPath(Slot) : GetSlotPath(Slot);
	if (!IFileManager::Get().FileExists(*Path))
	{
		OutErrors.Add(FString::Printf(TEXT("There is no %s for slot \"%s\" (%s)."), bBackup ? TEXT("backup save") : TEXT("save"), *Slot, *Path));
		return false;
	}
	if (!FFileHelper::LoadFileToString(OutText, *Path))
	{
		OutErrors.Add(FString::Printf(TEXT("Could not read %s."), *Path));
		return false;
	}
	return true;
}

bool FAquariaSaveStorage::SetAside(const FString& Slot, TArray<FString>& OutPaths, TArray<FString>& OutErrors) const
{
	FString Reason;
	if (!IsValidSlotName(Slot, &Reason))
	{
		OutErrors.Add(Reason);
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	const FString Main = GetSlotPath(Slot);
	const FString Backup = GetBackupPath(Slot);
	const bool bMain = Files.FileExists(*Main);
	const bool bBackup = Files.FileExists(*Backup);
	if (!bMain && !bBackup)
	{
		return true;
	}
	// The first number free for both names, so a save and its backup stay a pair.
	FString MainAside;
	FString BackupAside;
	for (int32 Number = 1; Number <= 999 && MainAside.IsEmpty(); ++Number)
	{
		const FString Stem = Number == 1 ? FString::Printf(TEXT("%s.set-aside"), *Slot) : FString::Printf(TEXT("%s.set-aside-%d"), *Slot, Number);
		const FString MainCandidate = FPaths::Combine(Directory, Stem + TEXT(".json"));
		const FString BackupCandidate = FPaths::Combine(Directory, Stem + TEXT(".backup.json"));
		if (!Files.FileExists(*MainCandidate) && !Files.FileExists(*BackupCandidate))
		{
			MainAside = MainCandidate;
			BackupAside = BackupCandidate;
		}
	}
	if (MainAside.IsEmpty())
	{
		OutErrors.Add(FString::Printf(TEXT("There is no free name to set the save of slot \"%s\" aside; nothing was moved."), *Slot));
		return false;
	}
	if (bMain)
	{
		if (!Files.Move(*MainAside, *Main, false, true, false, true))
		{
			OutErrors.Add(FString::Printf(TEXT("Could not move %s to %s; nothing was moved."), *Main, *MainAside));
			return false;
		}
		OutPaths.Add(MainAside);
	}
	if (bBackup)
	{
		if (!Files.Move(*BackupAside, *Backup, false, true, false, true))
		{
			const bool bPutBack = !bMain || Files.Move(*Main, *MainAside, false, true, false, true);
			OutErrors.Add(bPutBack
				? FString::Printf(TEXT("Could not move %s to %s; nothing was moved."), *Backup, *BackupAside)
				: FString::Printf(TEXT("Could not move %s to %s, nor put the latest save back: it is in %s."), *Backup, *BackupAside, *MainAside));
			if (bPutBack)
			{
				OutPaths.Reset();
			}
			return false;
		}
		OutPaths.Add(BackupAside);
	}
	return true;
}

bool FAquariaSaveStorage::DeleteSlot(const FString& Slot) const
{
	if (!IsValidSlotName(Slot))
	{
		return false;
	}
	TArray<FString> Paths = { GetSlotPath(Slot), GetBackupPath(Slot), GetBackupPath(Slot) + TEXT(".old"), GetSlotPath(Slot) + TEXT(".tmp") };
	for (const TCHAR* Kind : { TEXT("damaged"), TEXT("newer"), TEXT("set-aside") })
	{
		TArray<FString> Found;
		IFileManager::Get().FindFiles(Found, *FPaths::Combine(Directory, FString::Printf(TEXT("%s.%s*.json"), *Slot, Kind)), true, false);
		for (const FString& Name : Found)
		{
			// Only the names FindKeptApartPath and SetAside make (the pattern would also match others).
			FString Rest = Name.Mid(Slot.Len() + FCString::Strlen(Kind) + 1);
			if (!Rest.RemoveFromEnd(TEXT(".backup.json")))
			{
				Rest.RemoveFromEnd(TEXT(".json"));
			}
			else if (FCString::Strcmp(Kind, TEXT("set-aside")) != 0)
			{
				continue;
			}
			if (Name.EndsWith(TEXT(".json")) && (Rest.IsEmpty() || (Rest.StartsWith(TEXT("-")) && Rest.Len() > 1 && Rest.Mid(1).IsNumeric())))
			{
				Paths.Add(FPaths::Combine(Directory, Name));
			}
		}
	}
	bool bAllDeleted = true;
	for (const FString& Path : Paths)
	{
		if (IFileManager::Get().FileExists(*Path))
		{
			bAllDeleted &= IFileManager::Get().Delete(*Path, false, true, true);
		}
	}
	return bAllDeleted;
}
