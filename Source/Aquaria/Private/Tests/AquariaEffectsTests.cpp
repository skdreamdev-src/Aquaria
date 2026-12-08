// M27 tests: the water's effects. What an aquarium's state shows (AquariaWaterEffects), the specks
// carried by the filter's flow (FAquariaMoteField), the bubbles from the air stone
// (FAquariaBubbleStream) and the light's ripples (AquariaCaustics). The tests check the models'
// numbers; how they look on screen is not seen here.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTuning.h"
#include "AquariaTankState.h"
#include "Audio/AquariaTankSounds.h"
#include "Effects/AquariaCaustics.h"
#include "Effects/AquariaSand.h"
#include "Engine/Texture2D.h"
#include "Tank/AquariaEquipmentLook.h"
#include "Effects/AquariaWaterEffects.h"
#include "Effects/AquariaWaterMotion.h"
#include <limits>

namespace AquariaEffectsTests
{
	/** A 100 x 40 x 40 cm water box (the tank's frame). */
	// Laid out as a tank's water: X its depth, front to back; Y its length, left to right.
	const FBox Water(FVector(-20.0, -50.0, 0.0), FVector(20.0, 50.0, 40.0));

	bool Inside(const FBox& Box, const FVector& Point, double Margin)
	{
		return Point.X >= Box.Min.X + Margin - 1e-9 && Point.X <= Box.Max.X - Margin + 1e-9 && Point.Y >= Box.Min.Y + Margin - 1e-9 && Point.Y <= Box.Max.Y - Margin + 1e-9
			&& Point.Z >= Box.Min.Z + Margin - 1e-9 && Point.Z <= Box.Max.Z - Margin + 1e-9;
	}

	bool SameMotes(const FAquariaMoteField& A, const FAquariaMoteField& B)
	{
		if (A.GetMotes().Num() != B.GetMotes().Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.GetMotes().Num(); ++Index)
		{
			if (A.GetMotes()[Index].Position != B.GetMotes()[Index].Position || A.GetMotes()[Index].Fade != B.GetMotes()[Index].Fade)
			{
				return false;
			}
		}
		return true;
	}

	void Run(FAquariaMoteField& Field, double Seconds)
	{
		for (double Done = 0.0; Done < Seconds - 1e-9; Done += AquariaWaterMotion::MaxAdvanceSeconds)
		{
			Field.Advance(AquariaWaterMotion::MaxAdvanceSeconds);
		}
	}

	void Run(FAquariaBubbleStream& Stream, double Seconds)
	{
		for (double Done = 0.0; Done < Seconds - 1e-9; Done += AquariaWaterMotion::MaxAdvanceSeconds)
		{
			Stream.Advance(AquariaWaterMotion::MaxAdvanceSeconds);
		}
	}

	FAquariaTankState LitTank()
	{
		FAquariaTankState Tank;
		Tank.Water.VolumeL = 100.0;
		Tank.SimTimeSeconds = 3.0 * 3600.0; // 12:00 (a game starts at 09:00)
		FAquariaLightState& Light = Tank.Lights.AddDefaulted_GetRef();
		Light.OnHour = 8.0;
		Light.OffHour = 20.0;
		Light.Intensity = 1.0;
		Light.bPowered = true;
		return Tank;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEffectsLevelsTest, "Aquaria.Effects.Levels", AquariaTest::Flags)

bool FAquariaEffectsLevelsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEffectsTests;
	using namespace AquariaWaterEffects;
	const FAquariaSimTuning Tuning;

	FAquariaTankState Dark;
	Dark.Water.VolumeL = 100.0;
	FAquariaWaterEffectLevels Levels = ComputeEffects(Dark, Tuning);
	TestTrue(TEXT("Clear, still, dark water: a few specks, no flow, no bubbles, no ripples, the surface barely moving"), Levels.Motes == 10 && Levels.Circulation == 0.0f
		&& Levels.BubbleRate == 0.0f && Levels.Caustics == 0.0f && Levels.SurfaceMotion == static_cast<float>(StillSurface));

	FAquariaTankState Tank = LitTank();
	Levels = ComputeEffects(Tank, Tuning);
	TestEqual(TEXT("Lit clear water shows the light's ripples in full"), Levels.Caustics, 1.0f);
	Tank.Lights[0].Intensity = 2.5;
	TestEqual(TEXT("...and no more under a brighter light"), ComputeEffects(Tank, Tuning).Caustics, 1.0f);
	Tank.Lights[0].Intensity = 0.5;
	TestEqual(TEXT("...half under a light at half"), ComputeEffects(Tank, Tuning).Caustics, 0.5f);
	Tank.Lights[0].Intensity = 1.0;

