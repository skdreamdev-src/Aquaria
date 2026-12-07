#include "Settings/AquariaSettings.h"

#include "Dom/JsonObject.h"
#include "Settings/AquariaDisplay.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "AquariaSettings"

namespace AquariaSettingsImpl
{
	/** A message's time steps through these, seconds. */
	constexpr double MessagePresets[] = { 4.0, 6.0, 8.0, 12.0, 20.0, 30.0 };
	constexpr double Tolerance = 1e-6;

	const TCHAR* TextSizeKey(EAquariaTextSize Size)
	{
		switch (Size)
		{
		case EAquariaTextSize::Small:  return TEXT("small");
		case EAquariaTextSize::Large:  return TEXT("large");
		case EAquariaTextSize::Larger: return TEXT("larger");
		default:                       return TEXT("normal");
		}
	}

	bool ParseTextSize(const FString& Key, EAquariaTextSize& Out)
	{
		for (const EAquariaTextSize Size : { EAquariaTextSize::Small, EAquariaTextSize::Normal, EAquariaTextSize::Large, EAquariaTextSize::Larger })
		{
			if (Key.Equals(TextSizeKey(Size), ESearchCase::CaseSensitive))
			{
				Out = Size;
				return true;
			}
		}
		return false;
	}

	const TCHAR* QualityKey(EAquariaGraphicsQuality Quality)
	{
		switch (Quality)
		{
		case EAquariaGraphicsQuality::Low:    return TEXT("low");
		case EAquariaGraphicsQuality::Medium: return TEXT("medium");
		case EAquariaGraphicsQuality::High:   return TEXT("high");
		case EAquariaGraphicsQuality::Epic:   return TEXT("epic");
		default:                              return TEXT("auto");
		}
	}

	const TCHAR* AntiAliasingKey(EAquariaAntiAliasing AntiAliasing)
	{
		switch (AntiAliasing)
		{
		case EAquariaAntiAliasing::Tsr:  return TEXT("tsr");
		case EAquariaAntiAliasing::Taa:  return TEXT("taa");
		case EAquariaAntiAliasing::Fxaa: return TEXT("fxaa");
		case EAquariaAntiAliasing::Off:  return TEXT("off");
		default:                         return TEXT("auto");
		}
	}

