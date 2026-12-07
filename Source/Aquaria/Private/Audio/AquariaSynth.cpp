#include "Audio/AquariaSynth.h"

namespace AquariaSynthImpl
{
	constexpr int32 NumParams = static_cast<int32>(EAquariaSynthParam::Count);
	constexpr double TwoPi = 2.0 * UE_DOUBLE_PI;
	/** Below this a layer is not rendered (its state waits where it was). */
	constexpr float Silent = 1e-5f;
	/** A level this close to its target is put on it, so a fading level reaches 0 exactly rather than shrinking towards denormal numbers. */
	constexpr float SnapWithin = 1e-6f;
	/** A note ends when it has fallen this far (-80 dB). */
	constexpr float EndLevel = 1e-4f;
	/** The swell is worked out every this many samples. */
	constexpr int32 ControlInterval = 32;

	/** How long each level takes to glide most of the way (its time constant), seconds. */
	constexpr float GlideSeconds[NumParams] = {
		0.25f, // Water
		0.15f, // Hum
		0.5f,  // Roughness
		0.2f,  // Trickle
		0.3f,  // BubbleRate
		0.03f  // Volume
	};

	// Each layer's gain at level 1, chosen so the layers sit low and together peak well below 1.
	constexpr float WaterLowGain = 0.55f;
	constexpr float WaterLapGain = 0.09f;
	constexpr float HumGain = 0.018f;
	constexpr float TrickleGain = 0.05f;
	/** Above this the output is softly limited, never reaching 1. */
	constexpr float LimitStart = 0.8f;

	/** The hum's fundamental: mains at 50 Hz makes a motor hum at twice that. */
	constexpr double HumHz = 100.0;
	constexpr float TrickleHz = 2500.0f;
	constexpr float TrickleDamping = 1.2f;

	float SoftLimit(float Sample)
	{
		if (!FMath::IsFinite(Sample))
		{
			// Never expected; silence is the safe answer.
			return 0.0f;
		}
		const float Size = FMath::Abs(Sample);
		if (Size <= LimitStart)
		{
			return Sample;
		}
		const float Over = (Size - LimitStart) / (1.0f - LimitStart);
		const float Limited = LimitStart + (1.0f - LimitStart) * Over / (1.0f + Over);
		return FMath::Clamp(Sample < 0.0f ? -Limited : Limited, -1.0f, 1.0f);
	}
}

FAquariaSynth::FAquariaSynth()
{
	Configure(48000, 1);
}

void FAquariaSynth::Configure(int32 InSampleRate, uint32 Seed)
{
	using namespace AquariaSynthImpl;
	SampleRate = FMath::Clamp(InSampleRate, 8000, 192000);
	Rng = Seed != 0 ? Seed : 0x9E3779B9u;
	SampleCount = 0;
	BubblesStarted = 0;
	BubbleTones = 0;
	MostTones = 0;
	Tones.Reset();
	for (int32 Index = 0; Index < NumParams; ++Index)
	{
		const float Rest = Index == static_cast<int32>(EAquariaSynthParam::Volume) ? 1.0f : 0.0f;
		Targets[Index] = Rest;
		Current[Index] = Rest;
		Glide[Index] = 1.0f - FMath::Exp(-1.0f / (GlideSeconds[Index] * static_cast<float>(SampleRate)));
	}
	WaterA1 = OnePole(500.0f);
	WaterA2 = OnePole(250.0f);
	LapHighA = OnePole(2000.0f);
	LapLowA = OnePole(600.0f);
	WaterLow1 = WaterLow2 = LapHigh = LapLow = 0.0f;
	SwellPhaseA = 0.0;
	SwellPhaseB = 0.25;
	Swell = 0.7f;
	HumPhase = 0.0;
	FlutterA = OnePole(20.0f);
	Flutter = 0.0f;
	TrickleF = 2.0f * FMath::Sin(UE_PI * FMath::Min(TrickleHz, 0.16f * static_cast<float>(SampleRate)) / static_cast<float>(SampleRate));
	TrickleLow = TrickleBand = 0.0f;
	TrickleEnvA = OnePole(15.0f);
	TrickleEnv = 0.0f;
}

