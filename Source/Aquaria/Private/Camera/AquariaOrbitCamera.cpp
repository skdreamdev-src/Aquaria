#include "Camera/AquariaOrbitCamera.h"

namespace AquariaOrbitCameraImpl
{
	constexpr double DefaultAspectRatio = 16.0 / 9.0;
	/**
	 * Most passes of the keep-out and floor rules. They interact (the floor rule lowers the pitch,
	 * which can lengthen the arm the keep-out rule needs), but both only ever lengthen the arm or
	 * lower the pitch, so the passes settle quickly; they stop as soon as nothing changes.
	 */
	constexpr int32 MaxLimitPasses = 6;

	/** Distance along Direction from Point (inside Box) to where the ray leaves Box. */
	double RayExitDistance(const FBox& Box, const FVector& Point, const FVector& Direction)
	{
		double Exit = TNumericLimits<double>::Max();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Direction[Axis]) > UE_KINDA_SMALL_NUMBER)
			{
				const double Bound = Direction[Axis] > 0.0 ? Box.Max[Axis] : Box.Min[Axis];
				Exit = FMath::Min(Exit, (Bound - Point[Axis]) / Direction[Axis]);
			}
		}
		return FMath::Max(Exit, 0.0);
	}

	double TanHalfHorizontal(double HorizontalFovDeg)
	{
		return FMath::Tan(FMath::DegreesToRadians(0.5 * FMath::Clamp(HorizontalFovDeg, 1.0, 170.0)));
	}
}

void FAquariaOrbitCamera::Configure(const FAquariaOrbitCameraScene& InScene, const FAquariaOrbitCameraSettings& InSettings)
{
	Scene = InScene;
	Settings = InSettings;
	// Distances along rays are measured in the tank frame, so the transform must not scale.
	const FQuat Rotation = Scene.TankToWorld.GetRotation();
	const FVector Location = Scene.TankToWorld.GetLocation();
	Scene.TankToWorld = (Rotation.ContainsNaN() || Location.ContainsNaN()) ? FTransform::Identity : FTransform(Rotation.GetNormalized(), Location);
	if (Scene.DefaultFocus.ContainsNaN())
	{
		Scene.DefaultFocus = Scene.TankToWorld.GetLocation();
	}
	if (!Scene.FocusBounds.IsValid)
	{
		const FVector LocalFocus = ToTankFrame(Scene.DefaultFocus);
		Scene.FocusBounds = FBox(LocalFocus, LocalFocus);
	}
	ResetView(LastAspectRatio);
}

FVector FAquariaOrbitCamera::ToTankFrame(const FVector& WorldPoint) const
{
	return Scene.TankToWorld.InverseTransformPositionNoScale(WorldPoint);
}

void FAquariaOrbitCamera::ResetView(double AspectRatio)
{
	LastAspectRatio = SanitizeAspectRatio(AspectRatio);
	Goal = MakeDefaultState(LastAspectRatio);
	ApplyLimits(Goal);
	Current = Goal;
	bUserZoomed = false;
}

void FAquariaOrbitCamera::OnAspectRatioChanged(double AspectRatio)
{
	LastAspectRatio = SanitizeAspectRatio(AspectRatio);
	if (!bUserZoomed)
	{
		Goal.ArmCm = ComputeDefaultArm(LastAspectRatio);
		ApplyLimits(Goal);
	}
}

void FAquariaOrbitCamera::Orbit(double DeltaYawDeg, double DeltaPitchDeg)
{
	if (FMath::IsFinite(DeltaYawDeg))
	{
		const double MaxYawOffset = FMath::Clamp(Settings.MaxYawOffsetDeg, 0.0, 180.0);
		if (MaxYawOffset < 180.0)
		{
			// Clamp the offset from the front before wrapping it: a fast drag then stops at the
			// limit in the drag's direction instead of wrapping round to the opposite limit.
			const double Offset = FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, Goal.YawDeg) + DeltaYawDeg;
			Goal.YawDeg = FRotator::NormalizeAxis(Scene.FrontYawDeg + FMath::Clamp(Offset, -MaxYawOffset, MaxYawOffset));
		}
		else
		{
			Goal.YawDeg = FRotator::NormalizeAxis(Goal.YawDeg + FMath::Fmod(DeltaYawDeg, 360.0));
		}
	}
	if (FMath::IsFinite(DeltaPitchDeg))
	{
		Goal.PitchDeg += DeltaPitchDeg;
	}
	ApplyLimits(Goal);
}

void FAquariaOrbitCamera::Pan(double RightCm, double UpCm)
{
	const FVector Right = FRotator(0.0, Goal.YawDeg, 0.0).RotateVector(FVector::RightVector);
	if (FMath::IsFinite(RightCm))
	{
		Goal.Focus += Right * RightCm;
	}
	if (FMath::IsFinite(UpCm))
	{
		Goal.Focus.Z += UpCm;
	}
	ApplyLimits(Goal);
}

