#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "AquariaWaterGuidance.h"

/** Direction a reading moved over its trend window (see FAquariaWaterHistory). */
enum class EAquariaTrend : uint8
{
	/** Not enough readings yet. */
	Unknown,
	Steady,
	Rising,
	Falling
};

/**
 * Shared wording and number formatting for the UI panels, so every panel uses the same units,
 * band names and symbols. Every band has a word and a symbol as well as a colour, so status
 * never depends on colour alone.
 */
namespace AquariaUIFormat
{
	/** Value with a fixed number of decimals (culture-aware separators, no grouping). */
	AQUARIA_API FText Number(double Value, int32 Decimals);

	/**
	 * A judged reading with a fixed number of decimals, rounded so the number shown falls in the
	 * same band as Value: 0.246 against a caution threshold of 0.25 shows "0.24", not "0.25". Rate
	 * gives the band of a value. Rounds to nearest unless that crosses a threshold, then toward
	 * the reading's own band.
	 */
	AQUARIA_API FText NumberForBand(double Value, int32 Decimals, TFunctionRef<EAquariaWaterBand(double)> Rate);

	/** Value with up to MaxDecimals decimals and no trailing zeros: 1.50 -> "1.5", 1.00 -> "1". */
	AQUARIA_API FText Compact(double Value, int32 MaxDecimals);

	/** Percent of a 0..1 fraction, whole number: 0.426 -> "43%". */
	AQUARIA_API FText Percent(double Fraction);

	/** A length of game time, rounded to what matters: "under a minute", "25 min", "3 h", "4 days". */
	AQUARIA_API FText Duration(double Seconds);

	/** "Good", "Caution", "Danger" or "Unknown". */
	AQUARIA_API FText BandLabel(EAquariaWaterBand Band);

	/** Short symbol shown beside the band word: "OK", "!", "!!" or "?". */
	AQUARIA_API FText BandSymbol(EAquariaWaterBand Band);

	/** "Rising", "Falling", "Steady" or "Collecting readings". */
	AQUARIA_API FText TrendLabel(EAquariaTrend Trend);

	/** Arrow-like symbol for a trend: "^", "v", "=" or "...". */
	AQUARIA_API FText TrendSymbol(EAquariaTrend Trend);

	/**
	 * A readable name from a content id when no display name exists:
	 * "media.example.coarse_sponge" -> "Coarse sponge".
	 */
	AQUARIA_API FText NameFromId(FName Id);

	/**
	 * A display name as it reads inside an English sentence: "Activated carbon" -> "activated
	 * carbon". A name starting with an acronym ("UV sterilizer") is kept as it is. (Localization
	 * will need per-language names; Phase 6.)
	 */
	AQUARIA_API FText MidSentence(const FText& Name);

	/** First 8 hex digits of an id, for telling individuals apart: "1A2B3C4D". */
	AQUARIA_API FString ShortId(const FGuid& Id);
}
