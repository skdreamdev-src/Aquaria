#pragma once

#include "CoreMinimal.h"

class UTexture2D;

/**
 * The substrate's sand (M40), made in code as the caustics' pattern is: the game ships no texture
 * for it. One square tile of fine sand with gravel strewn through it, as colours (albedo, and
 * roughness in alpha) and normals, which M_AquariaSubstrate repeats across the aquarium's floor and
 * the substrate's sides, TileCm to a tile. It tiles: a pebble that crosses an edge carries on across
 * the opposite one.
 *
 * Simplified for the game: pebbles are domed ellipses, each one colour; the sand between them is a
 * colour jittered texel by texel, darkened where it meets a pebble (the light it does not reach).
 */
namespace AquariaSand
{
	/** The tile's size, texels a side (a power of two). */
	inline constexpr int32 TileSize = 512;
	/** How much of the floor one tile covers, cm a side (TileSize / TileCm: about 26 texels a cm). */
	inline constexpr double TileCm = 20.0;
	/** The seed of the one tile all aquariums share. */
	inline constexpr uint32 SharedSeed = 40;
	/** The gravel: one place for a pebble per cell of this size, cm, holding one with PebbleShare. */
	inline constexpr double CellCm = 0.5;
	inline constexpr double PebbleShare = 0.55;
	/** A pebble's radius along its long axis, cm: 1.6 to 4.8 mm gravel. */
	inline constexpr double MinPebbleRadiusCm = 0.08;
	inline constexpr double MaxPebbleRadiusCm = 0.24;
	/** The sand's roughness; a pebble's lies in PebbleRoughness. */
	inline constexpr float SandRoughness = 0.85f;
	inline constexpr float MinPebbleRoughness = 0.4f;
	inline constexpr float MaxPebbleRoughness = 0.7f;

	/** A tile, row by row (texel (X, Y) at Y x Size + X). */
	struct FTile
	{
		int32 Size = 0;
		/** Linear albedo in RGB, roughness in A. */
		TArray<FLinearColor> Colors;
		/** Unit normals: X along a row (toward higher X), Y down the rows (toward higher Y), Z out of the tile. */
		TArray<FVector3f> Normals;

		bool IsValid() const { return Size > 0 && Colors.Num() == Size * Size && Normals.Num() == Size * Size; }
	};

	/** A tile Size texels a side (clamped to 16..1024 and rounded down to a power of two). Deterministic for a seed. */
	AQUARIA_API FTile MakeTile(int32 Size, uint32 Seed);

	/**
	 * The tile at half the size: each texel the mean of the 2 x 2 it covers (colours in linear light,
	 * so the mean albedo is kept; normals averaged and made unit again). The texture's smaller mips.
	 * An invalid tile for one that is not valid or is 1 x 1.
	 */
	AQUARIA_API FTile HalveTile(const FTile& Tile);

	/**
	 * The shared tile as two textures with their mips: its colours (sRGB, roughness in alpha) and its
	 * normals (linear, each component as 0.5 + 0.5 x n). Made once while any aquarium holds them;
	 * false if they could not be made.
	 */
	AQUARIA_API bool GetSharedTextures(UTexture2D*& OutColors, UTexture2D*& OutNormals);
}