float FAquariaSynth::OnePole(float CutoffHz) const
{
	return 1.0f - FMath::Exp(-2.0f * UE_PI * CutoffHz / static_cast<float>(SampleRate));
}

float FAquariaSynth::GetParamMax(EAquariaSynthParam Param)
{
	return Param == EAquariaSynthParam::BubbleRate ? MaxBubbleRate : 1.0f;
}

float FAquariaSynth::ClampParam(EAquariaSynthParam Param, float Value)
{
	return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, GetParamMax(Param)) : 0.0f;
}

void FAquariaSynth::SetTarget(EAquariaSynthParam Param, float Value)
{
	const int32 Index = static_cast<int32>(Param);
	if (Index >= 0 && Index < AquariaSynthImpl::NumParams)
	{
		Targets[Index] = ClampParam(Param, Value);
	}
}

float FAquariaSynth::GetTarget(EAquariaSynthParam Param) const
{
	const int32 Index = static_cast<int32>(Param);
	return Index >= 0 && Index < AquariaSynthImpl::NumParams ? Targets[Index] : 0.0f;
}

float FAquariaSynth::GetCurrent(EAquariaSynthParam Param) const
{
	const int32 Index = static_cast<int32>(Param);
	return Index >= 0 && Index < AquariaSynthImpl::NumParams ? Current[Index] : 0.0f;
}

void FAquariaSynth::SnapToTargets()
{
	for (int32 Index = 0; Index < AquariaSynthImpl::NumParams; ++Index)
	{
		Current[Index] = Targets[Index];
	}
}

void FAquariaSynth::SnapToTarget(EAquariaSynthParam Param)
{
	const int32 Index = static_cast<int32>(Param);
	if (Index >= 0 && Index < AquariaSynthImpl::NumParams)
	{
		Current[Index] = Targets[Index];
	}
}

float FAquariaSynth::NextUniform()
{
	// xorshift32: fast, and the same on every machine.
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return static_cast<float>(Rng >> 8) * (1.0f / 16777216.0f);
}

float FAquariaSynth::NextNoise()
{
	return 2.0f * NextUniform() - 1.0f;
}

bool FAquariaSynth::StartTone(const FToneSpec& Spec, bool bBubble)
{
	if (Tones.Num() >= MaxTones || (bBubble && BubbleTones >= MaxBubbleTones))
	{
		return false;
	}
	const float Rate = static_cast<float>(SampleRate);
	FTone& Tone = Tones.AddDefaulted_GetRef();
	MostTones = FMath::Max(MostTones, Tones.Num());
	Tone.StartHz = Spec.StartHz;
	Tone.EndHz = Spec.EndHz;
	Tone.GlideSamples = FMath::Max(Spec.GlideSeconds * Rate, 0.0f);
	Tone.AttackSamples = FMath::Max(Spec.AttackSeconds * Rate, 1.0f);
	Tone.Amp = Spec.Amp;
	const float TauSamples = FMath::Max(Spec.TauSeconds * Rate, 1.0f);
	Tone.Decay = FMath::Exp(-1.0f / TauSamples);
	Tone.PartialRatio = Spec.PartialRatio;
	Tone.PartialAmp = Spec.PartialAmp;
	// Upper partials die away sooner, as on a struck bar.
	Tone.PartialDecay = FMath::Exp(-1.6f / TauSamples);
	Tone.NoiseAmp = Spec.NoiseAmp;
	Tone.Delay = FMath::Max(FMath::RoundToInt32(Spec.DelaySeconds * Rate), 0);
	Tone.Length = FMath::CeilToInt32(Tone.AttackSamples + TauSamples * -FMath::Loge(AquariaSynthImpl::EndLevel));
	Tone.bBubble = bBubble;
	if (bBubble)
	{
		++BubbleTones;
	}
	return true;
}

