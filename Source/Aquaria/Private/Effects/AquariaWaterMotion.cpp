#include "Effects/AquariaWaterMotion.h"

namespace AquariaWaterMotionImpl
{
	/** Time is counted in whole units of 1/60000 s, so the steps fall the same however a whole number of units is split. */
	constexpr int64 UnitsPerSecond = 60000;
	constexpr int64 UnitsPerStep = 1000;
	static_assert(static_cast<double>(UnitsPerStep) / UnitsPerSecond == AquariaWaterMotion::StepSeconds, "A step is a whole number of units");

	/** Units to add for an Advance of Seconds: none for a time that is not a positive number, at most MaxAdvanceSeconds. */
	int64 UnitsFor(double Seconds)
	{
		if (!FMath::IsFinite(Seconds) || Seconds <= 0.0)
		{
			return 0;
		}
		return static_cast<int64>(FMath::RoundToDouble(FMath::Min(Seconds, AquariaWaterMotion::MaxAdvanceSeconds) * UnitsPerSecond));
	}

	float Uniform(uint32& Rng)
	{
		// xorshift32: fast, and the same on every machine.
		Rng ^= Rng << 13;
		Rng ^= Rng >> 17;
		Rng ^= Rng << 5;
		return static_cast<float>(Rng >> 8) * (1.0f / 16777216.0f);
	}

	constexpr float MinWanderRate = 0.2f;
	constexpr float MaxWanderRate = 0.6f;
	/** The wander is gentler up and down than across. */
	constexpr double VerticalWander = 0.6;
}

// ---------------------------------------------------------------------------------------------- motes

void FAquariaMoteField::Configure(const FBox& InWater, uint32 Seed)
{
	Water = InWater.IsValid ? InWater : FBox(FVector::ZeroVector, FVector::ZeroVector);
	Motes.Reset();
	Count = 0;
	Time = 0.0;
	Pending = 0;
	Rng = Seed != 0 ? Seed : 0x9E3779B9u;
}

float FAquariaMoteField::NextUniform()
{
	return AquariaWaterMotionImpl::Uniform(Rng);
}

FVector FAquariaMoteField::Keep(const FVector& Position) const
{
	FVector Kept;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double Low = Water.Min[Axis] + MarginCm;
		const double High = Water.Max[Axis] - MarginCm;
		Kept[Axis] = Low <= High ? FMath::Clamp(Position[Axis], Low, High) : 0.5 * (Water.Min[Axis] + Water.Max[Axis]);
	}
	return Kept;
}

FAquariaMoteField::FMote FAquariaMoteField::MakeMote()
{
	using namespace AquariaWaterMotionImpl;
	FMote Mote;
	FVector Position;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Position[Axis] = FMath::Lerp(Water.Min[Axis], Water.Max[Axis], static_cast<double>(NextUniform()));
	}
	Mote.Position = Keep(Position);
	Mote.Previous = Mote.Position;
	Mote.SizeCm = FMath::Lerp(MinSizeCm, MaxSizeCm, NextUniform());
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Mote.WanderRate[Axis] = FMath::Lerp(MinWanderRate, MaxWanderRate, NextUniform());
		Mote.WanderPhase[Axis] = UE_TWO_PI * NextUniform();
	}
	return Mote;
}

void FAquariaMoteField::SetCount(int32 InCount)
{
	Count = FMath::Clamp(InCount, 0, MaxMotes);
	// The first Count stay (one leaving comes back), the rest leave; more are made if too few.
	for (int32 Index = 0; Index < Motes.Num(); ++Index)
	{
		Motes[Index].bLeaving = Index >= Count;
	}
	while (Motes.Num() < Count)
	{
		Motes.Add(MakeMote());
	}
}

void FAquariaMoteField::SetCirculation(double InShare, double TopDirection)
{
	Share = FMath::IsFinite(InShare) ? FMath::Clamp(InShare, 0.0, 1.0) : 0.0;
	Direction = TopDirection < 0.0 ? -1.0 : 1.0;
}

