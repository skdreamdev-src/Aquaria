#include "UI/SAquariaHud.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Types/ISlateMetaData.h"
#include "UI/AquariaHudTheme.h"
#include "UI/AquariaUIFormat.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SToolTip.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SAquariaHud"

/** What keyboard navigation (M25) knows of one of the HUD's buttons, kept on the button as Slate metadata. */
class FAquariaHudFocusMeta : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FAquariaHudFocusMeta, ISlateMetaData)

	FAquariaHudFocusMeta(const FString& InId, const FText& InLabel, const FText& InDescription, const FAquariaHudAction& InAction, bool bInEnabled)
		: Id(InId), Label(InLabel), Description(InDescription), Action(InAction), bEnabled(bInEnabled)
	{
	}

	/** Stable while the button does the same thing (a confirmation armed or a label changed keeps it). */
	FString Id;
	FText Label;
	/** Its tooltip: a keyboard user never sees tooltips, so the focus line shows this. */
	FText Description;
	/** What Enter does: what a click does. */
	FAquariaHudAction Action;
	bool bEnabled = true;
};

namespace AquariaHudStyle
{
	/**
	 * The palette and text scale the HUD is being built with (M24). SAquariaHud::Rebuild sets them
	 * from its state's display for the duration of the build (FScopedTheme), and every widget is
	 * made then, so the colours and fonts below are captured as values when they are used.
	 */
	FAquariaHudPalette& ActivePalette()
	{
		static FAquariaHudPalette Palette = AquariaHudTheme::Standard();
		return Palette;
	}

	float& ActiveTextScale()
	{
		static float Scale = 1.0f;
		return Scale;
	}

	/** The interface size: the SDPIScaler applies it to the HUD, but tooltips open in windows of their own. */
	float& ActiveUiScale()
	{
		static float Scale = 1.0f;
		return Scale;
	}

	/** Makes a display's palette and text scale the active ones while it lives. */
	struct FScopedTheme
	{
		explicit FScopedTheme(const FAquariaHudDisplay& Display)
			: SavedPalette(ActivePalette()), SavedTextScale(ActiveTextScale()), SavedUiScale(ActiveUiScale())
		{
			ActivePalette() = AquariaHudTheme::Get(Display.bHighContrast);
			ActiveTextScale() = static_cast<float>(FMath::IsFinite(Display.TextScale) ? FMath::Clamp(Display.TextScale, 0.5, 2.0) : 1.0);
			ActiveUiScale() = static_cast<float>(FMath::IsFinite(Display.UiScale) ? FMath::Clamp(Display.UiScale, 0.5, 2.0) : 1.0);
		}
		~FScopedTheme()
		{
			ActivePalette() = SavedPalette;
			ActiveTextScale() = SavedTextScale;
			ActiveUiScale() = SavedUiScale;
		}
		FScopedTheme(const FScopedTheme&) = delete;
		FScopedTheme& operator=(const FScopedTheme&) = delete;

	private:
		FAquariaHudPalette SavedPalette;
		float SavedTextScale;
		float SavedUiScale;
	};

	// The palette's colours by name, as the panels use them: they follow the active palette.
	const FLinearColor& Surface = ActivePalette().Surface;
	const FLinearColor& Card = ActivePalette().Card;
	const FLinearColor& Accent = ActivePalette().Accent;
	const FLinearColor& Text = ActivePalette().Text;
	const FLinearColor& DimText = ActivePalette().DimText;
	const FLinearColor& Advice = ActivePalette().Advice;

	constexpr float PanelWidth = 400.0f;
	constexpr float ItemPanelWidth = 260.0f;
	constexpr float FeedbackWidth = 520.0f;
	constexpr float Margin = 16.0f;

	FLinearColor BandColor(EAquariaWaterBand Band)
	{
		const FAquariaHudPalette& Palette = ActivePalette();
		switch (Band)
		{
		case EAquariaWaterBand::Safe:    return Palette.Safe;
		case EAquariaWaterBand::Caution: return Palette.Caution;
		case EAquariaWaterBand::Danger:  return Palette.Danger;
		default:                         return Palette.Unknown;
		}
	}

	/** The default font at Size points times the active text scale. */
	FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), FMath::Max(1, FMath::RoundToInt32(Size * ActiveTextScale())));
	}

	/** A width that grows with the text. */
	float Scaled(float Width)
	{
		return Width * ActiveTextScale();
	}

	FSlateRoundedBoxBrush MakeBox(const FAquariaHudPalette& Palette, const FLinearColor& Fill, float Radius, float OutlineWidth = 1.0f)
	{
		return Palette.Outline.A > 0.0f ? FSlateRoundedBoxBrush(Fill, Radius, Palette.Outline, OutlineWidth) : FSlateRoundedBoxBrush(Fill, Radius);
	}

	const FSlateBrush* PanelBrush()
	{
		static const FSlateRoundedBoxBrush Standard = MakeBox(AquariaHudTheme::Standard(), AquariaHudTheme::Standard().Surface, 8.0f);
		static const FSlateRoundedBoxBrush High = MakeBox(AquariaHudTheme::HighContrast(), AquariaHudTheme::HighContrast().Surface, 8.0f);
		return ActivePalette().bHighContrast ? &High : &Standard;
	}

	const FSlateBrush* CardBrush()
	{
		static const FSlateRoundedBoxBrush Standard = MakeBox(AquariaHudTheme::Standard(), AquariaHudTheme::Standard().Card, 6.0f);
		static const FSlateRoundedBoxBrush High = MakeBox(AquariaHudTheme::HighContrast(), AquariaHudTheme::HighContrast().Card, 6.0f);
		return ActivePalette().bHighContrast ? &High : &Standard;
	}

	/** The ring round the button the keyboard is on (M25), for a palette; drawn by SAquariaHud::OnPaint, outside any build. */
	const FSlateBrush* FocusRingBrush(bool bHighContrast)
	{
		auto Make = [](const FAquariaHudPalette& Palette) { return FSlateRoundedBoxBrush(FLinearColor::Transparent, 6.0f, Palette.FocusRing, Palette.FocusRingWidth); };
		static const FSlateRoundedBoxBrush Standard = Make(AquariaHudTheme::Standard());
		static const FSlateRoundedBoxBrush High = Make(AquariaHudTheme::HighContrast());
		return bHighContrast ? &High : &Standard;
	}

	/** A tooltip's background: the panel's colour, opaque (a tooltip window has nothing behind it to blend with). */
	const FSlateBrush* TipBrush()
	{
		auto Opaque = [](FLinearColor Color) { Color.A = 1.0f; return Color; };
		static const FSlateRoundedBoxBrush Standard = MakeBox(AquariaHudTheme::Standard(), Opaque(AquariaHudTheme::Standard().Surface), 4.0f);
		static const FSlateRoundedBoxBrush High = MakeBox(AquariaHudTheme::HighContrast(), Opaque(AquariaHudTheme::HighContrast().Surface), 4.0f);
		return ActivePalette().bHighContrast ? &High : &Standard;
	}

	/**
	 * A tooltip in the HUD's palette and text size (M24). Slate opens tooltips in a window of their
	 * own, outside the HUD's SDPIScaler, so the interface size is applied to its font here. Null
	 * for an empty text (no tooltip).
	 */
	TSharedPtr<IToolTip> MakeTip(const FText& Tip)
	{
		if (Tip.IsEmpty())
		{
			return nullptr;
		}
		const float Scale = ActiveTextScale() * ActiveUiScale();
		return SNew(SToolTip)
			.BorderImage(TipBrush())
			.TextMargin(FMargin(8.0f * ActiveUiScale()))
			[
				SNew(STextBlock)
				.Text(Tip)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), FMath::Max(1, FMath::RoundToInt32(9.0f * Scale))))
				.ColorAndOpacity(ActivePalette().Text)
				.WrapTextAt(360.0f * Scale)
			];
	}

	/** White, tinted per use with BorderBackgroundColor. */
	/** Swallows clicks on a panel's background so they do not reach the scene behind it (fish picking). */
	FReply BlockClick(const FGeometry&, const FPointerEvent&)
	{
		return FReply::Handled();
	}

	const FSlateBrush* BadgeBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 4.0f);
		return &Brush;
	}

	/** A button's style; in high contrast its outline marks the choice made (accent) or armed (advice). */
	FButtonStyle MakeButtonStyle(const FAquariaHudPalette& Palette, const FLinearColor& Normal, const FLinearColor& NormalOutline)
	{
		const bool bOutlined = Palette.Outline.A > 0.0f;
		auto Box = [bOutlined](const FLinearColor& Fill, const FLinearColor& Outline, float Width)
		{
			return bOutlined ? FSlateRoundedBoxBrush(Fill, 5.0f, Outline, Width) : FSlateRoundedBoxBrush(Fill, 5.0f);
		};
		const float NormalWidth = NormalOutline == Palette.Outline ? 1.0f : 2.0f;
		FButtonStyle Style;
		Style.SetNormal(Box(Normal, NormalOutline, NormalWidth));
		Style.SetHovered(Box(Palette.ButtonHovered, Palette.Text, 2.0f));
		Style.SetPressed(Box(Palette.ButtonPressed, Palette.Text, 2.0f));
		Style.SetDisabled(Box(Palette.ButtonDisabled, Palette.Outline * 0.6f, 1.0f));
		Style.SetNormalPadding(FMargin(10.0f, 5.0f));
		Style.SetPressedPadding(FMargin(10.0f, 6.0f, 10.0f, 4.0f));
		return Style;
	}

	struct FButtonStyles
	{
		FButtonStyle Normal;
		FButtonStyle Active;
		FButtonStyle Armed;

		explicit FButtonStyles(const FAquariaHudPalette& Palette)
			: Normal(MakeButtonStyle(Palette, Palette.ButtonNormal, Palette.Outline))
			, Active(MakeButtonStyle(Palette, Palette.ButtonActive, Palette.Accent))
			, Armed(MakeButtonStyle(Palette, Palette.ButtonArmed, Palette.Advice))
		{
		}
	};

	const FButtonStyle& Button(bool bHighlighted, bool bArmed = false)
	{
		static const FButtonStyles Standard(AquariaHudTheme::Standard());
		static const FButtonStyles High(AquariaHudTheme::HighContrast());
		const FButtonStyles& Styles = ActivePalette().bHighContrast ? High : Standard;
		return bArmed ? Styles.Armed : bHighlighted ? Styles.Active : Styles.Normal;
	}

	TSharedRef<STextBlock> MakeText(const FText& Content, int32 Size = 10, const FLinearColor& Color = Text, bool bBold = false, bool bWrap = true)
	{
		return SNew(STextBlock)
			.Text(Content)
			.Font(Font(Size, bBold))
			.ColorAndOpacity(FSlateColor(Color))
			.AutoWrapText(bWrap);
	}

	/**
	 * A band shown as symbol and word: never colour alone. Standard: on a background tinted with the
	 * band's colour, in that colour. High contrast: on the band's colour, in black.
	 */
	TSharedRef<SWidget> MakeBadge(EAquariaWaterBand Band, const FText& Word)
	{
		const FAquariaHudPalette& Palette = ActivePalette();
		const FLinearColor Color = BandColor(Band);
		return SNew(SBorder)
			.BorderImage(BadgeBrush())
			.BorderBackgroundColor(FLinearColor(Color.R, Color.G, Color.B, Palette.BadgeAlpha))
			.Padding(FMargin(6.0f, 1.0f))
			.VAlign(VAlign_Center)
			[
				MakeText(FText::Format(LOCTEXT("BadgeFormat", "{0} {1}"), AquariaUIFormat::BandSymbol(Band), Word), 9, Palette.bSolidBadges ? Palette.BadgeText : Color, true, false)
			];
	}

	TSharedRef<SWidget> MakeSectionTitle(const FText& Title)
	{
		return SNew(SBox)
			.Padding(FMargin(0.0f, 10.0f, 0.0f, 4.0f))
			[
				MakeText(Title, 10, Accent, true)
			];
	}

	/** "Label: value" with an optional band badge. */
	TSharedRef<SWidget> MakeFact(const FText& Label, const FText& Value, EAquariaWaterBand Band = EAquariaWaterBand::Unknown, bool bJudged = false)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
			[
				SNew(SBox).WidthOverride(Scaled(92.0f))[MakeText(Label, 9, DimText)]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				MakeText(Value, 9)
			];
		if (bJudged)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				MakeBadge(Band, AquariaUIFormat::BandLabel(Band))
			];
		}
		return SNew(SBox).Padding(FMargin(0.0f, 2.0f))[Row];
	}
}

/** A small line of recent values (the water panel's trends). */
class SAquariaSparkline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAquariaSparkline) {}
		SLATE_ARGUMENT(TArray<double>, Values)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Values = InArgs._Values;
		Color = InArgs._Color;
	}

	const TArray<double>& GetValues() const { return Values; }

	void SetValues(const TArray<double>& InValues)
	{
		Values = InValues;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
	{
		return FVector2D(60.0, 14.0);
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		if (Values.Num() < 2)
		{
			return LayerId;
		}
		double Min = Values[0];
		double Max = Values[0];
		for (double Value : Values)
		{
			Min = FMath::Min(Min, Value);
			Max = FMath::Max(Max, Value);
		}
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		const double Range = Max - Min;
		TArray<FVector2D> Points;
		Points.Reserve(Values.Num());
		for (int32 Index = 0; Index < Values.Num(); ++Index)
		{
			const double X = Size.X * Index / (Values.Num() - 1);
			// A flat series is drawn as a flat line through the middle.
			const double Y = Range > UE_DOUBLE_SMALL_NUMBER ? Size.Y * (1.0 - (Values[Index] - Min) / Range) : 0.5 * Size.Y;
			Points.Add(FVector2D(X, FMath::Clamp(Y, 0.0, Size.Y)));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 1.5f);
		return LayerId + 1;
	}

private:
	TArray<double> Values;
	FLinearColor Color = FLinearColor::White;
};

namespace AquariaHudImpl
{
	void CollectTextsFrom(const TSharedRef<SWidget>& Widget, TArray<FString>& Out)
	{
		if (Widget->GetVisibility() == EVisibility::Collapsed)
		{
			return;
		}
		const FName Type = Widget->GetType();
		if (Type == FName(TEXT("STextBlock")))
		{
			Out.Add(StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString());
		}
		else if (Type == FName(TEXT("SAquariaSparkline")))
		{
			// Sparklines show values without text; list them so a change of the line counts as a change.
			TArray<FString> Parts;
			for (double Value : StaticCastSharedRef<SAquariaSparkline>(Widget)->GetValues())
			{
				Parts.Add(FString::SanitizeFloat(Value));
			}
			Out.Add(TEXT("[trend ") + FString::Join(Parts, TEXT(" ")) + TEXT("]"));
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				CollectTextsFrom(Children->GetChildAt(Index), Out);
			}
		}
	}

	FString Signature(const TSharedRef<SWidget>& Widget)
	{
		TArray<FString> Texts;
		CollectTextsFrom(Widget, Texts);
		return FString::Join(Texts, TEXT("\n"));
	}

	FString ColorText(const FSlateColor& Color)
	{
		return Color.IsColorSpecified() ? Color.GetSpecifiedColor().ToString() : FString(TEXT("-"));
	}

	/** The widget tree's shape and colours, without its texts: what in-place updates cannot change. */
	void StructureOf(const TSharedRef<SWidget>& Widget, FString& Out)
	{
		const FName Type = Widget->GetType();
		Out += Type.ToString();
		if (Type == FName(TEXT("STextBlock")))
		{
			Out += TEXT("#") + ColorText(StaticCastSharedRef<STextBlock>(Widget)->GetColorAndOpacity());
		}
		else if (Type == FName(TEXT("SBorder")))
		{
			Out += TEXT("#") + ColorText(StaticCastSharedRef<SBorder>(Widget)->GetBorderBackgroundColor());
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			Out += TEXT("(");
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				StructureOf(Children->GetChildAt(Index), Out);
				Out += TEXT(",");
			}
			Out += TEXT(")");
		}
	}

	/** A button keyboard navigation can reach, and the scroll box it is in. */
	struct FFoundButton
	{
		TSharedRef<SWidget> Widget;
		TSharedRef<FAquariaHudFocusMeta> Meta;
		TSharedPtr<SScrollBox> Scroll;
	};

	/** The HUD's buttons under Widget that are shown, in layout order (M25). A button's content holds no other button. */
	void CollectFocusMetas(const TSharedRef<SWidget>& Widget, const TSharedPtr<SScrollBox>& Scroll, TArray<FFoundButton>& Out)
	{
		if (!Widget->GetVisibility().IsVisible())
		{
			return;
		}
		if (const TSharedPtr<FAquariaHudFocusMeta> Meta = Widget->GetMetaData<FAquariaHudFocusMeta>())
		{
			Out.Add(FFoundButton{ Widget, Meta.ToSharedRef(), Scroll });
			return;
		}
		const TSharedPtr<SScrollBox> Inner = Widget->GetType() == FName(TEXT("SScrollBox")) ? StaticCastSharedRef<SScrollBox>(Widget).ToSharedPtr() : Scroll;
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				CollectFocusMetas(Children->GetChildAt(Index), Inner, Out);
			}
		}
	}

	/** Where Wanted is laid out under Root (at RootGeometry), searching Root's subtree only; false if it is not there. */
	bool FindLaidOutGeometry(const TSharedRef<SWidget>& Root, const FGeometry& RootGeometry, const TSharedRef<SWidget>& Wanted, FGeometry& Out)
	{
		FArrangedChildren Arranged(EVisibility::Visible);
		Root->ArrangeChildren(RootGeometry, Arranged);
		for (int32 Index = 0; Index < Arranged.Num(); ++Index)
		{
			if (Arranged[Index].Widget == Wanted)
			{
				Out = Arranged[Index].Geometry;
				return true;
			}
		}
		for (int32 Index = 0; Index < Arranged.Num(); ++Index)
		{
			if (FindLaidOutGeometry(Arranged[Index].Widget, Arranged[Index].Geometry, Wanted, Out))
			{
				return true;
			}
		}
		return false;
	}

	const TCHAR* FocusPartName(int32 Part)
	{
		static const TCHAR* Names[] = { TEXT("status"), TEXT("items"), TEXT("panel"), TEXT("toolbar"), TEXT("display") };
		return Part >= 0 && Part < static_cast<int32>(UE_ARRAY_COUNT(Names)) ? Names[Part] : TEXT("?");
	}

	/** Copies the texts and trend lines of New into Old, two trees of the same structure. */
	void CopyTexts(const TSharedRef<SWidget>& Old, const TSharedRef<SWidget>& New)
	{
		const FName Type = Old->GetType();
		if (Type != New->GetType())
		{
			return;
		}
		if (Type == FName(TEXT("STextBlock")))
		{
			const TSharedRef<STextBlock> OldText = StaticCastSharedRef<STextBlock>(Old);
			const FText NewText = StaticCastSharedRef<STextBlock>(New)->GetText();
			if (!OldText->GetText().ToString().Equals(NewText.ToString(), ESearchCase::CaseSensitive))
			{
				OldText->SetText(NewText);
			}
		}
		else if (Type == FName(TEXT("SButton")))
		{
			// What keyboard navigation knows of a button follows its texts: its label, tooltip and
			// action can change while the structure stays (a fish list in a new order).
			const TSharedPtr<FAquariaHudFocusMeta> OldMeta = Old->GetMetaData<FAquariaHudFocusMeta>();
			const TSharedPtr<FAquariaHudFocusMeta> NewMeta = New->GetMetaData<FAquariaHudFocusMeta>();
			if (OldMeta && NewMeta)
			{
				*OldMeta = *NewMeta;
			}
		}
		else if (Type == FName(TEXT("SAquariaSparkline")))
		{
			const TSharedRef<SAquariaSparkline> OldLine = StaticCastSharedRef<SAquariaSparkline>(Old);
			const TArray<double>& NewValues = StaticCastSharedRef<SAquariaSparkline>(New)->GetValues();
			if (OldLine->GetValues() != NewValues)
			{
				OldLine->SetValues(NewValues);
			}
		}
		FChildren* OldChildren = Old->GetChildren();
		FChildren* NewChildren = New->GetChildren();
		if (OldChildren && NewChildren)
		{
			const int32 Count = FMath::Min(OldChildren->Num(), NewChildren->Num());
			for (int32 Index = 0; Index < Count; ++Index)
			{
				CopyTexts(OldChildren->GetChildAt(Index), NewChildren->GetChildAt(Index));
			}
		}
	}

	bool IsConcern(EAquariaWaterBand Band)
	{
		return Band == EAquariaWaterBand::Caution || Band == EAquariaWaterBand::Danger;
	}
}