void FAquariaSynth::StartBubble()
{
	// A bubble rings at a pitch set by its size, rising as it leaves the stone (Minnaert's
	// resonance, simplified): small bubbles ring higher and shorter.
	const float Size = NextUniform();
	FToneSpec Spec;
	Spec.StartHz = 500.0f * FMath::Pow(3.2f, Size);
	Spec.EndHz = Spec.StartHz * 1.5f;
	Spec.TauSeconds = 0.004f + 0.010f * (1.0f - Size);
	Spec.GlideSeconds = 4.0f * Spec.TauSeconds;
	Spec.AttackSeconds = 0.0005f;
	Spec.Amp = 0.025f + 0.025f * NextUniform();
	if (StartTone(Spec, true))
	{
		++BubblesStarted;
	}
}

void FAquariaSynth::StartPlop(float DelaySeconds, float Amp)
{
	// A drop of food: a short, quickly rising note, like a drip.
	FToneSpec Spec;
	Spec.StartHz = 280.0f + 140.0f * NextUniform();
	Spec.EndHz = Spec.StartHz * 3.2f;
	Spec.GlideSeconds = 0.03f;
	Spec.AttackSeconds = 0.001f;
	Spec.TauSeconds = 0.022f;
	Spec.Amp = Amp;
	Spec.DelaySeconds = DelaySeconds;
	StartTone(Spec);
}

void FAquariaSynth::Trigger(EAquariaSynthCue Cue, int32 Count)
{
	Count = FMath::Clamp(Count, 0, MaxTriggersPerCall);
	if (Count == 0)
	{
		return;
	}
	auto Note = [](float Hz, float Delay, float Tau, float Amp, float PartialRatio, float PartialAmp)
	{
		FToneSpec Spec;
		Spec.StartHz = Hz;
		Spec.EndHz = Hz;
		Spec.DelaySeconds = Delay;
		Spec.AttackSeconds = 0.003f;
		Spec.TauSeconds = Tau;
		Spec.Amp = Amp;
		Spec.PartialRatio = PartialRatio;
		Spec.PartialAmp = PartialAmp;
		return Spec;
	};
	switch (Cue)
	{
	case EAquariaSynthCue::Click:
	{
		FToneSpec Spec = Note(2000.0f, 0.0f, 0.010f, 0.09f, 2.01f, 0.25f);
		Spec.EndHz = 1600.0f;
		Spec.GlideSeconds = 0.008f;
		Spec.AttackSeconds = 0.0008f;
		Spec.NoiseAmp = 0.02f;
		StartTone(Spec);
		break;
	}
	case EAquariaSynthCue::Arm:
		// Two rising notes: "again?"
		StartTone(Note(660.0f, 0.0f, 0.07f, 0.07f, 2.0f, 0.2f));
		StartTone(Note(880.0f, 0.075f, 0.08f, 0.07f, 2.0f, 0.2f));
		break;
	case EAquariaSynthCue::Refuse:
	{
		// Two low, falling bumps: "no".
		FToneSpec First = Note(260.0f, 0.0f, 0.06f, 0.11f, 2.0f, 0.35f);
		First.EndHz = 190.0f;
		First.GlideSeconds = 0.1f;
		FToneSpec Second = Note(200.0f, 0.09f, 0.05f, 0.08f, 2.0f, 0.35f);
		Second.EndHz = 150.0f;
		Second.GlideSeconds = 0.08f;
		StartTone(First);
		StartTone(Second);
		break;
	}
	case EAquariaSynthCue::Problem:
		// A falling pair of soft bells (an inharmonic partial), longer than the others.
		StartTone(Note(880.0f, 0.0f, 0.40f, 0.08f, 2.76f, 0.3f));
		StartTone(Note(659.3f, 0.16f, 0.45f, 0.08f, 2.76f, 0.3f));
		break;
	case EAquariaSynthCue::Report:
		// A rising fifth, quieter and shorter than a problem.
		StartTone(Note(523.3f, 0.0f, 0.30f, 0.06f, 2.0f, 0.15f));
		StartTone(Note(784.0f, 0.11f, 0.35f, 0.06f, 2.0f, 0.15f));
		break;
	case EAquariaSynthCue::Plop:
		for (int32 Index = 0; Index < Count; ++Index)
		{
			StartPlop(Index == 0 ? 0.0f : Index * (0.07f + 0.05f * NextUniform()), 0.11f);
		}
		break;
	case EAquariaSynthCue::FeederTick:
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Start = Index * 0.6f;
			// The drum's ratchet: two dry ticks, then the food landing.
			FToneSpec Tick = Note(1300.0f, Start, 0.005f, 0.05f, 2.0f, 0.0f);
			Tick.EndHz = 1100.0f;
			Tick.GlideSeconds = 0.004f;
			Tick.AttackSeconds = 0.0005f;
			Tick.NoiseAmp = 0.06f;
			FToneSpec Tock = Tick;
			Tock.StartHz = 1000.0f;
			Tock.EndHz = 900.0f;
			Tock.Amp = 0.045f;
			Tock.NoiseAmp = 0.05f;
			Tock.DelaySeconds = Start + 0.085f;
			StartTone(Tick);
			StartTone(Tock);
			StartPlop(Start + 0.32f, 0.08f);
		}
		break;
	default:
		break;
	}
}

