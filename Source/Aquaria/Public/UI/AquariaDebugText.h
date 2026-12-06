#pragma once

#include "CoreMinimal.h"

struct FAquariaFeedResult;
struct FAquariaSimTuning;
struct FAquariaTankState;

/** How a debug overlay line is shown. */
enum class EAquariaDebugLineKind : uint8
{
	Title,
	Normal,
	Warning,
	Error,
	Hint
};

struct FAquariaDebugLine
{
	FString Text;
	EAquariaDebugLineKind Kind = EAquariaDebugLineKind::Normal;
};

/** Everything the debug overlay describes. Pointers may be null; they are read only during BuildLines. */
struct FAquariaDebugTextInput
{
	FString TankName;
	/** Live simulation state, or null when the tank is not running. */
	const FAquariaTankState* Tank = nullptr;
	const FAquariaSimTuning* Tuning = nullptr;
	double TimeScale = 60.0;
	bool bPaused = false;
	/** Fish shown swimming, or INDEX_NONE if unknown. */
	int32 SwimmingFish = INDEX_NONE;
	/** The tank's most recent feeding, if any. */
	const FAquariaFeedResult* LastFeeding = nullptr;
	TArray<FString> Errors;
	TArray<FString> Warnings;
	bool bShowControls = true;
};

/**
 * Text of the debug overlay, built from simulation state with no engine objects, so it is
 * unit-tested (the HUD itself never draws in headless runs). Concentrations are shown per litre
 * in the compound units aquarium test kits use; the simulation stores nitrogen masses.
 */
namespace AquariaDebugText
{
	AQUARIA_API TArray<FAquariaDebugLine> BuildLines(const FAquariaDebugTextInput& Input);

	/** "Day 1, 00:00" for 0 game seconds. */
	AQUARIA_API FString FormatGameTime(double SimSeconds);

	/** Simulation speed in words: 60 -> "1 game min/s", 3600 -> "1 game h/s". */
	AQUARIA_API FString FormatTimeScale(double TimeScale);

	/** One line listing the mouse and key controls. */
	AQUARIA_API FString GetControlsHelp();
}
