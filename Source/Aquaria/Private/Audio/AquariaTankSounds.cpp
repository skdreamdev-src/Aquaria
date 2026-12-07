#include "Audio/AquariaTankSounds.h"

#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Audio/AquariaSynthComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Settings/AquariaSettingsSubsystem.h"

FVector FAquariaTankSoundPlaces::Get(EAquariaTankVoice Voice) const
{
	switch (Voice)
	{
	case EAquariaTankVoice::Filter: return Filter;
	case EAquariaTankVoice::Air:    return Air;
	case EAquariaTankVoice::Feeder: return Feeder;
	default:                        return Water;
	}
}

FAquariaTankSoundLevels AquariaTankSounds::ComputeLevels(const FAquariaTankState& State)
{
	FAquariaTankSoundLevels Levels;
	double FlowShare = 0.0;
	bool bMotor = false;
	double Roughness = 0.0;
	for (const FAquariaFilterState& Filter : State.Filters)
	{
		// The flow is the last step's: a filter switched off or failed since is still, now.
		const bool bOwnPump = !Filter.IsAirDriven();
		const bool bStopped = !Filter.bPowered || (bOwnPump && Filter.HasPumpFailed());
		if (!bStopped && Filter.NominalFlowLph > 0.0 && FMath::IsFinite(Filter.CurrentFlowLph))
		{
			FlowShare = FMath::Max(FlowShare, FMath::Clamp(Filter.CurrentFlowLph / Filter.NominalFlowLph, 0.0, 1.0));
		}
		if (bOwnPump && !bStopped)
		{
			bMotor = true;
			const double Condition = FMath::IsFinite(Filter.PumpCondition) ? Filter.PumpCondition : 1.0;
			Roughness = FMath::Max(Roughness, FMath::Clamp((RoughBelowCondition - Condition) / RoughBelowCondition, 0.0, 1.0));
		}
	}
	// The pumps that run at the light of now, as the bubbles are drawn (a mode set takes effect at once).
	const double LightLevel = FAquariaTankSimulator::GetLightLevel(State);
	double AirLph = 0.0;
	for (const FAquariaAirPumpState& Pump : State.AirPumps)
	{
		if (Pump.RunsAtLightLevel(LightLevel))
		{
			AirLph += Pump.GetEffectiveAirflowLph();
		}
	}
	Levels.Water = static_cast<float>(StillWater + (1.0 - StillWater) * FlowShare);
	Levels.Hum = bMotor ? 1.0f : 0.0f;
	Levels.Roughness = static_cast<float>(Roughness);
	Levels.Trickle = static_cast<float>(FlowShare);
	Levels.BubbleRate = static_cast<float>(FMath::Clamp(AirLph * BubblesPerLph, 0.0, static_cast<double>(FAquariaSynth::MaxBubbleRate)));
	return Levels;
}

EAquariaSoundCategory AquariaTankSounds::GetCategory(EAquariaTankVoice Voice)
{
	return Voice == EAquariaTankVoice::Water || Voice == EAquariaTankVoice::Air ? EAquariaSoundCategory::Ambience : EAquariaSoundCategory::Equipment;
}

UAquariaTankSoundscape::UAquariaTankSoundscape()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsOnUpdateTransform = false;
}

void UAquariaTankSoundscape::StartSounds(uint32 Seed, const FAquariaTankSoundPlaces& Places)
{
	AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (bStarted || !Owner || !World || !World->IsGameWorld() || !IsRegistered())
	{
		return;
	}
	bStarted = true;
	if (Voices.IsEmpty())
	{
		FSoundAttenuationSettings Attenuation;
		Attenuation.bAttenuate = true;
		Attenuation.bSpatialize = true;
		Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		Attenuation.AttenuationShapeExtents = FVector(AquariaTankSounds::InnerRadiusCm, 0.0, 0.0);
		Attenuation.FalloffDistance = AquariaTankSounds::FalloffCm;
		static const TCHAR* const Names[] = { TEXT("WaterSound"), TEXT("FilterSound"), TEXT("AirSound"), TEXT("FeederSound") };
		static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EAquariaTankVoice::Count), "A name for each voice");
		for (int32 Index = 0; Index < static_cast<int32>(EAquariaTankVoice::Count); ++Index)
		{
			UAquariaSynthComponent* Voice = NewObject<UAquariaSynthComponent>(Owner, MakeUniqueObjectName(Owner, UAquariaSynthComponent::StaticClass(), FName(Names[Index])), RF_Transient);
			// Each source its own noise, so the water and the trickle never move together.
			Voice->SetSeed(HashCombine(Seed, static_cast<uint32>(Index + 1)));
			Voice->bAllowSpatialization = true;
			Voice->bOverrideAttenuation = true;
			Voice->AttenuationOverrides = Attenuation;
			Voice->SetupAttachment(this);
			Voice->RegisterComponent();
			Voices.Add(Voice);
		}
	}
	PlaceVoices(Places);
	ApplyLevels(Levels);
	if (UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (UAquariaSettingsSubsystem* Settings = GameInstance->GetSubsystem<UAquariaSettingsSubsystem>())
		{
			BoundSettings = Settings;
			SettingsChangedHandle = Settings->OnSettingsChanged.AddUObject(this, &UAquariaTankSoundscape::HandleSettingsChanged);
			ApplySettings(Settings->GetSettings());
		}
	}
	for (UAquariaSynthComponent* Voice : Voices)
	{
		// Without an audio device (tests, -nosound) Start does nothing, and the levels are still kept.
		Voice->Start();
	}
}

