#pragma once

#include "CoreMinimal.h"
#include "Settings/AquariaSettings.h"

/**
 * The screen the display settings choose from (M31): its size and the resolutions it can show.
 * The default (what tests and code without a screen use) is a 1920 x 1080 screen listing the
 * common resolutions (AquariaDisplay::GetCommonResolutions), as a graphics card does.
 */
struct AQUARIA_API FAquariaScreen
{
	FAquariaScreen();

	/** The main screen's own resolution (the desktop's), pixels. */
	FIntPoint Desktop = FIntPoint(1920, 1080);
	/**
	 * The resolutions the graphics card lists for it, any order. Empty when it lists none (over
	 * Remote Desktop, or a graphics card that drives no screen): the engine then takes only the
	 * screen's own for Fullscreen (it replaces any other with it), so that is all Fullscreen offers;
	 * a window can still be any size.
	 */
	TArray<FIntPoint> Modes;

	bool operator==(const FAquariaScreen& Other) const = default;
};

/** What the display settings come to on a screen: what AquariaDisplay::Apply asks of the engine. */
struct AQUARIA_API FAquariaDisplayPlan
{
	EAquariaWindowMode Mode = EAquariaWindowMode::Borderless;
	/** The resolution (Fullscreen), the window's size (Windowed) or the screen's (Borderless), pixels. */
	FIntPoint Size = FIntPoint(1920, 1080);

	bool operator==(const FAquariaDisplayPlan& Other) const = default;
};

/**
 * A display change waiting for the player to keep it (M31). A window mode or resolution the
 * screen cannot show may leave it black, so a change goes back by itself unless kept within
 * AquariaDisplay::ConfirmSeconds; times are real seconds (FPlatformTime::Seconds), not the game's.
 */
struct AQUARIA_API FAquariaDisplayConfirm
{
	/**
	 * Starts the wait, Kept being the display to go back to (its window mode and resolution). A
	 * second change while waiting restarts the time but keeps the first Kept: going back returns
	 * to the last display the player kept.
	 */
	void Start(const FAquariaSettings& Kept, double NowSeconds);
	void Clear();
	bool IsPending() const { return bPending; }
	/** Whole seconds left, rounded up; 0 when not waiting or the time is up. */
	int32 GetSecondsLeft(double NowSeconds) const;
	bool HasExpired(double NowSeconds) const;
	/** The display to go back to: only its window mode and resolution are used. */
	const FAquariaSettings& GetKept() const { return Kept; }

private:
	FAquariaSettings Kept;
	double DeadlineSeconds = 0.0;
	bool bPending = false;
};

/**
 * The display settings (M31): the window mode and the resolution, what a screen offers, and how
 * they are applied to the engine (UGameUserSettings).
 */
namespace AquariaDisplay
{
	/** How long a display change waits to be kept before it goes back by itself, seconds. */
	inline constexpr double ConfirmSeconds = 15.0;
	/** The smallest resolution offered: the interface is laid out for at least this. */
	inline constexpr int32 MinWidth = 1280;
	inline constexpr int32 MinHeight = 720;
	/** A window fits within this share of the screen's width and height, leaving room for its title bar and the taskbar. */
	inline constexpr double WindowShare = 0.9;

	/** The usual resolutions, 16:9, 16:10 and 21:9 from 1280 x 720 to 3840 x 2160: the sizes a window is offered in. */
	AQUARIA_API TConstArrayView<FIntPoint> GetCommonResolutions();

	/**
	 * What the resolution can be in Mode on Screen, in order (by width, then height), without
	 * repeats; the last is the largest, which the settings store as (0, 0).
	 *  - Fullscreen: the screen's resolutions up to its own (which is always one), from 1280 x 720;
	 *    only its own when it lists none.
	 *  - Windowed: the screen's and the common resolutions that fit within WindowShare of it, from
	 *    1280 x 720; on a screen too small for any, the one size that fits (WindowShare of it).
	 *  - Borderless: none (it uses the screen's own).
	 */
	AQUARIA_API TArray<FIntPoint> GetResolutionChoices(EAquariaWindowMode Mode, const FAquariaScreen& Screen);