float FAquariaSynth::RenderWater()
{
	using namespace AquariaSynthImpl;
	if (SampleCount % ControlInterval == 0)
	{
		// A slow swell from two unrelated cycles (14 s and 34 s), so it never quite repeats.
		const double Step = static_cast<double>(ControlInterval) / SampleRate;
		SwellPhaseA = FMath::Fmod(SwellPhaseA + 0.071 * Step, 1.0);
		SwellPhaseB = FMath::Fmod(SwellPhaseB + 0.029 * Step, 1.0);
		Swell = static_cast<float>(0.7 + 0.3 * FMath::Sin(TwoPi * SwellPhaseA) * (0.6 + 0.4 * FMath::Sin(TwoPi * SwellPhaseB)));
	}
	const float Noise = NextNoise();
	// A low wash (two low-passes) and a faint lapping band (between two others).
	WaterLow1 += WaterA1 * (Noise - WaterLow1);
	WaterLow2 += WaterA2 * (WaterLow1 - WaterLow2);
	LapHigh += LapHighA * (Noise - LapHigh);
	LapLow += LapLowA * (Noise - LapLow);
	return WaterLowGain * WaterLow2 * Swell + WaterLapGain * (LapHigh - LapLow) * (1.3f - Swell);
}

float FAquariaSynth::RenderHum()
{
	using namespace AquariaSynthImpl;
	HumPhase += HumHz / SampleRate;
	HumPhase -= FMath::FloorToDouble(HumPhase);
	float Sin = 0.0f;
	float Cos = 0.0f;
	FMath::SinCos(&Sin, &Cos, static_cast<float>(TwoPi * HumPhase));
	// The fundamental and its octave (sin 2x = 2 sin x cos x).
	float Hum = Sin + 0.5f * (2.0f * Sin * Cos);
	const float Rough = Current[static_cast<int32>(EAquariaSynthParam::Roughness)];
	if (Rough > Silent)
	{
		// A worn motor: a third harmonic (sin 3x = 3 sin x - 4 sin^3 x), a wavering level, and a
		// rattle of noise once a cycle.
		Hum += Rough * 0.35f * (3.0f * Sin - 4.0f * Sin * Sin * Sin);
		Flutter += FlutterA * (NextNoise() - Flutter);
		Hum *= 1.0f + Rough * FMath::Clamp(8.0f * Flutter, -0.6f, 0.6f);
		float Gate = 0.5f + 0.5f * Cos;
		Gate *= Gate;
		Gate *= Gate;
		Hum += Rough * 0.6f * Gate * NextNoise();
	}
	return HumGain * Hum;
}

float FAquariaSynth::RenderTrickle()
{
	using namespace AquariaSynthImpl;
	const float Noise = NextNoise();
	TrickleLow += TrickleF * TrickleBand;
	const float High = Noise - TrickleLow - TrickleDamping * TrickleBand;
	TrickleBand += TrickleF * High;
	// Comes and goes: a slow random level.
	TrickleEnv += TrickleEnvA * (NextNoise() - TrickleEnv);
	const float Level = 0.2f + FMath::Min(FMath::Abs(TrickleEnv) * 60.0f, 1.8f);
	return TrickleGain * TrickleBand * Level;
}

