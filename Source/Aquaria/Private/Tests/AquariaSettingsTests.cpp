// M24 tests: the player's settings (their model, file and subsystem), the HUD's palettes and the
// Settings panel's view; the graphics settings and what they come to (M28, Aquaria.Settings.Graphics). The panel widget is tested in AquariaHudTests
// (Aquaria.UI.Hud.SettingsPanel), the settings in a running game in AquariaWorldTests
// (Aquaria.World.Settings). M30: golden settings files of every older version
// (Aquaria.Settings.GoldenFiles).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Scalability.h"
#include "Serialization/JsonSerializer.h"
#include "Settings/AquariaDisplay.h"
#include "Settings/AquariaGraphics.h"
#include "Settings/AquariaSettings.h"
#include "Settings/AquariaSettingsSubsystem.h"
#include "UI/AquariaHudTheme.h"
#include "UI/AquariaSettingsView.h"
#include <limits>

namespace AquariaSettingsTests
{
	bool AnyContains(const TArray<FString>& Notes, const TCHAR* Fragment)
	{
		return Notes.ContainsByPredicate([Fragment](const FString& Note) { return Note.Contains(Fragment); });
	}

	bool AnyContains(const TArray<FText>& Texts, const TCHAR* Fragment)
	{
		return Texts.ContainsByPredicate([Fragment](const FText& Text) { return Text.ToString().Contains(Fragment); });
	}

	/** Every setting moved off its default. */
	FAquariaSettings MakeChanged()
	{
		FAquariaSettings Settings;
		Settings.UiScale = 1.2;
		Settings.TextSize = EAquariaTextSize::Larger;
		Settings.bHighContrast = true;
		Settings.CameraSpeed = 0.5;
		Settings.bInvertCameraY = true;
		Settings.bReducedMotion = true;
		Settings.MessageSeconds = 20.0;
		Settings.bDayReports = false;
		Settings.bGoalMessages = false;
		Settings.bFeedingReports = false;
		Settings.bWearWarnings = false;
		Settings.MasterVolume = 0.5;
		Settings.AmbienceVolume = 0.3;
		Settings.EquipmentVolume = 0.0;
		Settings.InterfaceVolume = 0.7;
		Settings.bMuted = true;
		Settings.GraphicsQuality = EAquariaGraphicsQuality::Medium;
		Settings.AntiAliasing = EAquariaAntiAliasing::Fxaa;
		Settings.ResolutionScale = 80;
		Settings.FrameRateLimit = 144;
		Settings.bVSync = false;
		Settings.WindowMode = EAquariaWindowMode::Windowed;
		Settings.Resolution = FIntPoint(1600, 900);
		return Settings;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsModelTest, "Aquaria.Settings.Model", AquariaTest::Flags)

bool FAquariaSettingsModelTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	const FAquariaSettings Defaults;
	TestTrue(TEXT("By default the interface, text and camera are at their normal size and speed"), Defaults.UiScale == 1.0 && Defaults.TextSize == EAquariaTextSize::Normal
		&& Defaults.CameraSpeed == 1.0 && AquariaSettings::GetTextScale(Defaults.TextSize) == 1.0);
	TestTrue(TEXT("...without high contrast, inverted tilt or reduced motion"), !Defaults.bHighContrast && !Defaults.bInvertCameraY && !Defaults.bReducedMotion);
	TestTrue(TEXT("...with messages for 8 s, every kind of them said"), Defaults.MessageSeconds == 8.0 && Defaults.bDayReports && Defaults.bGoalMessages
		&& Defaults.bFeedingReports && Defaults.bWearWarnings);
	TestTrue(TEXT("...with the sound on, at 80% and every kind at its full share (M26)"), !Defaults.bMuted && Defaults.MasterVolume == 0.8 && Defaults.AmbienceVolume == 1.0
		&& Defaults.EquipmentVolume == 1.0 && Defaults.InterfaceVolume == 1.0);
	TestTrue(TEXT("...and the graphics chosen for the computer, at most 60 frames a second, in step with the screen (M28)"), Defaults.GraphicsQuality == EAquariaGraphicsQuality::Auto
		&& Defaults.AntiAliasing == EAquariaAntiAliasing::Auto && Defaults.ResolutionScale == 0 && Defaults.FrameRateLimit == 60 && Defaults.bVSync);
	TestTrue(TEXT("...in a borderless window at the largest resolution (M31)"), Defaults.WindowMode == EAquariaWindowMode::Borderless && Defaults.Resolution == FIntPoint::ZeroValue);

	// Switches flip; values step on their grid and stop at their ends.
	int32 Switches = 0;
	for (int32 Index = 0; Index < static_cast<int32>(EAquariaSetting::Count); ++Index)
	{
		const EAquariaSetting Setting = static_cast<EAquariaSetting>(Index);
		if (!AquariaSettings::IsSwitch(Setting))
		{
			continue;
		}
		++Switches;
		FAquariaSettings Flipped = Defaults;
		const bool bWas = AquariaSettings::IsOn(Flipped, Setting);
		TestTrue(FString::Printf(TEXT("Switch %d flips either way"), Index), AquariaSettings::Step(Flipped, Setting, -1) && AquariaSettings::IsOn(Flipped, Setting) != bWas
			&& AquariaSettings::Step(Flipped, Setting, 1) && AquariaSettings::IsOn(Flipped, Setting) == bWas);
	}
	TestEqual(TEXT("Nine settings are switches"), Switches, 9);
	TestFalse(TEXT("A value is not a switch"), AquariaSettings::IsSwitch(EAquariaSetting::UiScale) || AquariaSettings::IsSwitch(EAquariaSetting::MessageSeconds));
	FAquariaSettings Settings;
	TestFalse(TEXT("A step of 0 changes nothing"), AquariaSettings::Step(Settings, EAquariaSetting::HighContrast, 0) || AquariaSettings::Step(Settings, EAquariaSetting::UiScale, 0));
	TestFalse(TEXT("Count is not a setting"), AquariaSettings::Step(Settings, EAquariaSetting::Count, 1));

	auto WalkToIn = [](FAquariaSettings& In, EAquariaSetting Setting, int32 Direction)
	{
		int32 Steps = 0;
		while (AquariaSettings::Step(In, Setting, Direction) && Steps < 100)
		{
			++Steps;
		}
		return Steps;
	};
	auto WalkTo = [&Settings, &WalkToIn](EAquariaSetting Setting, int32 Direction)
	{
		return WalkToIn(Settings, Setting, Direction);
	};
	TestTrue(TEXT("The interface grows by 10%"), AquariaSettings::Step(Settings, EAquariaSetting::UiScale, 1) && FMath::IsNearlyEqual(Settings.UiScale, 1.1, 1e-9));
	TestEqual(TEXT("...to 150% in four more steps"), WalkTo(EAquariaSetting::UiScale, 1), 4);
	TestTrue(TEXT("...where it stops"), FMath::IsNearlyEqual(Settings.UiScale, AquariaSettings::MaxUiScale, 1e-9)
		&& !AquariaSettings::CanStep(Settings, EAquariaSetting::UiScale, 1) && AquariaSettings::CanStep(Settings, EAquariaSetting::UiScale, -1));
	TestEqual(TEXT("It shrinks to 80% in seven steps"), WalkTo(EAquariaSetting::UiScale, -1), 7);
	TestTrue(TEXT("...where it stops"), FMath::IsNearlyEqual(Settings.UiScale, AquariaSettings::MinUiScale, 1e-9) && !AquariaSettings::CanStep(Settings, EAquariaSetting::UiScale, -1));
	Settings.UiScale = 1.05;
	FAquariaSettings Between = Settings;
	TestTrue(TEXT("Between two steps, up goes to the next one"), AquariaSettings::Step(Between, EAquariaSetting::UiScale, 1) && FMath::IsNearlyEqual(Between.UiScale, 1.1, 1e-9));
	Between = Settings;
	TestTrue(TEXT("...and down to the one before"), AquariaSettings::Step(Between, EAquariaSetting::UiScale, -1) && FMath::IsNearlyEqual(Between.UiScale, 1.0, 1e-9));

	TestTrue(TEXT("Text grows from normal to large"), AquariaSettings::Step(Settings, EAquariaSetting::TextSize, 1) && Settings.TextSize == EAquariaTextSize::Large);
	TestTrue(TEXT("...to larger, its end"), AquariaSettings::Step(Settings, EAquariaSetting::TextSize, 1) && Settings.TextSize == EAquariaTextSize::Larger
		&& !AquariaSettings::CanStep(Settings, EAquariaSetting::TextSize, 1));
	TestEqual(TEXT("It shrinks to small in three steps"), WalkTo(EAquariaSetting::TextSize, -1), 3);
	TestTrue(TEXT("...its end"), Settings.TextSize == EAquariaTextSize::Small && !AquariaSettings::CanStep(Settings, EAquariaSetting::TextSize, -1));
	TestTrue(TEXT("Each text size is larger than the one before"), AquariaSettings::GetTextScale(EAquariaTextSize::Small) < 1.0
		&& AquariaSettings::GetTextScale(EAquariaTextSize::Large) > 1.0 && AquariaSettings::GetTextScale(EAquariaTextSize::Larger) > AquariaSettings::GetTextScale(EAquariaTextSize::Large));
	TestEqual(TEXT("...and has a name"), AquariaSettings::GetTextSizeName(EAquariaTextSize::Larger).ToString(), FString(TEXT("Larger")));

	TestTrue(TEXT("The camera speeds up by a quarter"), AquariaSettings::Step(Settings, EAquariaSetting::CameraSpeed, 1) && FMath::IsNearlyEqual(Settings.CameraSpeed, 1.25, 1e-9));
	WalkTo(EAquariaSetting::CameraSpeed, 1);
	TestTrue(TEXT("...up to 300%"), FMath::IsNearlyEqual(Settings.CameraSpeed, AquariaSettings::MaxCameraSpeed, 1e-9));
	WalkTo(EAquariaSetting::CameraSpeed, -1);
	TestTrue(TEXT("...and down to 25%"), FMath::IsNearlyEqual(Settings.CameraSpeed, AquariaSettings::MinCameraSpeed, 1e-9));

	TestTrue(TEXT("Messages stay longer: 8 s to 12 s"), AquariaSettings::Step(Settings, EAquariaSetting::MessageSeconds, 1) && Settings.MessageSeconds == 12.0);
	TestEqual(TEXT("...then 20 s and 30 s, the end"), WalkTo(EAquariaSetting::MessageSeconds, 1), 2);
	TestTrue(TEXT("...at 30 s"), Settings.MessageSeconds == 30.0);
	TestEqual(TEXT("Down to 4 s in five steps"), WalkTo(EAquariaSetting::MessageSeconds, -1), 5);
	TestTrue(TEXT("...at 4 s"), Settings.MessageSeconds == 4.0);
	Settings.MessageSeconds = 5.0;
	Between = Settings;
	TestTrue(TEXT("A time between the presets goes up to the next one"), AquariaSettings::Step(Between, EAquariaSetting::MessageSeconds, 1) && Between.MessageSeconds == 6.0);
	Between = Settings;
	TestTrue(TEXT("...and down to the one before"), AquariaSettings::Step(Between, EAquariaSetting::MessageSeconds, -1) && Between.MessageSeconds == 4.0);

