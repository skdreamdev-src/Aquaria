#include "UI/AquariaDebugHUD.h"

#include "Core/AquariaPlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"

namespace AquariaDebugHUDImpl
{
	constexpr float MarginPx = 16.0f;
	constexpr float PaddingPx = 8.0f;
	constexpr float ReferenceHeightPx = 1080.0f;

	FLinearColor GetLineColor(EAquariaDebugLineKind Kind)
	{
		switch (Kind)
		{
		case EAquariaDebugLineKind::Title:   return FLinearColor(0.95f, 0.98f, 1.0f);
		case EAquariaDebugLineKind::Warning: return FLinearColor(1.0f, 0.8f, 0.3f);
		case EAquariaDebugLineKind::Error:   return FLinearColor(1.0f, 0.42f, 0.36f);
		case EAquariaDebugLineKind::Hint:    return FLinearColor(0.62f, 0.74f, 0.8f);
		default:                             return FLinearColor(0.84f, 0.9f, 0.92f);
		}
	}
}

AAquariaDebugHUD::AAquariaDebugHUD()
{
	// Drawing comes from the viewport (DrawHUD), and the text from simulation events.
	PrimaryActorTick.bCanEverTick = false;
}

void AAquariaDebugHUD::BeginPlay()
{
	Super::BeginPlay();

	if (UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem())
	{
		SteppedHandle = Simulation->OnTankStepped.AddUObject(this, &AAquariaDebugHUD::HandleTankStepped);
		ChangedHandle = Simulation->OnTankChanged.AddUObject(this, &AAquariaDebugHUD::HandleTankChanged);
		FedHandle = Simulation->OnTankFed.AddUObject(this, &AAquariaDebugHUD::HandleTankFed);
		ClockHandle = Simulation->OnClockChanged.AddUObject(this, &AAquariaDebugHUD::MarkDirty);
	}
	MarkDirty();
}

void AAquariaDebugHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem())
	{
		Simulation->OnTankStepped.Remove(SteppedHandle);
		Simulation->OnTankChanged.Remove(ChangedHandle);
		Simulation->OnTankFed.Remove(FedHandle);
		Simulation->OnClockChanged.Remove(ClockHandle);
	}
	SteppedHandle.Reset();
	ChangedHandle.Reset();
	FedHandle.Reset();
	ClockHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

UAquariaSimulationSubsystem* AAquariaDebugHUD::GetSimulationSubsystem() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

AAquariaTankActor* AAquariaDebugHUD::GetViewedTank() const
{
	const AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(GetOwningPlayerController());
	return Controller ? Controller->GetFocusedTank() : nullptr;
}

void AAquariaDebugHUD::HandleTankStepped(const FGuid& TankId, const FAquariaStepReport& Report)
{
	// The automatic feeders' feedings (M15) are feedings too: the latest one given is the last feeding.
	for (int32 Index = Report.FeederFeedings.Num() - 1; Index >= 0; --Index)
	{
		if (!Report.FeederFeedings[Index].bMissed)
		{
			LastFeedings.Add(TankId, Report.FeederFeedings[Index].Result);
			break;
		}
	}
	const AAquariaTankActor* Tank = LinesTank.Get();
	if (!Tank || Tank->GetActiveTankId() == TankId)
	{
		MarkDirty();
	}
}

void AAquariaDebugHUD::HandleTankChanged(const FGuid& TankId)
{
	MarkDirty();
}

void AAquariaDebugHUD::HandleTankFed(const FGuid& TankId, const FAquariaFeedResult& Result)
{
	LastFeedings.Add(TankId, Result);
	MarkDirty();
}

const TArray<FAquariaDebugLine>& AAquariaDebugHUD::GetLines()
{
	AAquariaTankActor* Tank = GetViewedTank();
	if (!bLinesDirty && LinesTank.Get() == Tank)
	{
		return Lines;
	}

	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	FAquariaDebugTextInput Input;
	if (Simulation)
	{
		Input.TimeScale = Simulation->GetTimeScale();
		Input.bPaused = Simulation->IsPaused();
		Input.Tuning = &Simulation->GetTuning();
	}
	if (Tank)
	{
		Input.TankName = Tank->GetActorNameOrLabel();
		Input.Errors = Tank->GetConfigurationErrors();
		Input.Warnings = Tank->GetConfigurationWarnings();
		Input.Tank = Tank->GetSimulationState();
		Input.LastFeeding = LastFeedings.Find(Tank->GetActiveTankId());
		if (const UAquariaFishSchoolComponent* School = Tank->GetFishSchool())
		{
			Input.SwimmingFish = School->IsRunning() ? School->GetSchool().GetSwimmingCount() : 0;
		}
	}
	else
	{
		Input.Errors.Add(TEXT("No aquarium in view."));
	}

	Lines = AquariaDebugText::BuildLines(Input);
	LinesTank = Tank;
	bLinesDirty = false;
	return Lines;
}

void AAquariaDebugHUD::DrawHUD()
{
	using namespace AquariaDebugHUDImpl;

	Super::DrawHUD();
	if (!Canvas || !bOverlayVisible)
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font)
	{
		return;
	}

	const TArray<FAquariaDebugLine>& Text = GetLines();
	const float Scale = FMath::Clamp(Canvas->ClipY / ReferenceHeightPx, 0.75f, 2.0f);
	const float LineHeight = Font->GetMaxCharHeight() * Scale;

	float Width = 0.0f;
	for (const FAquariaDebugLine& Line : Text)
	{
		float LineWidth = 0.0f;
		float LineHeightUnused = 0.0f;
		GetTextSize(Line.Text, LineWidth, LineHeightUnused, Font, Scale);
		Width = FMath::Max(Width, LineWidth);
	}

	const float Left = MarginPx * Scale;
	const float Top = MarginPx * Scale;
	const float Padding = PaddingPx * Scale;
	DrawRect(FLinearColor(0.0f, 0.02f, 0.04f, 0.45f), Left, Top, Width + 2.0f * Padding, Text.Num() * LineHeight + 2.0f * Padding);

	float Y = Top + Padding;
	for (const FAquariaDebugLine& Line : Text)
	{
		DrawText(Line.Text, GetLineColor(Line.Kind), Left + Padding, Y, Font, Scale);
		Y += LineHeight;
	}
}
