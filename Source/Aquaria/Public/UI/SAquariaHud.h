#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UI/AquariaConfirmGate.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaFishView.h"
#include "UI/AquariaWaterView.h"

class SBox;

/** The detail panel shown at the side of the aquarium (one at a time). */
enum class EAquariaHudPanel : uint8
{
	None,
	Water,
	Filtration,
	Fish
};

/** Everything the HUD widget shows. Built by AAquariaHUD from simulation state on events. */
struct AQUARIA_API FAquariaHudState
{
	bool bHasTank = false;
	FText TankName;
	/** "Day 2, 05:30" */
	FText Clock;
	/** "1 game min/s" */
	FText Speed;
	bool bPaused = false;
	/** Index of the current speed among SpeedLabels, or INDEX_NONE. */
	int32 SpeedPreset = INDEX_NONE;
	/** One label per speed key: "1 min/s", ... */
	TArray<FText> SpeedLabels;

	FAquariaWaterView Water;
	FAquariaFiltrationView Filtration;
	TArray<FAquariaFishListEntry> FishList;
	/** The selected fish (bFound false when none is selected). */
	FAquariaFishDetailView FishDetail;

	EAquariaHudPanel Panel = EAquariaHudPanel::None;
	/** Showcase mode: every element hidden. */
	bool bHidden = false;
	/** The result of the player's last action (empty when there is none to show). */
	FText Feedback;
	/** Show Feedback even in showcase mode (saving and loading, whose outcome must be seen). */
	bool bFeedbackWhenHidden = false;
	/** Configuration problems of the tank in view (shown as alerts). */
	TArray<FText> Problems;
	/** The keys, in one short line. */
	FText ControlsHint;
};

/** A request from the HUD widget: every click is turned into one of these and routed through SAquariaHud::HandleAction. */
struct AQUARIA_API FAquariaHudAction
{
	enum class EKind : uint8
	{
		OpenPanel,
		Feed,
		TogglePause,
		SetSpeed,
		HideUI,
		SelectFish,
		CleanMedia,
		ChangeWater,
		Save,
		Load
	};

	EKind Kind = EKind::OpenPanel;
	EAquariaHudPanel Panel = EAquariaHudPanel::None;
	int32 Speed = INDEX_NONE;
	FGuid FishId;
	FGuid FilterId;
	FGuid SlotId;
	EAquariaMediaCleaning Method = EAquariaMediaCleaning::GentleRinseInTankWater;
	double Fraction = 0.0;
	/** Destructive: the first request only asks for confirmation. */
	bool bNeedsConfirmation = false;

	/** Identifies the action for confirmation: the same action twice confirms it. */
	FString GetKey() const;

	static FAquariaHudAction MakeOpenPanel(EAquariaHudPanel Panel);
	static FAquariaHudAction MakeCleanMedia(const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method, bool bNeedsConfirmation);
	static FAquariaHudAction MakeChangeWater(double Fraction);
};

/** What the HUD widget asks its owner to do. Unset functions are skipped. */
struct AQUARIA_API FAquariaHudCallbacks
{
	TFunction<void(EAquariaHudPanel)> OpenPanel;
	TFunction<void()> Feed;
	TFunction<void()> TogglePause;
	TFunction<void(int32)> SetSpeed;
	TFunction<void()> HideUI;
	TFunction<void(const FGuid&)> SelectFish;
	TFunction<void(const FGuid& /*FilterId*/, const FGuid& /*SlotId*/, EAquariaMediaCleaning)> CleanMedia;
	TFunction<void(double /*Fraction*/)> ChangeWater;
	TFunction<void()> Save;
	TFunction<void()> Load;
};

/**
 * The game's UI over the aquarium, in Slate (no assets needed, so it builds and tests headless):
 *  - a compact status strip (top left): water, filter, fish and clock chips, each opening its panel;
 *  - a toolbar (bottom): panels, feeding, pause, speed, save, load and hide-UI;
 *  - one detail panel at a time on the right (water quality, filtration or fish), closed by default
 *    so the aquarium stays dominant;
 *  - a feedback line for the result of the last action.
 * Bands are shown with a word and a symbol as well as a colour. The widget does not poll: its
 * owner pushes a new state with SetState when the simulation reports a change.
 */
