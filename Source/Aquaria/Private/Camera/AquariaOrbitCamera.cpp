#include "Camera/AquariaOrbitCamera.h"

namespace AquariaOrbitCameraImpl
{
	constexpr double DefaultAspectRatio = 16.0 / 9.0;
	/**
	 * Most passes of the keep-out, other-tank and floor rules. They interact: the floor rule lowers
	 * the pitch, which changes the arm the keep-out rule needs and where the view meets another tank.
	 * The pitch only ever goes down, and the other-tank rule (M25), the only one that shortens the
	 * arm, never shortens it past this tank's keep-out exit at that pitch, so the passes settle in
	 * a few; they stop as soon as nothing changes. The camera tests check the result against
	 * SatisfiesLimits over many random moves.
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

	/** True when a camera command actually moves something (a zero or non-finite one does not stop a drift). */
	bool Moves(double Value)
	{
		return FMath::IsFinite(Value) && Value != 0.0;
	}
}

void FAquariaOrbitCamera::Configure(const FAquariaOrbitCameraScene& InScene, const FAquariaOrbitCameraSettings& InSettings)
{
	Scene = InScene;
	Scene.Obstacles.RemoveAll([](const FBox& Box) { return !Box.IsValid || Box.Min.ContainsNaN() || Box.Max.ContainsNaN(); });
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
	ChosenArmCm = Goal.ArmCm;
	ApplyGoalLimits();
	Current = Goal;
	bUserZoomed = false;
	View = EAquariaCameraView::Front;
	bDrifting = false;
}

void FAquariaOrbitCamera::OnAspectRatioChanged(double AspectRatio)
{
	LastAspectRatio = SanitizeAspectRatio(AspectRatio);
	if (!bUserZoomed)
	{
		ChosenArmCm = View == EAquariaCameraView::Front ? ComputeDefaultArm(LastAspectRatio) : MakeRawViewState(View, LastAspectRatio).ArmCm;
		ApplyGoalLimits();
	}
}

void FAquariaOrbitCamera::ApplyGoalLimits()
{
	if (FMath::IsFinite(ChosenArmCm) && ChosenArmCm > 0.0)
	{
		Goal.ArmCm = ChosenArmCm;
	}
	ApplyLimits(Goal);
}

void FAquariaOrbitCamera::SetView(EAquariaCameraView InView, double AspectRatio)
{
	LastAspectRatio = SanitizeAspectRatio(AspectRatio);
	View = InView < EAquariaCameraView::Count ? InView : EAquariaCameraView::Front;
	Goal = MakeRawViewState(View, LastAspectRatio);
	ChosenArmCm = Goal.ArmCm;
	ApplyGoalLimits();
	bUserZoomed = false;
	bDrifting = false;
}

FAquariaOrbitCameraState FAquariaOrbitCamera::MakeViewState(EAquariaCameraView InView, double AspectRatio) const
{
	FAquariaOrbitCameraState State = MakeRawViewState(InView, AspectRatio);
	ApplyLimits(State);
	return State;
}

FAquariaOrbitCameraState FAquariaOrbitCamera::MakeRawViewState(EAquariaCameraView InView, double AspectRatio) const
{
	const double Aspect = SanitizeAspectRatio(AspectRatio);
	FAquariaOrbitCameraState State = MakeDefaultState(Aspect);
	const double MinPitch = FMath::Min(Settings.MinPitchDeg, Settings.MaxPitchDeg);
	const double MaxYawOffset = FMath::Clamp(Settings.MaxYawOffsetDeg, 0.0, 180.0);
	switch (InView)
	{
	case EAquariaCameraView::Top:
		State.PitchDeg = MinPitch;
		State.ArmCm = ComputeViewArm(0.0, MinPitch, Aspect);
		break;
	case EAquariaCameraView::Left:
	case EAquariaCameraView::Right:
	{
		// A positive yaw offset puts the camera on the left of one facing the tank's front. Level,
		// so the near end is seen square and heights read true (the floor rule may lower it).
		const double Offset = InView == EAquariaCameraView::Left ? MaxYawOffset : -MaxYawOffset;
		State.YawDeg = FRotator::NormalizeAxis(Scene.FrontYawDeg + Offset);
		State.PitchDeg = FMath::Clamp(0.0, MinPitch, FMath::Max(Settings.MinPitchDeg, Settings.MaxPitchDeg));
		State.ArmCm = ComputeViewArm(Offset, State.PitchDeg, Aspect);
		break;
	}
	default:
		break;
	}
	return State;
}

