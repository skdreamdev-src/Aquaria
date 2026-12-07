#pragma once

#include "CoreMinimal.h"
#include "Settings/AquariaSettings.h"

/** One setting as the Settings panel shows it (M24). */
struct AQUARIA_API FAquariaSettingRowView
{
	EAquariaSetting Setting = EAquariaSetting::Count;
	FText Label;
	/** "110%", "Large", "8 s"; "On" or "Off" for a switch. */
	FText Value;
	/** What it changes. */
	FText Tooltip;
	/** A switch shows one button that flips it; a value, a down and an up button. */
	bool bSwitch = false;
	bool bOn = false;
	bool bCanDecrease = false;
	bool bCanIncrease = false;
};

struct AQUARIA_API FAquariaSettingsSectionView
{
	FText Title;
	TArray<FAquariaSettingRowView> Rows;
};

/** The Settings panel (M24): display, camera, messages, sound (M26) and graphics (M28), and how to reset them. */
struct AQUARIA_API FAquariaSettingsView
{
	TArray<FAquariaSettingsSectionView> Sections;
	/** The settings differ from the defaults, so Reset has something to do. */
	bool bCanReset = false;
	FText ResetTooltip;
	/** Why the settings file could not be used, or what in it was changed; empty when it read cleanly. */
	TArray<FText> Problems;
	/** Where the settings are kept, and what is always reported. */
	TArray<FText> Notes;
};

namespace AquariaSettingsView
{
	/**
	 * LoadNotes: UAquariaSettingsSubsystem::GetLoadNotes; bAvailable false when there is no settings
	 * subsystem. bIntegratedGpu: what Auto graphics choose for (AquariaGraphics::IsIntegratedGpu).
	 * bGraphicsApplied: whether the graphics settings reach the renderer here
	 * (UAquariaSettingsSubsystem::AppliesGraphics); the panel says so when they do not.
	 */
	AQUARIA_API FAquariaSettingsView Build(const FAquariaSettings& Settings, const TArray<FString>& LoadNotes, bool bAvailable = true, bool bWriteFailed = false,
		bool bIntegratedGpu = false, bool bGraphicsApplied = true);

	/** A row's value: "110%", "Large", "8 s", "On", "Off", "Auto (Low)", "60 FPS". */
	AQUARIA_API FText ValueText(const FAquariaSettings& Settings, EAquariaSetting Setting, bool bIntegratedGpu = false);
}