FVector FAquariaMoteField::GetFlowVelocity(const FVector& Position) const
{
	const FVector Size = Water.GetSize();
	if (Share <= 0.0 || Size.Y <= 0.0 || Size.Z <= 0.0)
	{
		return FVector::ZeroVector;
	}
	// The stream function Speed * Lz / pi * sin(pi y) sin(pi z) over the water's length (y, the
	// tank's width, left to right) and height (z), both 0..1: no divergence, and no flow through
	// the water's sides. Nothing moves front to back (x).
	const double Y = FMath::Clamp((Position.Y - Water.Min.Y) / Size.Y, 0.0, 1.0);
	const double Z = FMath::Clamp((Position.Z - Water.Min.Z) / Size.Z, 0.0, 1.0);
	const double Speed = Direction * Share * TopSpeedCmPerS;
	return FVector(
		0.0,
		-Speed * FMath::Sin(UE_DOUBLE_PI * Y) * FMath::Cos(UE_DOUBLE_PI * Z),
		Speed * (Size.Z / Size.Y) * FMath::Cos(UE_DOUBLE_PI * Y) * FMath::Sin(UE_DOUBLE_PI * Z));
}

FVector FAquariaMoteField::Velocity(const FMote& Mote, const FVector& Position, double At) const
{
	using namespace AquariaWaterMotionImpl;
	const FVector Wander(
		WanderCmPerS * FMath::Sin(Mote.WanderRate.X * At + Mote.WanderPhase.X),
		WanderCmPerS * FMath::Sin(Mote.WanderRate.Y * At + Mote.WanderPhase.Y),
		WanderCmPerS * VerticalWander * FMath::Sin(Mote.WanderRate.Z * At + Mote.WanderPhase.Z));
	return GetFlowVelocity(Position) + Wander;
}

void FAquariaMoteField::Step()
{
	constexpr double Dt = AquariaWaterMotion::StepSeconds;
	constexpr float FadeStep = static_cast<float>(Dt / FadeSeconds);
	for (int32 Index = Motes.Num() - 1; Index >= 0; --Index)
	{
		FMote& Mote = Motes[Index];
		Mote.Previous = Mote.Position;
		// The midpoint rule: a plain step would spiral specks slowly out of the roll.
		const FVector Start = Velocity(Mote, Mote.Position, Time);
		const FVector Middle = Velocity(Mote, Mote.Position + 0.5 * Dt * Start, Time + 0.5 * Dt);
		Mote.Position = Keep(Mote.Position + Dt * Middle);
		if (Mote.bLeaving)
		{
			Mote.Fade -= FadeStep;
			if (Mote.Fade <= 0.0f)
			{
				Motes.RemoveAt(Index); // keeps the order: the first Count are the ones staying
			}
		}
		else
		{
			Mote.Fade = FMath::Min(Mote.Fade + FadeStep, 1.0f);
		}
	}
	Time += Dt;
}

int32 FAquariaMoteField::Advance(double Seconds)
{
	using namespace AquariaWaterMotionImpl;
	Pending += UnitsFor(Seconds);
	int32 Steps = 0;
	while (Pending >= UnitsPerStep)
	{
		Step();
		Pending -= UnitsPerStep;
		++Steps;
	}
	return Steps;
}

double FAquariaMoteField::GetBlend() const
{
	return static_cast<double>(Pending) / static_cast<double>(AquariaWaterMotionImpl::UnitsPerStep);
}

// ---------------------------------------------------------------------------------------------- bubbles

void FAquariaBubbleStream::Configure(const FVector& InStone, double InSurfaceZ, bool bInTube, uint32 Seed)
{
	Stone = InStone;
	SurfaceZ = InSurfaceZ;
	bHasStone = FMath::IsFinite(SurfaceZ) && !InStone.ContainsNaN() && SurfaceZ > Stone.Z;
	bTube = bInTube;
	Bubbles.Reset();
	Time = 0.0;
	Pending = 0;
	Rng = Seed != 0 ? Seed : 0x9E3779B9u;
	if (bHasStone && Rate > 0.0)
	{
		Fill();
	}
}

