#include "Effects/AquariaCaustics.h"

namespace AquariaCausticsImpl
{
	struct FWave
	{
		int32 M = 1;
		int32 N = 0;
		double Amp = 0.0;
		double Phase = 0.0;
	};

	/** Wave vectors a whole number of cycles across the tile, so the surface (and the pattern) tiles. */
	constexpr int32 Candidates[][2] = {
		{ 2, 1 }, { 1, 2 }, { -1, 2 }, { 2, -1 }, { 3, 1 }, { 1, 3 }, { -1, 3 }, { 3, -1 },
		{ 2, 2 }, { -2, 2 }, { 3, 2 }, { 2, 3 }, { -2, 3 }, { 3, -2 }, { 4, 1 }, { 1, 4 } };
	constexpr int32 WaveCount = 7;
	/** How far into focusing the floor lies: the steepest tenth of the surface folds its light into curves. */
	constexpr double Focus = 1.25;
	constexpr double FocusPercentile = 0.9;
	/** Rays traced per texel along each axis. */
	constexpr int32 RaysPerTexel = 2;

	uint32 Next(uint32& Rng)
	{
		Rng ^= Rng << 13;
		Rng ^= Rng >> 17;
		Rng ^= Rng << 5;
		return Rng;
	}

	double Uniform(uint32& Rng)
	{
		return static_cast<double>(Next(Rng) >> 8) * (1.0 / 16777216.0);
	}

	/** The surface's slope (dh/du, dh/dv) at (U, V), in tile units. */
	FVector2D Slope(const TArray<FWave>& Waves, double U, double V)
	{
		FVector2D Result(0.0, 0.0);
		for (const FWave& Wave : Waves)
		{
			const double Cos = FMath::Cos(UE_DOUBLE_TWO_PI * (Wave.M * U + Wave.N * V) + Wave.Phase);
			Result.X += Wave.Amp * UE_DOUBLE_TWO_PI * Wave.M * Cos;
			Result.Y += Wave.Amp * UE_DOUBLE_TWO_PI * Wave.N * Cos;
		}
		return Result;
	}

	/** The surface's curvature's most negative eigenvalue at (U, V): where it focuses light. */
	double Focusing(const TArray<FWave>& Waves, double U, double V)
	{
		double Huu = 0.0;
		double Hvv = 0.0;
		double Huv = 0.0;
		for (const FWave& Wave : Waves)
		{
			const double Sin = FMath::Sin(UE_DOUBLE_TWO_PI * (Wave.M * U + Wave.N * V) + Wave.Phase);
			const double K = -Wave.Amp * UE_DOUBLE_TWO_PI * UE_DOUBLE_TWO_PI * Sin;
			Huu += K * Wave.M * Wave.M;
			Hvv += K * Wave.N * Wave.N;
			Huv += K * Wave.M * Wave.N;
		}
		const double Mean = 0.5 * (Huu + Hvv);
		const double Spread = FMath::Sqrt(FMath::Square(0.5 * (Huu - Hvv)) + Huv * Huv);
		return FMath::Min(Mean - Spread, Mean + Spread);
	}

	double Wrap(double Value)
	{
		return Value - FMath::FloorToDouble(Value);
	}
}