	// Particles: e^-1 of the particle clarity at ClaritySolidsScaleMgPerL.
	Tank.Water.SuspendedInertMg = Tuning.ClaritySolidsScaleMgPerL * Tank.Water.VolumeL;
	Levels = ComputeEffects(Tank, Tuning);
	const double ParticleClarity = FMath::Exp(-1.0);
	AddInfo(FString::Printf(TEXT("At %.1f mg/L of suspended solids: %d specks, ripples %.3f"), Tuning.ClaritySolidsScaleMgPerL, Levels.Motes, Levels.Caustics));
	TestEqual(TEXT("Cloudy water shows more specks, by its particle clarity"), Levels.Motes,
		static_cast<int32>(FMath::RoundToDouble(100.0 * FMath::Lerp(CloudyMotesPerLitre, ClearMotesPerLitre, ParticleClarity))));
	TestTrue(TEXT("...and dimmer ripples, by its clarity"), FMath::IsNearlyEqual(Levels.Caustics, static_cast<float>(ParticleClarity), 1e-5f));
	Tank.Water.SuspendedInertMg = 1e6;
	Tank.Water.VolumeL = 400.0;
	TestEqual(TEXT("A large tank thick with particles shows at most MaxMotes specks"), ComputeEffects(Tank, Tuning).Motes, MaxMotes);
	Tank.Water.VolumeL = 100.0;
	Tank.Water.SuspendedInertMg = std::numeric_limits<double>::quiet_NaN();
	Levels = ComputeEffects(Tank, Tuning);
	TestTrue(TEXT("Particles that are not a number read as clear water"), Levels.Motes == 10 && Levels.Caustics == 1.0f);
	Tank.Water.SuspendedInertMg = 0.0;
	Tank.Water.SuspendedAlgaeMg = 1e6;
	Levels = ComputeEffects(Tank, Tuning);
	TestTrue(TEXT("Green water dims the ripples, but its algae are no specks"), Levels.Motes == 10 && Levels.Caustics < 0.01f);
	Tank.Water.SuspendedAlgaeMg = 0.0;
	Tank.Water.VolumeL = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("A volume that is not a number has no specks"), ComputeEffects(Tank, Tuning).Motes, 0);
	Tank.Water.VolumeL = 100.0;

	// The flow and the air, as heard.
	FAquariaFilterState& Filter = Tank.Filters.AddDefaulted_GetRef();
	Filter.NominalFlowLph = 600.0;
	Filter.CurrentFlowLph = 300.0;
	Filter.bPowered = true;
	Filter.PumpCondition = 1.0;
	Levels = ComputeEffects(Tank, Tuning);
	TestTrue(TEXT("A filter at half its flow turns the water at half, and stirs the surface"), Levels.Circulation == 0.5f
		&& FMath::IsNearlyEqual(Levels.SurfaceMotion, static_cast<float>(StillSurface + (1.0 - StillSurface) * 0.5), 1e-6f));
	Filter.PumpCondition = 0.0;
	TestEqual(TEXT("A failed pump turns nothing at once"), ComputeEffects(Tank, Tuning).Circulation, 0.0f);
	Filter.PumpCondition = 1.0;
	Filter.bPowered = false;
	TestEqual(TEXT("...nor one switched off"), ComputeEffects(Tank, Tuning).Circulation, 0.0f);
	Filter.bPowered = true;
	TestEqual(TEXT("The circulation is the flow heard running back"), ComputeEffects(Tank, Tuning).Circulation, AquariaTankSounds::ComputeLevels(Tank).Trickle);

	FAquariaAirPumpState& Pump = Tank.AirPumps.AddDefaulted_GetRef();
	Pump.AirflowLph = 60.0;
	Pump.Mode = EAquariaAirPumpMode::Always;
	Levels = ComputeEffects(Tank, Tuning);
	TestTrue(TEXT("A 60 L/h pump: 12 bubbles a second seen, as heard"), Levels.BubbleRate == 12.0f && Levels.BubbleRate == AquariaTankSounds::ComputeLevels(Tank).BubbleRate);
	TestEqual(TEXT("...stirring the surface fully"), Levels.SurfaceMotion, 1.0f);
	Pump.Mode = EAquariaAirPumpMode::LightsOff;
	TestEqual(TEXT("A pump set to run with the lights off rests while lit"), ComputeEffects(Tank, Tuning).BubbleRate, 0.0f);
	Pump.Mode = EAquariaAirPumpMode::Always;
	Pump.AirflowLph = 1e6;
	TestEqual(TEXT("At most MaxBubbleRate"), ComputeEffects(Tank, Tuning).BubbleRate, static_cast<float>(MaxBubbleRate));
	Pump.AirflowLph = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("An airflow that is not a number gives none"), ComputeEffects(Tank, Tuning).BubbleRate, 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEffectsMotesTest, "Aquaria.Effects.Motes", AquariaTest::Flags)