	/** Reads one of an enum's keys (KeyOf names each of its Count values); false for any other text. */
	template <typename EnumType>
	bool ParseKey(const FString& Text, int32 Count, const TCHAR* (*KeyOf)(EnumType), EnumType& Out)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Text.Equals(KeyOf(static_cast<EnumType>(Index)), ESearchCase::CaseSensitive))
			{
				Out = static_cast<EnumType>(Index);
				return true;
			}
		}
		return false;
	}

	const TCHAR* WindowModeKey(EAquariaWindowMode Mode)
	{
		switch (Mode)
		{
		case EAquariaWindowMode::Fullscreen: return TEXT("fullscreen");
		case EAquariaWindowMode::Windowed:   return TEXT("windowed");
		default:                             return TEXT("borderless");
		}
	}

	constexpr int32 QualityCount = static_cast<int32>(EAquariaGraphicsQuality::Epic) + 1;
	constexpr int32 AntiAliasingCount = static_cast<int32>(EAquariaAntiAliasing::Off) + 1;
	constexpr int32 WindowModeCount = static_cast<int32>(EAquariaWindowMode::Windowed) + 1;

	/** A frame rate limit's place in order: no limit (0) is above every other. */
	int64 FrameRateOrder(int32 Limit)
	{
		return Limit == 0 ? MAX_int64 : Limit;
	}

	/** The next of Values (in order of Order) from Value in Direction: a value off the list moves to the next one that way; Value itself at an end. */
	int32 StepThrough(int32 Value, TConstArrayView<int32> Values, int64 (*Order)(int32), int32 Direction)
	{
		const int64 Here = Order(Value);
		int32 Best = Value;
		for (const int32 Candidate : Values)
		{
			const int64 There = Order(Candidate);
			if (Direction > 0 ? There > Here && (Best == Value || There < Order(Best)) : There < Here && (Best == Value || There > Order(Best)))
			{
				Best = Candidate;
			}
		}
		return Best;
	}

	int64 PlainOrder(int32 Value)
	{
		return Value;
	}

	/** The next point of the grid Min, Min + Step, ... Max from Value in Direction (Value itself at an end). */
	double StepOnGrid(double Value, double Min, double Max, double Step, int32 Direction)
	{
		const double Index = (Value - Min) / Step;
		const double Next = Direction > 0 ? FMath::FloorToDouble(Index + Tolerance) + 1.0 : FMath::CeilToDouble(Index - Tolerance) - 1.0;
		return FMath::Clamp(Min + Next * Step, Min, Max);
	}

	double StepMessageSeconds(double Value, int32 Direction)
	{
		if (Direction > 0)
		{
			for (const double Preset : MessagePresets)
			{
				if (Preset > Value + Tolerance)
				{
					return Preset;
				}
			}
			return Value;
		}
		for (int32 Index = UE_ARRAY_COUNT(MessagePresets) - 1; Index >= 0; --Index)
		{
			if (MessagePresets[Index] < Value - Tolerance)
			{
				return MessagePresets[Index];
			}
		}
		return Value;
	}

	bool* FindSwitch(FAquariaSettings& Settings, EAquariaSetting Setting)
	{
		switch (Setting)
		{
		case EAquariaSetting::HighContrast:   return &Settings.bHighContrast;
		case EAquariaSetting::InvertCameraY:  return &Settings.bInvertCameraY;
		case EAquariaSetting::ReducedMotion:  return &Settings.bReducedMotion;
		case EAquariaSetting::DayReports:     return &Settings.bDayReports;
		case EAquariaSetting::GoalMessages:   return &Settings.bGoalMessages;
		case EAquariaSetting::FeedingReports: return &Settings.bFeedingReports;
		case EAquariaSetting::WearWarnings:   return &Settings.bWearWarnings;
		case EAquariaSetting::Mute:           return &Settings.bMuted;
		case EAquariaSetting::VSync:          return &Settings.bVSync;
		default:                              return nullptr;
		}
	}

	/** Clamps a value into Min..Max, or gives it Default when it is not a number; notes a change. */
	void SanitizeValue(double& Value, double Min, double Max, double Default, const TCHAR* Name, TArray<FString>* OutNotes)
	{
		const double Was = Value;
		Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Default;
		if (OutNotes && !(Value == Was))
		{
			OutNotes->Add(FMath::IsFinite(Was)
				? FString::Printf(TEXT("%s %g is outside %g..%g: %g is used."), Name, Was, Min, Max, Value)
				: FString::Printf(TEXT("%s is not a number: %g is used."), Name, Value));
		}
	}

	// The file's keys.
	const TCHAR* const KeyVersion = TEXT("version");
	const TCHAR* const KeyUiScale = TEXT("ui_scale");
	const TCHAR* const KeyTextSize = TEXT("text_size");
	const TCHAR* const KeyHighContrast = TEXT("high_contrast");
	const TCHAR* const KeyCameraSpeed = TEXT("camera_speed");
	const TCHAR* const KeyInvertCameraY = TEXT("invert_camera_y");
	const TCHAR* const KeyReducedMotion = TEXT("reduced_motion");
	const TCHAR* const KeyMessageSeconds = TEXT("message_seconds");
	const TCHAR* const KeyDayReports = TEXT("day_reports");
	const TCHAR* const KeyGoalMessages = TEXT("goal_messages");
	const TCHAR* const KeyFeedingReports = TEXT("feeding_reports");
	const TCHAR* const KeyWearWarnings = TEXT("wear_warnings");
	// Version 2 (M26).
	const TCHAR* const KeyMasterVolume = TEXT("master_volume");
	const TCHAR* const KeyAmbienceVolume = TEXT("ambience_volume");
	const TCHAR* const KeyEquipmentVolume = TEXT("equipment_volume");
	const TCHAR* const KeyInterfaceVolume = TEXT("interface_volume");
	const TCHAR* const KeyMuted = TEXT("muted");
	// Version 3 (M28).
	const TCHAR* const KeyGraphicsQuality = TEXT("graphics_quality");
	const TCHAR* const KeyAntiAliasing = TEXT("anti_aliasing");
	const TCHAR* const KeyResolutionScale = TEXT("resolution_scale");
	const TCHAR* const KeyFrameRateLimit = TEXT("frame_rate_limit");
	const TCHAR* const KeyVSync = TEXT("vsync");
	// Version 4 (M31).
	const TCHAR* const KeyWindowMode = TEXT("window_mode");
	const TCHAR* const KeyResolution = TEXT("resolution");

	/** A volume setting's value, or null for another setting. */
	double* FindVolume(FAquariaSettings& Settings, EAquariaSetting Setting)
	{
		switch (Setting)
		{
		case EAquariaSetting::MasterVolume:    return &Settings.MasterVolume;
		case EAquariaSetting::AmbienceVolume:  return &Settings.AmbienceVolume;
		case EAquariaSetting::EquipmentVolume: return &Settings.EquipmentVolume;
		case EAquariaSetting::InterfaceVolume: return &Settings.InterfaceVolume;
		default:                               return nullptr;
		}
	}

	void ReadNumber(const FJsonObject& Root, const TCHAR* Key, double& Out, TArray<FString>& OutNotes)
	{
		const TSharedPtr<FJsonValue> Value = Root.TryGetField(Key);
		if (!Value.IsValid())
		{
			OutNotes.Add(FString::Printf(TEXT("%s is missing: its default is used."), Key));
		}
		else if (Value->Type != EJson::Number)
		{
			OutNotes.Add(FString::Printf(TEXT("%s is not a number: its default is used."), Key));
		}
		else
		{
			Out = Value->AsNumber();
		}
	}

	/** A whole number; a fraction is rounded, with a note. */
	void ReadWhole(const FJsonObject& Root, const TCHAR* Key, int32& Out, TArray<FString>& OutNotes)
	{
		double Value = Out;
		ReadNumber(Root, Key, Value, OutNotes);
		if (!FMath::IsFinite(Value) || FMath::Abs(Value) > 1.0e6)
		{
			OutNotes.Add(FString::Printf(TEXT("%s is out of range: its default is used."), Key));
			return;
		}
		const int32 Whole = FMath::RoundToInt32(Value);
		if (Whole != Value)
		{
			OutNotes.Add(FString::Printf(TEXT("%s %g is not a whole number: %d is used."), Key, Value, Whole));
		}
		Out = Whole;
	}

	/** One of an enum's keys; anything else takes Default, with a note naming the keys. */
	template <typename EnumType>
	void ReadKey(const FJsonObject& Root, const TCHAR* Key, int32 Count, const TCHAR* (*KeyOf)(EnumType), EnumType Default, EnumType& Out, TArray<FString>& OutNotes)
	{
		FString Text;
		if (!Root.HasField(Key))
		{
			OutNotes.Add(FString::Printf(TEXT("%s is missing: its default is used."), Key));
		}
		else if (!Root.TryGetStringField(Key, Text) || !ParseKey(Text, Count, KeyOf, Out))
		{
			TArray<FString> Keys;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Keys.Add(KeyOf(static_cast<EnumType>(Index)));
			}
			OutNotes.Add(FString::Printf(TEXT("%s is not one of %s: %s is used."), Key, *FString::Join(Keys, TEXT(", ")), KeyOf(Default)));
			Out = Default;
		}
	}

	void ReadBool(const FJsonObject& Root, const TCHAR* Key, bool& Out, TArray<FString>& OutNotes)
	{
		const TSharedPtr<FJsonValue> Value = Root.TryGetField(Key);
		if (!Value.IsValid())
		{
			OutNotes.Add(FString::Printf(TEXT("%s is missing: its default is used."), Key));
		}
		else if (Value->Type != EJson::Boolean)
		{
			OutNotes.Add(FString::Printf(TEXT("%s is not true or false: its default is used."), Key));
		}
		else
		{
			Out = Value->AsBool();
		}
	}
}

