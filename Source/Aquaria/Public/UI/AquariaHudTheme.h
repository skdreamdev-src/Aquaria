#pragma once

#include "CoreMinimal.h"

struct FAquariaSettings;

/** The HUD's colours (M24): the standard palette, or the high-contrast one the settings choose. */
struct AQUARIA_API FAquariaHudPalette
{
	/** A panel's background, and a card's within it. */
	FLinearColor Surface;
	FLinearColor Card;
	/** Section titles. */
	FLinearColor Accent;
	FLinearColor Text;
	/** Labels and secondary text. */
	FLinearColor DimText;
	/** Advice and warnings: warm. */
	FLinearColor Advice;
	FLinearColor ButtonNormal;
	FLinearColor ButtonHovered;
	FLinearColor ButtonPressed;
	/** A button for the current choice (the panel open, the speed running). */
	FLinearColor ButtonActive;
	/** A button waiting for its confirmation. */
	FLinearColor ButtonArmed;
	FLinearColor ButtonDisabled;
	/** The water bands, always shown with a symbol and a word too. */
	FLinearColor Safe;
	FLinearColor Caution;
	FLinearColor Danger;
	FLinearColor Unknown;
	/** Outlines of cards and buttons; none when its alpha is 0. */
	FLinearColor Outline;
	/**
	 * The ring round the button the keyboard is on (M25), and its width. At least 3:1 against the
	 * panels, cards and buttons it is drawn over (WCAG non-text contrast).
	 */
	FLinearColor FocusRing;
	float FocusRingWidth = 2.0f;
	/**
	 * A band badge: the standard palette tints its background with the band's colour (at
	 * BadgeAlpha) and writes in the band's colour; the high-contrast one fills it with the band's
	 * colour and writes in BadgeText.
	 */
	float BadgeAlpha = 0.2f;
	bool bSolidBadges = false;
	FLinearColor BadgeText;
	bool bHighContrast = false;
};

/** How the HUD is drawn (M24), from the player's settings. */
struct AQUARIA_API FAquariaHudDisplay
{
	/** The whole interface's scale. */
	double UiScale = 1.0;
	/** The text's scale (and the panels' width with it). */
	double TextScale = 1.0;
	bool bHighContrast = false;

	bool operator==(const FAquariaHudDisplay& Other) const
	{
		return UiScale == Other.UiScale && TextScale == Other.TextScale && bHighContrast == Other.bHighContrast;
	}
	bool operator!=(const FAquariaHudDisplay& Other) const { return !(*this == Other); }
};

namespace AquariaHudTheme
{
	/** Deep navy surfaces, restrained teal accents, warm colours only for alerts (UI spec section 1). */
	AQUARIA_API const FAquariaHudPalette& Standard();

	/**
	 * Opaque black panels, white text, brighter accents and bands, and outlined buttons and cards.
	 * Its text, labels, advice and bands keep a contrast of at least 7:1 against its panels and
	 * cards (WCAG AAA), and a button's text at least 4.5:1 against the button.
	 */
	AQUARIA_API const FAquariaHudPalette& HighContrast();

	AQUARIA_API const FAquariaHudPalette& Get(bool bHighContrast);

	/** The display the settings ask for. */
	AQUARIA_API FAquariaHudDisplay MakeDisplay(const FAquariaSettings& Settings);

	/** WCAG relative luminance of a colour (its alpha ignored); FLinearColor channels are already linear. */
	AQUARIA_API double RelativeLuminance(const FLinearColor& Color);

	/** WCAG contrast ratio of two colours, 1..21. */
	AQUARIA_API double ContrastRatio(const FLinearColor& A, const FLinearColor& B);

	/** Top, at its alpha, over Behind (opaque). */
	AQUARIA_API FLinearColor Over(const FLinearColor& Top, const FLinearColor& Behind);
}
