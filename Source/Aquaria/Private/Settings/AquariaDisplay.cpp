#include "Settings/AquariaDisplay.h"

#include "Aquaria.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "UnrealEngine.h"

#define LOCTEXT_NAMESPACE "AquariaDisplay"

namespace AquariaDisplayImpl
{
	EWindowMode::Type ToEngine(EAquariaWindowMode Mode)
	{
		switch (Mode)
		{
		case EAquariaWindowMode::Fullscreen: return EWindowMode::Fullscreen;
		case EAquariaWindowMode::Windowed:   return EWindowMode::Windowed;
		default:                             return EWindowMode::WindowedFullscreen;
		}
	}

	EAquariaWindowMode FromEngine(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen: return EAquariaWindowMode::Fullscreen;
		case EWindowMode::Windowed:   return EAquariaWindowMode::Windowed;
		default:                      return EAquariaWindowMode::Borderless;
		}
	}

	/** Adds each of Sizes from MinWidth x MinHeight up to Max (both sides), once. */
	void AddFitting(TArray<FIntPoint>& Choices, TConstArrayView<FIntPoint> Sizes, FIntPoint Max)
	{
		for (const FIntPoint Size : Sizes)
		{
			if (Size.X >= AquariaDisplay::MinWidth && Size.Y >= AquariaDisplay::MinHeight && Size.X <= Max.X && Size.Y <= Max.Y)
			{
				Choices.AddUnique(Size);
			}
		}
	}

	/** The game viewport's size, "1920x1080" ("0x0" when its window has just opened, not yet sized), or "none". */
	FString DescribeViewport()
	{
		const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		return Viewport ? FString::Printf(TEXT("%dx%d"), Viewport->GetSizeXY().X, Viewport->GetSizeXY().Y) : FString(TEXT("none"));
	}

	FString DescribeEngine()
	{
		const TOptional<FAquariaDisplayPlan> Engine = AquariaDisplay::GetEngineDisplay();
		return Engine.IsSet() ? AquariaDisplay::Describe(Engine.GetValue()).ToString() : FString(TEXT("no window"));
	}
}

FAquariaScreen::FAquariaScreen()
	: Modes(AquariaDisplay::GetCommonResolutions())
{
}

void FAquariaDisplayConfirm::Start(const FAquariaSettings& InKept, double NowSeconds)
{
	if (!bPending)
	{
		Kept = InKept;
		bPending = true;
	}
	DeadlineSeconds = NowSeconds + AquariaDisplay::ConfirmSeconds;
}

void FAquariaDisplayConfirm::Clear()
{
	bPending = false;
	DeadlineSeconds = 0.0;
}

int32 FAquariaDisplayConfirm::GetSecondsLeft(double NowSeconds) const
{
	return bPending ? FMath::Max(0, FMath::CeilToInt32(DeadlineSeconds - NowSeconds)) : 0;
}

bool FAquariaDisplayConfirm::HasExpired(double NowSeconds) const
{
	return bPending && NowSeconds >= DeadlineSeconds;
}

TConstArrayView<FIntPoint> AquariaDisplay::GetCommonResolutions()
{
	static const FIntPoint Common[] = {
		{ 1280, 720 }, { 1280, 800 }, { 1366, 768 }, { 1440, 900 }, { 1600, 900 }, { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 },
		{ 2560, 1080 }, { 2560, 1440 }, { 2560, 1600 }, { 3440, 1440 }, { 3840, 2160 },
	};
	return Common;
}

TArray<FIntPoint> AquariaDisplay::GetResolutionChoices(EAquariaWindowMode Mode, const FAquariaScreen& Screen)
{
	using namespace AquariaDisplayImpl;
	TArray<FIntPoint> Choices;
	if (Mode == EAquariaWindowMode::Borderless || Screen.Desktop.X <= 0 || Screen.Desktop.Y <= 0)
	{
		return Choices;
	}
	if (Mode == EAquariaWindowMode::Fullscreen)
	{
		// What the screen lists up to its own, which is always offered (even below the smallest). The
		// engine replaces a resolution its screen does not list (with the screen's own, when it lists none).
		AddFitting(Choices, Screen.Modes, Screen.Desktop);
		Choices.AddUnique(Screen.Desktop);
	}
	else
	{
		// Any size can be a window's: the screen's and the common ones that fit.
		const FIntPoint Fits(FMath::FloorToInt32(Screen.Desktop.X * WindowShare), FMath::FloorToInt32(Screen.Desktop.Y * WindowShare));
		AddFitting(Choices, Screen.Modes, Fits);
		AddFitting(Choices, GetCommonResolutions(), Fits);
		if (Choices.IsEmpty())
		{
			Choices.Add(Fits);
		}
	}
	Choices.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	return Choices;
}

