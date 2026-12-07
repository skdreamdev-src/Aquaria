#pragma once

#include "CoreMinimal.h"

/**
 * The light's ripples on an aquarium's bottom (M27), made in code: the game ships no texture for
 * them. Simplified for the game: light falls straight down through a surface of a few waves and is
 * bent by refraction onto a floor at the depth where it starts to focus, which draws bright, thin
 * curves with soft gaps between.
 */
namespace AquariaCaustics
{
	/** The pattern's size, texels a side. */
	inline constexpr int32 PatternSize = 256;
	/** The seed of the one pattern all aquariums share: the difference between seeds cannot be seen. */
	inline constexpr uint32 SharedSeed = 27;
	/** A texel this many times the mean light shows at full brightness (1). */
	inline constexpr float DisplayMax = 2.5f;

	/**
	 * A Size x Size pattern, row by row: the light reaching each texel, 0 (none) to 1 (DisplayMax
	 * times the mean or more). It tiles: its last row and column run on into its first.
	 * Deterministic for a seed. Size is clamped to 16..1024.
	 */
	AQUARIA_API TArray<float> MakePattern(int32 Size, uint32 Seed);

	/**
	 * A tile at half the size (Size even, at least 2): each texel the mean of the 2 x 2 it covers, so
	 * the mean light is kept. The texture's smaller mips, so thin curves seen from afar do not shimmer.
	 * Empty for a Size or Pattern that is not right.
	 */
	AQUARIA_API TArray<float> HalveTile(const TArray<float>& Pattern, int32 Size);
}
