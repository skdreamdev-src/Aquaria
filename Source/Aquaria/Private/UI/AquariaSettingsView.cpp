#include "UI/AquariaSettingsView.h"

#include "Settings/AquariaGraphics.h"

#define LOCTEXT_NAMESPACE "AquariaSettingsView"

namespace AquariaSettingsViewImpl
{
	FText Label(EAquariaSetting Setting)
	{
		switch (Setting)
		{
		case EAquariaSetting::UiScale:        return LOCTEXT("UiScale", "Interface size");
		case EAquariaSetting::TextSize:       return LOCTEXT("TextSize", "Text size");
		case EAquariaSetting::HighContrast:   return LOCTEXT("HighContrast", "High contrast");
		case EAquariaSetting::CameraSpeed:    return LOCTEXT("CameraSpeed", "Camera speed");
		case EAquariaSetting::InvertCameraY:  return LOCTEXT("InvertCameraY", "Invert up and down");
		case EAquariaSetting::ReducedMotion:  return LOCTEXT("ReducedMotion", "Reduced motion");
		case EAquariaSetting::MessageSeconds: return LOCTEXT("MessageSeconds", "Message time");
		case EAquariaSetting::DayReports:     return LOCTEXT("DayReports", "Day's pay");
		case EAquariaSetting::GoalMessages:   return LOCTEXT("GoalMessages", "Goals and unlocks");
		case EAquariaSetting::FeedingReports: return LOCTEXT("FeedingReports", "Feeder feedings");
		case EAquariaSetting::WearWarnings:   return LOCTEXT("WearWarnings", "Wear warnings");
		case EAquariaSetting::MasterVolume:   return LOCTEXT("MasterVolume", "Volume");
		case EAquariaSetting::AmbienceVolume: return LOCTEXT("AmbienceVolume", "Water and bubbles");
		case EAquariaSetting::EquipmentVolume: return LOCTEXT("EquipmentVolume", "Equipment");
		case EAquariaSetting::InterfaceVolume: return LOCTEXT("InterfaceVolume", "Interface");
		case EAquariaSetting::Mute:           return LOCTEXT("Mute", "Mute");
		case EAquariaSetting::GraphicsQuality: return LOCTEXT("GraphicsQuality", "Quality");
		case EAquariaSetting::AntiAliasing:   return LOCTEXT("AntiAliasing", "Smooth edges");
		case EAquariaSetting::ResolutionScale: return LOCTEXT("ResolutionScale", "Resolution scale");
		case EAquariaSetting::FrameRateLimit: return LOCTEXT("FrameRateLimit", "Frame rate limit");
		case EAquariaSetting::VSync:          return LOCTEXT("VSync", "Vertical sync");
		case EAquariaSetting::WindowMode:     return LOCTEXT("WindowMode", "Window");
		case EAquariaSetting::Resolution:     return LOCTEXT("Resolution", "Resolution");
		default:                              return FText::GetEmpty();
		}
	}

