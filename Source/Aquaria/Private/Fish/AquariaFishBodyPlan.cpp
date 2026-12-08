#include "Fish/AquariaFishBodyPlan.h"

namespace AquariaFishBodyPlanImpl
{
	FRotator MakeFishRotation(const AquariaFishBodyPlan::FPose& Pose)
	{
		using namespace AquariaFishBodyPlan;
		const FVector Heading = Pose.Heading.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FRotator Rotation = Heading.Rotation();
		const double YawRate = FMath::IsFinite(Pose.YawRateDegPerSec) ? Pose.YawRateDegPerSec : 0.0;
		const double ExtraRoll = FMath::IsFinite(Pose.RollDeg) ? FMath::Clamp(Pose.RollDeg, -90.0, 90.0) : 0.0;
		Rotation.Roll = FMath::Clamp(YawRate * BankPerYawRate, -MaxBankDeg, MaxBankDeg) + ExtraRoll;
		return Rotation;
	}

	double TailHingeX(const AquariaFishBodyPlan::FShape& Shape)
	{
		using namespace AquariaFishBodyPlan;
		return (BodyCenterFraction - 0.5 * BodyLengthFraction + TailOverlapFraction) * Shape.LengthCm;
	}
}

void AquariaFishBodyPlan::ComputeTransforms(const FShape& Shape, const FPose& Pose, FTransform& OutBody, FTransform& OutTail)
{
	using namespace AquariaFishBodyPlanImpl;

	const double Length = Shape.LengthCm;
	const double Phase = FMath::IsFinite(Pose.TailPhaseRad) ? Pose.TailPhaseRad : 0.0;
	// Rotation and translation only: the fish frame never carries scale.
	const FTransform FishFrame(MakeFishRotation(Pose), Pose.Position);

	// Body: the sphere scaled to an ellipsoid, swaying slightly about its own centre.
	const FVector BodyScale = FVector(BodyLengthFraction * Length, Shape.WidthRatio * Length, Shape.HeightRatio * Length) / MeshSizeCm;
	const double BodyYaw = FMath::Sin(Phase) * Shape.TailSwingDeg * BodySwayShare;
	const FTransform BodyLocal(FRotator(0.0, BodyYaw, 0.0), FVector(BodyCenterFraction * Length, 0.0, 0.0), BodyScale);
	OutBody = BodyLocal * FishFrame;

	// Tail: the cone turned so its apex points forward (+Z to +X), swung about the hinge at the
	// rear of the body. Composition applies left to right: mesh space, swing, hinge, fish frame.
	const double TailLength = TailLengthFraction * Length;
	const FVector TailScale = FVector(TailHeightShare * Shape.HeightRatio * Length, FMath::Max(0.08 * Shape.WidthRatio * Length, 0.05), TailLength) / MeshSizeCm;
	const FQuat ConeToFish = FRotator(-90.0, 0.0, 0.0).Quaternion();
	const FTransform ConeLocal(ConeToFish, FVector(-0.5 * TailLength, 0.0, 0.0), TailScale);
	const FTransform Swing(FRotator(0.0, FMath::Sin(Phase - TailPhaseLagRad) * Shape.TailSwingDeg, 0.0));
	const FTransform Hinge(FVector(TailHingeX(Shape), 0.0, 0.0));
	OutTail = ConeLocal * Swing * Hinge * FishFrame;
}

FVector AquariaFishBodyPlan::ComputeTailHinge(const FShape& Shape, const FPose& Pose)
{
	using namespace AquariaFishBodyPlanImpl;
	const FTransform FishFrame(MakeFishRotation(Pose), Pose.Position);
	return FishFrame.TransformPosition(FVector(TailHingeX(Shape), 0.0, 0.0));
}

double AquariaFishBodyPlan::GetTailThicknessCm(const FShape& Shape)
{
	return FMath::Max(TailThicknessShare * Shape.WidthRatio * Shape.LengthCm, MinTailThicknessCm);
}