bool FAquariaSettings::operator==(const FAquariaSettings& Other) const
{
	return UiScale == Other.UiScale && TextSize == Other.TextSize && bHighContrast == Other.bHighContrast
		&& CameraSpeed == Other.CameraSpeed && bInvertCameraY == Other.bInvertCameraY && bReducedMotion == Other.bReducedMotion
		&& MessageSeconds == Other.MessageSeconds && bDayReports == Other.bDayReports && bGoalMessages == Other.bGoalMessages
		&& bFeedingReports == Other.bFeedingReports && bWearWarnings == Other.bWearWarnings
		&& MasterVolume == Other.MasterVolume && AmbienceVolume == Other.AmbienceVolume && EquipmentVolume == Other.EquipmentVolume
		&& InterfaceVolume == Other.InterfaceVolume && bMuted == Other.bMuted
		&& GraphicsQuality == Other.GraphicsQuality && AntiAliasing == Other.AntiAliasing && ResolutionScale == Other.ResolutionScale
		&& FrameRateLimit == Other.FrameRateLimit && bVSync == Other.bVSync
		&& WindowMode == Other.WindowMode && Resolution == Other.Resolution;
}

double AquariaSettings::GetSoundVolume(const FAquariaSettings& Settings, EAquariaSoundCategory Category)
{
	if (Settings.bMuted)
	{
		return 0.0;
	}
	double Own = Settings.InterfaceVolume;
	switch (Category)
	{
	case EAquariaSoundCategory::Ambience:  Own = Settings.AmbienceVolume; break;
	case EAquariaSoundCategory::Equipment: Own = Settings.EquipmentVolume; break;
	default: break;
	}
	// Each within 0..1 even in settings not sanitized (a value that is not a number is silent).
	auto Unit = [](double Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0, 1.0) : 0.0; };
	return Unit(Settings.MasterVolume) * Unit(Own);
}

