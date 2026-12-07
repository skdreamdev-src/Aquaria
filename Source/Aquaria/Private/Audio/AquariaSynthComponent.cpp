#include "Audio/AquariaSynthComponent.h"

#include "Engine/World.h"
#include "Math/VectorRegister.h"

FAquariaSynthControls::FAquariaSynthControls()
{
	for (int32 Index = 0; Index < NumParams; ++Index)
	{
		Levels[Index].store(Index == static_cast<int32>(EAquariaSynthParam::Volume) ? 1.0f : 0.0f, std::memory_order_relaxed);
	}
	for (int32 Index = 0; Index < NumCues; ++Index)
	{
		CuesAsked[Index].store(0, std::memory_order_relaxed);
	}
	Seed.store(1, std::memory_order_relaxed);
}

FAquariaSynthGenerator::FAquariaSynthGenerator(const TSharedRef<const FAquariaSynthControls, ESPMode::ThreadSafe>& InControls, int32 SampleRate)
	: Controls(InControls)
{
	Synth.Configure(SampleRate, Controls->Seed.load(std::memory_order_relaxed));
	// Cues asked for before this playing began are not played late.
	for (int32 Index = 0; Index < FAquariaSynthControls::NumCues; ++Index)
	{
		CuesTaken[Index] = Controls->CuesAsked[Index].load(std::memory_order_relaxed);
	}
	// The player's volume at once (a quiet source does not start loud); the layers glide in.
	Synth.SetTarget(EAquariaSynthParam::Volume, Controls->Levels[static_cast<int32>(EAquariaSynthParam::Volume)].load(std::memory_order_relaxed));
	Synth.SnapToTarget(EAquariaSynthParam::Volume);
}

void FAquariaSynthGenerator::TakeRequests()
{
	for (int32 Index = 0; Index < FAquariaSynthControls::NumParams; ++Index)
	{
		Synth.SetTarget(static_cast<EAquariaSynthParam>(Index), Controls->Levels[Index].load(std::memory_order_relaxed));
	}
	for (int32 Index = 0; Index < FAquariaSynthControls::NumCues; ++Index)
	{
		const int32 Asked = Controls->CuesAsked[Index].load(std::memory_order_relaxed);
		const int32 New = Asked - CuesTaken[Index];
		CuesTaken[Index] = Asked;
		if (New > 0)
		{
			Synth.Trigger(static_cast<EAquariaSynthCue>(Index), New);
		}
	}
}

int32 FAquariaSynthGenerator::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!OutAudio || NumSamples <= 0)
	{
		return 0;
	}
	// Decaying filters and notes stay out of slow denormal arithmetic.
	FScopedFTZFloatMode FlushDenormals;
	// Mono: NumSamples is the number of frames.
	TakeRequests();
	Synth.Generate(OutAudio, NumSamples);
	return NumSamples;
}

UAquariaSynthComponent::UAquariaSynthComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	, Controls(MakeShared<FAquariaSynthControls, ESPMode::ThreadSafe>())
{
	NumChannels = 1;
}

void UAquariaSynthComponent::SetSeed(uint32 InSeed)
{
	Controls->Seed.store(InSeed, std::memory_order_relaxed);
}

void UAquariaSynthComponent::SetLevel(EAquariaSynthParam Param, float Value)
{
	const int32 Index = static_cast<int32>(Param);
	if (Index >= 0 && Index < FAquariaSynthControls::NumParams)
	{
		Controls->Levels[Index].store(FAquariaSynth::ClampParam(Param, Value), std::memory_order_relaxed);
	}
}

float UAquariaSynthComponent::GetLevel(EAquariaSynthParam Param) const
{
	const int32 Index = static_cast<int32>(Param);
	return Index >= 0 && Index < FAquariaSynthControls::NumParams ? Controls->Levels[Index].load(std::memory_order_relaxed) : 0.0f;
}

void UAquariaSynthComponent::PlayCue(EAquariaSynthCue Cue, int32 Count)
{
	const int32 Index = static_cast<int32>(Cue);
	if (Index >= 0 && Index < FAquariaSynthControls::NumCues && Count > 0)
	{
		Controls->CuesAsked[Index].fetch_add(Count, std::memory_order_relaxed);
	}
}

int32 UAquariaSynthComponent::GetCueCount(EAquariaSynthCue Cue) const
{
	const int32 Index = static_cast<int32>(Cue);
	return Index >= 0 && Index < FAquariaSynthControls::NumCues ? Controls->CuesAsked[Index].load(std::memory_order_relaxed) : 0;
}

ISoundGeneratorPtr UAquariaSynthComponent::CreateSoundGenerator(const FSoundGeneratorInitParams& InParams)
{
	// Each start of the source makes a generator (perhaps off the game thread): each playing has a
	// synth of its own, and shares only the controls with the game thread.
	return MakeShared<FAquariaSynthGenerator, ESPMode::ThreadSafe>(Controls.ToSharedRef(), FMath::RoundToInt32(InParams.SampleRate));
}

int32 UAquariaSynthComponent::RenderOffline(float* Out, int32 NumSamples, int32 SampleRate)
{
	if (!Out || NumSamples <= 0)
	{
		return 0;
	}
	if (!Offline || OfflineRate != SampleRate)
	{
		Offline = MakeUnique<FAquariaSynthGenerator>(Controls.ToSharedRef(), SampleRate);
		OfflineRate = SampleRate;
	}
	return Offline->OnGenerateAudio(Out, NumSamples);
}

const FAquariaSynth* UAquariaSynthComponent::GetOfflineSynth() const
{
	return Offline ? &Offline->GetSynth() : nullptr;
}

void UAquariaSynthComponent::OnRegister()
{
	Super::OnRegister();
	// Unregistering stopped the source (USynthComponent::OnUnregister) and nothing else starts it
	// again: one playing then (its components re-registered) plays on.
	if (bPlayOnRegister)
	{
		bPlayOnRegister = false;
		const UWorld* World = GetWorld();
		if (World && World->IsGameWorld())
		{
			Start();
		}
	}
}

void UAquariaSynthComponent::OnUnregister()
{
	bPlayOnRegister = IsActive() && !IsBeingDestroyed();
	Super::OnUnregister();
}