	FText Tooltip(EAquariaSetting Setting)
	{
		switch (Setting)
		{
		case EAquariaSetting::UiScale:
			return LOCTEXT("UiScaleTip", "The size of the whole interface: panels, buttons and text.");
		case EAquariaSetting::TextSize:
			return LOCTEXT("TextSizeTip", "The size of the text; the panels widen with it.");
		case EAquariaSetting::HighContrast:
			return LOCTEXT("HighContrastTip", "Opaque black panels, white text, brighter colours and outlined buttons. Bands always show a symbol and a word as well as a colour.");
		case EAquariaSetting::CameraSpeed:
			return LOCTEXT("CameraSpeedTip", "How fast the camera orbits (right mouse button, Q and E), pans with W, A, S and D, and zooms (mouse wheel). Dragging the view with the middle button follows the mouse.");
		case EAquariaSetting::InvertCameraY:
			return LOCTEXT("InvertCameraYTip", "Dragging the mouse up with the right button turns the view down instead of up.");
		case EAquariaSetting::ReducedMotion:
			return LOCTEXT("ReducedMotionTip", "The camera goes straight where it is sent instead of gliding there.");
		case EAquariaSetting::MessageSeconds:
			return LOCTEXT("MessageSecondsTip", "How long a message stays at the bottom of the screen.");
		case EAquariaSetting::DayReports:
			return LOCTEXT("DayReportsTip", "Say what the aquarium in view earned at midnight. The Finance panel keeps every day either way.");
		case EAquariaSetting::GoalMessages:
			return LOCTEXT("GoalMessagesTip", "Say when a goal is reached and what it unlocked, and when an aquarium has cycled. The Goals, Species and Tanks panels keep them either way.");
		case EAquariaSetting::FeedingReports:
			return LOCTEXT("FeedingReportsTip", "Say what an automatic feeder gave at each feeding. A missed feeding is always said.");
		case EAquariaSetting::WearWarnings:
			return LOCTEXT("WearWarningsTip", "Say when a part is wearing out, before it fails. A part that fails is always said.");
		case EAquariaSetting::MasterVolume:
			return LOCTEXT("MasterVolumeTip", "The volume of every sound; each kind below plays at this times its own.");
		case EAquariaSetting::AmbienceVolume:
			return LOCTEXT("AmbienceVolumeTip", "The aquarium's water, the air stone's bubbles and food landing.");
		case EAquariaSetting::EquipmentVolume:
			return LOCTEXT("EquipmentVolumeTip", "A filter's motor and the water running back from it, and a feeder's drum. A filter that stops falls quiet.");
		case EAquariaSetting::InterfaceVolume:
			return LOCTEXT("InterfaceVolumeTip", "The buttons, and the chimes for a problem or a report.");
		case EAquariaSetting::Mute:
			return LOCTEXT("MuteTip", "No sound at all. The volumes are kept for when the sound is back on.");
		case EAquariaSetting::GraphicsQuality:
			return LOCTEXT("GraphicsQualityTip", "Shadows, lighting, reflections and detail, from Low to Epic. Auto picks Low on a graphics chip built into the processor and High on a graphics card. Lower it if the view stutters.");
		case EAquariaSetting::AntiAliasing:
			return LOCTEXT("AntiAliasingTip", "How edges are smoothed. TSR is the sharpest but costs the most (on a built-in graphics chip, several times the rest of the picture); TAA is smooth and costs less; FXAA costs least and is softer. Auto picks FXAA on a built-in chip, to keep the view smooth, and TSR on a graphics card.");
		case EAquariaSetting::ResolutionScale:
			return LOCTEXT("ResolutionScaleTip", "How much of the screen's width and height is drawn before the picture is scaled up to fill it: at 50%, a quarter of the pixels. Lower is faster and softer. Auto follows the quality (50% at Low up to 100% at Epic).");
		case EAquariaSetting::FrameRateLimit:
			return LOCTEXT("FrameRateLimitTip", "The most pictures a second drawn. An aquarium moves gently, so 60 is plenty; a lower limit keeps a computer cooler and quieter.");
		case EAquariaSetting::VSync:
			return LOCTEXT("VSyncTip", "Each picture waits for the screen to refresh: no tearing, a little more delay.");
		case EAquariaSetting::WindowMode:
			return LOCTEXT("WindowModeTip", "How the game is shown. Borderless fills the screen at its own resolution, and switching to another program is instant; Fullscreen gives the screen to the game at the resolution below; Windowed shows it in a window of that size. Alt+Enter or F11 switches between a window and the full screen.");
		case EAquariaSetting::Resolution:
			return LOCTEXT("ResolutionTip", "In Fullscreen, the screen's resolution, up to its own; in Windowed, the window's size. Borderless always uses the screen's own: to draw fewer pixels there, lower the resolution scale.");
		default:
			return FText::GetEmpty();
		}
	}

	/** AquariaUIFormat::Percent stops at 100%; these settings go above it. */
	FText Percent(double Value)
	{
		return FText::Format(LOCTEXT("Percent", "{0}%"), FText::AsNumber(FMath::RoundToInt32(100.0 * Value)));
	}

	FAquariaSettingRowView MakeRow(const FAquariaSettings& Settings, EAquariaSetting Setting, bool bIntegratedGpu, const FAquariaScreen& Screen)
	{
		FAquariaSettingRowView Row;
		Row.Setting = Setting;
		Row.Label = Label(Setting);
		Row.Tooltip = Tooltip(Setting);
		Row.Value = AquariaSettingsView::ValueText(Settings, Setting, bIntegratedGpu, Screen);
		Row.bSwitch = AquariaSettings::IsSwitch(Setting);
		Row.bOn = AquariaSettings::IsOn(Settings, Setting);
		Row.bCanDecrease = !Row.bSwitch && AquariaSettings::CanStep(Settings, Setting, -1, Screen);
		Row.bCanIncrease = !Row.bSwitch && AquariaSettings::CanStep(Settings, Setting, 1, Screen);
		return Row;
	}