void FAquariaOrbitCamera::Zoom(double Steps)
{
	if (FMath::IsFinite(Steps) && Steps != 0.0)
	{
		const double Factor = FMath::Clamp(Settings.ZoomStepFactor, 0.1, 0.999);
		Goal.ArmCm *= FMath::Pow(Factor, Steps);
		bUserZoomed = true;
	}
	ApplyLimits(Goal);
}

void FAquariaOrbitCamera::Tick(double DeltaSeconds)
{
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0)
	{
		return;
	}
	const double Alpha = Settings.bInstant ? 1.0 : 1.0 - FMath::Exp(-FMath::Max(Settings.SmoothingPerSec, 0.0) * FMath::Min(DeltaSeconds, 1.0));
	Current.Focus = FMath::Lerp(Current.Focus, Goal.Focus, Alpha);
	// With a yaw limit, blend the offsets from the front so the camera never swings round behind
	// the tank (the shortest arc can cross the back when the limit is above 90 degrees).
	const double YawStep = Settings.MaxYawOffsetDeg < 180.0
		? FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, Goal.YawDeg) - FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, Current.YawDeg)
		: FMath::FindDeltaAngleDegrees(Current.YawDeg, Goal.YawDeg);
	Current.YawDeg = FRotator::NormalizeAxis(Current.YawDeg + YawStep * Alpha);
	Current.PitchDeg = FMath::Lerp(Current.PitchDeg, Goal.PitchDeg, Alpha);
	Current.ArmCm = FMath::Lerp(Current.ArmCm, Goal.ArmCm, Alpha);
	// Blending two valid states can pass through an invalid one (e.g. inside the keep-out box).
	ApplyLimits(Current);
}

void FAquariaOrbitCamera::ApplyLimits(FAquariaOrbitCameraState& State) const
{
	using namespace AquariaOrbitCameraImpl;

	if (State.Focus.ContainsNaN() || !FMath::IsFinite(State.YawDeg) || !FMath::IsFinite(State.PitchDeg) || !FMath::IsFinite(State.ArmCm))
	{
		State = MakeDefaultState(LastAspectRatio);
	}

	const double MinPitch = FMath::Min(Settings.MinPitchDeg, Settings.MaxPitchDeg);
	const double MaxPitch = FMath::Max(Settings.MinPitchDeg, Settings.MaxPitchDeg);
	const double MinArm = FMath::Max(FMath::Min(Settings.MinArmCm, Settings.MaxArmCm), 1.0);
	const double MaxArm = FMath::Max(Settings.MaxArmCm, MinArm);
	const double MaxYawOffset = FMath::Clamp(Settings.MaxYawOffsetDeg, 0.0, 180.0);
	const FBox KeepOut = Scene.KeepOutBounds.IsValid ? Scene.KeepOutBounds.ExpandBy(FMath::Max(Settings.KeepOutMarginCm, 0.0)) : FBox(ForceInit);

	const double YawOffset = FMath::Clamp(FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, State.YawDeg), -MaxYawOffset, MaxYawOffset);
	State.YawDeg = FRotator::NormalizeAxis(Scene.FrontYawDeg + YawOffset);
	// The focus stays in the water, in the tank's frame (the box turns with the tank).
	const FVector LocalFocus = Scene.FocusBounds.GetClosestPointTo(ToTankFrame(State.Focus));
	State.Focus = Scene.TankToWorld.TransformPositionNoScale(LocalFocus);
	State.PitchDeg = FMath::Clamp(State.PitchDeg, MinPitch, MaxPitch);
	State.ArmCm = FMath::Clamp(State.ArmCm, MinArm, MaxArm);

	for (int32 Pass = 0; Pass < MaxLimitPasses; ++Pass)
	{
		const double ArmBefore = State.ArmCm;
		const double PitchBefore = State.PitchDeg;
		// Outside the tank: the arm must reach past where the backward ray leaves the keep-out box
		// (tank frame; the transform does not scale, so distances are the same in the world).
		if (KeepOut.IsValid && KeepOut.IsInsideOrOn(LocalFocus))
		{
			const FVector LocalBackward = Scene.TankToWorld.InverseTransformVectorNoScale(-State.GetRotation().Vector());
			State.ArmCm = FMath::Max(State.ArmCm, RayExitDistance(KeepOut, LocalFocus, LocalBackward));
		}
		// Above the floor: the camera is at Focus.Z - Arm * sin(pitch), so pitch up is limited.
		const double Room = State.Focus.Z - Scene.FloorZ - FMath::Max(Settings.FloorMarginCm, 0.0);
		const double MaxSinPitch = FMath::Clamp(Room / FMath::Max(State.ArmCm, 1.0), -1.0, 1.0);
		const double FloorMaxPitch = FMath::RadiansToDegrees(FMath::Asin(MaxSinPitch));
		State.PitchDeg = FMath::Clamp(State.PitchDeg, MinPitch, FMath::Max(FMath::Min(MaxPitch, FloorMaxPitch), MinPitch));
		if (State.ArmCm == ArmBefore && State.PitchDeg == PitchBefore)
		{
			break;
		}
	}
}

