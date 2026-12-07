#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FAquariaInputSet;
class UInputAction;

/** Where a control works, the Help panel's groups (M35). */
enum class EAquariaControlGroup : uint8
{
	Camera,
	Aquarium,
	/** The panels, saving, the window. */
	Interface,
	/** Construction mode (B) only. */
	Construction,
	/** The HUD's buttons, once Enter gave them the keyboard. */
	Buttons
};

/** A key or button held while another is pressed. */
enum class EAquariaControlChord : uint8
{
	None,
	/** Either Ctrl key (FAquariaInputSet::CtrlHold). */
	Ctrl,
	/** The right mouse button (FAquariaInputSet::OrbitHold). */
	RightMouse,
	/** The middle mouse button (FAquariaInputSet::PanHold). */
	MiddleMouse
};

/** A key a control is bound to, and the key held with it. */
struct AQUARIA_API FAquariaControlKey
{
	FKey Key;
	EAquariaControlChord Chord = EAquariaControlChord::None;

	bool operator==(const FAquariaControlKey& Other) const { return Key == Other.Key && Chord == Other.Chord; }
};

/**
 * One line of the controls (M35): the keys as the player reads them, what they do, and the keys
 * the input set binds. Aquaria.UI.Help.ControlsMatchTheBindings checks Bound against
 * FAquariaInputSet::Create's mapping, so the Help panel, the player guide and the one-line hints
 * cannot drift from the keys the game reads.
 */
struct AQUARIA_API FAquariaControl
{
	EAquariaControlGroup Group = EAquariaControlGroup::Aquarium;
	/** The keys as the player reads them: "P or Space". */
	FText Keys;
	/** What they do: "Pause, or go on". */
	FText What;
	/** Keys and verb for the one-line hints ("P/Space pause"); empty to leave it out of them. */
	FText Short;
	/** The keys the input set maps to Actions (with Actions only). */
	TArray<FAquariaControlKey> Bound;
	/**
	 * The input set's actions these keys are bound to, or null for keys the input set does not
	 * read: the HUD's own while it has the keyboard, the window's (Alt+Enter, F11), and the cursor
	 * in construction mode, which the same click as inspecting serves.
	 */
	TArray<const UInputAction*> (*Actions)(const FAquariaInputSet& Set) = nullptr;
};

/** A word the game uses, and what it means in the game (M35). */
struct AQUARIA_API FAquariaGlossaryEntry
{
	FText Term;
	FText Meaning;
};

/** One line of a Help section: a label (keys, a term, a step's number) and its text. */
struct AQUARIA_API FAquariaHelpRow
{
	FText Label;
	FText Text;
};

struct AQUARIA_API FAquariaHelpSection
{
	FText Title;
	/** A line under the title; may be empty. */
	FText Intro;
	TArray<FAquariaHelpRow> Rows;
};

/** What the Help panel (F1) shows (M35). */
struct AQUARIA_API FAquariaHelpView
{
	bool bAvailable = false;
	/** Getting started, the controls' groups, the words the game uses. */
	TArray<FAquariaHelpSection> Sections;
	/** Where the player guide is, or that it is not with this copy of the game. */
	FText GuideNote;
	/** The player guide's full path; empty when it was not found. */
	FString GuidePath;
	FText GuideTooltip;
	/** Closing words: simplifications, the saves. */
	TArray<FText> Notes;
	/** The game and its version, "AQUARIA 0.9.0" (M36); empty when not given. */
	FText Version;
};

namespace AquariaHelp
{
	/** Every control, in the Help panel's order. */
	AQUARIA_API const TArray<FAquariaControl>& GetControls();

	/** A group's title: "Camera". */
	AQUARIA_API FText GroupTitle(EAquariaControlGroup Group);

	/** The short hints of the groups' controls on one line: "F feed | P/Space pause | ...". */
	AQUARIA_API FString ControlsLine(TConstArrayView<EAquariaControlGroup> Groups);

	/** The steps of getting started, in order. */
	AQUARIA_API const TArray<FText>& GetGettingStarted();

	/** The words the game uses, in the Help panel's order. */
	AQUARIA_API const TArray<FAquariaGlossaryEntry>& GetGlossary();

	/** The player guide's file name beside the packaged game: PLAYER_GUIDE.txt. */
	AQUARIA_API const TCHAR* GetGuideFileName();

	/**
	 * The player guide: <RootDir>/PLAYER_GUIDE.txt (a package, where Package.ps1 puts it), else
	 * <ProjectDir>/Docs/PLAYER_GUIDE.md (the editor); empty when neither exists. Full paths.
	 */
	AQUARIA_API FString FindGuide(const FString& RootDir, const FString& ProjectDir);
}

namespace AquariaHelpView
{
	/**
	 * The Help panel's content; GuidePath from AquariaHelp::FindGuide (empty when none), Version
	 * the game and its version as the panel ends with it ("AQUARIA 0.9.0"; empty for none).
	 */
	AQUARIA_API FAquariaHelpView Build(const FString& GuidePath, const FString& Version = FString());
}
