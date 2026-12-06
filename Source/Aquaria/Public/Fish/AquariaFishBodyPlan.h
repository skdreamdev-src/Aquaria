#pragma once

#include "CoreMinimal.h"

/**
 * Placeholder fish body: a scaled engine sphere for the body and a scaled engine cone for the
 * tail fin, posed from a fish's position, heading, turn rate and tail phase. Pure functions, so
 * tests can check the drawn shape (not just the fish centre) against glass and obstacles.
 *
 * Fish-local frame: X forward, Y right, Z up, origin at the fish centre. All rotations (heading,
 * banking, body sway) are about points inside the body, so every drawn point stays within
 * GetMaxExtentFraction() * length of the centre.
 *
 * Engine meshes (100 cm, pivot at the centre): /Engine/BasicShapes/Sphere (radius 50) and
 * /Engine/BasicShapes/Cone (apex at +Z 50, base radius 50 at Z -50). The engine cone's tip is a
 * tiny ring rather than a point; the swim clearance margin covers the difference
 * (Aquaria.Content.EngineShapesMatchThePlaceholderPlan measures both).
 */
namespace AquariaFishBodyPlan
{
	/** Body ellipsoid length as a fraction of total length; it spans -0.22..+0.50 around the centre. */
	inline constexpr double BodyLengthFraction = 0.72;
	inline constexpr double BodyCenterFraction = 0.14;
	/** Tail fin length; the fin hinge overlaps the body slightly, the fin tip ends at about -0.49. */
	inline constexpr double TailLengthFraction = 0.32;
	inline constexpr double TailOverlapFraction = 0.05;
	/** Tail fin height as a fraction of the body height. */
	inline constexpr double TailHeightShare = 0.9;
	/** Tail fin thickness as a fraction of the body width, and its minimum. */
	inline constexpr double TailThicknessShare = 0.08;
	inline constexpr double MinTailThicknessCm = 0.05;
	/** Share of the tail swing that also turns the body (sway). */
	inline constexpr double BodySwayShare = 0.15;
	/** The tail swing lags the body sway by this phase. */
	inline constexpr double TailPhaseLagRad = 0.6;
	/** Banking into turns: roll degrees per degree/second of yaw rate, and its limit. */
	inline constexpr double BankPerYawRate = 0.08;
	inline constexpr double MaxBankDeg = 20.0;
	/** Engine basic shapes are 100 cm across. */
	inline constexpr double MeshSizeCm = 100.0;

	/** Shape parameters of one species, cm and degrees. */
	struct FShape
	{
		double LengthCm = 4.0;
		double HeightRatio = 0.25;
		double WidthRatio = 0.15;
		double TailSwingDeg = 20.0;
	};

	/** Pose of one fish in its school's frame (tank-local cm). */
	struct FPose
	{
		FVector Position = FVector::ZeroVector;
		/** Unit swim direction. */
		FVector Heading = FVector::ForwardVector;
		double YawRateDegPerSec = 0.0;
		double TailPhaseRad = 0.0;
		/** Roll on top of banking, degrees: a dead fish lies on its side. */
		double RollDeg = 0.0;
	};

	/**
	 * Instance transforms, in the pose's frame, for the body (sphere mesh) and the tail fin
	 * (cone mesh). Scale is applied only in each mesh's own space, so nothing shears.
	 */
	AQUARIA_API void ComputeTransforms(const FShape& Shape, const FPose& Pose, FTransform& OutBody, FTransform& OutTail);

	/** Where the tail fin is hinged to the body, in the pose's frame (tests: the tail stays attached). */
	AQUARIA_API FVector ComputeTailHinge(const FShape& Shape, const FPose& Pose);

	/** Full thickness of the tail fin, cm. */
	AQUARIA_API double GetTailThicknessCm(const FShape& Shape);

	/** Upper bound on the distance of any drawn point from the fish centre, as a fraction of length (any pose). */
	AQUARIA_API double GetMaxExtentFraction(const FShape& Shape);

	/**
	 * Upper bound on |x| (fish-local forward axis) of any drawn point, as a fraction of length.
	 * A fish pitched by p rises or sinks at its ends by at most this * length * |sin p|.
	 */
	AQUARIA_API double GetMaxAxialExtentFraction(const FShape& Shape);

	/** Upper bound on the vertical half-extent of the drawn fish when it swims level, cm (any banking, sway and tail swing). */
	AQUARIA_API double GetLevelHalfHeightCm(const FShape& Shape);

	/** The tail phase at which the tail fin is straight (a fish that lies still). */
	inline constexpr double StraightTailPhaseRad = TailPhaseLagRad;

	/**
	 * Upper bound on the vertical half-extent of a fish lying still, cm: level, rolled by RollDeg
	 * (0..90) and with its tail straight (StraightTailPhaseRad, no turning).
	 */
	AQUARIA_API double GetRestingHalfHeightCm(const FShape& Shape, double RollDeg);
}
