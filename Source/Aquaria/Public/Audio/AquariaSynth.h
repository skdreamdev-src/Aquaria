#pragma once

#include "CoreMinimal.h"

/** A level the synth follows, glided to sample by sample (M26). */
enum class EAquariaSynthParam : uint8
{
	/** Moving water: soft filtered noise with a slow swell, 0..1. */
	Water,
	/** A filter motor's mains hum (100 and 200 Hz), 0..1. */
	Hum,
	/** How worn the motor sounds, 0..1: a third harmonic, a flutter and a rattle join the hum. */
	Roughness,
	/** Water running back from a filter's outlet: a band of noise that comes and goes, 0..1. */
	Trickle,
	/** Bubbles from an air stone, per second, 0..FAquariaSynth::MaxBubbleRate. */
	BubbleRate,
	/** The output's gain, 0..1: the player's volume settings. */
	Volume,
	Count
};

/** A short sound the synth plays once when asked (M26). */
enum class EAquariaSynthCue : uint8
{
	/** A button used. */
	Click,
	/** A button armed: pressing it again confirms. */
	Arm,
	/** A button that cannot be used. */
	Refuse,
	/** A problem: a death, a part failing, a missed feeding. */
	Problem,
	/** A report the player did not ask for: a day's pay, a goal, a feeding. */
	Report,
	/** Food landing on the water. */
	Plop,
	/** An automatic feeder's drum turning, and its food landing a moment later. */
	FeederTick,
	Count
};

/**
 * AQUARIA's sounds, made in code rather than recorded (M26): the game ships no audio files, so
 * none can come from a source it has no rights to. One synth makes any mix of the continuous
 * layers (water, a motor's hum, a trickle, bubbles) and plays the short cues on top.
 *
 * Mono, at any sample rate. Deterministic: the same seed, targets and cues give the same samples,
 * however the output is split into blocks. Levels glide to their targets, so a change never
 * clicks, and are put on them once within 1e-6, so a level fading out reaches 0 exactly. Every sample is finite and within [-1, 1]; the mix is designed to peak well below that,
 * and a soft limit above 0.8 keeps a pile-up within it (a sample that is not a number gives 0).
 * Nothing is allocated while generating. Not thread-safe: each FAquariaSynthGenerator owns one,
 * rendered on one thread, and hands it the targets and cues the game thread set.
 */
class AQUARIA_API FAquariaSynth
{
public:
	/** The most bubbles a second (BubbleRate's top). */
	static constexpr float MaxBubbleRate = 40.0f;
	/** The most tones (cues' notes and bubbles) sounding at once; more are not started. */
	static constexpr int32 MaxTones = 32;
	/** The most of those that may be bubbles, so a cue always finds room. */
	static constexpr int32 MaxBubbleTones = 16;
	/** At most this many of one cue start per Trigger; repeats of a button's cue sound once. */
	static constexpr int32 MaxTriggersPerCall = 3;

	FAquariaSynth();

	/** Resets everything: the levels to rest (Volume 1, the rest 0), no tones, the noise from Seed. SampleRate is clamped to 8000..192000. */
	void Configure(int32 InSampleRate, uint32 Seed);
	int32 GetSampleRate() const { return SampleRate; }

	/** Sets the level a parameter glides to, clamped to its range (ClampParam). */
	void SetTarget(EAquariaSynthParam Param, float Value);
	float GetTarget(EAquariaSynthParam Param) const;
	/** The level now, partway to its target. */
	float GetCurrent(EAquariaSynthParam Param) const;
	/** Puts every level at its target at once. */
	void SnapToTargets();
	/** Puts one level at its target at once (a source starting at the player's volume). */
	void SnapToTarget(EAquariaSynthParam Param);

	/**
	 * Starts a cue, Count times (0..MaxTriggersPerCall). The button cues (Click, Arm, Refuse,
	 * Problem, Report) sound once whatever the count; plops and feeder turns are spread out.
	 */
	void Trigger(EAquariaSynthCue Cue, int32 Count = 1);

	/** Writes NumSamples mono samples to Out. */
	void Generate(float* Out, int32 NumSamples);

	/** Tones sounding (or waiting to start). */
	int32 GetActiveTones() const { return Tones.Num(); }
	/** Bubbles started since Configure. */
	int64 GetBubblesStarted() const { return BubblesStarted; }
	/** The most tones sounding at once since Configure (never above MaxTones). */
	int32 GetMostTones() const { return MostTones; }

	/** Value within Param's range; a value that is not a number gives 0. */
	static float ClampParam(EAquariaSynthParam Param, float Value);
	static float GetParamMax(EAquariaSynthParam Param);

private:
	/** One decaying note: a sine gliding from StartHz to EndHz, with an optional partial and noise. */
	struct FTone
	{
		double Phase = 0.0;
		double PartialPhase = 0.0;
		float StartHz = 440.0f;
		float EndHz = 440.0f;
		float GlideSamples = 0.0f;
		float AttackSamples = 1.0f;
		float Amp = 0.0f;
		float Env = 1.0f;
		float Decay = 0.0f;
		float PartialRatio = 2.0f;
		float PartialAmp = 0.0f;
		float PartialEnv = 1.0f;
		float PartialDecay = 0.0f;
		float NoiseAmp = 0.0f;
		int32 Delay = 0;
		int32 Age = 0;
		int32 Length = 0;
		bool bBubble = false;
	};

	struct FToneSpec
	{
		float StartHz = 440.0f;
		float EndHz = 440.0f;
		float GlideSeconds = 0.0f;
		float AttackSeconds = 0.001f;
		/** Time for the note to fall to 1/e. */
		float TauSeconds = 0.05f;
		float Amp = 0.05f;
		float DelaySeconds = 0.0f;
		float PartialRatio = 2.0f;
		float PartialAmp = 0.0f;
		float NoiseAmp = 0.0f;
	};

	float NextUniform();
	float NextNoise();
	float OnePole(float CutoffHz) const;
	bool StartTone(const FToneSpec& Spec, bool bBubble = false);
	void StartBubble();
	void StartPlop(float DelaySeconds, float Amp);
	float RenderWater();
	float RenderHum();
	float RenderTrickle();
	float RenderTones();

	int32 SampleRate = 48000;
	uint32 Rng = 1;
	int64 SampleCount = 0;
	int64 BubblesStarted = 0;
	int32 BubbleTones = 0;
	int32 MostTones = 0;

	float Targets[static_cast<int32>(EAquariaSynthParam::Count)];
	float Current[static_cast<int32>(EAquariaSynthParam::Count)];
	float Glide[static_cast<int32>(EAquariaSynthParam::Count)];

	TArray<FTone, TInlineAllocator<MaxTones>> Tones;

	// Water.
	float WaterA1 = 0.0f;
	float WaterA2 = 0.0f;
	float LapHighA = 0.0f;
	float LapLowA = 0.0f;
	float WaterLow1 = 0.0f;
	float WaterLow2 = 0.0f;
	float LapHigh = 0.0f;
	float LapLow = 0.0f;
	double SwellPhaseA = 0.0;
	double SwellPhaseB = 0.0;
	float Swell = 0.7f;

	// Hum.
	double HumPhase = 0.0;
	float FlutterA = 0.0f;
	float Flutter = 0.0f;

	// Trickle (a Chamberlin state-variable band-pass).
	float TrickleF = 0.0f;
	float TrickleLow = 0.0f;
	float TrickleBand = 0.0f;
	float TrickleEnvA = 0.0f;
	float TrickleEnv = 0.0f;
};