FIntPoint AquariaDisplay::ResolveResolution(const FAquariaSettings& Settings, const FAquariaScreen& Screen)
{
	if (Settings.WindowMode == EAquariaWindowMode::Borderless)
	{
		return Screen.Desktop;
	}
	const TArray<FIntPoint> Choices = GetResolutionChoices(Settings.WindowMode, Screen);
	if (Choices.IsEmpty())
	{
		return Screen.Desktop;
	}
	if (Settings.Resolution == FIntPoint::ZeroValue)
	{
		return Choices.Last();
	}
	if (Choices.Contains(Settings.Resolution))
	{
		return Settings.Resolution;
	}
	// Chosen on another screen: the nearest in area (the narrower on a tie).
	const int64 Wanted = static_cast<int64>(Settings.Resolution.X) * Settings.Resolution.Y;
	FIntPoint Best = Choices[0];
	int64 BestGap = MAX_int64;
	for (const FIntPoint Choice : Choices)
	{
		const int64 Gap = FMath::Abs(static_cast<int64>(Choice.X) * Choice.Y - Wanted);
		if (Gap < BestGap)
		{
			Best = Choice;
			BestGap = Gap;
		}
	}
	return Best;
}

FAquariaDisplayPlan AquariaDisplay::Resolve(const FAquariaSettings& Settings, const FAquariaScreen& Screen)
{
	FAquariaDisplayPlan Plan;
	Plan.Mode = Settings.WindowMode;
	Plan.Size = ResolveResolution(Settings, Screen);
	return Plan;
}

bool AquariaDisplay::IsSameDisplay(const FAquariaSettings& A, const FAquariaSettings& B)
{
	return A.WindowMode == B.WindowMode && A.Resolution == B.Resolution;
}

void AquariaDisplay::CopyDisplay(const FAquariaSettings& From, FAquariaSettings& To)
{
	To.WindowMode = From.WindowMode;
	To.Resolution = From.Resolution;
}

FString AquariaDisplay::ToText(FIntPoint Resolution)
{
	return Resolution == FIntPoint::ZeroValue ? FString(LargestText) : FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);
}

bool AquariaDisplay::ParseText(const FString& Text, FIntPoint& Out)
{
	if (Text.Equals(LargestText, ESearchCase::CaseSensitive))
	{
		Out = FIntPoint::ZeroValue;
		return true;
	}
	auto IsDigits = [](const FString& Part)
	{
		if (Part.IsEmpty() || Part.Len() > 5)
		{
			return false;
		}
		for (const TCHAR Character : Part)
		{
			if (Character < TEXT('0') || Character > TEXT('9'))
			{
				return false;
			}
		}
		return true;
	};
	FString Width;
	FString Height;
	if (!Text.Split(TEXT("x"), &Width, &Height, ESearchCase::CaseSensitive) || !IsDigits(Width) || !IsDigits(Height))
	{
		return false;
	}
	Out = FIntPoint(FCString::Atoi(*Width), FCString::Atoi(*Height));
	return true;
}

FText AquariaDisplay::FormatSize(FIntPoint Size)
{
	return FText::Format(LOCTEXT("Size", "{0} × {1}"), FText::AsNumber(Size.X, &FNumberFormattingOptions::DefaultNoGrouping()),
		FText::AsNumber(Size.Y, &FNumberFormattingOptions::DefaultNoGrouping()));
}

FText AquariaDisplay::Describe(const FAquariaDisplayPlan& Plan)
{
	return FText::Format(LOCTEXT("Describe", "{0}, {1}"), AquariaSettings::GetWindowModeName(Plan.Mode), FormatSize(Plan.Size));
}

FAquariaScreen AquariaDisplay::QueryScreen()
{
	FAquariaScreen Screen;
	if (!FSlateApplication::IsInitialized())
	{
		// No window: the default screen stands.
		return Screen;
	}
	// What the card lists, and nothing when it lists none.
	Screen.Modes.Reset();
	// Slate keeps the screens' metrics up to date.
	FDisplayMetrics Metrics;
	// Its constructor leaves the sizes unset.
	Metrics.PrimaryDisplayWidth = 0;
	Metrics.PrimaryDisplayHeight = 0;
	FSlateApplication::Get().GetCachedDisplayMetrics(Metrics);
	// The engine puts a full-screen window on the monitor its user settings name, else on the main one.
	const UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	int32 Index = User ? User->GetClosestMonitorIndex() : INDEX_NONE;
	if (!Metrics.MonitorInfo.IsValidIndex(Index))
	{
		Index = Metrics.MonitorInfo.IndexOfByPredicate([](const FMonitorInfo& Monitor) { return Monitor.bIsPrimary; });
	}
	if (Metrics.MonitorInfo.IsValidIndex(Index))
	{
		const FMonitorInfo& Monitor = Metrics.MonitorInfo[Index];
		const FIntPoint Desktop(Monitor.DisplayRect.Right - Monitor.DisplayRect.Left, Monitor.DisplayRect.Bottom - Monitor.DisplayRect.Top);
		if (Desktop.X > 0 && Desktop.Y > 0)
		{
			Screen.Desktop = Desktop;
		}
		else if (Monitor.NativeWidth > 0 && Monitor.NativeHeight > 0)
		{
			Screen.Desktop = FIntPoint(Monitor.NativeWidth, Monitor.NativeHeight);
		}
		// The list the engine checks a Fullscreen resolution against (FSceneViewport::ResizeFrame).
		FScreenResolutionArray Resolutions;
		if (GDynamicRHI && RHIGetAvailableResolutionsForDisplay(Resolutions, /*bIgnoreRefreshRate*/ true, Monitor.NativeHandle))
		{
			for (const FScreenResolutionRHI& Resolution : Resolutions)
			{
				Screen.Modes.AddUnique(FIntPoint(static_cast<int32>(Resolution.Width), static_cast<int32>(Resolution.Height)));
			}
		}
	}
	else if (Metrics.PrimaryDisplayWidth > 0 && Metrics.PrimaryDisplayHeight > 0)
	{
		Screen.Desktop = FIntPoint(Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight);
	}
	return Screen;
}

