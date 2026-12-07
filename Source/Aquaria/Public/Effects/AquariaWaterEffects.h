#pragma once

#include "CoreMinimal.h"

struct FAquariaTankState;
struct FAquariaSimTuning;

/**
 * What an aquarium's water shows now (M27): the levels of its effects, from its state. They follow
 * the simulation and change nothing in it.
 */
struct AQUARIA_API FAquariaWaterEffectLevels
{
	/** Specks of suspended matter drawn in the water (AquariaWaterEffects::ClearMotesPerLitre). */
	int32 Motes = 0;
	/** How fast the filter turns the water over, 0..1: its flow as a share of its rated flow. */
	float Circulation = 0.0f;
	/** Bubbles a second rising from the air stone: the same bubbles heard (AquariaTankSounds). */
	float BubbleRate = 0.0f;
	/** How bright the light's ripples on the bottom are, 0..1: the light, through water as clear as it is. */
	float Caustics = 0.0f;
	/** How fast the ripples move, 0..1: the surface, stirred by the flow and the bubbles. */
	float SurfaceMotion = 0.0f;

	bool operator==(const FAquariaWaterEffectLevels& Other) const = default;
};

/**
 * How an aquarium's state looks in its water (M27). Simplified for the game, not measured: the
 * levels are chosen to be seen and read, quietly.
 */
namespace AquariaWaterEffects
{
	/** Bubbles a second per litre of air an hour (a 60 L/h pump: 12 a second), seen and heard alike. */
	inline constexpr double BubblesPerLph = 0.2;
	/** The most bubbles a second. */
	inline constexpr double MaxBubbleRate = 40.0;
	/** Specks per litre in water of full particle clarity: a few, so it reads as water... */
	inline constexpr double ClearMotesPerLitre = 0.1;
	/** ...and in water with none left. */
	inline constexpr double CloudyMotesPerLitre = 2.5;
	/** The most specks drawn in one aquarium. */
	inline constexpr int32 MaxMotes = 256;
	/** The surface's motion with nothing stirring it. */
	inline constexpr double StillSurface = 0.3;
	/** Bubbles a second that stir the surface as much as the filter's full flow. */
	inline constexpr double BubblesForFullStir = 12.0;

	/**
	 * The filter's flow as a share of its rated flow now, 0..1. The flow is the last step's, so a
	 * filter switched off, or whose own pump failed, since is still now.
	 */
	AQUARIA_API double GetFlowShare(const FAquariaTankState& State);
	/** Litres of air an hour from the air pumps that run at the light of now, as worn (a mode set takes effect at once). */
	AQUARIA_API double GetAirflowLphNow(const FAquariaTankState& State);
	/** Bubbles a second for an airflow, 0..MaxBubbleRate. */
	AQUARIA_API double GetBubbleRate(double AirflowLph);

	/**
	 * The effects' levels:
	 * - Motes: the water's litres times ClearMotesPerLitre at full particle clarity, rising to
	 *   CloudyMotesPerLitre at none, at most MaxMotes. Only particles: green water and tint show
	 *   in the water's colour, not as specks.
	 * - Circulation: GetFlowShare. BubbleRate: GetBubbleRate of GetAirflowLphNow.
	 * - Caustics: the light level (at most 1) times the water's clarity.
	 * - SurfaceMotion: StillSurface, rising to 1 with the flow share or the bubbles (BubblesForFullStir).
	 */
	AQUARIA_API FAquariaWaterEffectLevels ComputeEffects(const FAquariaTankState& State, const FAquariaSimTuning& Tuning);
}
