#pragma once

#include "CoreMinimal.h"

/** The camera's preset views (M25): C and the toolbar's View button go through them in this order. */
enum class EAquariaCameraView : uint8
{
	/** The default view: the tank's front, framed (as ResetView). */
	Front,
	/** From above the front, at the lowest pitch: the aquascape's layout. */
	Top,
	/** From the tank's left as one faces its front, at the yaw limit and level: how far back and how high things stand. */
	Left,
	/** From the tank's right. */
	Right,
	Count
};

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
	/** Negative looks down. The top view (M25) looks from here. */
	double MinPitchDeg = -80.0;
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
	/** Drift (M25): how far the camera sways to either side of the front, and how long one sway there and back takes. */
	double DriftAmplitudeDeg = 25.0;
	double DriftPeriodSeconds = 60.0;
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
	/**
	 * Other tanks in the room (their glass, frame and stand), tank frame (M25). The camera stays the
	 * keep-out margin outside each, and never behind one as seen from the focus: the arm stops short
	 * of the first one the view would pass through, though never inside this tank's own keep-out box.
	 * The arm chosen is kept: turned away from the tank, the camera goes back out to it.
	 */
	TArray<FBox> Obstacles;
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

	/**
	 * Moves the focus right along the camera's horizontal right and up along the camera's up, so the
	 * scene moves on screen as far as it is panned at any pitch (M25; before, up was world Z).
	 */
	void Pan(double RightCm, double UpCm);

	/** Positive steps move closer. */
	void Zoom(double Steps);

	/** Moves the current state towards the goal (frame-rate independent); straight to it when the settings say bInstant. */
	void Tick(double DeltaSeconds);

	/** Turns smoothing off (reduced motion) or back on, keeping the view where it is. */
	void SetInstant(bool bInInstant) { Settings.bInstant = bInInstant; }

	/**
	 * Sends the camera to a preset view, framed for the aspect ratio: it glides there (straight there
	 * when bInstant). Front is the default view. Stops a drift; the view's framing then follows the
	 * window's shape until the player zooms, as the default view's does.
	 */
	void SetView(EAquariaCameraView InView, double AspectRatio);

	/** Where View would send the camera, within every limit. */
	FAquariaOrbitCameraState MakeViewState(EAquariaCameraView InView, double AspectRatio) const;

	/** The view last set (Front after a reset), even if the player has moved the camera since. */
	EAquariaCameraView GetView() const { return View; }

	/**
	 * Drift (M25), for showing the aquarium off: the camera sways slowly to either side of the front
	 * (DriftAmplitudeDeg, one sway there and back in DriftPeriodSeconds), keeping its pitch, arm and
	 * focus. Any orbit, pan, zoom, view or reset stops it. Starting it picks the sway up at the
	 * camera's yaw; from further round than the sway (a side view), at the sway's nearer end, which
	 * the camera glides to (or jumps to, with bInstant).
	 */
	void SetDrifting(bool bInDrifting);
	bool IsDrifting() const { return bDrifting; }

	/** Replaces the other tanks the camera keeps clear of (tank frame), keeping the view where it can. */
	void SetObstacles(const TArray<FBox>& InObstacles);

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
	 * The shortest arm at which the whole tank (FrontWidthCm x DepthCm x FrontHeightCm round the
	 * default focus), seen from YawOffsetDeg off its front and PitchDeg looking at the default focus,
	 * stays within MaxWidthFill and MaxHeightFill of the view, in perspective: each corner's distance
	 * from the view's centre line, over its depth along the view, must stay within the caps, and only
	 * the depth grows with the arm, so each corner gives its shortest arm directly. The views other
	 * than the front use it (the default view instead frames the front face to cover AreaFill).
	 */
	double ComputeViewArm(double YawOffsetDeg, double PitchDeg, double AspectRatio) const;

	/** Distance along Direction from Point to where the ray enters Box; infinite when it misses (0 when Point is inside). */
	static double RayEntryDistance(const FBox& Box, const FVector& Point, const FVector& Direction);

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
	/** A view's state before the limits: its yaw, pitch and framed arm. */
	FAquariaOrbitCameraState MakeRawViewState(EAquariaCameraView InView, double AspectRatio) const;
	/** The goal within the limits, its arm worked out again from the chosen one. */
	void ApplyGoalLimits();

	FAquariaOrbitCameraSettings Settings;
	FAquariaOrbitCameraScene Scene;
	FAquariaOrbitCameraState Goal;
	FAquariaOrbitCameraState Current;
	double LastAspectRatio = 16.0 / 9.0;
	bool bUserZoomed = false;
	/**
	 * The arm the player (zooming) or the view chose, before the limits. Each move works the goal's
	 * arm out again from it, so the arm another tank or the keep-out rule changed comes back once the
	 * camera has turned away (M25).
	 */
	double ChosenArmCm = 0.0;
	EAquariaCameraView View = EAquariaCameraView::Front;
	bool bDrifting = false;
	/** Where the drift is in its sway, radians: the yaw offset is DriftAmplitudeDeg * sin(DriftPhase). */
	double DriftPhase = 0.0;
};
