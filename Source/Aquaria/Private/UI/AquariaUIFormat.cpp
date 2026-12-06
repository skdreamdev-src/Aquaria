#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaUIFormat"

FText AquariaUIFormat::Number(double Value, int32 Decimals)
{
	if (!FMath::IsFinite(Value))
	{
		return LOCTEXT("NotANumber", "--");
	}
	const int32 Digits = FMath::Clamp(Decimals, 0, 6);
	FNumberFormattingOptions Options;
	Options.SetUseGrouping(false);
	Options.SetMinimumFractionalDigits(Digits);
	Options.SetMaximumFractionalDigits(Digits);
	Options.SetRoundingMode(ERoundingMode::HalfFromZero);
	// Rounded here as well, so a tiny negative value prints "0.00", not "-0.00".
	const double Scale = FMath::Pow(10.0, Digits);
	const double Rounded = FMath::RoundHalfFromZero(Value * Scale) / Scale;
	return FText::AsNumber(Rounded == 0.0 ? 0.0 : Rounded, &Options);
}

FText AquariaUIFormat::NumberForBand(double Value, int32 Decimals, TFunctionRef<EAquariaWaterBand(double)> Rate)
{
	if (!FMath::IsFinite(Value))
	{
		return Number(Value, Decimals);
	}
	const int32 Digits = FMath::Clamp(Decimals, 0, 6);
	const double Scale = FMath::Pow(10.0, Digits);
	const EAquariaWaterBand Band = Rate(Value);
	const double Candidates[] = {
		FMath::RoundHalfFromZero(Value * Scale) / Scale,
		FMath::FloorToDouble(Value * Scale) / Scale,
		FMath::CeilToDouble(Value * Scale) / Scale
	};
	for (const double Candidate : Candidates)
	{
		if (Rate(Candidate) == Band)
		{
			return Number(Candidate, Digits);
		}
	}
	return Number(Value, Digits);
}

FText AquariaUIFormat::Compact(double Value, int32 MaxDecimals)
{
	if (!FMath::IsFinite(Value))
	{
		return LOCTEXT("NotANumberCompact", "--");
	}
	const int32 Digits = FMath::Clamp(MaxDecimals, 0, 6);
	const double Scale = FMath::Pow(10.0, Digits);
	const double Rounded = FMath::RoundHalfFromZero(Value * Scale) / Scale;
	FNumberFormattingOptions Options;
	Options.SetUseGrouping(false);
	Options.SetMinimumFractionalDigits(0);
	Options.SetMaximumFractionalDigits(Digits);
	Options.SetRoundingMode(ERoundingMode::HalfFromZero);
	return FText::AsNumber(Rounded == 0.0 ? 0.0 : Rounded, &Options);
}

FText AquariaUIFormat::Percent(double Fraction)
{
	const double Clamped = FMath::IsFinite(Fraction) ? FMath::Clamp(Fraction, 0.0, 1.0) : 0.0;
	return FText::Format(LOCTEXT("PercentFormat", "{0}%"), Number(100.0 * Clamped, 0));
}

FText AquariaUIFormat::Duration(double Seconds)
{
	const double Safe = FMath::IsFinite(Seconds) ? FMath::Max(Seconds, 0.0) : 0.0;
	if (Safe < 60.0)
	{
		return LOCTEXT("DurationUnderMinute", "under a minute");
	}
	if (Safe < 3600.0)
	{
		return FText::Format(LOCTEXT("DurationMinutes", "{0} min"), FText::AsNumber(FMath::RoundToInt32(Safe / 60.0)));
	}
	if (Safe < 2.0 * 86400.0)
	{
		const int32 Hours = FMath::Max(1, FMath::RoundToInt32(Safe / 3600.0));
		return FText::Format(LOCTEXT("DurationHours", "{0} h"), FText::AsNumber(Hours));
	}
	return FText::Format(LOCTEXT("DurationDays", "{0} days"), FText::AsNumber(FMath::RoundToInt32(Safe / 86400.0)));
}

FText AquariaUIFormat::BandLabel(EAquariaWaterBand Band)
{
	switch (Band)
	{
	case EAquariaWaterBand::Safe:    return LOCTEXT("BandSafe", "Good");
	case EAquariaWaterBand::Caution: return LOCTEXT("BandCaution", "Caution");
	case EAquariaWaterBand::Danger:  return LOCTEXT("BandDanger", "Danger");
	default:                         return LOCTEXT("BandUnknown", "Unknown");
	}
}

FText AquariaUIFormat::BandSymbol(EAquariaWaterBand Band)
{
	switch (Band)
	{
	case EAquariaWaterBand::Safe:    return LOCTEXT("SymbolSafe", "OK");
	case EAquariaWaterBand::Caution: return LOCTEXT("SymbolCaution", "!");
	case EAquariaWaterBand::Danger:  return LOCTEXT("SymbolDanger", "!!");
	default:                         return LOCTEXT("SymbolUnknown", "?");
	}
}

FText AquariaUIFormat::TrendLabel(EAquariaTrend Trend)
{
	switch (Trend)
	{
	case EAquariaTrend::Rising:  return LOCTEXT("TrendRising", "Rising");
	case EAquariaTrend::Falling: return LOCTEXT("TrendFalling", "Falling");
	case EAquariaTrend::Steady:  return LOCTEXT("TrendSteady", "Steady");
	default:                     return LOCTEXT("TrendUnknown", "Collecting readings");
	}
}

FText AquariaUIFormat::TrendSymbol(EAquariaTrend Trend)
{
	switch (Trend)
	{
	case EAquariaTrend::Rising:  return LOCTEXT("TrendSymbolRising", "^");
	case EAquariaTrend::Falling: return LOCTEXT("TrendSymbolFalling", "v");
	case EAquariaTrend::Steady:  return LOCTEXT("TrendSymbolSteady", "=");
	default:                     return LOCTEXT("TrendSymbolUnknown", "...");
	}
}

FText AquariaUIFormat::NameFromId(FName Id)
{
	FString Name = Id.ToString();
	int32 LastDot = INDEX_NONE;
	if (Name.FindLastChar(TEXT('.'), LastDot))
	{
		Name.RightChopInline(LastDot + 1);
	}
	Name.ReplaceCharInline(TEXT('_'), TEXT(' '));
	Name.TrimStartAndEndInline();
	if (Name.IsEmpty() || Id.IsNone())
	{
		return LOCTEXT("UnnamedItem", "Unnamed");
	}
	Name[0] = FChar::ToUpper(Name[0]);
	return FText::FromString(Name);
}

FText AquariaUIFormat::MidSentence(const FText& Name)
{
	FString Text = Name.ToString();
	if (Text.IsEmpty() || !FChar::IsUpper(Text[0]) || (Text.Len() > 1 && FChar::IsUpper(Text[1])))
	{
		return Name;
	}
	Text[0] = FChar::ToLower(Text[0]);
	return FText::FromString(Text);
}

FString AquariaUIFormat::ShortId(const FGuid& Id)
{
	return Id.ToString(EGuidFormats::Digits).Left(8);
}

#undef LOCTEXT_NAMESPACE
