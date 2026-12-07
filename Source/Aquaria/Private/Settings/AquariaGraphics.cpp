#include "Settings/AquariaGraphics.h"

#include "Aquaria.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "RHIGlobals.h"
#include "Scalability.h"

int32 AquariaGraphics::GetAntiAliasingMethod(EAquariaAntiAliasing AntiAliasing)
{
	switch (AntiAliasing)
	{
	case EAquariaAntiAliasing::Off:  return 0;
	case EAquariaAntiAliasing::Fxaa: return 1;
	case EAquariaAntiAliasing::Taa:  return 2;
	default:                         return 4;
	}
}

FAquariaGraphicsPlan AquariaGraphics::Resolve(const FAquariaSettings& Settings, bool bIntegratedGpu)
{
	FAquariaGraphicsPlan Plan;
	Plan.ChosenQuality = Settings.GraphicsQuality != EAquariaGraphicsQuality::Auto ? Settings.GraphicsQuality
		: bIntegratedGpu ? EAquariaGraphicsQuality::Low : EAquariaGraphicsQuality::High;
	Plan.QualityLevel = FMath::Clamp(static_cast<int32>(Plan.ChosenQuality) - 1, 0, 3);
	Plan.ChosenAntiAliasing = Settings.AntiAliasing != EAquariaAntiAliasing::Auto ? Settings.AntiAliasing
		: bIntegratedGpu ? EAquariaAntiAliasing::Fxaa : EAquariaAntiAliasing::Tsr;
	Plan.AntiAliasingMethod = GetAntiAliasingMethod(Plan.ChosenAntiAliasing);
	Plan.ResolutionScale = Settings.ResolutionScale == 0 ? 0
		: FMath::Clamp(Settings.ResolutionScale, AquariaSettings::MinResolutionScale, AquariaSettings::MaxResolutionScale);
	Plan.MaxFps = Settings.FrameRateLimit <= 0 ? 0
		: FMath::Clamp(Settings.FrameRateLimit, AquariaSettings::MinFrameRateLimit, AquariaSettings::MaxFrameRateLimit);
	Plan.bVSync = Settings.bVSync;
	return Plan;
}

void AquariaGraphics::Apply(const FAquariaGraphicsPlan& Plan, EAquariaGraphicsApply How)
{
	Scalability::FQualityLevels Levels;
	Levels.SetFromSingleQualityLevel(Plan.QualityLevel);
	if (Plan.ResolutionScale > 0)
	{
		Levels.ResolutionQuality = static_cast<float>(Plan.ResolutionScale);
	}
	const bool bPlayerSettings = How == EAquariaGraphicsApply::PlayerSettings;
	// The engine applies its user settings again when the window changes (Alt+Enter, F11): they take
	// the plan, so it applies the same. They are saved when the engine saves them (with the window's
	// mode); at the next start the plan is applied over them anyway.
	if (UGameUserSettings* User = bPlayerSettings && GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		User->SetOverallScalabilityLevel(Plan.QualityLevel);
		User->SetResolutionScaleValueEx(Levels.ResolutionQuality);
		User->SetFrameRateLimit(static_cast<float>(Plan.MaxFps));
		User->SetVSyncEnabled(Plan.bVSync);
	}
	Scalability::SetQualityLevels(Levels, /*bForce*/ true);

	IConsoleManager& Console = IConsoleManager::Get();
	const EConsoleVariableFlags Priority = bPlayerSettings ? ECVF_SetByGameOverride : ECVF_SetByCode;
	if (IConsoleVariable* Method = Console.FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->Set(Plan.AntiAliasingMethod, Priority);
	}
	if (IConsoleVariable* VSync = Console.FindConsoleVariable(TEXT("r.VSync")))
	{
		VSync->Set(Plan.bVSync ? 1 : 0, bPlayerSettings ? ECVF_SetByGameSetting : ECVF_SetByCode);
	}
	if (IConsoleVariable* MaxFps = Console.FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		MaxFps->Set(static_cast<float>(Plan.MaxFps), Priority);
	}
	UE_LOG(LogAquaria, Log, TEXT("Graphics: quality %d, anti-aliasing %d, resolution scale %d%%, frame limit %d, vsync %s."),
		Plan.QualityLevel, Plan.AntiAliasingMethod, Plan.ResolutionScale > 0 ? Plan.ResolutionScale : FMath::RoundToInt32(Levels.ResolutionQuality),
		Plan.MaxFps, Plan.bVSync ? TEXT("on") : TEXT("off"));
}

bool AquariaGraphics::IsIntegratedGpu()
{
	return GRHIDeviceIsIntegrated;
}