void UAquariaTankSoundscape::StopSounds()
{
	if (UAquariaSettingsSubsystem* Settings = BoundSettings.Get())
	{
		Settings->OnSettingsChanged.Remove(SettingsChangedHandle);
	}
	BoundSettings.Reset();
	SettingsChangedHandle.Reset();
	for (UAquariaSynthComponent* Voice : Voices)
	{
		if (Voice)
		{
			Voice->Stop();
		}
	}
	bStarted = false;
}

void UAquariaTankSoundscape::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSounds();
	Super::EndPlay(EndPlayReason);
}

void UAquariaTankSoundscape::PlaceVoices(const FAquariaTankSoundPlaces& Places)
{
	for (int32 Index = 0; Index < Voices.Num(); ++Index)
	{
		if (Voices[Index])
		{
			Voices[Index]->SetRelativeLocation(Places.Get(static_cast<EAquariaTankVoice>(Index)));
		}
	}
}

void UAquariaTankSoundscape::ApplyLevels(const FAquariaTankSoundLevels& InLevels)
{
	Levels = InLevels;
	if (UAquariaSynthComponent* Water = GetVoice(EAquariaTankVoice::Water))
	{
		Water->SetLevel(EAquariaSynthParam::Water, Levels.Water);
	}
	if (UAquariaSynthComponent* Filter = GetVoice(EAquariaTankVoice::Filter))
	{
		Filter->SetLevel(EAquariaSynthParam::Hum, Levels.Hum);
		Filter->SetLevel(EAquariaSynthParam::Roughness, Levels.Roughness);
		Filter->SetLevel(EAquariaSynthParam::Trickle, Levels.Trickle);
	}
	if (UAquariaSynthComponent* Air = GetVoice(EAquariaTankVoice::Air))
	{
		Air->SetLevel(EAquariaSynthParam::BubbleRate, Levels.BubbleRate);
	}
}

void UAquariaTankSoundscape::PlayHandFeeding()
{
	if (UAquariaSynthComponent* Water = GetVoice(EAquariaTankVoice::Water))
	{
		// A pinch of food: a few pieces land.
		Water->PlayCue(EAquariaSynthCue::Plop, 3);
	}
}

void UAquariaTankSoundscape::PlayFeederFeedings(int32 Count)
{
	UAquariaSynthComponent* Feeder = GetVoice(EAquariaTankVoice::Feeder);
	if (Feeder && Count > 0)
	{
		Feeder->PlayCue(EAquariaSynthCue::FeederTick, Count);
	}
}

void UAquariaTankSoundscape::ApplySettings(const FAquariaSettings& Settings)
{
	for (int32 Index = 0; Index < Voices.Num(); ++Index)
	{
		if (Voices[Index])
		{
			const EAquariaSoundCategory Category = AquariaTankSounds::GetCategory(static_cast<EAquariaTankVoice>(Index));
			Voices[Index]->SetLevel(EAquariaSynthParam::Volume, static_cast<float>(AquariaSettings::GetSoundVolume(Settings, Category)));
		}
	}
}

void UAquariaTankSoundscape::HandleSettingsChanged(const FAquariaSettings& Settings)
{
	ApplySettings(Settings);
}

UAquariaSynthComponent* UAquariaTankSoundscape::GetVoice(EAquariaTankVoice Voice) const
{
	const int32 Index = static_cast<int32>(Voice);
	return Voices.IsValidIndex(Index) ? Voices[Index].Get() : nullptr;
}