bool FAquariaOrbitCamera::SatisfiesLimits(const FAquariaOrbitCameraState& State, double Tolerance) const
{
	// Boxes are checked in the tank's frame, the floor in world Z.
	const FVector Camera = State.GetCameraLocation();
	const FBox KeepOut = Scene.KeepOutBounds.IsValid ? Scene.KeepOutBounds.ExpandBy(FMath::Max(Settings.KeepOutMarginCm, 0.0) - Tolerance) : FBox(ForceInit);
	const bool bYawOk = FMath::Abs(FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, State.YawDeg)) <= Settings.MaxYawOffsetDeg + Tolerance;
	const bool bPitchOk = State.PitchDeg >= Settings.MinPitchDeg - Tolerance && State.PitchDeg <= Settings.MaxPitchDeg + Tolerance;
	const bool bArmOk = State.ArmCm >= Settings.MinArmCm - Tolerance;
	const bool bFocusOk = Scene.FocusBounds.ExpandBy(Tolerance).IsInsideOrOn(ToTankFrame(State.Focus));
	const bool bOutsideTank = !KeepOut.IsValid || !KeepOut.IsInside(ToTankFrame(Camera));
	const bool bAboveFloor = Camera.Z >= Scene.FloorZ + Settings.FloorMarginCm - Tolerance;
	return bYawOk && bPitchOk && bArmOk && bFocusOk && bOutsideTank && bAboveFloor;
}

double FAquariaOrbitCamera::ComputeDefaultArm(double AspectRatio) const
{
	// Framing distance is measured to the tank's front face; the focus sits mid-depth behind it.
	const double Distance = ComputeFramingDistance(Scene.FrontWidthCm, Scene.FrontHeightCm, Settings.HorizontalFovDeg, SanitizeAspectRatio(AspectRatio),
		Settings.AreaFill, Settings.MaxWidthFill, Settings.MaxHeightFill);
	return Distance + 0.5 * FMath::Max(Scene.DepthCm, 0.0);
}

FAquariaOrbitCameraState FAquariaOrbitCamera::MakeDefaultState(double AspectRatio) const
{
	FAquariaOrbitCameraState State;
	State.Focus = Scene.DefaultFocus.ContainsNaN() ? FVector::ZeroVector : Scene.DefaultFocus;
	State.YawDeg = Scene.FrontYawDeg;
	State.PitchDeg = Settings.DefaultPitchDeg;
	State.ArmCm = ComputeDefaultArm(AspectRatio);
	return State;
}

double FAquariaOrbitCamera::ComputeFramingDistance(double Width, double Height, double HorizontalFovDeg, double AspectRatio, double AreaFill, double MaxWidthFill, double MaxHeightFill)
{
	using namespace AquariaOrbitCameraImpl;

	const double TanX = TanHalfHorizontal(HorizontalFovDeg);
	const double TanY = TanX / SanitizeAspectRatio(AspectRatio);
	const double W = FMath::Max(FMath::IsFinite(Width) ? Width : 0.0, 0.0);
	const double H = FMath::Max(FMath::IsFinite(Height) ? Height : 0.0, 0.0);
	const double Area = FMath::Clamp(FMath::IsFinite(AreaFill) ? AreaFill : 0.75, 0.01, 1.0);
	const double MaxW = FMath::Clamp(FMath::IsFinite(MaxWidthFill) ? MaxWidthFill : 0.9, 0.01, 1.0);
	const double MaxH = FMath::Clamp(FMath::IsFinite(MaxHeightFill) ? MaxHeightFill : 0.9, 0.01, 1.0);

	// Covered share of the view at distance d: (W / (2 d TanX)) * (H / (2 d TanY)).
	const double ForArea = FMath::Sqrt(W * H / (4.0 * Area * TanX * TanY));
	const double ForWidth = W / (2.0 * MaxW * TanX);
	const double ForHeight = H / (2.0 * MaxH * TanY);
	return FMath::Max3(ForArea, ForWidth, ForHeight);
}

FVector2D FAquariaOrbitCamera::ComputeViewFill(double Width, double Height, double Distance, double HorizontalFovDeg, double AspectRatio)
{
	if (!(Distance > 0.0))
	{
		return FVector2D::ZeroVector;
	}
	const double TanX = AquariaOrbitCameraImpl::TanHalfHorizontal(HorizontalFovDeg);
	const double TanY = TanX / SanitizeAspectRatio(AspectRatio);
	return FVector2D(Width / (2.0 * Distance * TanX), Height / (2.0 * Distance * TanY));
}

double FAquariaOrbitCamera::SanitizeAspectRatio(double AspectRatio)
{
	return (FMath::IsFinite(AspectRatio) && AspectRatio > 0.01 && AspectRatio < 100.0) ? AspectRatio : AquariaOrbitCameraImpl::DefaultAspectRatio;
}
