#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "Sound/SoundGenerator.h"
#include "Audio/AquariaSynth.h"
#include <atomic>
#include "AquariaSynthComponent.generated.h"

/**
 * What the game thread asks of one sound source (M26): its levels as atomic targets, its cues as
 * atomic counters and its noise seed. Shared by the source and each generator the audio mixer
 * makes for it, so a generator the mixer keeps after the source is gone still reads valid memory.
 */
struct AQUARIA_API FAquariaSynthControls
{
	static constexpr int32 NumParams = static_cast<int32>(EAquariaSynthParam::Count);
	static constexpr int32 NumCues = static_cast<int32>(EAquariaSynthCue::Count);

	FAquariaSynthControls();

	std::atomic<float> Levels[NumParams];
	std::atomic<int32> CuesAsked[NumCues];
	std::atomic<uint32> Seed;
};

/**
 * One playing of a sound source (M26): an FAquariaSynth of its own, which the audio mixer makes
 * each time the source starts and renders on one thread. At the start of each block it takes the
 * levels and the cues asked for since the last. It starts at the player's volume at once, its
 * layers gliding in, and plays only the cues asked for after it was made. Denormal numbers are
 * flushed to zero while it renders.
 */
class AQUARIA_API FAquariaSynthGenerator : public ISoundGenerator
{
public:
	FAquariaSynthGenerator(const TSharedRef<const FAquariaSynthControls, ESPMode::ThreadSafe>& InControls, int32 SampleRate);

	// ISoundGenerator
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;
	virtual int32 GetNumChannels() const override { return 1; }

	const FAquariaSynth& GetSynth() const { return Synth; }

private:
	void TakeRequests();

	TSharedRef<const FAquariaSynthControls, ESPMode::ThreadSafe> Controls;
	FAquariaSynth Synth;
	int32 CuesTaken[FAquariaSynthControls::NumCues] = {};
};

/**
 * One of AQUARIA's sound sources (M26): an FAquariaSynth played through the engine's audio mixer.
 * The game thread sets levels (SetLevel) and asks for cues (PlayCue); each playing's generator
 * (FAquariaSynthGenerator) picks them up at the start of each block it renders. Levels pass as
 * atomic targets the synth glides to, and cues as atomic counters, so the game thread never waits
 * and nothing queues up while no audio device renders (in tests, or with -nosound): the levels and
 * counts can still be read back. A source playing when it is unregistered (its components
 * re-registered) plays again when it is registered.
 */
UCLASS(ClassGroup = (Aquaria))
class AQUARIA_API UAquariaSynthComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UAquariaSynthComponent(const FObjectInitializer& ObjectInitializer);

	/** The synth's noise seed: set before Start, so each source sounds a little different. */
	void SetSeed(uint32 InSeed);

	/** Sets the level Param glides to (clamped to its range; FAquariaSynth::ClampParam). */
	void SetLevel(EAquariaSynthParam Param, float Value);
	/** The level last set (Volume starts at 1, the others at 0). */
	float GetLevel(EAquariaSynthParam Param) const;

	/** Asks for a cue, Count times (FAquariaSynth::Trigger caps each block's). */
	void PlayCue(EAquariaSynthCue Cue, int32 Count = 1);
	/** How many times the cue was asked for since the component was made. */
	int32 GetCueCount(EAquariaSynthCue Cue) const;

	/**
	 * Renders NumSamples at SampleRate for tests and offline checks, on the game thread: through a
	 * generator of its own, made at the first call (and again for another rate), which takes the
	 * same levels and cues as a playing source and is separate from it.
	 */
	int32 RenderOffline(float* Out, int32 NumSamples, int32 SampleRate);
	/** The offline generator's synth, once RenderOffline has made it. */
	const FAquariaSynth* GetOfflineSynth() const;

protected:
	// USynthComponent
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& InParams) override;
	// UActorComponent
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	/** Never null (a pointer, not a reference, only so the engine's vtable-helper constructor compiles). */
	TSharedPtr<FAquariaSynthControls, ESPMode::ThreadSafe> Controls;
	/** Game thread only. */
	TUniquePtr<FAquariaSynthGenerator> Offline;
	int32 OfflineRate = 0;
	bool bPlayOnRegister = false;
};