FString FAquariaHudAction::GetKey() const
{
	return FString::Printf(TEXT("%d|%d|%d|%s|%s|%s|%d|%.6f|%s|%d|%s|%s|%.6f|%s|%.6f|%.6f|%d|%d|%.6f|%.6f|%s|%d|%d"), static_cast<int32>(Kind), static_cast<int32>(Panel), Speed,
		*FishId.ToString(), *FilterId.ToString(), *SlotId.ToString(), static_cast<int32>(Method), Fraction, *DefinitionId.ToString(), static_cast<int32>(Command),
		*ItemId.ToString(), *HeaterId.ToString(), SetpointC, *EquipmentId.ToString(), OnHour, OffHour, static_cast<int32>(AirMode), FeedingIndex, DeltaHours, PortionMg,
		*SpeciesFilter.GetKey(), Count, static_cast<int32>(EquipmentKind)) + TEXT("|") + TankId.ToString() + TEXT("|") + FString::FromInt(static_cast<int32>(Setting));
}

FAquariaHudAction FAquariaHudAction::MakeSetLightTimer(const FGuid& InLightId, double InOnHour, double InOffHour)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SetLightTimer;
	Action.EquipmentId = InLightId;
	Action.OnHour = InOnHour;
	Action.OffHour = InOffHour;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeToggleLight(const FGuid& InLightId, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ToggleLight;
	Action.EquipmentId = InLightId;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceLight(const FGuid& InLightId, FName InModelId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceLight;
	Action.EquipmentId = InLightId;
	Action.DefinitionId = InModelId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeSetAirPumpMode(const FGuid& InAirPumpId, EAquariaAirPumpMode InMode)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SetAirPumpMode;
	Action.EquipmentId = InAirPumpId;
	Action.AirMode = InMode;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceAirPump(const FGuid& InAirPumpId, FName InModelId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceAirPump;
	Action.EquipmentId = InAirPumpId;
	Action.DefinitionId = InModelId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeMoveFeedingTime(const FGuid& InFeederId, int32 InFeedingIndex, double InDeltaHours)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::MoveFeedingTime;
	Action.EquipmentId = InFeederId;
	Action.FeedingIndex = InFeedingIndex;
	Action.DeltaHours = InDeltaHours;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeAddFeedingTime(const FGuid& InFeederId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::AddFeedingTime;
	Action.EquipmentId = InFeederId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRemoveFeedingTime(const FGuid& InFeederId, int32 InFeedingIndex)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RemoveFeedingTime;
	Action.EquipmentId = InFeederId;
	Action.FeedingIndex = InFeedingIndex;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeSetFeederPortion(const FGuid& InFeederId, double InPortionMg)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SetFeederPortion;
	Action.EquipmentId = InFeederId;
	Action.PortionMg = InPortionMg;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeToggleFeeder(const FGuid& InFeederId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ToggleFeeder;
	Action.EquipmentId = InFeederId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRefillFeeder(const FGuid& InFeederId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RefillFeeder;
	Action.EquipmentId = InFeederId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeServiceEquipment(const FGuid& InEquipmentId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ServiceEquipment;
	Action.EquipmentId = InEquipmentId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeSelectSpecies(FName InSpeciesId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SelectSpecies;
	Action.DefinitionId = InSpeciesId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeSetSpeciesFilter(const FAquariaEncyclopediaFilter& InFilter)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SetSpeciesFilter;
	Action.SpeciesFilter = InFilter;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeBuyFish(FName InSpeciesId, int32 InCount, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::BuyFish;
	Action.DefinitionId = InSpeciesId;
	Action.Count = InCount;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRehomeFish(const FGuid& InFishId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RehomeFish;
	Action.FishId = InFishId;
	Action.bNeedsConfirmation = true;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeInstallEquipment(EAquariaEquipmentKind InKind, FName InModelId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::InstallEquipment;
	Action.EquipmentKind = InKind;
	Action.DefinitionId = InModelId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRemoveEquipment(const FGuid& InEquipmentId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RemoveEquipment;
	Action.EquipmentId = InEquipmentId;
	Action.bNeedsConfirmation = true;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeViewTank(const FGuid& InTankId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ViewTank;
	Action.TankId = InTankId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeBuyTank(FName InFormatId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::BuyTank;
	Action.DefinitionId = InFormatId;
	Action.bNeedsConfirmation = true;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeChangeSetting(EAquariaSetting InSetting, int32 InDirection)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ChangeSetting;
	Action.Setting = InSetting;
	Action.Count = InDirection;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeResetSettings()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ResetSettings;
	Action.bNeedsConfirmation = true;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeStartNewAquarium()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::StartNewAquarium;
	Action.bNeedsConfirmation = true;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeKeepDisplay()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::KeepDisplay;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRevertDisplay()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RevertDisplay;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceFeeder(const FGuid& InFeederId, FName InModelId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceFeeder;
	Action.EquipmentId = InFeederId;
	Action.DefinitionId = InModelId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceFilter(const FGuid& InFilterId, FName InModelId, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceFilter;
	Action.FilterId = InFilterId;
	Action.DefinitionId = InModelId;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeSetHeaterSetpoint(const FGuid& InHeaterId, double InSetpointC)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::SetHeaterSetpoint;
	Action.HeaterId = InHeaterId;
	Action.SetpointC = InSetpointC;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeToggleHeater(const FGuid& InHeaterId, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ToggleHeater;
	Action.HeaterId = InHeaterId;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceHeater(const FGuid& InHeaterId, FName InModelId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceHeater;
	Action.HeaterId = InHeaterId;
	Action.DefinitionId = InModelId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeTrimPlant(const FGuid& InItemId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::TrimPlant;
	Action.ItemId = InItemId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeTrimAllPlants()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::TrimAllPlants;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeScrubGlass()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ScrubGlass;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeRemoveDeadFish()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::RemoveDeadFish;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeAddBuffer()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::AddBuffer;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel InPanel)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::OpenPanel;
	Action.Panel = InPanel;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeCleanMedia(const FGuid& InFilterId, const FGuid& InSlotId, EAquariaMediaCleaning InMethod, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::CleanMedia;
	Action.FilterId = InFilterId;
	Action.SlotId = InSlotId;
	Action.Method = InMethod;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeReplaceMedia(const FGuid& InFilterId, const FGuid& InSlotId, FName InMediaId, bool bInNeedsConfirmation)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ReplaceMedia;
	Action.FilterId = InFilterId;
	Action.SlotId = InSlotId;
	Action.DefinitionId = InMediaId;
	Action.bNeedsConfirmation = bInNeedsConfirmation;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeChangeWater(double InFraction)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ChangeWater;
	Action.Fraction = InFraction;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeToggleBuild()
{
	FAquariaHudAction Action;
	Action.Kind = EKind::ToggleBuild;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakePlaceItem(FName InDefinitionId)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::PlaceItem;
	Action.DefinitionId = InDefinitionId;
	return Action;
}

FAquariaHudAction FAquariaHudAction::MakeBuildCommand(EAquariaBuildCommand InCommand)
{
	FAquariaHudAction Action;
	Action.Kind = EKind::BuildCommand;
	Action.Command = InCommand;
	return Action;
}

void SAquariaHud::Construct(const FArguments& InArgs, FAquariaHudCallbacks InCallbacks)
{
	using namespace AquariaHudStyle;
	Callbacks = MoveTemp(InCallbacks);
	Confirm.MinDelaySeconds = FMath::Max(InArgs._ConfirmDelaySeconds, 0.0);

	// Only the widgets themselves take clicks; everywhere else they reach the game (camera, fish picking).
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot
	[
		// The interface size setting scales everything (M24).
		SAssignNew(Scaler, SDPIScaler)
		.Visibility(EVisibility::SelfHitTestInvisible)
		.DPIScale(1.0f)
		[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Margin)
		[
			SAssignNew(StatusSlot, SBox).Visibility(EVisibility::SelfHitTestInvisible)
		]
		// Panels are as tall as their content, up to the space between the top and the toolbar (then they scroll).
		// The space kept clear below and above follows the toolbar's and strip's real size (M24: they
		// grow with the interface and text sizes, and the toolbar can wrap), never less than before.
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(Margin, Margin, Margin, FMath::Max(72.0f, Margin + GetToolbarHeight() + 8.0f)); }))
		[
			SAssignNew(PanelSlot, SBox).WidthOverride(PanelWidth).Visibility(EVisibility::Collapsed)
		]
		// Construction mode's items, below the status strip and above the feedback line.
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]()
		{
			const float Feedback = FeedbackSlot && FeedbackSlot->GetVisibility() != EVisibility::Collapsed ? FeedbackSlot->GetDesiredSize().Y + 8.0f : 0.0f;
			const float Hint = FocusHintSlot && FocusHintSlot->GetVisibility() != EVisibility::Collapsed ? FocusHintSlot->GetDesiredSize().Y + 6.0f : 0.0f;
			const float Status = StatusSlot && StatusSlot->GetVisibility() != EVisibility::Collapsed ? StatusSlot->GetDesiredSize().Y : 0.0f;
			return FMargin(Margin, FMath::Max(64.0f, Margin + Status + 8.0f), Margin, FMath::Max(150.0f, Margin + GetToolbarHeight() + 8.0f + Feedback + Hint));
		}))
		[
			SAssignNew(ItemsSlot, SBox).WidthOverride(ItemPanelWidth).Visibility(EVisibility::Collapsed)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(Margin)
		[
			SAssignNew(ToolbarSlot, SBox).Visibility(EVisibility::SelfHitTestInvisible)
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(Margin, Margin, Margin, FMath::Max(64.0f, Margin + GetToolbarHeight() + 8.0f)); }))
		[
			SAssignNew(FeedbackSlot, SBox).MaxDesiredWidth(FeedbackWidth).Visibility(EVisibility::Collapsed)
		]
		// Keyboard navigation's line (M25), just above the feedback line.
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([this]()
		{
			const float Feedback = FeedbackSlot && FeedbackSlot->GetVisibility() != EVisibility::Collapsed ? FeedbackSlot->GetDesiredSize().Y + 6.0f : 0.0f;
			return FMargin(Margin, Margin, Margin, FMath::Max(64.0f, Margin + GetToolbarHeight() + 8.0f) + Feedback);
		}))
		[
			SAssignNew(FocusHintSlot, SBox).MaxDesiredWidth(FeedbackWidth).Visibility(EVisibility::Collapsed)
		]
		// A display change waiting to be kept (M31), over everything: it must be answerable whatever is shown.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(Margin)
		[
			SAssignNew(DisplaySlot, SBox).MaxDesiredWidth(PanelWidth).Visibility(EVisibility::Collapsed)
		]
		]
	];
	Rebuild();
}

float SAquariaHud::GetUiScale() const
{
	return AppliedUiScale;
}

void SAquariaHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Only the width is kept: the wrap widths read it at layout, so a resized window rewraps.
	LastAllottedWidth = AllottedGeometry.GetLocalSize().X;
	if (FocusScrollFrames > 0)
	{
		// Ticked before its children, so the scroll box carries this out in the same frame.
		--FocusScrollFrames;
		const TSharedPtr<SScrollBox> Scroll = FocusedScroll.Pin();
		const TSharedPtr<SWidget> Focused = FocusedWidget.Pin();
		if (bKeyboardNavigating && Scroll && Focused)
		{
			Scroll->ScrollDescendantIntoView(Focused, /*bAnimateScroll*/ false, EDescendantScrollDestination::IntoView, 8.0f);
		}
	}
}

float SAquariaHud::GetLogicalWidth() const
{
	return LastAllottedWidth > 0.0f ? LastAllottedWidth / FMath::Max(AppliedUiScale, 0.01f) : 0.0f;
}

FVector2D SAquariaHud::GetToolbarSize() const
{
	return ToolbarSlot ? ToolbarSlot->GetDesiredSize() : FVector2D::ZeroVector;
}

FVector2D SAquariaHud::GetStatusSize() const
{
	return StatusSlot ? StatusSlot->GetDesiredSize() : FVector2D::ZeroVector;
}

FVector2D SAquariaHud::GetPanelSize() const
{
	return PanelSlot && PanelSlot->GetVisibility() != EVisibility::Collapsed ? PanelSlot->GetDesiredSize() : FVector2D::ZeroVector;
}

float SAquariaHud::GetToolbarHeight() const
{
	return ToolbarSlot && ToolbarSlot->GetVisibility() != EVisibility::Collapsed ? ToolbarSlot->GetDesiredSize().Y : 0.0f;
}

float SAquariaHud::GetToolbarWrapWidth() const
{
	// Before the first layout (and in headless tests) one line, as the bar was before M24. The bar's
	// border pads it by 8 on each side.
	const float Width = GetLogicalWidth();
	return Width > 0.0f ? FMath::Max(200.0f, Width - 2.0f * AquariaHudStyle::Margin - 16.0f) : 100000.0f;
}

float SAquariaHud::GetStripWrapWidth(float Wanted) const
{
	const float Width = GetLogicalWidth();
	if (Width <= 0.0f)
	{
		return Wanted;
	}
	// The strip wraps short of an open panel, so the panel never covers its last chips.
	float Room = Width - 2.0f * AquariaHudStyle::Margin;
	if (PanelSlot && PanelSlot->GetVisibility() != EVisibility::Collapsed)
	{
		// Its set width, not its desired size, which the layout computes after the strip's.
		Room -= PanelWidthNow + AquariaHudStyle::Margin;
	}
	return FMath::Clamp(Room, FMath::Min(Wanted, 200.0f), Wanted);
}

void SAquariaHud::SetState(const FAquariaHudState& InState)
{
	// A confirmation armed for one tank does not carry over to another (a purchase's key names no tank).
	if (InState.TankId != State.TankId)
	{
		Confirm.Reset();
	}
	State = InState;
	Rebuild();
}

void SAquariaHud::NoteKey(const FString& Key)
{
	BuildKeys += Key;
	BuildKeys += TEXT("\n");
}

bool SAquariaHud::IsMouseCapturedWithin() const
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}
	const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
	for (TSharedPtr<SWidget> Widget = User ? User->GetCursorCaptor() : nullptr; Widget; Widget = Widget->GetParentWidget())
	{
		if (Widget.Get() == this)
		{
			return true;
		}
	}
	return false;
}

SAquariaHud::EPartUpdate SAquariaHud::UpdatePart(const TSharedPtr<SBox>& Slot, const TSharedRef<SWidget>& Content, FPartSignature& InOut)
{
	FPartSignature New;
	New.Structure = BuildKeys;
	AquariaHudImpl::StructureOf(Content, New.Structure);
	New.Texts = AquariaHudImpl::Signature(Content);

	FChildren* Children = Slot->GetChildren();
	const TSharedPtr<SWidget> Shown = Children && Children->Num() > 0 ? TSharedPtr<SWidget>(Children->GetChildAt(0)) : nullptr;
	const bool bShowsPart = !InOut.Structure.IsEmpty() && Shown.IsValid() && Shown != SNullWidget::NullWidget;
	if (bShowsPart && New.Structure == InOut.Structure)
	{
		// Same widgets, new values (the clock, readings, rates): update them where they are, so
		// hover, tooltips, scrolling and a click in progress all survive the refresh.
		if (New.Texts == InOut.Texts)
		{
			return EPartUpdate::Unchanged;
		}
		AquariaHudImpl::CopyTexts(Shown.ToSharedRef(), Content);
		InOut.Texts = MoveTemp(New.Texts);
		return EPartUpdate::UpdatedInPlace;
	}
	if (bShowsPart && IsMouseCapturedWithin())
	{
		// A button is held down: replacing it now would lose the click. Try again when it is released.
		if (!DeferredRebuildTimer.IsValid())
		{
			DeferredRebuildTimer = RegisterActiveTimer(0.05f, FWidgetActiveTimerDelegate::CreateSP(this, &SAquariaHud::HandleDeferredRebuild));
		}
		return EPartUpdate::Deferred;
	}
	InOut = MoveTemp(New);
	Slot->SetContent(Content);
	++ReplacementCount;
	return EPartUpdate::Replaced;
}

EActiveTimerReturnType SAquariaHud::HandleDeferredRebuild(double InCurrentTime, float InDeltaTime)
{
	if (IsMouseCapturedWithin())
	{
		return EActiveTimerReturnType::Continue;
	}
	DeferredRebuildTimer.Reset();
	Rebuild();
	return EActiveTimerReturnType::Stop;
}

void SAquariaHud::Rebuild()
{
	if (!StatusSlot || !ToolbarSlot || !PanelSlot || !ItemsSlot || !FeedbackSlot || !DisplaySlot)
	{
		return;
	}
	// Every widget is made with the display's palette and text size (M24).
	const AquariaHudStyle::FScopedTheme Theme(State.Display);
	if (State.Display != BuiltDisplay)
	{
		// Fonts and brushes are not in the parts' signatures: build every part again.
		BuiltDisplay = State.Display;
		StatusSignature = FPartSignature();
		ToolbarSignature = FPartSignature();
		PanelSignature = FPartSignature();
		ItemsSignature = FPartSignature();
		DisplaySignature = FPartSignature();
	}
	if (Scaler)
	{
		const double UiScale = State.Display.UiScale;
		AppliedUiScale = static_cast<float>(FMath::IsFinite(UiScale) ? FMath::Clamp(UiScale, 0.5, 2.0) : 1.0);
		Scaler->SetDPIScale(AppliedUiScale);
	}
	PanelWidthNow = AquariaHudStyle::Scaled(AquariaHudStyle::PanelWidth);
	PanelSlot->SetWidthOverride(PanelWidthNow);
	ItemsSlot->SetWidthOverride(AquariaHudStyle::Scaled(AquariaHudStyle::ItemPanelWidth));
	FeedbackSlot->SetMaxDesiredWidth(AquariaHudStyle::Scaled(AquariaHudStyle::FeedbackWidth));
	DisplaySlot->SetMaxDesiredWidth(AquariaHudStyle::Scaled(AquariaHudStyle::PanelWidth));
	const EVisibility Shown = State.bHidden ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
	StatusSlot->SetVisibility(Shown);
	ToolbarSlot->SetVisibility(Shown);
	BuildKeys.Reset();
	const TSharedRef<SWidget> Status = BuildStatusStrip();
	UpdatePart(StatusSlot, Status, StatusSignature);
	BuildKeys.Reset();
	const TSharedRef<SWidget> Toolbar = State.Construction.bActive ? BuildConstructionToolbar() : BuildToolbar();
	UpdatePart(ToolbarSlot, Toolbar, ToolbarSignature);

	// In construction mode the right side shows the item in hand or selected, unless a detail panel is open.
	const bool bProperties = State.Construction.bActive && State.Panel == EAquariaHudPanel::None;
	const bool bPanel = !State.bHidden && (State.Panel != EAquariaHudPanel::None || bProperties);
	PanelSlot->SetVisibility(bPanel ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	if (bPanel)
	{
		const int32 PanelId = bProperties ? PropertiesPanelId : static_cast<int32>(State.Panel);
		const bool bSamePanel = ShownPanelId == PanelId;
		const float Offset = PanelScroll && bSamePanel ? PanelScroll->GetScrollOffset() : 0.0f;
		const TSharedPtr<SScrollBox> PreviousScroll = PanelScroll;
		BuildKeys.Reset();
		NoteKey(FString::Printf(TEXT("panel %d"), PanelId));
		const TSharedRef<SWidget> Content = BuildPanel();
		const EPartUpdate Update = UpdatePart(PanelSlot, Content, PanelSignature);
		if (Update == EPartUpdate::Replaced)
		{
			// A rebuilt panel keeps the scroll position of the one it replaces.
			if (PanelScroll && bSamePanel)
			{
				PanelScroll->SetScrollOffset(Offset);
			}
			ShownPanelId = PanelId;
		}
		else
		{
			// The widgets shown stay, and so does their scroll box.
			PanelScroll = PreviousScroll;
		}
	}
	else
	{
		PanelSlot->SetContent(SNullWidget::NullWidget);
		PanelSignature = FPartSignature();
		PanelScroll.Reset();
		ShownPanelId = INDEX_NONE;
	}

	const bool bItems = !State.bHidden && State.Construction.bActive;
	ItemsSlot->SetVisibility(bItems ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	if (bItems)
	{
		const float Offset = ItemsScroll ? ItemsScroll->GetScrollOffset() : 0.0f;
		const TSharedPtr<SScrollBox> PreviousScroll = ItemsScroll;
		BuildKeys.Reset();
		const TSharedRef<SWidget> Content = BuildItemPanel();
		if (UpdatePart(ItemsSlot, Content, ItemsSignature) == EPartUpdate::Replaced)
		{
			if (ItemsScroll && PreviousScroll)
			{
				ItemsScroll->SetScrollOffset(Offset);
			}
		}
		else
		{
			ItemsScroll = PreviousScroll;
		}
	}
	else
	{
		ItemsSlot->SetContent(SNullWidget::NullWidget);
		ItemsSignature = FPartSignature();
		ItemsScroll.Reset();
	}

	const bool bFeedback = (!State.bHidden || State.bFeedbackWhenHidden) && !State.Feedback.IsEmpty();
	FeedbackSlot->SetVisibility(bFeedback ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	FeedbackSlot->SetContent(bFeedback
		? StaticCastSharedRef<SWidget>(SNew(SBorder)
			.BorderImage(AquariaHudStyle::CardBrush())
			.OnMouseButtonDown_Static(&AquariaHudStyle::BlockClick)
			.Padding(FMargin(10.0f, 6.0f))
			[
				AquariaHudStyle::MakeText(State.Feedback, 10)
			])
		: SNullWidget::NullWidget);

	// Shown even with the interface hidden: unanswered, the display goes back by itself.
	const bool bDisplayQuestion = State.Settings.bDisplayPending;
	DisplaySlot->SetVisibility(bDisplayQuestion ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	if (bDisplayQuestion)
	{
		BuildKeys.Reset();
		const TSharedRef<SWidget> Question = BuildDisplayQuestion();
		UpdatePart(DisplaySlot, Question, DisplaySignature);
	}
	else
	{
		DisplaySlot->SetContent(SNullWidget::NullWidget);
		DisplaySignature = FPartSignature();
	}

	// Keyboard navigation (M25) stays on the same button through a rebuild, by its id.
	if (bKeyboardNavigating)
	{
		if (State.bHidden)
		{
			EndKeyboardNavigation();
		}
		else
		{
			RestoreKeyboardFocus();
		}
	}
	UpdateFocusHint();
}

TSharedRef<SWidget> SAquariaHud::BuildWearRow(const FAquariaWearView& Wear, const FGuid& EquipmentId)
{
	using namespace AquariaHudStyle;
	// The button stands out once the part has failed; it is offered only once there is wear to undo.
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Wear.Text, 9, Wear.Band == EAquariaWaterBand::Safe ? DimText : Advice)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))
		[
			BuildActionButton(Wear.ServiceLabel, Wear.ServiceTip, FAquariaHudAction::MakeServiceEquipment(EquipmentId), Wear.bFailed, Wear.bCanService && Wear.ServicePrice.bAffordable)
		];
}

TSharedRef<SWidget> SAquariaHud::BuildActionButton(const FText& Label, const FText& Tooltip, const FAquariaHudAction& Action, bool bHighlighted, bool bEnabled,
	const FText& FocusLabel)
{
	using namespace AquariaHudStyle;
	const bool bArmed = Action.bNeedsConfirmation && IsArmed(Action);
	const FText Shown = bArmed ? FText::Format(LOCTEXT("ConfirmLabel", "Confirm: {0}?"), Label) : Label;
	const FText Tip = bArmed ? FText::Format(LOCTEXT("ConfirmTooltip", "{0}\nClick again, or press Enter, to confirm."), Tooltip) : Tooltip;
	const FText Named = FocusLabel.IsEmpty() ? Shown : bArmed ? FText::Format(LOCTEXT("ConfirmLabel", "Confirm: {0}?"), FocusLabel) : FocusLabel;
	// The action, highlight, enabled state and tooltip are not texts the panel can update in place.
	NoteKey(FString::Printf(TEXT("button %s h%d a%d e%d %s"), *Action.GetKey(), bHighlighted ? 1 : 0, bArmed ? 1 : 0, bEnabled ? 1 : 0, *Tip.ToString()));
	return SNew(SButton)
		.IsFocusable(false)
		.AddMetaData(MakeFocusMeta(TEXT("button ") + Action.GetKey(), Named, Tip, Action, bEnabled))
		.IsEnabled(bEnabled)
		.ButtonStyle(&Button(bHighlighted, bArmed))
		.ToolTip(AquariaHudStyle::MakeTip(Tip))
		.OnClicked_Lambda([this, Action]()
		{
			HandleAction(Action);
			return FReply::Handled();
		})
		[
			MakeText(Shown, 10, bEnabled ? Text : DimText, bHighlighted || bArmed, false)
		];
}

bool SAquariaHud::IsArmed(const FAquariaHudAction& Action) const
{
	return Confirm.IsArmed(Action.GetKey(), FPlatformTime::Seconds());
}

void SAquariaHud::PlaySound(EAquariaSynthCue Cue) const
{
	if (Callbacks.PlaySound)
	{
		Callbacks.PlaySound(Cue);
	}
}

bool SAquariaHud::HandleAction(const FAquariaHudAction& Action)
{
	const double Now = FPlatformTime::Seconds();
	if (Action.bNeedsConfirmation)
	{
		const bool bWasArmed = Confirm.IsArmed(Action.GetKey(), Now);
		if (!Confirm.Request(Action.GetKey(), Now))
		{
			// Armed: its button now asks for confirmation; it reverts when the request times out.
			Rebuild();
			if (!ArmExpiryTimer.IsValid())
			{
				ArmExpiryTimer = RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SAquariaHud::HandleArmExpiry));
			}
			if (!bWasArmed)
			{
				// A double-click's second half leaves it armed: it is not sounded again.
				PlaySound(EAquariaSynthCue::Arm);
			}
			return false;
		}
	}
	else if (Confirm.IsAnyArmed(Now))
	{
		// Any other action cancels a pending confirmation.
		Confirm.Reset();
		Rebuild();
	}
	// Before it is carried out: what it does may show a problem, whose chime should follow the click.
	PlaySound(EAquariaSynthCue::Click);

	using EKind = FAquariaHudAction::EKind;
	switch (Action.Kind)
	{
	case EKind::OpenPanel:
		if (Callbacks.OpenPanel) { Callbacks.OpenPanel(Action.Panel); }
		break;
	case EKind::Feed:
		if (Callbacks.Feed) { Callbacks.Feed(); }
		break;
	case EKind::TogglePause:
		if (Callbacks.TogglePause) { Callbacks.TogglePause(); }
		break;
	case EKind::SetSpeed:
		if (Callbacks.SetSpeed) { Callbacks.SetSpeed(Action.Speed); }
		break;
	case EKind::HideUI:
		if (Callbacks.HideUI) { Callbacks.HideUI(); }
		break;
	case EKind::NextCameraView:
		if (Callbacks.NextCameraView) { Callbacks.NextCameraView(); }
		break;
	case EKind::ToggleCameraDrift:
		if (Callbacks.ToggleCameraDrift) { Callbacks.ToggleCameraDrift(); }
		break;
	case EKind::SelectFish:
		if (Callbacks.SelectFish) { Callbacks.SelectFish(Action.FishId); }
		break;
	case EKind::CleanMedia:
		if (Callbacks.CleanMedia) { Callbacks.CleanMedia(Action.FilterId, Action.SlotId, Action.Method); }
		break;
	case EKind::ReplaceMedia:
		if (Callbacks.ReplaceMedia) { Callbacks.ReplaceMedia(Action.FilterId, Action.SlotId, Action.DefinitionId); }
		break;
	case EKind::ChangeWater:
		if (Callbacks.ChangeWater) { Callbacks.ChangeWater(Action.Fraction); }
		break;
	case EKind::Save:
		if (Callbacks.Save) { Callbacks.Save(); }
		break;
	case EKind::Load:
		if (Callbacks.Load) { Callbacks.Load(); }
		break;
	case EKind::ToggleBuild:
		if (Callbacks.ToggleBuild) { Callbacks.ToggleBuild(); }
		break;
	case EKind::PlaceItem:
		if (Callbacks.PlaceItem) { Callbacks.PlaceItem(Action.DefinitionId); }
		break;
	case EKind::BuildCommand:
		if (Callbacks.BuildCommand) { Callbacks.BuildCommand(Action.Command); }
		break;
	case EKind::TrimPlant:
		if (Callbacks.TrimPlant) { Callbacks.TrimPlant(Action.ItemId); }
		break;
	case EKind::TrimAllPlants:
		if (Callbacks.TrimAllPlants) { Callbacks.TrimAllPlants(); }
		break;
	case EKind::ScrubGlass:
		if (Callbacks.ScrubGlass) { Callbacks.ScrubGlass(); }
		break;
	case EKind::RemoveDeadFish:
		if (Callbacks.RemoveDeadFish) { Callbacks.RemoveDeadFish(); }
		break;
	case EKind::AddBuffer:
		if (Callbacks.AddBuffer) { Callbacks.AddBuffer(); }
		break;
	case EKind::SetHeaterSetpoint:
		if (Callbacks.SetHeaterSetpoint) { Callbacks.SetHeaterSetpoint(Action.HeaterId, Action.SetpointC); }
		break;
	case EKind::ToggleHeater:
		if (Callbacks.ToggleHeater) { Callbacks.ToggleHeater(Action.HeaterId); }
		break;
	case EKind::ReplaceHeater:
		if (Callbacks.ReplaceHeater) { Callbacks.ReplaceHeater(Action.HeaterId, Action.DefinitionId); }
		break;
	case EKind::SetLightTimer:
		if (Callbacks.SetLightTimer) { Callbacks.SetLightTimer(Action.EquipmentId, Action.OnHour, Action.OffHour); }
		break;
	case EKind::ToggleLight:
		if (Callbacks.ToggleLight) { Callbacks.ToggleLight(Action.EquipmentId); }
		break;
	case EKind::ReplaceLight:
		if (Callbacks.ReplaceLight) { Callbacks.ReplaceLight(Action.EquipmentId, Action.DefinitionId); }
		break;
	case EKind::SetAirPumpMode:
		if (Callbacks.SetAirPumpMode) { Callbacks.SetAirPumpMode(Action.EquipmentId, Action.AirMode); }
		break;
	case EKind::ReplaceAirPump:
		if (Callbacks.ReplaceAirPump) { Callbacks.ReplaceAirPump(Action.EquipmentId, Action.DefinitionId); }
		break;
	case EKind::ReplaceFilter:
		if (Callbacks.ReplaceFilter) { Callbacks.ReplaceFilter(Action.FilterId, Action.DefinitionId); }
		break;
	case EKind::MoveFeedingTime:
		if (Callbacks.MoveFeedingTime) { Callbacks.MoveFeedingTime(Action.EquipmentId, Action.FeedingIndex, Action.DeltaHours); }
		break;
	case EKind::AddFeedingTime:
		if (Callbacks.AddFeedingTime) { Callbacks.AddFeedingTime(Action.EquipmentId); }
		break;
	case EKind::RemoveFeedingTime:
		if (Callbacks.RemoveFeedingTime) { Callbacks.RemoveFeedingTime(Action.EquipmentId, Action.FeedingIndex); }
		break;
	case EKind::SetFeederPortion:
		if (Callbacks.SetFeederPortion) { Callbacks.SetFeederPortion(Action.EquipmentId, Action.PortionMg); }
		break;
	case EKind::ToggleFeeder:
		if (Callbacks.ToggleFeeder) { Callbacks.ToggleFeeder(Action.EquipmentId); }
		break;
	case EKind::RefillFeeder:
		if (Callbacks.RefillFeeder) { Callbacks.RefillFeeder(Action.EquipmentId); }
		break;
	case EKind::ReplaceFeeder:
		if (Callbacks.ReplaceFeeder) { Callbacks.ReplaceFeeder(Action.EquipmentId, Action.DefinitionId); }
		break;
	case EKind::ServiceEquipment:
		if (Callbacks.ServiceEquipment) { Callbacks.ServiceEquipment(Action.EquipmentId); }
		break;
	case EKind::SelectSpecies:
		if (Callbacks.SelectSpecies) { Callbacks.SelectSpecies(Action.DefinitionId); }
		break;
	case EKind::SetSpeciesFilter:
		if (Callbacks.SetSpeciesFilter) { Callbacks.SetSpeciesFilter(Action.SpeciesFilter); }
		break;
	case EKind::BuyFish:
		if (Callbacks.BuyFish) { Callbacks.BuyFish(Action.DefinitionId, Action.Count); }
		break;
	case EKind::RehomeFish:
		if (Callbacks.RehomeFish) { Callbacks.RehomeFish(Action.FishId); }
		break;
	case EKind::InstallEquipment:
		if (Callbacks.InstallEquipment) { Callbacks.InstallEquipment(Action.EquipmentKind, Action.DefinitionId); }
		break;
	case EKind::RemoveEquipment:
		if (Callbacks.RemoveEquipment) { Callbacks.RemoveEquipment(Action.EquipmentId); }
		break;
	case EKind::ViewTank:
		if (Callbacks.ViewTank) { Callbacks.ViewTank(Action.TankId); }
		break;
	case EKind::BuyTank:
		if (Callbacks.BuyTank) { Callbacks.BuyTank(Action.DefinitionId); }
		break;
	case EKind::ChangeSetting:
		if (Callbacks.ChangeSetting) { Callbacks.ChangeSetting(Action.Setting, Action.Count); }
		break;
	case EKind::ResetSettings:
		if (Callbacks.ResetSettings) { Callbacks.ResetSettings(); }
		break;
	case EKind::KeepDisplay:
		if (Callbacks.KeepDisplay) { Callbacks.KeepDisplay(); }
		break;
	case EKind::RevertDisplay:
		if (Callbacks.RevertDisplay) { Callbacks.RevertDisplay(); }
		break;
	case EKind::StartNewAquarium:
		if (Callbacks.StartNewAquarium) { Callbacks.StartNewAquarium(); }
		break;
	case EKind::OpenGuide:
		if (Callbacks.OpenGuide) { Callbacks.OpenGuide(); }
		break;
	}
	if (Action.bNeedsConfirmation)
	{
		// The confirmed button returns to its normal label.
		Rebuild();
	}
	return true;
}

EActiveTimerReturnType SAquariaHud::HandleArmExpiry(double InCurrentTime, float InDeltaTime)
{
	if (Confirm.IsAnyArmed(FPlatformTime::Seconds()))
	{
		return EActiveTimerReturnType::Continue;
	}
	ArmExpiryTimer.Reset();
	Confirm.Reset();
	Rebuild();
	return EActiveTimerReturnType::Stop;
}

TArray<FString> SAquariaHud::CollectTexts() const
{
	TArray<FString> Texts;
	AquariaHudImpl::CollectTextsFrom(ChildSlot.GetWidget(), Texts);
	return Texts;
}

TSharedRef<SWidget> SAquariaHud::BuildStatusStrip()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	TSharedRef<SWrapBox> Strip = SNew(SWrapBox).UseAllottedSize(false)
		.PreferredSize_Lambda([this, Wanted = Scaled(880.0f)]() { return GetStripWrapWidth(Wanted); })
		.InnerSlotPadding(FVector2D(6.0f, 6.0f));

	auto AddChip = [this, &Strip](const FText& Label, EAquariaWaterBand Band, EAquariaHudPanel Panel, const FText& Tooltip)
	{
		const FLinearColor Color = BandColor(Band);
		NoteKey(FString::Printf(TEXT("chip %d h%d %s"), static_cast<int32>(Panel), State.Panel == Panel ? 1 : 0, *Tooltip.ToString()));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(FString::Printf(TEXT("chip %d"), static_cast<int32>(Panel)), Label, Tooltip,
				FAquariaHudAction::MakeOpenPanel(State.Panel == Panel ? EAquariaHudPanel::None : Panel), true))
			.ButtonStyle(&Button(State.Panel == Panel))
			.ToolTip(AquariaHudStyle::MakeTip(Tooltip))
			.OnClicked_Lambda([this, Panel]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(State.Panel == Panel ? EAquariaHudPanel::None : Panel));
				return FReply::Handled();
			})
			[
				MakeText(FText::Format(LOCTEXT("ChipFormat", "{0}  {1}"), BandSymbol(Band), Label), 10, Color, true, false)
			]
		];
	};

	// The aquarium in view (M23), once the room offers a choice: information, so no band.
	if (!State.Room.Chip.IsEmpty())
	{
		const bool bOpen = State.Panel == EAquariaHudPanel::Tanks;
		NoteKey(FString::Printf(TEXT("tanks h%d %s"), bOpen ? 1 : 0, *State.Room.ChipTooltip.ToString()));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("chip tanks"), State.Room.Chip, State.Room.ChipTooltip,
				FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Tanks), true))
			.ButtonStyle(&Button(bOpen))
			.ToolTip(AquariaHudStyle::MakeTip(State.Room.ChipTooltip))
			.OnClicked_Lambda([this, bOpen]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Tanks));
				return FReply::Handled();
			})
			[
				MakeText(State.Room.Chip, 10, Text, true, false)
			]
		];
	}

	if (!State.bHasTank)
	{
		Strip->AddSlot()
		[
			SNew(SBorder).BorderImage(CardBrush()).OnMouseButtonDown_Static(&BlockClick).Padding(FMargin(10.0f, 5.0f))
			[
				MakeText(LOCTEXT("NoTankChip", "No aquarium in view"), 10, DimText, true, false)
			]
		];
	}
	else
	{
		AddChip(FText::Format(LOCTEXT("WaterChip", "Water: {0}"), BandLabel(State.Water.Overall)), State.Water.Overall, EAquariaHudPanel::Water, State.Water.Summary);
		AddChip(FText::Format(LOCTEXT("FilterChip", "Filter: {0}"), BandLabel(State.Filtration.Band)), State.Filtration.Band, EAquariaHudPanel::Filtration,
			State.Filtration.Filters.Num() > 0 ? State.Filtration.Filters[0].Status : State.Filtration.Empty);

		const FAquariaFishSummaryView& Fish = State.FishSummary;
		AddChip(Fish.ChipLabel, Fish.Band, EAquariaHudPanel::Fish, Fish.Dead > 0 ? Fish.DeadAdvice
			: LOCTEXT("FishChipTooltip", "Open the fish list. Click a fish in the tank to inspect it."));
		if (!State.Plants.Plants.IsEmpty())
		{
			AddChip(FText::Format(LOCTEXT("PlantsChip", "Plants {0}"), FText::AsNumber(State.Plants.Plants.Num())), State.Plants.Band, EAquariaHudPanel::Plants, State.Plants.Summary);
		}
		// Algae are appearance: their chip shows only while they need attention.
		if (AquariaHudImpl::IsConcern(State.Algae.Band))
		{
			AddChip(LOCTEXT("AlgaeChip", "Algae"), State.Algae.Band, EAquariaHudPanel::Algae, State.Algae.Summary);
		}
		// Equipment stays out of sight while it works: its chip shows only while it needs attention.
		if (AquariaHudImpl::IsConcern(State.Equipment.Band))
		{
			AddChip(LOCTEXT("EquipmentChip", "Equipment"), State.Equipment.Band, EAquariaHudPanel::Equipment,
				State.Equipment.Warnings.IsEmpty() ? State.Equipment.Need : State.Equipment.Warnings[0]);
		}
	}

	Strip->AddSlot()
	[
		SNew(SBorder).BorderImage(CardBrush()).OnMouseButtonDown_Static(&BlockClick).Padding(FMargin(10.0f, 5.0f))
		[
			MakeText(State.bPaused
				? FText::Format(LOCTEXT("ClockPaused", "{0} · Paused"), State.Clock)
				: FText::Format(LOCTEXT("ClockRunning", "{0} · {1}"), State.Clock, State.Speed), 10, State.bPaused ? Advice : Text, false, false)
		]
	];
	if (State.bHasTank && !State.Plants.Light.IsEmpty())
	{
		NoteKey(FString::Printf(TEXT("light %d"), State.Plants.bLightOn ? 1 : 0));
		Strip->AddSlot()
		[
			SNew(SBorder).BorderImage(CardBrush()).OnMouseButtonDown_Static(&BlockClick).Padding(FMargin(10.0f, 5.0f))
			.ToolTip(AquariaHudStyle::MakeTip(LOCTEXT("LightChipTip", "The tank light runs on a daily timer. Plants grow only while it is on.")))
			[
				MakeText(State.Plants.Light, 10, State.Plants.bLightOn ? Text : DimText, false, false)
			]
		];
	}
	// Coins and reputation (M17): information, not an alert, so no band.
	if (State.Finance.bHasEconomy)
	{
		const bool bOpen = State.Panel == EAquariaHudPanel::Finance;
		NoteKey(FString::Printf(TEXT("coins h%d %s"), bOpen ? 1 : 0, *State.Finance.ChipTooltip.ToString()));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("chip coins"), State.Finance.Chip, State.Finance.ChipTooltip,
				FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Finance), true))
			.ButtonStyle(&Button(bOpen))
			.ToolTip(AquariaHudStyle::MakeTip(State.Finance.ChipTooltip))
			.OnClicked_Lambda([this, bOpen]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Finance));
				return FReply::Handled();
			})
			[
				MakeText(State.Finance.Chip, 10, Text, true, false)
			]
		];
	}
	// The goals (M19): information too.
	if (State.Objectives.bHasObjectives && State.Objectives.TotalCount > 0)
	{
		const bool bOpen = State.Panel == EAquariaHudPanel::Goals;
		NoteKey(FString::Printf(TEXT("goals h%d %s"), bOpen ? 1 : 0, *State.Objectives.ChipTooltip.ToString()));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("chip goals"), State.Objectives.Chip, State.Objectives.ChipTooltip,
				FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Goals), true))
			.ButtonStyle(&Button(bOpen))
			.ToolTip(AquariaHudStyle::MakeTip(State.Objectives.ChipTooltip))
			.OnClicked_Lambda([this, bOpen]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Goals));
				return FReply::Handled();
			})
			[
				MakeText(State.Objectives.Chip, 10, Text, true, false)
			]
		];
	}
	// The help (M35), before the settings at the end of the top bar.
	{
		const bool bOpen = State.Panel == EAquariaHudPanel::Help;
		NoteKey(FString::Printf(TEXT("help h%d"), bOpen ? 1 : 0));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("chip help"), LOCTEXT("HelpChip", "Help"),
				LOCTEXT("HelpChipTip", "Help (F1): how to begin, the controls and the words the game uses."),
				FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Help), true))
			.ButtonStyle(&Button(bOpen))
			.ToolTip(AquariaHudStyle::MakeTip(LOCTEXT("HelpChipTip", "Help (F1): how to begin, the controls and the words the game uses.")))
			.OnClicked_Lambda([this, bOpen]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Help));
				return FReply::Handled();
			})
			[
				MakeText(LOCTEXT("HelpChip", "Help"), 10, Text, true, false)
			]
		];
	}
	// The player's settings (M24), at the end of the top bar (UI spec section 2).
	{
		const bool bOpen = State.Panel == EAquariaHudPanel::Settings;
		NoteKey(FString::Printf(TEXT("settings h%d"), bOpen ? 1 : 0));
		Strip->AddSlot()
		[
			SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("chip settings"), LOCTEXT("SettingsChip", "Settings"),
				LOCTEXT("SettingsChipTip", "Settings (O): the interface's size, text and contrast, the camera, and the messages."),
				FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Settings), true))
			.ButtonStyle(&Button(bOpen))
			.ToolTip(AquariaHudStyle::MakeTip(LOCTEXT("SettingsChipTip", "Settings (O): the interface's size, text and contrast, the camera, and the messages.")))
			.OnClicked_Lambda([this, bOpen]()
			{
				HandleAction(FAquariaHudAction::MakeOpenPanel(bOpen ? EAquariaHudPanel::None : EAquariaHudPanel::Settings));
				return FReply::Handled();
			})
			[
				MakeText(LOCTEXT("SettingsChip", "Settings"), 10, Text, true, false)
			]
		];
	}

	for (const FText& Problem : State.Problems)
	{
		Strip->AddSlot()
		[
			SNew(SBorder).BorderImage(CardBrush()).OnMouseButtonDown_Static(&BlockClick).Padding(FMargin(10.0f, 5.0f))
			[
				MakeText(FText::Format(LOCTEXT("ProblemChip", "{0}  {1}"), BandSymbol(EAquariaWaterBand::Danger), Problem), 10, BandColor(EAquariaWaterBand::Danger), false, true)
			]
		];
	}
	return SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)[Strip];
}