	FAquariaSettingsSectionView MakeSection(const FAquariaSettings& Settings, const FText& Title, std::initializer_list<EAquariaSetting> Rows, bool bIntegratedGpu = false,
		const FAquariaScreen& Screen = FAquariaScreen())
	{
		FAquariaSettingsSectionView Section;
		Section.Title = Title;
		for (const EAquariaSetting Setting : Rows)
		{
			Section.Rows.Add(MakeRow(Settings, Setting, bIntegratedGpu, Screen));
		}
		return Section;
	}
}

FText AquariaSettingsView::ValueText(const FAquariaSettings& Settings, EAquariaSetting Setting, bool bIntegratedGpu, const FAquariaScreen& Screen)
{
	if (AquariaSettings::IsSwitch(Setting))
	{
		return AquariaSettings::IsOn(Settings, Setting) ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off");
	}
	switch (Setting)
	{
	case EAquariaSetting::UiScale:
		return AquariaSettingsViewImpl::Percent(Settings.UiScale);
	case EAquariaSetting::TextSize:
		return AquariaSettings::GetTextSizeName(Settings.TextSize);
	case EAquariaSetting::CameraSpeed:
		return AquariaSettingsViewImpl::Percent(Settings.CameraSpeed);
	case EAquariaSetting::MessageSeconds:
		return FText::Format(LOCTEXT("Seconds", "{0} s"), FText::AsNumber(FMath::RoundToInt32(Settings.MessageSeconds)));
	case EAquariaSetting::MasterVolume:
		return AquariaSettingsViewImpl::Percent(Settings.MasterVolume);
	case EAquariaSetting::AmbienceVolume:
		return AquariaSettingsViewImpl::Percent(Settings.AmbienceVolume);
	case EAquariaSetting::EquipmentVolume:
		return AquariaSettingsViewImpl::Percent(Settings.EquipmentVolume);
	case EAquariaSetting::InterfaceVolume:
		return AquariaSettingsViewImpl::Percent(Settings.InterfaceVolume);
	case EAquariaSetting::GraphicsQuality:
		return Settings.GraphicsQuality == EAquariaGraphicsQuality::Auto
			? FText::Format(LOCTEXT("AutoChose", "Auto ({0})"), AquariaSettings::GetQualityName(AquariaGraphics::Resolve(Settings, bIntegratedGpu).ChosenQuality))
			: AquariaSettings::GetQualityName(Settings.GraphicsQuality);
	case EAquariaSetting::AntiAliasing:
		return Settings.AntiAliasing == EAquariaAntiAliasing::Auto
			? FText::Format(LOCTEXT("AutoChose", "Auto ({0})"), AquariaSettings::GetAntiAliasingName(AquariaGraphics::Resolve(Settings, bIntegratedGpu).ChosenAntiAliasing))
			: AquariaSettings::GetAntiAliasingName(Settings.AntiAliasing);
	case EAquariaSetting::ResolutionScale:
		return Settings.ResolutionScale == 0 ? LOCTEXT("ScaleAuto", "Auto")
			: FText::Format(LOCTEXT("Percent", "{0}%"), FText::AsNumber(Settings.ResolutionScale));
	case EAquariaSetting::FrameRateLimit:
		return Settings.FrameRateLimit <= 0 ? LOCTEXT("NoLimit", "None")
			: FText::Format(LOCTEXT("Fps", "{0} FPS"), FText::AsNumber(Settings.FrameRateLimit));
	case EAquariaSetting::WindowMode:
		return AquariaSettings::GetWindowModeName(Settings.WindowMode);
	case EAquariaSetting::Resolution:
	{
		const FText Size = AquariaDisplay::FormatSize(AquariaDisplay::ResolveResolution(Settings, Screen));
		if (Settings.WindowMode == EAquariaWindowMode::Borderless)
		{
			return FText::Format(LOCTEXT("ResolutionScreen", "The screen's: {0}"), Size);
		}
		if (Settings.Resolution == FIntPoint::ZeroValue)
		{
			return Settings.WindowMode == EAquariaWindowMode::Fullscreen ? FText::Format(LOCTEXT("ResolutionOwn", "{0} (the screen's)"), Size)
				: FText::Format(LOCTEXT("ResolutionLargest", "{0} (the largest)"), Size);
		}
		return Size;
	}
	default:
		return FText::GetEmpty();
	}
}

