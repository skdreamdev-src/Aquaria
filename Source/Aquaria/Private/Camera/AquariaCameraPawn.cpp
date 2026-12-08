#include "Camera/AquariaCameraPawn.h"

#include "Aquaria.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UnrealClient.h"

namespace AquariaCameraPawnImpl
{
	constexpr double FallbackViewportWidth = 1920.0;

	/** A tank's glass box extended down to the floor, so the camera also stays out of the stand (tank frame). */
	FBox MakeKeepOutBox(const AAquariaTankActor& Tank)
	{
		FBox Box = Tank.Setup.Geometry.GetOuterBox();
		Box.Min.Z = Tank.Setup.Geometry.GetFloorZ();
		return Box;
	}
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
	ApplyExposure();
}

void AAquariaCameraPawn::ApplyExposure()
{
	FPostProcessSettings& Post = Camera->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
	Post.bOverride_AutoExposureMinBrightness = true;
	Post.AutoExposureMinBrightness = FMath::Min(ExposureMinEV100, ExposureMaxEV100);
	Post.bOverride_AutoExposureMaxBrightness = true;
	Post.AutoExposureMaxBrightness = FMath::Max(ExposureMinEV100, ExposureMaxEV100);
	Post.bOverride_AutoExposureLowPercent = true;
	Post.AutoExposureLowPercent = FMath::Clamp(FMath::Min(ExposureMeterLowPercent, ExposureMeterHighPercent), 0.0f, 100.0f);
	Post.bOverride_AutoExposureHighPercent = true;
	Post.AutoExposureHighPercent = FMath::Clamp(FMath::Max(ExposureMeterLowPercent, ExposureMeterHighPercent), 0.0f, 100.0f);
	Camera->PostProcessBlendWeight = 1.0f;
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
	Scene.KeepOutBounds = AquariaCameraPawnImpl::MakeKeepOutBox(Tank);
	Scene.Obstacles = MakeObstacles(Tank);
	Scene.FloorZ = TankToWorld.TransformPosition(FVector(0.0, 0.0, Geometry.GetFloorZ())).Z;
	Scene.DefaultFocus = TankToWorld.TransformPosition(FVector(0.0, 0.0, OuterLocal.GetCenter().Z));
	Scene.FrontYawDeg = Tank.GetFrontYawDeg();
	const FVector OuterSize = OuterLocal.GetSize();
	Scene.FrontWidthCm = OuterSize.Y;
	Scene.FrontHeightCm = OuterSize.Z;
	Scene.DepthCm = OuterSize.X;
	return Scene;
}

TArray<FBox> AAquariaCameraPawn::MakeObstacles(const AAquariaTankActor& Tank)
{
	TArray<FBox> Obstacles;
	const UWorld* World = Tank.GetWorld();
	if (!World)
	{
		return Obstacles;
	}
	const FTransform TankToWorld(Tank.GetActorQuat(), Tank.GetActorLocation());
	for (TActorIterator<AAquariaTankActor> It(World); It; ++It)
	{
		const AAquariaTankActor* Other = *It;
		if (!IsValid(Other) || Other == &Tank)
		{
			continue;
		}
		// The other tank's box in this tank's frame: its corners, boxed (exact when the tanks are turned alike, as the room places them).
		const FBox OtherBox = AquariaCameraPawnImpl::MakeKeepOutBox(*Other);
		const FTransform OtherToWorld(Other->GetActorQuat(), Other->GetActorLocation());
		FBox InTankFrame(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Local((Corner & 1) ? OtherBox.Max.X : OtherBox.Min.X, (Corner & 2) ? OtherBox.Max.Y : OtherBox.Min.Y, (Corner & 4) ? OtherBox.Max.Z : OtherBox.Min.Z);
			InTankFrame += TankToWorld.InverseTransformPositionNoScale(OtherToWorld.TransformPositionNoScale(Local));
		}
		Obstacles.Add(InTankFrame);
	}
	return Obstacles;
}

void AAquariaCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	// A Blueprint or a placed pawn may have changed the range since the constructor.
	ApplyExposure();

	Camera->SetFieldOfView(static_cast<float>(HorizontalFovDeg));
	ViewportResizedHandle = FViewport::ViewportResizedEvent.AddUObject(this, &AAquariaCameraPawn::HandleViewportResized);
	if (UAquariaRoomSubsystem* Room = GetWorld()->GetSubsystem<UAquariaRoomSubsystem>())
	{
		RoomChangedHandle = Room->OnRoomChanged.AddUObject(this, &AAquariaCameraPawn::HandleRoomChanged);
	}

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
	if (UAquariaRoomSubsystem* Room = GetWorld() ? GetWorld()->GetSubsystem<UAquariaRoomSubsystem>() : nullptr)
	{
		Room->OnRoomChanged.Remove(RoomChangedHandle);
	}
	RoomChangedHandle.Reset();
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

void AAquariaCameraPawn::ApplyRoomLights() const
{
	const AAquariaTankActor* Viewed = FocusedTank.Get();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAquariaTankActor> It(World); It; ++It)
		{
			It->SetRoomLightOn(!Viewed || *It == Viewed);
		}
	}
}

void AAquariaCameraPawn::FocusOnTank(AAquariaTankActor* Tank)
{
	FocusedTank = Tank;
	ApplyRoomLights();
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
	// A drift is the player's showcase: it carries on round the next tank.
	const bool bWasDrifting = OrbitCamera.IsDrifting();
	const EAquariaCameraView ViewBefore = OrbitCamera.GetView();
	OrbitCamera.Configure(Scene, MakeOrbitSettings());
	OrbitCamera.ResetView(GetViewportAspectRatio());
	OrbitCamera.SetDrifting(bWasDrifting);
	ApplyCurrentState();
	if (ViewBefore != OrbitCamera.GetView())
	{
		OnCameraModeChanged.Broadcast();
	}
}

void AAquariaCameraPawn::Orbit(double DeltaYawDeg, double DeltaPitchDeg)
{
	const bool bWasDrifting = IsDrifting();
	OrbitCamera.Orbit(DeltaYawDeg, DeltaPitchDeg);
	NoteDriftStopped(bWasDrifting);
}

void AAquariaCameraPawn::SetView(EAquariaCameraView View)
{
	OrbitCamera.SetView(View, GetViewportAspectRatio());
	OnCameraModeChanged.Broadcast();
}

EAquariaCameraView AAquariaCameraPawn::CycleView()
{
	const int32 Count = static_cast<int32>(EAquariaCameraView::Count);
	const EAquariaCameraView Next = static_cast<EAquariaCameraView>((static_cast<int32>(GetView()) + 1) % Count);
	SetView(Next);
	return Next;
}

void AAquariaCameraPawn::SetDrifting(bool bInDrifting)
{
	if (bInDrifting != IsDrifting())
	{
		OrbitCamera.SetDrifting(bInDrifting);
		OnCameraModeChanged.Broadcast();
	}
}

void AAquariaCameraPawn::NoteDriftStopped(bool bWasDrifting)
{
	if (bWasDrifting && !IsDrifting())
	{
		OnCameraModeChanged.Broadcast();
	}
}

void AAquariaCameraPawn::HandleRoomChanged()
{
	// A tank bought or sold: only the viewed one's room light stays on.
	ApplyRoomLights();
	if (const AAquariaTankActor* Tank = FocusedTank.Get())
	{
		OrbitCamera.SetObstacles(MakeObstacles(*Tank));
		ApplyCurrentState();
	}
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
	const bool bWasDrifting = IsDrifting();
	OrbitCamera.Pan(RightFraction * VisibleWidth, UpFraction * VisibleWidth);
	NoteDriftStopped(bWasDrifting);
}

void AAquariaCameraPawn::Zoom(double Steps)
{
	const bool bWasDrifting = IsDrifting();
	OrbitCamera.Zoom(Steps);
	NoteDriftStopped(bWasDrifting);
}

void AAquariaCameraPawn::ResetView()
{
	const bool bWasDrifting = IsDrifting();
	const EAquariaCameraView ViewBefore = GetView();
	OrbitCamera.ResetView(GetViewportAspectRatio());
	ApplyCurrentState();
	if (bWasDrifting || ViewBefore != GetView())
	{
		OnCameraModeChanged.Broadcast();
	}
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