double AquariaSettings::GetTextScale(EAquariaTextSize Size)
{
	switch (Size)
	{
	case EAquariaTextSize::Small:  return 0.9;
	case EAquariaTextSize::Large:  return 1.15;
	case EAquariaTextSize::Larger: return 1.3;
	default:                       return 1.0;
	}
}

FText AquariaSettings::GetTextSizeName(EAquariaTextSize Size)
{
	switch (Size)
	{
	case EAquariaTextSize::Small:  return LOCTEXT("TextSmall", "Small");
	case EAquariaTextSize::Large:  return LOCTEXT("TextLarge", "Large");
	case EAquariaTextSize::Larger: return LOCTEXT("TextLarger", "Larger");
	default:                       return LOCTEXT("TextNormal", "Normal");
	}
}

FText AquariaSettings::GetQualityName(EAquariaGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EAquariaGraphicsQuality::Low:    return LOCTEXT("QualityLow", "Low");
	case EAquariaGraphicsQuality::Medium: return LOCTEXT("QualityMedium", "Medium");
	case EAquariaGraphicsQuality::High:   return LOCTEXT("QualityHigh", "High");
	case EAquariaGraphicsQuality::Epic:   return LOCTEXT("QualityEpic", "Epic");
	default:                              return LOCTEXT("QualityAuto", "Auto");
	}
}

FText AquariaSettings::GetAntiAliasingName(EAquariaAntiAliasing AntiAliasing)
{
	switch (AntiAliasing)
	{
	case EAquariaAntiAliasing::Tsr:  return LOCTEXT("AntiAliasingTsr", "TSR");
	case EAquariaAntiAliasing::Taa:  return LOCTEXT("AntiAliasingTaa", "TAA");
	case EAquariaAntiAliasing::Fxaa: return LOCTEXT("AntiAliasingFxaa", "FXAA");
	case EAquariaAntiAliasing::Off:  return LOCTEXT("AntiAliasingOff", "Off");
	default:                         return LOCTEXT("AntiAliasingAuto", "Auto");
	}
}

FText AquariaSettings::GetWindowModeName(EAquariaWindowMode Mode)
{
	switch (Mode)
	{
	case EAquariaWindowMode::Fullscreen: return LOCTEXT("WindowFullscreen", "Fullscreen");
	case EAquariaWindowMode::Windowed:   return LOCTEXT("WindowWindowed", "Windowed");
	default:                             return LOCTEXT("WindowBorderless", "Borderless");
	}
}