void FAquariaOrbitCamera::SetDrifting(bool bInDrifting)
{
	if (bInDrifting == bDrifting)
	{
		return;
	}
	bDrifting = bInDrifting;
	if (bDrifting)
	{
		// Pick the sway up where the camera is: its offset from the front, clamped to the sway.
		const double Amplitude = FMath::Max(Settings.DriftAmplitudeDeg, 0.0);
		const double Offset = FMath::FindDeltaAngleDegrees(Scene.FrontYawDeg, Goal.YawDeg);
		DriftPhase = Amplitude > UE_KINDA_SMALL_NUMBER ? FMath::Asin(FMath::Clamp(Offset / Amplitude, -1.0, 1.0)) : 0.0;
	}
}

void FAquariaOrbitCamera::SetObstacles(const TArray<FBox>& InObstacles)
{
	Scene.Obstacles = InObstacles;
	Scene.Obstacles.RemoveAll([](const FBox& Box) { return !Box.IsValid || Box.Min.ContainsNaN() || Box.Max.ContainsNaN(); });
	// A tank gone gives the chosen arm back; one added shortens it now.
	ApplyGoalLimits();
	ApplyLimits(Current);
}

void FAquariaOrbitCamera::Orbit(double DeltaYawDeg, double DeltaPitchDeg)
{
	using namespace AquariaOrbitCameraImpl;
	if (Moves(DeltaYawDeg) || Moves(DeltaPitchDeg))
	{
		bDrifting = false;
	}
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
	ApplyGoalLimits();
}

void FAquariaOrbitCamera::Pan(double RightCm, double UpCm)
{
	using namespace AquariaOrbitCameraImpl;
	if (Moves(RightCm) || Moves(UpCm))
	{
		bDrifting = false;
	}
	const FVector Right = FRotator(0.0, Goal.YawDeg, 0.0).RotateVector(FVector::RightVector);
	const FVector Up = FRotationMatrix(Goal.GetRotation()).GetUnitAxis(EAxis::Z);
	if (FMath::IsFinite(RightCm))
	{
		Goal.Focus += Right * RightCm;
	}
	if (FMath::IsFinite(UpCm))
	{
		Goal.Focus += Up * UpCm;
	}
	ApplyGoalLimits();
}

void FAquariaOrbitCamera::Zoom(double Steps)
{
	if (AquariaOrbitCameraImpl::Moves(Steps))
	{
		bDrifting = false;
		const double Factor = FMath::Clamp(Settings.ZoomStepFactor, 0.1, 0.999);
		// From the arm shown, so a zoom always shows (in, while another tank holds the view short).
		ChosenArmCm = Goal.ArmCm * FMath::Pow(Factor, Steps);
		bUserZoomed = true;
	}
	ApplyGoalLimits();
}

