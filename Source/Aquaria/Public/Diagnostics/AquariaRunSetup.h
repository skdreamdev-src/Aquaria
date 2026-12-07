#pragma once

#include "CoreMinimal.h"

class UWorld;

/** What the development runs started from the command line share (the capture, M28, and the soak, M32). */
namespace AquariaRunSetup
{
	/**
	 * A number option (Key is "Name="): true, with the number, when CommandLine has it and it is a
	 * finite number; when it is there but is not one, false and a note in OutErrors.
	 */
	AQUARIA_API bool ParseNumber(const TCHAR* CommandLine, const TCHAR* Key, double& OutValue, TArray<FString>& OutErrors);

	/**
	 * Fills World's room up to Tanks aquariums (1..4): when it holds fewer, gives the coins and
	 * reputation to buy them and buys them, the formats in the catalog's order. Returns how many
	 * the room holds then (0 without a room or a simulation); OutNotes says what could not be done.
	 */
	AQUARIA_API int32 FillRoom(UWorld& World, int32 Tanks, TArray<FString>& OutNotes);
}