bool AquariaSettings::IsSwitch(EAquariaSetting Setting)
{
	FAquariaSettings Probe;
	return AquariaSettingsImpl::FindSwitch(Probe, Setting) != nullptr;
}

bool AquariaSettings::IsOn(const FAquariaSettings& Settings, EAquariaSetting Setting)
{
	FAquariaSettings Copy = Settings;
	const bool* Switch = AquariaSettingsImpl::FindSwitch(Copy, Setting);
	return Switch && *Switch;
}

void AquariaSettings::Sanitize(FAquariaSettings& Settings, TArray<FString>* OutNotes)
{
	using namespace AquariaSettingsImpl;
	const FAquariaSettings Defaults;
	SanitizeValue(Settings.UiScale, MinUiScale, MaxUiScale, Defaults.UiScale, KeyUiScale, OutNotes);
	SanitizeValue(Settings.CameraSpeed, MinCameraSpeed, MaxCameraSpeed, Defaults.CameraSpeed, KeyCameraSpeed, OutNotes);
	SanitizeValue(Settings.MessageSeconds, MinMessageSeconds, MaxMessageSeconds, Defaults.MessageSeconds, KeyMessageSeconds, OutNotes);
	SanitizeValue(Settings.MasterVolume, 0.0, 1.0, Defaults.MasterVolume, KeyMasterVolume, OutNotes);
	SanitizeValue(Settings.AmbienceVolume, 0.0, 1.0, Defaults.AmbienceVolume, KeyAmbienceVolume, OutNotes);
	SanitizeValue(Settings.EquipmentVolume, 0.0, 1.0, Defaults.EquipmentVolume, KeyEquipmentVolume, OutNotes);
	SanitizeValue(Settings.InterfaceVolume, 0.0, 1.0, Defaults.InterfaceVolume, KeyInterfaceVolume, OutNotes);
	if (static_cast<uint8>(Settings.TextSize) > static_cast<uint8>(EAquariaTextSize::Larger))
	{
		Settings.TextSize = Defaults.TextSize;
		if (OutNotes)
		{
			OutNotes->Add(TEXT("text_size is not a text size: normal is used."));
		}
	}
	if (static_cast<int32>(Settings.GraphicsQuality) >= QualityCount)
	{
		Settings.GraphicsQuality = Defaults.GraphicsQuality;
		if (OutNotes)
		{
			OutNotes->Add(TEXT("graphics_quality is not a quality: auto is used."));
		}
	}
	if (static_cast<int32>(Settings.AntiAliasing) >= AntiAliasingCount)
	{
		Settings.AntiAliasing = Defaults.AntiAliasing;
		if (OutNotes)
		{
			OutNotes->Add(TEXT("anti_aliasing is not a method: auto is used."));
		}
	}
	// 0 is Auto; any other scale is brought within the range.
	if (Settings.ResolutionScale != 0)
	{
		const int32 Was = Settings.ResolutionScale;
		Settings.ResolutionScale = Was < 0 ? Defaults.ResolutionScale : FMath::Clamp(Was, MinResolutionScale, MaxResolutionScale);
		if (OutNotes && Settings.ResolutionScale != Was)
		{
			OutNotes->Add(FString::Printf(TEXT("%s %d is outside %d..%d (or 0, auto): %d is used."), KeyResolutionScale, Was, MinResolutionScale, MaxResolutionScale, Settings.ResolutionScale));
		}
	}
	// 0 is no limit.
	if (Settings.FrameRateLimit != 0)
	{
		const int32 Was = Settings.FrameRateLimit;
		Settings.FrameRateLimit = Was < 0 ? Defaults.FrameRateLimit : FMath::Clamp(Was, MinFrameRateLimit, MaxFrameRateLimit);
		if (OutNotes && Settings.FrameRateLimit != Was)
		{
			OutNotes->Add(FString::Printf(TEXT("%s %d is outside %d..%d (or 0, none): %d is used."), KeyFrameRateLimit, Was, MinFrameRateLimit, MaxFrameRateLimit, Settings.FrameRateLimit));
		}
	}
	if (static_cast<int32>(Settings.WindowMode) >= WindowModeCount)
	{
		Settings.WindowMode = Defaults.WindowMode;
		if (OutNotes)
		{
			OutNotes->Add(TEXT("window_mode is not a window mode: borderless is used."));
		}
	}
	// (0, 0) is the largest; any other must have both sides. Whether the screen offers it is
	// AquariaDisplay::Resolve's to settle, as the screen can change.
	const FIntPoint Size = Settings.Resolution;
	if (Size != FIntPoint::ZeroValue && (Size.X < 1 || Size.Y < 1 || Size.X > MaxResolutionSide || Size.Y > MaxResolutionSide))
	{
		Settings.Resolution = Defaults.Resolution;
		if (OutNotes)
		{
			OutNotes->Add(FString::Printf(TEXT("%s %dx%d is not a resolution (each side 1..%d): the largest is used."), KeyResolution, Size.X, Size.Y, MaxResolutionSide));
		}
	}
}