void FAquariaOrbitCamera::Tick(double DeltaSeconds)
{
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0)
	{
		return;
	}
	if (bDrifting)
	{
		const double Period = FMath::Max(Settings.DriftPeriodSeconds, 1.0);
		DriftPhase = FMath::Fmod(DriftPhase + UE_TWO_PI * FMath::Min(DeltaSeconds, 1.0) / Period, UE_TWO_PI);
		Goal.YawDeg = FRotator::NormalizeAxis(Scene.FrontYawDeg + FMath::Max(Settings.DriftAmplitudeDeg, 0.0) * FMath::Sin(DriftPhase));
		ApplyGoalLimits();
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

	const double Margin = FMath::Max(Settings.KeepOutMarginCm, 0.0);
	for (int32 Pass = 0; Pass < MaxLimitPasses; ++Pass)
	{
		const double ArmBefore = State.ArmCm;
		const double PitchBefore = State.PitchDeg;
		const FVector LocalBackward = Scene.TankToWorld.InverseTransformVectorNoScale(-State.GetRotation().Vector());
		// Outside the tank: the arm must reach past where the backward ray leaves the keep-out box
		// (tank frame; the transform does not scale, so distances are the same in the world).
		double ShortestArm = MinArm;
		if (KeepOut.IsValid && KeepOut.IsInsideOrOn(LocalFocus))
		{
			ShortestArm = FMath::Max(ShortestArm, RayExitDistance(KeepOut, LocalFocus, LocalBackward));
			State.ArmCm = FMath::Max(State.ArmCm, ShortestArm);
		}
		// Clear of the other tanks (M25): the arm stops the margin short of the first one the
		// backward ray meets, but this tank's own keep-out and the minimum arm come first.
		for (const FBox& Obstacle : Scene.Obstacles)
		{
			const double Entry = RayEntryDistance(Obstacle.ExpandBy(Margin), LocalFocus, LocalBackward);
			if (Entry < State.ArmCm)
			{
				State.ArmCm = FMath::Max(Entry, ShortestArm);
			}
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
	// Neither inside another tank nor behind one, seen from the focus.
	bool bClearOfOthers = true;
	const FVector LocalFocus = ToTankFrame(State.Focus);
	const FVector LocalBackward = Scene.TankToWorld.InverseTransformVectorNoScale(-State.GetRotation().Vector());
	for (const FBox& Obstacle : Scene.Obstacles)
	{
		const FBox Expanded = Obstacle.ExpandBy(FMath::Max(Settings.KeepOutMarginCm, 0.0) - Tolerance);
		bClearOfOthers = bClearOfOthers && RayEntryDistance(Expanded, LocalFocus, LocalBackward) >= State.ArmCm - Tolerance;
	}
	return bYawOk && bPitchOk && bArmOk && bFocusOk && bOutsideTank && bAboveFloor && bClearOfOthers;
}

double FAquariaOrbitCamera::ComputeDefaultArm(double AspectRatio) const
{
	// Framing distance is measured to the tank's front face; the focus sits mid-depth behind it.
	const double Distance = ComputeFramingDistance(Scene.FrontWidthCm, Scene.FrontHeightCm, Settings.HorizontalFovDeg, SanitizeAspectRatio(AspectRatio),
		Settings.AreaFill, Settings.MaxWidthFill, Settings.MaxHeightFill);
	return Distance + 0.5 * FMath::Max(Scene.DepthCm, 0.0);
}

double FAquariaOrbitCamera::ComputeViewArm(double YawOffsetDeg, double PitchDeg, double AspectRatio) const
{
	using namespace AquariaOrbitCameraImpl;

	const double TanX = TanHalfHorizontal(Settings.HorizontalFovDeg);
	const double TanY = TanX / SanitizeAspectRatio(AspectRatio);
	const double ReachX = FMath::Clamp(FMath::IsFinite(Settings.MaxWidthFill) ? Settings.MaxWidthFill : 0.9, 0.01, 1.0) * TanX;
	const double ReachY = FMath::Clamp(FMath::IsFinite(Settings.MaxHeightFill) ? Settings.MaxHeightFill : 0.9, 0.01, 1.0) * TanY;
	const FRotator Rotation(FMath::IsFinite(PitchDeg) ? PitchDeg : Settings.DefaultPitchDeg, Scene.FrontYawDeg + (FMath::IsFinite(YawOffsetDeg) ? YawOffsetDeg : 0.0), 0.0);
	const FRotationMatrix Axes(Rotation);
	const FVector Forward = Axes.GetUnitAxis(EAxis::X);
	const FVector Right = Axes.GetUnitAxis(EAxis::Y);
	const FVector Up = Axes.GetUnitAxis(EAxis::Z);
	const FVector Half(0.5 * FMath::Max(Scene.DepthCm, 0.0), 0.5 * FMath::Max(Scene.FrontWidthCm, 0.0), 0.5 * FMath::Max(Scene.FrontHeightCm, 0.0));
	const FVector Focus = Scene.DefaultFocus.ContainsNaN() ? Scene.TankToWorld.GetLocation() : Scene.DefaultFocus;
	const FVector LocalFocus = ToTankFrame(Focus);

	// A corner at Offset from the focus is at depth Offset.Forward + Arm along the view; it is in
	// the caps when |Offset.Right| <= ReachX * depth and |Offset.Up| <= ReachY * depth.
	double Arm = 1.0;
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FVector Local = LocalFocus + FVector((Corner & 1) ? Half.X : -Half.X, (Corner & 2) ? Half.Y : -Half.Y, (Corner & 4) ? Half.Z : -Half.Z);
		const FVector Offset = Scene.TankToWorld.TransformPositionNoScale(Local) - Focus;
		const double Depth = FVector::DotProduct(Offset, Forward);
		Arm = FMath::Max(Arm, FMath::Abs(FVector::DotProduct(Offset, Right)) / ReachX - Depth);
		Arm = FMath::Max(Arm, FMath::Abs(FVector::DotProduct(Offset, Up)) / ReachY - Depth);
	}
	return Arm;
}

double FAquariaOrbitCamera::RayEntryDistance(const FBox& Box, const FVector& Point, const FVector& Direction)
{
	if (!Box.IsValid || Point.ContainsNaN() || Direction.ContainsNaN())
	{
		return TNumericLimits<double>::Max();
	}
	double Enter = 0.0;
	double Leave = TNumericLimits<double>::Max();
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (FMath::Abs(Direction[Axis]) <= UE_KINDA_SMALL_NUMBER)
		{
			// Parallel to this pair of faces: the ray is between them or misses the box.
			if (Point[Axis] < Box.Min[Axis] || Point[Axis] > Box.Max[Axis])
			{
				return TNumericLimits<double>::Max();
			}
			continue;
		}
		const double A = (Box.Min[Axis] - Point[Axis]) / Direction[Axis];
		const double B = (Box.Max[Axis] - Point[Axis]) / Direction[Axis];
		Enter = FMath::Max(Enter, FMath::Min(A, B));
		Leave = FMath::Min(Leave, FMath::Max(A, B));
		if (Leave < Enter)
		{
			return TNumericLimits<double>::Max();
		}
	}
	return Enter;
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
