#include "Core/AquariaInputSet.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"

namespace AquariaInputSetImpl
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType ValueType)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, MakeUniqueObjectName(Outer, UInputAction::StaticClass(), FName(Name)), RF_Transient);
		Action->ValueType = ValueType;
		return Action;
	}

	/** Maps Key to Action so the action fires once per key press. */
	void MapPressed(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		Mapping.Triggers.Add(NewObject<UInputTriggerPressed>(Context));
	}

	/** Maps Key to Action so the action fires once per press made while ChordAction (a held key) triggers. */
	void MapPressedChorded(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, const UInputAction* ChordAction)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		Mapping.Triggers.Add(NewObject<UInputTriggerPressed>(Context));
		UInputTriggerChordAction* Chord = NewObject<UInputTriggerChordAction>(Context);
		Chord->ChordAction = ChordAction;
		Mapping.Triggers.Add(Chord);
	}

	/** Maps a mouse axis to Action, active only while ChordAction (a held button) triggers. */
	void MapChorded(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, const UInputAction* ChordAction)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		UInputTriggerChordAction* Chord = NewObject<UInputTriggerChordAction>(Context);
		Chord->ChordAction = ChordAction;
		Mapping.Triggers.Add(Chord);
	}

	void AddNegate(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
	}

	/** A 1D key value moved to the Y axis of a 2D action. */
	void AddSwizzleToY(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}
}

bool FAquariaInputSet::IsComplete() const
{
	bool bComplete = Context && OrbitHold && PanHold && OrbitDrag && PanDrag && Zoom && PanKeys && OrbitKeys
		&& Feed && TogglePause && ResetView && ToggleOverlay && Select && CyclePanel && ToggleUI && QuickSave && QuickLoad && NextTank && PreviousTank && ToggleSettings && ToggleHelp && NextView && ToggleDrift && FocusHud
		&& TimeScalePresets.Num() == NumTimeScalePresets
		&& ToggleBuild && CtrlHold && BuildCommands.Num() == NumBuildCommands;
	for (const TObjectPtr<UInputAction>& Action : TimeScalePresets)
	{
		bComplete = bComplete && Action;
	}
	for (const TObjectPtr<UInputAction>& Action : BuildCommands)
	{
		bComplete = bComplete && Action;
	}
	return bComplete;
}