	// The sound (M26): volumes in tenths from 0 to 100%, a sound at the master volume times its own.
	TestTrue(TEXT("The volume goes up a tenth"), AquariaSettings::Step(Settings, EAquariaSetting::MasterVolume, 1) && FMath::IsNearlyEqual(Settings.MasterVolume, 0.9, 1e-9));
	TestEqual(TEXT("...to 100% in one more step"), WalkTo(EAquariaSetting::MasterVolume, 1), 1);
	TestTrue(TEXT("...where it stops"), Settings.MasterVolume == 1.0 && !AquariaSettings::CanStep(Settings, EAquariaSetting::MasterVolume, 1));
	for (const EAquariaSetting Volume : { EAquariaSetting::AmbienceVolume, EAquariaSetting::EquipmentVolume, EAquariaSetting::InterfaceVolume })
	{
		TestEqual(FString::Printf(TEXT("Volume %d goes down to 0 in ten steps"), static_cast<int32>(Volume)), WalkTo(Volume, -1), 10);
	}
	TestTrue(TEXT("...each stopping at 0"), Settings.AmbienceVolume == 0.0 && Settings.EquipmentVolume == 0.0 && Settings.InterfaceVolume == 0.0
		&& !AquariaSettings::CanStep(Settings, EAquariaSetting::InterfaceVolume, -1));
	TestFalse(TEXT("A volume is not a switch, Mute is"), AquariaSettings::IsSwitch(EAquariaSetting::MasterVolume) || !AquariaSettings::IsSwitch(EAquariaSetting::Mute));
	{
		FAquariaSettings Sound;
		Sound.MasterVolume = 0.5;
		Sound.AmbienceVolume = 0.4;
		Sound.EquipmentVolume = 1.0;
		Sound.InterfaceVolume = 0.0;
		TestTrue(TEXT("A sound plays at the master volume times its own"), FMath::IsNearlyEqual(AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Ambience), 0.2, 1e-9)
			&& AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Equipment) == 0.5 && AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Interface) == 0.0);
		Sound.bMuted = true;
		TestTrue(TEXT("Muted, nothing plays"), AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Equipment) == 0.0);
		Sound.bMuted = false;
		Sound.MasterVolume = std::numeric_limits<double>::quiet_NaN();
		Sound.EquipmentVolume = 3.0;
		TestTrue(TEXT("A volume not sanitized is kept within 0..1 (not a number: silent)"), AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Equipment) == 0.0);
		Sound.MasterVolume = 1.0;
		TestTrue(TEXT("...one above 1 is 1"), AquariaSettings::GetSoundVolume(Sound, EAquariaSoundCategory::Equipment) == 1.0);
	}

	// The graphics (M28): quality and anti-aliasing step through their names, the resolution scale
	// and the frame rate limit through their lists.
	{
		FAquariaSettings Graphics;
		TestTrue(TEXT("Quality steps from Auto to Low"), AquariaSettings::Step(Graphics, EAquariaSetting::GraphicsQuality, 1) && Graphics.GraphicsQuality == EAquariaGraphicsQuality::Low);
		TestEqual(TEXT("...to Epic in three more"), WalkToIn(Graphics, EAquariaSetting::GraphicsQuality, 1), 3);
		TestTrue(TEXT("...its end"), Graphics.GraphicsQuality == EAquariaGraphicsQuality::Epic && !AquariaSettings::CanStep(Graphics, EAquariaSetting::GraphicsQuality, 1));
		TestEqual(TEXT("...and back to Auto in four"), WalkToIn(Graphics, EAquariaSetting::GraphicsQuality, -1), 4);
		TestTrue(TEXT("Anti-aliasing steps Auto, TSR, TAA, FXAA, Off"), AquariaSettings::Step(Graphics, EAquariaSetting::AntiAliasing, 1) && Graphics.AntiAliasing == EAquariaAntiAliasing::Tsr
			&& WalkToIn(Graphics, EAquariaSetting::AntiAliasing, 1) == 3 && Graphics.AntiAliasing == EAquariaAntiAliasing::Off);
		TestTrue(TEXT("The resolution scale steps from Auto to 50%"), AquariaSettings::Step(Graphics, EAquariaSetting::ResolutionScale, 1) && Graphics.ResolutionScale == 50);
		TestEqual(TEXT("...to 100% in tenths"), WalkToIn(Graphics, EAquariaSetting::ResolutionScale, 1), 5);
		TestTrue(TEXT("...its end"), Graphics.ResolutionScale == 100 && !AquariaSettings::CanStep(Graphics, EAquariaSetting::ResolutionScale, 1));
		Graphics.ResolutionScale = 75;
		FAquariaSettings Off = Graphics;
		TestTrue(TEXT("A scale off the list goes up to the next one"), AquariaSettings::Step(Off, EAquariaSetting::ResolutionScale, 1) && Off.ResolutionScale == 80);
		Off = Graphics;
		TestTrue(TEXT("...and down to the one before"), AquariaSettings::Step(Off, EAquariaSetting::ResolutionScale, -1) && Off.ResolutionScale == 70);
		TestTrue(TEXT("The frame rate limit steps from 60 to 90"), AquariaSettings::Step(Graphics, EAquariaSetting::FrameRateLimit, 1) && Graphics.FrameRateLimit == 90);
		TestEqual(TEXT("...through 120 and 144 to none"), WalkToIn(Graphics, EAquariaSetting::FrameRateLimit, 1), 3);
		TestTrue(TEXT("...its end (none is above every limit)"), Graphics.FrameRateLimit == 0 && !AquariaSettings::CanStep(Graphics, EAquariaSetting::FrameRateLimit, 1));
		TestTrue(TEXT("...and down from none to 144"), AquariaSettings::Step(Graphics, EAquariaSetting::FrameRateLimit, -1) && Graphics.FrameRateLimit == 144);
		TestEqual(TEXT("...to 30, the lowest"), WalkToIn(Graphics, EAquariaSetting::FrameRateLimit, -1), 4);
		TestTrue(TEXT("Vertical sync is a switch"), AquariaSettings::IsSwitch(EAquariaSetting::VSync) && AquariaSettings::IsOn(FAquariaSettings(), EAquariaSetting::VSync));

		FAquariaSettings WildGraphics;
		WildGraphics.GraphicsQuality = static_cast<EAquariaGraphicsQuality>(9);
		WildGraphics.AntiAliasing = static_cast<EAquariaAntiAliasing>(7);
		WildGraphics.ResolutionScale = 20;
		WildGraphics.FrameRateLimit = -5;
		TArray<FString> GraphicsNotes;
		AquariaSettings::Sanitize(WildGraphics, &GraphicsNotes);
		TestTrue(TEXT("An unknown quality and method become Auto"), WildGraphics.GraphicsQuality == EAquariaGraphicsQuality::Auto && WildGraphics.AntiAliasing == EAquariaAntiAliasing::Auto
			&& AnyContains(GraphicsNotes, TEXT("graphics_quality is not a quality")) && AnyContains(GraphicsNotes, TEXT("anti_aliasing is not a method")));
		TestTrue(TEXT("A scale too small becomes 50%, a limit below 0 the default"), WildGraphics.ResolutionScale == 50 && WildGraphics.FrameRateLimit == 60
			&& AnyContains(GraphicsNotes, TEXT("resolution_scale 20 is outside")) && AnyContains(GraphicsNotes, TEXT("frame_rate_limit -5 is outside")));
		TestEqual(TEXT("...one note each"), GraphicsNotes.Num(), 4);
		WildGraphics.ResolutionScale = 0;
		WildGraphics.FrameRateLimit = 0;
		GraphicsNotes.Reset();
		AquariaSettings::Sanitize(WildGraphics, &GraphicsNotes);
		TestTrue(TEXT("Auto scale and no limit are kept"), WildGraphics.ResolutionScale == 0 && WildGraphics.FrameRateLimit == 0 && GraphicsNotes.IsEmpty());

		// The display (M31): an unknown window mode is borderless; a resolution must have both sides.
		FAquariaSettings WildDisplay;
		WildDisplay.WindowMode = static_cast<EAquariaWindowMode>(9);
		WildDisplay.Resolution = FIntPoint(1600, 0);
		TArray<FString> DisplayNotes;
		AquariaSettings::Sanitize(WildDisplay, &DisplayNotes);
		TestTrue(TEXT("An unknown window mode becomes borderless, a resolution without a height the largest"), WildDisplay.WindowMode == EAquariaWindowMode::Borderless
			&& WildDisplay.Resolution == FIntPoint::ZeroValue && DisplayNotes.Num() == 2 && AnyContains(DisplayNotes, TEXT("window_mode is not a window mode"))
			&& AnyContains(DisplayNotes, TEXT("resolution 1600x0 is not a resolution")));
		for (const FIntPoint Bad : { FIntPoint(-1280, 720), FIntPoint(20000, 1080) })
		{
			FAquariaSettings Odd;
			Odd.Resolution = Bad;
			DisplayNotes.Reset();
			AquariaSettings::Sanitize(Odd, &DisplayNotes);
			TestTrue(FString::Printf(TEXT("%dx%d is not a resolution either"), Bad.X, Bad.Y), Odd.Resolution == FIntPoint::ZeroValue && DisplayNotes.Num() == 1);
		}
		FAquariaSettings Kept;
		Kept.Resolution = FIntPoint(1024, 600);
		DisplayNotes.Reset();
		AquariaSettings::Sanitize(Kept, &DisplayNotes);
		TestTrue(TEXT("...while one the screen may not offer is kept (Resolve settles it)"), Kept.Resolution == FIntPoint(1024, 600) && DisplayNotes.IsEmpty());
	}

	// Out-of-range values are brought back, and say so.
	FAquariaSettings Wild;
	Wild.UiScale = 9.0;
	Wild.CameraSpeed = std::numeric_limits<double>::quiet_NaN();
	Wild.MessageSeconds = 1.0;
	Wild.TextSize = static_cast<EAquariaTextSize>(9);
	Wild.MasterVolume = -0.5;
	Wild.InterfaceVolume = std::numeric_limits<double>::infinity();
	TArray<FString> Notes;
	AquariaSettings::Sanitize(Wild, &Notes);
	TestTrue(TEXT("A size too large becomes the largest"), Wild.UiScale == AquariaSettings::MaxUiScale && AnyContains(Notes, TEXT("ui_scale 9 is outside")));
	TestTrue(TEXT("A speed that is not a number becomes the default"), Wild.CameraSpeed == Defaults.CameraSpeed && AnyContains(Notes, TEXT("camera_speed is not a number")));
	TestTrue(TEXT("A time too short becomes the shortest"), Wild.MessageSeconds == AquariaSettings::MinMessageSeconds && AnyContains(Notes, TEXT("message_seconds 1 is outside")));
	TestTrue(TEXT("An unknown text size becomes normal"), Wild.TextSize == EAquariaTextSize::Normal && AnyContains(Notes, TEXT("text_size is not a text size")));
	TestTrue(TEXT("A volume below 0 is 0, one that is not a number its default"), Wild.MasterVolume == 0.0 && Wild.InterfaceVolume == Defaults.InterfaceVolume
		&& AnyContains(Notes, TEXT("master_volume -0.5 is outside")) && AnyContains(Notes, TEXT("interface_volume is not a number")));
	TestEqual(TEXT("...one note each"), Notes.Num(), 6);
	Notes.Reset();
	FAquariaSettings Fine = MakeChanged();
	AquariaSettings::Sanitize(Fine, &Notes);
	TestTrue(TEXT("Valid settings are kept without a note"), Fine == MakeChanged() && Notes.IsEmpty());

	// The file: every value comes back.
	const FAquariaSettings Changed = MakeChanged();
	const FString Json = AquariaSettings::ToJson(Changed);
	TestTrue(TEXT("The file names its version and its values"), Json.Contains(TEXT("\"version\": 4")) && Json.Contains(TEXT("\"text_size\": \"larger\"")) && Json.Contains(TEXT("\"ui_scale\""))
		&& Json.Contains(TEXT("\"window_mode\": \"windowed\"")) && Json.Contains(TEXT("\"resolution\": \"1600x900\""))
		&& Json.Contains(TEXT("\"master_volume\"")) && Json.Contains(TEXT("\"muted\": true")) && Json.Contains(TEXT("\"graphics_quality\": \"medium\""))
		&& Json.Contains(TEXT("\"anti_aliasing\": \"fxaa\"")) && Json.Contains(TEXT("\"resolution_scale\": 80")) && Json.Contains(TEXT("\"frame_rate_limit\": 144")) && Json.Contains(TEXT("\"vsync\": false")));
	FAquariaSettings Read;
	Notes.Reset();
	TestTrue(TEXT("It reads back"), AquariaSettings::FromJson(Json, Read, Notes));
	TestTrue(TEXT("...every setting as written"), Read == Changed);
	TestTrue(TEXT("...without a note"), Notes.IsEmpty());
	Notes.Reset();
	TestTrue(TEXT("So do the defaults"), AquariaSettings::FromJson(AquariaSettings::ToJson(Defaults), Read, Notes) && Read == Defaults && Notes.IsEmpty());
	TestTrue(TEXT("...the largest resolution written as a word"), AquariaSettings::ToJson(Defaults).Contains(TEXT("\"resolution\": \"largest\""))
		&& AquariaSettings::ToJson(Defaults).Contains(TEXT("\"window_mode\": \"borderless\"")));

	auto ReadOnly = [&](const TCHAR* Text, FAquariaSettings& Out, TArray<FString>& OutNotes)
	{
		Out = Changed;
		OutNotes.Reset();
		return AquariaSettings::FromJson(Text, Out, OutNotes);
	};
	TestFalse(TEXT("A file that is not JSON is not used"), ReadOnly(TEXT("volume=11"), Read, Notes));
	TestTrue(TEXT("...the defaults are, and it says why"), Read == Defaults && AnyContains(Notes, TEXT("is not JSON")));
	TestFalse(TEXT("Nor is one without a version"), ReadOnly(TEXT("{ \"ui_scale\": 1.2 }"), Read, Notes));
	TestTrue(TEXT("...which says so"), Read == Defaults && AnyContains(Notes, TEXT("has no version")));
	TestFalse(TEXT("Nor one with a broken version"), ReadOnly(TEXT("{ \"version\": 1.5 }"), Read, Notes) || ReadOnly(TEXT("{ \"version\": \"1\" }"), Read, Notes)
		|| ReadOnly(TEXT("{ \"version\": 0 }"), Read, Notes));
	TestFalse(TEXT("Nor one from a later game"), ReadOnly(TEXT("{ \"version\": 5, \"ui_scale\": 1.2 }"), Read, Notes));
	TestTrue(TEXT("...which says so"), Read == Defaults && AnyContains(Notes, TEXT("is of version 5, from a later version")));

	TestTrue(TEXT("A file of this version missing values is used"), ReadOnly(TEXT("{ \"version\": 1, \"ui_scale\": 1.3, \"day_reports\": false }"), Read, Notes));
	TestTrue(TEXT("...with what it has"), FMath::IsNearlyEqual(Read.UiScale, 1.3, 1e-9) && !Read.bDayReports);
	TestTrue(TEXT("...and the defaults for the rest"), Read.TextSize == EAquariaTextSize::Normal && Read.MessageSeconds == 8.0 && Read.bGoalMessages && !Read.bHighContrast);
	TestEqual(TEXT("...noting each one missing"), Notes.Num(), 9);
	TestTrue(TEXT("...by name"), AnyContains(Notes, TEXT("text_size is missing")) && AnyContains(Notes, TEXT("wear_warnings is missing")));
	TestTrue(TEXT("A version 1 file, from before the sound, has the sound at its defaults"), Read.MasterVolume == Defaults.MasterVolume && Read.InterfaceVolume == Defaults.InterfaceVolume && !Read.bMuted);
	TestFalse(TEXT("...without a note for it"), AnyContains(Notes, TEXT("volume")) || AnyContains(Notes, TEXT("muted")));

	const FString Version1 = TEXT("{ \"version\": 1, \"ui_scale\": 1.2, \"text_size\": \"large\", \"high_contrast\": true, \"camera_speed\": 0.5, \"invert_camera_y\": false,"
		" \"reduced_motion\": false, \"message_seconds\": 12, \"day_reports\": true, \"goal_messages\": false, \"feeding_reports\": true, \"wear_warnings\": true }");
	TestTrue(TEXT("A whole version 1 file is read"), ReadOnly(*Version1, Read, Notes));
	TestTrue(TEXT("...without a note"), Notes.IsEmpty());
	TestTrue(TEXT("...its settings kept"), FMath::IsNearlyEqual(Read.UiScale, 1.2, 1e-9) && Read.TextSize == EAquariaTextSize::Large && Read.bHighContrast && !Read.bGoalMessages);
	TestTrue(TEXT("...and the sound at its defaults"), Read.MasterVolume == 0.8 && Read.AmbienceVolume == 1.0 && Read.EquipmentVolume == 1.0 && !Read.bMuted);
	TestTrue(TEXT("...and the graphics at theirs"), Read.GraphicsQuality == EAquariaGraphicsQuality::Auto && Read.FrameRateLimit == 60 && Read.bVSync);
	TestTrue(TEXT("...and the display at its own"), Read.WindowMode == EAquariaWindowMode::Borderless && Read.Resolution == FIntPoint::ZeroValue);
	TestTrue(TEXT("Written again, it is version 4 with the sound, the graphics and the display"), AquariaSettings::ToJson(Read).Contains(TEXT("\"version\": 4"))
		&& AquariaSettings::ToJson(Read).Contains(TEXT("\"interface_volume\"")) && AquariaSettings::ToJson(Read).Contains(TEXT("\"graphics_quality\": \"auto\""))
		&& AquariaSettings::ToJson(Read).Contains(TEXT("\"window_mode\": \"borderless\"")));

	TestTrue(TEXT("A version 2 file missing the sound is used"), ReadOnly(TEXT("{ \"version\": 2, \"master_volume\": 0.3 }"), Read, Notes));
	TestTrue(TEXT("...with what it has"), FMath::IsNearlyEqual(Read.MasterVolume, 0.3, 1e-9) && Read.AmbienceVolume == 1.0);
	TestTrue(TEXT("...noting the sound missing too"), Notes.Num() == 15 && AnyContains(Notes, TEXT("ambience_volume is missing")) && AnyContains(Notes, TEXT("muted is missing")));
	TestTrue(TEXT("A volume out of range is brought within it"), ReadOnly(TEXT("{ \"version\": 2, \"equipment_volume\": 4, \"muted\": \"yes\" }"), Read, Notes)
		&& Read.EquipmentVolume == 1.0 && !Read.bMuted && AnyContains(Notes, TEXT("equipment_volume 4 is outside")) && AnyContains(Notes, TEXT("muted is not true or false")));
	TestFalse(TEXT("...and a version 2 file, from before the graphics settings, notes nothing about them"), AnyContains(Notes, TEXT("graphics")) || AnyContains(Notes, TEXT("vsync")));

	// Version 3 (M28): the graphics, read and checked.
	TestTrue(TEXT("A version 3 file with wrong graphics values is used"), ReadOnly(TEXT("{ \"version\": 3, \"graphics_quality\": \"ultra\", \"anti_aliasing\": 2, \"resolution_scale\": 72.6,"
		" \"frame_rate_limit\": 1000, \"vsync\": false }"), Read, Notes));
	TestTrue(TEXT("...an unknown quality and a method that is not a name become Auto"), Read.GraphicsQuality == EAquariaGraphicsQuality::Auto && Read.AntiAliasing == EAquariaAntiAliasing::Auto
		&& AnyContains(Notes, TEXT("graphics_quality is not one of auto, low, medium, high, epic")) && AnyContains(Notes, TEXT("anti_aliasing is not one of auto, tsr, taa, fxaa, off")));
	TestTrue(TEXT("...a scale is rounded to a whole percent, a limit too high brought down"), Read.ResolutionScale == 73 && Read.FrameRateLimit == AquariaSettings::MaxFrameRateLimit
		&& AnyContains(Notes, TEXT("resolution_scale 72.6 is not a whole number")) && AnyContains(Notes, TEXT("frame_rate_limit 1000 is outside")));
	TestTrue(TEXT("...and the switch kept"), !Read.bVSync);
	TestFalse(TEXT("...and a version 3 file, from before the display settings, notes nothing about them"), AnyContains(Notes, TEXT("window_mode")) || AnyContains(Notes, TEXT("resolution is")));

	// Version 4 (M31): the window mode and the resolution, read and checked.
	TestTrue(TEXT("A version 4 file with a window and a resolution is read"), ReadOnly(TEXT("{ \"version\": 4, \"window_mode\": \"fullscreen\", \"resolution\": \"2560x1440\" }"), Read, Notes)
		&& Read.WindowMode == EAquariaWindowMode::Fullscreen && Read.Resolution == FIntPoint(2560, 1440));
	TestTrue(TEXT("...and \"largest\" is (0, 0)"), ReadOnly(TEXT("{ \"version\": 4, \"window_mode\": \"windowed\", \"resolution\": \"largest\" }"), Read, Notes)
		&& Read.WindowMode == EAquariaWindowMode::Windowed && Read.Resolution == FIntPoint::ZeroValue && !AnyContains(Notes, TEXT("window_mode")) && !AnyContains(Notes, TEXT("resolution is")));
	for (const TCHAR* Bad : { TEXT("\"1920 x 1080\""), TEXT("\"1920X1080\""), TEXT("\"-1x5\""), TEXT("\"1920x\""), TEXT("\"x1080\""), TEXT("\"123456x1\""), TEXT("1920"), TEXT("\"screen\"") })
	{
		const FString File = FString::Printf(TEXT("{ \"version\": 4, \"window_mode\": \"maximised\", \"resolution\": %s }"), Bad);
		TestTrue(FString::Printf(TEXT("A wrong window mode and resolution %s are read as the defaults, each noted"), Bad), ReadOnly(*File, Read, Notes)
			&& Read.WindowMode == EAquariaWindowMode::Borderless && Read.Resolution == FIntPoint::ZeroValue
			&& AnyContains(Notes, TEXT("window_mode is not one of borderless, fullscreen, windowed")) && AnyContains(Notes, TEXT("resolution is not WIDTHxHEIGHT")));
	}
	TestTrue(TEXT("A version 4 file without them notes both missing"), ReadOnly(TEXT("{ \"version\": 4 }"), Read, Notes) && AnyContains(Notes, TEXT("window_mode is missing"))
		&& AnyContains(Notes, TEXT("resolution is missing")));

	TestTrue(TEXT("A file with wrong values is used"), ReadOnly(TEXT("{ \"version\": 1, \"ui_scale\": \"big\", \"text_size\": \"huge\", \"high_contrast\": 1, \"camera_speed\": 7,"
		" \"invert_camera_y\": true, \"reduced_motion\": false, \"message_seconds\": 12, \"day_reports\": true, \"goal_messages\": true, \"feeding_reports\": \"no\", \"wear_warnings\": true }"), Read, Notes));
	TestTrue(TEXT("...keeping the right ones"), Read.bInvertCameraY && Read.MessageSeconds == 12.0);
	TestTrue(TEXT("...with defaults for the wrong ones"), Read.UiScale == 1.0 && Read.TextSize == EAquariaTextSize::Normal && !Read.bHighContrast && Read.bFeedingReports);
	TestTrue(TEXT("...and the largest speed for one too fast"), Read.CameraSpeed == AquariaSettings::MaxCameraSpeed);
	TestTrue(TEXT("...each noted"), Notes.Num() == 5 && AnyContains(Notes, TEXT("ui_scale is not a number")) && AnyContains(Notes, TEXT("text_size is not small, normal, large or larger"))
		&& AnyContains(Notes, TEXT("high_contrast is not true or false")) && AnyContains(Notes, TEXT("camera_speed 7 is outside")) && AnyContains(Notes, TEXT("feeding_reports is not true or false")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsGraphicsTest, "Aquaria.Settings.Graphics", AquariaTest::Flags)

bool FAquariaSettingsGraphicsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	const FAquariaSettings Defaults;
	// Auto, by the graphics card (measured on an integrated one: only FXAA held 60 FPS; TSR cost several times the rest).
	const FAquariaGraphicsPlan Integrated = AquariaGraphics::Resolve(Defaults, /*bIntegratedGpu*/ true);
	TestTrue(TEXT("On a built-in chip Auto is Low (level 0) with FXAA (method 1)"), Integrated.QualityLevel == 0 && Integrated.ChosenQuality == EAquariaGraphicsQuality::Low
		&& Integrated.AntiAliasingMethod == 1 && Integrated.ChosenAntiAliasing == EAquariaAntiAliasing::Fxaa);
	const FAquariaGraphicsPlan Card = AquariaGraphics::Resolve(Defaults, false);
	TestTrue(TEXT("...on a graphics card High (level 2) with TSR (method 4)"), Card.QualityLevel == 2 && Card.ChosenQuality == EAquariaGraphicsQuality::High
		&& Card.AntiAliasingMethod == 4 && Card.ChosenAntiAliasing == EAquariaAntiAliasing::Tsr);
	TestTrue(TEXT("...either way the quality's own resolution, 60 frames a second, vertical sync"), Card.ResolutionScale == 0 && Card.MaxFps == 60 && Card.bVSync
		&& Integrated.ResolutionScale == 0 && Integrated.MaxFps == 60);

	const FAquariaGraphicsPlan Chosen = AquariaGraphics::Resolve(MakeChanged(), true);
	TestTrue(TEXT("A chosen quality and method are used whatever the card"), Chosen.QualityLevel == 1 && Chosen.ChosenQuality == EAquariaGraphicsQuality::Medium
		&& Chosen.AntiAliasingMethod == 1 && Chosen.ChosenAntiAliasing == EAquariaAntiAliasing::Fxaa);
	TestTrue(TEXT("...with its scale, limit and switch"), Chosen.ResolutionScale == 80 && Chosen.MaxFps == 144 && !Chosen.bVSync);
	TestTrue(TEXT("Each level maps to the engine's: Low 0 .. Epic 3"), [&]()
	{
		for (int32 Level = 0; Level < 4; ++Level)
		{
			FAquariaSettings At;
			At.GraphicsQuality = static_cast<EAquariaGraphicsQuality>(Level + 1);
			if (AquariaGraphics::Resolve(At, Level % 2 == 0).QualityLevel != Level)
			{
				return false;
			}
		}
		return true;
	}());
	TestTrue(TEXT("Methods map to r.AntiAliasingMethod: off 0, FXAA 1, TAA 2, TSR 4"), AquariaGraphics::GetAntiAliasingMethod(EAquariaAntiAliasing::Off) == 0
		&& AquariaGraphics::GetAntiAliasingMethod(EAquariaAntiAliasing::Fxaa) == 1 && AquariaGraphics::GetAntiAliasingMethod(EAquariaAntiAliasing::Taa) == 2
		&& AquariaGraphics::GetAntiAliasingMethod(EAquariaAntiAliasing::Tsr) == 4);
	FAquariaSettings Unsanitized;
	Unsanitized.ResolutionScale = 500;
	Unsanitized.FrameRateLimit = -3;
	const FAquariaGraphicsPlan Kept = AquariaGraphics::Resolve(Unsanitized, false);
	TestTrue(TEXT("Values not sanitized are kept within range: 100%, no limit below 0"), Kept.ResolutionScale == 100 && Kept.MaxFps == 0);
	TestTrue(TEXT("The same settings give the same plan; another, another"), AquariaGraphics::Resolve(Defaults, true) == Integrated && !(Integrated == Card));
	TestFalse(TEXT("Graphics are not applied while tests run (nor in the editor)"), UAquariaSettingsSubsystem::AppliesGraphics());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsGraphicsApplyTest, "Aquaria.Settings.GraphicsApply", AquariaTest::Flags)