bool FAquariaEffectsMotesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEffectsTests;

	// The flow.
	FAquariaMoteField Field;
	Field.Configure(Water, 7);
	Field.SetCirculation(1.0, 1.0);
	const FVector Top = Field.GetFlowVelocity(FVector(0.0, 0.0, Water.Max.Z));
	const FVector Bottom = Field.GetFlowVelocity(FVector(0.0, 0.0, Water.Min.Z));
	TestTrue(FString::Printf(TEXT("Along the top the water runs away from the filter at the full speed along the tank's length (%.2f cm/s)"), Top.Y),
		FMath::IsNearlyEqual(Top.Y, FAquariaMoteField::TopSpeedCmPerS, 1e-9) && FMath::Abs(Top.Z) < 1e-9 && Top.X == 0.0);
	TestTrue(TEXT("...and back along the bottom"), FMath::IsNearlyEqual(Bottom.Y, -FAquariaMoteField::TopSpeedCmPerS, 1e-9));
	TestTrue(TEXT("...down the far end, up past the filter"), Field.GetFlowVelocity(FVector(0.0, Water.Max.Y, 20.0)).Z < 0.0 && Field.GetFlowVelocity(FVector(0.0, Water.Min.Y, 20.0)).Z > 0.0);
	double WorstThrough = 0.0;
	double WorstDivergence = 0.0;
	constexpr double H = 1e-3;
	for (int32 I = 0; I <= 10; ++I)
	{
		for (int32 K = 0; K <= 10; ++K)
		{
			const double Y = FMath::Lerp(Water.Min.Y, Water.Max.Y, I / 10.0);
			const double Z = FMath::Lerp(Water.Min.Z, Water.Max.Z, K / 10.0);
			if (I == 0 || I == 10)
			{
				WorstThrough = FMath::Max(WorstThrough, FMath::Abs(Field.GetFlowVelocity(FVector(0.0, Y, Z)).Y));
			}
			if (K == 0 || K == 10)
			{
				WorstThrough = FMath::Max(WorstThrough, FMath::Abs(Field.GetFlowVelocity(FVector(0.0, Y, Z)).Z));
			}
			if (I > 0 && I < 10 && K > 0 && K < 10)
			{
				const double DvDy = (Field.GetFlowVelocity(FVector(0.0, Y + H, Z)).Y - Field.GetFlowVelocity(FVector(0.0, Y - H, Z)).Y) / (2.0 * H);
				const double DwDz = (Field.GetFlowVelocity(FVector(0.0, Y, Z + H)).Z - Field.GetFlowVelocity(FVector(0.0, Y, Z - H)).Z) / (2.0 * H);
				WorstDivergence = FMath::Max(WorstDivergence, FMath::Abs(DvDy + DwDz));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("The flow through the sides is at most %.2g cm/s, its divergence at most %.2g /s"), WorstThrough, WorstDivergence));
	TestTrue(TEXT("No flow crosses the water's sides"), WorstThrough < 1e-9);
	TestTrue(TEXT("...and none gathers or spreads: specks stay spread"), WorstDivergence < 1e-6);
	Field.SetCirculation(1.0, -1.0);
	TestTrue(TEXT("A filter at the other end turns it the other way"), Field.GetFlowVelocity(FVector(0.0, 0.0, Water.Max.Z)).Y < 0.0);
	Field.SetCirculation(0.5, 1.0);
	TestTrue(TEXT("Half the flow, half the speed"), FMath::IsNearlyEqual(Field.GetFlowVelocity(FVector(0.0, 0.0, Water.Max.Z)).Y, 0.5 * FAquariaMoteField::TopSpeedCmPerS, 1e-9));
	Field.SetCirculation(std::numeric_limits<double>::quiet_NaN(), 1.0);
	TestTrue(TEXT("A flow share that is not a number moves nothing"), Field.GetShare() == 0.0 && Field.GetFlowVelocity(FVector::ZeroVector).IsZero());

	// The specks, carried for five minutes at full flow.
	FAquariaMoteField Motes;
	Motes.Configure(Water, 11);
	Motes.SetCirculation(1.0, 1.0);
	Motes.SetCount(200);
	TestTrue(TEXT("Specks appear at once, unseen, then grow in"), Motes.GetMotes().Num() == 200 && Motes.GetMotes()[0].Fade == 0.0f);
	Run(Motes, 1.0);
	bool bGrown = true;
	for (const FAquariaMoteField::FMote& Mote : Motes.GetMotes())
	{
		bGrown &= FMath::IsNearlyEqual(Mote.Fade, 1.0f, 1e-4f) && Mote.SizeCm >= FAquariaMoteField::MinSizeCm && Mote.SizeCm <= FAquariaMoteField::MaxSizeCm;
	}
	TestTrue(TEXT("...in full after a second, each its own size"), bGrown);
	TArray<FVector> Starts;
	for (const FAquariaMoteField::FMote& Mote : Motes.GetMotes())
	{
		Starts.Add(Mote.Position);
	}
	Run(Motes, 300.0);
	bool bInside = true;
	int32 Quarters[4] = {};
	double Moved = 0.0;
	for (int32 Index = 0; Index < Motes.GetMotes().Num(); ++Index)
	{
		const FVector& Position = Motes.GetMotes()[Index].Position;
		bInside &= Inside(Water, Position, FAquariaMoteField::MarginCm);
		++Quarters[(Position.Y > 0.0 ? 1 : 0) + (Position.Z > 20.0 ? 2 : 0)];
		Moved += FVector::Dist(Starts[Index], Position) / Motes.GetMotes().Num();
	}
	AddInfo(FString::Printf(TEXT("After 5 min at full flow the specks per quarter (low left, low right, high left, high right): %d %d %d %d"), Quarters[0], Quarters[1], Quarters[2], Quarters[3]));
	TestTrue(TEXT("Every speck stays inside the water"), bInside);
	TestTrue(TEXT("...they stay spread: no quarter of the water holds under a tenth of them"), FMath::Min(FMath::Min(Quarters[0], Quarters[1]), FMath::Min(Quarters[2], Quarters[3])) >= 20);
	AddInfo(FString::Printf(TEXT("...each %.1f cm from where it was, on average"), Moved));
	TestTrue(TEXT("...and they were carried round: on average over 5 cm from where they were"), Moved > 5.0);

	// Without flow they only wander, a little.
	FAquariaMoteField Still;
	Still.Configure(Water, 13);
	Still.SetCount(50);
	TArray<FVector> Before;
	for (const FAquariaMoteField::FMote& Mote : Still.GetMotes())
	{
		Before.Add(Mote.Position);
	}
	Run(Still, 60.0);
	double Farthest = 0.0;
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		Farthest = FMath::Max(Farthest, FVector::Dist(Before[Index], Still.GetMotes()[Index].Position));
	}
	AddInfo(FString::Printf(TEXT("In still water a speck wanders at most %.2f cm in a minute"), Farthest));
	// The wander's bound: 2 x WanderCmPerS / the slowest rate on each axis, 0.6 of that up and down.
	TestTrue(TEXT("In still water a speck only wanders: a few cm at most"), Farthest > 0.0 && Farthest < 4.7);

	// Counts change gently.
	Still.SetCount(20);
	TestTrue(TEXT("Fewer specks: the extra ones shrink away, the first stay"), Still.GetMotes().Num() == 50 && !Still.GetMotes()[19].bLeaving && Still.GetMotes()[20].bLeaving);
	Run(Still, 0.5);
	Still.SetCount(30);
	TestTrue(TEXT("...one leaving comes back if wanted again"), Still.GetMotes().Num() == 50 && !Still.GetMotes()[29].bLeaving && Still.GetMotes()[30].bLeaving
		&& Still.GetMotes()[25].Fade < 1.0f);
	Run(Still, 1.0);
	TestTrue(TEXT("...the rest gone after FadeSeconds"), Still.GetMotes().Num() == 30 && Still.GetCount() == 30);
	Still.SetCount(10000);
	TestEqual(TEXT("At most MaxMotes"), Still.GetMotes().Num(), FAquariaMoteField::MaxMotes);
	Still.SetCount(-3);
	Run(Still, 1.1);
	TestEqual(TEXT("None asked: none left after a second"), Still.GetMotes().Num(), 0);

	// The same however the time is split; a long pause or a bad time is not caught up.
	FAquariaMoteField A;
	FAquariaMoteField B;
	for (FAquariaMoteField* Each : { &A, &B })
	{
		Each->Configure(Water, 17);
		Each->SetCirculation(0.7, -1.0);
		Each->SetCount(40);
	}
	for (int32 Index = 0; Index < 60; ++Index)
	{
		A.Advance(0.1);
	}
	for (int32 Index = 0; Index < 360; ++Index)
	{
		B.Advance(1.0 / 60.0);
	}
	TestTrue(TEXT("The same seed and time give the same specks, in steps of 0.1 s or of a frame at 60 Hz"), SameMotes(A, B) && A.GetTime() == B.GetTime());
	const double Before100 = A.GetTime();
	A.Advance(100.0);
	TestTrue(TEXT("A 100 s hitch moves them MaxAdvanceSeconds, no more"), FMath::IsNearlyEqual(A.GetTime() - Before100, AquariaWaterMotion::MaxAdvanceSeconds, 1e-9));
	const double BeforeBad = A.GetTime();
	A.Advance(-1.0);
	A.Advance(std::numeric_limits<double>::quiet_NaN());
	A.Advance(std::numeric_limits<double>::infinity());
	TestEqual(TEXT("A negative time, or one that is not a finite number, moves nothing"), A.GetTime(), BeforeBad);
	FAquariaMoteField C;
	C.Configure(Water, 18);
	C.SetCount(40);
	C.SetCirculation(0.7, -1.0);
	Run(C, 6.0);
	TestFalse(TEXT("Another seed gives other specks"), SameMotes(A, C));

	FAquariaMoteField Flat;
	Flat.Configure(FBox(FVector(0.0), FVector(0.6, 10.0, 10.0)), 19);
	Flat.SetCirculation(1.0, 1.0);
	Flat.SetCount(5);
	Run(Flat, 2.0);
	bool bCentred = true;
	for (const FAquariaMoteField::FMote& Mote : Flat.GetMotes())
	{
		bCentred &= FMath::IsNearlyEqual(Mote.Position.X, 0.3, 1e-9);
	}
	TestTrue(TEXT("Water thinner than the margins keeps specks at its middle"), bCentred);

	// Drawn between their last two steps, so they glide at any frame rate.
	FAquariaMoteField Glide;
	Glide.Configure(Water, 21);
	Glide.SetCirculation(1.0, 1.0);
	Glide.SetCount(10);
	Run(Glide, 1.0);
	TArray<FVector> LastStep;
	for (const FAquariaMoteField::FMote& Mote : Glide.GetMotes())
	{
		LastStep.Add(Mote.Position);
	}
	const int32 HalfSteps = Glide.Advance(0.5 * AquariaWaterMotion::StepSeconds);
	bool bWaiting = HalfSteps == 0 && FMath::IsNearlyEqual(Glide.GetBlend(), 0.5, 1e-9);
	for (int32 Index = 0; Index < LastStep.Num(); ++Index)
	{
		bWaiting &= Glide.GetMotes()[Index].Position == LastStep[Index];
	}
	TestTrue(TEXT("Half a step: none moves yet, and each is drawn half way from its last step"), bWaiting);
	const int32 OneStep = Glide.Advance(0.5 * AquariaWaterMotion::StepSeconds);
	bool bStepped = OneStep == 1 && Glide.GetBlend() == 0.0;
	for (int32 Index = 0; Index < LastStep.Num(); ++Index)
	{
		bStepped &= Glide.GetMotes()[Index].Previous == LastStep[Index] && Glide.GetMotes()[Index].Position != LastStep[Index];
	}
	TestTrue(TEXT("...the other half: one step, each keeping where it was"), bStepped);
	FAquariaMoteField Fresh;
	Fresh.Configure(Water, 22);
	Fresh.SetCount(5);
	bool bStill = true;
	for (const FAquariaMoteField::FMote& Mote : Fresh.GetMotes())
	{
		bStill &= Mote.Previous == Mote.Position;
	}
	TestTrue(TEXT("A new speck is drawn where it is: it comes from nowhere else"), bStill);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEffectsBubblesTest, "Aquaria.Effects.Bubbles", AquariaTest::Flags)

bool FAquariaEffectsBubblesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEffectsTests;
	const FVector Stone(10.0, -5.0, 2.0);
	constexpr double Surface = 40.0;

	FAquariaBubbleStream Stream;
	Stream.Configure(Stone, Surface, /*bInTube*/ false, 21);
	TestTrue(TEXT("A stone with no air: no bubbles"), Stream.HasStone() && Stream.GetBubbles().IsEmpty());
	Stream.SetRate(12.0);
	const int32 AtOnce = Stream.GetBubbles().Num();
	const double MeanRise = (Surface - Stone.Z) / FAquariaBubbleStream::RiseCmPerS;
	AddInfo(FString::Printf(TEXT("Switched on at 12 a second: %d bubbles at once (about %.0f expected in a column)"), AtOnce, 12.0 * MeanRise));
	TestTrue(TEXT("Air switched on fills the column at once, as if it had been running"), AtOnce >= FMath::FloorToInt32(0.5 * 12.0 * MeanRise) && AtOnce <= FMath::CeilToInt32(2.0 * 12.0 * MeanRise));

	const int64 StartedBefore = Stream.GetBubblesStarted();
	int32 Most = 0;
	int32 Fewest = TNumericLimits<int32>::Max();
	bool bInWater = true;
	bool bNearStone = true;
	bool bOneStepOn = true;
	double Smallest = TNumericLimits<double>::Max();
	double Largest = 0.0;
	for (int32 Tick = 0; Tick < 600; ++Tick)
	{
		Stream.Advance(0.1);
		Most = FMath::Max(Most, Stream.GetBubbles().Num());
		Fewest = FMath::Min(Fewest, Stream.GetBubbles().Num());
		for (const FAquariaBubbleStream::FBubble& Bubble : Stream.GetBubbles())
		{
			bInWater &= Bubble.Position.Z >= Stone.Z && Bubble.Position.Z + 0.5 * Bubble.SizeCm <= Surface;
			bNearStone &= FMath::IsNearlyEqual(Bubble.Position.X, Stone.X - FAquariaBubbleStream::StoneOffsetCm, 1e-9)
				&& FMath::Abs(Bubble.Position.Y - Stone.Y) <= FAquariaBubbleStream::SwayCm + 1e-9;
			Smallest = FMath::Min(Smallest, static_cast<double>(Bubble.SizeCm));
			Largest = FMath::Max(Largest, static_cast<double>(Bubble.SizeCm));
			// Where it was a step before: at most a step's rise below, and a step's sway aside (a new one where it is).
			const FVector Moved = Bubble.Position - Bubble.Previous;
			bOneStepOn &= Moved.Z >= 0.0 && Moved.Z <= (FAquariaBubbleStream::RiseCmPerS + FAquariaBubbleStream::RiseJitterCmPerS) * AquariaWaterMotion::StepSeconds + 1e-6
				&& FMath::Abs(Moved.Y) <= UE_DOUBLE_TWO_PI * FAquariaBubbleStream::SwayHz * FAquariaBubbleStream::SwayCm * AquariaWaterMotion::StepSeconds + 1e-6 && Moved.X == 0.0;
		}
	}
	const int64 Started = Stream.GetBubblesStarted() - StartedBefore;
	AddInfo(FString::Printf(TEXT("In 60 s: %lld bubbles started (720 expected); %d to %d in the water at once; %.2f to %.2f cm across"), Started, Fewest, Most, Smallest, Largest));
	TestTrue(TEXT("About the rate a second leave the stone (within 4 standard deviations)"), FMath::Abs(static_cast<double>(Started) - 720.0) <= 4.0 * FMath::Sqrt(720.0));
	TestTrue(TEXT("...rising through the water, bursting at the surface"), bInWater);
	TestTrue(TEXT("...beside the stone, swaying a little"), bNearStone);
	TestTrue(TEXT("...each drawn between where it was a step before and where it is"), bOneStepOn && Stream.GetBlend() >= 0.0 && Stream.GetBlend() < 1.0);
	TestTrue(TEXT("...growing a little as they rise"), Smallest >= FAquariaBubbleStream::SizeCm - 1e-6 && Largest <= FAquariaBubbleStream::SizeCm * (1.0 + FAquariaBubbleStream::GrowthToSurface) + 1e-6
		&& Largest > FAquariaBubbleStream::SizeCm * 1.1);

	Stream.SetRate(0.0);
	const int32 Rising = Stream.GetBubbles().Num();
	Run(Stream, 0.5);
	const int32 Later = Stream.GetBubbles().Num();
	Run(Stream, Stream.GetLongestRiseSeconds());
	TestTrue(TEXT("Air switched off: those rising reach the surface, and none follow"), Rising > 0 && Later > 0 && Later < Rising && Stream.GetBubbles().IsEmpty());

	Stream.SetRate(1000.0);
	TestEqual(TEXT("At most MaxRate a second"), Stream.GetRate(), FAquariaBubbleStream::MaxRate);
	Run(Stream, 10.0);
	TestTrue(TEXT("...and at most MaxBubbles at once"), Stream.GetBubbles().Num() <= FAquariaBubbleStream::MaxBubbles);
	Stream.SetRate(std::numeric_limits<double>::quiet_NaN());
	TestEqual(TEXT("A rate that is not a number is none"), Stream.GetRate(), 0.0);

	// In a sponge filter's lift tube: straight up its axis.
	FAquariaBubbleStream Tube;
	Tube.Configure(Stone, Surface, /*bInTube*/ true, 22);
	Tube.SetRate(8.0);
	Run(Tube, 3.0);
	bool bOnAxis = !Tube.GetBubbles().IsEmpty();
	for (const FAquariaBubbleStream::FBubble& Bubble : Tube.GetBubbles())
	{
		bOnAxis &= Bubble.Position.X == Stone.X && Bubble.Position.Y == Stone.Y;
	}
	TestTrue(TEXT("In a lift tube they rise straight up its axis"), bOnAxis);
	Tube.Configure(Stone + FVector(5.0, 0.0, 0.0), Surface, true, 22);
	TestTrue(TEXT("Moved while running, the stream fills its new column at once"), !Tube.GetBubbles().IsEmpty() && Tube.GetBubbles()[0].Position.X == Stone.X + 5.0);
	Tube.Clear();
	TestTrue(TEXT("No stone: no bubbles, though the air still runs"), !Tube.HasStone() && Tube.GetBubbles().IsEmpty() && Tube.GetRate() == 8.0);
	Run(Tube, 1.0);
	TestTrue(TEXT("...and none start"), Tube.GetBubbles().IsEmpty());
	FAquariaBubbleStream Dry;
	Dry.Configure(FVector(0.0, 0.0, 50.0), Surface, false, 23);
	Dry.SetRate(10.0);
	TestTrue(TEXT("A stone above the water makes no bubbles"), !Dry.HasStone() && Dry.GetBubbles().IsEmpty());

	FAquariaBubbleStream A;
	FAquariaBubbleStream B;
	for (FAquariaBubbleStream* Each : { &A, &B })
	{
		Each->Configure(Stone, Surface, false, 24);
		Each->SetRate(20.0);
	}
	for (int32 Index = 0; Index < 30; ++Index)
	{
		A.Advance(0.1);
	}
	for (int32 Index = 0; Index < 180; ++Index)
	{
		B.Advance(1.0 / 60.0);
	}
	bool bSame = A.GetBubbles().Num() == B.GetBubbles().Num() && A.GetBubblesStarted() == B.GetBubblesStarted();
	for (int32 Index = 0; bSame && Index < A.GetBubbles().Num(); ++Index)
	{
		bSame = A.GetBubbles()[Index].Position == B.GetBubbles()[Index].Position;
	}
	TestTrue(TEXT("The same seed and time give the same bubbles, however the time is split"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEffectsCausticsTest, "Aquaria.Effects.Caustics", AquariaTest::Flags)

bool FAquariaEffectsCausticsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCaustics;
	constexpr int32 Size = PatternSize;
	const double StartSeconds = FPlatformTime::Seconds();
	const TArray<float> Pattern = MakePattern(Size, 5);
	const double Took = FPlatformTime::Seconds() - StartSeconds;
	if (!TestEqual(TEXT("A pattern of PatternSize x PatternSize"), Pattern.Num(), Size * Size))
	{
		return false;
	}
	bool bInRange = true;
	double Sum = 0.0;
	int32 Bright = 0;
	int32 Dark = 0;
	for (const float Value : Pattern)
	{
		bInRange &= FMath::IsFinite(Value) && Value >= 0.0f && Value <= 1.0f;
		Sum += Value;
		Bright += Value >= 0.8f ? 1 : 0;
		Dark += Value <= 0.2f ? 1 : 0;
	}
	const double Mean = Sum / Pattern.Num();
	const double BrightShare = static_cast<double>(Bright) / Pattern.Num();
	const double DarkShare = static_cast<double>(Dark) / Pattern.Num();
	// Tiling: the step from the last column to the first is like the step between any two
	// neighbouring columns (and the same for rows). Each pair's step is its mean over the whole tile,
	// so the edge's pair must lie among the inside's pairs.
	double Inner = 0.0;
	double Across = 0.0;
	bool bSeamless = true;
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		auto At = [&Pattern, Size, Axis](int32 Line, int32 Along) { return Axis == 0 ? Pattern[Along * Size + Line] : Pattern[Line * Size + Along]; };
		double Least = TNumericLimits<double>::Max();
		double Most = 0.0;
		for (int32 Line = 0; Line + 1 < Size; ++Line)
		{
			double Step = 0.0;
			for (int32 Along = 0; Along < Size; ++Along)
			{
				Step += FMath::Abs(At(Line + 1, Along) - At(Line, Along)) / Size;
			}
			Least = FMath::Min(Least, Step);
			Most = FMath::Max(Most, Step);
			Inner += Step / (2 * (Size - 1));
		}
		double Edge = 0.0;
		for (int32 Along = 0; Along < Size; ++Along)
		{
			Edge += FMath::Abs(At(0, Along) - At(Size - 1, Along)) / Size;
		}
		Across += Edge / 2;
		bSeamless &= Edge >= Least && Edge <= Most;
	}
	AddInfo(FString::Printf(TEXT("Caustics %dx%d in %.0f ms: mean %.3f, %.1f%% bright (>= 0.8), %.1f%% dark (<= 0.2); a step %.4f inside, %.4f across the edge"),
		Size, Size, 1000.0 * Took, Mean, 100.0 * BrightShare, 100.0 * DarkShare, Inner, Across));
	TestTrue(TEXT("Every value is in 0..1"), bInRange);
	TestTrue(TEXT("Thin bright curves: between 2% and 25% of the pattern is bright"), BrightShare >= 0.02 && BrightShare <= 0.25);
	TestTrue(TEXT("...with soft gaps: at least 15% is dark"), DarkShare >= 0.15);
	TestTrue(TEXT("...on average the light falling on it, less what is above DisplayMax"), Mean > 0.25 && Mean <= 1.0 / DisplayMax + 1e-3);
	TestTrue(TEXT("It tiles: its edges run on into each other like any two of its columns or rows"), bSeamless);

	// The texture's mips.
	const TArray<float> Half = AquariaCaustics::HalveTile(Pattern, Size);
	double HalfSum = 0.0;
	for (const float Value : Half)
	{
		HalfSum += Value;
	}
	TestTrue(TEXT("A mip is half the size, each texel the mean of the 2 x 2 under it, keeping the mean light"), Half.Num() == (Size / 2) * (Size / 2)
		&& FMath::IsNearlyEqual(Half[0], 0.25f * (Pattern[0] + Pattern[1] + Pattern[Size] + Pattern[Size + 1]), 1e-6f) && FMath::IsNearlyEqual(HalfSum / Half.Num(), Mean, 1e-5));
	TestTrue(TEXT("...and none from a size that is odd or does not match"), AquariaCaustics::HalveTile(Pattern, Size - 1).IsEmpty() && AquariaCaustics::HalveTile(Half, Size).IsEmpty()
		&& AquariaCaustics::HalveTile(TArray<float>({ 1.0f }), 1).IsEmpty());
	TestTrue(TEXT("The same seed gives the same pattern"), MakePattern(Size, 5) == Pattern);
	TestTrue(TEXT("Another seed another"), MakePattern(Size, 6) != Pattern);
	TestEqual(TEXT("Sizes are kept to 16..1024"), MakePattern(4, 5).Num(), 16 * 16);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSandTest, "Aquaria.Effects.Sand", AquariaTest::Flags)

