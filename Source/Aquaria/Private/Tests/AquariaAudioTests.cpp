// M26 tests: the sounds made in code (FAquariaSynth), the source that plays them
// (UAquariaSynthComponent), and what the aquarium and the HUD ask of them. The tests render the
// samples themselves: they run without an audio device (-nosound), so what the speakers play is
// not heard here.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/AquariaSynth.h"
#include "Audio/AquariaSynthComponent.h"
#include "Audio/AquariaTankSounds.h"
#include "AquariaTankState.h"
#include <limits>

namespace AquariaAudioTests
{
	constexpr int32 Rate = 48000;

	TArray<float> Render(FAquariaSynth& Synth, double Seconds)
	{
		TArray<float> Out;
		Out.SetNumZeroed(FMath::RoundToInt32(Seconds * Synth.GetSampleRate()));
		Synth.Generate(Out.GetData(), Out.Num());
		return Out;
	}

	TArray<float> Slice(const TArray<float>& Samples, int32 Start, int32 Num = -1)
	{
		Start = FMath::Clamp(Start, 0, Samples.Num());
		Num = Num < 0 ? Samples.Num() - Start : FMath::Min(Num, Samples.Num() - Start);
		return TArray<float>(Samples.GetData() + Start, Num);
	}

	float Peak(const TArray<float>& Samples)
	{
		float Result = 0.0f;
		for (const float Sample : Samples)
		{
			Result = FMath::Max(Result, FMath::Abs(Sample));
		}
		return Result;
	}

	double Rms(const TArray<float>& Samples)
	{
		double Sum = 0.0;
		for (const float Sample : Samples)
		{
			Sum += static_cast<double>(Sample) * Sample;
		}
		return Samples.IsEmpty() ? 0.0 : FMath::Sqrt(Sum / Samples.Num());
	}

	/** How much the sound changes from one sample to the next, relative to its level: low for a deep sound, high for a hiss. */
	double Brightness(const TArray<float>& Samples)
	{
		double Diff = 0.0;
		for (int32 Index = 1; Index < Samples.Num(); ++Index)
		{
			const double Step = static_cast<double>(Samples[Index]) - Samples[Index - 1];
			Diff += Step * Step;
		}
		const double Level = Rms(Samples);
		return Samples.Num() < 2 || Level <= 0.0 ? 0.0 : FMath::Sqrt(Diff / (Samples.Num() - 1)) / Level;
	}

	bool AllFinite(const TArray<float>& Samples)
	{
		for (const float Sample : Samples)
		{
			if (!FMath::IsFinite(Sample) || FMath::Abs(Sample) > 1.0f)
			{
				return false;
			}
		}
		return true;
	}

	/** The amplitude of a sine at Hz in Samples (Goertzel), at SampleRate. */
	double Amplitude(const TArray<float>& Samples, double Hz, int32 SampleRate = Rate)
	{
		const double Coeff = 2.0 * FMath::Cos(2.0 * UE_DOUBLE_PI * Hz / SampleRate);
		double S1 = 0.0;
		double S2 = 0.0;
		for (const float Sample : Samples)
		{
			const double S0 = Sample + Coeff * S1 - S2;
			S2 = S1;
			S1 = S0;
		}
		const double Power = S1 * S1 + S2 * S2 - Coeff * S1 * S2;
		return Samples.IsEmpty() ? 0.0 : 2.0 * FMath::Sqrt(FMath::Max(Power, 0.0)) / Samples.Num();
	}

	FAquariaSynth MakeSynth(uint32 Seed = 7, int32 SampleRate = Rate)
	{
		FAquariaSynth Synth;
		Synth.Configure(SampleRate, Seed);
		return Synth;
	}

	const TCHAR* CueName(EAquariaSynthCue Cue)
	{
		switch (Cue)
		{
		case EAquariaSynthCue::Click:      return TEXT("Click");
		case EAquariaSynthCue::Arm:        return TEXT("Arm");
		case EAquariaSynthCue::Refuse:     return TEXT("Refuse");
		case EAquariaSynthCue::Problem:    return TEXT("Problem");
		case EAquariaSynthCue::Report:     return TEXT("Report");
		case EAquariaSynthCue::Plop:       return TEXT("Plop");
		case EAquariaSynthCue::FeederTick: return TEXT("FeederTick");
		default:                           return TEXT("?");
		}
	}

