#include "Effects/AquariaSand.h"

#include "Engine/Texture2D.h"

namespace AquariaSandImpl
{
	/** The sand's colour (linear), before each grain's jitter: a warm, mid beige. */
	const FLinearColor SandColor(0.30f, 0.245f, 0.17f);

	/** The gravel's colours (linear) and how often each is picked. */
	struct FShade
	{
		FLinearColor Color;
		double Weight;
	};
	const FShade PebbleShades[] = {
		{ FLinearColor(0.36f, 0.29f, 0.20f), 0.30 },  // beige
		{ FLinearColor(0.27f, 0.26f, 0.245f), 0.22 }, // grey
		{ FLinearColor(0.16f, 0.11f, 0.07f), 0.18 },  // brown
		{ FLinearColor(0.06f, 0.06f, 0.06f), 0.12 },  // dark
		{ FLinearColor(0.32f, 0.18f, 0.09f), 0.08 },  // rust
		{ FLinearColor(0.55f, 0.53f, 0.50f), 0.10 },  // quartz
	};

	/** How tall a pebble's dome is, as a share of its short radius. */
	constexpr double DomeShare = 0.5;
	/** Sand grains: how much a texel's brightness varies, and how often one is a dark or a bright grain. */
	constexpr double GrainJitter = 0.28;
	constexpr double DarkGrainShare = 0.07;
	constexpr double BrightGrainShare = 0.04;
	constexpr float DarkGrain = 0.5f;
	constexpr float BrightGrain = 1.45f;
	/** The sand's grains' height, cm (a little roughness in its normals). */
	constexpr double GrainHeightCm = 0.006;
	/** Sand this close to a pebble (cm) is darkened, by up to GapShade beside it. */
	constexpr double GapCm = 0.06;
	constexpr double GapShade = 0.35;
	/** A pebble's rim is this much darker than its top. */
	constexpr double RimShade = 0.22;
	/** Broad patches of lighter and darker sand: a grid this many to a side, varying by MottleShare. */
	constexpr int32 MottleCells = 5;
	constexpr double MottleShare = 0.08;

	/** A well-mixed 32-bit hash (a fixed finaliser, so a seed gives the same sand on every machine). */
	uint32 Mix(uint32 Value)
	{
		Value ^= Value >> 16;
		Value *= 0x7feb352dU;
		Value ^= Value >> 15;
		Value *= 0x846ca68bU;
		Value ^= Value >> 16;
		return Value;
	}

	/** A number in [0, 1) for a seed, two coordinates and what it is for. */
	double Unit(uint32 Seed, uint32 A, uint32 B, uint32 Salt)
	{
		return static_cast<double>(Mix(Seed ^ Mix(A + Mix(B + Mix(Salt + 0x9e3779b9U))))) / 4294967296.0;
	}

	struct FPebble
	{
		bool bPresent = false;
		FVector2D Center = FVector2D::ZeroVector;
		double Radius = 0.0;
		double ShortRadius = 0.0;
		double Cos = 1.0;
		double Sin = 0.0;
		FLinearColor Color = FLinearColor::Black;
		float Roughness = 0.5f;
	};

	FPebble MakePebble(uint32 Seed, int32 CellX, int32 CellY, double CellSizeCm)
	{
		auto Draw = [Seed, CellX, CellY](uint32 Salt) { return Unit(Seed, static_cast<uint32>(CellX), static_cast<uint32>(CellY), Salt); };
		FPebble Pebble;
		Pebble.bPresent = Draw(1) < AquariaSand::PebbleShare;
		Pebble.Center = FVector2D((CellX + Draw(2)) * CellSizeCm, (CellY + Draw(3)) * CellSizeCm);
		Pebble.Radius = FMath::Lerp(AquariaSand::MinPebbleRadiusCm, AquariaSand::MaxPebbleRadiusCm, FMath::Pow(Draw(4), 1.5));
		Pebble.ShortRadius = Pebble.Radius / (1.0 + 0.5 * Draw(5));
		const double Angle = 2.0 * UE_DOUBLE_PI * Draw(6);
		Pebble.Cos = FMath::Cos(Angle);
		Pebble.Sin = FMath::Sin(Angle);
		double Pick = Draw(7);
		double Total = 0.0;
		for (const FShade& Shade : PebbleShades)
		{
			Total += Shade.Weight;
		}
		Pick *= Total;
		Pebble.Color = PebbleShades[UE_ARRAY_COUNT(PebbleShades) - 1].Color;
		for (const FShade& Shade : PebbleShades)
		{
			if (Pick < Shade.Weight)
			{
				Pebble.Color = Shade.Color;
				break;
			}
			Pick -= Shade.Weight;
		}
		const float Brightness = static_cast<float>(0.85 + 0.3 * Draw(8));
		Pebble.Color = FLinearColor(Pebble.Color.R * Brightness, Pebble.Color.G * Brightness, Pebble.Color.B * Brightness, 1.0f);
		Pebble.Roughness = FMath::Lerp(AquariaSand::MinPebbleRoughness, AquariaSand::MaxPebbleRoughness, static_cast<float>(Draw(9)));
		return Pebble;
	}