TSharedRef<SWidget> SAquariaHud::BuildToolbar()
{
	using namespace AquariaHudStyle;
	// A wrap box (M24): at a large interface or text size the bar breaks onto a second line rather
	// than running off the screen.
	TSharedRef<SWrapBox> Bar = SNew(SWrapBox)
		.UseAllottedSize(false)
		.PreferredSize_Lambda([this]() { return GetToolbarWrapWidth(); })
		.HAlign(HAlign_Center)
		.InnerSlotPadding(FVector2D(0.0f, 4.0f));
	auto Add = [&Bar](const TSharedRef<SWidget>& Widget, float LeftGap = 4.0f)
	{
		Bar->AddSlot().Padding(FMargin(LeftGap, 0.0f, 0.0f, 0.0f))[Widget];
	};

	Add(BuildActionButton(LOCTEXT("WaterButton", "Water"), LOCTEXT("WaterButtonTip", "Water quality: readings, trends and what to do (Tab cycles panels)."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Water ? EAquariaHudPanel::None : EAquariaHudPanel::Water), State.Panel == EAquariaHudPanel::Water), 0.0f);
	Add(BuildActionButton(LOCTEXT("FiltrationButton", "Filtration"), LOCTEXT("FiltrationButtonTip", "The filter: flow, media condition, bacteria and maintenance."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Filtration ? EAquariaHudPanel::None : EAquariaHudPanel::Filtration), State.Panel == EAquariaHudPanel::Filtration));
	Add(BuildActionButton(LOCTEXT("EquipmentButton", "Equipment"), LOCTEXT("EquipmentButtonTip", "The heater and the room: temperature setting, power and what keeping the water warm takes."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Equipment ? EAquariaHudPanel::None : EAquariaHudPanel::Equipment), State.Panel == EAquariaHudPanel::Equipment));
	Add(BuildActionButton(LOCTEXT("FishButton", "Fish"), LOCTEXT("FishButtonTip", "The fish in this tank and their needs."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Fish ? EAquariaHudPanel::None : EAquariaHudPanel::Fish), State.Panel == EAquariaHudPanel::Fish));
	Add(BuildActionButton(LOCTEXT("PlantsButton", "Plants"), LOCTEXT("PlantsButtonTip", "The plants in this tank: growth, what holds them back, and trimming."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Plants ? EAquariaHudPanel::None : EAquariaHudPanel::Plants), State.Panel == EAquariaHudPanel::Plants));
	Add(BuildActionButton(LOCTEXT("AlgaeButton", "Algae"), LOCTEXT("AlgaeButtonTip", "Algae on the glass and in the water: what feeds them, and scrubbing the glass."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Algae ? EAquariaHudPanel::None : EAquariaHudPanel::Algae), State.Panel == EAquariaHudPanel::Algae));
	Add(BuildActionButton(LOCTEXT("FinanceButton", "Finance"), LOCTEXT("FinanceButtonTip", "Coins and reputation: what each day earns, and how well the tank was kept."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Finance ? EAquariaHudPanel::None : EAquariaHudPanel::Finance), State.Panel == EAquariaHudPanel::Finance));
	Add(BuildActionButton(LOCTEXT("GoalsButton", "Goals"), LOCTEXT("GoalsButtonTip", "Goals: what to aim for, how far each has come, and their rewards."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Goals ? EAquariaHudPanel::None : EAquariaHudPanel::Goals), State.Panel == EAquariaHudPanel::Goals));
	Add(BuildActionButton(LOCTEXT("SpeciesButton", "Species"), LOCTEXT("SpeciesButtonTip", "The species encyclopedia: care facts, what unlocks each, and how each would suit this aquarium."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Species ? EAquariaHudPanel::None : EAquariaHudPanel::Species), State.Panel == EAquariaHudPanel::Species));
	Add(BuildActionButton(LOCTEXT("TanksButton", "Tanks"), LOCTEXT("TanksButtonTip", "The room's aquariums: view each (Page Up and Page Down), and buy more to set up beside them."),
		FAquariaHudAction::MakeOpenPanel(State.Panel == EAquariaHudPanel::Tanks ? EAquariaHudPanel::None : EAquariaHudPanel::Tanks), State.Panel == EAquariaHudPanel::Tanks));
	Add(BuildActionButton(LOCTEXT("BuildButton", "Build"), LOCTEXT("BuildButtonTip", "Construction mode (B): place, move, turn and size rocks, driftwood and plants."),
		FAquariaHudAction::MakeToggleBuild()), 16.0f);

	FAquariaHudAction Feed;
	Feed.Kind = FAquariaHudAction::EKind::Feed;
	Add(BuildActionButton(LOCTEXT("FeedButton", "Feed"), LOCTEXT("FeedButtonTip", "Feed the tank one portion (F). Uneaten food clouds the water and becomes ammonia."), Feed), 16.0f);

	FAquariaHudAction Pause;
	Pause.Kind = FAquariaHudAction::EKind::TogglePause;
	Add(BuildActionButton(State.bPaused ? LOCTEXT("ResumeButton", "Resume") : LOCTEXT("PauseButton", "Pause"),
		LOCTEXT("PauseButtonTip", "Pause or resume the simulation (Space or P). The camera and fish keep moving."), Pause, State.bPaused), 16.0f);
	for (int32 Index = 0; Index < State.SpeedLabels.Num(); ++Index)
	{
		FAquariaHudAction Speed;
		Speed.Kind = FAquariaHudAction::EKind::SetSpeed;
		Speed.Speed = Index;
		Add(BuildActionButton(State.SpeedLabels[Index],
			FText::Format(LOCTEXT("SpeedButtonTip", "Simulation speed {0} (key {1})."), State.SpeedLabels[Index], FText::AsNumber(Index + 1)),
			Speed, Index == State.SpeedPreset));
	}

	FAquariaHudAction Save;
	Save.Kind = FAquariaHudAction::EKind::Save;
	Add(BuildActionButton(LOCTEXT("SaveButton", "Save"), LOCTEXT("SaveButtonTip", "Save the aquarium (F5). The previous save is kept as a backup."), Save), 16.0f);
	FAquariaHudAction Load;
	Load.Kind = FAquariaHudAction::EKind::Load;
	Load.bNeedsConfirmation = true;
	Add(BuildActionButton(LOCTEXT("LoadButton", "Load"), LOCTEXT("LoadButtonTip", "Load the last save (F9). Anything since then is lost."), Load));

	FAquariaHudAction NextView;
	NextView.Kind = FAquariaHudAction::EKind::NextCameraView;
	Add(BuildActionButton(LOCTEXT("ViewButton", "View"),
		FText::Format(LOCTEXT("ViewButtonTip", "Turn the camera to the {0} view (C). The views: front, top, left side, right side; R goes back to the front."), State.NextCameraView),
		NextView), 16.0f);
	FAquariaHudAction Drift;
	Drift.Kind = FAquariaHudAction::EKind::ToggleCameraDrift;
	Add(BuildActionButton(LOCTEXT("DriftButton", "Drift"),
		State.bCameraDrifting
			? LOCTEXT("DriftOnTip", "The camera is drifting. V, this button or moving the camera stops it.")
			: LOCTEXT("DriftOffTip", "Let the camera sway slowly about the front, to show the aquarium off (V). Moving the camera stops it; with Hide UI, nothing covers the aquarium."),
		Drift, State.bCameraDrifting));
	FAquariaHudAction Hide;
	Hide.Kind = FAquariaHudAction::EKind::HideUI;
	Add(BuildActionButton(LOCTEXT("HideButton", "Hide UI"), LOCTEXT("HideButtonTip", "Hide every panel to enjoy the aquarium (H shows them again)."), Hide));
	NoteKey(TEXT("keys ") + State.ControlsHint.ToString());
	Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(8.0f, 5.0f)).ToolTip(AquariaHudStyle::MakeTip(State.ControlsHint))
		[
			MakeText(LOCTEXT("KeysChip", "Keys"), 10, DimText, false, false)
		]);

	return SNew(SBorder)
		.BorderImage(PanelBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(8.0f))
		[
			Bar
		];
}

