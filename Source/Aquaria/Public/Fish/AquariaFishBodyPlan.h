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

	/*
	 * The fish's art (M39). A species may have one mesh, made by Scripts/Art/Blender/MakeFish.py
	 * for a fish ArtMeshLengthCm long in the fish-local frame above, and drawn in place of the
	 * sphere and cone with a uniform scale of LengthCm / ArtMeshLengthCm (ComputeArtTransform).
	 * Its material, M_AquariaFish, bends it sideways in a wave that runs from the snout to the tail
	 * (GetArtBendFraction), from each instance's custom data: the tail phase and the sine of the
	 * tail swing, this frame's and the last's (for motion vectors). The mesh's UV channel 1 holds u
	 * along the fish (GetArtBendU). The generator keeps every vertex, bent at any phase, within the
	 * bounds above (GetMaxExtentFraction, GetMaxAxialExtentFraction, GetLevelHalfHeightCm, and
	 * GetRestingHalfHeightCm straight), so the clearances the swim keeps hold for the art; the art
	 * test checks them. The material holds the bend's constants as the scalar parameters BendHead,
	 * BendTail and BendWave (the art test checks they equal these).
	 */
	inline constexpr double ArtMeshLengthCm = 100.0;
	/** The bend per unit of sin(swing), as a fraction of length: ArtBendHeadShare at the snout, growing by ArtBendTailShare x u^2 to the tail. */
	inline constexpr double ArtBendHeadShare = 0.04;
	inline constexpr double ArtBendTailShare = 0.26;
	/** How far the wave lags from the snout to the tail tip, radians. */
	inline constexpr double ArtBendWaveRad = 2.4;
	/** An art fish's per-instance custom data. */
	inline constexpr int32 ArtCustomDataPhase = 0;
	inline constexpr int32 ArtCustomDataSwing = 1;
	inline constexpr int32 ArtCustomDataPreviousPhase = 2;
	inline constexpr int32 ArtCustomDataPreviousSwing = 3;
	/** The fish's tone (M43, GetIndividualTone): its colours multiplied by it. */
	inline constexpr int32 ArtCustomDataTone = 4;
	inline constexpr int32 ArtCustomDataCount = 5;

	/** u along the fish at a fish-local X given as a fraction of length: 0 at the snout (+0.5), 1 at the tail's tip (-0.5). */
	inline double GetArtBendU(double XFraction) { return 0.5 - XFraction; }

	/** The bend's sideways offset (fish-local +Y) at u, as a fraction of length, for a tail phase and the sine of the swing (0: straight). */
	AQUARIA_API double GetArtBendFraction(double U, double PhaseRad, double SwingSine);

	/** The sine of the shape's tail swing (0..90 degrees): an art fish's swing; a dead fish's is 0, so it lies straight. */
	AQUARIA_API double GetArtSwingSine(const FShape& Shape, bool bDead);

	/**
	 * The instance transform of an art fish: the fish's frame (as ComputeTransforms poses it) scaled
	 * by LengthCm / ArtMeshLengthCm and by the fish's own size share (M43; clamped to 0..1, so a fish
	 * is never drawn bigger than the shape the swim keeps clear).
	 */
	AQUARIA_API FTransform ComputeArtTransform(const FShape& Shape, const FPose& Pose, double SizeShare = 1.0);

	/*
	 * Each fish a little different (M43). An art fish is drawn at a share of its species' length and
	 * in a tone of its species' colours, both fixed by its id, so it keeps them through saves and
	 * loads. Presentation only: nothing simulated depends on them. The share is never above 1, so a
	 * fish stays within the bounds its species' length gives the swim (the clearances it keeps from
	 * the glass, the sand and the aquascape are its species' adult ones). Most fish are near their
	 * species' length: the share is 1 - (1 - IndividualSizeShareMin) x v^2 for v uniform in 0..1.
	 */
	inline constexpr double IndividualSizeShareMin = 0.88;
	/**
	 * The tone's range: a fish's colours multiplied by IndividualToneMin..IndividualToneMax (uniform).
	 * Little above 1, so the brightest colours (a white fin) barely clip at the albedo's 1.
	 */
	inline constexpr double IndividualToneMin = 0.88;
	inline constexpr double IndividualToneMax = 1.06;

	/** A fish's size share, IndividualSizeShareMin..1, from its id (1 for an invalid id). */
	AQUARIA_API double GetIndividualSizeShare(const FGuid& FishId);

	/** A fish's tone, IndividualToneMin..IndividualToneMax, from its id (1 for an invalid id). */
	AQUARIA_API double GetIndividualTone(const FGuid& FishId);
}