	/** Broad patches: smooth noise from a MottleCells grid, wrapping, at a tile position in [0, 1). */
	double Mottle(uint32 Seed, double U, double V)
	{
		const double X = U * MottleCells;
		const double Y = V * MottleCells;
		const int32 X0 = FMath::FloorToInt32(X);
		const int32 Y0 = FMath::FloorToInt32(Y);
		const double FX = FMath::SmoothStep(0.0, 1.0, X - X0);
		const double FY = FMath::SmoothStep(0.0, 1.0, Y - Y0);
		auto At = [Seed](int32 CX, int32 CY)
		{
			return Unit(Seed, static_cast<uint32>((CX % MottleCells + MottleCells) % MottleCells), static_cast<uint32>((CY % MottleCells + MottleCells) % MottleCells), 20);
		};
		const double Top = FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), FX);
		const double Bottom = FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), FX);
		return 1.0 + MottleShare * (2.0 * FMath::Lerp(Top, Bottom, FY) - 1.0);
	}

	/** Writes texels into a mip as BGRA8: colours sRGB-encoded (alpha linear), or values as they are. */
	void WriteMip(FTexture2DMipMap& Mip, const TArray<FColor>& Texels)
	{
		Mip.BulkData.Lock(LOCK_READ_WRITE);
		uint8* Bytes = static_cast<uint8*>(Mip.BulkData.Realloc(static_cast<int64>(Texels.Num()) * 4));
		for (int32 Index = 0; Index < Texels.Num(); ++Index)
		{
			Bytes[4 * Index + 0] = Texels[Index].B;
			Bytes[4 * Index + 1] = Texels[Index].G;
			Bytes[4 * Index + 2] = Texels[Index].R;
			Bytes[4 * Index + 3] = Texels[Index].A;
		}
		Mip.BulkData.Unlock();
	}

	TArray<FColor> ColorTexels(const AquariaSand::FTile& Tile)
	{
		TArray<FColor> Texels;
		Texels.Reserve(Tile.Colors.Num());
		for (const FLinearColor& Color : Tile.Colors)
		{
			Texels.Add(Color.ToFColor(/*bSRGB*/ true));
		}
		return Texels;
	}

	TArray<FColor> NormalTexels(const AquariaSand::FTile& Tile)
	{
		TArray<FColor> Texels;
		Texels.Reserve(Tile.Normals.Num());
		for (const FVector3f& Normal : Tile.Normals)
		{
			Texels.Add(FLinearColor(0.5f + 0.5f * Normal.X, 0.5f + 0.5f * Normal.Y, 0.5f + 0.5f * Normal.Z, 1.0f).ToFColor(/*bSRGB*/ false));
		}
		return Texels;
	}

	/** One texture of the tile and its mips: its colours or its normals. */
	UTexture2D* MakeTexture(const TArray<AquariaSand::FTile>& Mips, bool bColors, const TCHAR* Name)
	{
		if (Mips.IsEmpty())
		{
			return nullptr;
		}
		UTexture2D* Texture = UTexture2D::CreateTransient(Mips[0].Size, Mips[0].Size, PF_B8G8R8A8, Name);
		FTexturePlatformData* Data = Texture ? Texture->GetPlatformData() : nullptr;
		if (!Data || Data->Mips.Num() != 1)
		{
			return nullptr;
		}
		for (int32 Level = 0; Level < Mips.Num(); ++Level)
		{
			const TArray<FColor> Texels = bColors ? ColorTexels(Mips[Level]) : NormalTexels(Mips[Level]);
			if (Level == 0)
			{
				WriteMip(Data->Mips[0], Texels);
			}
			else
			{
				FTexture2DMipMap* Mip = new FTexture2DMipMap(Mips[Level].Size, Mips[Level].Size, 1);
				Data->Mips.Add(Mip);
				WriteMip(*Mip, Texels);
			}
		}
		Texture->SRGB = bColors;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		// The World group's filter: anisotropic, as the sand is mostly seen at a grazing angle.
		Texture->Filter = TF_Default;
		Texture->UpdateResource();
		return Texture;
	}
}