class AQUARIA_API SAquariaHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAquariaHud)
		: _ConfirmDelaySeconds(0.4)
		{}
		/** Shortest time between the two clicks of a confirmation (a double-click does not confirm). */
		SLATE_ARGUMENT(double, ConfirmDelaySeconds)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FAquariaHudCallbacks InCallbacks);

	/** Shows a new state, rebuilding what it shows. */
	void SetState(const FAquariaHudState& InState);
	const FAquariaHudState& GetState() const { return State; }

	/**
	 * Carries out a request as the matching click does. A request with bNeedsConfirmation only
	 * arms the action the first time (its button then asks for confirmation); the same request
	 * again within a few seconds carries it out. Returns true if the action was carried out.
	 */
	bool HandleAction(const FAquariaHudAction& Action);

	/** True while Action waits for its confirming second request. */
	bool IsArmed(const FAquariaHudAction& Action) const;

	/** Every text the widget shows now, in layout order (for tests). */
	TArray<FString> CollectTexts() const;

	/** How many times a part of the widget (status strip, toolbar, panel) was rebuilt rather than updated in place (for tests). */
	int32 GetReplacementCount() const { return ReplacementCount; }

	/** True while a rebuild waits for a mouse button held on the widget to be released (for tests). */
	bool IsRebuildDeferred() const { return DeferredRebuildTimer.IsValid(); }

private:
	/** What one part of the widget shows: its structure (layout, colours, buttons and their actions, tooltips) and its texts. */
	struct FPartSignature
	{
		FString Structure;
		FString Texts;
	};

	enum class EPartUpdate : uint8
	{
		Unchanged,
		UpdatedInPlace,
		Replaced,
		Deferred
	};

	void Rebuild();
	/**
	 * Shows Content in Slot. When only texts or trend lines changed, they are copied into the
	 * widgets already shown, so hover, tooltips, scrolling and a click in progress are kept. Other
	 * changes replace the slot's widgets, unless a mouse button is held on the widget: the
	 * replacement then waits, so a click is never lost to a refresh.
	 */
	EPartUpdate UpdatePart(const TSharedPtr<SBox>& Slot, const TSharedRef<SWidget>& Content, FPartSignature& InOut);
	/** Records what a button does (and how it looks) while a part is built, so its structure signature changes with it. */
	void NoteKey(const FString& Key);
	bool IsMouseCapturedWithin() const;
	EActiveTimerReturnType HandleDeferredRebuild(double InCurrentTime, float InDeltaTime);
	TSharedRef<SWidget> BuildStatusStrip();
	TSharedRef<SWidget> BuildToolbar();
	TSharedRef<SWidget> BuildPanel();
	TSharedRef<SWidget> BuildWaterPanel();
	TSharedRef<SWidget> BuildFiltrationPanel();
	TSharedRef<SWidget> BuildFishPanel();
	TSharedRef<SWidget> BuildActionButton(const FText& Label, const FText& Tooltip, const FAquariaHudAction& Action, bool bHighlighted = false);
	EActiveTimerReturnType HandleArmExpiry(double InCurrentTime, float InDeltaTime);

	FAquariaHudCallbacks Callbacks;
	FAquariaHudState State;
	FAquariaConfirmGate Confirm;
	TSharedPtr<SBox> StatusSlot;
	TSharedPtr<SBox> ToolbarSlot;
	TSharedPtr<SBox> PanelSlot;
	TSharedPtr<SBox> FeedbackSlot;
	TSharedPtr<class SScrollBox> PanelScroll;
	EAquariaHudPanel ShownPanel = EAquariaHudPanel::None;
	FPartSignature StatusSignature;
	FPartSignature ToolbarSignature;
	FPartSignature PanelSignature;
	/** Keys noted while the current part is built. */
	FString BuildKeys;
	int32 ReplacementCount = 0;
	TSharedPtr<FActiveTimerHandle> ArmExpiryTimer;
	TSharedPtr<FActiveTimerHandle> DeferredRebuildTimer;
};