bool FAquariaSettingsGraphicsApplyTest::RunTest(const FString& Parameters)
{
	// Applies a plan to this (test) editor's renderer, as the game applies the player's, and puts
	// back what was there after. The settings subsystem never applies one while tests run.
	IConsoleManager& Console = IConsoleManager::Get();
	IConsoleVariable* Method = Console.FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	IConsoleVariable* VSync = Console.FindConsoleVariable(TEXT("r.VSync"));
	IConsoleVariable* MaxFps = Console.FindConsoleVariable(TEXT("t.MaxFPS"));
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!TestTrue(TEXT("The renderer's settings and the engine's user settings exist"), Method && VSync && MaxFps && User))
	{
		return false;
	}
	// The game's engine validated its user settings at start (applying them); so do they here, or
	// applying them again below would first reset them to their defaults.
	User->ValidateSettings();
	const Scalability::FQualityLevels SavedLevels = Scalability::GetQualityLevels();
	const int32 SavedMethod = Method->GetInt();
	const int32 SavedVSync = VSync->GetInt();
	const float SavedMaxFps = MaxFps->GetFloat();
	const float SavedUserLimit = User->GetFrameRateLimit();
	const bool bSavedUserVSync = User->IsVSyncEnabled();
	const TArray<int32> SavedUserGroups = { User->GetViewDistanceQuality(), User->GetShadowQuality(), User->GetGlobalIlluminationQuality(), User->GetReflectionQuality(),
		User->GetAntiAliasingQuality(), User->GetTextureQuality(), User->GetVisualEffectQuality(), User->GetPostProcessingQuality(), User->GetFoliageQuality(),
		User->GetShadingQuality(), User->GetLandscapeQuality() };
	ON_SCOPE_EXIT
	{
		Scalability::SetQualityLevels(SavedLevels, /*bForce*/ true);
		Method->Set(SavedMethod, ECVF_SetByCode);
		VSync->Set(SavedVSync, ECVF_SetByCode);
		MaxFps->Set(SavedMaxFps, ECVF_SetByCode);
		User->SetFrameRateLimit(SavedUserLimit);
		User->SetVSyncEnabled(bSavedUserVSync);
		User->SetViewDistanceQuality(SavedUserGroups[0]);
		User->SetShadowQuality(SavedUserGroups[1]);
		User->SetGlobalIlluminationQuality(SavedUserGroups[2]);
		User->SetReflectionQuality(SavedUserGroups[3]);
		User->SetAntiAliasingQuality(SavedUserGroups[4]);
		User->SetTextureQuality(SavedUserGroups[5]);
		User->SetVisualEffectQuality(SavedUserGroups[6]);
		User->SetPostProcessingQuality(SavedUserGroups[7]);
		User->SetFoliageQuality(SavedUserGroups[8]);
		User->SetShadingQuality(SavedUserGroups[9]);
		User->SetLandscapeQuality(SavedUserGroups[10]);
		if (SavedLevels.ResolutionQuality > 0.0f)
		{
			User->SetResolutionScaleValueEx(SavedLevels.ResolutionQuality);
		}
	};

	FAquariaGraphicsPlan Plan;
	Plan.QualityLevel = 0;
	Plan.AntiAliasingMethod = 1;
	Plan.ResolutionScale = 60;
	Plan.MaxFps = 30;
	Plan.bVSync = false;
	auto RendererHasPlan = [&]()
	{
		const Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
		return Levels.ShadowQuality == 0 && Levels.PostProcessQuality == 0 && FMath::IsNearlyEqual(Levels.ResolutionQuality, 60.0f)
			&& Method->GetInt() == 1 && VSync->GetInt() == 0 && FMath::IsNearlyEqual(MaxFps->GetFloat(), 30.0f);
	};
	AquariaGraphics::Apply(Plan);
	TestTrue(TEXT("Applied: Low, 60% resolution, FXAA, 30 FPS, no vertical sync"), RendererHasPlan());
	// (Its overall level reads -1 with a resolution scale other than the level's own: the groups are compared one by one.)
	auto UserHasPlan = [User]()
	{
		float Normalized = 0.0f, Scale = 0.0f, MinScale = 0.0f, MaxScale = 0.0f;
		User->GetResolutionScaleInformationEx(Normalized, Scale, MinScale, MaxScale);
		return User->GetShadowQuality() == 0 && User->GetPostProcessingQuality() == 0 && User->GetViewDistanceQuality() == 0 && FMath::IsNearlyEqual(Scale, 60.0f)
			&& FMath::IsNearlyEqual(User->GetFrameRateLimit(), 30.0f) && !User->IsVSyncEnabled();
	};
	TestTrue(TEXT("...and the engine's user settings hold the same"), UserHasPlan());

	// What Alt+Enter and F11 do after changing the window: the engine applies its user settings again.
	User->ApplyNonResolutionSettings();
	TestTrue(TEXT("The engine applying its user settings again (Alt+Enter, F11) keeps the plan"), RendererHasPlan());

	// A capture run's plan goes over the player's, and leaves the engine's user settings alone.
	FAquariaGraphicsPlan Capture = Plan;
	Capture.QualityLevel = 3;
	Capture.ResolutionScale = 0;
	Capture.MaxFps = 0;
	AquariaGraphics::Apply(Capture, EAquariaGraphicsApply::Override);
	TestTrue(TEXT("An override sets the renderer (Epic, its own 100%, no limit)"), Scalability::GetQualityLevels().ShadowQuality == 3
		&& FMath::IsNearlyEqual(Scalability::GetQualityLevels().ResolutionQuality, 100.0f) && FMath::IsNearlyEqual(MaxFps->GetFloat(), 0.0f));
	TestTrue(TEXT("...and leaves the engine's user settings as they were"), UserHasPlan());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsSubsystemTest, "Aquaria.Settings.Subsystem", AquariaTest::Flags)

bool FAquariaSettingsSubsystemTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	AddExpectedMessagePlain(TEXT("is not JSON"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("from a later version of the game"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Settings: could not write"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSettingsSubsystem* Subsystem = UAquariaSettingsSubsystem::Find(World.Get());
	if (!TestNotNull(TEXT("The game instance keeps the settings"), Subsystem))
	{
		World.End(*this);
		return false;
	}
	TestTrue(TEXT("Find takes any object of the world"), UAquariaSettingsSubsystem::Find(World.Get()->GetWorldSettings()) == Subsystem);
	TestNull(TEXT("...and gives nothing without one"), UAquariaSettingsSubsystem::Find(nullptr));
	int32 Broadcasts = 0;
	FAquariaSettings Broadcast;
	// Removed before the world (and its game instance) goes.
	const FDelegateHandle Handle = Subsystem->OnSettingsChanged.AddLambda([&](const FAquariaSettings& Settings) { ++Broadcasts; Broadcast = Settings; });

	// Tests neither read nor write the player's file.
	const FString PlayerFile = Subsystem->GetFilePath();
	const FDateTime PlayerStamp = IFileManager::Get().GetTimeStamp(*PlayerFile);
	TestFalse(TEXT("A test does not use the player's settings file"), Subsystem->UsesFile());
	TestTrue(TEXT("...so it starts from the defaults"), Subsystem->GetSettings() == FAquariaSettings() && Subsystem->GetLoadNotes().IsEmpty());
	TestTrue(TEXT("The player's file is in the project's Saved folder"), PlayerFile.EndsWith(TEXT("Saved/Settings/settings.json")));
	TestTrue(TEXT("A step changes a setting"), Subsystem->StepSetting(EAquariaSetting::UiScale, 1) && FMath::IsNearlyEqual(Subsystem->GetSettings().UiScale, 1.1, 1e-9));
	TestTrue(TEXT("...and says so"), Broadcasts == 1 && Broadcast == Subsystem->GetSettings());
	TestTrue(TEXT("...without touching the player's file"), IFileManager::Get().GetTimeStamp(*PlayerFile) == PlayerStamp && !Subsystem->DidLastWriteFail());
	TestFalse(TEXT("Setting the same settings changes nothing"), Subsystem->SetSettings(Subsystem->GetSettings()));
	TestEqual(TEXT("...and says nothing"), Broadcasts, 1);
	FAquariaSettings Wild = Subsystem->GetSettings();
	Wild.UiScale = 40.0;
	TestTrue(TEXT("Settings out of range are brought into it"), Subsystem->SetSettings(Wild) && Subsystem->GetSettings().UiScale == AquariaSettings::MaxUiScale);

	// A folder of its own: written, and read back.
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SettingsTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	Broadcasts = 0;
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("Another folder is read at once: without a file, the defaults"), Subsystem->UsesFile() && Subsystem->GetSettings() == FAquariaSettings() && Subsystem->GetLoadNotes().IsEmpty());
	TestEqual(TEXT("...which is a change, said"), Broadcasts, 1);
	TestFalse(TEXT("Nothing is written by reading"), IFileManager::Get().FileExists(*Subsystem->GetFilePath()));
	TestTrue(TEXT("A change is written"), Subsystem->StepSetting(EAquariaSetting::HighContrast, 1) && IFileManager::Get().FileExists(*Subsystem->GetFilePath()));
	TestFalse(TEXT("...in full, with no temporary file left"), IFileManager::Get().FileExists(*(Subsystem->GetFilePath() + TEXT(".tmp"))) || Subsystem->DidLastWriteFail());
	TestTrue(TEXT("Another change too"), Subsystem->StepSetting(EAquariaSetting::MessageSeconds, 1) && Subsystem->StepSetting(EAquariaSetting::DayReports, 1));
	FString Written;
	FAquariaSettings FromFile;
	TArray<FString> Notes;
	TestTrue(TEXT("The file holds the settings"), FFileHelper::LoadFileToString(Written, *Subsystem->GetFilePath()) && AquariaSettings::FromJson(Written, FromFile, Notes)
		&& FromFile == Subsystem->GetSettings() && FromFile.bHighContrast && FromFile.MessageSeconds == 12.0 && !FromFile.bDayReports);
	const FAquariaSettings Kept = Subsystem->GetSettings();
	Subsystem->SetDirectoryOverride(FString());
	TestTrue(TEXT("Back to the test's own: the defaults"), !Subsystem->UsesFile() && Subsystem->GetSettings() == FAquariaSettings());
	Broadcasts = 0;
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("The written file is read back"), Subsystem->GetSettings() == Kept && Subsystem->GetLoadNotes().IsEmpty() && Broadcasts == 1);
	Subsystem->SetDirectoryOverride(Directory);
	TestEqual(TEXT("Reading the same file again changes nothing"), Broadcasts, 1);

	TestTrue(TEXT("Reset puts every setting back"), Subsystem->ResetToDefaults() && Subsystem->GetSettings() == FAquariaSettings() && Broadcasts == 2);
	TestTrue(TEXT("...in the file too"), FFileHelper::LoadFileToString(Written, *Subsystem->GetFilePath()) && AquariaSettings::FromJson(Written, FromFile, Notes) && FromFile == FAquariaSettings());
	TestFalse(TEXT("A second reset has nothing to do"), Subsystem->ResetToDefaults());

	// Files it cannot use: the defaults, the reason, and the file left as it is.
	const FString Path = Subsystem->GetFilePath();
	TestTrue(TEXT("A broken file is put in place"), FFileHelper::SaveStringToFile(TEXT("not settings"), *Path));
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("A broken file gives the defaults"), Subsystem->GetSettings() == FAquariaSettings() && AnyContains(Subsystem->GetLoadNotes(), TEXT("is not JSON")));
	TestTrue(TEXT("...and stays as it is"), FFileHelper::LoadFileToString(Written, *Path) && Written == TEXT("not settings"));
	TestTrue(TEXT("A file from a later game is put in place"), FFileHelper::SaveStringToFile(TEXT("{ \"version\": 99, \"ui_scale\": 1.5 }"), *Path));
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("It is not used either"), Subsystem->GetSettings() == FAquariaSettings() && AnyContains(Subsystem->GetLoadNotes(), TEXT("version 99")));
	TestTrue(TEXT("...nor changed"), FFileHelper::LoadFileToString(Written, *Path) && Written.Contains(TEXT("99")));
	TestTrue(TEXT("A file with one bad value is put in place"), FFileHelper::SaveStringToFile(TEXT("{ \"version\": 1, \"ui_scale\": 7 }"), *Path));
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("It is used, the value brought into range"), Subsystem->GetSettings().UiScale == AquariaSettings::MaxUiScale && AnyContains(Subsystem->GetLoadNotes(), TEXT("ui_scale 7 is outside")));
	TestTrue(TEXT("A change writes over it"), Subsystem->StepSetting(EAquariaSetting::UiScale, -1) && FFileHelper::LoadFileToString(Written, *Path)
		&& AquariaSettings::FromJson(Written, FromFile, Notes) && FMath::IsNearlyEqual(FromFile.UiScale, 1.4, 1e-9));
	TestTrue(TEXT("...after which what was wrong with the old file is no longer shown"), Subsystem->GetLoadNotes().IsEmpty());

	// A write cut short after the move deleted the old file leaves only the .tmp: it is read instead.
	FAquariaSettings Interrupted;
	Interrupted.bHighContrast = true;
	Interrupted.UiScale = 1.2;
	const FString Temporary = Path + TEXT(".tmp");
	TestTrue(TEXT("Only a .tmp is left"), IFileManager::Get().Delete(*Path) && FFileHelper::SaveStringToFile(AquariaSettings::ToJson(Interrupted), *Temporary));
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("...and it is read in place of the file"), Subsystem->GetSettings() == Interrupted && Subsystem->GetLoadNotes().IsEmpty());
	TestTrue(TEXT("The next change writes the file, taking the .tmp's place"), Subsystem->StepSetting(EAquariaSetting::DayReports, 1)
		&& IFileManager::Get().FileExists(*Path) && !IFileManager::Get().FileExists(*Temporary));
	TestTrue(TEXT("With both there, the file is read, not the .tmp"), FFileHelper::SaveStringToFile(AquariaSettings::ToJson(FAquariaSettings()), *Temporary));
	Subsystem->SetDirectoryOverride(Directory);
	TestTrue(TEXT("...so the settings are the file's"), Subsystem->GetSettings().bHighContrast && !Subsystem->GetSettings().bDayReports);

	// A folder that cannot be written: the change applies for the session, and says so.
	const FString Blocker = FPaths::Combine(Directory, TEXT("NotAFolder"));
	TestTrue(TEXT("A file stands where the folder would be"), FFileHelper::SaveStringToFile(TEXT("x"), *Blocker));
	Subsystem->SetDirectoryOverride(Blocker);
	TestTrue(TEXT("A change that cannot be written still applies"), Subsystem->StepSetting(EAquariaSetting::ReducedMotion, 1) && Subsystem->GetSettings().bReducedMotion);
	TestTrue(TEXT("...and the failure is known"), Subsystem->DidLastWriteFail());
	const FAquariaSettingsView View = AquariaSettingsView::Build(Subsystem->GetSettings(), Subsystem->GetLoadNotes(), true, Subsystem->DidLastWriteFail());
	TestTrue(TEXT("...and shown"), AnyContains(View.Problems, TEXT("could not be written")));
	Subsystem->OnSettingsChanged.Remove(Handle);
	World.End(*this);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudThemeTest, "Aquaria.UI.HudTheme", AquariaTest::Flags)

