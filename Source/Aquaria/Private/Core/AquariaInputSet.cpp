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
		&& Feed && TogglePause && ResetView && ToggleOverlay && Select && CyclePanel && ToggleUI && QuickSave && QuickLoad && TimeScalePresets.Num() == NumTimeScalePresets;
	for (const TObjectPtr<UInputAction>& Action : TimeScalePresets)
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
	for (int32 Index = 0; Index < NumTimeScalePresets; ++Index)
	{
		Set.TimeScalePresets.Add(MakeAction(Outer, *FString::Printf(TEXT("IA_TimeScale%d"), Index + 1), EInputActionValueType::Boolean));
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

	const FKey SpeedKeys[NumTimeScalePresets] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	for (int32 Index = 0; Index < NumTimeScalePresets; ++Index)
	{
		MapPressed(Context, Set.TimeScalePresets[Index], SpeedKeys[Index]);
	}
	return Set;
}
