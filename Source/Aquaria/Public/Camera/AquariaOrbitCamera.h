#pragma once

#include "CoreMinimal.h"

/** Tuning for the aquarium orbit camera. Angles in degrees, lengths in cm. */
struct AQUARIA_API FAquariaOrbitCameraSettings
{
	/** Horizontal field of view; the camera keeps it fixed for every window shape. */
	double HorizontalFovDeg = 55.0;
	/** Framing: the tank's front should cover this share of the view area... */
	double AreaFill = 0.75;
	/** ...without covering more than these shares of the view width and height. */
	double MaxWidthFill = 0.9;
	double MaxHeightFill = 0.9;
	/** The camera stays within this many degrees of the tank's front. */
	double MaxYawOffsetDeg = 80.0;
	/** Negative looks down. */
	double MinPitchDeg = -70.0;
	double MaxPitchDeg = 10.0;
	double DefaultPitchDeg = -8.0;
	double MinArmCm = 60.0;
	double MaxArmCm = 800.0;
	/** The camera keeps this far from the tank's glass and frame. */
	double KeepOutMarginCm = 10.0;
	/** The camera keeps this far above the room floor. */
	double FloorMarginCm = 20.0;
	/** How fast the view follows input: higher is snappier (per second). */
	double SmoothingPerSec = 12.0;
	/** Reduced motion (M24): the view goes straight to the goal on the next tick instead of gliding. */
	bool bInstant = false;
	/** Each zoom step scales the arm length by this factor. */
	double ZoomStepFactor = 0.9;
};

/**
 * The tank as the camera sees it, cm. The boxes are in the tank's own frame, so a tank turned to
 * any yaw keeps tight limits; TankToWorld places them in the world.
 */
struct AQUARIA_API FAquariaOrbitCameraScene
{
	/** Tank frame to world: rotation and location only (the camera ignores any scale). */
	FTransform TankToWorld = FTransform::Identity;
	/** Box the focus point stays in (normally the water volume), tank frame. */
	FBox FocusBounds = FBox(FVector(-50.0), FVector(50.0));
	/** Box the camera stays out of (the tank's glass, frame and stand; the margin is added), tank frame. */
	FBox KeepOutBounds = FBox(FVector(-60.0), FVector(60.0));
	/** World Z of the room floor. */
	double FloorZ = -1.0e6;
	/** Focus of the default view, world space. */
	FVector DefaultFocus = FVector::ZeroVector;
	/** Yaw from which the tank is seen from the front. */
	double FrontYawDeg = 0.0;
	/** The tank's front face, framed by the default view, and its depth (front to back). */
	double FrontWidthCm = 120.0;
	double FrontHeightCm = 50.0;
	double DepthCm = 45.0;
};

/** Where the camera looks from: a focus point, yaw and pitch around it, and the arm length. */
struct AQUARIA_API FAquariaOrbitCameraState
{
	FVector Focus = FVector::ZeroVector;
	double YawDeg = 0.0;
	/** Negative looks down. */
	double PitchDeg = 0.0;
	double ArmCm = 200.0;

	FRotator GetRotation() const { return FRotator(PitchDeg, YawDeg, 0.0); }
	/** The focus moved back along the view direction by the arm length. */
	FVector GetCameraLocation() const { return Focus - GetRotation().Vector() * ArmCm; }
};

/**
 * Orbit, pan and zoom around one aquarium, with the default view framing the tank's front.
 * Pure math with no engine objects, so every camera rule is unit-tested; AAquariaCameraPawn
 * applies the result.
 *
 * Input changes the goal state; Tick() moves the current state towards it smoothly. Both
 * states always satisfy the limits: yaw near the front, pitch range, arm range, focus inside the
 * water, camera outside the tank (plus margin) and above the floor.
 */
class AQUARIA_API FAquariaOrbitCamera
{
public:
	void Configure(const FAquariaOrbitCameraScene& InScene, const FAquariaOrbitCameraSettings& InSettings);

	/** Default view for the aspect ratio (width / height): front of the tank, framed. Snaps without smoothing. */
	void ResetView(double AspectRatio);

	/** Re-frames for a new window shape, unless the player has zoomed since the last reset. */
	void OnAspectRatioChanged(double AspectRatio);

	void Orbit(double DeltaYawDeg, double DeltaPitchDeg);

	/** Moves the focus right along the camera's horizontal right and up along world Z (the view plane only at zero pitch). */
	void Pan(double RightCm, double UpCm);

	/** Positive steps move closer. */
	void Zoom(double Steps);

	/** Moves the current state towards the goal (frame-rate independent); straight to it when the settings say bInstant. */
	void Tick(double DeltaSeconds);

	/** Turns smoothing off (reduced motion) or back on, keeping the view where it is. */
	void SetInstant(bool bInInstant) { Settings.bInstant = bInInstant; }

	const FAquariaOrbitCameraState& GetCurrent() const { return Current; }
	const FAquariaOrbitCameraState& GetGoal() const { return Goal; }
	const FAquariaOrbitCameraSettings& GetSettings() const { return Settings; }
	const FAquariaOrbitCameraScene& GetScene() const { return Scene; }
	bool HasUserZoomed() const { return bUserZoomed; }

	/** Makes State satisfy every limit (non-finite values reset to the default view). */
	void ApplyLimits(FAquariaOrbitCameraState& State) const;

	/** A world point in the tank's frame. */
	FVector ToTankFrame(const FVector& WorldPoint) const;

	/** True if State satisfies every limit within Tolerance. */
	bool SatisfiesLimits(const FAquariaOrbitCameraState& State, double Tolerance = 0.01) const;

	/** Arm length of the default view for an aspect ratio. */
	double ComputeDefaultArm(double AspectRatio) const;

	/**
	 * Distance from a view-facing rectangle (Width x Height, centred on the view axis) at which
	 * it covers AreaFill of the view, capped so it covers at most MaxWidthFill of the view width
	 * and MaxHeightFill of the height. HorizontalFovDeg is fixed; AspectRatio = width / height.
	 */
	static double ComputeFramingDistance(double Width, double Height, double HorizontalFovDeg, double AspectRatio, double AreaFill, double MaxWidthFill, double MaxHeightFill);

	/** Share of the view (width, height) that a view-facing rectangle at Distance covers. */
	static FVector2D ComputeViewFill(double Width, double Height, double Distance, double HorizontalFovDeg, double AspectRatio);

	/** A usable aspect ratio: AspectRatio if finite and positive, else 16:9. */
	static double SanitizeAspectRatio(double AspectRatio);

private:
	FAquariaOrbitCameraState MakeDefaultState(double AspectRatio) const;

	FAquariaOrbitCameraSettings Settings;
	FAquariaOrbitCameraScene Scene;
	FAquariaOrbitCameraState Goal;
	FAquariaOrbitCameraState Current;
	double LastAspectRatio = 16.0 / 9.0;
	bool bUserZoomed = false;
};