TSharedRef<SWidget> SAquariaHud::BuildPanel()
{
	using namespace AquariaHudStyle;
	FText Title;
	TSharedRef<SWidget> Body = SNullWidget::NullWidget;
	FText CloseLabel = LOCTEXT("CloseButton", "Close");
	FText CloseTip = LOCTEXT("CloseButtonTip", "Close this panel (Tab cycles panels).");
	FAquariaHudAction CloseAction = FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel::None);
	if (State.Construction.bActive && State.Panel == EAquariaHudPanel::None)
	{
		Title = LOCTEXT("ConstructionTitle", "Construction");
		Body = BuildPropertiesPanel();
		CloseLabel = LOCTEXT("PanelDoneButton", "Done");
		CloseTip = LOCTEXT("PanelDoneTip", "Leave construction mode (B). Everything placed stays.");
		CloseAction = FAquariaHudAction::MakeToggleBuild();
	}
	else switch (State.Panel)
	{
	case EAquariaHudPanel::Water:
		Title = LOCTEXT("WaterTitle", "Water quality");
		Body = BuildWaterPanel();
		break;
	case EAquariaHudPanel::Filtration:
		Title = LOCTEXT("FiltrationTitle", "Filtration");
		Body = BuildFiltrationPanel();
		break;
	case EAquariaHudPanel::Equipment:
		Title = LOCTEXT("EquipmentTitle", "Equipment");
		Body = BuildEquipmentPanel();
		break;
	case EAquariaHudPanel::Plants:
		Title = LOCTEXT("PlantsTitle", "Plants");
		Body = BuildPlantsPanel();
		break;
	case EAquariaHudPanel::Algae:
		Title = LOCTEXT("AlgaeTitle", "Algae");
		Body = BuildAlgaePanel();
		break;
	case EAquariaHudPanel::Finance:
		Title = LOCTEXT("FinanceTitle", "Finance");
		Body = BuildFinancePanel();
		break;
	case EAquariaHudPanel::Goals:
		Title = LOCTEXT("GoalsTitle", "Goals");
		Body = BuildGoalsPanel();
		break;
	case EAquariaHudPanel::Species:
		Title = LOCTEXT("SpeciesTitle", "Species");
		Body = BuildSpeciesPanel();
		break;
	case EAquariaHudPanel::Tanks:
		Title = LOCTEXT("TanksTitle", "Tanks");
		Body = BuildTanksPanel();
		break;
	case EAquariaHudPanel::Settings:
		Title = LOCTEXT("SettingsTitle", "Settings");
		Body = BuildSettingsPanel();
		break;
	case EAquariaHudPanel::Help:
		Title = LOCTEXT("HelpTitle", "Help");
		Body = BuildHelpPanel();
		break;
	case EAquariaHudPanel::Fish:
	default:
		Title = LOCTEXT("FishTitle", "Fish");
		Body = BuildFishPanel();
		break;
	}

	TSharedPtr<SScrollBox> Scroll;
	TSharedRef<SWidget> Panel = SNew(SBorder)
		.BorderImage(PanelBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(14.0f, 12.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					MakeText(Title, 13, Text, true, false)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					BuildActionButton(CloseLabel, CloseTip, CloseAction)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				SAssignNew(Scroll, SScrollBox)
				+ SScrollBox::Slot()
				[
					Body
				]
			]
		];
	PanelScroll = Scroll;
	return Panel;
}

