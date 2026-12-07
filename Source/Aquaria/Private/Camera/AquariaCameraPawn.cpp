#include "Camera/AquariaCameraPawn.h"

#include "Aquaria.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Tank/AquariaTankActor.h"
#include "UnrealClient.h"

namespace AquariaCameraPawnImpl
{
	constexpr double FallbackViewportWidth = 1920.0;
}

AAquariaCameraPawn::AAquariaCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	// The camera follows the orbit state, not the controller's rotation.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	SetActorEnableCollision(false);

	PivotRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PivotRoot"));
	SetRootComponent(PivotRoot);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(PivotRoot);
	Camera->bUsePawnControlRotation = false;
	Camera->SetConstraintAspectRatio(false);
	// Keep the horizontal field of view for every window shape; the framing accounts for it.
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);
	Camera->SetFieldOfView(static_cast<float>(HorizontalFovDeg));
}

FAquariaOrbitCameraSettings AAquariaCameraPawn::MakeOrbitSettings() const
{
	FAquariaOrbitCameraSettings Settings;
	Settings.HorizontalFovDeg = HorizontalFovDeg;
	Settings.DefaultPitchDeg = DefaultPitchDeg;
	Settings.SmoothingPerSec = SmoothingPerSec;
	Settings.bInstant = bReducedMotion;
	return Settings;
}

FAquariaOrbitCameraScene AAquariaCameraPawn::MakeScene(const AAquariaTankActor& Tank)
{
	// Tanks are sized by their geometry in cm, not by actor scale (validation warns about a
	// scaled tank), so the camera uses the tank's rotation and location only.
	const FAquariaTankGeometry& Geometry = Tank.Setup.Geometry;
	const FBox OuterLocal = Geometry.GetOuterBox();
	const FTransform TankToWorld(Tank.GetActorQuat(), Tank.GetActorLocation());

	FAquariaOrbitCameraScene Scene;
	Scene.TankToWorld = TankToWorld;
	Scene.FocusBounds = Geometry.GetWaterBox();
	// The glass box extended down to the floor, so the camera also stays out of the stand.
	FBox KeepOutLocal = OuterLocal;
	KeepOutLocal.Min.Z = Geometry.GetFloorZ();
	Scene.KeepOutBounds = KeepOutLocal;
	Scene.FloorZ = TankToWorld.TransformPosition(FVector(0.0, 0.0, Geometry.GetFloorZ())).Z;
	Scene.DefaultFocus = TankToWorld.TransformPosition(FVector(0.0, 0.0, OuterLocal.GetCenter().Z));
	Scene.FrontYawDeg = Tank.GetFrontYawDeg();
	const FVector OuterSize = OuterLocal.GetSize();
	Scene.FrontWidthCm = OuterSize.Y;
	Scene.FrontHeightCm = OuterSize.Z;
	Scene.DepthCm = OuterSize.X;
	return Scene;
}

void AAquariaCameraPawn::BeginPlay()
{
	Super::BeginPlay();

	Camera->SetFieldOfView(static_cast<float>(HorizontalFovDeg));
	ViewportResizedHandle = FViewport::ViewportResizedEvent.AddUObject(this, &AAquariaCameraPawn::HandleViewportResized);

	AAquariaTankActor* Tank = FindNearestTank();
	if (!Tank)
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: no aquarium in the level to look at."), *GetName());
	}
	FocusOnTank(Tank);
}

void AAquariaCameraPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FViewport::ViewportResizedEvent.Remove(ViewportResizedHandle);
	ViewportResizedHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void AAquariaCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Real time, so the camera stays smooth while the simulation is paused or sped up.
	OrbitCamera.Tick(DeltaSeconds);
	ApplyCurrentState();
}

void AAquariaCameraPawn::SetReducedMotion(bool bInReducedMotion)
{
	bReducedMotion = bInReducedMotion;
	OrbitCamera.SetInstant(bReducedMotion);
}