float FAquariaSynth::RenderTones()
{
	using namespace AquariaSynthImpl;
	const double Rate = static_cast<double>(SampleRate);
	float Sum = 0.0f;
	for (int32 Index = Tones.Num() - 1; Index >= 0; --Index)
	{
		FTone& Tone = Tones[Index];
		if (Tone.Delay > 0)
		{
			--Tone.Delay;
			continue;
		}
		const float Hz = Tone.Age < Tone.GlideSamples
			? Tone.StartHz + (Tone.EndHz - Tone.StartHz) * (static_cast<float>(Tone.Age) / Tone.GlideSamples)
			: Tone.EndHz;
		Tone.Phase += Hz / Rate;
		Tone.Phase -= FMath::FloorToDouble(Tone.Phase);
		float Env = Tone.Env;
		if (Tone.Age < Tone.AttackSamples)
		{
			Env *= (Tone.Age + 1.0f) / Tone.AttackSamples;
		}
		float Value = FMath::Sin(static_cast<float>(TwoPi * Tone.Phase));
		if (Tone.PartialAmp > 0.0f)
		{
			Tone.PartialPhase += Hz * Tone.PartialRatio / Rate;
			Tone.PartialPhase -= FMath::FloorToDouble(Tone.PartialPhase);
			Value += Tone.PartialAmp * Tone.PartialEnv * FMath::Sin(static_cast<float>(TwoPi * Tone.PartialPhase));
			Tone.PartialEnv *= Tone.PartialDecay;
		}
		Sum += Tone.Amp * Env * Value;
		if (Tone.NoiseAmp > 0.0f)
		{
			Sum += Tone.NoiseAmp * Env * NextNoise();
		}
		Tone.Env *= Tone.Decay;
		if (++Tone.Age >= Tone.Length)
		{
			if (Tone.bBubble)
			{
				--BubbleTones;
			}
			// The last tone, already rendered this sample, takes this place.
			Tones.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}
	return Sum;
}

void FAquariaSynth::Generate(float* Out, int32 NumSamples)
{
	using namespace AquariaSynthImpl;
	if (!Out || NumSamples <= 0)
	{
		return;
	}
	constexpr int32 WaterIndex = static_cast<int32>(EAquariaSynthParam::Water);
	constexpr int32 HumIndex = static_cast<int32>(EAquariaSynthParam::Hum);
	constexpr int32 TrickleIndex = static_cast<int32>(EAquariaSynthParam::Trickle);
	constexpr int32 BubbleIndex = static_cast<int32>(EAquariaSynthParam::BubbleRate);
	constexpr int32 VolumeIndex = static_cast<int32>(EAquariaSynthParam::Volume);
	const float InvRate = 1.0f / static_cast<float>(SampleRate);
	for (int32 Sample = 0; Sample < NumSamples; ++Sample)
	{
		for (int32 Index = 0; Index < NumParams; ++Index)
		{
			const float Gap = Targets[Index] - Current[Index];
			Current[Index] = FMath::Abs(Gap) < SnapWithin ? Targets[Index] : Current[Index] + Glide[Index] * Gap;
		}
		float Mix = 0.0f;
		if (Current[WaterIndex] > Silent)
		{
			Mix += Current[WaterIndex] * RenderWater();
		}
		if (Current[HumIndex] > Silent)
		{
			Mix += Current[HumIndex] * RenderHum();
		}
		if (Current[TrickleIndex] > Silent)
		{
			Mix += Current[TrickleIndex] * RenderTrickle();
		}
		if (Current[BubbleIndex] > Silent && NextUniform() < Current[BubbleIndex] * InvRate)
		{
			// Bubbles leave the stone at random (a Poisson process at the rate).
			StartBubble();
		}
		if (!Tones.IsEmpty())
		{
			Mix += RenderTones();
		}
		Out[Sample] = SoftLimit(Mix * Current[VolumeIndex]);
		++SampleCount;
	}
}