FAquariaSettingsView AquariaSettingsView::Build(const FAquariaSettings& Settings, const TArray<FString>& LoadNotes, bool bAvailable, bool bWriteFailed,
	bool bIntegratedGpu, bool bGraphicsApplied, const FAquariaDisplayStatus& Display)
{
	using namespace AquariaSettingsViewImpl;
	FAquariaSettingsView View;
	View.Sections.Add(MakeSection(Settings, LOCTEXT("Display", "Display"), { EAquariaSetting::UiScale, EAquariaSetting::TextSize, EAquariaSetting::HighContrast }));
	View.Sections.Add(MakeSection(Settings, LOCTEXT("Camera", "Camera"), { EAquariaSetting::CameraSpeed, EAquariaSetting::InvertCameraY, EAquariaSetting::ReducedMotion }));
	View.Sections.Add(MakeSection(Settings, LOCTEXT("Messages", "Messages"),
		{ EAquariaSetting::MessageSeconds, EAquariaSetting::DayReports, EAquariaSetting::GoalMessages, EAquariaSetting::FeedingReports, EAquariaSetting::WearWarnings }));
	View.Sections.Add(MakeSection(Settings, LOCTEXT("Sound", "Sound"),
		{ EAquariaSetting::MasterVolume, EAquariaSetting::AmbienceVolume, EAquariaSetting::EquipmentVolume, EAquariaSetting::InterfaceVolume, EAquariaSetting::Mute }));
	View.Sections.Add(MakeSection(Settings, LOCTEXT("Graphics", "Graphics"),
		{ EAquariaSetting::WindowMode, EAquariaSetting::Resolution, EAquariaSetting::GraphicsQuality, EAquariaSetting::AntiAliasing, EAquariaSetting::ResolutionScale,
			EAquariaSetting::FrameRateLimit, EAquariaSetting::VSync },
		bIntegratedGpu, Display.Screen));
	if (bAvailable && Display.bPending)
	{
		View.bDisplayPending = true;
		View.DisplaySecondsLeft = FMath::Max(0, Display.SecondsLeft);
		View.DisplayQuestion = FText::Format(LOCTEXT("DisplayQuestion", "Keep this display? Unless you keep it, it goes back to {0} in {1} s."),
			AquariaDisplay::Describe(Display.Kept), FText::AsNumber(FMath::Max(0, Display.SecondsLeft)));
		View.KeepTooltip = LOCTEXT("KeepTip", "Keep the window and resolution as they are now.");
		View.RevertTooltip = FText::Format(LOCTEXT("RevertTip", "Go back to {0} now."), AquariaDisplay::Describe(Display.Kept));
	}
	View.bCanReset = bAvailable && Settings != FAquariaSettings();
	View.ResetTooltip = View.bCanReset
		? LOCTEXT("ResetTip", "Put every setting back to its default.")
		: LOCTEXT("ResetNothing", "Every setting is at its default.");
	if (!bAvailable)
	{
		View.Problems.Add(LOCTEXT("Unavailable", "Settings cannot be changed here: this world has no game instance to keep them."));
	}
	for (const FString& Note : LoadNotes)
	{
		// Notes on the whole file name it already; those on one value do not.
		View.Problems.Add(Note.StartsWith(TEXT("The settings file")) ? FText::FromString(Note)
			: FText::Format(LOCTEXT("LoadNote", "The settings file: {0}"), FText::FromString(Note)));
	}
	if (bWriteFailed)
	{
		View.Problems.Add(LOCTEXT("WriteFailed", "The settings could not be written to their file: they apply until the game closes."));
	}
	View.Notes.Add(LOCTEXT("NoteWhere", "Settings are kept for you on this computer, apart from saved games: loading a game does not change them."));
	if (!bGraphicsApplied || !Display.bApplied)
	{
		View.Notes.Add(LOCTEXT("NoteGraphicsEditor", "The graphics and window settings apply when the game runs on its own: here (in the editor) they are kept but the editor's own are used."));
	}
	View.Notes.Add(FText::Format(LOCTEXT("NoteDisplay", "A change to the window or resolution goes back by itself after {0} seconds unless you keep it, in case the screen cannot show it."),
		FText::AsNumber(FMath::RoundToInt32(AquariaDisplay::ConfirmSeconds))));
	View.Notes.Add(LOCTEXT("NoteAlways", "A fish dying, a part failing and a missed feeding are always said, in any aquarium of the room, whatever the message settings; a message you did not ask for waits until they have been on screen for the message time."));
	return View;
}

#undef LOCTEXT_NAMESPACE