TSharedRef<SWidget> SAquariaHud::BuildWaterPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaWaterView& Water = State.Water;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (!Water.bHasTank)
	{
		Add(MakeText(Water.Summary, 10, DimText));
		return Box;
	}

	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(Water.Overall, BandLabel(Water.Overall))]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Water.Summary, 10)], 0.0f);
	if (!Water.NextAction.IsEmpty())
	{
		Add(MakeText(FText::Format(LOCTEXT("NextAction", "Next: {0}"), Water.NextAction), 10, Advice), 6.0f);
	}

	const FText ChangeTip = LOCTEXT("WaterChangeTip", "Replaces that share of the water with fresh, dechlorinated water at tank temperature. The old water takes the same share of ammonia, nitrite, nitrate and particles with it; the new water is rich in oxygen, brings back the source water's KH, and carries only the nitrate of its source.");
	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[BuildActionButton(LOCTEXT("Change25", "Change 25% of the water"), ChangeTip, FAquariaHudAction::MakeChangeWater(0.25))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[BuildActionButton(LOCTEXT("Change50", "Change 50%"), ChangeTip, FAquariaHudAction::MakeChangeWater(0.5))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[BuildActionButton(Water.BufferLabel, Water.BufferTip, FAquariaHudAction::MakeAddBuffer(), false, Water.BufferPrice.bAffordable)], 8.0f);

	auto AddReading = [this, &Add](const FAquariaWaterParameterView& P)
	{
		const FText Tooltip = FText::Format(LOCTEXT("ReadingTooltip", "{0}\n{1}\n{2}"), P.Help, P.Target, P.Explanation);
		NoteKey(TEXT("reading ") + Tooltip.ToString());
		Add(SNew(SBox).ToolTip(AquariaHudStyle::MakeTip(Tooltip)).Padding(FMargin(0.0f, 4.0f, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.42f).VAlign(VAlign_Center)[MakeText(P.Label, 10, Text, true, false)]
				+ SHorizontalBox::Slot().FillWidth(0.58f).VAlign(VAlign_Center)[MakeText(P.Value, 10, Text, false, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(P.Band, BandLabel(P.Band))]
			], 4.0f);
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(P.Target, 9, DimText)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SAquariaSparkline).Values(P.History).Color(Accent)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				MakeText(FText::Format(LOCTEXT("TrendFormat", "{0} {1}"), TrendSymbol(P.Trend), TrendLabel(P.Trend)), 9, DimText, false, false)
			]);
		// Readings that need attention explain themselves inline; the rest keep it in the tooltip.
		if (AquariaHudImpl::IsConcern(P.Band))
		{
			Add(MakeText(P.Explanation, 9, Text));
			if (!P.Action.IsEmpty())
			{
				Add(MakeText(P.Action, 9, Advice));
			}
		}
	};

	Add(MakeSectionTitle(LOCTEXT("ReadingsTitle", "Readings")), 4.0f);
	for (const FAquariaWaterParameterView& Parameter : Water.Parameters)
	{
		AddReading(Parameter);
	}
	Add(MakeSectionTitle(LOCTEXT("AppearanceTitle", "Appearance")), 4.0f);
	AddReading(Water.Clarity);
	Add(MakeText(Water.ClarityNote, 9, DimText), 4.0f);
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildFiltrationPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaFiltrationView& View = State.Filtration;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (View.Filters.IsEmpty())
	{
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(View.Band, BandLabel(View.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(View.Empty, 10)], 0.0f);
		return Box;
	}

	for (const FAquariaFilterView& Filter : View.Filters)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(MakeText(Filter.Title, 12, Text, true), 0.0f);
		AddToCard(MakeText(Filter.Subtitle, 9, DimText));
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(Filter.Band, BandLabel(Filter.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Filter.Status, 10)], 6.0f);
		AddToCard(MakeFact(LOCTEXT("FlowLabel", "Flow"), Filter.Flow), 6.0f);
		if (!Filter.Turnover.IsEmpty())
		{
			AddToCard(MakeFact(LOCTEXT("TurnoverLabel", "Turnover"), Filter.Turnover));
		}
		AddToCard(MakeFact(LOCTEXT("PowerLabel", "Power"), Filter.Power));
		if (!Filter.Drive.IsEmpty())
		{
			AddToCard(MakeText(Filter.Drive, 9, DimText), 4.0f);
		}
		if (!Filter.Surface.IsEmpty())
		{
			AddToCard(MakeText(Filter.Surface, 9, DimText), 4.0f);
		}
		if (Filter.Pump.bWears)
		{
			AddToCard(BuildWearRow(Filter.Pump, Filter.FilterId), 4.0f);
		}

		AddToCard(MakeSectionTitle(LOCTEXT("MediaTitle", "Media")));
		for (const FAquariaMediaView& Media : Filter.Media)
		{
			AddToCard(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[MakeText(FText::Format(LOCTEXT("MediaName", "{0}  ({1})"), Media.Name, Media.ProcessLabel), 10, Text, true)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Media.Band, BandLabel(Media.Band))], 6.0f);
			AddToCard(MakeText(Media.Condition, 9, DimText));
			if (!Media.Actions.IsEmpty() || !Media.Swaps.IsEmpty())
			{
				TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
				for (const FAquariaMediaActionView& Action : Media.Actions)
				{
					Actions->AddSlot()
					[
						BuildActionButton(Action.Label, Action.Consequence,
							FAquariaHudAction::MakeCleanMedia(Filter.FilterId, Media.SlotId, Action.Method, Action.bNeedsConfirmation), false, Action.Price.bAffordable)
					];
				}
				for (const FAquariaMediaSwapView& Swap : Media.Swaps)
				{
					Actions->AddSlot()
					[
						BuildActionButton(Swap.Label, Swap.Consequence,
							FAquariaHudAction::MakeReplaceMedia(Filter.FilterId, Media.SlotId, Swap.MediaId, Swap.bNeedsConfirmation), false, Swap.Price.bAffordable && !Swap.bLocked)
					];
				}
				AddToCard(Actions, 4.0f);
			}
		}
		AddToCard(MakeSectionTitle(LOCTEXT("MaintenanceTitle", "Maintenance")));
		AddToCard(MakeText(Filter.Maintenance, 10, Filter.Band == EAquariaWaterBand::Safe ? Text : Advice));
		if (!Filter.Swaps.IsEmpty())
		{
			// Other filter types (M14): a swap replaces every medium, so it asks for a second click.
			AddToCard(MakeSectionTitle(LOCTEXT("OtherFiltersTitle", "Other filters")));
			TSharedRef<SWrapBox> Swaps = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaFilterSwapView& Swap : Filter.Swaps)
			{
				Swaps->AddSlot()
				[
					BuildActionButton(Swap.Label, Swap.Consequence, FAquariaHudAction::MakeReplaceFilter(Filter.FilterId, Swap.ModelId, Swap.bNeedsConfirmation), false, Swap.bFits && Swap.Price.bAffordable && !Swap.bLocked)
				];
			}
			AddToCard(Swaps, 4.0f);
		}
		if (!Filter.Notes.IsEmpty())
		{
			AddToCard(MakeText(Filter.Notes, 9, DimText), 4.0f);
		}

		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 4.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("EffectsTitle", "Effect on the water")), 6.0f);
	for (const FText& Effect : View.Effects)
	{
		Add(MakeText(Effect, 9, Text), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildEquipmentPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaEquipmentView& View = State.Equipment;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (!View.bHasTank)
	{
		Add(MakeText(View.Empty, 10, DimText), 0.0f);
		return Box;
	}
	// Buying a part for a kind the tank has none of (M22), and taking one out.
	auto AddInstalls = [this, &Add](const TArray<FAquariaEquipmentSwapView>& Installs, EAquariaEquipmentKind Kind)
	{
		if (Installs.IsEmpty())
		{
			return;
		}
		TSharedRef<SWrapBox> Buttons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		for (const FAquariaEquipmentSwapView& Install : Installs)
		{
			Buttons->AddSlot()
			[
				BuildActionButton(Install.Label, Install.Consequence, FAquariaHudAction::MakeInstallEquipment(Kind, Install.ModelId), false, Install.bFits && Install.Price.bAffordable && !Install.bLocked)
			];
		}
		Add(Buttons, 4.0f);
	};
	auto MakeRemoveRow = [this](const FText& Label, const FText& Tip, const FGuid& EquipmentId) -> TSharedRef<SWidget>
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
		Row->AddSlot()[BuildActionButton(Label, Tip, FAquariaHudAction::MakeRemoveEquipment(EquipmentId))];
		return Row;
	};
	Add(MakeText(View.Room, 10), 0.0f);
	Add(MakeText(View.Water, 10), 3.0f);
	for (const FText& Warning : View.Warnings)
	{
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(EAquariaWaterBand::Caution, BandLabel(EAquariaWaterBand::Caution))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Warning, 9, Advice)], 6.0f);
	}
	if (View.Heaters.IsEmpty())
	{
		Add(MakeText(View.Empty, 10, DimText), 6.0f);
		AddInstalls(View.HeaterInstalls, EAquariaEquipmentKind::Heater);
	}

	for (const FAquariaHeaterView& Heater : View.Heaters)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(MakeText(Heater.Title, 12, Text, true), 0.0f);
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(Heater.Band, BandLabel(Heater.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Heater.Status, 10)], 6.0f);
		AddToCard(MakeFact(LOCTEXT("SetpointLabel", "Setting"), Heater.Setpoint), 6.0f);
		AddToCard(MakeFact(LOCTEXT("HeaterPowerLabel", "Power"), Heater.Power));
		if (Heater.Wear.bWears)
		{
			AddToCard(BuildWearRow(Heater.Wear, Heater.HeaterId), 4.0f);
		}

		const double Down = Heater.SetpointC - AquariaEquipmentView::SetpointStepC;
		const double Up = Heater.SetpointC + AquariaEquipmentView::SetpointStepC;
		TSharedRef<SWrapBox> Controls = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		Controls->AddSlot()
		[
			BuildActionButton(FText::Format(LOCTEXT("SetpointDown", "Turn down to {0} °C"), Compact(Down, 1)),
				LOCTEXT("SetpointDownTip", "Set the thermostat 0.5 °C lower. The water follows over some hours."),
				FAquariaHudAction::MakeSetHeaterSetpoint(Heater.HeaterId, Down), false, Heater.bCanLower)
		];
		Controls->AddSlot()
		[
			BuildActionButton(FText::Format(LOCTEXT("SetpointUp", "Turn up to {0} °C"), Compact(Up, 1)),
				LOCTEXT("SetpointUpTip", "Set the thermostat 0.5 °C higher. The water follows over some hours."),
				FAquariaHudAction::MakeSetHeaterSetpoint(Heater.HeaterId, Up), false, Heater.bCanRaise)
		];
		Controls->AddSlot()
		[
			Heater.bPowered
				? BuildActionButton(LOCTEXT("HeaterOff", "Switch off"), LOCTEXT("HeaterOffTip", "Switch the heater off: the water cools toward the room over some hours."),
					FAquariaHudAction::MakeToggleHeater(Heater.HeaterId, true))
				: BuildActionButton(LOCTEXT("HeaterOn", "Switch on"), LOCTEXT("HeaterOnTip", "Switch the heater on: it holds the water near its setting."),
					FAquariaHudAction::MakeToggleHeater(Heater.HeaterId, false), true)
		];
		AddToCard(Controls, 6.0f);

		if (!Heater.Swaps.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("OtherHeatersTitle", "Other heaters")));
			TSharedRef<SWrapBox> Swaps = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaHeaterSwapView& Swap : Heater.Swaps)
			{
				Swaps->AddSlot()
				[
					BuildActionButton(Swap.Label, Swap.Consequence, FAquariaHudAction::MakeReplaceHeater(Heater.HeaterId, Swap.ModelId), false, Swap.bFits && Swap.Price.bAffordable && !Swap.bLocked)
				];
			}
			AddToCard(Swaps, 4.0f);
		}
		AddToCard(MakeRemoveRow(LOCTEXT("RemoveHeater", "Remove the heater"), Heater.RemoveTip, Heater.HeaterId), 6.0f);
		if (!Heater.Notes.IsEmpty())
		{
			AddToCard(MakeText(Heater.Notes, 9, DimText), 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 6.0f);
	}

	if (!View.Need.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("HeatTitle", "Keeping the water warm")), 6.0f);
		Add(MakeText(View.Need, 9, Text), 3.0f);
	}

	// Lights (M13): the day they give, and per light its timer, switch and swaps.
	Add(MakeSectionTitle(LOCTEXT("LightsTitle", "Lights")), 8.0f);
	if (View.Lights.IsEmpty())
	{
		Add(MakeText(View.NoLights, 10, DimText), 3.0f);
		AddInstalls(View.LightInstalls, EAquariaEquipmentKind::Light);
	}
	else
	{
		Add(MakeText(View.LightDay, 10), 3.0f);
	}
	for (const FAquariaLightView& Light : View.Lights)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(MakeText(Light.Title, 12, Text, true), 0.0f);
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(Light.Band, BandLabel(Light.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Light.Status, 10)], 6.0f);
		AddToCard(MakeText(Light.Timer, 10), 6.0f);
		AddToCard(MakeText(Light.Brightness, 9, DimText));
		AddToCard(MakeFact(LOCTEXT("LightPowerLabel", "Power"), Light.Power));

		// One hour earlier or later for either end of the day. A step is offered only if it does
		// what its tip says: a longer or a shorter day, never one the light is not on at all (both
		// ends the same hour), and never "longer" from a day already 24 hours long.
		TSharedRef<SWrapBox> Controls = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		const double HoursNow = AquariaEquipmentView::GetTimerHours(Light.OnHour, Light.OffHour);
		auto AddTimerStep = [this, &Controls, &Light, HoursNow](const FText& Label, const FText& Tip, double OnHour, double OffHour, bool bLonger)
		{
			const double Hours = AquariaEquipmentView::GetTimerHours(OnHour, OffHour);
			const bool bEnabled = Hours > 0.0 && (bLonger ? Hours > HoursNow : Hours < HoursNow);
			Controls->AddSlot()
			[
				BuildActionButton(Label, Tip, FAquariaHudAction::MakeSetLightTimer(Light.LightId, OnHour, OffHour), false, bEnabled)
			];
		};
		const double Step = AquariaEquipmentView::TimerStepHours;
		const double OnEarlier = AquariaEquipmentView::MoveTimerHour(Light.OnHour, -Step);
		const double OnLater = AquariaEquipmentView::MoveTimerHour(Light.OnHour, Step);
		const double OffEarlier = AquariaEquipmentView::MoveTimerHour(Light.OffHour, -Step);
		const double OffLater = AquariaEquipmentView::MoveTimerHour(Light.OffHour, Step);
		AddTimerStep(FText::Format(LOCTEXT("OnEarlier", "On at {0}"), AquariaPlantView::HourText(OnEarlier)),
			LOCTEXT("OnEarlierTip", "Switch the light on an hour earlier: a longer day."), OnEarlier, Light.OffHour, true);
		AddTimerStep(FText::Format(LOCTEXT("OnLater", "On at {0}"), AquariaPlantView::HourText(OnLater)),
			LOCTEXT("OnLaterTip", "Switch the light on an hour later: a shorter day."), OnLater, Light.OffHour, false);
		AddTimerStep(FText::Format(LOCTEXT("OffEarlier", "Off at {0}"), AquariaPlantView::HourText(OffEarlier)),
			LOCTEXT("OffEarlierTip", "Switch the light off an hour earlier: a shorter day."), Light.OnHour, OffEarlier, false);
		AddTimerStep(FText::Format(LOCTEXT("OffLater", "Off at {0}"), AquariaPlantView::HourText(OffLater)),
			LOCTEXT("OffLaterTip", "Switch the light off an hour later: a longer day."), Light.OnHour, OffLater, true);
		Controls->AddSlot()
		[
			Light.bPowered
				? BuildActionButton(LOCTEXT("LightOff", "Switch off"), LOCTEXT("LightOffTip", "Switch the light off: plants stop growing until it is on again."),
					FAquariaHudAction::MakeToggleLight(Light.LightId, true))
				: BuildActionButton(LOCTEXT("LightOn", "Switch on"), LOCTEXT("LightOnTip", "Switch the light on: it lights the tank on its timer."),
					FAquariaHudAction::MakeToggleLight(Light.LightId, false), true)
		];
		AddToCard(Controls, 6.0f);

		if (!Light.Swaps.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("OtherLightsTitle", "Other lights")));
			TSharedRef<SWrapBox> Swaps = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaEquipmentSwapView& Swap : Light.Swaps)
			{
				Swaps->AddSlot()
				[
					BuildActionButton(Swap.Label, Swap.Consequence, FAquariaHudAction::MakeReplaceLight(Light.LightId, Swap.ModelId), false, Swap.bFits && Swap.Price.bAffordable && !Swap.bLocked)
				];
			}
			AddToCard(Swaps, 4.0f);
		}
		AddToCard(MakeRemoveRow(LOCTEXT("RemoveLight", "Remove the light"), Light.RemoveTip, Light.LightId), 6.0f);
		if (!Light.Notes.IsEmpty())
		{
			AddToCard(MakeText(Light.Notes, 9, DimText), 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 6.0f);
	}

	// Air pumps (M13): when they run, what they do, and swaps; or what to install (M22).
	Add(MakeSectionTitle(LOCTEXT("AirTitle", "Air")), 8.0f);
	if (View.AirPumps.IsEmpty())
	{
		Add(MakeText(View.NoAirPumps, 10, DimText), 3.0f);
		AddInstalls(View.AirPumpInstalls, EAquariaEquipmentKind::AirPump);
	}
	for (const FAquariaAirPumpView& Pump : View.AirPumps)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(MakeText(Pump.Title, 12, Text, true), 0.0f);
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(Pump.Band, BandLabel(Pump.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Pump.Status, 10)], 6.0f);
		AddToCard(MakeText(Pump.ModeText, 10), 6.0f);
		AddToCard(MakeText(Pump.Effect, 9, DimText));
		AddToCard(MakeFact(LOCTEXT("AirPowerLabel", "Power"), Pump.Power));
		if (Pump.Wear.bWears)
		{
			AddToCard(BuildWearRow(Pump.Wear, Pump.AirPumpId), 4.0f);
		}

		// The mode in use is highlighted and not offered again.
		TSharedRef<SWrapBox> Modes = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		// A pump that drives a sponge filter (M14) is the filter's flow: the tips say what each mode does to it.
		const TPair<EAquariaAirPumpMode, FText> Choices[] = {
			{ EAquariaAirPumpMode::Off, Pump.bDrivesFilter
				? LOCTEXT("AirOffTipFilter", "Switch the air pump off: the sponge filter it drives stops.")
				: LOCTEXT("AirOffTip", "Leave the air pump off.") },
			{ EAquariaAirPumpMode::LightsOff, Pump.bDrivesFilter
				? LOCTEXT("AirNightTipFilter", "Run it only while the lights are off: the sponge filter it drives stops by day.")
				: LOCTEXT("AirNightTip", "Run it while the lights are off: oxygen at night, and the CO2 left for the plants by day.") },
			{ EAquariaAirPumpMode::Always, Pump.bDrivesFilter
				? LOCTEXT("AirAlwaysTipFilter", "Run it all the time: the sponge filter it drives flows day and night.")
				: LOCTEXT("AirAlwaysTip", "Run it all the time: the most oxygen, but by day it drives out the CO2 plants use.") }
		};
		for (const TPair<EAquariaAirPumpMode, FText>& Choice : Choices)
		{
			const bool bCurrent = Choice.Key == Pump.Mode;
			Modes->AddSlot()
			[
				BuildActionButton(AquariaEquipmentView::AirPumpModeLabel(Choice.Key), Choice.Value, FAquariaHudAction::MakeSetAirPumpMode(Pump.AirPumpId, Choice.Key), bCurrent, !bCurrent)
			];
		}
		AddToCard(Modes, 6.0f);

		if (!Pump.Swaps.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("OtherAirPumpsTitle", "Other air pumps")));
			TSharedRef<SWrapBox> Swaps = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaEquipmentSwapView& Swap : Pump.Swaps)
			{
				Swaps->AddSlot()
				[
					BuildActionButton(Swap.Label, Swap.Consequence, FAquariaHudAction::MakeReplaceAirPump(Pump.AirPumpId, Swap.ModelId), false, Swap.bFits && Swap.Price.bAffordable && !Swap.bLocked)
				];
			}
			AddToCard(Swaps, 4.0f);
		}
		AddToCard(MakeRemoveRow(LOCTEXT("RemoveAirPump", "Remove the air pump"), Pump.RemoveTip, Pump.AirPumpId), 6.0f);
		if (!Pump.Notes.IsEmpty())
		{
			AddToCard(MakeText(Pump.Notes, 9, DimText), 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 6.0f);
	}

	// Automatic feeders (M15): when they feed, how much, the hopper, and swaps; or what to install (M22).
	Add(MakeSectionTitle(LOCTEXT("FeedersTitle", "Feeding")), 8.0f);
	if (View.Feeders.IsEmpty())
	{
		Add(MakeText(View.NoFeeders, 10, DimText), 3.0f);
		AddInstalls(View.FeederInstalls, EAquariaEquipmentKind::Feeder);
	}
	for (const FAquariaFeederView& Feeder : View.Feeders)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(MakeText(Feeder.Title, 12, Text, true), 0.0f);
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[MakeBadge(Feeder.Band, BandLabel(Feeder.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Feeder.Status, 10)], 6.0f);
		AddToCard(MakeText(Feeder.Schedule, 10), 6.0f);

		// Per feeding time: an hour earlier, an hour later, or not at all; each offered only if the
		// times stay far enough apart.
		const double Step = AquariaEquipmentView::FeedingStepHours;
		for (int32 Index = 0; Index < Feeder.Times.Num(); ++Index)
		{
			const FAquariaFeedingTimeView& Time = Feeder.Times[Index];
			AddToCard(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))[MakeText(Time.Time, 10, Text, true)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
				[
					BuildActionButton(FText::Format(LOCTEXT("FeedingEarlier", "To {0}"), AquariaPlantView::HourText(Time.Hour - Step)),
						LOCTEXT("FeedingEarlierTip", "Feed an hour earlier."), FAquariaHudAction::MakeMoveFeedingTime(Feeder.FeederId, Index, -Step), false, Time.bCanMoveEarlier)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
				[
					BuildActionButton(FText::Format(LOCTEXT("FeedingLater", "To {0}"), AquariaPlantView::HourText(Time.Hour + Step)),
						LOCTEXT("FeedingLaterTip", "Feed an hour later."), FAquariaHudAction::MakeMoveFeedingTime(Feeder.FeederId, Index, Step), false, Time.bCanMoveLater)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					BuildActionButton(LOCTEXT("FeedingRemove", "Remove"), LOCTEXT("FeedingRemoveTip", "Stop feeding at this time."),
						FAquariaHudAction::MakeRemoveFeedingTime(Feeder.FeederId, Index))
				], 4.0f);
		}

		TSharedRef<SWrapBox> Controls = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		Controls->AddSlot()
		[
			BuildActionButton(Feeder.bCanAddFeeding ? FText::Format(LOCTEXT("FeedingAdd", "Add {0}"), AquariaPlantView::HourText(Feeder.AddHour)) : LOCTEXT("FeedingAddNone", "Add a feeding"),
				LOCTEXT("FeedingAddTip", "Add a feeding at the free hour farthest from the others."), FAquariaHudAction::MakeAddFeedingTime(Feeder.FeederId), false, Feeder.bCanAddFeeding)
		];
		Controls->AddSlot()
		[
			Feeder.bPowered
				? BuildActionButton(LOCTEXT("FeederOff", "Switch off"), LOCTEXT("FeederOffTip", "Switch the feeder off: feed the fish by hand while it is off."),
					FAquariaHudAction::MakeToggleFeeder(Feeder.FeederId))
				: BuildActionButton(LOCTEXT("FeederOn", "Switch on"), LOCTEXT("FeederOnTip", "Switch the feeder on: it feeds at its times."),
					FAquariaHudAction::MakeToggleFeeder(Feeder.FeederId), true)
		];
		AddToCard(Controls, 6.0f);

		AddToCard(MakeText(Feeder.Portion, 10), 6.0f);
		TSharedRef<SWrapBox> Portion = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
		Portion->AddSlot()
		[
			BuildActionButton(FText::Format(LOCTEXT("PortionLower", "{0} a feeding"), AquariaEquipmentView::FoodText(Feeder.LoweredPortionMg)),
				LOCTEXT("PortionLowerTip", "Drop less food a feeding: less left over to rot."), FAquariaHudAction::MakeSetFeederPortion(Feeder.FeederId, Feeder.LoweredPortionMg), false, Feeder.bCanLowerPortion)
		];
		Portion->AddSlot()
		[
			BuildActionButton(FText::Format(LOCTEXT("PortionRaise", "{0} a feeding"), AquariaEquipmentView::FoodText(Feeder.RaisedPortionMg)),
				LOCTEXT("PortionRaiseTip", "Drop more food a feeding."), FAquariaHudAction::MakeSetFeederPortion(Feeder.FeederId, Feeder.RaisedPortionMg), false, Feeder.bCanRaisePortion)
		];
		AddToCard(Portion, 4.0f);

		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Feeder.Hopper, 10)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))
			[
				BuildActionButton(Feeder.RefillLabel, Feeder.RefillTip, FAquariaHudAction::MakeRefillFeeder(Feeder.FeederId), false, Feeder.bCanRefill && Feeder.RefillPrice.bAffordable)
			], 6.0f);
		AddToCard(MakeText(Feeder.Record, 9, DimText));
		if (Feeder.Wear.bWears)
		{
			AddToCard(BuildWearRow(Feeder.Wear, Feeder.FeederId), 4.0f);
		}

		if (!Feeder.Swaps.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("OtherFeedersTitle", "Other feeders")));
			TSharedRef<SWrapBox> Swaps = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaEquipmentSwapView& Swap : Feeder.Swaps)
			{
				Swaps->AddSlot()
				[
					BuildActionButton(Swap.Label, Swap.Consequence, FAquariaHudAction::MakeReplaceFeeder(Feeder.FeederId, Swap.ModelId), false, Swap.bFits && Swap.Price.bAffordable && !Swap.bLocked)
				];
			}
			AddToCard(Swaps, 4.0f);
		}
		AddToCard(MakeRemoveRow(LOCTEXT("RemoveFeeder", "Remove the feeder"), Feeder.RemoveTip, Feeder.FeederId), 6.0f);
		if (!Feeder.Notes.IsEmpty())
		{
			AddToCard(MakeText(Feeder.Notes, 9, DimText), 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 6.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildFishPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	const FAquariaFishSummaryView& Summary = State.FishSummary;
	if (Summary.Dead > 0)
	{
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeText(FText::Format(LOCTEXT("DeadAdviceLine", "{0}  {1}"), BandSymbol(EAquariaWaterBand::Danger), Summary.DeadAdvice), 10, BandColor(EAquariaWaterBand::Danger))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 6.0f, 0.0f, 0.0f)).HAlign(HAlign_Left)
			[
				BuildActionButton(LOCTEXT("RemoveDeadButton", "Remove dead fish"),
					LOCTEXT("RemoveDeadTip", "Net the dead fish out. A body left in the tank rots into ammonia."),
					FAquariaHudAction::MakeRemoveDeadFish(), true, Summary.bCanRemoveDead)
			]
		], 0.0f);
	}

	const FAquariaFishDetailView& Detail = State.FishDetail;
	if (Detail.bFound)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[MakeText(Detail.Name, 13, Text, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(Detail.Band, BandLabel(Detail.Band))], 0.0f);
		AddToCard(MakeText(Detail.Species, 10, DimText));
		AddToCard(MakeText(Detail.Identity, 9, DimText));
		if (!Detail.Condition.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("ConditionTitle", "Condition")));
			for (const FAquariaFishFact& Fact : Detail.Condition)
			{
				AddToCard(MakeFact(Fact.Label, Fact.Value, Fact.Band, Fact.Band != EAquariaWaterBand::Unknown));
			}
		}
		if (!Detail.Suggestions.IsEmpty())
		{
			AddToCard(MakeSectionTitle(Detail.bDead ? LOCTEXT("SuggestionsTitleDead", "What to do") : LOCTEXT("SuggestionsTitle", "What it needs")));
			for (const FText& Suggestion : Detail.Suggestions)
			{
				AddToCard(MakeText(FText::Format(LOCTEXT("Bullet", "- {0}"), Suggestion), 9, Advice));
			}
		}
		if (!Detail.Needs.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("NeedsTitle", "Needs")));
			for (const FAquariaFishFact& Fact : Detail.Needs)
			{
				AddToCard(MakeFact(Fact.Label, Fact.Value, Fact.Band, Fact.Band != EAquariaWaterBand::Unknown));
			}
		}
		AddToCard(MakeSectionTitle(LOCTEXT("ProfileTitle", "Species")));
		for (const FAquariaFishFact& Fact : Detail.Profile)
		{
			AddToCard(MakeFact(Fact.Label, Fact.Value));
		}
		if (!Detail.CareNotes.IsEmpty())
		{
			AddToCard(MakeText(Detail.CareNotes, 9, DimText), 6.0f);
		}
		AddToCard(MakeText(Detail.HealthNote, 9, DimText), 6.0f);
		if (Detail.bCanRehome)
		{
			AddToCard(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[BuildActionButton(LOCTEXT("RehomeButton", "Rehome"), Detail.RehomeTip, FAquariaHudAction::MakeRehomeFish(Detail.FishId), false, Detail.bRehomeEnabled)], 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 0.0f);
	}
	else
	{
		Add(MakeText(LOCTEXT("SelectHint", "Click a fish in the tank, or one in the list, to see its health and needs."), 10, DimText), Summary.Dead > 0 ? 6.0f : 0.0f);
	}

	Add(MakeSectionTitle(Summary.Dead > 0
		? FText::Format(LOCTEXT("ListTitleDead", "In this tank ({0}, {1} dead)"), FText::AsNumber(Summary.Living), FText::AsNumber(Summary.Dead))
		: FText::Format(LOCTEXT("ListTitle", "In this tank ({0})"), FText::AsNumber(Summary.Living))), 6.0f);
	if (State.FishList.IsEmpty())
	{
		Add(MakeText(LOCTEXT("NoFishInTank", "No fish in this tank."), 10, DimText));
	}
	for (const FAquariaFishListEntry& Entry : State.FishList)
	{
		FAquariaHudAction Select;
		Select.Kind = FAquariaHudAction::EKind::SelectFish;
		Select.FishId = Entry.FishId;
		const bool bSelected = Detail.bFound && Detail.FishId == Entry.FishId;
		NoteKey(FString::Printf(TEXT("fish %s s%d"), *Select.GetKey(), bSelected ? 1 : 0));
		Add(SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("fish ") + Entry.FishId.ToString(), Entry.Name, LOCTEXT("SelectFishTip", "Show this fish's needs."), Select, true))
			.ButtonStyle(&Button(bSelected))
			.ToolTip(AquariaHudStyle::MakeTip(LOCTEXT("SelectFishTip", "Show this fish's needs.")))
			.OnClicked_Lambda([this, Select]()
			{
				HandleAction(Select);
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Entry.Name, 10, Text, bSelected, false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(Entry.Band, Entry.Status)]
			], 3.0f);
	}

	const FAquariaFishCompatibilityView& Compatibility = State.FishCompatibility;
	if (!Compatibility.Facts.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("CompatibilityTitle", "Tank mates")), 8.0f);
		TSharedRef<SVerticalBox> CompatBox = SNew(SVerticalBox);
		CompatBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(Compatibility.Band, BandLabel(Compatibility.Band))]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Compatibility.Summary, 10)]
		];
		for (const FAquariaFishFact& Fact : Compatibility.Facts)
		{
			CompatBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeFact(Fact.Label, Fact.Value, Fact.Band, Fact.Band != EAquariaWaterBand::Unknown)];
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CompatBox], 2.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildPlantsPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaPlantsView& View = State.Plants;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (!View.bHasTank || View.Plants.IsEmpty())
	{
		Add(MakeText(View.Summary, 10, DimText), 0.0f);
		return Box;
	}

	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(View.Band, BandLabel(View.Band))]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(View.Summary, 10)], 0.0f);
	Add(MakeText(View.Light, 9, DimText), 4.0f);
	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			BuildActionButton(LOCTEXT("TrimAllButton", "Trim all"),
				LOCTEXT("TrimAllTip", "Cut every plant that has grown past most of its full size back to tidy size. The cuttings take their nitrogen out of the tank."),
				FAquariaHudAction::MakeTrimAllPlants(), false, View.bCanTrimAny)
		], 8.0f);

	Add(MakeSectionTitle(LOCTEXT("PlantListTitle", "In this tank")), 4.0f);
	for (const FAquariaPlantEntryView& Entry : View.Plants)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		CardBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Entry.Name, 10, Text, true, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeText(Entry.Size, 9, DimText, false, false)]
		];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeBadge(Entry.Band, Entry.Status)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				BuildActionButton(LOCTEXT("TrimButton", "Trim"),
					LOCTEXT("TrimTip", "Cut this plant back to tidy size. The cuttings take their nitrogen out of the tank."),
					FAquariaHudAction::MakeTrimPlant(Entry.ItemId), false, Entry.bCanTrim)
			]
		];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
		[
			MakeText(Entry.Detail, 9, AquariaHudImpl::IsConcern(Entry.Band) ? Advice : DimText)
		];
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox], 4.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("PlantEffectsTitle", "Effect on the water")), 6.0f);
	for (const FText& Effect : View.Effects)
	{
		Add(MakeText(Effect, 9, Text), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildAlgaePanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaAlgaeView& View = State.Algae;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (!View.bHasTank)
	{
		Add(MakeText(View.Summary, 10, DimText), 0.0f);
		return Box;
	}

	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(View.Band, BandLabel(View.Band))]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(View.Summary, 10)], 0.0f);
	if (!View.Advice.IsEmpty())
	{
		Add(MakeText(View.Advice, 9, Advice), 4.0f);
	}
	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			BuildActionButton(LOCTEXT("ScrubButton", "Scrub glass"),
				LOCTEXT("ScrubTip", "Scrape the algae film off the glass. It drifts in the water until the filter catches it."),
				FAquariaHudAction::MakeScrubGlass(), false, View.bCanScrub)
		], 8.0f);

	for (const FAquariaAlgaeReadingView* Reading : { &View.Glass, &View.Water, &View.Growth })
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		CardBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Reading->Label, 10, Text, true, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Reading->Band, Reading->Value)]
		];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
		[
			MakeText(Reading->Detail, 9, AquariaHudImpl::IsConcern(Reading->Band) ? Advice : DimText)
		];
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox], 4.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("AlgaeDriversTitle", "What drives them")), 4.0f);
	for (const FText& Driver : View.Drivers)
	{
		Add(MakeText(Driver, 9, Text), 3.0f);
	}
	Add(MakeSectionTitle(LOCTEXT("AlgaeNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildFinancePanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaFinanceView& View = State.Finance;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	if (!View.bHasEconomy)
	{
		Add(MakeText(View.Summary, 10, DimText), 0.0f);
		return Box;
	}

	Add(MakeText(View.Funds, 13, Text, true, false), 0.0f);
	Add(MakeFact(LOCTEXT("ReputationLabel", "Reputation"), FText::Format(LOCTEXT("ReputationFormat", "{0} ({1})"), View.ReputationWord, View.ReputationValue)), 4.0f);
	Add(MakeText(View.ReputationDetail, 9, DimText), 2.0f);

	if (!View.bHasTank)
	{
		Add(MakeText(View.Summary, 10, DimText), 8.0f);
	}
	else
	{
		Add(MakeSectionTitle(View.TodayTitle), 4.0f);
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(View.Band, View.CareValue)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(View.Summary, 10)], 0.0f);
		if (!View.Advice.IsEmpty())
		{
			Add(MakeText(View.Advice, 9, Advice), 4.0f);
		}
		for (const FAquariaFinanceFactorView* Factor : { &View.Water, &View.Fish, &View.Deaths })
		{
			TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
			CardBox->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Factor->Label, 10, Text, true, false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Factor->Band, Factor->Value)]
			];
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
			[
				MakeText(Factor->Detail, 9, DimText)
			];
			Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox], 4.0f);
		}
		Add(MakeText(View.Earned, 9, Text), 6.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("FinanceDaysTitle", "Last days")), 4.0f);
	if (View.Days.IsEmpty())
	{
		Add(MakeText(LOCTEXT("FinanceNoDays", "No day has ended yet: the first is paid at midnight."), 9, DimText), 0.0f);
	}
	for (const FAquariaFinanceDayView& Day : View.Days)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		CardBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Day.Label, 10, Text, true, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Day.Band, Day.Care)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Day.Income, 10, Text, true, false)]
		];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
		[
			MakeText(Day.Detail, 9, DimText)
		];
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))[CardBox], 3.0f);
	}

	if (!View.Transactions.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("FinanceTransactionsTitle", "Coins in and out")), 6.0f);
		for (const FAquariaFinanceTransactionView& Transaction : View.Transactions)
		{
			Add(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))[SNew(SBox).WidthOverride(Scaled(92.0f))[MakeText(Transaction.When, 9, DimText, false, false)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[MakeText(Transaction.Label, 9)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Transaction.Amount, 9, Text, true, false)], 2.0f);
		}
	}

	Add(MakeSectionTitle(LOCTEXT("FinanceNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildGoalsPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaObjectivesView& View = State.Objectives;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	Add(MakeText(View.Summary, 11, Text, true), 0.0f);
	if (!View.bHasObjectives)
	{
		return Box;
	}

	// A goal's card: its name and reward, what it asks, then what its status adds.
	auto GoalCard = [](const FAquariaObjectiveView& Goal, const TSharedRef<SVerticalBox>& Extra)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		CardBox->AddSlot().AutoHeight()[MakeText(Goal.Name, 10, Text, true)];
		if (!Goal.Description.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Goal.Description, 9)];
		}
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[Extra];
		return SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox];
	};

	if (!View.Open.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("GoalsOpenTitle", "Open")), 4.0f);
	}
	for (const FAquariaObjectiveView& Goal : View.Open)
	{
		TSharedRef<SVerticalBox> Extra = SNew(SVerticalBox);
		for (const FAquariaObjectiveConditionView& Condition : Goal.Conditions)
		{
			Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Condition.Label, 9, DimText)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Condition.Band, Condition.Value)]
			];
		}
		if (!Goal.Progress.IsEmpty())
		{
			// The bar's fill is structure, not text: noting it in whole percent rebuilds the panel
			// when the bar moves, which an in-place text update would not redraw.
			const int32 DonePercent = FMath::IsFinite(Goal.ProgressFraction) ? FMath::Clamp(FMath::FloorToInt32(Goal.ProgressFraction * 100.0), 0, 100) : 0;
			NoteKey(FString::Printf(TEXT("goal bar %s %d"), *Goal.ObjectiveId.ToString(), DonePercent));
			const float Done = DonePercent / 100.0f;
			Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 5.0f, 0.0f, 0.0f))
			[
				SNew(SBox).HeightOverride(4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(Done)[SNew(SBorder).BorderImage(BadgeBrush()).BorderBackgroundColor(Accent)]
					+ SHorizontalBox::Slot().FillWidth(1.0f - Done)[SNew(SBorder).BorderImage(BadgeBrush()).BorderBackgroundColor(FLinearColor(DimText.R, DimText.G, DimText.B, 0.25f))]
				]
			];
			Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Goal.Progress, 9, Goal.bMetNow ? Text : DimText)];
		}
		if (!Goal.Hint.IsEmpty())
		{
			Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Goal.Hint, 9, Advice)];
		}
		Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Goal.Reward, 9, Accent)];
		Add(GoalCard(Goal, Extra), 4.0f);
	}

	if (!View.Locked.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("GoalsLockedTitle", "Later")), 6.0f);
	}
	for (const FAquariaObjectiveView& Goal : View.Locked)
	{
		TSharedRef<SVerticalBox> Extra = SNew(SVerticalBox);
		Extra->AddSlot().AutoHeight()[MakeText(Goal.LockedBy, 9, DimText)];
		Extra->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Goal.Reward, 9, DimText)];
		Add(GoalCard(Goal, Extra), 4.0f);
	}

	if (!View.Completed.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("GoalsDoneTitle", "Done")), 6.0f);
	}
	for (const FAquariaObjectiveView& Goal : View.Completed)
	{
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeBadge(EAquariaWaterBand::Safe, LOCTEXT("GoalDoneBadge", "Done"))]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))[MakeText(Goal.Name, 10, Text, true)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Goal.CompletedDetail, 9, DimText)]
			], 3.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("GoalsNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildSpeciesPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaEncyclopediaView& View = State.Encyclopedia;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	Add(MakeText(View.Summary, 11, Text, true), 0.0f);
	if (!View.bHasSpecies)
	{
		return Box;
	}

	// The filters: each button steps its part on (care level, temperament, zone, size) or toggles it.
	const FAquariaEncyclopediaFilter& Filter = View.Filter;
	TSharedRef<SWrapBox> Filters = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
	auto AddFilter = [this, &Filters](const FText& Label, const FText& Tip, const FAquariaEncyclopediaFilter& Next, bool bOn)
	{
		Filters->AddSlot()[BuildActionButton(Label, Tip, FAquariaHudAction::MakeSetSpeciesFilter(Next), bOn)];
	};
	AddFilter(View.DifficultyLabel, LOCTEXT("SpeciesCareFilterTip", "List only one care level (click to step through them)."), Filter.NextDifficulty(), Filter.Difficulty.IsSet());
	AddFilter(View.TemperamentLabel, LOCTEXT("SpeciesTemperamentFilterTip", "List only one temperament (click to step through them)."), Filter.NextTemperament(), Filter.Temperament.IsSet());
	AddFilter(View.ZoneLabel, LOCTEXT("SpeciesZoneFilterTip", "List only fish that swim near the bottom, in the middle or near the top."), Filter.NextZone(), Filter.Zone != EAquariaSwimZoneFilter::Any);
	AddFilter(View.SizeLabel, LOCTEXT("SpeciesSizeFilterTip", "List only fish of one adult size."), Filter.NextSize(), Filter.Size != EAquariaSpeciesSizeFilter::Any);
	{
		FAquariaEncyclopediaFilter Next = Filter;
		Next.bSuitsTankOnly = !Filter.bSuitsTankOnly;
		AddFilter(LOCTEXT("SpeciesSuitsFilter", "Suits this tank"), LOCTEXT("SpeciesSuitsFilterTip", "List only species this aquarium could keep now."), Next, Filter.bSuitsTankOnly);
	}
	{
		FAquariaEncyclopediaFilter Next = Filter;
		Next.bUnlockedOnly = !Filter.bUnlockedOnly;
		AddFilter(LOCTEXT("SpeciesUnlockedFilter", "Unlocked only"), LOCTEXT("SpeciesUnlockedFilterTip", "List only species you have unlocked."), Next, Filter.bUnlockedOnly);
	}
	if (!Filter.IsEmpty())
	{
		AddFilter(LOCTEXT("SpeciesClearFilters", "Show all"), LOCTEXT("SpeciesClearFiltersTip", "Clear every filter."), FAquariaEncyclopediaFilter(), false);
	}
	Add(Filters, 6.0f);
	if (!View.Shown.IsEmpty())
	{
		Add(MakeText(View.Shown, 9, DimText), 4.0f);
	}
	if (!View.Empty.IsEmpty())
	{
		Add(MakeText(View.Empty, 10, DimText), 6.0f);
	}

	for (const FAquariaSpeciesEntryView& Entry : View.Entries)
	{
		const FAquariaHudAction Select = FAquariaHudAction::MakeSelectSpecies(Entry.SpeciesId);
		NoteKey(FString::Printf(TEXT("species %s s%d l%d"), *Select.GetKey(), Entry.bSelected ? 1 : 0, Entry.bUnlocked ? 0 : 1));
		TSharedRef<SHorizontalBox> Badges = SNew(SHorizontalBox);
		if (!Entry.bUnlocked)
		{
			Badges->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(EAquariaWaterBand::Unknown, LOCTEXT("SpeciesLockedBadge", "Locked"))];
		}
		if (!Entry.FitLabel.IsEmpty())
		{
			Badges->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(Entry.Fit, Entry.FitLabel)];
		}
		TSharedRef<SVerticalBox> Row = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Entry.CommonName, 10, Entry.bUnlocked ? Text : DimText, Entry.bSelected, false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badges]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Entry.Summary, 9, DimText)];
		if (!Entry.bUnlocked && !Entry.LockedReason.IsEmpty())
		{
			Row->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Entry.LockedReason, 9, Advice)];
		}
		Add(SNew(SButton)
			.IsFocusable(false)
			.AddMetaData(MakeFocusMeta(TEXT("species ") + Select.DefinitionId.ToString(), Entry.CommonName,
				Entry.bSelected ? LOCTEXT("SpeciesHideTip", "Hide this species' facts.") : LOCTEXT("SpeciesShowTip", "Show this species' care facts and how it would suit this aquarium."),
				Select, true))
			.ButtonStyle(&Button(Entry.bSelected))
			.ToolTip(AquariaHudStyle::MakeTip(Entry.bSelected ? LOCTEXT("SpeciesHideTip", "Hide this species' facts.") : LOCTEXT("SpeciesShowTip", "Show this species' care facts and how it would suit this aquarium.")))
			.OnClicked_Lambda([this, Select]()
			{
				HandleAction(Select);
				return FReply::Handled();
			})
			[
				Row
			], 3.0f);

		if (!Entry.bSelected)
		{
			continue;
		}
		// The species picked: who it is, how it would suit this aquarium, and its care.
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		if (!Entry.ScientificName.IsEmpty())
		{
			AddToCard(MakeText(Entry.ScientificName, 9, DimText), 0.0f);
		}
		if (Entry.InTank > 0)
		{
			AddToCard(MakeText(FText::Format(LOCTEXT("SpeciesInTank", "{0} living in this aquarium."), FText::AsNumber(Entry.InTank)), 9));
		}
		if (!Entry.bUnlocked && !Entry.Requirement.IsEmpty())
		{
			AddToCard(MakeFact(LOCTEXT("SpeciesUnlockLabel", "Unlocks with"), Entry.Requirement));
		}
		AddToCard(MakeSectionTitle(LOCTEXT("SpeciesFitTitle", "In this aquarium")));
		AddToCard(MakeText(Entry.FitSummary, 10, Entry.FitLabel.IsEmpty() ? DimText : BandColor(Entry.Fit)));
		for (const FAquariaFishFact& Fact : Entry.FitFacts)
		{
			AddToCard(MakeFact(Fact.Label, Fact.Value, Fact.Band, Fact.Band != EAquariaWaterBand::Unknown));
		}
		if (!Entry.Buys.IsEmpty())
		{
			// Buying (M21): one fish, or the rest of its group; each says what it costs and does.
			AddToCard(MakeSectionTitle(LOCTEXT("SpeciesBuyTitle", "Buy")));
			AddToCard(MakeText(Entry.PriceLine, 9, DimText));
			TSharedRef<SWrapBox> Buys = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			for (const FAquariaSpeciesBuyView& Buy : Entry.Buys)
			{
				Buys->AddSlot()[BuildActionButton(Buy.Label, Buy.Tooltip, FAquariaHudAction::MakeBuyFish(Entry.SpeciesId, Buy.Count, Buy.bNeedsConfirmation), false, Buy.bEnabled)];
			}
			AddToCard(Buys, 4.0f);
		}
		AddToCard(MakeSectionTitle(LOCTEXT("SpeciesCareTitle", "Care")));
		for (const FAquariaFishFact& Fact : Entry.Facts)
		{
			AddToCard(MakeFact(Fact.Label, Fact.Value));
		}
		if (!Entry.Habitat.IsEmpty())
		{
			AddToCard(MakeSectionTitle(LOCTEXT("SpeciesHabitatTitle", "In the wild")));
			AddToCard(MakeText(Entry.Habitat, 9, DimText));
		}
		if (!Entry.CareNotes.IsEmpty())
		{
			AddToCard(MakeText(Entry.CareNotes, 9, DimText), 6.0f);
		}
		if (Entry.bPlaceholder)
		{
			AddToCard(MakeText(LOCTEXT("SpeciesPlaceholder", "Placeholder values, still to be checked against husbandry sources."), 9, Advice), 6.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 2.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("SpeciesNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildTanksPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaRoomView& View = State.Room;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	Add(MakeText(View.Summary, 10, View.bHasRoom ? Text : DimText), 0.0f);
	if (!View.bHasRoom)
	{
		return Box;
	}

	Add(MakeSectionTitle(LOCTEXT("TanksRoomTitle", "In the room")), 4.0f);
	for (const FAquariaRoomTankView& Tank : View.Tanks)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Tank.Name, 10, Text, true, false)];
		if (Tank.bViewed)
		{
			Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				MakeText(LOCTEXT("TankInView", "In view"), 9, Accent, true, false)
			];
		}
		else
		{
			Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				BuildActionButton(LOCTEXT("ViewTankButton", "View"), FText::Format(LOCTEXT("ViewTankTip", "Turn the camera to the {0}; the panels then show it."), Tank.Name),
					FAquariaHudAction::MakeViewTank(Tank.TankId))
			];
		}
		CardBox->AddSlot().AutoHeight()[Header];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Tank.Size, 9, DimText, false, false)];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Tank.Contents, 9)];
		if (!Tank.Cycling.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Tank.Cycling, 9, Advice)];
		}
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Tank.Place, 9, DimText)];
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox], 4.0f);
	}

	if (!View.Formats.IsEmpty())
	{
		Add(MakeSectionTitle(LOCTEXT("TanksShopTitle", "Buy an aquarium")), 6.0f);
	}
	for (const FAquariaRoomFormatView& Format : View.Formats)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		CardBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(Format.Name, 10, Format.bCanBuy ? Text : DimText, true, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				BuildActionButton(Format.BuyLabel, Format.BuyTooltip, FAquariaHudAction::MakeBuyTank(Format.FormatId), false, Format.bCanBuy)
			]
		];
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))[MakeText(Format.Size, 9, DimText, false, false)];
		if (!Format.Reason.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Format.Reason, 9, Advice)];
		}
		CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Format.Description, 9)];
		if (!Format.Filter.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Format.Filter, 9, DimText)];
		}
		if (!Format.CareNotes.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))[MakeText(Format.CareNotes, 9, DimText)];
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 8.0f))[CardBox], 4.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("TanksNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildDisplayQuestion()
{
	using namespace AquariaHudStyle;
	const FAquariaSettingsView& View = State.Settings;
	return SNew(SBorder)
		.BorderImage(CardBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(12.0f, 10.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[MakeText(View.DisplayQuestion, 10, Advice, false, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth()[BuildActionButton(LOCTEXT("KeepDisplay", "Keep"), View.KeepTooltip, FAquariaHudAction::MakeKeepDisplay(), true, true)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
				[
					BuildActionButton(LOCTEXT("RevertDisplay", "Go back"), View.RevertTooltip, FAquariaHudAction::MakeRevertDisplay(), false, true)
				]
			]
		];
}

TSharedRef<SWidget> SAquariaHud::BuildHelpPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaHelpView& View = State.Help;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};
	if (!View.bAvailable)
	{
		Add(MakeText(LOCTEXT("HelpUnavailable", "The help is not available here."), 9, DimText), 0.0f);
		return Box;
	}

	for (const FAquariaHelpSection& Section : View.Sections)
	{
		Add(MakeSectionTitle(Section.Title), 4.0f);
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		if (!Section.Intro.IsEmpty())
		{
			CardBox->AddSlot().AutoHeight()[MakeText(Section.Intro, 9, DimText)];
		}
		// A step's number takes a narrow column; keys and words a wider one, wrapped.
		bool bShortLabels = true;
		for (const FAquariaHelpRow& Row : Section.Rows)
		{
			bShortLabels &= Row.Label.ToString().Len() <= 3;
		}
		const float LabelWidth = Scaled(bShortLabels ? 18.0f : 128.0f);
		for (int32 Index = 0; Index < Section.Rows.Num(); ++Index)
		{
			const FAquariaHelpRow& Row = Section.Rows[Index];
			const float Top = Index == 0 && Section.Intro.IsEmpty() ? 0.0f : 4.0f;
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
				[
					SNew(SBox).WidthOverride(LabelWidth)[MakeText(Row.Label, 9, Text, true)]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					MakeText(Row.Text, 9)
				]
			];
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))[CardBox], 2.0f);
	}

	// The player guide says more; it opens in the player's own text editor.
	FAquariaHudAction OpenGuide;
	OpenGuide.Kind = FAquariaHudAction::EKind::OpenGuide;
	Add(MakeSectionTitle(LOCTEXT("GuideTitle", "The player guide")), 4.0f);
	Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[MakeText(View.GuideNote, 9, DimText)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 6.0f, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					BuildActionButton(LOCTEXT("GuideOpen", "Open the guide"), View.GuideTooltip, OpenGuide, false, !View.GuidePath.IsEmpty())
				]
			]
		], 2.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 4.0f);
	}
	if (!View.Version.IsEmpty())
	{
		Add(MakeText(View.Version, 9, DimText), 8.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildSettingsPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaSettingsView& View = State.Settings;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	// A display change waiting to be kept is asked in the middle of the screen (BuildDisplayQuestion).
	for (const FText& Problem : View.Problems)
	{
		Add(MakeText(Problem, 9, Advice), 2.0f);
	}
	// The aquarium's saving (M34), first: it matters more than any setting.
	const FAquariaProgressView& Progress = State.Progress;
	if (Progress.bAvailable)
	{
		Add(MakeSectionTitle(LOCTEXT("ProgressTitle", "Your aquarium")), 4.0f);
		TSharedRef<SVerticalBox> ProgressBox = SNew(SVerticalBox);
		auto AddLine = [&ProgressBox](const TSharedRef<SWidget>& Widget, float Top = 3.0f)
		{
			ProgressBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		FAquariaHudAction SaveNow;
		SaveNow.Kind = FAquariaHudAction::EKind::Save;
		AddLine(MakeText(Progress.Summary, 10), 0.0f);
		AddLine(MakeText(Progress.LastSaved, 9, DimText));
		if (!Progress.Problem.IsEmpty())
		{
			AddLine(MakeText(Progress.Problem, 9, Advice));
		}
		if (!Progress.Folder.IsEmpty())
		{
			AddLine(MakeText(Progress.Folder, 9, DimText));
		}
		AddLine(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				BuildActionButton(LOCTEXT("ProgressSave", "Save now"), Progress.SaveTooltip, SaveNow)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				BuildActionButton(LOCTEXT("ProgressNew", "Start a new aquarium"), Progress.StartNewTooltip, FAquariaHudAction::MakeStartNewAquarium(), false, Progress.bCanStartNew)
			], 6.0f);
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))[ProgressBox], 2.0f);
	}
	for (const FAquariaSettingsSectionView& Section : View.Sections)
	{
		Add(MakeSectionTitle(Section.Title), 4.0f);
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		for (const FAquariaSettingRowView& Row : Section.Rows)
		{
			// Keyboard navigation's name for the row's buttons: "+" alone says nothing (M25).
			const FText RowName = FText::Format(LOCTEXT("SettingFocusName", "{0}: {1}"), Row.Label, Row.Value);
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					// What it changes is shown under it, not only in a tooltip (M24).
					SNew(SVerticalBox).ToolTip(AquariaHudStyle::MakeTip(Row.Tooltip))
					+ SVerticalBox::Slot().AutoHeight()[MakeText(Row.Label, 10, Text, false, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 1.0f, 0.0f, 0.0f))[MakeText(Row.Tooltip, 9, DimText)]
				];
			if (Row.bSwitch)
			{
				// One button that shows the state and flips it; highlighted while on.
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
				[
					BuildActionButton(Row.Value, Row.Tooltip, FAquariaHudAction::MakeChangeSetting(Row.Setting, 1), Row.bOn, true, RowName)
				];
			}
			else
			{
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
				[
					BuildActionButton(LOCTEXT("SettingDown", "-"), FText::Format(LOCTEXT("SettingDownTip", "Less: {0}"), Row.Tooltip),
						FAquariaHudAction::MakeChangeSetting(Row.Setting, -1), false, Row.bCanDecrease, RowName)
				];
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 6.0f, 0.0f))
				[
					SNew(SBox).MinDesiredWidth(Scaled(52.0f)).HAlign(HAlign_Center)[MakeText(Row.Value, 10, Text, true, false)]
				];
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					BuildActionButton(LOCTEXT("SettingUp", "+"), FText::Format(LOCTEXT("SettingUpTip", "More: {0}"), Row.Tooltip),
						FAquariaHudAction::MakeChangeSetting(Row.Setting, 1), false, Row.bCanIncrease, RowName)
				];
			}
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f))[Line];
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f, 6.0f))[CardBox], 2.0f);
	}
	Add(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			BuildActionButton(LOCTEXT("ResetSettings", "Reset to defaults"), View.ResetTooltip, FAquariaHudAction::MakeResetSettings(), false, View.bCanReset)
		], 8.0f);
	Add(MakeSectionTitle(LOCTEXT("SettingsNotesTitle", "Good to know")), 6.0f);
	for (const FText& Note : View.Notes)
	{
		Add(MakeText(Note, 9, DimText), 3.0f);
	}
	return Box;
}