bool AquariaSettings::CanStep(const FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction, const FAquariaScreen& Screen)
{
	FAquariaSettings Copy = Settings;
	return Step(Copy, Setting, Direction, Screen);
}

bool AquariaSettings::CanStep(const FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction)
{
	return CanStep(Settings, Setting, Direction, FAquariaScreen());
}

bool AquariaSettings::Step(FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction)
{
	return Step(Settings, Setting, Direction, FAquariaScreen());
}

bool AquariaSettings::Step(FAquariaSettings& Settings, EAquariaSetting Setting, int32 Direction, const FAquariaScreen& Screen)
{
	using namespace AquariaSettingsImpl;
	if (Direction == 0)
	{
		return false;
	}
	if (bool* Switch = FindSwitch(Settings, Setting))
	{
		*Switch = !*Switch;
		return true;
	}
	FAquariaSettings Before = Settings;
	Sanitize(Settings);
	switch (Setting)
	{
	case EAquariaSetting::UiScale:
		Settings.UiScale = StepOnGrid(Settings.UiScale, MinUiScale, MaxUiScale, UiScaleStep, Direction);
		break;
	case EAquariaSetting::CameraSpeed:
		Settings.CameraSpeed = StepOnGrid(Settings.CameraSpeed, MinCameraSpeed, MaxCameraSpeed, CameraSpeedStep, Direction);
		break;
	case EAquariaSetting::MessageSeconds:
		Settings.MessageSeconds = StepMessageSeconds(Settings.MessageSeconds, Direction);
		break;
	case EAquariaSetting::TextSize:
	{
		const int32 Next = FMath::Clamp(static_cast<int32>(Settings.TextSize) + (Direction > 0 ? 1 : -1), 0, static_cast<int32>(EAquariaTextSize::Larger));
		Settings.TextSize = static_cast<EAquariaTextSize>(Next);
		break;
	}
	case EAquariaSetting::GraphicsQuality:
		Settings.GraphicsQuality = static_cast<EAquariaGraphicsQuality>(FMath::Clamp(static_cast<int32>(Settings.GraphicsQuality) + (Direction > 0 ? 1 : -1), 0, QualityCount - 1));
		break;
	case EAquariaSetting::AntiAliasing:
		Settings.AntiAliasing = static_cast<EAquariaAntiAliasing>(FMath::Clamp(static_cast<int32>(Settings.AntiAliasing) + (Direction > 0 ? 1 : -1), 0, AntiAliasingCount - 1));
		break;
	case EAquariaSetting::ResolutionScale:
		Settings.ResolutionScale = StepThrough(Settings.ResolutionScale, ResolutionScales, &PlainOrder, Direction);
		break;
	case EAquariaSetting::FrameRateLimit:
		Settings.FrameRateLimit = StepThrough(Settings.FrameRateLimit, FrameRateLimits, &FrameRateOrder, Direction);
		break;
	case EAquariaSetting::WindowMode:
		Settings.WindowMode = static_cast<EAquariaWindowMode>(FMath::Clamp(static_cast<int32>(Settings.WindowMode) + (Direction > 0 ? 1 : -1), 0, WindowModeCount - 1));
		break;
	case EAquariaSetting::Resolution:
	{
		// Through what the screen offers in this mode, from the resolution it comes to now; the
		// largest is kept as (0, 0), so it follows the screen. Borderless has none to step.
		const TArray<FIntPoint> Choices = AquariaDisplay::GetResolutionChoices(Settings.WindowMode, Screen);
		const int32 Here = Choices.IndexOfByKey(AquariaDisplay::ResolveResolution(Settings, Screen));
		if (Here != INDEX_NONE)
		{
			const int32 Next = FMath::Clamp(Here + (Direction > 0 ? 1 : -1), 0, Choices.Num() - 1);
			if (Next != Here)
			{
				Settings.Resolution = Next == Choices.Num() - 1 ? FIntPoint::ZeroValue : Choices[Next];
			}
		}
		break;
	}
	default:
		if (double* Volume = FindVolume(Settings, Setting))
		{
			*Volume = StepOnGrid(*Volume, 0.0, 1.0, VolumeStep, Direction);
		}
		break;
	}
	if (Settings == Before)
	{
		return false;
	}
	return true;
}