AquariaSand::FTile AquariaSand::MakeTile(int32 Size, uint32 Seed)
{
	using namespace AquariaSandImpl;

	Size = 1 << FMath::FloorLog2(static_cast<uint32>(FMath::Clamp(Size, 16, 1024)));
	const double TexelCm = TileCm / Size;
	const int32 Cells = FMath::Max(1, FMath::RoundToInt32(TileCm / CellCm));
	const double CellSizeCm = TileCm / Cells;

	TArray<FPebble> Pebbles;
	Pebbles.Reserve(Cells * Cells);
	for (int32 CellY = 0; CellY < Cells; ++CellY)
	{
		for (int32 CellX = 0; CellX < Cells; ++CellX)
		{
			Pebbles.Add(MakePebble(Seed, CellX, CellY, CellSizeCm));
		}
	}

	FTile Tile;
	Tile.Size = Size;
	Tile.Colors.SetNumUninitialized(Size * Size);
	Tile.Normals.SetNumUninitialized(Size * Size);
	TArray<double> Heights;
	Heights.SetNumUninitialized(Size * Size);
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const FVector2D Point((X + 0.5) * TexelCm, (Y + 0.5) * TexelCm);
			const int32 CellX = FMath::Min(FMath::FloorToInt32(Point.X / CellSizeCm), Cells - 1);
			const int32 CellY = FMath::Min(FMath::FloorToInt32(Point.Y / CellSizeCm), Cells - 1);
			const FPebble* Top = nullptr;
			double TopHeight = -1.0;
			double TopReach = 0.0;
			double NearestGap = TNumericLimits<double>::Max();
			for (int32 OffsetY = -1; OffsetY <= 1; ++OffsetY)
			{
				for (int32 OffsetX = -1; OffsetX <= 1; ++OffsetX)
				{
					// The neighbouring cell, wrapped across the tile's edges with its position.
					const int32 NeighbourX = CellX + OffsetX;
					const int32 NeighbourY = CellY + OffsetY;
					const int32 WrappedX = (NeighbourX % Cells + Cells) % Cells;
					const int32 WrappedY = (NeighbourY % Cells + Cells) % Cells;
					const FPebble& Pebble = Pebbles[WrappedY * Cells + WrappedX];
					if (!Pebble.bPresent)
					{
						continue;
					}
					const FVector2D Shift((NeighbourX - WrappedX) / Cells * TileCm, (NeighbourY - WrappedY) / Cells * TileCm);
					const FVector2D Delta = Point - (Pebble.Center + Shift);
					const double Along = Delta.X * Pebble.Cos + Delta.Y * Pebble.Sin;
					const double Across = -Delta.X * Pebble.Sin + Delta.Y * Pebble.Cos;
					const double Reach = FMath::Sqrt(FMath::Square(Along / Pebble.Radius) + FMath::Square(Across / Pebble.ShortRadius));
					if (Reach < 1.0)
					{
						const double Height = DomeShare * Pebble.ShortRadius * FMath::Sqrt(1.0 - Reach * Reach);
						if (Height > TopHeight)
						{
							Top = &Pebble;
							TopHeight = Height;
							TopReach = Reach;
						}
					}
					else
					{
						NearestGap = FMath::Min(NearestGap, (Reach - 1.0) * Pebble.ShortRadius);
					}
				}
			}

			const int32 Index = Y * Size + X;
			const float Patch = static_cast<float>(Mottle(Seed, (X + 0.5) / Size, (Y + 0.5) / Size));
			if (Top)
			{
				const float Rim = static_cast<float>(1.0 - RimShade * (1.0 - FMath::Sqrt(1.0 - TopReach * TopReach)));
				const float Shade = Rim * Patch;
				Tile.Colors[Index] = FLinearColor(Top->Color.R * Shade, Top->Color.G * Shade, Top->Color.B * Shade, Top->Roughness);
				Heights[Index] = GrainHeightCm + TopHeight;
			}
			else
			{
				const double Grain = Unit(Seed, static_cast<uint32>(X), static_cast<uint32>(Y), 30);
				const double Kind = Unit(Seed, static_cast<uint32>(X), static_cast<uint32>(Y), 31);
				float Shade = static_cast<float>(1.0 + GrainJitter * (Grain - 0.5));
				if (Kind < DarkGrainShare)
				{
					Shade *= DarkGrain;
				}
				else if (Kind < DarkGrainShare + BrightGrainShare)
				{
					Shade *= BrightGrain;
				}
				const float Gap = static_cast<float>(1.0 - GapShade * FMath::Clamp(1.0 - NearestGap / GapCm, 0.0, 1.0));
				// A little of each grain's own hue.
				const float Warm = static_cast<float>(0.97 + 0.06 * Unit(Seed, static_cast<uint32>(X), static_cast<uint32>(Y), 32));
				Shade *= Gap * Patch;
				Tile.Colors[Index] = FLinearColor(SandColor.R * Shade * Warm, SandColor.G * Shade, SandColor.B * Shade / Warm, SandRoughness);
				Heights[Index] = GrainHeightCm * Grain;
			}
		}
	}

	// Normals from the heights' slopes, wrapping across the edges.
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const double Left = Heights[Y * Size + (X + Size - 1) % Size];
			const double Right = Heights[Y * Size + (X + 1) % Size];
			const double Up = Heights[((Y + Size - 1) % Size) * Size + X];
			const double Down = Heights[((Y + 1) % Size) * Size + X];
			const FVector Normal = FVector(-(Right - Left) / (2.0 * TexelCm), -(Down - Up) / (2.0 * TexelCm), 1.0).GetSafeNormal();
			Tile.Normals[Y * Size + X] = FVector3f(Normal);
		}
	}
	return Tile;
}