TSharedRef<SWidget> SAquariaHud::BuildConstructionToolbar()
{
	using namespace AquariaHudStyle;
	const FAquariaConstructionView& View = State.Construction;
	// A wrap box (M24): at a large interface or text size the bar breaks onto a second line rather
	// than running off the screen.
	TSharedRef<SWrapBox> Bar = SNew(SWrapBox)
		.UseAllottedSize(false)
		.PreferredSize_Lambda([this]() { return GetToolbarWrapWidth(); })
		.HAlign(HAlign_Center)
		.InnerSlotPadding(FVector2D(0.0f, 4.0f));
	auto Add = [&Bar](const TSharedRef<SWidget>& Widget, float LeftGap = 4.0f)
	{
		Bar->AddSlot().Padding(FMargin(LeftGap, 0.0f, 0.0f, 0.0f))[Widget];
	};
	auto Command = [](EAquariaBuildCommand Which) { return FAquariaHudAction::MakeBuildCommand(Which); };

	Add(BuildActionButton(LOCTEXT("DoneButton", "Done"), LOCTEXT("DoneButtonTip", "Leave construction mode (B). Everything placed stays."), FAquariaHudAction::MakeToggleBuild(), true), 0.0f);
	Add(BuildActionButton(LOCTEXT("UndoButton", "Undo"), LOCTEXT("UndoButtonTip", "Take back the last aquascape change (Ctrl+Z)."),
		Command(EAquariaBuildCommand::Undo), false, View.bCanUndo), 16.0f);
	Add(BuildActionButton(LOCTEXT("RedoButton", "Redo"), LOCTEXT("RedoButtonTip", "Make the change taken back again (Ctrl+Y)."),
		Command(EAquariaBuildCommand::Redo), false, View.bCanRedo));
	Add(BuildActionButton(LOCTEXT("TurnLeftButton", "Turn left"), LOCTEXT("TurnLeftTip", "Turn the item anticlockwise, seen from above ([ or ,)."),
		Command(EAquariaBuildCommand::TurnLeft), false, View.bCanAdjust), 16.0f);
	Add(BuildActionButton(LOCTEXT("TurnRightButton", "Turn right"), LOCTEXT("TurnRightTip", "Turn the item clockwise, seen from above (] or .)."),
		Command(EAquariaBuildCommand::TurnRight), false, View.bCanAdjust));
	Add(BuildActionButton(LOCTEXT("SmallerButton", "Smaller"), LOCTEXT("SmallerTip", "Make the item smaller (-)."),
		Command(EAquariaBuildCommand::Smaller), false, View.bCanAdjust));
	Add(BuildActionButton(LOCTEXT("LargerButton", "Larger"), LOCTEXT("LargerTip", "Make the item larger (=)."),
		Command(EAquariaBuildCommand::Larger), false, View.bCanAdjust));
	Add(BuildActionButton(LOCTEXT("MoveButton", "Move"), LOCTEXT("MoveTip", "Pick up the selected item and put it somewhere else (M)."),
		Command(EAquariaBuildCommand::Move), false, View.bCanMove), 16.0f);
	Add(BuildActionButton(LOCTEXT("DeleteButton", "Remove"), LOCTEXT("DeleteTip", "Take the selected item out of the tank (Delete). Undo brings it back."),
		Command(EAquariaBuildCommand::Delete), false, View.bCanDelete));
	Add(BuildActionButton(View.bSnap ? LOCTEXT("SnapOnButton", "Snap: on") : LOCTEXT("SnapOffButton", "Snap: off"),
		FText::Format(LOCTEXT("SnapTip", "Snapping (G). Now: {0}."), View.SnapDetail), Command(EAquariaBuildCommand::ToggleSnap), View.bSnap), 16.0f);
	FAquariaHudAction NextView;
	NextView.Kind = FAquariaHudAction::EKind::NextCameraView;
	Add(BuildActionButton(LOCTEXT("BuildViewButton", "View"),
		FText::Format(LOCTEXT("BuildViewButtonTip", "Turn the camera to the {0} view (C), to see where things stand: from the top for the layout, from a side for how far back. R goes back to the front."), State.NextCameraView),
		NextView), 16.0f);
	Add(BuildActionButton(LOCTEXT("CancelButton", "Cancel"), LOCTEXT("CancelTip", "Esc: puts away the item in hand; with nothing in hand, clears the selection; then leaves construction mode."),
		Command(EAquariaBuildCommand::Cancel)));
	NoteKey(TEXT("keys ") + View.KeysHint.ToString());
	Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(8.0f, 5.0f)).ToolTip(AquariaHudStyle::MakeTip(View.KeysHint))
		[
			MakeText(LOCTEXT("KeysChip", "Keys"), 10, DimText, false, false)
		], 16.0f);

	return SNew(SBorder)
		.BorderImage(PanelBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(8.0f))
		[
			Bar
		];
}