bool FAquariaHudThemeTest::RunTest(const FString& Parameters)
{
	using AquariaHudTheme::ContrastRatio;
	TestEqual(TEXT("White on black is 21:1"), ContrastRatio(FLinearColor::White, FLinearColor::Black), 21.0, 1e-9);
	TestEqual(TEXT("A colour on itself is 1:1"), ContrastRatio(FLinearColor(0.3f, 0.5f, 0.2f), FLinearColor(0.3f, 0.5f, 0.2f)), 1.0, 1e-9);
	TestEqual(TEXT("Either order"), ContrastRatio(FLinearColor::Black, FLinearColor::White), 21.0, 1e-9);
	TestTrue(TEXT("Half white over black is mid grey"), AquariaHudTheme::Over(FLinearColor(1.0f, 1.0f, 1.0f, 0.5f), FLinearColor::Black).Equals(FLinearColor(0.5f, 0.5f, 0.5f, 1.0f)));

	const FAquariaHudPalette& High = AquariaHudTheme::HighContrast();
	const FAquariaHudPalette& Standard = AquariaHudTheme::Standard();
	TestTrue(TEXT("Get picks the palette"), &AquariaHudTheme::Get(true) == &High && &AquariaHudTheme::Get(false) == &Standard);
	TestTrue(TEXT("The standard look is the one before M24"), Standard.Surface.Equals(FLinearColor(0.012f, 0.035f, 0.065f, 0.84f)) && !Standard.bHighContrast && !Standard.bSolidBadges
		&& Standard.Outline.A == 0.0f);
	TestTrue(TEXT("High contrast panels and cards are opaque, so the scene behind does not lower the contrast"), High.Surface.A == 1.0f && High.Card.A == 1.0f && High.bHighContrast);
	TestTrue(TEXT("...and its buttons and cards are outlined"), High.Outline.A == 1.0f && High.bSolidBadges);

	struct FNamed { const TCHAR* Name; FLinearColor Color; };
	const FNamed Foregrounds[] = { { TEXT("text"), High.Text }, { TEXT("labels"), High.DimText }, { TEXT("advice"), High.Advice }, { TEXT("titles"), High.Accent },
		{ TEXT("safe"), High.Safe }, { TEXT("caution"), High.Caution }, { TEXT("danger"), High.Danger }, { TEXT("unknown"), High.Unknown } };
	const FNamed Backgrounds[] = { { TEXT("panel"), High.Surface }, { TEXT("card"), High.Card } };
	for (const FNamed& Background : Backgrounds)
	{
		for (const FNamed& Foreground : Foregrounds)
		{
			const double Ratio = ContrastRatio(Foreground.Color, Background.Color);
			TestTrue(FString::Printf(TEXT("High contrast %s on a %s is at least 7:1 (%.2f)"), Foreground.Name, Background.Name, Ratio), Ratio >= 7.0);
		}
	}
	const FNamed Buttons[] = { { TEXT("normal"), High.ButtonNormal }, { TEXT("hovered"), High.ButtonHovered }, { TEXT("pressed"), High.ButtonPressed },
		{ TEXT("active"), High.ButtonActive }, { TEXT("armed"), High.ButtonArmed } };
	for (const FNamed& Button : Buttons)
	{
		const double Ratio = ContrastRatio(High.Text, Button.Color);
		TestTrue(FString::Printf(TEXT("High contrast text on a %s button is at least 4.5:1 (%.2f)"), Button.Name, Ratio), Ratio >= 4.5);
	}
	TestTrue(TEXT("A disabled button's label still reads"), ContrastRatio(High.DimText, High.ButtonDisabled) >= 4.5);
	for (const FNamed& Band : { FNamed{ TEXT("safe"), High.Safe }, FNamed{ TEXT("caution"), High.Caution }, FNamed{ TEXT("danger"), High.Danger }, FNamed{ TEXT("unknown"), High.Unknown } })
	{
		const double Ratio = ContrastRatio(High.BadgeText, Band.Color);
		TestTrue(FString::Printf(TEXT("A solid %s badge's word is at least 7:1 (%.2f)"), Band.Name, Ratio), Ratio >= 7.0);
	}

	// The standard look over the darkest and a bright scene: its translucent panels keep text readable.
	for (const FLinearColor& Scene : { FLinearColor::Black, FLinearColor(0.6f, 0.7f, 0.75f) })
	{
		const FLinearColor Panel = AquariaHudTheme::Over(Standard.Surface, Scene);
		const double Ratio = ContrastRatio(Standard.Text, Panel);
		TestTrue(FString::Printf(TEXT("Standard text on a panel over a scene of luminance %.2f is at least 4.5:1 (%.2f)"), AquariaHudTheme::RelativeLuminance(Scene), Ratio), Ratio >= 4.5);
	}

	// The keyboard's focus ring (M25) stands out at least 3:1 from everything it is drawn over, in both looks and over any scene.
	for (const FAquariaHudPalette* Palette : { &Standard, &High })
	{
		const TCHAR* Look = Palette->bHighContrast ? TEXT("high contrast") : TEXT("standard");
		TestTrue(FString::Printf(TEXT("The %s focus ring is opaque and at least 2 px wide"), Look), Palette->FocusRing.A == 1.0f && Palette->FocusRingWidth >= 2.0f);
		const FNamed Under[] = { { TEXT("panel"), Palette->Surface }, { TEXT("card"), Palette->Card }, { TEXT("button"), Palette->ButtonNormal },
			{ TEXT("hovered button"), Palette->ButtonHovered }, { TEXT("active button"), Palette->ButtonActive }, { TEXT("armed button"), Palette->ButtonArmed },
			{ TEXT("disabled button"), Palette->ButtonDisabled } };
		for (const FLinearColor& Scene : { FLinearColor::Black, FLinearColor(0.6f, 0.7f, 0.75f) })
		{
			for (const FNamed& Background : Under)
			{
				// What it is drawn over: the colour over the panel over the scene (opaque colours hide what is behind).
				const FLinearColor Drawn = AquariaHudTheme::Over(Background.Color, AquariaHudTheme::Over(Palette->Surface, Scene));
				const double Ratio = ContrastRatio(Palette->FocusRing, Drawn);
				TestTrue(FString::Printf(TEXT("The %s focus ring on a %s over a scene of luminance %.2f is at least 3:1 (%.2f)"), Look, Background.Name,
					AquariaHudTheme::RelativeLuminance(Scene), Ratio), Ratio >= 3.0);
			}
		}
	}
	TestTrue(TEXT("The high-contrast ring is wider than its outlines"), High.FocusRingWidth > 1.0f);

	FAquariaSettings Settings;
	Settings.UiScale = 1.3;
	Settings.TextSize = EAquariaTextSize::Large;
	Settings.bHighContrast = true;
	const FAquariaHudDisplay Display = AquariaHudTheme::MakeDisplay(Settings);
	TestTrue(TEXT("The display follows the settings"), Display.UiScale == 1.3 && Display.TextScale == AquariaSettings::GetTextScale(EAquariaTextSize::Large) && Display.bHighContrast);
	TestTrue(TEXT("...and the defaults give the standard display"), AquariaHudTheme::MakeDisplay(FAquariaSettings()) == FAquariaHudDisplay());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsViewTest, "Aquaria.UI.SettingsView", AquariaTest::Flags)