double AquariaFishBodyPlan::GetMaxExtentFraction(const FShape& Shape)
{
	using namespace AquariaFishBodyPlanImpl;
	const double Length = FMath::Max(Shape.LengthCm, UE_KINDA_SMALL_NUMBER);
	// Body: every point lies within the largest semi-axis of the body centre, whatever the sway.
	const double BodyReach = BodyCenterFraction + FMath::Max3(0.5 * BodyLengthFraction, 0.5 * Shape.HeightRatio, 0.5 * Shape.WidthRatio);
	// Tail fin swung by up to 90 degrees about its hinge h (behind the centre): a fin point
	// (x, y, z) has x in [-T, 0], |y| <= t/2 and |z| <= F, so
	// |hinge + R(x, y, z)|^2 <= (|h| + T)^2 + F^2 + (t/2)(t/2 + 2|h|).
	const double Hinge = FMath::Abs(TailHingeX(Shape)) / Length;
	const double HalfThickness = 0.5 * GetTailThicknessCm(Shape) / Length;
	const double FinHalfHeight = 0.5 * TailHeightShare * Shape.HeightRatio;
	const double TailReach = FMath::Sqrt(FMath::Square(Hinge + TailLengthFraction) + FMath::Square(FinHalfHeight) + HalfThickness * (HalfThickness + 2.0 * Hinge));
	return FMath::Max(BodyReach, TailReach);
}

double AquariaFishBodyPlan::GetMaxAxialExtentFraction(const FShape& Shape)
{
	using namespace AquariaFishBodyPlanImpl;
	const double Length = FMath::Max(Shape.LengthCm, UE_KINDA_SMALL_NUMBER);
	const double Body = BodyCenterFraction + FMath::Max3(0.5 * BodyLengthFraction, 0.5 * Shape.HeightRatio, 0.5 * Shape.WidthRatio);
	const double Tail = FMath::Abs(TailHingeX(Shape)) / Length + FMath::Sqrt(FMath::Square(TailLengthFraction) + FMath::Square(0.5 * GetTailThicknessCm(Shape) / Length));
	return FMath::Max(Body, Tail);
}

double AquariaFishBodyPlan::GetLevelHalfHeightCm(const FShape& Shape)
{
	// A level fish banked by up to MaxBankDeg: a point at (y, z) across the fish rises by at most
	// |y| sin(bank) + |z|. Body sway and tail swing widen y.
	const double Length = Shape.LengthCm;
	const double SinBank = FMath::Sin(FMath::DegreesToRadians(MaxBankDeg));
	const double SwingRad = FMath::DegreesToRadians(FMath::Clamp(Shape.TailSwingDeg, 0.0, 90.0));
	const double SwayRad = BodySwayShare * SwingRad;
	// Body ellipsoid swayed about its centre: |y| <= sqrt((a sin(sway))^2 + b^2).
	const double SemiLength = 0.5 * BodyLengthFraction * Length;
	const double BodyY = FMath::Sqrt(FMath::Square(SemiLength * FMath::Sin(SwayRad)) + FMath::Square(0.5 * Shape.WidthRatio * Length));
	const double BodyZ = 0.5 * Shape.HeightRatio * Length;
	// Tail fin swung about its hinge.
	const double TailY = TailLengthFraction * Length * FMath::Sin(SwingRad) + 0.5 * GetTailThicknessCm(Shape);
	const double TailZ = 0.5 * TailHeightShare * Shape.HeightRatio * Length;
	return FMath::Max(BodyY * SinBank + BodyZ, TailY * SinBank + TailZ);
}

double AquariaFishBodyPlan::GetRestingHalfHeightCm(const FShape& Shape, double RollDeg)
{
	// Rolled by r, a point at (y, z) across the fish is at height y sin(r) + z cos(r) at most.
	// With the tail straight only the body sways, by sin(StraightTailPhaseRad) of its full sway.
	const double Length = Shape.LengthCm;
	const double Roll = FMath::DegreesToRadians(FMath::Clamp(FMath::IsFinite(RollDeg) ? FMath::Abs(RollDeg) : 0.0, 0.0, 90.0));
	const double SinRoll = FMath::Sin(Roll);
	const double CosRoll = FMath::Cos(Roll);
	const double SwayRad = FMath::Abs(FMath::Sin(StraightTailPhaseRad)) * BodySwayShare * FMath::DegreesToRadians(FMath::Clamp(Shape.TailSwingDeg, 0.0, 90.0));
	const double SemiLength = 0.5 * BodyLengthFraction * Length;
	const double BodyY = FMath::Sqrt(FMath::Square(SemiLength * FMath::Sin(SwayRad)) + FMath::Square(0.5 * Shape.WidthRatio * Length));
	const double BodyZ = 0.5 * Shape.HeightRatio * Length;
	const double TailY = 0.5 * GetTailThicknessCm(Shape);
	const double TailZ = 0.5 * TailHeightShare * Shape.HeightRatio * Length;
	return FMath::Max(BodyY * SinRoll + BodyZ * CosRoll, TailY * SinRoll + TailZ * CosRoll);
}