	/**
	 * The resolution Settings come to on Screen: the screen's own in Borderless; else the stored one
	 * when the screen offers it, the largest choice for (0, 0), or else the choice nearest it in
	 * area (a screen changed since it was chosen).
	 */
	AQUARIA_API FIntPoint ResolveResolution(const FAquariaSettings& Settings, const FAquariaScreen& Screen);

	AQUARIA_API FAquariaDisplayPlan Resolve(const FAquariaSettings& Settings, const FAquariaScreen& Screen);

	/** Whether A and B have the same window mode and resolution (the other settings aside). */
	AQUARIA_API bool IsSameDisplay(const FAquariaSettings& A, const FAquariaSettings& B);

	/** Copies From's window mode and resolution into To, leaving To's other settings. */
	AQUARIA_API void CopyDisplay(const FAquariaSettings& From, FAquariaSettings& To);

	/** The settings file's word for the resolution (0, 0). */
	inline const TCHAR* const LargestText = TEXT("largest");

	/** A resolution as the settings file writes it: "1920x1080", or "largest" for (0, 0). */
	AQUARIA_API FString ToText(FIntPoint Resolution);

	/** Reads ToText's form: "WIDTHxHEIGHT" (one to five digits each) or "largest"; false for any other text. */
	AQUARIA_API bool ParseText(const FString& Text, FIntPoint& Out);

	/** "1920 × 1080". */
	AQUARIA_API FText FormatSize(FIntPoint Size);

	/** "Borderless, 1920 × 1080". */
	AQUARIA_API FText Describe(const FAquariaDisplayPlan& Plan);

	/**
	 * The screen the game's window goes to: the one the engine's user settings name (the monitor
	 * it last used), else the main one. Its desktop resolution and the resolutions the graphics card
	 * lists for it: the list the engine checks a Fullscreen resolution against
	 * (RHIGetAvailableResolutionsForDisplay). The default screen when there is none to ask (no
	 * display, or no renderer).
	 */
	AQUARIA_API FAquariaScreen QueryScreen();

	/**
	 * Whether the command line sets the window (-windowed, -fullscreen, -ResX, -ResY or -Res=, as the
	 * measuring and smoke-test runs do): the engine opens it that way, and the display settings are
	 * left to apply when the player changes them.
	 */
	AQUARIA_API bool IsWindowSetByCommandLine();

	/** How AquariaDisplay::Apply sets the window. */
	enum class EApply : uint8
	{
		/** At start: the engine's user settings take it, confirmed and saved. Not done when the command line sets the window. */
		Start,
		/**
		 * The player's change, waiting to be kept: the window changes, the engine's user settings
		 * keep the display kept before (the engine saves them when the game closes), until KeepInEngine.
		 */
		Try,
	};

	/**
	 * Sets the window to Plan, at once: the window mode and the resolution. At Start through the
	 * engine's user settings (UGameUserSettings), confirmed and saved, so the next start opens the
	 * window this way at once; a Try leaves them as they are. Logs what was asked, what the engine
	 * has and the viewport's size. False when it was left alone: at Start with the window set by the
	 * command line (IsWindowSetByCommandLine), or without an engine.
	 */
	AQUARIA_API bool Apply(const FAquariaDisplayPlan& Plan, EApply How);

	/**
	 * The player kept Plan, the display applied: the engine's user settings take it (with the mode
	 * Alt+Enter and F11 then switch to), confirm and save it.
	 */
	AQUARIA_API void KeepInEngine(const FAquariaDisplayPlan& Plan);

	/** The display the engine has: its window mode and size (GSystemResolution); unset when there is no engine. */
	AQUARIA_API TOptional<FAquariaDisplayPlan> GetEngineDisplay();
}
