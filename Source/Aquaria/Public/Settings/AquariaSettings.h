#pragma once

#include "CoreMinimal.h"

/** How large the interface's text is (M24, UI_UX_SPECIFICATION section 9). */
enum class EAquariaTextSize : uint8
{
	Small,
	Normal,
	Large,
	Larger
};

/** The graphics' quality (M28): Auto picks one for this computer's graphics card (AquariaGraphics::Resolve). */
enum class EAquariaGraphicsQuality : uint8
{
	Auto,
	Low,
	Medium,
	High,
	Epic
};

/** How edges are smoothed (M28): Auto picks one for this computer's graphics card. */
enum class EAquariaAntiAliasing : uint8
{
	Auto,
	/** Temporal Super Resolution: the sharpest, and the costliest (on the measured integrated GPU, by far). */
	Tsr,
	/** Temporal anti-aliasing: smooth and cheap. */
	Taa,
	/** Fast approximate anti-aliasing: the cheapest, softer, with no history. */
	Fxaa,
	Off
};

/** How the game's window is shown (M31). */
enum class EAquariaWindowMode : uint8
{
	/** A window without a border that fills the screen at the screen's own resolution: switching to other programs is instant. The default. */
	Borderless,
	/** The screen given to the game alone, at the resolution chosen. */
	Fullscreen,
	/** A window of the size chosen, with a title bar. */
	Windowed
};

/** One of the player's settings, as the Settings panel's buttons name it. */
enum class EAquariaSetting : uint8
{
	UiScale,
	TextSize,
	HighContrast,
	CameraSpeed,
	InvertCameraY,
	ReducedMotion,
	MessageSeconds,
	DayReports,
	GoalMessages,
	FeedingReports,
	WearWarnings,
	/** The sound settings (M26). */
	MasterVolume,
	AmbienceVolume,
	EquipmentVolume,
	InterfaceVolume,
	Mute,
	/** The graphics settings (M28). */
	GraphicsQuality,
	AntiAliasing,
	ResolutionScale,
	FrameRateLimit,
	VSync,
	/** The display settings (M31). */
	WindowMode,
	Resolution,
	Count
};

/** Which volume a sound follows (M26), besides the master volume. */
enum class EAquariaSoundCategory : uint8
{
	/** The aquarium's water: its wash, bubbles and food landing. */
	Ambience,
	/** The equipment: a filter's motor and outflow, a feeder's drum. */
	Equipment,
	/** The interface's buttons and messages. */
	Interface
};

/**
 * The player's settings (M24): the interface's size, text and contrast, the camera's speed and
 * motion, and which messages the game shows unasked. They belong to the player on this computer,
 * not to a game, so they are kept apart from saved games (UAquariaSettingsSubsystem).
 */
struct AQUARIA_API FAquariaSettings
{
	/** The size of the whole interface, AquariaSettings::MinUiScale..MaxUiScale. */
	double UiScale = 1.0;
	EAquariaTextSize TextSize = EAquariaTextSize::Normal;
	/** Opaque panels, white text, brighter colours and outlined buttons. */
	bool bHighContrast = false;
	/** How fast the camera orbits (mouse and Q/E), pans with the keys and zooms, MinCameraSpeed..MaxCameraSpeed. A middle-button drag follows the mouse. */
	double CameraSpeed = 1.0;
	/** Dragging the mouse up turns the view down, and down, up. */
	bool bInvertCameraY = false;
	/** The camera goes straight where it is sent instead of easing there. */
	bool bReducedMotion = false;
	/** How long a message stays on screen, seconds, MinMessageSeconds..MaxMessageSeconds (the panel steps through 4, 6, 8, 12, 20 and 30). */
	double MessageSeconds = 8.0;
	// The messages the game shows unasked, each still kept in its panel. Problems are always shown:
	// a fish dying, a part failing, a feeding missed.

	/** The day's pay at midnight (the Finance panel keeps it). */
	bool bDayReports = true;
	/** A goal reached, what it unlocked, and an aquarium that has cycled (the Goals, Species and Tanks panels keep them). */
	bool bGoalMessages = true;
	/** An automatic feeder's feeding given. */
	bool bFeedingReports = true;
	/** A part wearing out, before it fails. */
	bool bWearWarnings = true;

	// The sound (M26): each volume 0..1 in tenths. A sound plays at the master volume times its own.

	/** Every sound. */
	double MasterVolume = 0.8;
	/** The water, the bubbles and food landing (EAquariaSoundCategory::Ambience). */
	double AmbienceVolume = 1.0;
	/** A filter's motor and outflow, a feeder's drum (EAquariaSoundCategory::Equipment). */
	double EquipmentVolume = 1.0;
	/** The buttons and messages (EAquariaSoundCategory::Interface). */
	double InterfaceVolume = 1.0;
	/** No sound at all; the volumes are kept for when it is back. */
	bool bMuted = false;

	// The graphics (M28), applied in a game (not in the editor) by UAquariaSettingsSubsystem.

	EAquariaGraphicsQuality GraphicsQuality = EAquariaGraphicsQuality::Auto;
	EAquariaAntiAliasing AntiAliasing = EAquariaAntiAliasing::Auto;
	/** How much of the screen's width and height is drawn, then scaled up, percent (50 draws a quarter of the pixels): 0 for the quality's own (Auto), else AquariaSettings::ResolutionScales. */
	int32 ResolutionScale = 0;
	/** The most frames a second drawn: one of AquariaSettings::FrameRateLimits, 0 for no limit. */
	int32 FrameRateLimit = 60;
	/** Frames wait for the screen's refresh: no tearing, at the cost of a frame's delay. */
	bool bVSync = true;

