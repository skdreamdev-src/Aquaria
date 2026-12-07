#include "UI/AquariaHudTheme.h"

#include "Settings/AquariaSettings.h"

namespace AquariaHudThemeImpl
{
	FAquariaHudPalette MakeStandard()
	{
		// The look of M3-M23, unchanged.
		FAquariaHudPalette Palette;
		Palette.Surface = FLinearColor(0.012f, 0.035f, 0.065f, 0.84f);
		Palette.Card = FLinearColor(0.035f, 0.075f, 0.115f, 0.92f);
		Palette.Accent = FLinearColor(0.32f, 0.82f, 0.86f, 1.0f);
		Palette.Text = FLinearColor(0.88f, 0.94f, 0.96f, 1.0f);
		Palette.DimText = FLinearColor(0.6f, 0.71f, 0.77f, 1.0f);
		Palette.Advice = FLinearColor(1.0f, 0.82f, 0.48f, 1.0f);
		Palette.ButtonNormal = FLinearColor(0.05f, 0.12f, 0.17f, 0.92f);
		Palette.ButtonHovered = FLinearColor(0.08f, 0.2f, 0.26f, 0.96f);
		Palette.ButtonPressed = FLinearColor(0.05f, 0.3f, 0.34f, 1.0f);
		Palette.ButtonActive = FLinearColor(0.07f, 0.34f, 0.4f, 0.96f);
		Palette.ButtonArmed = FLinearColor(0.45f, 0.2f, 0.08f, 0.96f);
		Palette.ButtonDisabled = FLinearColor(0.04f, 0.06f, 0.08f, 0.6f);
		Palette.Safe = FLinearColor(0.42f, 0.86f, 0.62f);
		Palette.Caution = FLinearColor(1.0f, 0.76f, 0.32f);
		Palette.Danger = FLinearColor(1.0f, 0.45f, 0.38f);
		Palette.Unknown = FLinearColor(0.62f, 0.68f, 0.72f);
		Palette.Outline = FLinearColor::Transparent;
		// Near-white: apart from the teal of the current choice and the warm colours of alerts.
		Palette.FocusRing = FLinearColor(0.92f, 0.97f, 1.0f, 1.0f);
		Palette.FocusRingWidth = 2.0f;
		Palette.BadgeAlpha = 0.2f;
		Palette.bSolidBadges = false;
		Palette.BadgeText = Palette.Text;
		Palette.bHighContrast = false;
		return Palette;
	}

	FAquariaHudPalette MakeHighContrast()
	{
		FAquariaHudPalette Palette;
		Palette.Surface = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
		Palette.Card = FLinearColor(0.012f, 0.014f, 0.018f, 1.0f);
		Palette.Accent = FLinearColor(0.25f, 0.95f, 1.0f, 1.0f);
		Palette.Text = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		Palette.DimText = FLinearColor(0.78f, 0.8f, 0.82f, 1.0f);
		Palette.Advice = FLinearColor(1.0f, 0.85f, 0.2f, 1.0f);
		// Dark fills keep white text above 4.5:1; outlines tell the states apart.
		Palette.ButtonNormal = FLinearColor(0.02f, 0.025f, 0.03f, 1.0f);
		Palette.ButtonHovered = FLinearColor(0.04f, 0.1f, 0.12f, 1.0f);
		Palette.ButtonPressed = FLinearColor(0.0f, 0.15f, 0.18f, 1.0f);
		Palette.ButtonActive = FLinearColor(0.0f, 0.12f, 0.15f, 1.0f);
		Palette.ButtonArmed = FLinearColor(0.25f, 0.06f, 0.0f, 1.0f);
		Palette.ButtonDisabled = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
		Palette.Safe = FLinearColor(0.3f, 1.0f, 0.45f);
		Palette.Caution = FLinearColor(1.0f, 0.8f, 0.1f);
		Palette.Danger = FLinearColor(1.0f, 0.35f, 0.3f);
		Palette.Unknown = FLinearColor(0.75f, 0.75f, 0.75f);
		Palette.Outline = FLinearColor(0.55f, 0.6f, 0.65f, 1.0f);
		// Yellow, as high-contrast themes mark focus, and wider than the grey outlines.
		Palette.FocusRing = FLinearColor(1.0f, 1.0f, 0.0f, 1.0f);
		Palette.FocusRingWidth = 3.0f;
		Palette.BadgeAlpha = 1.0f;
		Palette.bSolidBadges = true;
		Palette.BadgeText = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
		Palette.bHighContrast = true;
		return Palette;
	}
}

const FAquariaHudPalette& AquariaHudTheme::Standard()
{
	static const FAquariaHudPalette Palette = AquariaHudThemeImpl::MakeStandard();
	return Palette;
}

const FAquariaHudPalette& AquariaHudTheme::HighContrast()
{
	static const FAquariaHudPalette Palette = AquariaHudThemeImpl::MakeHighContrast();
	return Palette;
}

const FAquariaHudPalette& AquariaHudTheme::Get(bool bHighContrast)
{
	return bHighContrast ? HighContrast() : Standard();
}

FAquariaHudDisplay AquariaHudTheme::MakeDisplay(const FAquariaSettings& Settings)
{
	FAquariaHudDisplay Display;
	Display.UiScale = Settings.UiScale;
	Display.TextScale = AquariaSettings::GetTextScale(Settings.TextSize);
	Display.bHighContrast = Settings.bHighContrast;
	return Display;
}

double AquariaHudTheme::RelativeLuminance(const FLinearColor& Color)
{
	auto Channel = [](float Value) { return FMath::Clamp(static_cast<double>(Value), 0.0, 1.0); };
	return 0.2126 * Channel(Color.R) + 0.7152 * Channel(Color.G) + 0.0722 * Channel(Color.B);
}

double AquariaHudTheme::ContrastRatio(const FLinearColor& A, const FLinearColor& B)
{
	const double LA = RelativeLuminance(A);
	const double LB = RelativeLuminance(B);
	return (FMath::Max(LA, LB) + 0.05) / (FMath::Min(LA, LB) + 0.05);
}

FLinearColor AquariaHudTheme::Over(const FLinearColor& Top, const FLinearColor& Behind)
{
	const float Alpha = FMath::Clamp(Top.A, 0.0f, 1.0f);
	FLinearColor Result = Top * Alpha + Behind * (1.0f - Alpha);
	Result.A = 1.0f;
	return Result;
}
