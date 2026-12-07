#pragma once

#include "CoreMinimal.h"

/** How the water's moving effects keep time (M27). */
namespace AquariaWaterMotion
{
	/**
	 * They move in steps of this length. Time is counted in whole units of 1/60000 s (each Advance
	 * rounded to them), so an Advance split into whole units, each at most MaxAdvanceSeconds, moves
	 * them the same however it is split. They are drawn between their last two steps (GetBlend),
	 * so they glide at any frame rate.
	 */
	inline constexpr double StepSeconds = 1.0 / 60.0;
	/** At most this much time is caught up in one Advance; more (a hitch, a pause) is dropped, so nothing jumps. */
	inline constexpr double MaxAdvanceSeconds = 0.1;
}

/**
 * Specks of suspended matter drifting in an aquarium's water (M27): carried round by the filter's
 * flow and wandering a little on their own.
 *
 * Simplified for the game: the flow is one slow roll along the tank's length (its local Y, left
 * to right as seen through the front glass), along the top away from the filter, down the far end, back along the bottom and up past the filter. It has no
 * sources or sinks and never crosses the water's sides, so specks keep inside and stay spread.
 * Deterministic: the same seed and calls give the same specks (AquariaWaterMotion::StepSeconds).
 */
class AQUARIA_API FAquariaMoteField
{
public:
	/** The fastest drift at the filter's full flow, cm/s: along the top and the bottom, midway. */
	static constexpr double TopSpeedCmPerS = 6.0;
	/** Each speck's own wander, cm/s at most on each axis. */
	static constexpr double WanderCmPerS = 0.3;
	/** A speck appears or goes over this long, growing or shrinking. */
	static constexpr double FadeSeconds = 1.0;
	/** Specks keep this far inside the water. */
	static constexpr double MarginCm = 0.5;
	/** The most specks. */
	static constexpr int32 MaxMotes = 256;
	/** Their sizes, cm across. */
	static constexpr float MinSizeCm = 0.15f;
	static constexpr float MaxSizeCm = 0.3f;

	struct FMote
	{
		FVector Position = FVector::ZeroVector;
		/** Where it was a step before: it is drawn between the two (GetBlend). */
		FVector Previous = FVector::ZeroVector;
		/** How much of its size is drawn, 0..1: growing in, or shrinking out while leaving. */
		float Fade = 0.0f;
		float SizeCm = MinSizeCm;
		bool bLeaving = false;
		/** The wander's rates (rad/s) and phases on each axis. */
		FVector3f WanderRate = FVector3f::ZeroVector;
		FVector3f WanderPhase = FVector3f::ZeroVector;
	};

	/** Empties the field and sets its water (the tank's frame, cm) and noise. */
	void Configure(const FBox& InWater, uint32 Seed);
	/** How many specks there should be (0..MaxMotes): new ones appear at random places, extra ones (the last first) shrink away. */
	void SetCount(int32 Count);
	/** The filter's flow share (0..1) and the way the top flows: +1 toward +Y, -1 toward -Y. */
	void SetCirculation(double InShare, double TopDirection);
	/** Moves them on by Seconds (at most AquariaWaterMotion::MaxAdvanceSeconds): how many steps it took. */
	int32 Advance(double Seconds);
	/** How far the time is into the next step, 0..1: where to draw each between Previous and Position. */
	double GetBlend() const;

	const TArray<FMote>& GetMotes() const { return Motes; }
	int32 GetCount() const { return Count; }
	/** The flow's velocity at Position, cm/s (no wander). */
	FVector GetFlowVelocity(const FVector& Position) const;
	const FBox& GetWater() const { return Water; }
	double GetShare() const { return Share; }
	double GetTime() const { return Time; }

private:
	void Step();
	FVector Velocity(const FMote& Mote, const FVector& Position, double At) const;
	FVector Keep(const FVector& Position) const;
	FMote MakeMote();
	float NextUniform();

	FBox Water = FBox(FVector::ZeroVector, FVector::ZeroVector);
	TArray<FMote> Motes;
	int32 Count = 0;
	double Share = 0.0;
	double Direction = 1.0;
	double Time = 0.0;
	/** Time not yet stepped, in AquariaWaterMotion's units. */
	int64 Pending = 0;
	uint32 Rng = 1;
};

/**
 * Bubbles rising from an air stone (M27), at the rate heard (AquariaTankSounds): they leave the
 * stone at random, rise, sway a little, grow a little and burst at the surface. In a sponge
 * filter's lift tube they rise straight up inside it. Simplified for the game: one speed band,
 * no currents. Deterministic, like FAquariaMoteField.
 */
class AQUARIA_API FAquariaBubbleStream
{
public:
	/** The most at once: a full column at MaxRate in the deepest water sold (about 47 cm) needs about 100. */
	static constexpr int32 MaxBubbles = 128;
	/** How fast they rise, cm/s, each a little faster or slower (RiseJitterCmPerS). */
	static constexpr double RiseCmPerS = 22.0;
	static constexpr double RiseJitterCmPerS = 3.0;
	/** Their size leaving the stone, cm across, and how much they grow by the surface. */
	static constexpr double SizeCm = 0.6;
	static constexpr double GrowthToSurface = 0.15;
	/** Their sway across the tank, cm, and its rate, Hz. */
	static constexpr double SwayCm = 0.6;
	static constexpr double SwayHz = 2.0;
	/** Off a stone's centre (toward -X), so they clear the airline above it. */
	static constexpr double StoneOffsetCm = 0.5;

	struct FBubble
	{
		FVector Position = FVector::ZeroVector;
		/** Where it was a step before: it is drawn between the two (GetBlend). */
		FVector Previous = FVector::ZeroVector;
		float SpeedCmPerS = 0.0f;
		float SwayPhase = 0.0f;
		float SizeCm = 0.0f;
	};

	/** Empties the stream and sets where it rises (the tank's frame, cm), keeping its rate: a running stream fills its new column at once. */
	void Configure(const FVector& InStone, double InSurfaceZ, bool bInTube, uint32 Seed);
	/** No stone: no bubbles. */
	void Clear();
	/** Bubbles a second (0..MaxRate). Starting from none fills the column at once, as if it had been running; stopping lets those rising reach the surface. */
	void SetRate(double PerSecond);
	/** Moves them on by Seconds (at most AquariaWaterMotion::MaxAdvanceSeconds): how many steps it took. */
	int32 Advance(double Seconds);
	/** How far the time is into the next step, 0..1: where to draw each between Previous and Position. */
	double GetBlend() const;

	const TArray<FBubble>& GetBubbles() const { return Bubbles; }
	double GetRate() const { return Rate; }
	bool HasStone() const { return bHasStone; }
	/** The longest a bubble takes from the stone to the surface. */
	double GetLongestRiseSeconds() const;
	int64 GetBubblesStarted() const { return Started; }

	static constexpr double MaxRate = 40.0;

private:
	void Step();
	void Fill();
	float NextUniform();

	FVector Stone = FVector::ZeroVector;
	double SurfaceZ = 0.0;
	bool bHasStone = false;
	bool bTube = false;
	TArray<FBubble> Bubbles;
	double Rate = 0.0;
	double Time = 0.0;
	/** Time not yet stepped, in AquariaWaterMotion's units. */
	int64 Pending = 0;
	int64 Started = 0;
	uint32 Rng = 1;
};