	// The display (M31), applied in a game by UAquariaSettingsSubsystem. A change goes back by
	// itself unless the player keeps it (AquariaDisplay::ConfirmSeconds).

	EAquariaWindowMode WindowMode = EAquariaWindowMode::Borderless;
	/**
	 * Fullscreen's resolution, or Windowed's window size, pixels. (0, 0) is the largest: the
	 * screen's own resolution in Fullscreen, the largest window that fits in Windowed. Borderless
	 * always uses the screen's own (AquariaDisplay::Resolve picks what the screen offers).
	 */
	FIntPoint Resolution = FIntPoint::ZeroValue;

	bool operator==(const FAquariaSettings& Other) const;
	bool operator!=(const FAquariaSettings& Other) const { return !(*this == Other); }
};

struct FAquariaScreen;

/** The settings' ranges and steps, their file format and their changes (M24). */
namespace AquariaSettings
{
	/**
	 * The settings file's layout; a file of a later version is not read. Version 2 (M26) added the
	 * sound, version 3 (M28) the graphics, version 4 (M31) the window mode and resolution: an
	 * earlier file is read with what it lacks at its defaults, without a note.
	 */
	inline constexpr int32 SchemaVersion = 4;

	inline constexpr double MinUiScale = 0.8;
	inline constexpr double MaxUiScale = 1.5;
	inline constexpr double UiScaleStep = 0.1;
	inline constexpr double MinCameraSpeed = 0.25;
	inline constexpr double MaxCameraSpeed = 3.0;
	inline constexpr double CameraSpeedStep = 0.25;
	inline constexpr double MinMessageSeconds = 4.0;
	inline constexpr double MaxMessageSeconds = 30.0;
	inline constexpr double VolumeStep = 0.1;
	/** The resolution scales offered, percent, in order: 0 is Auto (the quality's own). */
	inline constexpr int32 ResolutionScales[] = { 0, 50, 60, 70, 80, 90, 100 };
	inline constexpr int32 MinResolutionScale = 50;
	inline constexpr int32 MaxResolutionScale = 100;
	/** The frame rate limits offered, frames a second, in order: 0 is none. */
	inline constexpr int32 FrameRateLimits[] = { 30, 60, 90, 120, 144, 0 };
	inline constexpr int32 MinFrameRateLimit = 20;
	inline constexpr int32 MaxFrameRateLimit = 360;
	/** A resolution's width or height above this is not one (Sanitize). */
	inline constexpr int32 MaxResolutionSide = 16384;

	/** The gain a sound of Category plays at: 0 when muted, else the master volume times the category's. */
	AQUARIA_API double GetSoundVolume(const FAquariaSettings& Settings, EAquariaSoundCategory Category);

	/** The text scale of a size: 0.9, 1, 1.15 or 1.3. */
	AQUARIA_API double GetTextScale(EAquariaTextSize Size);

	/** "Small", "Normal", "Large", "Larger". */
	AQUARIA_API FText GetTextSizeName(EAquariaTextSize Size);

	/** "Auto", "Low", "Medium", "High", "Epic". */
	AQUARIA_API FText GetQualityName(EAquariaGraphicsQuality Quality);

	/** "Auto", "TSR", "TAA", "FXAA", "Off". */
	AQUARIA_API FText GetAntiAliasingName(EAquariaAntiAliasing AntiAliasing);

	/** "Borderless", "Fullscreen", "Windowed". */
	AQUARIA_API FText GetWindowModeName(EAquariaWindowMode Mode);

	/** Whether a setting is a switch (on or off) rather than a value stepped up and down. */
	AQUARIA_API bool IsSwitch(EAquariaSetting Setting);

	/** A switch's state (false for a setting that is not a switch). */
	AQUARIA_API bool IsOn(const FAquariaSettings& Settings, EAquariaSetting Setting);

	/**
	 * Brings every value within its range; a value that is not a number, or a text size that is not
	 * one, takes its default. Adds a note per value changed to OutNotes when given.
	 */
	AQUARIA_API void Sanitize(FAquariaSettings& Settings, TArray<FString>* OutNotes = nullptr);

	/**
	 * Moves a setting one step: Direction > 0 up, < 0 down (a value off the steps moves to the next
	 * step that way); a switch flips for any Direction other than 0. Returns false, changing
	 * nothing, when it is already at that end. The resolution steps through what Screen offers in
	 * the window mode (AquariaDisplay::GetResolutionChoices), the largest stored as (0, 0); it does
	 * not step in Borderless, which always uses the screen's own.
	 */
	AQUARIA_API bool Step(FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction, const FAquariaScreen& Screen);

	/** Step on the default screen (FAquariaScreen(): 1920 x 1080 with the common resolutions), for code that has no screen. */
	AQUARIA_API bool Step(FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction);

	/** Whether Step would change the setting. */
	AQUARIA_API bool CanStep(const FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction, const FAquariaScreen& Screen);
	AQUARIA_API bool CanStep(const FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction);

	/** The settings file's text (JSON, version SchemaVersion). */
	AQUARIA_API FString ToJson(const FAquariaSettings& Settings);

	/**
	 * Reads a settings file. A value that is missing or of the wrong type takes its default, and one
	 * out of range is brought within it, each with a note. Returns false, with Out at the defaults
	 * and a note saying why, for text that is not a settings file or is of a later version.
	 */
	AQUARIA_API bool FromJson(const FString& Json, FAquariaSettings& Out, TArray<FString>& OutNotes);
}