FString AquariaSettings::ToJson(const FAquariaSettings& Settings)
{
	using namespace AquariaSettingsImpl;
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(KeyVersion, SchemaVersion);
	Root->SetNumberField(KeyUiScale, Settings.UiScale);
	Root->SetStringField(KeyTextSize, TextSizeKey(Settings.TextSize));
	Root->SetBoolField(KeyHighContrast, Settings.bHighContrast);
	Root->SetNumberField(KeyCameraSpeed, Settings.CameraSpeed);
	Root->SetBoolField(KeyInvertCameraY, Settings.bInvertCameraY);
	Root->SetBoolField(KeyReducedMotion, Settings.bReducedMotion);
	Root->SetNumberField(KeyMessageSeconds, Settings.MessageSeconds);
	Root->SetBoolField(KeyDayReports, Settings.bDayReports);
	Root->SetBoolField(KeyGoalMessages, Settings.bGoalMessages);
	Root->SetBoolField(KeyFeedingReports, Settings.bFeedingReports);
	Root->SetBoolField(KeyWearWarnings, Settings.bWearWarnings);
	Root->SetNumberField(KeyMasterVolume, Settings.MasterVolume);
	Root->SetNumberField(KeyAmbienceVolume, Settings.AmbienceVolume);
	Root->SetNumberField(KeyEquipmentVolume, Settings.EquipmentVolume);
	Root->SetNumberField(KeyInterfaceVolume, Settings.InterfaceVolume);
	Root->SetBoolField(KeyMuted, Settings.bMuted);
	Root->SetStringField(KeyGraphicsQuality, QualityKey(Settings.GraphicsQuality));
	Root->SetStringField(KeyAntiAliasing, AntiAliasingKey(Settings.AntiAliasing));
	Root->SetNumberField(KeyResolutionScale, Settings.ResolutionScale);
	Root->SetNumberField(KeyFrameRateLimit, Settings.FrameRateLimit);
	Root->SetBoolField(KeyVSync, Settings.bVSync);
	Root->SetStringField(KeyWindowMode, WindowModeKey(Settings.WindowMode));
	Root->SetStringField(KeyResolution, AquariaDisplay::ToText(Settings.Resolution));
	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Json);
	FJsonSerializer::Serialize(Root, Writer);
	return Json;
}