double AquariaFishBodyPlan::GetArtBendFraction(double U, double PhaseRad, double SwingSine)
{
	if (!FMath::IsFinite(U) || !FMath::IsFinite(PhaseRad) || !FMath::IsFinite(SwingSine))
	{
		return 0.0;
	}
	return SwingSine * (ArtBendHeadShare + ArtBendTailShare * U * U) * FMath::Sin(PhaseRad - ArtBendWaveRad * U);
}

double AquariaFishBodyPlan::GetArtSwingSine(const FShape& Shape, bool bDead)
{
	if (bDead || !FMath::IsFinite(Shape.TailSwingDeg))
	{
		return 0.0;
	}
	return FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(Shape.TailSwingDeg, 0.0, 90.0)));
}

FTransform AquariaFishBodyPlan::ComputeArtTransform(const FShape& Shape, const FPose& Pose, double SizeShare)
{
	using namespace AquariaFishBodyPlanImpl;
	const double Share = FMath::IsFinite(SizeShare) ? FMath::Clamp(SizeShare, 0.0, 1.0) : 1.0;
	const double Scale = FMath::IsFinite(Shape.LengthCm) ? FMath::Max(Shape.LengthCm, 0.0) * Share / ArtMeshLengthCm : 0.0;
	return FTransform(MakeFishRotation(Pose), Pose.Position, FVector(Scale));
}

namespace AquariaFishBodyPlanImpl
{
	/**
	 * Two values in 0..1 from a fish's id, independent of each other: the two halves of the id's
	 * MurmurHash3 (x86, 32-bit, seed 0, over its four words A, B, C, D as 16 little-endian bytes).
	 * Written out here, not the engine's GetTypeHash or HashCombine, so a fish keeps its size and
	 * tone whatever engine version builds the game.
	 */
	void IndividualDraws(const FGuid& FishId, double& OutSize, double& OutTone)
	{
		auto RotateLeft = [](uint32 Value, int32 Bits) { return (Value << Bits) | (Value >> (32 - Bits)); };
		uint32 Hash = 0u;
		for (uint32 Word : { FishId.A, FishId.B, FishId.C, FishId.D })
		{
			Word *= 0xcc9e2d51u;
			Word = RotateLeft(Word, 15);
			Word *= 0x1b873593u;
			Hash ^= Word;
			Hash = RotateLeft(Hash, 13);
			Hash = Hash * 5u + 0xe6546b64u;
		}
		Hash ^= 16u;  // the length in bytes
		Hash ^= Hash >> 16;
		Hash *= 0x85ebca6bu;
		Hash ^= Hash >> 13;
		Hash *= 0xc2b2ae35u;
		Hash ^= Hash >> 16;
		OutSize = static_cast<double>(Hash & 0xFFFFu) / 65535.0;
		OutTone = static_cast<double>(Hash >> 16) / 65535.0;
	}
}

double AquariaFishBodyPlan::GetIndividualSizeShare(const FGuid& FishId)
{
	if (!FishId.IsValid())
	{
		return 1.0;
	}
	double Size = 0.0;
	double Tone = 0.0;
	AquariaFishBodyPlanImpl::IndividualDraws(FishId, Size, Tone);
	return 1.0 - (1.0 - IndividualSizeShareMin) * Size * Size;
}

double AquariaFishBodyPlan::GetIndividualTone(const FGuid& FishId)
{
	if (!FishId.IsValid())
	{
		return 1.0;
	}
	double Size = 0.0;
	double Tone = 0.0;
	AquariaFishBodyPlanImpl::IndividualDraws(FishId, Size, Tone);
	return IndividualToneMin + (IndividualToneMax - IndividualToneMin) * Tone;
}