	const TCHAR* LayerName(EAquariaSynthParam Param)
	{
		switch (Param)
		{
		case EAquariaSynthParam::Water:      return TEXT("Water");
		case EAquariaSynthParam::Hum:        return TEXT("Hum");
		case EAquariaSynthParam::Roughness:  return TEXT("Roughness");
		case EAquariaSynthParam::Trickle:    return TEXT("Trickle");
		case EAquariaSynthParam::BubbleRate: return TEXT("BubbleRate");
		case EAquariaSynthParam::Volume:     return TEXT("Volume");
		default:                             return TEXT("?");
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAudioSynthTest, "Aquaria.Audio.Synth", AquariaTest::Flags)

bool FAquariaAudioSynthTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAudioTests;

	{
		FAquariaSynth Synth = MakeSynth();
		const TArray<float> Out = Render(Synth, 0.5);
		TestTrue(TEXT("A synth with nothing asked of it is silent, exactly"), Peak(Out) == 0.0f && Synth.GetActiveTones() == 0);
		TestEqual(TEXT("...its volume at 1"), Synth.GetTarget(EAquariaSynthParam::Volume), 1.0f);
	}

	{
		FAquariaSynth Synth = MakeSynth();
		Synth.SetTarget(EAquariaSynthParam::Water, std::numeric_limits<float>::quiet_NaN());
		TestEqual(TEXT("A level that is not a number is 0"), Synth.GetTarget(EAquariaSynthParam::Water), 0.0f);
		Synth.SetTarget(EAquariaSynthParam::Hum, -3.0f);
		TestEqual(TEXT("A negative level is 0"), Synth.GetTarget(EAquariaSynthParam::Hum), 0.0f);
		Synth.SetTarget(EAquariaSynthParam::Trickle, 5.0f);
		TestEqual(TEXT("A level above 1 is 1"), Synth.GetTarget(EAquariaSynthParam::Trickle), 1.0f);
		Synth.SetTarget(EAquariaSynthParam::BubbleRate, 1000.0f);
		TestEqual(TEXT("Bubbles stop at their most a second"), Synth.GetTarget(EAquariaSynthParam::BubbleRate), FAquariaSynth::MaxBubbleRate);
		Synth.SetTarget(EAquariaSynthParam::Count, 1.0f);
		TestEqual(TEXT("Count is not a level"), Synth.GetTarget(EAquariaSynthParam::Count), 0.0f);
		Synth.Configure(Rate, 7);
		TestTrue(TEXT("Configure puts the levels back at rest"), Synth.GetTarget(EAquariaSynthParam::Trickle) == 0.0f && Synth.GetTarget(EAquariaSynthParam::BubbleRate) == 0.0f);
		Synth.Configure(100, 7);
		TestEqual(TEXT("A sample rate is kept within 8 to 192 kHz"), Synth.GetSampleRate(), 8000);
	}

	// Each layer alone at its top, after its glide: finite, low, and heard.
	for (const EAquariaSynthParam Layer : { EAquariaSynthParam::Water, EAquariaSynthParam::Hum, EAquariaSynthParam::Trickle, EAquariaSynthParam::BubbleRate })
	{
		FAquariaSynth Synth = MakeSynth();
		Synth.SetTarget(Layer, FAquariaSynth::GetParamMax(Layer));
		Render(Synth, 1.0);
		const TArray<float> Out = Render(Synth, 4.0);
		const double Level = Rms(Out);
		AddInfo(FString::Printf(TEXT("%s at its top: RMS %.4f, peak %.3f"), LayerName(Layer), Level, Peak(Out)));
		TestTrue(FString::Printf(TEXT("%s: every sample is finite and within [-1, 1]"), LayerName(Layer)), AllFinite(Out));
		TestTrue(FString::Printf(TEXT("%s: it sits low (peak below 0.5)"), LayerName(Layer)), Peak(Out) < 0.5f);
		TestTrue(FString::Printf(TEXT("%s: it is heard (RMS 0.003 to 0.1)"), LayerName(Layer)), Level > 0.003 && Level < 0.1);
	}

	{
		// Everything at once, and every cue three times every 10 ms for a second.
		FAquariaSynth Synth = MakeSynth();
		for (int32 Index = 0; Index < static_cast<int32>(EAquariaSynthParam::Count); ++Index)
		{
			Synth.SetTarget(static_cast<EAquariaSynthParam>(Index), 1000.0f);
		}
		TArray<float> All;
		for (int32 Block = 0; Block < 100; ++Block)
		{
			for (int32 Cue = 0; Cue < static_cast<int32>(EAquariaSynthCue::Count); ++Cue)
			{
				Synth.Trigger(static_cast<EAquariaSynthCue>(Cue), 3);
			}
			All.Append(Render(Synth, 0.01));
		}
		AddInfo(FString::Printf(TEXT("Everything at once: peak %.3f, RMS %.3f, at most %d tones"), Peak(All), Rms(All), Synth.GetMostTones()));
		TestTrue(TEXT("A pile-up of every layer and cue stays finite and within [-1, 1]"), AllFinite(All));
		TestEqual(TEXT("...the tones fill the pool, and no more start"), Synth.GetMostTones(), FAquariaSynth::MaxTones);
		for (int32 Index = 0; Index < static_cast<int32>(EAquariaSynthParam::Count); ++Index)
		{
			if (static_cast<EAquariaSynthParam>(Index) != EAquariaSynthParam::Volume)
			{
				Synth.SetTarget(static_cast<EAquariaSynthParam>(Index), 0.0f);
			}
		}
		const TArray<float> Tail = Render(Synth, 8.0);
		TestTrue(TEXT("...and falls silent when it all stops"), Peak(Slice(Tail, Tail.Num() - Rate / 2)) < 1e-4f && Synth.GetActiveTones() == 0);
	}

	{
		// The same seed and requests give the same samples, however the output is split.
		auto Drive = [](FAquariaSynth& Synth, int32 BlockSize)
		{
			Synth.SetTarget(EAquariaSynthParam::Water, 0.8f);
			Synth.SetTarget(EAquariaSynthParam::Hum, 1.0f);
			Synth.SetTarget(EAquariaSynthParam::Roughness, 0.6f);
			Synth.SetTarget(EAquariaSynthParam::Trickle, 0.5f);
			Synth.SetTarget(EAquariaSynthParam::BubbleRate, 20.0f);
			Synth.Trigger(EAquariaSynthCue::Plop, 2);
			Synth.Trigger(EAquariaSynthCue::Problem);
			TArray<float> Out;
			Out.SetNumZeroed(Rate);
			for (int32 Start = 0; Start < Out.Num(); Start += BlockSize)
			{
				Synth.Generate(Out.GetData() + Start, FMath::Min(BlockSize, Out.Num() - Start));
			}
			return Out;
		};
		FAquariaSynth A = MakeSynth(11);
		FAquariaSynth B = MakeSynth(11);
		FAquariaSynth C = MakeSynth(12);
		const TArray<float> OneBlock = Drive(A, Rate);
		const TArray<float> SmallBlocks = Drive(B, 37);
		const TArray<float> OtherSeed = Drive(C, Rate);
		TestTrue(TEXT("The same seed and requests give the same samples, in one block or in blocks of 37"), OneBlock == SmallBlocks);
		TestTrue(TEXT("Another seed gives other samples"), OneBlock != OtherSeed);
		TestTrue(TEXT("...at the same level"), FMath::Abs(Rms(OneBlock) - Rms(OtherSeed)) < 0.3 * Rms(OneBlock));
	}

	{
		// Levels glide: turning a layer on does not click, and the volume scales the output.
		FAquariaSynth Synth = MakeSynth();
		Synth.SetTarget(EAquariaSynthParam::Hum, 1.0f);
		const TArray<float> Start = Render(Synth, 1.0);
		const float Onset = Peak(Slice(Start, 0, Rate / 1000));
		const float Steady = Peak(Slice(Start, Rate / 2));
		AddInfo(FString::Printf(TEXT("The hum's first millisecond peaks at %.5f, its steady sound at %.5f"), Onset, Steady));
		TestTrue(TEXT("A layer turned on glides in: its first millisecond is under a tenth of its level"), Onset < 0.1f * Steady);

		FAquariaSynth Loud = MakeSynth(3);
		FAquariaSynth Half = MakeSynth(3);
		for (FAquariaSynth* Each : { &Loud, &Half })
		{
			Each->SetTarget(EAquariaSynthParam::Water, 1.0f);
			Each->SetTarget(EAquariaSynthParam::Trickle, 1.0f);
		}
		Half.SetTarget(EAquariaSynthParam::Volume, 0.5f);
		const TArray<float> LoudOut = Slice(Render(Loud, 1.0), Rate / 2);
		const TArray<float> HalfOut = Slice(Render(Half, 1.0), Rate / 2);
		float Worst = 0.0f;
		for (int32 Index = 0; Index < LoudOut.Num(); ++Index)
		{
			Worst = FMath::Max(Worst, FMath::Abs(HalfOut[Index] - 0.5f * LoudOut[Index]));
		}
		TestTrue(TEXT("Volume 0.5 halves the same sound"), Worst < 1e-4f);

		Loud.SetTarget(EAquariaSynthParam::Volume, 0.0f);
		const TArray<float> Fade = Render(Loud, 1.0);
		const float Before = Peak(LoudOut);
		const float AtTenths = Peak(Slice(Fade, Rate * 15 / 100, Rate / 10));
		AddInfo(FString::Printf(TEXT("Muted: the peak 0.15-0.25 s later is %.6f, against %.4f before"), AtTenths, Before));
		TestTrue(TEXT("Volume 0 fades the sound out: under 1% of its level 0.15-0.25 s later"), Before > 0.0f && AtTenths < 0.01f * Before);
		TestTrue(TEXT("...and to silence, exactly, within half a second"), Peak(Slice(Fade, Rate / 2)) == 0.0f && Loud.GetCurrent(EAquariaSynthParam::Volume) == 0.0f);
		TestTrue(TEXT("...without a jump"), FMath::Abs(Fade[0]) < 0.2f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAudioSynthLayersTest, "Aquaria.Audio.SynthLayers", AquariaTest::Flags)

bool FAquariaAudioSynthLayersTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAudioTests;

	// The hum: 100 Hz with its octave, roughened by wear.
	for (const int32 SampleRate : { 48000, 44100 })
	{
		FAquariaSynth Smooth = MakeSynth(5, SampleRate);
		Smooth.SetTarget(EAquariaSynthParam::Hum, 1.0f);
		Render(Smooth, 1.0);
		const TArray<float> Out = Render(Smooth, 1.0);
		const double At100 = Amplitude(Out, 100.0, SampleRate);
		const double At200 = Amplitude(Out, 200.0, SampleRate);
		const double At150 = Amplitude(Out, 150.0, SampleRate);
		const double At300 = Amplitude(Out, 300.0, SampleRate);
		AddInfo(FString::Printf(TEXT("Hum at %d Hz: 100 Hz %.5f, 200 Hz %.5f, 150 Hz %.6f, 300 Hz %.6f"), SampleRate, At100, At200, At150, At300));
		TestTrue(FString::Printf(TEXT("At %d Hz the hum is 100 Hz"), SampleRate), At100 > 0.015 && At100 < 0.021);
		TestTrue(TEXT("...with its octave at half"), FMath::Abs(At200 / At100 - 0.5) < 0.05);
		TestTrue(TEXT("...and nothing between"), At150 < 0.01 * At100 && At300 < 0.01 * At100);

		FAquariaSynth Rough = MakeSynth(5, SampleRate);
		Rough.SetTarget(EAquariaSynthParam::Hum, 1.0f);
		Rough.SetTarget(EAquariaSynthParam::Roughness, 1.0f);
		Render(Rough, 2.0);
		const TArray<float> RoughOut = Render(Rough, 1.0);
		const double Rough300 = Amplitude(RoughOut, 300.0, SampleRate);
		AddInfo(FString::Printf(TEXT("A worn hum at %d Hz: 300 Hz %.5f, brightness %.3f (new %.3f), RMS %.4f (new %.4f)"),
			SampleRate, Rough300, Brightness(RoughOut), Brightness(Out), Rms(RoughOut), Rms(Out)));
		TestTrue(TEXT("A worn motor adds a third harmonic"), Rough300 > 10.0 * At300 && Rough300 > 0.003);
		TestTrue(TEXT("...and a rattle: it sounds brighter"), Brightness(RoughOut) > 2.0 * Brightness(Out));
		TestTrue(TEXT("...still at a low level"), Peak(RoughOut) < 0.2f);
	}

	{
		// The water is deep and swells; the trickle is a brighter hiss.
		FAquariaSynth Water = MakeSynth();
		Water.SetTarget(EAquariaSynthParam::Water, 1.0f);
		Render(Water, 1.0);
		const TArray<float> WaterOut = Render(Water, 34.0);
		FAquariaSynth Trickle = MakeSynth();
		Trickle.SetTarget(EAquariaSynthParam::Trickle, 1.0f);
		Render(Trickle, 1.0);
		const TArray<float> TrickleOut = Render(Trickle, 4.0);
		AddInfo(FString::Printf(TEXT("Brightness: water %.3f, trickle %.3f"), Brightness(WaterOut), Brightness(TrickleOut)));
		TestTrue(TEXT("The water is a deep sound"), Brightness(WaterOut) < 0.3);
		TestTrue(TEXT("The trickle is a brighter one"), Brightness(TrickleOut) > 3.0 * Brightness(WaterOut));
		double Quietest = TNumericLimits<double>::Max();
		double Loudest = 0.0;
		for (int32 Second = 0; Second + Rate <= WaterOut.Num(); Second += Rate)
		{
			const double Level = Rms(Slice(WaterOut, Second, Rate));
			Quietest = FMath::Min(Quietest, Level);
			Loudest = FMath::Max(Loudest, Level);
		}
		AddInfo(FString::Printf(TEXT("The water's level over 34 s, a second at a time: %.4f to %.4f"), Quietest, Loudest));
		TestTrue(TEXT("The water swells slowly (its loudest second at least 1.3 times its quietest)"), Loudest > 1.3 * Quietest);

		// The trickle comes and goes, faster.
		double TrickleQuietest = TNumericLimits<double>::Max();
		double TrickleLoudest = 0.0;
		for (int32 Start = 0; Start + Rate / 20 <= TrickleOut.Num(); Start += Rate / 20)
		{
			const double Level = Rms(Slice(TrickleOut, Start, Rate / 20));
			TrickleQuietest = FMath::Min(TrickleQuietest, Level);
			TrickleLoudest = FMath::Max(TrickleLoudest, Level);
		}
		AddInfo(FString::Printf(TEXT("The trickle's level over 4 s, 50 ms at a time: %.4f to %.4f"), TrickleQuietest, TrickleLoudest));
		TestTrue(TEXT("The trickle comes and goes (its loudest 50 ms at least twice its quietest)"), TrickleLoudest > 2.0 * TrickleQuietest);
	}

	{
		// Bubbles at random, at the rate asked.
		for (const float BubbleRate : { 0.0f, 10.0f, 30.0f })
		{
			FAquariaSynth Synth = MakeSynth(9);
			Synth.SetTarget(EAquariaSynthParam::BubbleRate, BubbleRate);
			Synth.SnapToTargets();
			const TArray<float> Out = Render(Synth, 20.0);
			const double Expected = 20.0 * BubbleRate;
			const double Started = static_cast<double>(Synth.GetBubblesStarted());
			AddInfo(FString::Printf(TEXT("%.0f bubbles a second for 20 s: %.0f started (%.0f expected)"), BubbleRate, Started, Expected));
			// Within four standard deviations of a Poisson count.
			TestTrue(FString::Printf(TEXT("%.0f bubbles a second start at that rate"), BubbleRate), FMath::Abs(Started - Expected) <= 4.0 * FMath::Sqrt(FMath::Max(Expected, 1.0)));
			TestTrue(TEXT("...and are heard only when there are some"), (BubbleRate > 0.0f) == (Peak(Out) > 0.0f));
			TestTrue(TEXT("...each within [-1, 1]"), AllFinite(Out) && Peak(Out) < 0.5f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAudioSynthCuesTest, "Aquaria.Audio.SynthCues", AquariaTest::Flags)

bool FAquariaAudioSynthCuesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAudioTests;

	TMap<EAquariaSynthCue, double> Energy;
	for (int32 Index = 0; Index < static_cast<int32>(EAquariaSynthCue::Count); ++Index)
	{
		const EAquariaSynthCue Cue = static_cast<EAquariaSynthCue>(Index);
		FAquariaSynth Synth = MakeSynth();
		Synth.Trigger(Cue);
		const TArray<float> Out = Render(Synth, 6.0);
		// Where it falls below -40 dB of its peak.
		const float Top = Peak(Out);
		int32 Last = 0;
		for (int32 Sample = 0; Sample < Out.Num(); ++Sample)
		{
			if (FMath::Abs(Out[Sample]) > 1e-2f * Top)
			{
				Last = Sample;
			}
		}
		Energy.Add(Cue, Rms(Out));
		AddInfo(FString::Printf(TEXT("%s: peak %.3f, heard for %.2f s"), CueName(Cue), Top, static_cast<double>(Last) / Rate));
		TestTrue(FString::Printf(TEXT("%s is heard"), CueName(Cue)), Top > 0.02f);
		TestTrue(FString::Printf(TEXT("%s stays quiet (peak below 0.3) and finite"), CueName(Cue)), Top < 0.3f && AllFinite(Out));
		TestTrue(FString::Printf(TEXT("%s ends: no tone left, and its last half second silent"), CueName(Cue)), Synth.GetActiveTones() == 0 && Peak(Slice(Out, Out.Num() - Rate / 2)) == 0.0f);
		TestTrue(FString::Printf(TEXT("%s is short (above -40 dB for under 2.5 s)"), CueName(Cue)), Last < Rate * 5 / 2);
	}
	TestTrue(TEXT("A click carries less sound than a problem's chime"), Energy[EAquariaSynthCue::Click] < Energy[EAquariaSynthCue::Problem]);

	{
		FAquariaSynth Once = MakeSynth();
		FAquariaSynth Thrice = MakeSynth();
		Once.Trigger(EAquariaSynthCue::Click);
		Thrice.Trigger(EAquariaSynthCue::Click, 3);
		TestTrue(TEXT("A button's cue asked for three times in a block sounds once"), Render(Once, 0.5) == Render(Thrice, 0.5));

		FAquariaSynth OnePlop = MakeSynth();
		FAquariaSynth ThreePlops = MakeSynth();
		OnePlop.Trigger(EAquariaSynthCue::Plop);
		ThreePlops.Trigger(EAquariaSynthCue::Plop, 3);
		TestEqual(TEXT("Three plops are three tones"), ThreePlops.GetActiveTones(), 3);
		const double OneLevel = Rms(Render(OnePlop, 1.0));
		const double ThreeLevel = Rms(Render(ThreePlops, 1.0));
		TestTrue(TEXT("...spread out, so they carry more sound than one"), ThreeLevel > 1.4 * OneLevel);

		FAquariaSynth Many = MakeSynth();
		Many.Trigger(EAquariaSynthCue::Plop, 1000);
		TestEqual(TEXT("A thousand plops at once start MaxTriggersPerCall"), Many.GetActiveTones(), FAquariaSynth::MaxTriggersPerCall);
		FAquariaSynth None = MakeSynth();
		None.Trigger(EAquariaSynthCue::Plop, 0);
		None.Trigger(EAquariaSynthCue::Click, -2);
		None.Trigger(EAquariaSynthCue::Count);
		TestTrue(TEXT("No count, a negative one or Count start nothing"), None.GetActiveTones() == 0 && Peak(Render(None, 0.2)) == 0.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAudioSynthComponentTest, "Aquaria.Audio.SynthComponent", AquariaTest::Flags)

bool FAquariaAudioSynthComponentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaAudioTests;

	TStrongObjectPtr<UAquariaSynthComponent> Source(NewObject<UAquariaSynthComponent>(GetTransientPackage(), NAME_None, RF_Transient));
	Source->SetSeed(21);
	TestTrue(TEXT("A new source's levels are at rest"), Source->GetLevel(EAquariaSynthParam::Volume) == 1.0f && Source->GetLevel(EAquariaSynthParam::Water) == 0.0f);
	Source->SetLevel(EAquariaSynthParam::BubbleRate, 500.0f);
	Source->SetLevel(EAquariaSynthParam::Hum, std::numeric_limits<float>::infinity());
	TestTrue(TEXT("Its levels are kept within their ranges"), Source->GetLevel(EAquariaSynthParam::BubbleRate) == FAquariaSynth::MaxBubbleRate && Source->GetLevel(EAquariaSynthParam::Hum) == 0.0f);
	Source->SetLevel(EAquariaSynthParam::BubbleRate, 0.0f);

	Source->PlayCue(EAquariaSynthCue::Problem);
	TestEqual(TEXT("A cue asked for is counted"), Source->GetCueCount(EAquariaSynthCue::Problem), 1);
	TArray<float> Out;
	Out.SetNumZeroed(Rate / 2);
	TestNull(TEXT("Nothing is rendered until asked"), Source->GetOfflineSynth());
	TestEqual(TEXT("It renders without an audio device"), Source->RenderOffline(Out.GetData(), Out.Num(), Rate), Out.Num());
	TestTrue(TEXT("A cue asked for before the source could play is not played late"), Peak(Out) == 0.0f);

	// The source drives its synth as a synth driven directly would.
	FAquariaSynth Direct = MakeSynth(21);
	Render(Direct, 0.5);
	Source->SetLevel(EAquariaSynthParam::Hum, 1.0f);
	Source->SetLevel(EAquariaSynthParam::Water, 0.5f);
	Source->PlayCue(EAquariaSynthCue::Click);
	Source->PlayCue(EAquariaSynthCue::Plop, 2);
	Direct.SetTarget(EAquariaSynthParam::Hum, 1.0f);
	Direct.SetTarget(EAquariaSynthParam::Water, 0.5f);
	Direct.Trigger(EAquariaSynthCue::Click);
	Direct.Trigger(EAquariaSynthCue::Plop, 2);
	Out.SetNumZeroed(Rate);
	Source->RenderOffline(Out.GetData(), Out.Num(), Rate);
	TestTrue(TEXT("The source plays its levels and cues as the synth does"), Out == Render(Direct, 1.0));
	TestTrue(TEXT("...the hum among them"), Amplitude(Slice(Out, Rate / 2), 100.0) > 0.01);
	TestTrue(TEXT("Cues are counted, each time asked"), Source->GetCueCount(EAquariaSynthCue::Click) == 1 && Source->GetCueCount(EAquariaSynthCue::Plop) == 2);

	// A cue is played once: the next block does not play it again.
	Source->SetLevel(EAquariaSynthParam::Hum, 0.0f);
	Source->SetLevel(EAquariaSynthParam::Water, 0.0f);
	Out.SetNumZeroed(Rate * 3);
	Source->RenderOffline(Out.GetData(), Out.Num(), Rate);
	// The hum and water fade out too, below 1e-5 by then.
	TestTrue(TEXT("A cue already played is not played again"), Peak(Slice(Out, Out.Num() - Rate / 2)) < 1e-5f);
	Source->PlayCue(EAquariaSynthCue::Arm);
	Out.SetNumZeroed(Rate / 2);
	Source->RenderOffline(Out.GetData(), Out.Num(), Rate);
	TestTrue(TEXT("A new one is"), Peak(Out) > 0.02f);

	// Each playing has a synth of its own: one made later (here at another rate) starts at the
	// volume set, and plays none of the cues asked before it.
	Source->PlayCue(EAquariaSynthCue::Problem);
	Source->SetLevel(EAquariaSynthParam::Volume, 0.25f);
	constexpr int32 OtherRate = 44100;
	Out.SetNumZeroed(OtherRate / 2);
	TestEqual(TEXT("It renders at another rate"), Source->RenderOffline(Out.GetData(), Out.Num(), OtherRate), Out.Num());
	const FAquariaSynth* Later = Source->GetOfflineSynth();
	TestTrue(TEXT("A playing made later runs at its rate, at the volume set from its first sample"), Later && Later->GetSampleRate() == OtherRate
		&& Later->GetCurrent(EAquariaSynthParam::Volume) == 0.25f);
	TestTrue(TEXT("...and plays none of the cues asked before it"), Peak(Out) == 0.0f && Later && Later->GetActiveTones() == 0);
	TestFalse(TEXT("The source is not playing (no audio device in tests)"), Source->IsPlaying());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAudioTankLevelsTest, "Aquaria.Audio.TankLevels", AquariaTest::Flags)

bool FAquariaAudioTankLevelsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaTankSounds;

	FAquariaTankState Tank;
	FAquariaTankSoundLevels Levels = ComputeLevels(Tank);
	TestTrue(TEXT("An aquarium with nothing running has only its still water"), Levels.Water == StillWater && Levels.Hum == 0.0f && Levels.Trickle == 0.0f
		&& Levels.Roughness == 0.0f && Levels.BubbleRate == 0.0f);

	FAquariaFilterState& Filter = Tank.Filters.AddDefaulted_GetRef();
	Filter.NominalFlowLph = 600.0;
	Filter.CurrentFlowLph = 300.0;
	Filter.bPowered = true;
	Filter.PumpCondition = 1.0;
	Levels = ComputeLevels(Tank);
	TestTrue(TEXT("A filter at half its flow: its motor hums, its water runs back at half"), Levels.Hum == 1.0f && Levels.Trickle == 0.5f && Levels.Roughness == 0.0f);
	TestEqual(TEXT("...and moves the water"), Levels.Water, StillWater + 0.5f * (1.0f - StillWater));
	Filter.CurrentFlowLph = 900.0;
	TestEqual(TEXT("More than its rated flow is all of it"), ComputeLevels(Tank).Trickle, 1.0f);
	Filter.CurrentFlowLph = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("A flow that is not a number runs nothing back"), ComputeLevels(Tank).Trickle, 0.0f);
	Filter.CurrentFlowLph = 300.0;

	Filter.PumpCondition = 0.6;
	TestEqual(TEXT("A pump above half its life sounds new"), ComputeLevels(Tank).Roughness, 0.0f);
	Filter.PumpCondition = 0.25;
	TestEqual(TEXT("At a quarter, when the wear warning comes, it sounds half worn"), ComputeLevels(Tank).Roughness, 0.5f);
	Filter.PumpCondition = 0.05;
	TestTrue(TEXT("...rougher still near the end"), ComputeLevels(Tank).Roughness > 0.85f && ComputeLevels(Tank).Hum == 1.0f);
	Filter.PumpCondition = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("A condition that is not a number sounds new, as the step counts it"), ComputeLevels(Tank).Roughness, 0.0f);
	Filter.PumpCondition = 0.0;
	Levels = ComputeLevels(Tank);
	TestTrue(TEXT("A failed pump is silent at once: no hum, nothing running back, the water still"), Levels.Hum == 0.0f && Levels.Trickle == 0.0f && Levels.Roughness == 0.0f
		&& Levels.Water == StillWater);
	Filter.PumpCondition = 1.0;
	Filter.bPowered = false;
	Levels = ComputeLevels(Tank);
	TestTrue(TEXT("So is one switched off, though the last step's flow is still recorded"), Levels.Hum == 0.0f && Levels.Trickle == 0.0f && Levels.Water == StillWater);
	Filter.bPowered = true;
	Filter.AirLiftWaterPerAir = 2.0;
	Filter.PumpCondition = 0.0;
	Levels = ComputeLevels(Tank);
	TestTrue(TEXT("An air-driven sponge filter has no motor (its pump condition aside), only its water running back"), Levels.Hum == 0.0f && Levels.Trickle == 0.5f);

	FAquariaTankState Air;
	FAquariaAirPumpState& Pump = Air.AirPumps.AddDefaulted_GetRef();
	Pump.AirflowLph = 60.0;
	Pump.Mode = EAquariaAirPumpMode::Always;
	TestEqual(TEXT("A 60 L/h air pump gives 12 bubbles a second"), ComputeLevels(Air).BubbleRate, 12.0f);
	Pump.Mode = EAquariaAirPumpMode::Off;
	TestEqual(TEXT("...none when off"), ComputeLevels(Air).BubbleRate, 0.0f);
	Pump.Mode = EAquariaAirPumpMode::LightsOff;
	TestEqual(TEXT("...and running in the dark when set to run with the lights off"), ComputeLevels(Air).BubbleRate, 12.0f);
	Pump.Mode = EAquariaAirPumpMode::Always;
	Pump.Condition = 0.0;
	TestEqual(TEXT("...none when failed"), ComputeLevels(Air).BubbleRate, 0.0f);
	Pump.Condition = 1.0;
	Pump.AirflowLph = 150.0;
	FAquariaAirPumpState Second = Pump;
	Air.AirPumps.Add(Second);
	TestEqual(TEXT("Two 150 L/h pumps give the most bubbles there are"), ComputeLevels(Air).BubbleRate, FAquariaSynth::MaxBubbleRate);

	TestTrue(TEXT("The water and the bubbles follow the ambience's volume"), GetCategory(EAquariaTankVoice::Water) == EAquariaSoundCategory::Ambience
		&& GetCategory(EAquariaTankVoice::Air) == EAquariaSoundCategory::Ambience);
	TestTrue(TEXT("The filter and the feeder the equipment's"), GetCategory(EAquariaTankVoice::Filter) == EAquariaSoundCategory::Equipment
		&& GetCategory(EAquariaTankVoice::Feeder) == EAquariaSoundCategory::Equipment);
	return true;
}

#endif