bool FAquariaSandTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSand;

	TestEqual(TEXT("A tile's size is a power of two (100 -> 64)"), MakeTile(100, 1).Size, 64);
	TestEqual(TEXT("...at least 16"), MakeTile(3, 1).Size, 16);
	TestEqual(TEXT("...at most 1024"), MakeTile(5000, 1).Size, 1024);

	// The tile at the game's size, where a pebble is a few texels across.
	const FTile Tile = MakeTile(TileSize, 7);
	const FTile Again = MakeTile(TileSize, 7);
	const FTile Other = MakeTile(TileSize, 8);
	if (!TestTrue(TEXT("A tile is made"), Tile.IsValid() && Tile.Size == TileSize))
	{
		return false;
	}
	TestTrue(TEXT("The same seed makes the same sand"), Tile.Colors == Again.Colors && Tile.Normals == Again.Normals);
	TestTrue(TEXT("Another seed makes other sand"), Tile.Colors != Other.Colors);

	// Its colours are albedo and roughness, its normals unit and facing out of it.
	bool bColorsSound = true;
	bool bNormalsSound = true;
	int32 Gravel = 0;
	double Luminance = 0.0;
	for (int32 Index = 0; Index < Tile.Colors.Num(); ++Index)
	{
		const FLinearColor& Color = Tile.Colors[Index];
		const bool bSand = Color.A == SandRoughness;
		bColorsSound &= FMath::IsFinite(Color.R) && Color.R >= 0.0f && Color.R <= 1.0f && Color.G >= 0.0f && Color.G <= 1.0f && Color.B >= 0.0f && Color.B <= 1.0f
			&& (bSand || (Color.A >= MinPebbleRoughness && Color.A <= MaxPebbleRoughness));
		Gravel += bSand ? 0 : 1;
		Luminance += Color.GetLuminance();
		const FVector3f& Normal = Tile.Normals[Index];
		bNormalsSound &= FMath::IsNearlyEqual(Normal.Size(), 1.0f, 1e-4f) && Normal.Z > 0.0f;
	}
	Luminance /= Tile.Colors.Num();
	const double GravelShare = static_cast<double>(Gravel) / Tile.Colors.Num();
	TestTrue(TEXT("Each texel is an albedo (0..1) with the sand's roughness or a pebble's"), bColorsSound);
	TestTrue(TEXT("Each normal is a unit vector facing out of the tile"), bNormalsSound);
	AddInfo(FString::Printf(TEXT("The shared tile: pebbles cover %.1f%% of it; it reflects %.1f%% of the light."), 100.0 * GravelShare, 100.0 * Luminance));
	TestTrue(FString::Printf(TEXT("Gravel is strewn through the sand (%.0f%% of it)"), 100.0 * GravelShare), GravelShare > 0.05 && GravelShare < 0.3);
	TestTrue(FString::Printf(TEXT("The sand is a mid-tone: it reflects %.0f%% of the light (15..35%%; the placeholder's colour reflected about 53%%)"), 100.0 * Luminance),
		Luminance > 0.15 && Luminance < 0.35);

	// It tiles: across its edges it changes no more than between neighbouring texels inside it.
	auto Step = [&Tile](int32 FromX, int32 FromY, int32 ToX, int32 ToY)
	{
		const int32 N = Tile.Size;
		const FLinearColor Delta = Tile.Colors[ToY * N + ToX] - Tile.Colors[FromY * N + FromX];
		return FMath::Abs(Delta.R) + FMath::Abs(Delta.G) + FMath::Abs(Delta.B) + (Tile.Normals[ToY * N + ToX] - Tile.Normals[FromY * N + FromX]).Size();
	};
	// The gravel's edges: a pebble cut at the tile's edge would start or stop there.
	auto Edge = [&Tile](int32 FromX, int32 FromY, int32 ToX, int32 ToY)
	{
		const int32 N = Tile.Size;
		return (Tile.Colors[ToY * N + ToX].A == SandRoughness) != (Tile.Colors[FromY * N + FromX].A == SandRoughness) ? 1.0 : 0.0;
	};
	double Inside = 0.0;
	double AcrossColumns = 0.0;
	double AcrossRows = 0.0;
	double EdgesInside = 0.0;
	double EdgesAcrossColumns = 0.0;
	double EdgesAcrossRows = 0.0;
	const int32 Last = Tile.Size - 1;
	for (int32 Along = 0; Along < Tile.Size; ++Along)
	{
		for (int32 Column = 0; Column < Last; ++Column)
		{
			Inside += Step(Column, Along, Column + 1, Along);
			EdgesInside += Edge(Column, Along, Column + 1, Along);
		}
		AcrossColumns += Step(Last, Along, 0, Along);
		AcrossRows += Step(Along, Last, Along, 0);
		EdgesAcrossColumns += Edge(Last, Along, 0, Along);
		EdgesAcrossRows += Edge(Along, Last, Along, 0);
	}
	Inside /= Last;
	EdgesInside /= Last;
	TestTrue(FString::Printf(TEXT("It tiles across its sides (%.2f against %.2f a column inside)"), AcrossColumns, Inside), AcrossColumns < 1.5 * Inside);
	TestTrue(FString::Printf(TEXT("...and across its top and bottom (%.2f)"), AcrossRows), AcrossRows < 1.5 * Inside);
	TestTrue(FString::Printf(TEXT("...its pebbles carrying on across its sides (%.0f gravel edges there, %.1f between columns inside)"), EdgesAcrossColumns, EdgesInside),
		EdgesAcrossColumns < 1.6 * EdgesInside);
	TestTrue(FString::Printf(TEXT("...and across its top and bottom (%.0f)"), EdgesAcrossRows), EdgesAcrossRows < 1.6 * EdgesInside);

	// Its mips keep its mean light.
	const FTile Half = HalveTile(Tile);
	TestTrue(TEXT("Halved, it is half the size"), Half.IsValid() && Half.Size == TileSize / 2);
	// Summed in double: a quarter of a million floats summed in float drift by more than the halving does.
	FVector4d Mean(0.0, 0.0, 0.0, 0.0);
	FVector4d HalfMean(0.0, 0.0, 0.0, 0.0);
	for (const FLinearColor& Color : Tile.Colors)
	{
		Mean += FVector4d(Color.R, Color.G, Color.B, Color.A);
	}
	bool bHalfNormalsUnit = true;
	for (int32 Index = 0; Index < Half.Colors.Num(); ++Index)
	{
		const FLinearColor& Color = Half.Colors[Index];
		HalfMean += FVector4d(Color.R, Color.G, Color.B, Color.A);
		bHalfNormalsUnit &= FMath::IsNearlyEqual(Half.Normals[Index].Size(), 1.0f, 1e-4f);
	}
	Mean /= static_cast<double>(Tile.Colors.Num());
	HalfMean /= static_cast<double>(Half.Colors.Num());
	TestTrue(FString::Printf(TEXT("...keeping its mean colour and roughness (%.5f %.5f %.5f %.5f; halved %.5f %.5f %.5f %.5f)"),
		Mean.X, Mean.Y, Mean.Z, Mean.W, HalfMean.X, HalfMean.Y, HalfMean.Z, HalfMean.W),
		FMath::Abs(Mean.X - HalfMean.X) < 1e-5 && FMath::Abs(Mean.Y - HalfMean.Y) < 1e-5 && FMath::Abs(Mean.Z - HalfMean.Z) < 1e-5 && FMath::Abs(Mean.W - HalfMean.W) < 1e-5);
	TestTrue(TEXT("...and unit normals"), bHalfNormalsUnit);
	FTile One;
	One.Size = 1;
	One.Colors.Add(FLinearColor::White);
	One.Normals.Add(FVector3f::UnitZ());
	TestFalse(TEXT("A 1 x 1 tile is not halved"), HalveTile(One).IsValid());
	TestFalse(TEXT("An invalid tile is not halved"), HalveTile(FTile()).IsValid());

	// The shared textures: made once, with their mips down to 1 x 1.
	UTexture2D* Colors = nullptr;
	UTexture2D* Normals = nullptr;
	if (TestTrue(TEXT("The shared sand textures are made"), GetSharedTextures(Colors, Normals)))
	{
		TestTrue(FString::Printf(TEXT("They are %d texels a side, with every mip"), TileSize), Colors->GetSizeX() == TileSize && Normals->GetSizeX() == TileSize
			&& Colors->GetNumMips() == FMath::FloorLog2(TileSize) + 1 && Normals->GetNumMips() == Colors->GetNumMips());
		TestTrue(TEXT("The colours are sRGB, the normals linear"), Colors->SRGB && !Normals->SRGB);
		TestTrue(TEXT("Both repeat"), Colors->AddressX == TA_Wrap && Colors->AddressY == TA_Wrap && Normals->AddressX == TA_Wrap && Normals->AddressY == TA_Wrap);
		UTexture2D* SameColors = nullptr;
		UTexture2D* SameNormals = nullptr;
		TestTrue(TEXT("Asked again, the same textures (one set for every aquarium)"), GetSharedTextures(SameColors, SameNormals) && SameColors == Colors && SameNormals == Normals);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentLookTest, "Aquaria.Effects.EquipmentLook", AquariaTest::Flags)

bool FAquariaEquipmentLookTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEquipmentLook;

	const FLinearColor Body(0.2f, 0.3f, 0.4f);
	TArray<TPair<FString, FAquariaPartLook>> Looks;
	const EAquariaFilterType Types[] = { EAquariaFilterType::Canister, EAquariaFilterType::HangOnBack, EAquariaFilterType::Internal, EAquariaFilterType::Sponge };
	const EAquariaFilterPartGroup Groups[] = { EAquariaFilterPartGroup::Canister, EAquariaFilterPartGroup::Intake, EAquariaFilterPartGroup::Return,
		EAquariaFilterPartGroup::HangOnBody, EAquariaFilterPartGroup::Cable };
	for (const EAquariaFilterType Type : Types)
	{
		for (const EAquariaFilterPartGroup Group : Groups)
		{
			Looks.Add({ FString::Printf(TEXT("filter %d, part %d"), static_cast<int32>(Type), static_cast<int32>(Group)), ForFilter(Type, Group, Body) });
		}
	}
	for (const EAquariaHeaterPart Part : { EAquariaHeaterPart::Tube, EAquariaHeaterPart::Head, EAquariaHeaterPart::Cable })
	{
		Looks.Add({ FString::Printf(TEXT("heater part %d"), static_cast<int32>(Part)), ForHeater(Part, Body) });
	}
	for (const EAquariaLightAirPart Part : { EAquariaLightAirPart::LightBar, EAquariaLightAirPart::AirStone, EAquariaLightAirPart::AirLine, EAquariaLightAirPart::PumpBody, EAquariaLightAirPart::LightArm })
	{
		Looks.Add({ FString::Printf(TEXT("light or air part %d"), static_cast<int32>(Part)), ForLightAir(Part, Body) });
	}
	for (const EAquariaFeederPart Part : { EAquariaFeederPart::Drum, EAquariaFeederPart::Clamp })
	{
		Looks.Add({ FString::Printf(TEXT("feeder part %d"), static_cast<int32>(Part)), ForFeeder(Part, Body) });
	}
	for (const TPair<FString, FAquariaPartLook>& Look : Looks)
	{
		const FAquariaPartLook& L = Look.Value;
		TestTrue(FString::Printf(TEXT("The %s has a colour (0..1), a roughness and a metallic (0..1)"), *Look.Key),
			L.Color.R >= 0.0f && L.Color.R <= 1.0f && L.Color.G >= 0.0f && L.Color.G <= 1.0f && L.Color.B >= 0.0f && L.Color.B <= 1.0f
			&& L.Roughness >= 0.0f && L.Roughness <= 1.0f && L.Metallic >= 0.0f && L.Metallic <= 1.0f);
	}
	const FAquariaPartLook WhiteTube = ForHeater(EAquariaHeaterPart::Tube, FLinearColor::White);
	TestTrue(TEXT("A white heater's tube, brightened as glass, is still an albedo (at most 1)"), WhiteTube.Color.R == 1.0f && WhiteTube.Color.G == 1.0f && WhiteTube.Color.B == 1.0f);
	auto IsBody = [&Body](const FAquariaPartLook& Look) { return Look.Color.R == Body.R && Look.Color.G == Body.G && Look.Color.B == Body.B; };
	TestTrue(TEXT("A model's body takes its body colour: a canister, a hang-on-back's box, a heater's head, a light bar, a pump, a feeder's drum"),
		IsBody(ForFilter(EAquariaFilterType::Canister, EAquariaFilterPartGroup::Canister, Body)) && IsBody(ForFilter(EAquariaFilterType::HangOnBack, EAquariaFilterPartGroup::HangOnBody, Body))
		&& IsBody(ForHeater(EAquariaHeaterPart::Head, Body)) && IsBody(ForLightAir(EAquariaLightAirPart::LightBar, Body))
		&& IsBody(ForLightAir(EAquariaLightAirPart::PumpBody, Body)) && IsBody(ForFeeder(EAquariaFeederPart::Drum, Body)));
	TestTrue(TEXT("...and an internal filter's body and outlet, and a sponge"), IsBody(ForFilter(EAquariaFilterType::Internal, EAquariaFilterPartGroup::Intake, Body))
		&& IsBody(ForFilter(EAquariaFilterType::Internal, EAquariaFilterPartGroup::Return, Body)) && IsBody(ForFilter(EAquariaFilterType::Sponge, EAquariaFilterPartGroup::Intake, Body)));
	TestTrue(TEXT("A canister's pipes are not its body's colour, and glossier"), !IsBody(ForFilter(EAquariaFilterType::Canister, EAquariaFilterPartGroup::Intake, Body))
		&& ForFilter(EAquariaFilterType::Canister, EAquariaFilterPartGroup::Return, Body).Roughness < ForFilter(EAquariaFilterType::Canister, EAquariaFilterPartGroup::Canister, Body).Roughness);
	TestTrue(TEXT("A heater's glass tube is glossier than its head"), ForHeater(EAquariaHeaterPart::Tube, Body).Roughness < ForHeater(EAquariaHeaterPart::Head, Body).Roughness);
	TestTrue(TEXT("A light bar is metal; nothing else is"), ForLightAir(EAquariaLightAirPart::LightBar, Body).Metallic > 0.0f
		&& !Looks.ContainsByPredicate([](const TPair<FString, FAquariaPartLook>& Look) { return Look.Value.Metallic > 0.0f && !Look.Key.StartsWith(TEXT("light or air part 0")); }));
	TestTrue(TEXT("Cables are the same, whatever they belong to"), ForHeater(EAquariaHeaterPart::Cable, Body) == ForFilter(EAquariaFilterType::Internal, EAquariaFilterPartGroup::Cable, Body));

	FAquariaPartLook Look;
	Look.Color = FLinearColor(0.1f, 0.2f, 0.3f);
	Look.Roughness = 0.4f;
	Look.Metallic = 0.5f;
	const TArray<float> Data = ToCustomData(Look);
	TestTrue(TEXT("A look is written as R, G, B, roughness, metallic"), Data.Num() == CustomDataCount && Data[0] == 0.1f && Data[1] == 0.2f && Data[2] == 0.3f
		&& Data[CustomDataRoughness] == 0.4f && Data[CustomDataMetallic] == 0.5f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