void FAquariaBubbleStream::Clear()
{
	Bubbles.Reset();
	bHasStone = false;
}

float FAquariaBubbleStream::NextUniform()
{
	return AquariaWaterMotionImpl::Uniform(Rng);
}

double FAquariaBubbleStream::GetLongestRiseSeconds() const
{
	return bHasStone ? (SurfaceZ - Stone.Z) / (RiseCmPerS - RiseJitterCmPerS) : 0.0;
}

void FAquariaBubbleStream::SetRate(double PerSecond)
{
	const double NewRate = FMath::IsFinite(PerSecond) ? FMath::Clamp(PerSecond, 0.0, MaxRate) : 0.0;
	const bool bStarting = Rate <= 0.0 && NewRate > 0.0;
	Rate = NewRate;
	if (bStarting && bHasStone)
	{
		Fill();
	}
}

void FAquariaBubbleStream::Fill()
{
	// As if it had been running: a column from the stone to the surface, at once. At most 10 s of
	// steps, whatever the depth.
	const int32 Steps = FMath::Min(FMath::CeilToInt32(GetLongestRiseSeconds() / AquariaWaterMotion::StepSeconds), 600);
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		Step();
	}
}

void FAquariaBubbleStream::Step()
{
	constexpr double Dt = AquariaWaterMotion::StepSeconds;
	const double Sway = bTube ? 0.0 : SwayCm;
	const double Height = FMath::Max(SurfaceZ - Stone.Z, UE_KINDA_SMALL_NUMBER);
	for (int32 Index = Bubbles.Num() - 1; Index >= 0; --Index)
	{
		FBubble& Bubble = Bubbles[Index];
		Bubble.Previous = Bubble.Position;
		Bubble.Position.Z += Bubble.SpeedCmPerS * Dt;
		const double Risen = FMath::Clamp((Bubble.Position.Z - Stone.Z) / Height, 0.0, 1.0);
		Bubble.SizeCm = static_cast<float>(SizeCm * (1.0 + GrowthToSurface * Risen));
		if (Bubble.Position.Z >= SurfaceZ - 0.5 * Bubble.SizeCm)
		{
			Bubbles.RemoveAt(Index); // burst at the surface
			continue;
		}
		Bubble.Position.Y = Stone.Y + Sway * FMath::Sin(UE_DOUBLE_TWO_PI * SwayHz * Time + Bubble.SwayPhase);
	}
	// Bubbles leave the stone at random: about Rate a second.
	if (bHasStone && Rate > 0.0 && Bubbles.Num() < MaxBubbles && NextUniform() < Rate * Dt)
	{
		FBubble& Bubble = Bubbles.AddDefaulted_GetRef();
		Bubble.SpeedCmPerS = static_cast<float>(RiseCmPerS + RiseJitterCmPerS * (2.0 * NextUniform() - 1.0));
		Bubble.SwayPhase = UE_TWO_PI * NextUniform();
		Bubble.SizeCm = static_cast<float>(SizeCm);
		Bubble.Position = FVector(Stone.X - (bTube ? 0.0 : StoneOffsetCm), Stone.Y + Sway * FMath::Sin(UE_DOUBLE_TWO_PI * SwayHz * Time + Bubble.SwayPhase), Stone.Z);
		Bubble.Previous = Bubble.Position;
		++Started;
	}
	Time += Dt;
}

int32 FAquariaBubbleStream::Advance(double Seconds)
{
	using namespace AquariaWaterMotionImpl;
	Pending += UnitsFor(Seconds);
	int32 Steps = 0;
	while (Pending >= UnitsPerStep)
	{
		Step();
		Pending -= UnitsPerStep;
		++Steps;
	}
	return Steps;
}

double FAquariaBubbleStream::GetBlend() const
{
	return static_cast<double>(Pending) / static_cast<double>(AquariaWaterMotionImpl::UnitsPerStep);
}