bool AquariaSettings::FromJson(const FString& Json, FAquariaSettings& Out, TArray<FString>& OutNotes)
{
	using namespace AquariaSettingsImpl;
	Out = FAquariaSettings();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutNotes.Add(TEXT("The settings file is not JSON: the default settings are used."));
		return false;
	}
	// A number, not a string that reads as one (TryGetNumberField would take "1"), like every value.
	const TSharedPtr<FJsonValue> VersionValue = Root->TryGetField(KeyVersion);
	const double Version = VersionValue.IsValid() && VersionValue->Type == EJson::Number ? VersionValue->AsNumber() : 0.0;
	if (!FMath::IsFinite(Version) || Version != FMath::RoundToDouble(Version) || Version < 1.0)
	{
		OutNotes.Add(TEXT("The settings file has no version: the default settings are used."));
		return false;
	}
	if (Version > SchemaVersion)
	{
		OutNotes.Add(FString::Printf(TEXT("The settings file is of version %d, from a later version of the game (this one reads %d): the default settings are used."),
			static_cast<int32>(FMath::Min(Version, 1.0e9)), SchemaVersion));
		return false;
	}

	ReadNumber(*Root, KeyUiScale, Out.UiScale, OutNotes);
	FString TextSize;
	if (!Root->HasField(KeyTextSize))
	{
		OutNotes.Add(FString::Printf(TEXT("%s is missing: its default is used."), KeyTextSize));
	}
	else if (!Root->TryGetStringField(KeyTextSize, TextSize) || !ParseTextSize(TextSize, Out.TextSize))
	{
		OutNotes.Add(FString::Printf(TEXT("%s is not small, normal, large or larger: normal is used."), KeyTextSize));
		Out.TextSize = EAquariaTextSize::Normal;
	}
	ReadBool(*Root, KeyHighContrast, Out.bHighContrast, OutNotes);
	ReadNumber(*Root, KeyCameraSpeed, Out.CameraSpeed, OutNotes);
	ReadBool(*Root, KeyInvertCameraY, Out.bInvertCameraY, OutNotes);
	ReadBool(*Root, KeyReducedMotion, Out.bReducedMotion, OutNotes);
	ReadNumber(*Root, KeyMessageSeconds, Out.MessageSeconds, OutNotes);
	ReadBool(*Root, KeyDayReports, Out.bDayReports, OutNotes);
	ReadBool(*Root, KeyGoalMessages, Out.bGoalMessages, OutNotes);
	ReadBool(*Root, KeyFeedingReports, Out.bFeedingReports, OutNotes);
	ReadBool(*Root, KeyWearWarnings, Out.bWearWarnings, OutNotes);
	// A version 1 file is from before the sound (M26): the sound takes its defaults without a note.
	if (Version >= 2.0)
	{
		ReadNumber(*Root, KeyMasterVolume, Out.MasterVolume, OutNotes);
		ReadNumber(*Root, KeyAmbienceVolume, Out.AmbienceVolume, OutNotes);
		ReadNumber(*Root, KeyEquipmentVolume, Out.EquipmentVolume, OutNotes);
		ReadNumber(*Root, KeyInterfaceVolume, Out.InterfaceVolume, OutNotes);
		ReadBool(*Root, KeyMuted, Out.bMuted, OutNotes);
	}
	// A version 1 or 2 file is from before the graphics settings (M28): they take their defaults.
	if (Version >= 3.0)
	{
		const FAquariaSettings Defaults;
		ReadKey(*Root, KeyGraphicsQuality, QualityCount, &QualityKey, Defaults.GraphicsQuality, Out.GraphicsQuality, OutNotes);
		ReadKey(*Root, KeyAntiAliasing, AntiAliasingCount, &AntiAliasingKey, Defaults.AntiAliasing, Out.AntiAliasing, OutNotes);
		ReadWhole(*Root, KeyResolutionScale, Out.ResolutionScale, OutNotes);
		ReadWhole(*Root, KeyFrameRateLimit, Out.FrameRateLimit, OutNotes);
		ReadBool(*Root, KeyVSync, Out.bVSync, OutNotes);
	}
	// A version 1 to 3 file is from before the display settings (M31): they take their defaults.
	if (Version >= 4.0)
	{
		const FAquariaSettings Defaults;
		ReadKey(*Root, KeyWindowMode, WindowModeCount, &WindowModeKey, Defaults.WindowMode, Out.WindowMode, OutNotes);
		FString Text;
		if (!Root->HasField(KeyResolution))
		{
			OutNotes.Add(FString::Printf(TEXT("%s is missing: its default is used."), KeyResolution));
		}
		else if (!Root->TryGetStringField(KeyResolution, Text) || !AquariaDisplay::ParseText(Text, Out.Resolution))
		{
			OutNotes.Add(FString::Printf(TEXT("%s is not WIDTHxHEIGHT (1920x1080) or %s: %s is used."), KeyResolution, AquariaDisplay::LargestText, AquariaDisplay::LargestText));
			Out.Resolution = Defaults.Resolution;
		}
	}
	Sanitize(Out, &OutNotes);
	return true;
}

#undef LOCTEXT_NAMESPACE