FAquariaInputSet FAquariaInputSet::Create(UObject* Outer)
{
	using namespace AquariaInputSetImpl;

	FAquariaInputSet Set;
	if (!Outer)
	{
		return Set;
	}

	Set.Context = NewObject<UInputMappingContext>(Outer, MakeUniqueObjectName(Outer, UInputMappingContext::StaticClass(), TEXT("IMC_Aquaria")), RF_Transient);
	UInputMappingContext* Context = Set.Context;

	Set.OrbitHold = MakeAction(Outer, TEXT("IA_OrbitHold"), EInputActionValueType::Boolean);
	Set.PanHold = MakeAction(Outer, TEXT("IA_PanHold"), EInputActionValueType::Boolean);
	Set.OrbitDrag = MakeAction(Outer, TEXT("IA_OrbitDrag"), EInputActionValueType::Axis2D);
	Set.PanDrag = MakeAction(Outer, TEXT("IA_PanDrag"), EInputActionValueType::Axis2D);
	Set.Zoom = MakeAction(Outer, TEXT("IA_Zoom"), EInputActionValueType::Axis1D);
	Set.PanKeys = MakeAction(Outer, TEXT("IA_PanKeys"), EInputActionValueType::Axis2D);
	Set.OrbitKeys = MakeAction(Outer, TEXT("IA_OrbitKeys"), EInputActionValueType::Axis1D);
	Set.Feed = MakeAction(Outer, TEXT("IA_Feed"), EInputActionValueType::Boolean);
	Set.TogglePause = MakeAction(Outer, TEXT("IA_TogglePause"), EInputActionValueType::Boolean);
	Set.ResetView = MakeAction(Outer, TEXT("IA_ResetView"), EInputActionValueType::Boolean);
	Set.ToggleOverlay = MakeAction(Outer, TEXT("IA_ToggleOverlay"), EInputActionValueType::Boolean);
	Set.Select = MakeAction(Outer, TEXT("IA_Select"), EInputActionValueType::Boolean);
	Set.CyclePanel = MakeAction(Outer, TEXT("IA_CyclePanel"), EInputActionValueType::Boolean);
	Set.ToggleUI = MakeAction(Outer, TEXT("IA_ToggleUI"), EInputActionValueType::Boolean);
	Set.QuickSave = MakeAction(Outer, TEXT("IA_QuickSave"), EInputActionValueType::Boolean);
	Set.QuickLoad = MakeAction(Outer, TEXT("IA_QuickLoad"), EInputActionValueType::Boolean);
	Set.NextTank = MakeAction(Outer, TEXT("IA_NextTank"), EInputActionValueType::Boolean);
	Set.PreviousTank = MakeAction(Outer, TEXT("IA_PreviousTank"), EInputActionValueType::Boolean);
	Set.ToggleSettings = MakeAction(Outer, TEXT("IA_ToggleSettings"), EInputActionValueType::Boolean);
	Set.ToggleHelp = MakeAction(Outer, TEXT("IA_ToggleHelp"), EInputActionValueType::Boolean);
	Set.NextView = MakeAction(Outer, TEXT("IA_NextView"), EInputActionValueType::Boolean);
	Set.FocusHud = MakeAction(Outer, TEXT("IA_FocusHud"), EInputActionValueType::Boolean);
	Set.ToggleDrift = MakeAction(Outer, TEXT("IA_ToggleDrift"), EInputActionValueType::Boolean);
	for (int32 Index = 0; Index < NumTimeScalePresets; ++Index)
	{
		Set.TimeScalePresets.Add(MakeAction(Outer, *FString::Printf(TEXT("IA_TimeScale%d"), Index + 1), EInputActionValueType::Boolean));
	}
	Set.ToggleBuild = MakeAction(Outer, TEXT("IA_ToggleBuild"), EInputActionValueType::Boolean);
	Set.CtrlHold = MakeAction(Outer, TEXT("IA_CtrlHold"), EInputActionValueType::Boolean);
	for (int32 Index = 0; Index < NumBuildCommands; ++Index)
	{
		Set.BuildCommands.Add(MakeAction(Outer, *FString::Printf(TEXT("IA_Build%d"), Index), EInputActionValueType::Boolean));
	}

	// Mouse. The hold actions trigger while their button is down; the drags need them. When both
	// buttons are held, orbit wins: Enhanced Input blocks the later chorded mapping of Mouse2D.
	Context->MapKey(Set.OrbitHold, EKeys::RightMouseButton);
	Context->MapKey(Set.PanHold, EKeys::MiddleMouseButton);
	MapChorded(Context, Set.OrbitDrag, EKeys::Mouse2D, Set.OrbitHold);
	MapChorded(Context, Set.PanDrag, EKeys::Mouse2D, Set.PanHold);
	Context->MapKey(Set.Zoom, EKeys::MouseWheelAxis);

	// WASD as a 2D axis: D = +X, A = -X, W = +Y, S = -Y.
	Context->MapKey(Set.PanKeys, EKeys::D);
	AddNegate(Context, Context->MapKey(Set.PanKeys, EKeys::A));
	AddSwizzleToY(Context, Context->MapKey(Set.PanKeys, EKeys::W));
	{
		FEnhancedActionKeyMapping& Down = Context->MapKey(Set.PanKeys, EKeys::S);
		AddSwizzleToY(Context, Down);
		AddNegate(Context, Down);
	}

	Context->MapKey(Set.OrbitKeys, EKeys::E);
	AddNegate(Context, Context->MapKey(Set.OrbitKeys, EKeys::Q));

	MapPressed(Context, Set.Feed, EKeys::F);
	MapPressed(Context, Set.TogglePause, EKeys::P);
	MapPressed(Context, Set.TogglePause, EKeys::SpaceBar);
	MapPressed(Context, Set.ResetView, EKeys::R);
	MapPressed(Context, Set.ToggleOverlay, EKeys::F3);
	// Clicks on UI widgets never reach the game, so a left click here is a click into the scene.
	MapPressed(Context, Set.Select, EKeys::LeftMouseButton);
	MapPressed(Context, Set.CyclePanel, EKeys::Tab);
	MapPressed(Context, Set.ToggleUI, EKeys::H);
	MapPressed(Context, Set.QuickSave, EKeys::F5);
	MapPressed(Context, Set.QuickLoad, EKeys::F9);
	MapPressed(Context, Set.NextTank, EKeys::PageDown);
	MapPressed(Context, Set.PreviousTank, EKeys::PageUp);
	MapPressed(Context, Set.ToggleSettings, EKeys::O);
	MapPressed(Context, Set.ToggleHelp, EKeys::F1);
	MapPressed(Context, Set.NextView, EKeys::C);
	MapPressed(Context, Set.FocusHud, EKeys::Enter);
	MapPressed(Context, Set.ToggleDrift, EKeys::V);

	const FKey SpeedKeys[NumTimeScalePresets] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	for (int32 Index = 0; Index < NumTimeScalePresets; ++Index)
	{
		MapPressed(Context, Set.TimeScalePresets[Index], SpeedKeys[Index]);
	}

	// Construction mode. Its commands do nothing outside it.
	MapPressed(Context, Set.ToggleBuild, EKeys::B);
	Context->MapKey(Set.CtrlHold, EKeys::LeftControl);
	Context->MapKey(Set.CtrlHold, EKeys::RightControl);
	auto Build = [&Set](EAquariaBuildCommand Command) { return Set.BuildCommands[static_cast<int32>(Command)].Get(); };
	MapPressed(Context, Build(EAquariaBuildCommand::TurnLeft), EKeys::LeftBracket);
	MapPressed(Context, Build(EAquariaBuildCommand::TurnLeft), EKeys::Comma);
	MapPressed(Context, Build(EAquariaBuildCommand::TurnRight), EKeys::RightBracket);
	MapPressed(Context, Build(EAquariaBuildCommand::TurnRight), EKeys::Period);
	MapPressed(Context, Build(EAquariaBuildCommand::Smaller), EKeys::Hyphen);
	MapPressed(Context, Build(EAquariaBuildCommand::Smaller), EKeys::Subtract);
	MapPressed(Context, Build(EAquariaBuildCommand::Larger), EKeys::Equals);
	MapPressed(Context, Build(EAquariaBuildCommand::Larger), EKeys::Add);
	MapPressed(Context, Build(EAquariaBuildCommand::NudgeLeft), EKeys::Left);
	MapPressed(Context, Build(EAquariaBuildCommand::NudgeRight), EKeys::Right);
	MapPressed(Context, Build(EAquariaBuildCommand::NudgeBack), EKeys::Up);
	MapPressed(Context, Build(EAquariaBuildCommand::NudgeFront), EKeys::Down);
	MapPressed(Context, Build(EAquariaBuildCommand::Move), EKeys::M);
	MapPressed(Context, Build(EAquariaBuildCommand::Delete), EKeys::Delete);
	MapPressed(Context, Build(EAquariaBuildCommand::Delete), EKeys::BackSpace);
	MapPressedChorded(Context, Build(EAquariaBuildCommand::Undo), EKeys::Z, Set.CtrlHold);
	MapPressedChorded(Context, Build(EAquariaBuildCommand::Redo), EKeys::Y, Set.CtrlHold);
	MapPressed(Context, Build(EAquariaBuildCommand::Cancel), EKeys::Escape);
	MapPressed(Context, Build(EAquariaBuildCommand::ToggleSnap), EKeys::G);
	return Set;
}