void AAquariaCameraPawn::FocusOnTank(AAquariaTankActor* Tank)
{
	FocusedTank = Tank;
	FAquariaOrbitCameraScene Scene;
	if (Tank)
	{
		Scene = MakeScene(*Tank);
	}
	else
	{
		// Nothing to frame: orbit the pawn's own location without limits from a tank.
		Scene.TankToWorld = FTransform(GetActorLocation());
		Scene.DefaultFocus = GetActorLocation();
		Scene.FocusBounds = FBox(FVector::ZeroVector, FVector::ZeroVector);
		Scene.KeepOutBounds = FBox(ForceInit);
	}
	OrbitCamera.Configure(Scene, MakeOrbitSettings());
	OrbitCamera.ResetView(GetViewportAspectRatio());
	ApplyCurrentState();
}

void AAquariaCameraPawn::Orbit(double DeltaYawDeg, double DeltaPitchDeg)
{
	OrbitCamera.Orbit(DeltaYawDeg, DeltaPitchDeg);
}

void AAquariaCameraPawn::PanByPixels(const FVector2D& DeltaPixels, double ViewportWidthPixels)
{
	if (ViewportWidthPixels > 0.0)
	{
		// Dragging moves the scene the way the mouse moves, so the focus moves the other way.
		PanByViewFraction(-DeltaPixels.X / ViewportWidthPixels, -DeltaPixels.Y / ViewportWidthPixels);
	}
}

void AAquariaCameraPawn::PanByViewFraction(double RightFraction, double UpFraction)
{
	// Visible width at the focus distance.
	const double VisibleWidth = 2.0 * OrbitCamera.GetGoal().ArmCm * FMath::Tan(FMath::DegreesToRadians(0.5 * OrbitCamera.GetSettings().HorizontalFovDeg));
	OrbitCamera.Pan(RightFraction * VisibleWidth, UpFraction * VisibleWidth);
}

void AAquariaCameraPawn::Zoom(double Steps)
{
	OrbitCamera.Zoom(Steps);
}

void AAquariaCameraPawn::ResetView()
{
	OrbitCamera.ResetView(GetViewportAspectRatio());
	ApplyCurrentState();
}

double AAquariaCameraPawn::GetViewportAspectRatio() const
{
	const UWorld* World = GetWorld();
	const UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
	if (ViewportClient)
	{
		FVector2D Size = FVector2D::ZeroVector;
		ViewportClient->GetViewportSize(Size);
		if (Size.X > 0.0 && Size.Y > 0.0)
		{
			return Size.X / Size.Y;
		}
	}
	return FAquariaOrbitCamera::SanitizeAspectRatio(0.0);
}

double AAquariaCameraPawn::GetViewportWidthPixels() const
{
	const UWorld* World = GetWorld();
	const UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
	FVector2D Size = FVector2D::ZeroVector;
	if (ViewportClient)
	{
		ViewportClient->GetViewportSize(Size);
	}
	return WidthForViewportSize(Size);
}

double AAquariaCameraPawn::WidthForViewportSize(const FVector2D& ViewportSize)
{
	return ViewportSize.X > 0.0 ? ViewportSize.X : AquariaCameraPawnImpl::FallbackViewportWidth;
}

AAquariaTankActor* AAquariaCameraPawn::FindNearestTank() const
{
	AAquariaTankActor* Nearest = nullptr;
	double NearestDistanceSq = TNumericLimits<double>::Max();
	const FVector From = GetActorLocation();
	for (TActorIterator<AAquariaTankActor> It(GetWorld()); It; ++It)
	{
		const double DistanceSq = FVector::DistSquared(From, It->GetActorLocation());
		if (DistanceSq < NearestDistanceSq)
		{
			Nearest = *It;
			NearestDistanceSq = DistanceSq;
		}
	}
	return Nearest;
}

void AAquariaCameraPawn::ApplyCurrentState()
{
	const FAquariaOrbitCameraState& State = OrbitCamera.GetCurrent();
	SetActorLocation(State.Focus);
	Camera->SetWorldLocationAndRotation(State.GetCameraLocation(), State.GetRotation());
}

void AAquariaCameraPawn::HandleViewportResized(FViewport* Viewport, uint32 Unused)
{
	// Any viewport can resize (editor panels too); re-reading the game viewport is harmless.
	OrbitCamera.OnAspectRatioChanged(GetViewportAspectRatio());
}