TSharedRef<SWidget> SAquariaHud::BuildItemPanel()
{
	using namespace AquariaHudStyle;
	const FAquariaConstructionView& View = State.Construction;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const FAquariaScapeCategoryView& Group : View.Categories)
	{
		List->AddSlot().AutoHeight()[MakeSectionTitle(Group.Title)];
		for (const FAquariaScapeCardView& Item : Group.Items)
		{
			// The card of the item in hand puts it away; the others take a new one in hand.
			const FAquariaHudAction Action = Item.bInHand
				? FAquariaHudAction::MakeBuildCommand(EAquariaBuildCommand::Cancel)
				: FAquariaHudAction::MakePlaceItem(Item.DefinitionId);
			const FText Tip = Item.bInHand
				? FText::Format(LOCTEXT("CardInHandTip", "{0}\nIn hand: click the tank's floor to place it, or click here to put it away."), Item.Description)
				: Item.bLocked
				? FText::Format(LOCTEXT("CardLockedTip", "{0}\n{1}"), Item.Description, Item.LockedReason)
				: FText::Format(LOCTEXT("CardTip", "{0}\nClick to take one in hand, then click the tank's floor to place it."), Item.Description);
			// A locked item (M20) cannot be taken in hand: its card is shown disabled, with what unlocks it.
			const bool bCardEnabled = Item.bInHand || !Item.bLocked;
			NoteKey(FString::Printf(TEXT("card %s h%d l%d %s %s"), *Action.GetKey(), Item.bInHand ? 1 : 0, Item.bLocked ? 1 : 0, *Item.Detail.ToString(), *Tip.ToString()));
			List->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
			[
				SNew(SButton)
				.IsFocusable(false)
				.AddMetaData(MakeFocusMeta(TEXT("card ") + Item.DefinitionId.ToString(), Item.Name, Tip, Action, bCardEnabled))
				.IsEnabled(bCardEnabled)
				.ButtonStyle(&Button(Item.bInHand))
				.ToolTip(AquariaHudStyle::MakeTip(Tip))
				.OnClicked_Lambda([this, Action]()
				{
					HandleAction(Action);
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
					[
						// The placeholder's colour, beside its name (never the only way to tell items apart).
						SNew(SBorder).BorderImage(BadgeBrush()).BorderBackgroundColor(Item.Color).Padding(0.0f)
						[
							SNew(SBox).WidthOverride(12.0f).HeightOverride(12.0f)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[MakeText(Item.Name, 10, Text, true, false)]
						+ SVerticalBox::Slot().AutoHeight()[MakeText(Item.Detail, 9, DimText, false, false)]
					]
				]
			];
		}
	}

	TSharedPtr<SScrollBox> Scroll;
	TSharedRef<SWidget> Panel = SNew(SBorder)
		.BorderImage(PanelBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(12.0f, 10.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeText(LOCTEXT("ItemsTitle", "Aquascape"), 13, Text, true, false)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))
			[
				MakeText(View.ItemCount, 9, View.bFull ? Advice : DimText, false, false)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))
			[
				SAssignNew(Scroll, SScrollBox)
				+ SScrollBox::Slot()
				[
					List
				]
			]
		];
	ItemsScroll = Scroll;
	return Panel;
}