bool AquariaDisplay::IsWindowSetByCommandLine()
{
	// The options the engine reads in UGameEngine::ConditionallyOverrideSettings.
	const TCHAR* Line = FCommandLine::Get();
	int32 Side = 0;
	FString Resolution;
	return FParse::Param(Line, TEXT("Windowed")) || FParse::Param(Line, TEXT("SimMobile")) || FParse::Param(Line, TEXT("FullScreen"))
		|| FParse::Value(Line, TEXT("ResX="), Side) || FParse::Value(Line, TEXT("ResY="), Side) || FParse::Value(Line, TEXT("Res="), Resolution);
}

bool AquariaDisplay::Apply(const FAquariaDisplayPlan& Plan, EApply How)
{
	using namespace AquariaDisplayImpl;
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Display: no engine user settings to apply %s to."), *Describe(Plan).ToString());
		return false;
	}
	const bool bStart = How == EApply::Start;
	if (bStart)
	{
		if (IsWindowSetByCommandLine())
		{
			// The measuring and smoke-test runs: their window is theirs, and the engine's user settings
			// (the player's display) are left as they are.
			UE_LOG(LogAquaria, Log, TEXT("Display: at start, the command line sets the window (the engine has %s; the viewport is %s); %s applies when the display settings change."),
				*DescribeEngine(), *DescribeViewport(), *Describe(Plan).ToString());
			return false;
		}
		// The engine's user settings take it, so the next start opens the window this way at once.
		User->SetFullscreenMode(ToEngine(Plan.Mode));
		User->SetScreenResolution(Plan.Size);
		User->ApplyResolutionSettings(/*bCheckForCommandLineOverrides*/ false);
		User->ConfirmVideoMode();
		User->SaveSettings();
	}
	else
	{
		// Only the window changes. The engine's user settings keep the display kept before: the engine
		// saves them when the game closes (UGameEngine::PreExit), so a game closed while a change waits
		// opens next with a display known to show.
		UGameUserSettings::RequestResolutionChange(Plan.Size.X, Plan.Size.Y, ToEngine(Plan.Mode), /*bInDoOverrides*/ false, User->GetClosestMonitorIndex());
		IConsoleManager::Get().CallAllConsoleVariableSinks();
	}
	UE_LOG(LogAquaria, Log, TEXT("Display: %s %s; the engine has %s; the viewport is %s."), bStart ? TEXT("at start,") : TEXT("trying"), *Describe(Plan).ToString(),
		*DescribeEngine(), *DescribeViewport());
	return true;
}

void AquariaDisplay::KeepInEngine(const FAquariaDisplayPlan& Plan)
{
	using namespace AquariaDisplayImpl;
	if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		User->SetFullscreenMode(ToEngine(Plan.Mode));
		User->SetScreenResolution(Plan.Size);
		// The window shows it already, and the engine does not resize for the resolution it has: this
		// sets the full-screen mode Alt+Enter and F11 switch to (r.FullScreenMode).
		User->ApplyResolutionSettings(/*bCheckForCommandLineOverrides*/ false);
		User->ConfirmVideoMode();
		User->SaveSettings();
	}
}

TOptional<FAquariaDisplayPlan> AquariaDisplay::GetEngineDisplay()
{
	if (!GEngine || GSystemResolution.ResX <= 0 || GSystemResolution.ResY <= 0)
	{
		return {};
	}
	FAquariaDisplayPlan Plan;
	Plan.Mode = AquariaDisplayImpl::FromEngine(GSystemResolution.WindowMode);
	Plan.Size = FIntPoint(GSystemResolution.ResX, GSystemResolution.ResY);
	return Plan;
}

#undef LOCTEXT_NAMESPACE