bool FAquariaSettingsViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	const FAquariaSettingsView View = AquariaSettingsView::Build(FAquariaSettings(), {});
	if (!TestEqual(TEXT("Five sections"), View.Sections.Num(), 5))
	{
		return false;
	}
	TestTrue(TEXT("...display, camera, messages, sound and graphics"), View.Sections[0].Title.ToString() == TEXT("Display") && View.Sections[1].Title.ToString() == TEXT("Camera")
		&& View.Sections[2].Title.ToString() == TEXT("Messages") && View.Sections[3].Title.ToString() == TEXT("Sound") && View.Sections[4].Title.ToString() == TEXT("Graphics"));
	TestTrue(TEXT("...of 3, 3, 5, 5 and 7 settings"), View.Sections[0].Rows.Num() == 3 && View.Sections[1].Rows.Num() == 3 && View.Sections[2].Rows.Num() == 5
		&& View.Sections[3].Rows.Num() == 5 && View.Sections[4].Rows.Num() == 7);
	TestTrue(TEXT("...the graphics starting with the window and the resolution (M31)"), View.Sections[4].Rows[0].Setting == EAquariaSetting::WindowMode
		&& View.Sections[4].Rows[1].Setting == EAquariaSetting::Resolution);
	TSet<EAquariaSetting> Shown;
	for (const FAquariaSettingsSectionView& Section : View.Sections)
	{
		for (const FAquariaSettingRowView& Row : Section.Rows)
		{
			Shown.Add(Row.Setting);
			TestFalse(FString::Printf(TEXT("Setting %d has a label, a value and a tooltip"), static_cast<int32>(Row.Setting)), Row.Label.IsEmpty() || Row.Value.IsEmpty() || Row.Tooltip.IsEmpty());
			TestEqual(FString::Printf(TEXT("Setting %d is shown as a switch exactly when it is one"), static_cast<int32>(Row.Setting)), Row.bSwitch, AquariaSettings::IsSwitch(Row.Setting));
		}
	}
	TestEqual(TEXT("Every setting is shown once"), Shown.Num(), static_cast<int32>(EAquariaSetting::Count));

	auto RowOf = [](const FAquariaSettingsView& In, EAquariaSetting Setting) -> const FAquariaSettingRowView*
	{
		for (const FAquariaSettingsSectionView& Section : In.Sections)
		{
			if (const FAquariaSettingRowView* Row = Section.Rows.FindByPredicate([Setting](const FAquariaSettingRowView& Candidate) { return Candidate.Setting == Setting; }))
			{
				return Row;
			}
		}
		return nullptr;
	};
	const FAquariaSettingRowView* Size = RowOf(View, EAquariaSetting::UiScale);
	const FAquariaSettingRowView* Text = RowOf(View, EAquariaSetting::TextSize);
	const FAquariaSettingRowView* Contrast = RowOf(View, EAquariaSetting::HighContrast);
	const FAquariaSettingRowView* Time = RowOf(View, EAquariaSetting::MessageSeconds);
	const FAquariaSettingRowView* Days = RowOf(View, EAquariaSetting::DayReports);
	if (!Size || !Text || !Contrast || !Time || !Days)
	{
		AddError(TEXT("A setting is missing."));
		return false;
	}
	TestTrue(TEXT("Interface size: 100%, either way"), Size->Label.ToString() == TEXT("Interface size") && Size->Value.ToString() == TEXT("100%") && Size->bCanDecrease && Size->bCanIncrease);
	TestEqual(TEXT("Text size: Normal"), Text->Value.ToString(), FString(TEXT("Normal")));
	TestTrue(TEXT("High contrast: an Off switch"), Contrast->bSwitch && !Contrast->bOn && Contrast->Value.ToString() == TEXT("Off") && !Contrast->bCanDecrease && !Contrast->bCanIncrease);
	TestTrue(TEXT("Day's pay: an On switch"), Days->bSwitch && Days->bOn && Days->Value.ToString() == TEXT("On"));
	TestEqual(TEXT("Message time: 8 s"), Time->Value.ToString(), FString(TEXT("8 s")));
	TestFalse(TEXT("At the defaults there is nothing to reset"), View.bCanReset);
	TestEqual(TEXT("...and the button says why"), View.ResetTooltip.ToString(), FString(TEXT("Every setting is at its default.")));
	TestTrue(TEXT("No problems"), View.Problems.IsEmpty());
	TestTrue(TEXT("The notes say where settings are kept and what is always said"), AnyContains(View.Notes, TEXT("apart from saved games")) && AnyContains(View.Notes, TEXT("always said")));

	FAquariaSettings Large;
	Large.UiScale = AquariaSettings::MaxUiScale;
	Large.CameraSpeed = 1.25;
	Large.TextSize = EAquariaTextSize::Small;
	Large.MessageSeconds = AquariaSettings::MaxMessageSeconds;
	Large.bHighContrast = true;
	const FAquariaSettingsView Changed = AquariaSettingsView::Build(Large, {});
	TestTrue(TEXT("At its largest the interface size cannot grow"), RowOf(Changed, EAquariaSetting::UiScale)->Value.ToString() == TEXT("150%")
		&& !RowOf(Changed, EAquariaSetting::UiScale)->bCanIncrease && RowOf(Changed, EAquariaSetting::UiScale)->bCanDecrease);
	TestEqual(TEXT("A camera speed above 100% shows as it is"), RowOf(Changed, EAquariaSetting::CameraSpeed)->Value.ToString(), FString(TEXT("125%")));
	TestTrue(TEXT("At its smallest the text cannot shrink"), RowOf(Changed, EAquariaSetting::TextSize)->Value.ToString() == TEXT("Small") && !RowOf(Changed, EAquariaSetting::TextSize)->bCanDecrease);
	TestTrue(TEXT("At its longest the message time cannot grow"), RowOf(Changed, EAquariaSetting::MessageSeconds)->Value.ToString() == TEXT("30 s") && !RowOf(Changed, EAquariaSetting::MessageSeconds)->bCanIncrease);
	TestTrue(TEXT("A switch that is on shows On"), RowOf(Changed, EAquariaSetting::HighContrast)->bOn && RowOf(Changed, EAquariaSetting::HighContrast)->Value.ToString() == TEXT("On"));
	{
		FAquariaSettings Quiet;
		Quiet.MasterVolume = 0.0;
		Quiet.InterfaceVolume = 1.0;
		Quiet.bMuted = true;
		const FAquariaSettingsView Sound = AquariaSettingsView::Build(Quiet, {});
		TestTrue(TEXT("A volume shows as a percentage: at 0 it cannot go down"), RowOf(Sound, EAquariaSetting::MasterVolume)->Value.ToString() == TEXT("0%")
			&& !RowOf(Sound, EAquariaSetting::MasterVolume)->bCanDecrease && RowOf(Sound, EAquariaSetting::MasterVolume)->bCanIncrease);
		TestTrue(TEXT("...at 100% it cannot go up"), RowOf(Sound, EAquariaSetting::InterfaceVolume)->Value.ToString() == TEXT("100%") && !RowOf(Sound, EAquariaSetting::InterfaceVolume)->bCanIncrease);
		TestTrue(TEXT("Mute is a switch, on when muted"), RowOf(Sound, EAquariaSetting::Mute)->bSwitch && RowOf(Sound, EAquariaSetting::Mute)->bOn && RowOf(Sound, EAquariaSetting::Mute)->Value.ToString() == TEXT("On"));
		TestTrue(TEXT("...and says the volumes are kept"), RowOf(Sound, EAquariaSetting::Mute)->Tooltip.ToString().Contains(TEXT("volumes are kept")));
	}
	TestTrue(TEXT("Changed settings can be reset"), Changed.bCanReset && Changed.ResetTooltip.ToString().Contains(TEXT("back to its default")));

	// The graphics (M28): Auto says what it chose for this computer's graphics card.
	TestTrue(TEXT("On a graphics card, Auto quality is High and Auto smoothing TSR"), RowOf(View, EAquariaSetting::GraphicsQuality)->Value.ToString() == TEXT("Auto (High)")
		&& RowOf(View, EAquariaSetting::AntiAliasing)->Value.ToString() == TEXT("Auto (TSR)"));
	{
		const FAquariaSettingsView Integrated = AquariaSettingsView::Build(FAquariaSettings(), {}, true, false, /*bIntegratedGpu*/ true);
		TestTrue(TEXT("...on a built-in chip, Low and FXAA"), RowOf(Integrated, EAquariaSetting::GraphicsQuality)->Value.ToString() == TEXT("Auto (Low)")
			&& RowOf(Integrated, EAquariaSetting::AntiAliasing)->Value.ToString() == TEXT("Auto (FXAA)"));
		TestTrue(TEXT("Auto is the first quality: it can only go up"), !RowOf(Integrated, EAquariaSetting::GraphicsQuality)->bCanDecrease && RowOf(Integrated, EAquariaSetting::GraphicsQuality)->bCanIncrease);
	}
	TestTrue(TEXT("The scale is Auto, the limit 60 FPS and vertical sync an On switch"), RowOf(View, EAquariaSetting::ResolutionScale)->Value.ToString() == TEXT("Auto")
		&& RowOf(View, EAquariaSetting::FrameRateLimit)->Value.ToString() == TEXT("60 FPS") && RowOf(View, EAquariaSetting::VSync)->bSwitch && RowOf(View, EAquariaSetting::VSync)->bOn);
	{
		const FAquariaSettingsView Chosen = AquariaSettingsView::Build(MakeChanged(), {});
		TestTrue(TEXT("Chosen values show as they are"), RowOf(Chosen, EAquariaSetting::GraphicsQuality)->Value.ToString() == TEXT("Medium")
			&& RowOf(Chosen, EAquariaSetting::AntiAliasing)->Value.ToString() == TEXT("FXAA") && RowOf(Chosen, EAquariaSetting::ResolutionScale)->Value.ToString() == TEXT("80%")
			&& RowOf(Chosen, EAquariaSetting::FrameRateLimit)->Value.ToString() == TEXT("144 FPS"));
		FAquariaSettings Unlimited;
		Unlimited.FrameRateLimit = 0;
		TestEqual(TEXT("No limit shows as None"), RowOf(AquariaSettingsView::Build(Unlimited, {}), EAquariaSetting::FrameRateLimit)->Value.ToString(), FString(TEXT("None")));
	}
	// The display (M31): the window mode by name; the resolution as it comes to on the screen.
	TestTrue(TEXT("By default the window is borderless at the screen's resolution, which cannot be stepped"), RowOf(View, EAquariaSetting::WindowMode)->Value.ToString() == TEXT("Borderless")
		&& RowOf(View, EAquariaSetting::Resolution)->Value.ToString() == FString(TEXT("The screen's: 1920 \u00D7 1080")) && !RowOf(View, EAquariaSetting::Resolution)->bCanDecrease
		&& !RowOf(View, EAquariaSetting::Resolution)->bCanIncrease && !RowOf(View, EAquariaSetting::WindowMode)->bCanDecrease && RowOf(View, EAquariaSetting::WindowMode)->bCanIncrease);
	{
		const FAquariaSettingsView Windowed = AquariaSettingsView::Build(MakeChanged(), {});
		TestTrue(TEXT("A chosen window shows its size, and steps either way"), RowOf(Windowed, EAquariaSetting::WindowMode)->Value.ToString() == TEXT("Windowed")
			&& RowOf(Windowed, EAquariaSetting::Resolution)->Value.ToString() == FString(TEXT("1600 \u00D7 900")) && RowOf(Windowed, EAquariaSetting::Resolution)->bCanDecrease
			&& !RowOf(Windowed, EAquariaSetting::Resolution)->bCanIncrease);
		FAquariaSettings Largest;
		Largest.WindowMode = EAquariaWindowMode::Fullscreen;
		FAquariaScreen Screen;
		Screen.Desktop = FIntPoint(2560, 1440);
		FAquariaDisplayStatus Status;
		Status.Screen = Screen;
		const FAquariaSettingsView OnLarge = AquariaSettingsView::Build(Largest, {}, true, false, false, true, Status);
		TestEqual(TEXT("The largest in Fullscreen is the screen's own, on the screen given"), RowOf(OnLarge, EAquariaSetting::Resolution)->Value.ToString(),
			FString(TEXT("2560 \u00D7 1440 (the screen's)")));
		Largest.WindowMode = EAquariaWindowMode::Windowed;
		TestEqual(TEXT("...in Windowed, the largest window"), RowOf(AquariaSettingsView::Build(Largest, {}, true, false, false, true, Status), EAquariaSetting::Resolution)->Value.ToString(),
			FString(TEXT("1920 \u00D7 1200 (the largest)")));
		TestFalse(TEXT("Nothing waits to be kept"), OnLarge.bDisplayPending || !OnLarge.DisplayQuestion.IsEmpty());
		Status.bPending = true;
		Status.SecondsLeft = 12;
		Status.Kept.Mode = EAquariaWindowMode::Borderless;
		Status.Kept.Size = FIntPoint(2560, 1440);
		const FAquariaSettingsView Waiting = AquariaSettingsView::Build(Largest, {}, true, false, false, true, Status);
		TestTrue(TEXT("A change waiting to be kept asks, saying what it goes back to and when"), Waiting.bDisplayPending && Waiting.DisplaySecondsLeft == 12
			&& Waiting.DisplayQuestion.ToString() == FString(TEXT("Keep this display? Unless you keep it, it goes back to Borderless, 2560 \u00D7 1440 in 12 s.")));
		TestTrue(TEXT("...each answer with a tooltip"), !Waiting.KeepTooltip.IsEmpty() && Waiting.RevertTooltip.ToString().Contains(TEXT("Go back to Borderless")));
		TestFalse(TEXT("...not without a game instance to keep it"), AquariaSettingsView::Build(Largest, {}, false, false, false, true, Status).bDisplayPending);
	}
	TestTrue(TEXT("The notes say a display change goes back unless kept"), AnyContains(View.Notes, TEXT("goes back by itself after 15 seconds")));
	TestFalse(TEXT("Where the graphics settings apply, nothing is said about the editor"), AnyContains(View.Notes, TEXT("in the editor")));
	TestTrue(TEXT("...where they do not (the editor), the panel says so"), AnyContains(AquariaSettingsView::Build(FAquariaSettings(), {}, true, false, false, /*bGraphicsApplied*/ false).Notes,
		TEXT("in the editor")));

	const FAquariaSettingsView Noted = AquariaSettingsView::Build(Large, { TEXT("ui_scale 7 is outside 0.8..1.5: 1.5 is used.") });
	TestTrue(TEXT("What the file had wrong is shown"), Noted.Problems.Num() == 1 && Noted.Problems[0].ToString() == TEXT("The settings file: ui_scale 7 is outside 0.8..1.5: 1.5 is used."));
	const FAquariaSettingsView Broken = AquariaSettingsView::Build(Large, { TEXT("The settings file is not JSON: the default settings are used.") });
	TestTrue(TEXT("...a note on the whole file as it is, not named twice"), Broken.Problems.Num() == 1 && Broken.Problems[0].ToString() == TEXT("The settings file is not JSON: the default settings are used."));
	TestTrue(TEXT("The notes say problems are said in every aquarium"), AnyContains(View.Notes, TEXT("in any aquarium of the room")));
	const FAquariaSettingsView Unavailable = AquariaSettingsView::Build(Large, {}, false);
	TestTrue(TEXT("Without a game instance the settings cannot be changed, and it says so"), !Unavailable.bCanReset && AnyContains(Unavailable.Problems, TEXT("cannot be changed here")));
	const FAquariaSettingsView Unwritten = AquariaSettingsView::Build(Large, {}, true, true);
	TestTrue(TEXT("A failed write is shown"), Unwritten.Problems.Num() == 1 && AnyContains(Unwritten.Problems, TEXT("they apply until the game closes")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsDisplayTest, "Aquaria.Settings.Display", AquariaTest::Flags)

bool FAquariaSettingsDisplayTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	auto Sizes = [](std::initializer_list<FIntPoint> List) { return TArray<FIntPoint>(List); };
	auto Text = [](const TArray<FIntPoint>& List)
	{
		TArray<FString> Parts;
		for (const FIntPoint Size : List)
		{
			Parts.Add(AquariaDisplay::ToText(Size));
		}
		return FString::Join(Parts, TEXT(" "));
	};

	// The default screen (1920 x 1080, listing none): the engine then takes only the screen's own
	// for Fullscreen; a window can be any size.
	const FAquariaScreen Default;
	TestEqual(TEXT("Fullscreen offers only the screen's own on a screen listing none"),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, Default)), FString(TEXT("1920x1080")));
	TestEqual(TEXT("A window must fit within 90% of the screen (1728 x 972)"),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Default)), FString(TEXT("1280x720 1280x800 1366x768 1440x900 1600x900")));
	TestTrue(TEXT("Borderless offers none: it is the screen's"), AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Borderless, Default).IsEmpty());
	// The same screen listing the common resolutions, as a graphics card does.
	FAquariaScreen Listing;
	Listing.Modes = TArray<FIntPoint>(AquariaDisplay::GetCommonResolutions());
	TestEqual(TEXT("Fullscreen offers what it lists up to its own, which is last"),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, Listing)), FString(TEXT("1280x720 1280x800 1366x768 1440x900 1600x900 1680x1050 1920x1080")));
	TestEqual(TEXT("...and a window the same as before"), Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Listing)),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Default)));

	// A screen that lists its own: duplicates and sizes below 1280 x 720 or above the screen go.
	FAquariaScreen Large;
	Large.Desktop = FIntPoint(2560, 1440);
	Large.Modes = Sizes({ { 3840, 2160 }, { 800, 600 }, { 1920, 1080 }, { 1024, 768 }, { 2560, 1440 }, { 1280, 720 }, { 1920, 1080 } });
	TestEqual(TEXT("Fullscreen offers what the screen lists, from 1280 x 720 up to its own"),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, Large)), FString(TEXT("1280x720 1920x1080 2560x1440")));
	TestEqual(TEXT("A window may be any size that fits: the listed and the common ones"),
		Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Large)), FString(TEXT("1280x720 1280x800 1366x768 1440x900 1600x900 1680x1050 1920x1080 1920x1200")));
	FAquariaScreen Small;
	Small.Desktop = FIntPoint(1366, 768);
	Small.Modes = { FIntPoint(1280, 720), FIntPoint(1366, 768) };
	TestEqual(TEXT("On a small screen Fullscreen still offers its own"), Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, Small)), FString(TEXT("1280x720 1366x768")));
	TestEqual(TEXT("...and a window the one size that fits"), Text(AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, Small)), FString(TEXT("1229x691")));
	FAquariaScreen None;
	None.Desktop = FIntPoint::ZeroValue;
	TestTrue(TEXT("A screen of no size offers nothing"), AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Fullscreen, None).IsEmpty()
		&& AquariaDisplay::GetResolutionChoices(EAquariaWindowMode::Windowed, None).IsEmpty());

	// What the settings come to.
	auto At = [](EAquariaWindowMode Mode, FIntPoint Resolution)
	{
		FAquariaSettings Settings;
		Settings.WindowMode = Mode;
		Settings.Resolution = Resolution;
		return Settings;
	};
	TestEqual(TEXT("Borderless is the screen's, whatever the resolution"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Borderless, FIntPoint(1280, 720)), Large)), AquariaDisplay::ToText(FIntPoint(2560, 1440)));
	TestEqual(TEXT("The largest in Fullscreen is the screen's own"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Fullscreen, FIntPoint::ZeroValue), Large)), AquariaDisplay::ToText(FIntPoint(2560, 1440)));
	TestEqual(TEXT("...in Windowed, the largest window that fits"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Windowed, FIntPoint::ZeroValue), Large)), AquariaDisplay::ToText(FIntPoint(1920, 1200)));
	TestEqual(TEXT("A resolution offered is used"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Fullscreen, FIntPoint(1920, 1080)), Large)), AquariaDisplay::ToText(FIntPoint(1920, 1080)));
	TestEqual(TEXT("One the screen does not offer becomes the nearest in area"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Fullscreen, FIntPoint(2560, 1440)), Default)), AquariaDisplay::ToText(FIntPoint(1920, 1080)));
	TestEqual(TEXT("...a small one the smallest"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(At(EAquariaWindowMode::Windowed, FIntPoint(1000, 700)), Default)), AquariaDisplay::ToText(FIntPoint(1280, 720)));
	const FAquariaDisplayPlan Plan = AquariaDisplay::Resolve(At(EAquariaWindowMode::Windowed, FIntPoint(1600, 900)), Default);
	TestTrue(TEXT("The plan is the mode and the size"), Plan.Mode == EAquariaWindowMode::Windowed && Plan.Size == FIntPoint(1600, 900));
	TestEqual(TEXT("...said with a times sign, without grouping"), AquariaDisplay::Describe(Plan).ToString(), FString(TEXT("Windowed, 1600 \u00D7 900")));

	// Stepping: the window mode in its order, the resolution through the choices.
	FAquariaSettings Settings;
	TestFalse(TEXT("Borderless has no resolution to step"), AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, 1, Default)
		|| AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, -1, Default));
	TestFalse(TEXT("Borderless is the first window mode"), AquariaSettings::CanStep(Settings, EAquariaSetting::WindowMode, -1));
	TestTrue(TEXT("The window mode steps to Fullscreen"), AquariaSettings::Step(Settings, EAquariaSetting::WindowMode, 1) && Settings.WindowMode == EAquariaWindowMode::Fullscreen);
	TestFalse(TEXT("On a screen listing none, its own is all Fullscreen offers"), AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, 1, Default)
		|| AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, -1, Default));
	TestFalse(TEXT("At the screen's own, the resolution cannot go up"), AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, 1, Listing));
	TestTrue(TEXT("...it goes down to the next offered"), AquariaSettings::Step(Settings, EAquariaSetting::Resolution, -1, Listing) && Settings.Resolution == FIntPoint(1680, 1050));
	int32 Steps = 0;
	while (AquariaSettings::Step(Settings, EAquariaSetting::Resolution, -1, Listing) && Steps < 20)
	{
		++Steps;
	}
	TestTrue(TEXT("...down to 1280 x 720 in five more"), Steps == 5 && Settings.Resolution == FIntPoint(1280, 720));
	Steps = 0;
	while (AquariaSettings::Step(Settings, EAquariaSetting::Resolution, 1, Listing) && Steps < 20)
	{
		++Steps;
	}
	TestTrue(TEXT("...and up again in six to the largest, kept as (0, 0)"), Steps == 6 && Settings.Resolution == FIntPoint::ZeroValue);
	Settings.Resolution = FIntPoint(2560, 1440);
	TestTrue(TEXT("A resolution from another screen steps from the one it comes to"), AquariaSettings::Step(Settings, EAquariaSetting::Resolution, -1, Listing) && Settings.Resolution == FIntPoint(1680, 1050));
	TestTrue(TEXT("The window mode steps to Windowed, the last"), AquariaSettings::Step(Settings, EAquariaSetting::WindowMode, 1) && Settings.WindowMode == EAquariaWindowMode::Windowed
		&& !AquariaSettings::CanStep(Settings, EAquariaSetting::WindowMode, 1));
	TestEqual(TEXT("...where 1680 x 1050 does not fit: the nearest window that does"), AquariaDisplay::ToText(AquariaDisplay::ResolveResolution(Settings, Default)), AquariaDisplay::ToText(FIntPoint(1600, 900)));
	TestTrue(TEXT("...the largest window already, so it cannot go up; down goes to the next window"), !AquariaSettings::CanStep(Settings, EAquariaSetting::Resolution, 1, Default)
		&& AquariaSettings::Step(Settings, EAquariaSetting::Resolution, -1, Default) && Settings.Resolution == FIntPoint(1440, 900));
	TestTrue(TEXT("...and up again the largest window, (0, 0)"), AquariaSettings::Step(Settings, EAquariaSetting::Resolution, 1, Default) && Settings.Resolution == FIntPoint::ZeroValue);
	TestFalse(TEXT("Neither the window mode nor the resolution is a switch"), AquariaSettings::IsSwitch(EAquariaSetting::WindowMode) || AquariaSettings::IsSwitch(EAquariaSetting::Resolution));

	// The file's form of a resolution.
	FIntPoint Parsed;
	TestTrue(TEXT("1920x1080 reads"), AquariaDisplay::ParseText(TEXT("1920x1080"), Parsed) && Parsed == FIntPoint(1920, 1080));
	TestTrue(TEXT("largest reads as (0, 0)"), AquariaDisplay::ParseText(TEXT("largest"), Parsed) && Parsed == FIntPoint::ZeroValue);
	for (const TCHAR* Bad : { TEXT("1920 x 1080"), TEXT("1920X1080"), TEXT("-1x5"), TEXT("1920x"), TEXT("x1080"), TEXT("123456x1"), TEXT("1920x1080x2"), TEXT(""), TEXT("Largest") })
	{
		TestFalse(FString::Printf(TEXT("\"%s\" does not read"), Bad), AquariaDisplay::ParseText(Bad, Parsed));
	}
	TestTrue(TEXT("Each is written back the same"), AquariaDisplay::ToText(FIntPoint(1920, 1080)) == TEXT("1920x1080") && AquariaDisplay::ToText(FIntPoint::ZeroValue) == TEXT("largest"));

	// The wait to keep a change.
	FAquariaDisplayConfirm Confirm;
	TestTrue(TEXT("Nothing waits at first"), !Confirm.IsPending() && Confirm.GetSecondsLeft(0.0) == 0 && !Confirm.HasExpired(1.0e9));
	const FAquariaSettings Kept = At(EAquariaWindowMode::Borderless, FIntPoint::ZeroValue);
	Confirm.Start(Kept, 100.0);
	TestTrue(TEXT("A change waits 15 s"), Confirm.IsPending() && Confirm.GetSecondsLeft(100.0) == 15 && Confirm.GetSecondsLeft(100.2) == 15 && Confirm.GetSecondsLeft(114.5) == 1);
	TestTrue(TEXT("...and then is up"), !Confirm.HasExpired(114.99) && Confirm.HasExpired(115.0) && Confirm.GetSecondsLeft(116.0) == 0);
	Confirm.Start(At(EAquariaWindowMode::Fullscreen, FIntPoint(1600, 900)), 110.0);
	TestTrue(TEXT("A second change restarts the time but goes back to the first kept"), Confirm.GetSecondsLeft(110.0) == 15 && !Confirm.HasExpired(124.0)
		&& AquariaDisplay::IsSameDisplay(Confirm.GetKept(), Kept));
	Confirm.Clear();
	TestTrue(TEXT("Cleared, nothing waits"), !Confirm.IsPending() && !Confirm.HasExpired(1.0e9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsDisplaySubsystemTest, "Aquaria.Settings.DisplaySubsystem", AquariaTest::Flags)

bool FAquariaSettingsDisplaySubsystemTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSettingsTests;
	AquariaTest::FWorld World;
	if (!World.Begin(*this))
	{
		return false;
	}
	UAquariaSettingsSubsystem* Subsystem = UAquariaSettingsSubsystem::Find(World.Get());
	if (!TestNotNull(TEXT("The game instance keeps the settings"), Subsystem))
	{
		World.End(*this);
		return false;
	}
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SettingsTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
	Subsystem->SetDirectoryOverride(Directory);

	TestFalse(TEXT("In a test, without hooks, the display does not apply"), Subsystem->AppliesDisplay());
	TestTrue(TEXT("...so a change does not wait to be kept"), Subsystem->StepSetting(EAquariaSetting::WindowMode, 1) && !Subsystem->IsDisplayPending()
		&& Subsystem->GetSettings().WindowMode == EAquariaWindowMode::Fullscreen);
	TestTrue(TEXT("...and is written at once"), Subsystem->ResetToDefaults());

	// Hooks: the plans applied, and a clock of our own.
	TArray<FAquariaDisplayPlan> Applied;
	double Now = 1000.0;
	FAquariaDisplayTestHooks Hooks;
	Hooks.Apply = [&Applied](const FAquariaDisplayPlan& Plan, AquariaDisplay::EApply How) { Applied.Add(Plan); };
	Hooks.Now = [&Now]() { return Now; };
	// A 1920 x 1080 screen listing the common resolutions, as a graphics card does.
	Hooks.Screen.Modes = TArray<FIntPoint>(AquariaDisplay::GetCommonResolutions());
	Subsystem->SetDisplayTestHooks(Hooks);
	int32 Reverts = 0;
	FAquariaDisplayPlan RevertedTo;
	const FDelegateHandle RevertHandle = Subsystem->OnDisplayReverted.AddLambda([&](const FAquariaDisplayPlan& Kept) { ++Reverts; RevertedTo = Kept; });
	auto FileSettings = [&]()
	{
		FString Written;
		FAquariaSettings FromFile;
		TArray<FString> Notes;
		FFileHelper::LoadFileToString(Written, *Subsystem->GetFilePath());
		AquariaSettings::FromJson(Written, FromFile, Notes);
		return FromFile;
	};
	auto PlanOf = [](EAquariaWindowMode Mode, FIntPoint Size)
	{
		FAquariaDisplayPlan Plan;
		Plan.Mode = Mode;
		Plan.Size = Size;
		return Plan;
	};
	const FAquariaDisplayPlan Borderless = PlanOf(EAquariaWindowMode::Borderless, FIntPoint(1920, 1080));

	TestTrue(TEXT("With hooks the display applies, on their screen"), Subsystem->AppliesDisplay() && Subsystem->GetScreen() == Hooks.Screen);
	TestTrue(TEXT("Fullscreen is tried"), Subsystem->StepSetting(EAquariaSetting::WindowMode, 1) && Applied.Num() == 1 && Applied.Last() == PlanOf(EAquariaWindowMode::Fullscreen, FIntPoint(1920, 1080)));
	TestTrue(TEXT("...and waits 15 s to be kept, else back to borderless"), Subsystem->IsDisplayPending() && Subsystem->GetDisplaySecondsLeft() == 15 && Subsystem->GetKeptDisplay() == Borderless);
	TestTrue(TEXT("...the file still holding borderless"), FileSettings().WindowMode == EAquariaWindowMode::Borderless);
	Now += 5.0;
	TestTrue(TEXT("A lower resolution is tried"), Subsystem->StepSetting(EAquariaSetting::Resolution, -1) && Applied.Last() == PlanOf(EAquariaWindowMode::Fullscreen, FIntPoint(1680, 1050)));
	TestTrue(TEXT("...the time restarted, still going back to borderless"), Subsystem->GetDisplaySecondsLeft() == 15 && Subsystem->GetKeptDisplay() == Borderless);
	TestTrue(TEXT("Another setting meanwhile is written"), Subsystem->StepSetting(EAquariaSetting::UiScale, 1) && FMath::IsNearlyEqual(FileSettings().UiScale, 1.1, 1e-9));
	TestTrue(TEXT("...with the kept display, not the one tried"), FileSettings().WindowMode == EAquariaWindowMode::Borderless && Applied.Num() == 2);
	int32 Changes = 0;
	const FDelegateHandle ChangeHandle = Subsystem->OnSettingsChanged.AddLambda([&](const FAquariaSettings&) { ++Changes; });
	TestTrue(TEXT("Keep keeps it"), Subsystem->KeepDisplay() && !Subsystem->IsDisplayPending() && Subsystem->GetDisplaySecondsLeft() == 0 && Changes == 1);
	TestTrue(TEXT("...in the file"), FileSettings().WindowMode == EAquariaWindowMode::Fullscreen && FileSettings().Resolution == FIntPoint(1680, 1050));
	TestFalse(TEXT("Keep with nothing waiting does nothing"), Subsystem->KeepDisplay() || Subsystem->RevertDisplay());

	TestTrue(TEXT("Windowed is tried"), Subsystem->StepSetting(EAquariaSetting::WindowMode, 1) && Applied.Last() == PlanOf(EAquariaWindowMode::Windowed, FIntPoint(1600, 900)));
	Now += 14.9;
	TestFalse(TEXT("...not back before its time"), Subsystem->CheckDisplayConfirm() || !Subsystem->IsDisplayPending());
	TestEqual(TEXT("...with a second left"), Subsystem->GetDisplaySecondsLeft(), 1);
	Now += 0.1;
	TestTrue(TEXT("...back by itself when it is up"), Subsystem->CheckDisplayConfirm() && !Subsystem->IsDisplayPending());
	TestTrue(TEXT("...to the display kept"), Subsystem->GetSettings().WindowMode == EAquariaWindowMode::Fullscreen && Subsystem->GetSettings().Resolution == FIntPoint(1680, 1050)
		&& Applied.Last() == PlanOf(EAquariaWindowMode::Fullscreen, FIntPoint(1680, 1050)));
	TestTrue(TEXT("...which is said"), Reverts == 1 && RevertedTo == PlanOf(EAquariaWindowMode::Fullscreen, FIntPoint(1680, 1050)));
	TestTrue(TEXT("...the file unchanged"), FileSettings().WindowMode == EAquariaWindowMode::Fullscreen);

	TestTrue(TEXT("Borderless is tried"), Subsystem->StepSetting(EAquariaSetting::WindowMode, -1) && Subsystem->IsDisplayPending());
	TestTrue(TEXT("Back at the display kept, nothing waits"), Subsystem->StepSetting(EAquariaSetting::WindowMode, 1) && !Subsystem->IsDisplayPending()
		&& Applied.Last() == PlanOf(EAquariaWindowMode::Fullscreen, FIntPoint(1680, 1050)));
	TestTrue(TEXT("Go back answers a change at once"), Subsystem->StepSetting(EAquariaSetting::Resolution, 1) && Subsystem->RevertDisplay() && !Subsystem->IsDisplayPending()
		&& Subsystem->GetSettings().Resolution == FIntPoint(1680, 1050) && Reverts == 1);
	const int32 AppliedBefore = Applied.Num();
	FAquariaSettings SamePlan = Subsystem->GetSettings();
	SamePlan.WindowMode = EAquariaWindowMode::Borderless;
	SamePlan.Resolution = FIntPoint(1280, 720);
	Subsystem->SetSettings(SamePlan);
	TestTrue(TEXT("Borderless with another resolution waits like any change"), Subsystem->IsDisplayPending() && Applied.Num() == AppliedBefore + 1);
	FAquariaSettings SameAgain = Subsystem->GetSettings();
	SameAgain.Resolution = FIntPoint(1600, 900);
	TestTrue(TEXT("...but a resolution that changes nothing in borderless is not tried again"), Subsystem->SetSettings(SameAgain) && Applied.Num() == AppliedBefore + 1);
	TestTrue(TEXT("A reset that changes nothing on screen leaves the change waiting"), Subsystem->ResetToDefaults() && Subsystem->IsDisplayPending() && Subsystem->KeepDisplay());
	TestTrue(TEXT("...and kept, the file holds the defaults"), FileSettings() == FAquariaSettings());

	// Before the world (and its game instance) goes: the hooks hold this test's locals.
	Subsystem->OnSettingsChanged.Remove(ChangeHandle);
	Subsystem->OnDisplayReverted.Remove(RevertHandle);
	Subsystem->SetDisplayTestHooks({});
	Subsystem->SetDirectoryOverride(FString());
	World.End(*this);
	return true;
}