TSharedRef<SWidget> SAquariaHud::BuildPropertiesPanel()
{
	using namespace AquariaHudStyle;
	using namespace AquariaUIFormat;
	const FAquariaConstructionView& View = State.Construction;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
	};

	Add(MakeText(View.Instruction, 10, Text), 0.0f);
	if (View.bHasSubject)
	{
		TSharedRef<SVerticalBox> CardBox = SNew(SVerticalBox);
		auto AddToCard = [&CardBox](const TSharedRef<SWidget>& Widget, float Top = 2.0f)
		{
			CardBox->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[Widget];
		};
		AddToCard(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[MakeText(View.SubjectName, 13, Text, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))[MakeBadge(View.SubjectBand, View.SubjectStatus)], 0.0f);
		AddToCard(MakeText(View.SubjectKind, 9, DimText));
		// Why it can't stand here: the rules' own sentences, each marked, never colour alone.
		for (const FText& Problem : View.Problems)
		{
			AddToCard(MakeText(FText::Format(LOCTEXT("ProblemLine", "{0}  {1}"), BandSymbol(EAquariaWaterBand::Danger), Problem), 9, BandColor(EAquariaWaterBand::Danger)), 4.0f);
		}
		for (int32 Index = 0; Index < View.Facts.Num(); ++Index)
		{
			AddToCard(MakeFact(View.Facts[Index].Label, View.Facts[Index].Value), Index == 0 ? 6.0f : 0.0f);
		}
		if (View.bCanAdjust && !View.bCanNudge)
		{
			AddToCard(MakeText(LOCTEXT("NudgeInHand", "Arrow keys nudge it while the cursor stays still; a click then places it there."), 9, DimText), 6.0f);
		}
		if (View.bCanNudge)
		{
			AddToCard(MakeSectionTitle(LOCTEXT("NudgeTitle", "Nudge")));
			TSharedRef<SWrapBox> Nudges = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
			auto AddNudge = [this, &Nudges, &View](const FText& Label, const FText& Tip, EAquariaBuildCommand Which)
			{
				Nudges->AddSlot()[BuildActionButton(Label, Tip, FAquariaHudAction::MakeBuildCommand(Which), false, View.bCanNudge)];
			};
			AddNudge(LOCTEXT("NudgeLeft", "Left"), LOCTEXT("NudgeLeftTip", "Move it a step towards the left glass (Left arrow)."), EAquariaBuildCommand::NudgeLeft);
			AddNudge(LOCTEXT("NudgeRight", "Right"), LOCTEXT("NudgeRightTip", "Move it a step towards the right glass (Right arrow)."), EAquariaBuildCommand::NudgeRight);
			AddNudge(LOCTEXT("NudgeBack", "Back"), LOCTEXT("NudgeBackTip", "Move it a step towards the back glass (Up arrow)."), EAquariaBuildCommand::NudgeBack);
			AddNudge(LOCTEXT("NudgeFront", "Front"), LOCTEXT("NudgeFrontTip", "Move it a step towards the front glass (Down arrow)."), EAquariaBuildCommand::NudgeFront);
			AddToCard(Nudges);
		}
		if (!View.Description.IsEmpty())
		{
			AddToCard(MakeText(View.Description, 9, DimText), 8.0f);
		}
		Add(SNew(SBorder).BorderImage(CardBrush()).Padding(FMargin(10.0f))[CardBox], 8.0f);
	}

	Add(MakeSectionTitle(LOCTEXT("ScapeTitle", "Aquascape")), 6.0f);
	Add(MakeFact(LOCTEXT("ItemsLabel", "Items"), View.ItemCount));
	Add(MakeFact(LOCTEXT("SnapLabel", "Snapping"), FText::Format(View.bSnap ? LOCTEXT("SnapOnFact", "On: {0}") : LOCTEXT("SnapOffFact", "Off: {0}"), View.SnapDetail)));
	Add(MakeText(View.KeysHint, 9, DimText), 8.0f);
	return Box;
}

// ---------------------------------------------------------------------------------------------
// Keyboard navigation (M25)
// ---------------------------------------------------------------------------------------------

TSharedRef<FAquariaHudFocusMeta> SAquariaHud::MakeFocusMeta(const FString& Id, const FText& Label, const FText& Description, const FAquariaHudAction& Action, bool bEnabled)
{
	return MakeShared<FAquariaHudFocusMeta>(Id, Label, Description, Action, bEnabled);
}

TArray<SAquariaHud::FFocusable> SAquariaHud::CollectFocusables() const
{
	TArray<FFocusable> Out;
	if (State.bHidden)
	{
		return Out;
	}
	// Reading order: the strip, construction's items on the left, the panel on the right, the toolbar.
	// The display question (M31) first: it is answered or goes back by itself.
	const TPair<EFocusPart, TSharedPtr<SBox>> Parts[] = { { EFocusPart::Display, DisplaySlot },
		{ EFocusPart::Status, StatusSlot }, { EFocusPart::Items, ItemsSlot }, { EFocusPart::Panel, PanelSlot }, { EFocusPart::Toolbar, ToolbarSlot } };
	for (const TPair<EFocusPart, TSharedPtr<SBox>>& Part : Parts)
	{
		if (!Part.Value)
		{
			continue;
		}
		TArray<AquariaHudImpl::FFoundButton> Found;
		AquariaHudImpl::CollectFocusMetas(Part.Value.ToSharedRef(), nullptr, Found);
		TMap<FString, int32> Seen;
		for (int32 Index = 0; Index < Found.Num(); ++Index)
		{
			FFocusable Control;
			Control.Widget = Found[Index].Widget;
			Control.Meta = Found[Index].Meta;
			Control.Scroll = Found[Index].Scroll;
			Control.Part = Part.Key;
			Control.IndexInPart = Index;
			// Two buttons alike in one part (the same action twice) are told apart by their order.
			const int32 Repeat = ++Seen.FindOrAdd(Control.Meta->Id);
			Control.Id = FString::Printf(TEXT("%s:%s"), AquariaHudImpl::FocusPartName(static_cast<int32>(Part.Key)), *Control.Meta->Id);
			if (Repeat > 1)
			{
				Control.Id += FString::Printf(TEXT("#%d"), Repeat);
			}
			Out.Add(MoveTemp(Control));
		}
	}
	return Out;
}

void SAquariaHud::FocusControl(const FFocusable& Control, bool bScrollIntoView)
{
	FocusedId = Control.Id;
	FocusedPart = Control.Part;
	FocusedIndex = Control.IndexInPart;
	FocusedWidget = Control.Widget;
	FocusedScroll = Control.Scroll;
	FocusedMeta = Control.Meta;
	if (bScrollIntoView && Control.Scroll && Control.Widget)
	{
		// At the scroll box's next tick, when the button has its place. Only a button inside it:
		// the panel's Close sits above its scroll box, which would warn that it is not its child.
		Control.Scroll->ScrollDescendantIntoView(Control.Widget, /*bAnimateScroll*/ false, EDescendantScrollDestination::IntoView, 8.0f);
		FocusScrollFrames = 3;
	}
	UpdateFocusHint();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SAquariaHud::RestoreKeyboardFocus()
{
	const TArray<FFocusable> Controls = CollectFocusables();
	if (Controls.Num() == 0)
	{
		EndKeyboardNavigation();
		return;
	}
	if (const FFocusable* Same = Controls.FindByPredicate([this](const FFocusable& Control) { return Control.Id == FocusedId; }))
	{
		// A button rebuilt under the keyboard is brought into view; one left in place is where the player put it.
		FocusControl(*Same, Same->Widget != FocusedWidget.Pin());
		return;
	}
	// The button went: the one now in its place in the same part, else the panel's first, else the toolbar's.
	TArray<const FFocusable*> ByPart[static_cast<int32>(EFocusPart::Count)];
	for (const FFocusable& Control : Controls)
	{
		ByPart[static_cast<int32>(Control.Part)].Add(&Control);
	}
	const int32 Part = static_cast<int32>(FocusedPart);
	if (Part >= 0 && Part < static_cast<int32>(EFocusPart::Count) && ByPart[Part].Num() > 0)
	{
		FocusControl(*ByPart[Part][FMath::Clamp(FocusedIndex, 0, ByPart[Part].Num() - 1)], true);
		return;
	}
	const FFocusable* Entry = FindEntryControl(Controls);
	FocusControl(Entry ? *Entry : Controls[0], true);
}

const SAquariaHud::FFocusable* SAquariaHud::FindEntryControl(const TArray<FFocusable>& Controls) const
{
	// A display change waiting to be kept: its Keep first.
	if (const FFocusable* Found = Controls.FindByPredicate([](const FFocusable& Control) { return Control.Part == EFocusPart::Display; }))
	{
		return Found;
	}
	if (PanelScroll)
	{
		// The panel's body is its scroll box; its Close sits beside the title, above it.
		if (const FFocusable* Found = Controls.FindByPredicate([this](const FFocusable& Control) { return Control.Part == EFocusPart::Panel && Control.Scroll == PanelScroll; }))
		{
			return Found;
		}
	}
	for (const EFocusPart Part : { EFocusPart::Panel, EFocusPart::Toolbar })
	{
		if (const FFocusable* Found = Controls.FindByPredicate([Part](const FFocusable& Control) { return Control.Part == Part; }))
		{
			return Found;
		}
	}
	return Controls.Num() > 0 ? &Controls[0] : nullptr;
}

void SAquariaHud::MoveKeyboardFocus(int32 Direction)
{
	const TArray<FFocusable> Controls = CollectFocusables();
	if (Controls.Num() == 0)
	{
		EndKeyboardNavigation();
		return;
	}
	const int32 Count = Controls.Num();
	const int32 Current = Controls.IndexOfByPredicate([this](const FFocusable& Control) { return Control.Id == FocusedId; });
	const int32 Next = Current == INDEX_NONE ? (Direction >= 0 ? 0 : Count - 1) : ((Current + Direction) % Count + Count) % Count;
	FocusControl(Controls[Next], true);
}

void SAquariaHud::UpdateFocusHint()
{
	if (!FocusHintSlot)
	{
		return;
	}
	const bool bShow = bKeyboardNavigating && FocusedMeta.IsValid() && !State.bHidden;
	FText Line;
	if (bShow)
	{
		// A keyboard player never sees tooltips: the line says what the focused button does, or why it cannot.
		const FText Label = FocusedMeta->Label.IsEmptyOrWhitespace() ? LOCTEXT("FocusUnnamed", "Button") : FocusedMeta->Label;
		if (FocusedMeta->Description.IsEmptyOrWhitespace())
		{
			Line = FocusedMeta->bEnabled ? Label : FText::Format(LOCTEXT("FocusOff", "{0} (unavailable)"), Label);
		}
		else
		{
			// "Interface size: 100%. Less: the size of…"; a label that ends a sentence ("Confirm: Reset?") takes no stop.
			const FString LabelString = Label.ToString().TrimEnd();
			const bool bEndsSentence = LabelString.EndsWith(TEXT("?")) || LabelString.EndsWith(TEXT("!")) || LabelString.EndsWith(TEXT("."));
			Line = !FocusedMeta->bEnabled ? FText::Format(LOCTEXT("FocusLineOff", "{0} (unavailable). {1}"), Label, FocusedMeta->Description)
				: bEndsSentence ? FText::Format(LOCTEXT("FocusLineQ", "{0} {1}"), Label, FocusedMeta->Description)
				: FText::Format(LOCTEXT("FocusLine", "{0}. {1}"), Label, FocusedMeta->Description);
		}
	}
	const FString Text = bShow ? Line.ToString() : FString();
	if (Text == FocusHintText && (!bShow || State.Display == FocusHintDisplay))
	{
		return;
	}
	FocusHintText = Text;
	FocusHintDisplay = State.Display;
	if (!bShow)
	{
		FocusHintSlot->SetVisibility(EVisibility::Collapsed);
		FocusHintSlot->SetContent(SNullWidget::NullWidget);
		return;
	}
	using namespace AquariaHudStyle;
	const FScopedTheme Theme(State.Display);
	FocusHintSlot->SetMaxDesiredWidth(Scaled(FeedbackWidth));
	FocusHintSlot->SetVisibility(EVisibility::SelfHitTestInvisible);
	FocusHintSlot->SetContent(SNew(SBorder)
		.BorderImage(CardBrush())
		.OnMouseButtonDown_Static(&BlockClick)
		.Padding(FMargin(10.0f, 6.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeText(Line, 10)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f)
			[
				MakeText(LOCTEXT("FocusKeys", "Tab or the arrows: next button. Enter or Space: use it. Esc: back to the aquarium."), 9, DimText)
			]
		]);
}

bool SAquariaHud::BeginKeyboardNavigation()
{
	const TArray<FFocusable> Controls = CollectFocusables();
	if (Controls.Num() == 0)
	{
		return false;
	}
	const bool bWasNavigating = bKeyboardNavigating;
	bKeyboardNavigating = true;
	if (!bWasNavigating || !Controls.ContainsByPredicate([this](const FFocusable& Control) { return Control.Id == FocusedId; }))
	{
		// The open panel's first button, as that is what the player is looking at; else the toolbar's.
		const FFocusable* Entry = FindEntryControl(Controls);
		FocusControl(Entry ? *Entry : Controls[0], true);
	}
	if (FSlateApplication::IsInitialized())
	{
		// In a window (the game's viewport) the widget takes Slate's focus so the keys come to it
		// first; a widget in no window (a test) is driven through HandleNavigationKey.
		FWidgetPath Path;
		if (FSlateApplication::Get().FindPathToWidget(AsShared(), Path))
		{
			FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::Navigation);
			if (!HasKeyboardFocus())
			{
				EndKeyboardNavigation(/*bReturnFocusToGame*/ false);
				return false;
			}
		}
	}
	return true;
}

void SAquariaHud::EndKeyboardNavigation(bool bReturnFocusToGame)
{
	if (!bKeyboardNavigating)
	{
		return;
	}
	// Cleared first: giving the focus away calls OnFocusLost, which must find navigation over.
	bKeyboardNavigating = false;
	FocusedId.Reset();
	FocusedPart = EFocusPart::Count;
	FocusedIndex = INDEX_NONE;
	FocusedWidget.Reset();
	FocusedScroll.Reset();
	FocusedMeta.Reset();
	FocusScrollFrames = 0;
	UpdateFocusHint();
	Invalidate(EInvalidateWidgetReason::Paint);
	if (bReturnFocusToGame && FSlateApplication::IsInitialized() && HasAnyUserFocus().IsSet())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport(EFocusCause::Navigation);
	}
}

bool SAquariaHud::HandleNavigationKey(const FKeyEvent& KeyEvent)
{
	if (!bKeyboardNavigating)
	{
		return false;
	}
	// Chords stay the game's (Ctrl+Z undoes in construction).
	if (KeyEvent.IsControlDown() || KeyEvent.IsAltDown() || KeyEvent.IsCommandDown())
	{
		return false;
	}
	const FKey Key = KeyEvent.GetKey();
	int32 Direction = 0;
	bool bAccept = false;
	bool bBack = false;
	if (Key == EKeys::Tab)
	{
		Direction = KeyEvent.IsShiftDown() ? -1 : 1;
	}
	else if (Key == EKeys::Down || Key == EKeys::Right)
	{
		Direction = 1;
	}
	else if (Key == EKeys::Up || Key == EKeys::Left)
	{
		Direction = -1;
	}
	else if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
	{
		bAccept = true;
	}
	else if (Key == EKeys::Escape)
	{
		bBack = true;
	}
	else if (Key.IsGamepadKey() && FSlateApplication::IsInitialized())
	{
		// A gamepad goes through Slate's navigation settings (the d-pad, the stick, the face buttons).
		switch (FSlateApplication::Get().GetNavigationDirectionFromKey(KeyEvent))
		{
		case EUINavigation::Next:
		case EUINavigation::Down:
		case EUINavigation::Right:
			Direction = 1;
			break;
		case EUINavigation::Previous:
		case EUINavigation::Up:
		case EUINavigation::Left:
			Direction = -1;
			break;
		default:
			break;
		}
		const EUINavigationAction NavAction = FSlateApplication::Get().GetNavigationActionFromKey(KeyEvent);
		bAccept = NavAction == EUINavigationAction::Accept;
		bBack = NavAction == EUINavigationAction::Back;
	}

	if (Direction != 0)
	{
		MoveKeyboardFocus(Direction);
		return true;
	}
	if (bBack)
	{
		if (!KeyEvent.IsRepeat())
		{
			EndKeyboardNavigation();
		}
		return true;
	}
	if (bAccept)
	{
		// A held key does not press the button again (nor the one the Enter that began navigation lands on).
		if (!KeyEvent.IsRepeat())
		{
			if (!FocusedMeta)
			{
				RestoreKeyboardFocus();
			}
			if (FocusedMeta && FocusedMeta->bEnabled)
			{
				// A copy: carrying it out can rebuild the part and replace the button and its metadata.
				const FAquariaHudAction Action = FocusedMeta->Action;
				HandleAction(Action);
			}
			else if (FocusedMeta)
			{
				// The focus line already says why it cannot be used.
				PlaySound(EAquariaSynthCue::Refuse);
			}
		}
		return true;
	}
	return false;
}

FReply SAquariaHud::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// Not SWidget's: it turns unhandled arrow keys into Slate navigation. Keys that are not the
	// HUD's go on up to the game's viewport (the camera, pause, the hotkeys).
	return HandleNavigationKey(InKeyEvent) ? FReply::Handled() : FReply::Unhandled();
}

void SAquariaHud::OnFocusLost(const FFocusEvent& InFocusEvent)
{
	SCompoundWidget::OnFocusLost(InFocusEvent);
	if (bKeyboardNavigating)
	{
		// The keyboard went elsewhere (a click on the aquarium gives it to the viewport): it is not taken back.
		EndKeyboardNavigation(/*bReturnFocusToGame*/ false);
	}
}

int32 SAquariaHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	LastFocusRing = FSlateRect();
	LastFocusRingClip = FSlateRect();
	const TSharedPtr<SWidget> Focused = bKeyboardNavigating ? FocusedWidget.Pin() : nullptr;
	if (!Focused)
	{
		return MaxLayer;
	}
	// The children were painted just now, so a button's painted place is this frame's. A button in a
	// scroll box may be scrolled out of view and not painted: its place is found through the scroll
	// box's layout (only that subtree), and the ring is clipped to the scroll box.
	const TSharedPtr<SScrollBox> Scroll = FocusedScroll.Pin();
	FGeometry ButtonGeometry = Focused->GetPaintSpaceGeometry();
	if (Scroll)
	{
		if (!AquariaHudImpl::FindLaidOutGeometry(Scroll.ToSharedRef(), Scroll->GetPaintSpaceGeometry(), Focused.ToSharedRef(), ButtonGeometry))
		{
			return MaxLayer;
		}
		OutDrawElements.PushClip(FSlateClippingZone(Scroll->GetPaintSpaceGeometry()));
		LastFocusRingClip = Scroll->GetPaintSpaceGeometry().GetRenderBoundingRect();
	}
	LastFocusRing = ButtonGeometry.GetRenderBoundingRect();
	++MaxLayer;
	FSlateDrawElement::MakeBox(OutDrawElements, MaxLayer, ButtonGeometry.ToInflatedPaintGeometry(FVector2D(2.0, 2.0)),
		AquariaHudStyle::FocusRingBrush(State.Display.bHighContrast), ESlateDrawEffect::None, FLinearColor::White);
	if (Scroll)
	{
		OutDrawElements.PopClip();
	}
	return MaxLayer;
}

FString SAquariaHud::GetFocusedControlId() const
{
	return bKeyboardNavigating ? FocusedId : FString();
}

FText SAquariaHud::GetFocusedControlLabel() const
{
	return bKeyboardNavigating && FocusedMeta ? FocusedMeta->Label : FText::GetEmpty();
}

FText SAquariaHud::GetFocusedControlDescription() const
{
	return bKeyboardNavigating && FocusedMeta ? FocusedMeta->Description : FText::GetEmpty();
}

TArray<FString> SAquariaHud::GetFocusableControlIds() const
{
	TArray<FString> Ids;
	for (const FFocusable& Control : CollectFocusables())
	{
		Ids.Add(Control.Id);
	}
	return Ids;
}

#undef LOCTEXT_NAMESPACE