AquariaSand::FTile AquariaSand::HalveTile(const FTile& Tile)
{
	FTile Half;
	if (!Tile.IsValid() || Tile.Size < 2 || Tile.Size % 2 != 0)
	{
		return Half;
	}
	Half.Size = Tile.Size / 2;
	Half.Colors.SetNumUninitialized(Half.Size * Half.Size);
	Half.Normals.SetNumUninitialized(Half.Size * Half.Size);
	for (int32 Y = 0; Y < Half.Size; ++Y)
	{
		for (int32 X = 0; X < Half.Size; ++X)
		{
			FLinearColor Color(0.0f, 0.0f, 0.0f, 0.0f);
			FVector3f Normal = FVector3f::ZeroVector;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const int32 Index = (2 * Y + Corner / 2) * Tile.Size + 2 * X + Corner % 2;
				Color += Tile.Colors[Index];
				Normal += Tile.Normals[Index];
			}
			Half.Colors[Y * Half.Size + X] = Color * 0.25f;
			Half.Normals[Y * Half.Size + X] = Normal.IsNearlyZero() ? FVector3f::UnitZ() : Normal.GetSafeNormal();
		}
	}
	return Half;
}

bool AquariaSand::GetSharedTextures(UTexture2D*& OutColors, UTexture2D*& OutNormals)
{
	using namespace AquariaSandImpl;

	static TWeakObjectPtr<UTexture2D> SharedColors;
	static TWeakObjectPtr<UTexture2D> SharedNormals;
	if (!SharedColors.IsValid() || !SharedNormals.IsValid())
	{
		TArray<FTile> Mips;
		Mips.Add(MakeTile(TileSize, SharedSeed));
		while (Mips.Last().Size > 1)
		{
			Mips.Add(HalveTile(Mips.Last()));
		}
		SharedColors = MakeTexture(Mips, /*bColors*/ true, TEXT("AquariaSandColors"));
		SharedNormals = MakeTexture(Mips, /*bColors*/ false, TEXT("AquariaSandNormals"));
	}
	OutColors = SharedColors.Get();
	OutNormals = SharedNormals.Get();
	return OutColors && OutNormals;
}