// M30: golden settings files. Each Fixtures/Settings/settings_vNN.json was written by the last
// build of its version (Scripts/MakeGoldenFiles.ps1: every setting stepped once from its default,
// through that commit's AquariaSettings::ToJson, as its game writes the file). Today's game must
// read each one without a note (what an older file lacks takes its default) and keep every value
// it held.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingsGoldenFilesTest, "Aquaria.Settings.GoldenFiles", AquariaTest::Flags)

bool FAquariaSettingsGoldenFilesTest::RunTest(const FString& Parameters)
{
	TArray<FString> Problems;
	const TMap<int32, FString> Files = AquariaTest::FindGoldenFiles(TEXT("Settings"), TEXT("settings"), Problems);
	TestTrue(FString::Printf(TEXT("Every golden settings file's name gives its version, once (%s)"), *FString::Join(Problems, TEXT(" | "))), Problems.IsEmpty());
	// Every older version must have one; the current version's is read when it is there.
	for (int32 Version = 1; Version < AquariaSettings::SchemaVersion; ++Version)
	{
		TestTrue(FString::Printf(TEXT("There is a golden settings file of version %d (Scripts/MakeGoldenFiles.ps1 writes it)"), Version), Files.Contains(Version));
	}
	TestFalse(TEXT("...and none of a version the game does not know"), Files.Contains(AquariaSettings::SchemaVersion + 1));

	const TSet<FString> Changed = {
		TEXT("version"), // the file's layout: today's
	};
	const FString Defaults = AquariaSettings::ToJson(FAquariaSettings());
	for (const TPair<int32, FString>& File : Files)
	{
		const int32 Version = File.Key;
		// Read as the settings subsystem reads its file.
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("Version %d: the file reads"), Version), FFileHelper::LoadFileToString(Text, *File.Value)))
		{
			continue;
		}
		TSharedPtr<FJsonObject> Old;
		if (!TestTrue(FString::Printf(TEXT("Version %d: the file is JSON of version %d"), Version, Version), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Old) && Old.IsValid()
			&& Old->HasTypedField<EJson::Number>(TEXT("version")) && static_cast<int32>(Old->GetNumberField(TEXT("version"))) == Version))
		{
			continue;
		}
		FAquariaSettings Read;
		TArray<FString> Notes;
		const bool bRead = AquariaSettings::FromJson(Text, Read, Notes);
		TestTrue(FString::Printf(TEXT("Version %d: today's game reads it without a note (%s)"), Version, *FString::Join(Notes, TEXT(" | "))), bRead && Notes.IsEmpty());
		const FString Written = AquariaSettings::ToJson(Read);
		TestNotEqual(FString::Printf(TEXT("Version %d: ...and its settings are not the defaults"), Version), Written, Defaults);

		TSharedPtr<FJsonObject> New;
		TArray<FString> Lost;
		if (TestTrue(FString::Printf(TEXT("Version %d: what it writes back is JSON"), Version), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Written), New) && New.IsValid()))
		{
			AquariaTest::FindLostJson(MakeShared<FJsonValueObject>(Old), MakeShared<FJsonValueObject>(New), FString(), Changed, Lost);
		}
		if (!TestTrue(FString::Printf(TEXT("Version %d: ...keeping every value the file held (%d difference(s))"), Version, Lost.Num()), Lost.IsEmpty()))
		{
			for (const FString& Line : Lost)
			{
				AddInfo(FString::Printf(TEXT("Version %d: %s"), Version, *Line));
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