TArray<float> AquariaCaustics::MakePattern(int32 Size, uint32 Seed)
{
	using namespace AquariaCausticsImpl;
	Size = FMath::Clamp(Size, 16, 1024);
	uint32 Rng = Seed != 0 ? Seed : 0x9E3779B9u;

	// The surface: a few waves, each gentler the shorter it is, at random phases.
	TArray<FWave> Waves;
	TArray<int32> Order;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Candidates); ++Index)
	{
		Order.Add(Index);
	}
	for (int32 Index = Order.Num() - 1; Index > 0; --Index)
	{
		Order.Swap(Index, static_cast<int32>(Next(Rng) % static_cast<uint32>(Index + 1)));
	}
	for (int32 Index = 0; Index < WaveCount; ++Index)
	{
		FWave Wave;
		Wave.M = Candidates[Order[Index]][0];
		Wave.N = Candidates[Order[Index]][1];
		Wave.Amp = 1.0 / static_cast<double>(Wave.M * Wave.M + Wave.N * Wave.N);
		Wave.Phase = UE_DOUBLE_TWO_PI * Uniform(Rng);
		Waves.Add(Wave);
	}

	// The floor's depth: where the most focusing tenth of the surface brings its light to a point.
	constexpr int32 Samples = 64;
	TArray<double> Focusings;
	Focusings.Reserve(Samples * Samples);
	for (int32 Row = 0; Row < Samples; ++Row)
	{
		for (int32 Column = 0; Column < Samples; ++Column)
		{
			Focusings.Add(-FMath::Min(Focusing(Waves, (Column + 0.5) / Samples, (Row + 0.5) / Samples), 0.0));
		}
	}
	Focusings.Sort();
	const double Strongest = FMath::Max(Focusings[FMath::Clamp(static_cast<int32>(FocusPercentile * Focusings.Num()), 0, Focusings.Num() - 1)], UE_SMALL_NUMBER);
	const double Depth = Focus / Strongest;

	// Each ray lands at its start moved by the depth times the slope, and spreads over the four texels round it.
	TArray<double> Light;
	Light.SetNumZeroed(Size * Size);
	const int32 Rays = Size * RaysPerTexel;
	const double RayLight = 1.0 / (RaysPerTexel * RaysPerTexel);
	for (int32 Row = 0; Row < Rays; ++Row)
	{
		for (int32 Column = 0; Column < Rays; ++Column)
		{
			const double U = (Column + 0.5) / Rays;
			const double V = (Row + 0.5) / Rays;
			const FVector2D Bend = Slope(Waves, U, V) * Depth;
			const double X = Wrap(U + Bend.X) * Size - 0.5;
			const double Y = Wrap(V + Bend.Y) * Size - 0.5;
			const int32 X0 = FMath::FloorToInt32(X);
			const int32 Y0 = FMath::FloorToInt32(Y);
			const double Fx = X - X0;
			const double Fy = Y - Y0;
			const int32 Xa = (X0 % Size + Size) % Size;
			const int32 Xb = (Xa + 1) % Size;
			const int32 Ya = (Y0 % Size + Size) % Size;
			const int32 Yb = (Ya + 1) % Size;
			Light[Ya * Size + Xa] += RayLight * (1.0 - Fx) * (1.0 - Fy);
			Light[Ya * Size + Xb] += RayLight * Fx * (1.0 - Fy);
			Light[Yb * Size + Xa] += RayLight * (1.0 - Fx) * Fy;
			Light[Yb * Size + Xb] += RayLight * Fx * Fy;
		}
	}

	// A light blur (3x3, wrapping) smooths the rays' grain, then the light is put on 0..1.
	TArray<float> Pattern;
	Pattern.SetNumUninitialized(Size * Size);
	for (int32 Row = 0; Row < Size; ++Row)
	{
		for (int32 Column = 0; Column < Size; ++Column)
		{
			double Sum = 0.0;
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					const double Weight = (Dx == 0 ? 2.0 : 1.0) * (Dy == 0 ? 2.0 : 1.0) / 16.0;
					Sum += Weight * Light[((Row + Dy + Size) % Size) * Size + (Column + Dx + Size) % Size];
				}
			}
			Pattern[Row * Size + Column] = static_cast<float>(FMath::Clamp(Sum / DisplayMax, 0.0, 1.0));
		}
	}
	return Pattern;
}

TArray<float> AquariaCaustics::HalveTile(const TArray<float>& Pattern, int32 Size)
{
	TArray<float> Half;
	if (Size < 2 || Size % 2 != 0 || Pattern.Num() != Size * Size)
	{
		return Half;
	}
	const int32 HalfSize = Size / 2;
	Half.SetNumUninitialized(HalfSize * HalfSize);
	for (int32 Row = 0; Row < HalfSize; ++Row)
	{
		for (int32 Column = 0; Column < HalfSize; ++Column)
		{
			const int32 Corner = 2 * Row * Size + 2 * Column;
			Half[Row * HalfSize + Column] = 0.25f * (Pattern[Corner] + Pattern[Corner + 1] + Pattern[Corner + Size] + Pattern[Corner + Size + 1]);
		}
	}
	return Half;
}
