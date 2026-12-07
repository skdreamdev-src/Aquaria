#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Settings/AquariaSettings.h"

/** What the graphics settings come to on this computer (M28): what AquariaGraphics::Apply sets. */
struct AQUARIA_API FAquariaGraphicsPlan
{
	/** The engine's scalability level, 0 (Low) .. 3 (Epic). */
	int32 QualityLevel = 2;
	/** The anti-aliasing method, as r.AntiAliasingMethod takes it: 0 none, 1 FXAA, 2 TAA, 4 TSR. */
	int32 AntiAliasingMethod = 4;
	/** How much of the screen's width and height is drawn, percent (50 draws a quarter of the pixels); 0 leaves it to the quality level (50, 71, 87, 100). */
	int32 ResolutionScale = 0;
	/** The most frames a second; 0 for no limit. */
	int32 MaxFps = 60;
	bool bVSync = true;
	/** What Auto chose, for the Settings panel: the level and the method once resolved. */
	EAquariaGraphicsQuality ChosenQuality = EAquariaGraphicsQuality::High;
	EAquariaAntiAliasing ChosenAntiAliasing = EAquariaAntiAliasing::Tsr;

	bool operator==(const FAquariaGraphicsPlan& Other) const = default;
};

/** How AquariaGraphics::Apply sets the renderer. */
enum class EAquariaGraphicsApply : uint8
{
	/** The player's settings, kept by the engine's user settings too. */
	PlayerSettings,
	/** Over everything, for a measuring run. */
	Override
};

/**
 * The graphics settings applied to the renderer (M28). Auto picks by the graphics card: on an
 * integrated one (as measured on an Intel UHD 630 at 1920x1080, Docs/DEVELOPMENT_LOG.md M28) Low
 * quality and FXAA, the only method that held 60 FPS there (87 FPS; TAA 54, TSR 15). Low has no
 * ambient occlusion, screen-space reflections or shadows, the effects that rely on TAA's frames to
 * settle. On any other card, High and TSR, the engine's default, not measured here (no such card
 * was available).
 */
namespace AquariaGraphics
{
	/** The plan for Settings on a computer whose graphics card is integrated or not. */
	AQUARIA_API FAquariaGraphicsPlan Resolve(const FAquariaSettings& Settings, bool bIntegratedGpu);

	/** The method r.AntiAliasingMethod takes for one that is not Auto (Auto gives TSR's). */
	AQUARIA_API int32 GetAntiAliasingMethod(EAquariaAntiAliasing AntiAliasing);

	/**
	 * Sets the renderer to Plan: the scalability levels (with the resolution scale), the
	 * anti-aliasing method, the frame rate limit and vertical sync, and logs it.
	 *
	 * As the player's settings (PlayerSettings): the engine's own user settings (UGameUserSettings)
	 * take the plan's levels, resolution scale, frame rate limit and vertical sync too, since the
	 * engine applies them again whenever the window changes (Alt+Enter, F11) and would otherwise put
	 * back what it had at start. The scalability groups' console variables are set as the engine
	 * sets them (the scalability priority: the project's settings, its ini files and a device
	 * profile override them); vertical sync at the game-setting priority, as the engine's user
	 * settings set it, so their applying again agrees without a warning; the anti-aliasing method
	 * and the frame rate limit at the game-override priority (above the project's settings and a
	 * device profile, below the command line and the console).
	 *
	 * Over everything (Override, a capture run): the code priority, and the engine's user settings
	 * left alone.
	 */
	AQUARIA_API void Apply(const FAquariaGraphicsPlan& Plan, EAquariaGraphicsApply How = EAquariaGraphicsApply::PlayerSettings);

	/** Whether this computer's graphics card is integrated (the RHI's view of it; false without one). */
	AQUARIA_API bool IsIntegratedGpu();
}
