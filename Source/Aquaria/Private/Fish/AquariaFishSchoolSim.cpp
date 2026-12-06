#include "Fish/AquariaFishSchoolSim.h"

namespace AquariaFishSchoolImpl
{
	// Steering weights (presentation tuning, not simulation data).
	constexpr double WeightTarget = 1.0;
	constexpr double WeightBand = 2.0;
	constexpr double WeightSeparation = 1.6;
	constexpr double WeightAlignment = 0.8;
	constexpr double WeightCohesion = 0.9;
	constexpr double WeightWalls = 3.5;
	constexpr double WeightObstacles = 3.5;
	/** Schooling pull while chasing food, as a share of the normal weights. */
	constexpr double FeedingSchoolShare = 0.2;
	/** Hovering fish barely pursue their target and drift towards level. */
	constexpr double HoverTargetShare = 0.15;
	constexpr double HoverVerticalShare = 0.3;
	constexpr double LookAheadSeconds = 0.6;
	constexpr double MaxPitchDeg = 35.0;
	/** Feeding fish within this distance of their feeding point turn to face the pellet. */
	constexpr double FaceFoodDistanceCm = 3.0;
	/** Pellets landing on a surface whose normal has at least this Z settle; steeper surfaces shed them. */
	constexpr double SettleNormalZ = 0.5;
	/** Pellets are dropped at least this far from the glass. */
	constexpr double PelletGlassInsetCm = 1.0;
	constexpr double YawRateSmoothingPerSec = 6.0;
	constexpr int32 SpawnAttempts = 32;
	constexpr int32 CorrectionRounds = 4;
	/** A fish this close to a surface (glass, substrate, water surface, obstacle) is touching it: it slides along it. */
	constexpr double ContactMarginCm = 0.25;
	constexpr double TwoPi = 2.0 * UE_DOUBLE_PI;

	double RandRange(FRandomStream& Random, double Min, double Max)
	{
		return Min + (Max - Min) * static_cast<double>(Random.FRand());
	}

	/** Murmur3-style mix of a seed and a value: well-mixed and platform-independent. */
	uint32 MixSeed(uint32 Seed, uint32 Value)
	{
		uint32 Hash = Seed ^ (Value + 0x9E3779B9u + (Seed << 6) + (Seed >> 2));
		Hash ^= Hash >> 16;
		Hash *= 0x85EBCA6Bu;
		Hash ^= Hash >> 13;
		Hash *= 0xC2B2AE35u;
		Hash ^= Hash >> 16;
		return Hash;
	}

	/** Seed for one fish from all 128 bits of its id (GetTypeHash(FGuid) is not stable across engine versions). */
	uint32 MixGuid(uint32 Seed, const FGuid& Id)
	{
		return MixSeed(MixSeed(MixSeed(MixSeed(Seed, Id.A), Id.B), Id.C), Id.D);
	}

	FVector ClosestPointOnSegment(const FVector& A, const FVector& B, const FVector& Point)
	{
		const FVector AB = B - A;
		const double LengthSquared = AB.SizeSquared();
		if (LengthSquared <= UE_KINDA_SMALL_NUMBER)
		{
			return A;
		}
		const double T = FMath::Clamp(FVector::DotProduct(Point - A, AB) / LengthSquared, 0.0, 1.0);
		return A + AB * T;
	}

	double YawOf(const FVector& Direction, double Fallback)
	{
		return (FMath::Abs(Direction.X) + FMath::Abs(Direction.Y) > UE_KINDA_SMALL_NUMBER) ? FMath::Atan2(Direction.Y, Direction.X) : Fallback;
	}

	FVector DirectionFromYawPitch(double Yaw, double Pitch)
	{
		const double CosPitch = FMath::Cos(Pitch);
		return FVector(CosPitch * FMath::Cos(Yaw), CosPitch * FMath::Sin(Yaw), FMath::Sin(Pitch));
	}

	/** Unit direction with |Z| <= MaxSinPitch, keeping the yaw of Direction (or of Fallback when Direction is vertical or zero). */
	FVector ClampPitch(const FVector& Direction, const FVector& Fallback, double MaxSinPitch)
	{
		FVector Result = Direction.GetSafeNormal();
		if (Result.IsNearlyZero())
		{
			Result = Fallback.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		}
		const double MaxZ = FMath::Clamp(MaxSinPitch, 0.0, 1.0);
		if (FMath::Abs(Result.Z) <= MaxZ)
		{
			return Result;
		}
		const double Yaw = YawOf(Result, YawOf(Fallback, 0.0));
		const double Pitch = FMath::Asin(MaxZ) * (Result.Z > 0.0 ? 1.0 : -1.0);
		return DirectionFromYawPitch(Yaw, Pitch);
	}

	/** Distance from Point to the segment [A, B]. */
	double DistanceToSegment(const FVector& Point, const FVector& A, const FVector& B)
	{
		return FVector::Dist(Point, ClosestPointOnSegment(A, B, Point));
	}

	FBox InsetHorizontally(const FBox& Box, double Inset)
	{
		FVector Min = Box.Min;
		FVector Max = Box.Max;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double Available = 0.5 * (Max[Axis] - Min[Axis]);
			const double Amount = FMath::Clamp(Inset, 0.0, FMath::Max(Available, 0.0));
			Min[Axis] += Amount;
			Max[Axis] -= Amount;
		}
		return FBox(Min, Max);
	}

	double SanitizedValue(double Value, double Fallback, double Min, double Max)
	{
		return FMath::Clamp(FMath::IsFinite(Value) ? Value : Fallback, Min, Max);
	}

	FAquariaSwimProfile Sanitized(const FAquariaSwimProfile& In)
	{
		FAquariaSwimProfile Out = In;
		Out.BodyLengthCm = SanitizedValue(In.BodyLengthCm, 4.0, 0.5, 60.0);
		Out.BodyHeightRatio = SanitizedValue(In.BodyHeightRatio, 0.25, 0.05, 0.6);
		Out.BodyWidthRatio = SanitizedValue(In.BodyWidthRatio, 0.15, 0.05, 0.6);
		Out.TailSwingDeg = SanitizedValue(In.TailSwingDeg, 20.0, 0.0, 45.0);
		Out.CruiseSpeedCmPerSec = SanitizedValue(In.CruiseSpeedCmPerSec, 6.0, 0.1, 200.0);
		Out.MaxSpeedCmPerSec = SanitizedValue(In.MaxSpeedCmPerSec, 15.0, Out.CruiseSpeedCmPerSec, 400.0);
		Out.TurnRateDegPerSec = SanitizedValue(In.TurnRateDegPerSec, 180.0, 10.0, 1080.0);
		Out.SchoolingWeight = SanitizedValue(In.SchoolingWeight, 0.0, 0.0, 1.0);
		const double MinFraction = SanitizedValue(In.MinHeightFraction, 0.0, 0.0, 1.0);
		const double MaxFraction = SanitizedValue(In.MaxHeightFraction, 1.0, 0.0, 1.0);
		Out.MinHeightFraction = FMath::Min(MinFraction, MaxFraction);
		Out.MaxHeightFraction = FMath::Max(MinFraction, MaxFraction);
		Out.WanderRadiusCm = SanitizedValue(In.WanderRadiusCm, 30.0, 1.0, 1000.0);
		Out.TailBeatHz = SanitizedValue(In.TailBeatHz, 3.0, 0.0, 20.0);
		Out.HoverTendency = SanitizedValue(In.HoverTendency, 0.0, 0.0, 1.0);
		return Out;
	}

	/** Shrinks Bounds by Horizontal (X, Y) and Vertical (Z); an axis too small collapses to its centre. */
	FBox ShrinkBounds(const FBox& Bounds, double Horizontal, double Vertical)
	{
		FVector Min = Bounds.Min + FVector(Horizontal, Horizontal, Vertical);
		FVector Max = Bounds.Max - FVector(Horizontal, Horizontal, Vertical);
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Min[Axis] > Max[Axis])
			{
				const double Center = 0.5 * (Bounds.Min[Axis] + Bounds.Max[Axis]);
				Min[Axis] = Center;
				Max[Axis] = Center;
			}
		}
		return FBox(Min, Max);
	}
}

// ---------------------------------------------------------------------------------------------
// FAquariaSwimProfile

AquariaFishBodyPlan::FShape FAquariaSwimProfile::GetShape() const
{
	AquariaFishBodyPlan::FShape Shape;
	Shape.LengthCm = BodyLengthCm;
	Shape.HeightRatio = BodyHeightRatio;
	Shape.WidthRatio = BodyWidthRatio;
	Shape.TailSwingDeg = TailSwingDeg;
	return Shape;
}

double FAquariaSwimProfile::GetClearanceCm() const
{
	return AquariaFishBodyPlan::GetMaxExtentFraction(GetShape()) * BodyLengthCm + ClearanceMarginCm;
}

double FAquariaSwimProfile::GetVerticalClearanceCm() const
{
	return AquariaFishBodyPlan::GetLevelHalfHeightCm(GetShape()) + ClearanceMarginCm;
}

double FAquariaSwimProfile::GetAxialReachCm() const
{
	return AquariaFishBodyPlan::GetMaxAxialExtentFraction(GetShape()) * BodyLengthCm;
}

double FAquariaSwimProfile::GetMouthReachCm() const
{
	return (AquariaFishBodyPlan::BodyCenterFraction + 0.5 * AquariaFishBodyPlan::BodyLengthFraction) * BodyLengthCm;
}

double FAquariaSwimProfile::GetEatRadiusCm() const
{
	return FMath::Max(1.0, 0.25 * BodyLengthCm);
}

AquariaFishBodyPlan::FPose FAquariaFishSchoolSim::FFish::GetPose() const
{
	AquariaFishBodyPlan::FPose Pose;
	Pose.Position = Position;
	Pose.Heading = Heading;
	Pose.YawRateDegPerSec = YawRateDegPerSec;
	Pose.TailPhaseRad = TailPhaseRad;
	Pose.RollDeg = RollDeg;
	return Pose;
}

// ---------------------------------------------------------------------------------------------
// Setup

FAquariaFishSchoolSim::FAquariaFishSchoolSim()
	: SwimBounds(FVector(-10.0), FVector(10.0))
	, FoodArea(FVector(-10.0), FVector(10.0))
{
	SchoolRandom.Initialize(0);
	FoodRandom.Initialize(0);
}

void FAquariaFishSchoolSim::Configure(const FBox& InSwimBounds, const FBox& InFoodArea, TArray<FAquariaSwimProfile> InProfiles, TArray<FAquariaSwimObstacle> InObstacles, uint32 Seed)
{
	using namespace AquariaFishSchoolImpl;

	const bool bSwimBoundsUsable = InSwimBounds.IsValid && !InSwimBounds.Min.ContainsNaN() && !InSwimBounds.Max.ContainsNaN();
	SwimBounds = bSwimBoundsUsable ? InSwimBounds : FBox(FVector(-10.0), FVector(10.0));
	const bool bFoodAreaUsable = InFoodArea.IsValid && !InFoodArea.Min.ContainsNaN() && !InFoodArea.Max.ContainsNaN();
	FoodArea = bFoodAreaUsable ? InFoodArea : SwimBounds;

	Obstacles = SanitizedObstacles(MoveTemp(InObstacles));

	Profiles.Reset(InProfiles.Num());
	Derived.Reset(InProfiles.Num());
	for (const FAquariaSwimProfile& InProfile : InProfiles)
	{
		const FAquariaSwimProfile& Profile = Profiles.Add_GetRef(Sanitized(InProfile));
		FDerived& Values = Derived.AddDefaulted_GetRef();
		Values.Clearance = Profile.GetClearanceCm();
		Values.VerticalClearance = Profile.GetVerticalClearanceCm();
		Values.AxialReach = Profile.GetAxialReachCm();
		Values.MouthReach = Profile.GetMouthReachCm();
		Values.EatRadius = Profile.GetEatRadiusCm();
		// Far enough to turn away at full speed: about 1.2 turning radii.
		const double TurnRateRad = FMath::DegreesToRadians(Profile.TurnRateDegPerSec);
		Values.AvoidDistance = FMath::Clamp(1.2 * Profile.MaxSpeedCmPerSec / TurnRateRad, 2.0, 20.0);
		Values.ClearedBounds = ShrinkBounds(SwimBounds, Values.Clearance, Values.VerticalClearance);
		Values.TargetBounds = InsetHorizontally(Values.ClearedBounds, Settings.TargetInsetCm);
		const double Height = Values.ClearedBounds.Max.Z - Values.ClearedBounds.Min.Z;
		Values.HeightBand = FVector2D(Values.ClearedBounds.Min.Z + Height * Profile.MinHeightFraction, Values.ClearedBounds.Min.Z + Height * Profile.MaxHeightFraction);
	}

	Fish.Reset();
	Pellets.Reset();
	PelletQueue.Reset();
	Stats = FStats();
	NextPelletId = 1;
	BaseSeed = Seed;
	SchoolRandom.Initialize(static_cast<int32>(MixSeed(Seed, 0x5C4001u)));
	FoodRandom.Initialize(static_cast<int32>(MixSeed(Seed, 0xF00Du)));

	SchoolTargets.SetNum(Profiles.Num());
	SchoolRetargetSeconds.SetNum(Profiles.Num());
	for (int32 Index = 0; Index < Profiles.Num(); ++Index)
	{
		SchoolTargets[Index] = RandomPointInBand(SchoolRandom, Index);
		SchoolRetargetSeconds[Index] = RandRange(SchoolRandom, Settings.SchoolRetargetMinSeconds, Settings.SchoolRetargetMaxSeconds);
	}
}

int32 FAquariaFishSchoolSim::SetObstacles(TArray<FAquariaSwimObstacle> InObstacles)
{
	Obstacles = SanitizedObstacles(MoveTemp(InObstacles));
	int32 Moved = 0;
	for (FFish& OneFish : Fish)
	{
		if (OneFish.bHidden)
		{
			continue;
		}
		if (OneFish.bDead)
		{
			// A dead fish an item now covers moves to a free spot and sinks from there.
			if (!IsValidFishPosition(OneFish.ProfileIndex, OneFish.Position))
			{
				const FVector2D Band = GetDeadBand(OneFish.ProfileIndex);
				OneFish.Position = RandomPointInBand(OneFish.Random, OneFish.ProfileIndex);
				OneFish.Position.Z = FMath::Clamp(OneFish.Position.Z, Band.X, Band.Y);
				++Moved;
			}
			continue;
		}
		// The same corrections as after every substep.
		bool bMoved = ApplyHardConstraints(OneFish);
		if (!IsValidFishPosition(OneFish.ProfileIndex, OneFish.Position))
		{
			// Pushing out can fail where the push points into the glass or the floor (a fish right
			// under a new item): the fish then moves to a free spot in its band.
			OneFish.Position = RandomPointInBand(OneFish.Random, OneFish.ProfileIndex);
			OneFish.Speed = 0.0;
			bMoved = true;
		}
		if (bMoved)
		{
			OneFish.ProgressAnchor = OneFish.Position;
			++Moved;
		}
		LimitPitch(OneFish);
		OneFish.Heading = OneFish.Heading.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		PickWanderTarget(OneFish);
	}
	const double PelletRadius = FMath::Max(Settings.PelletRadiusCm, 0.0);
	for (FPellet& Pellet : Pellets)
	{
		// A pellet a new item covers goes on top of the item, so it is not hidden inside it.
		for (int32 Round = 0; Round < AquariaFishSchoolImpl::CorrectionRounds; ++Round)
		{
			bool bLifted = false;
			for (const FAquariaSwimObstacle& Obstacle : Obstacles)
			{
				const FVector Closest = AquariaFishSchoolImpl::ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Pellet.Position);
				const double MinDistance = Obstacle.RadiusCm + PelletRadius;
				if (FVector::Dist(Pellet.Position, Closest) < MinDistance - UE_KINDA_SMALL_NUMBER)
				{
					const FVector Top = FMath::Abs(Obstacle.PointA.Z - Obstacle.PointB.Z) > UE_KINDA_SMALL_NUMBER
						? (Obstacle.PointA.Z > Obstacle.PointB.Z ? Obstacle.PointA : Obstacle.PointB)
						: Closest;
					Pellet.Position = FVector(Pellet.Position.X, Pellet.Position.Y, Top.Z) + FVector::UpVector * MinDistance;
					bLifted = true;
				}
			}
			if (!bLifted)
			{
				break;
			}
		}
		// Every pellet sinks again, so it settles on what is under it now.
		Pellet.bSettled = false;
	}
	return Moved;
}

TArray<FAquariaSwimObstacle> FAquariaFishSchoolSim::SanitizedObstacles(TArray<FAquariaSwimObstacle> InObstacles)
{
	InObstacles.RemoveAll([](const FAquariaSwimObstacle& Obstacle)
	{
		return Obstacle.PointA.ContainsNaN() || Obstacle.PointB.ContainsNaN() || !FMath::IsFinite(Obstacle.RadiusCm) || Obstacle.RadiusCm < 0.0;
	});
	return InObstacles;
}

int32 FAquariaFishSchoolSim::AddFish(const FGuid& FishId, int32 ProfileIndex)
{
	using namespace AquariaFishSchoolImpl;

	if (!Profiles.IsValidIndex(ProfileIndex) || Fish.Num() >= FMath::Max(Settings.MaxFish, 0))
	{
		return INDEX_NONE;
	}
	const FAquariaSwimProfile& Profile = Profiles[ProfileIndex];

	FFish NewFish;
	NewFish.FishId = FishId;
	NewFish.ProfileIndex = ProfileIndex;
	NewFish.Random.Initialize(static_cast<int32>(MixGuid(BaseSeed, FishId)));
	NewFish.Position = RandomPointInBand(NewFish.Random, ProfileIndex);
	const double Yaw = RandRange(NewFish.Random, 0.0, TwoPi);
	NewFish.Heading = FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0);
	NewFish.SpeedVariation = RandRange(NewFish.Random, 0.85, 1.15);
	NewFish.Speed = Profile.CruiseSpeedCmPerSec * NewFish.SpeedVariation;
	NewFish.TailPhaseRad = RandRange(NewFish.Random, 0.0, TwoPi);
	NewFish.ProgressAnchor = NewFish.Position;
	PickWanderTarget(NewFish);
	return Fish.Add(MoveTemp(NewFish));
}

// ---------------------------------------------------------------------------------------------
// Stepping

void FAquariaFishSchoolSim::Tick(double DeltaSeconds)
{
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0)
	{
		return;
	}
	const double FrameSeconds = FMath::Min(DeltaSeconds, FMath::Max(Settings.MaxFrameSeconds, UE_KINDA_SMALL_NUMBER));
	const double MaxSubstep = FMath::Max(Settings.MaxSubstepSeconds, 1.0 / 480.0);
	const int32 Substeps = FMath::Max(1, FMath::CeilToInt32(FrameSeconds / MaxSubstep));
	const double Dt = FrameSeconds / Substeps;
	for (int32 Step = 0; Step < Substeps; ++Step)
	{
		Substep(Dt);
	}
}

void FAquariaFishSchoolSim::Substep(double Dt)
{
	++Stats.Substeps;
	Stats.FishSubsteps += GetSwimmingCount();

	UpdatePellets(Dt);
	UpdateSchoolTargets(Dt);
	for (int32 Index = 0; Index < Fish.Num(); ++Index)
	{
		if (Fish[Index].IsSwimming())
		{
			UpdateFeeding(Index, Dt);
		}
	}

	// Steering reads positions from the start of the substep, so fish order does not matter.
	TArray<FVector, TInlineAllocator<64>> Desired;
	Desired.SetNum(Fish.Num());
	for (int32 Index = 0; Index < Fish.Num(); ++Index)
	{
		Desired[Index] = Fish[Index].IsSwimming() ? ComputeDesiredDirection(Index) : FVector::ZeroVector;
	}

	for (int32 Index = 0; Index < Fish.Num(); ++Index)
	{
		FFish& Agent = Fish[Index];
		if (Agent.bHidden)
		{
			continue;
		}
		if (Agent.bDead)
		{
			UpdateDeadFish(Agent, Dt);
			continue;
		}
		const FFish Before = Agent;

		Steer(Agent, Desired[Index], Dt);
		if (ApplyHardConstraints(Agent))
		{
			++Stats.ConstraintClamps;
			++Agent.ConstraintClamps;
		}
		if (!IsValidFishPosition(Agent.ProfileIndex, Agent.Position) && IsValidFishPosition(Before.ProfileIndex, Before.Position))
		{
			// Wedged: keep the last valid spot and let the fish turn before moving again.
			++Stats.ConstraintReverts;
			const FVector NewHeading = Agent.Heading;
			Agent.Position = Before.Position;
			Agent.Heading = NewHeading;
			Agent.Speed = 0.0;
		}
		LimitPitch(Agent);

		if (!IsFishFinite(Agent))
		{
			++Stats.InvalidStateRecoveries;
			Agent = Before;
			Agent.Speed = 0.0;
			Agent.YawRateDegPerSec = 0.0;
			if (!IsFishFinite(Agent))
			{
				Agent.Position = Derived[Agent.ProfileIndex].ClearedBounds.GetCenter();
				Agent.Heading = FVector::ForwardVector;
				Agent.TailPhaseRad = 0.0;
				Agent.WanderTarget = Agent.Position;
			}
		}

		TryEatClaimedPellet(Index);
		UpdateWanderAndHover(Agent, Dt);
	}
}

void FAquariaFishSchoolSim::UpdatePellets(double Dt)
{
	using namespace AquariaFishSchoolImpl;

	const double Radius = FMath::Max(Settings.PelletRadiusCm, 0.0);
	const double FloorZ = FoodArea.Min.Z + Radius;
	const FBox Inside = InsetHorizontally(FoodArea, Radius);
	for (FPellet& Pellet : Pellets)
	{
		Pellet.AgeSeconds += Dt;
		if (Pellet.bSettled)
		{
			Pellet.SettledSeconds += Dt;
			continue;
		}

		Pellet.Position.Z -= FMath::Max(Settings.PelletSinkSpeedCmPerSec, 0.0) * Dt;
		// Land on aquascape items and pipes: settle on gentle tops, slide off steep sides.
		for (const FAquariaSwimObstacle& Obstacle : Obstacles)
		{
			const FVector Closest = ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Pellet.Position);
			const FVector Offset = Pellet.Position - Closest;
			const double Distance = Offset.Size();
			const double MinDistance = Obstacle.RadiusCm + Radius;
			if (Distance < MinDistance)
			{
				const FVector Normal = Distance > UE_KINDA_SMALL_NUMBER ? Offset / Distance : FVector::UpVector;
				Pellet.Position = Closest + Normal * MinDistance;
				if (Normal.Z >= SettleNormalZ)
				{
					Pellet.bSettled = true;
				}
			}
		}
		Pellet.Position.X = FMath::Clamp(Pellet.Position.X, Inside.Min.X, Inside.Max.X);
		Pellet.Position.Y = FMath::Clamp(Pellet.Position.Y, Inside.Min.Y, Inside.Max.Y);
		if (Pellet.Position.Z <= FloorZ)
		{
			Pellet.Position.Z = FloorZ;
			Pellet.bSettled = true;
		}
	}

	for (int32 Index = Pellets.Num() - 1; Index >= 0; --Index)
	{
		const FPellet& Pellet = Pellets[Index];
		if (Pellet.bMeal)
		{
			// Food the simulation counted as eaten never fades as waste; one nobody reached in
			// time is eaten unseen.
			if (Pellet.AgeSeconds > Settings.PelletMaxAgeSeconds)
			{
				RemovePellet(Index);
				++Stats.PelletsEatenUnseen;
			}
		}
		else if (Pellet.SettledSeconds > Settings.PelletSettledLifetimeSeconds || Pellet.AgeSeconds > Settings.PelletMaxAgeSeconds)
		{
			RemovePellet(Index);
			++Stats.PelletsExpired;
		}
	}
	DropQueuedPellets();
}

void FAquariaFishSchoolSim::UpdateSchoolTargets(double Dt)
{
	using namespace AquariaFishSchoolImpl;

	for (int32 Index = 0; Index < Profiles.Num(); ++Index)
	{
		if (Profiles[Index].SchoolingWeight <= 0.0)
		{
			continue;
		}
		SchoolRetargetSeconds[Index] -= Dt;
		if (SchoolRetargetSeconds[Index] <= 0.0)
		{
			SchoolTargets[Index] = RandomPointInBand(SchoolRandom, Index);
			SchoolRetargetSeconds[Index] = RandRange(SchoolRandom, Settings.SchoolRetargetMinSeconds, Settings.SchoolRetargetMaxSeconds);
		}
	}
}

void FAquariaFishSchoolSim::UpdateFeeding(int32 FishIndex, double Dt)
{
	FFish& Agent = Fish[FishIndex];
	if (Agent.OwnedPellets <= 0)
	{
		StopChasing(Agent);
		return;
	}

	int32 PelletIndex = Agent.TargetPelletId != 0 ? FindPelletIndex(Agent.TargetPelletId) : INDEX_NONE;
	if (PelletIndex != INDEX_NONE && Pellets[PelletIndex].Owner != FishIndex)
	{
		PelletIndex = INDEX_NONE;
	}
	if (PelletIndex != INDEX_NONE)
	{
		Agent.ChaseSeconds += Dt;
		if (Agent.ChaseSeconds > Settings.ChaseTimeoutSeconds || !CanReachPellet(Agent, Pellets[PelletIndex]))
		{
			// Too slow, or out of reach (sunk below a mid-water fish): another fish eats it, so a
			// meal never lingers as waste and the chase always ends.
			StopChasing(Agent);
			HandOffPellet(PelletIndex);
			PelletIndex = INDEX_NONE;
		}
	}
	else
	{
		StopChasing(Agent);
	}

	if (PelletIndex == INDEX_NONE && Agent.OwnedPellets > 0)
	{
		// The nearest owned pellet it can reach; owned pellets it cannot reach go to other fish.
		// Downward, so a removal does not move the pellets still to visit.
		uint32 BestId = 0;
		double BestDistanceSquared = TNumericLimits<double>::Max();
		for (int32 Index = Pellets.Num() - 1; Index >= 0; --Index)
		{
			const FPellet& Pellet = Pellets[Index];
			if (Pellet.Owner != FishIndex)
			{
				continue;
			}
			if (!CanReachPellet(Agent, Pellet))
			{
				HandOffPellet(Index);
				continue;
			}
			const double DistanceSquared = FVector::DistSquared(Agent.Position, Pellet.Position);
			if (DistanceSquared <= BestDistanceSquared)
			{
				BestDistanceSquared = DistanceSquared;
				BestId = Pellet.PelletId;
			}
		}
		if (BestId != 0)
		{
			Agent.TargetPelletId = BestId;
			Agent.ChaseSeconds = 0.0;
			Agent.Activity = EFishActivity::Feed;
		}
	}
}

FVector FAquariaFishSchoolSim::ComputeDesiredDirection(int32 FishIndex) const
{
	using namespace AquariaFishSchoolImpl;

	const FFish& Agent = Fish[FishIndex];
	const FAquariaSwimProfile& Profile = Profiles[Agent.ProfileIndex];
	const FDerived& Values = Derived[Agent.ProfileIndex];
	const FBox& Bounds = Values.ClearedBounds;
	const bool bHovering = Agent.Activity == EFishActivity::Hover;

	FVector Desire = FVector::ZeroVector;

	// Target: the feeding point for a claimed pellet, or the wander target blended with the school target.
	const int32 PelletIndex = Agent.TargetPelletId != 0 ? FindPelletIndex(Agent.TargetPelletId) : INDEX_NONE;
	const bool bFeeding = PelletIndex != INDEX_NONE;
	const FVector Target = bFeeding ? GetFeedingPoint(Agent.ProfileIndex, Pellets[PelletIndex].Position) : GetEffectiveTarget(Agent);
	const FVector ToTarget = Target - Agent.Position;
	const double TargetDistance = ToTarget.Size();
	FVector TargetDirection = TargetDistance > UE_KINDA_SMALL_NUMBER ? ToTarget / TargetDistance : FVector::ZeroVector;
	if (bFeeding && TargetDistance < FaceFoodDistanceCm)
	{
		// Close to the feeding point: turn to face the pellet so the mouth reaches it.
		const FVector ToFood = (Pellets[PelletIndex].Position - Agent.Position).GetSafeNormal();
		const double FaceShare = 1.0 - TargetDistance / FaceFoodDistanceCm;
		TargetDirection = (TargetDirection * (1.0 - FaceShare) + ToFood * FaceShare).GetSafeNormal();
	}
	{
		const double Weight = (bHovering && !bFeeding) ? HoverTargetShare * WeightTarget : WeightTarget;
		const double Urgency = bFeeding ? 1.0 : FMath::Min(1.0, TargetDistance / 4.0);
		Desire += TargetDirection * (Weight * Urgency);
	}

	// Height band (feeding fish may leave it).
	if (!bFeeding)
	{
		const FVector2D& Band = Values.HeightBand;
		if (Agent.Position.Z < Band.X)
		{
			Desire.Z += WeightBand * FMath::Min(1.0, (Band.X - Agent.Position.Z) / 5.0);
		}
		else if (Agent.Position.Z > Band.Y)
		{
			Desire.Z -= WeightBand * FMath::Min(1.0, (Agent.Position.Z - Band.Y) / 5.0);
		}
	}

	// Separation from all fish; alignment and cohesion with the same species.
	FVector Separation = FVector::ZeroVector;
	FVector HeadingSum = FVector::ZeroVector;
	FVector PositionSum = FVector::ZeroVector;
	int32 Neighbours = 0;
	const double NeighbourRadius = 5.0 * Profile.BodyLengthCm;
	for (int32 Other = 0; Other < Fish.Num(); ++Other)
	{
		if (Other == FishIndex || Fish[Other].bHidden)
		{
			continue;
		}
		// Fish keep clear of a dead fish but do not school with it.
		const FFish& OtherFish = Fish[Other];
		const FVector Offset = Agent.Position - OtherFish.Position;
		const double Distance = Offset.Size();
		const double SeparationRadius = 0.6 * (Profile.BodyLengthCm + Profiles[OtherFish.ProfileIndex].BodyLengthCm) + 1.0;
		if (Distance < SeparationRadius)
		{
			const FVector Away = Distance > UE_KINDA_SMALL_NUMBER ? Offset / Distance : FVector(FishIndex < Other ? 1.0 : -1.0, 0.0, 0.0);
			Separation += Away * (1.0 - Distance / SeparationRadius);
		}
		if (OtherFish.ProfileIndex == Agent.ProfileIndex && !OtherFish.bDead && Distance < NeighbourRadius)
		{
			HeadingSum += OtherFish.Heading;
			PositionSum += OtherFish.Position;
			++Neighbours;
		}
	}
	Desire += Separation * WeightSeparation;
	if (Neighbours > 0 && Profile.SchoolingWeight > 0.0)
	{
		const double SchoolShare = Profile.SchoolingWeight * (bFeeding ? FeedingSchoolShare : 1.0);
		Desire += HeadingSum.GetSafeNormal() * (WeightAlignment * SchoolShare);
		const FVector ToCentroid = PositionSum / Neighbours - Agent.Position;
		const double CentroidDistance = ToCentroid.Size();
		if (CentroidDistance > UE_KINDA_SMALL_NUMBER)
		{
			Desire += ToCentroid / CentroidDistance * (WeightCohesion * SchoolShare * FMath::Min(1.0, CentroidDistance / (2.0 * Profile.BodyLengthCm)));
		}
	}

	// Glass: repulsion from nearby side faces, now and a little ahead. While feeding, a face the
	// food is close to repels less, so fish can reach pellets near the glass; wandering fish count
	// as arrived well before the glass. (Substrate and surface are handled by the pitch limit,
	// which lets bottom dwellers settle close to the sand.)
	const double Avoid = Values.AvoidDistance;
	const FVector Ahead = Agent.Position + Agent.Heading * (Agent.Speed * LookAheadSeconds);
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		const double TargetLowShare = bFeeding ? FMath::Clamp((Target[Axis] - Bounds.Min[Axis]) / Avoid, 0.0, 1.0) : 1.0;
		const double TargetHighShare = bFeeding ? FMath::Clamp((Bounds.Max[Axis] - Target[Axis]) / Avoid, 0.0, 1.0) : 1.0;
		for (int32 Sample = 0; Sample < 2; ++Sample)
		{
			const FVector& Point = Sample == 0 ? Agent.Position : Ahead;
			const double SampleWeight = WeightWalls * (Sample == 0 ? 1.0 : 0.5);
			const double Low = Point[Axis] - Bounds.Min[Axis];
			const double High = Bounds.Max[Axis] - Point[Axis];
			if (Low < Avoid)
			{
				Desire[Axis] += FMath::Square(1.0 - FMath::Max(Low, 0.0) / Avoid) * SampleWeight * TargetLowShare;
			}
			if (High < Avoid)
			{
				Desire[Axis] -= FMath::Square(1.0 - FMath::Max(High, 0.0) / Avoid) * SampleWeight * TargetHighShare;
			}
		}
	}

	// Obstacles: radial repulsion near their grown surface, now and ahead.
	for (const FAquariaSwimObstacle& Obstacle : Obstacles)
	{
		const double TargetShare = bFeeding ? FMath::Clamp((DistanceToObstacle(Obstacle, Target) - Values.Clearance) / Avoid, 0.0, 1.0) : 1.0;
		for (int32 Sample = 0; Sample < 2; ++Sample)
		{
			const FVector& Point = Sample == 0 ? Agent.Position : Ahead;
			const FVector Offset = Point - ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Point);
			const double Gap = Offset.Size() - (Obstacle.RadiusCm + Values.Clearance);
			if (Gap < Avoid)
			{
				const FVector Away = Offset.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				Desire += Away * (FMath::Square(1.0 - FMath::Max(Gap, 0.0) / Avoid) * WeightObstacles * TargetShare * (Sample == 0 ? 1.0 : 0.5));
			}
		}
	}

	if (bHovering && !bFeeding)
	{
		Desire.Z *= HoverVerticalShare;
	}
	// Touching a surface, the fish wants only what it can do: the part of its desire that points
	// into the surface goes, so it turns to slide along it. Wedged where every way it wants leads
	// into one (between two obstacles and the sand, say), it turns to back out along their normals.
	FVector NormalSum = FVector::ZeroVector;
	const FVector Slid = SlideAlongContacts(Agent.ProfileIndex, Agent.Position, Desire, &NormalSum);
	if (Slid.Size() < 0.05 * Desire.Size() && !NormalSum.IsNearlyZero())
	{
		return NormalSum.GetSafeNormal() * Desire.Size();
	}
	return Slid;
}

FVector FAquariaFishSchoolSim::SlideAlongContacts(int32 ProfileIndex, const FVector& Position, const FVector& Vector, FVector* OutNormalSum) const
{
	using namespace AquariaFishSchoolImpl;

	const FDerived& Values = Derived[ProfileIndex];
	const FBox& Bounds = Values.ClearedBounds;
	TArray<FVector, TInlineAllocator<8>> Normals;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (Position[Axis] - Bounds.Min[Axis] < ContactMarginCm)
		{
			FVector Normal = FVector::ZeroVector;
			Normal[Axis] = 1.0;
			Normals.Add(Normal);
		}
		if (Bounds.Max[Axis] - Position[Axis] < ContactMarginCm)
		{
			FVector Normal = FVector::ZeroVector;
			Normal[Axis] = -1.0;
			Normals.Add(Normal);
		}
	}
	for (const FAquariaSwimObstacle& Obstacle : Obstacles)
	{
		const FVector Offset = Position - ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Position);
		if (Offset.Size() - (Obstacle.RadiusCm + Values.Clearance) < ContactMarginCm)
		{
			Normals.Add(Offset.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
		}
	}
	if (OutNormalSum)
	{
		*OutNormalSum = FVector::ZeroVector;
		for (const FVector& Normal : Normals)
		{
			*OutNormalSum += Normal;
		}
	}

	// Remove the part pointing into each surface touched; a few rounds settle where two meet.
	FVector Result = Vector;
	for (int32 Round = 0; Round < CorrectionRounds; ++Round)
	{
		bool bChanged = false;
		for (const FVector& Normal : Normals)
		{
			const double Into = FVector::DotProduct(Result, Normal);
			if (Into < 0.0)
			{
				Result -= Normal * Into;
				bChanged = true;
			}
		}
		if (!bChanged)
		{
			break;
		}
	}
	return Result;
}

double FAquariaFishSchoolSim::ComputeTargetSpeed(const FFish& InFish) const
{
	const FAquariaSwimProfile& Profile = Profiles[InFish.ProfileIndex];
	// A weak fish swims slower (at least MinVigorSpeedShare of its pace).
	const double MinShare = FMath::Clamp(Settings.MinVigorSpeedShare, 0.0, 1.0);
	const double VigorShare = MinShare + (1.0 - MinShare) * FMath::Clamp(InFish.Vigor, 0.0, 1.0);
	if (InFish.TargetPelletId != 0)
	{
		const int32 PelletIndex = FindPelletIndex(InFish.TargetPelletId);
		if (PelletIndex != INDEX_NONE)
		{
			// Arrive: slow down near the feeding point so the fish stops there instead of overshooting.
			const double Distance = FVector::Dist(InFish.Position, GetFeedingPoint(InFish.ProfileIndex, Pellets[PelletIndex].Position));
			return FMath::Min(0.75 * Profile.MaxSpeedCmPerSec * VigorShare, Settings.ArriveRatePerSec * Distance + 0.1 * Profile.CruiseSpeedCmPerSec);
		}
	}
	if (InFish.Activity == EFishActivity::Hover)
	{
		return 0.1 * Profile.CruiseSpeedCmPerSec;
	}
	return FMath::Min(Profile.CruiseSpeedCmPerSec * InFish.SpeedVariation * VigorShare, Profile.MaxSpeedCmPerSec);
}

void FAquariaFishSchoolSim::Steer(FFish& InFish, const FVector& DesiredDirection, double Dt) const
{
	using namespace AquariaFishSchoolImpl;

	const FAquariaSwimProfile& Profile = Profiles[InFish.ProfileIndex];

	// Turn yaw and pitch separately, each limited by the turn rate. Turning in these two angles
	// never passes through vertical, so the fish never flips round in one step.
	const FVector OldHeading = InFish.Heading.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const double OldYaw = YawOf(OldHeading, 0.0);
	const double OldPitch = FMath::Asin(FMath::Clamp(OldHeading.Z, -1.0, 1.0));
	const FVector Goal = DesiredDirection.IsNearlyZero() ? OldHeading : DesiredDirection.GetSafeNormal();
	const double MaxPitch = FMath::Asin(FMath::Min(GetMaxSinPitchAt(InFish.ProfileIndex, InFish.Position.Z), FMath::Sin(FMath::DegreesToRadians(MaxPitchDeg))));
	const double GoalYaw = YawOf(Goal, OldYaw);
	const double GoalPitch = FMath::Clamp(FMath::Asin(FMath::Clamp(Goal.Z, -1.0, 1.0)), -MaxPitch, MaxPitch);

	const double MaxTurn = FMath::DegreesToRadians(Profile.TurnRateDegPerSec) * Dt;
	const double DeltaYaw = FMath::Clamp(FMath::FindDeltaAngleRadians(OldYaw, GoalYaw), -MaxTurn, MaxTurn);
	const double DeltaPitch = FMath::Clamp(GoalPitch - OldPitch, -MaxTurn, MaxTurn);
	const double NewPitch = FMath::Clamp(OldPitch + DeltaPitch, -MaxPitch, MaxPitch);
	InFish.Heading = DirectionFromYawPitch(OldYaw + DeltaYaw, NewPitch);

	const double YawRate = FMath::RadiansToDegrees(DeltaYaw) / Dt;
	const double Smoothing = 1.0 - FMath::Exp(-YawRateSmoothingPerSec * Dt);
	InFish.YawRateDegPerSec = FMath::Lerp(InFish.YawRateDegPerSec, YawRate, Smoothing);

	const double TargetSpeed = ComputeTargetSpeed(InFish);
	const double MaxSpeedChange = FMath::Max(10.0, 2.0 * Profile.MaxSpeedCmPerSec) * Dt;
	InFish.Speed = FMath::Clamp(InFish.Speed + FMath::Clamp(TargetSpeed - InFish.Speed, -MaxSpeedChange, MaxSpeedChange), 0.0, Profile.MaxSpeedCmPerSec);
	// The move slides along what the fish touches: it never swims into it, so the hard constraints
	// do not have to turn it away, and its turn towards the way out builds up step by step.
	InFish.Position += SlideAlongContacts(InFish.ProfileIndex, InFish.Position, InFish.Heading * (InFish.Speed * Dt));

	const double BeatScale = 0.4 + 0.6 * FMath::Clamp(InFish.Speed / FMath::Max(Profile.CruiseSpeedCmPerSec, 0.1), 0.0, 2.0);
	InFish.TailPhaseRad = FMath::Fmod(InFish.TailPhaseRad + TwoPi * Profile.TailBeatHz * BeatScale * Dt, TwoPi);
}

bool FAquariaFishSchoolSim::ApplyHardConstraints(FFish& InFish) const
{
	const FDerived& Values = Derived[InFish.ProfileIndex];
	const FBox& Bounds = Values.ClearedBounds;
	const FVector Start = InFish.Position;

	// A few rounds settle conflicts between obstacles and glass; the bounds clamp runs last so
	// containment in the box always holds.
	for (int32 Round = 0; Round < AquariaFishSchoolImpl::CorrectionRounds; ++Round)
	{
		const FVector Pushed = PushOutOfObstacles(InFish.Position, Values.Clearance);
		const FVector PushDirection = Pushed - InFish.Position;
		if (!PushDirection.IsNearlyZero())
		{
			// Remove the part of the heading that points into the obstacle (slide along it).
			const FVector Normal = PushDirection.GetSafeNormal();
			const double Into = FVector::DotProduct(InFish.Heading, Normal);
			if (Into < 0.0)
			{
				InFish.Heading -= Normal * Into;
			}
			InFish.Position = Pushed;
		}

		bool bClampedBox = false;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (InFish.Position[Axis] < Bounds.Min[Axis])
			{
				InFish.Position[Axis] = Bounds.Min[Axis];
				InFish.Heading[Axis] = FMath::Max(InFish.Heading[Axis], 0.0);
				bClampedBox = true;
			}
			else if (InFish.Position[Axis] > Bounds.Max[Axis])
			{
				InFish.Position[Axis] = Bounds.Max[Axis];
				InFish.Heading[Axis] = FMath::Min(InFish.Heading[Axis], 0.0);
				bClampedBox = true;
			}
		}
		if (PushDirection.IsNearlyZero() && !bClampedBox)
		{
			break;
		}
	}
	return !InFish.Position.Equals(Start, 1e-9);
}

void FAquariaFishSchoolSim::LimitPitch(FFish& InFish) const
{
	using namespace AquariaFishSchoolImpl;

	// A heading that lost all its components (swam straight into a corner) turns sideways.
	const FVector Fallback(-InFish.Heading.Y, InFish.Heading.X, 0.0);
	const double MaxSin = FMath::Min(GetMaxSinPitchAt(InFish.ProfileIndex, InFish.Position.Z), FMath::Sin(FMath::DegreesToRadians(MaxPitchDeg)));
	InFish.Heading = ClampPitch(InFish.Heading, Fallback.IsNearlyZero() ? FVector::RightVector : Fallback, MaxSin);
}

void FAquariaFishSchoolSim::TryEatClaimedPellet(int32 FishIndex)
{
	FFish& Agent = Fish[FishIndex];
	if (Agent.TargetPelletId == 0)
	{
		return;
	}
	const int32 PelletIndex = FindPelletIndex(Agent.TargetPelletId);
	if (PelletIndex == INDEX_NONE || Pellets[PelletIndex].Owner != FishIndex)
	{
		Agent.TargetPelletId = 0;
		Agent.ChaseSeconds = 0.0;
		return;
	}
	const FDerived& Values = Derived[Agent.ProfileIndex];
	const FVector Mouth = Agent.Position + Agent.Heading * Values.MouthReach;
	if (AquariaFishSchoolImpl::DistanceToSegment(Pellets[PelletIndex].Position, Agent.Position, Mouth) <= Values.EatRadius)
	{
		RemovePellet(PelletIndex);
		++Agent.PelletsEaten;
		++Stats.PelletsEaten;
		if (Agent.OwnedPellets == 0)
		{
			Agent.Activity = EFishActivity::Wander;
			PickWanderTarget(Agent);
		}
	}
}

void FAquariaFishSchoolSim::UpdateWanderAndHover(FFish& InFish, double Dt)
{
	using namespace AquariaFishSchoolImpl;

	if (InFish.TargetPelletId != 0)
	{
		InFish.ProgressAnchor = InFish.Position;
		InFish.ProgressSeconds = 0.0;
		return;
	}
	if (InFish.Activity == EFishActivity::Feed)
	{
		InFish.Activity = EFishActivity::Wander;
	}

	const FAquariaSwimProfile& Profile = Profiles[InFish.ProfileIndex];
	InFish.RetargetSeconds -= Dt;
	if (InFish.Activity == EFishActivity::Hover)
	{
		InFish.ProgressAnchor = InFish.Position;
		InFish.ProgressSeconds = 0.0;
		InFish.HoverSeconds -= Dt;
		if (InFish.HoverSeconds <= 0.0)
		{
			InFish.Activity = EFishActivity::Wander;
			PickWanderTarget(InFish);
		}
		return;
	}

	const double ArriveDistance = FMath::Max(3.0, Profile.BodyLengthCm);
	if (InFish.RetargetSeconds <= 0.0 || FVector::Dist(InFish.Position, GetEffectiveTarget(InFish)) < ArriveDistance)
	{
		// A weak fish rests more often than its species does.
		const double HoverChance = FMath::Max(Profile.HoverTendency, (1.0 - FMath::Clamp(InFish.Vigor, 0.0, 1.0)) * Settings.WeakHoverChance);
		if (static_cast<double>(InFish.Random.FRand()) < HoverChance)
		{
			InFish.Activity = EFishActivity::Hover;
			InFish.HoverSeconds = RandRange(InFish.Random, 1.5, 5.0);
		}
		PickWanderTarget(InFish);
		InFish.ProgressAnchor = InFish.Position;
		InFish.ProgressSeconds = 0.0;
		return;
	}

	// Stuck detection: pinned between avoidance and its target, the fish picks a new target.
	InFish.ProgressSeconds += Dt;
	if (InFish.ProgressSeconds >= Settings.StuckWindowSeconds)
	{
		if (FVector::Dist(InFish.Position, InFish.ProgressAnchor) < Settings.StuckDistanceCm)
		{
			++Stats.StuckRetargets;
			++InFish.StuckRetargets;
			PickWanderTarget(InFish);
		}
		InFish.ProgressAnchor = InFish.Position;
		InFish.ProgressSeconds = 0.0;
	}
}

void FAquariaFishSchoolSim::PickWanderTarget(FFish& InFish)
{
	using namespace AquariaFishSchoolImpl;

	const FAquariaSwimProfile& Profile = Profiles[InFish.ProfileIndex];
	const FDerived& Values = Derived[InFish.ProfileIndex];
	const FBox& Box = Values.TargetBounds;
	const double Radius = Profile.WanderRadiusCm;

	FVector Target;
	Target.X = FMath::Clamp(InFish.Position.X + RandRange(InFish.Random, -Radius, Radius), Box.Min.X, Box.Max.X);
	Target.Y = FMath::Clamp(InFish.Position.Y + RandRange(InFish.Random, -Radius, Radius), Box.Min.Y, Box.Max.Y);
	Target.Z = FMath::Clamp(RandRange(InFish.Random, Values.HeightBand.X, Values.HeightBand.Y), Box.Min.Z, Box.Max.Z);
	if (GetObstacleGap(Target, Values.Clearance) < 0.0)
	{
		Target = MakeValidPosition(InFish.ProfileIndex, Target, Box);
	}
	InFish.WanderTarget = Target;
	InFish.RetargetSeconds = RandRange(InFish.Random, 3.0, 8.0);
	InFish.SpeedVariation = RandRange(InFish.Random, 0.85, 1.15);
}

FVector FAquariaFishSchoolSim::GetEffectiveTarget(const FFish& InFish) const
{
	const double Schooling = Profiles[InFish.ProfileIndex].SchoolingWeight;
	if (Schooling <= 0.0 || !SchoolTargets.IsValidIndex(InFish.ProfileIndex))
	{
		return InFish.WanderTarget;
	}
	return FMath::Lerp(InFish.WanderTarget, SchoolTargets[InFish.ProfileIndex], Schooling);
}

FVector FAquariaFishSchoolSim::GetFeedingPoint(int32 ProfileIndex, const FVector& PelletPosition) const
{
	const FBox& Box = Derived[ProfileIndex].TargetBounds;
	return MakeValidPosition(ProfileIndex, Box.GetClosestPointTo(PelletPosition), Box);
}

// ---------------------------------------------------------------------------------------------
// Food

int32 FAquariaFishSchoolSim::FFeedingPellets::Num() const
{
	int32 Total = FMath::Max(WastePellets, 0);
	for (const TPair<FGuid, int32>& Meal : MealPellets)
	{
		Total += FMath::Max(Meal.Value, 0);
	}
	return Total;
}

int32 FAquariaFishSchoolSim::DropFeeding(const FVector& Point, double SpreadCm, const FFeedingPellets& Feeding)
{
	if (Point.ContainsNaN())
	{
		return 0;
	}
	const double Spread = FMath::Max(FMath::IsFinite(SpreadCm) ? SpreadCm : 0.0, 0.0);

	// Everything in flight (tank and queue) is bounded. Meal pellets come first: a feeding too big
	// to show loses its waste before its meals, and without room a meal pellet takes the place of
	// the newest queued waste pellet, so food a fish ate is always shown.
	int32 Room = FMath::Max(FMath::Max(Settings.MaxPellets, 0) + FMath::Max(Settings.MaxQueuedPellets, 0) - Pellets.Num() - PelletQueue.Num(), 0);
	int32 Accepted = 0;
	for (const TPair<FGuid, int32>& Meal : Feeding.MealPellets)
	{
		const int32 Owner = FindFishIndex(Meal.Key);
		for (int32 Remaining = FMath::Max(Meal.Value, 0); Remaining > 0; --Remaining)
		{
			if (Room > 0)
			{
				--Room;
			}
			else if (!DiscardNewestQueuedWaste())
			{
				Stats.PelletsSkipped += Remaining;
				break;
			}
			PelletQueue.Add({ Point, Spread, true, Owner });
			++Accepted;
		}
	}
	const int32 Waste = FMath::Max(Feeding.WastePellets, 0);
	const int32 AcceptedWaste = FMath::Min(Waste, Room);
	for (int32 Index = 0; Index < AcceptedWaste; ++Index)
	{
		PelletQueue.Add({ Point, Spread, false, INDEX_NONE });
	}
	Accepted += AcceptedWaste;
	Stats.PelletsSkipped += Waste - AcceptedWaste;

	DropQueuedPellets();
	return Accepted;
}

bool FAquariaFishSchoolSim::DiscardNewestQueuedWaste()
{
	for (int32 Index = PelletQueue.Num() - 1; Index >= 0; --Index)
	{
		if (!PelletQueue[Index].bMeal)
		{
			PelletQueue.RemoveAt(Index);
			++Stats.PelletsSkipped;
			return true;
		}
	}
	return false;
}

void FAquariaFishSchoolSim::DropQueuedPellets()
{
	if (PelletQueue.Num() == 0)
	{
		return;
	}
	const int32 Capacity = FMath::Max(Settings.MaxPellets, 0);
	// Meal pellets first, in queue order: in a full tank they push out the oldest waste (food the
	// simulation already counted as uneaten). Then waste, into free room only, so it never churns.
	for (const bool bMealPass : { true, false })
	{
		int32 Kept = 0;
		for (int32 Index = 0; Index < PelletQueue.Num(); ++Index)
		{
			const FQueuedPellet Queued = PelletQueue[Index];
			const bool bDrop = Queued.bMeal == bMealPass
				&& (Pellets.Num() < Capacity || (bMealPass && Capacity > 0 && RecycleOldestWaste()));
			if (bDrop)
			{
				DropPellet(Queued);
			}
			else
			{
				PelletQueue[Kept++] = Queued;
			}
		}
		PelletQueue.SetNum(Kept);
	}
}

void FAquariaFishSchoolSim::DropPellet(const FQueuedPellet& Queued)
{
	using namespace AquariaFishSchoolImpl;

	const double PelletRadius = FMath::Max(Settings.PelletRadiusCm, 0.0);
	const FBox Inside = InsetHorizontally(FoodArea, PelletGlassInsetCm + PelletRadius);
	const double Angle = RandRange(FoodRandom, 0.0, TwoPi);
	const double Radius = Queued.SpreadCm * FMath::Sqrt(static_cast<double>(FoodRandom.FRand()));
	FPellet Pellet;
	Pellet.PelletId = NextPelletId++;
	Pellet.Position.X = FMath::Clamp(Queued.Point.X + Radius * FMath::Cos(Angle), Inside.Min.X, Inside.Max.X);
	Pellet.Position.Y = FMath::Clamp(Queued.Point.Y + Radius * FMath::Sin(Angle), Inside.Min.Y, Inside.Max.Y);
	Pellet.Position.Z = FMath::Max(FoodArea.Max.Z - PelletRadius, FoodArea.Min.Z);
	Pellet.bMeal = Queued.bMeal;
	Pellet.Owner = Queued.bMeal && Fish.IsValidIndex(Queued.Owner) && Fish[Queued.Owner].IsSwimming() ? Queued.Owner : INDEX_NONE;
	if (Pellet.Owner != INDEX_NONE)
	{
		++Fish[Pellet.Owner].OwnedPellets;
	}
	Pellets.Add(Pellet);
	++Stats.PelletsDropped;
	if (Pellet.bMeal && Pellet.Owner == INDEX_NONE)
	{
		// The fish that ate this is not shown (unknown species) or has died since: a fish that can reach it eats it.
		HandOffPellet(Pellets.Num() - 1);
	}
}

bool FAquariaFishSchoolSim::RecycleOldestWaste()
{
	const int32 Index = Pellets.IndexOfByPredicate([](const FPellet& Pellet) { return !Pellet.bMeal; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	RemovePellet(Index);
	++Stats.PelletsRecycled;
	return true;
}

void FAquariaFishSchoolSim::RemovePellet(int32 PelletIndex)
{
	const FPellet& Pellet = Pellets[PelletIndex];
	if (Fish.IsValidIndex(Pellet.Owner))
	{
		FFish& Owner = Fish[Pellet.Owner];
		Owner.OwnedPellets = FMath::Max(Owner.OwnedPellets - 1, 0);
		if (Owner.TargetPelletId == Pellet.PelletId)
		{
			Owner.TargetPelletId = 0;
			Owner.ChaseSeconds = 0.0;
		}
	}
	Pellets.RemoveAt(PelletIndex);
}

bool FAquariaFishSchoolSim::HandOffPellet(int32 PelletIndex)
{
	FPellet& Pellet = Pellets[PelletIndex];
	const int32 Previous = Pellet.Owner;
	if (Fish.IsValidIndex(Previous))
	{
		FFish& Owner = Fish[Previous];
		Owner.OwnedPellets = FMath::Max(Owner.OwnedPellets - 1, 0);
		if (Owner.TargetPelletId == Pellet.PelletId)
		{
			StopChasing(Owner);
		}
	}
	Pellet.Owner = INDEX_NONE;
	const int32 Next = Pellet.Handoffs < Settings.MaxPelletHandoffs ? FindNearestFishThatCanReach(Pellet, Previous) : INDEX_NONE;
	++Pellet.Handoffs;
	if (Next != INDEX_NONE)
	{
		Pellet.Owner = Next;
		++Fish[Next].OwnedPellets;
		++Stats.PelletHandoffs;
		return false;
	}
	Pellets.RemoveAt(PelletIndex);
	++Stats.PelletsEatenUnseen;
	return true;
}

int32 FAquariaFishSchoolSim::FindNearestFishThatCanReach(const FPellet& Pellet, int32 ExcludedFish) const
{
	int32 Best = INDEX_NONE;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Fish.Num(); ++Index)
	{
		if (Index == ExcludedFish || !CanReachPellet(Fish[Index], Pellet))
		{
			continue;
		}
		const double DistanceSquared = FVector::DistSquared(Fish[Index].Position, Pellet.Position);
		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			Best = Index;
		}
	}
	return Best;
}

TArray<TPair<FGuid, int32>> FAquariaFishSchoolSim::AllocatePellets(const TArray<TPair<FGuid, double>>& EatenMgByFish, int32 PelletCount, TMap<FGuid, double>* InOutCredits)
{
	auto Ate = [](double Value) { return FMath::IsFinite(Value) && Value > 0.0; };

	TArray<TPair<FGuid, int32>> Result;
	Result.Reserve(EatenMgByFish.Num());
	double Largest = 0.0;
	for (const TPair<FGuid, double>& Entry : EatenMgByFish)
	{
		Largest = Ate(Entry.Value) ? FMath::Max(Largest, Entry.Value) : Largest;
		Result.Emplace(Entry.Key, 0);
	}
	if (!(Largest > 0.0) || PelletCount <= 0)
	{
		return Result;
	}
	// Meals relative to the largest, so the total stays finite however large the meals are.
	double Total = 0.0;
	for (const TPair<FGuid, double>& Entry : EatenMgByFish)
	{
		Total += Ate(Entry.Value) ? Entry.Value / Largest : 0.0;
	}

	// Whole shares first. Each fish that ate then ranks by its rounding remainder plus the
	// rounding it carried over from earlier feedings (its credit).
	TArray<double> Shares;
	TArray<double> Keys;
	TArray<int32> Eaters;
	Shares.SetNumZeroed(EatenMgByFish.Num());
	Keys.SetNumZeroed(EatenMgByFish.Num());
	int32 Assigned = 0;
	for (int32 Index = 0; Index < EatenMgByFish.Num(); ++Index)
	{
		const TPair<FGuid, double>& Entry = EatenMgByFish[Index];
		if (!Ate(Entry.Value))
		{
			continue;
		}
		Shares[Index] = PelletCount * ((Entry.Value / Largest) / Total);
		// A share that is whole in exact arithmetic can come out an ulp below it (meals in the
		// same proportions, from hungers that differ in the last bit), so it is floored with a
		// tolerance far above that error and far below any real remainder. Without it the fish
		// would get one pellet less and an owed pellet it may not get back for a while.
		const int32 Whole = FMath::Min(FMath::FloorToInt32(Shares[Index] + 1e-9), PelletCount - Assigned);
		Result[Index].Value = Whole;
		Assigned += Whole;
		const double* Credit = InOutCredits ? InOutCredits->Find(Entry.Key) : nullptr;
		Keys[Index] = Shares[Index] - Whole + (Credit && FMath::IsFinite(*Credit) ? *Credit : 0.0);
		Eaters.Add(Index);
	}
	Eaters.Sort([&Keys](int32 A, int32 B)
	{
		return Keys[A] > Keys[B] || (Keys[A] == Keys[B] && A < B);
	});

	// The pellets left over (the sum of the remainders, so fewer than the fish that ate) go one
	// each in rank order; the loop wraps only to absorb floating-point slack.
	for (int32 Rank = 0; Assigned < PelletCount && Eaters.Num() > 0; Rank = (Rank + 1) % Eaters.Num())
	{
		++Result[Eaters[Rank]].Value;
		++Assigned;
	}

	// A fish's credit is everything it is still owed (its shares so far minus the pellets it was
	// shown), so nothing owed is ever dropped. Only a non-finite value (from a caller's map) is reset.
	if (InOutCredits)
	{
		for (const int32 Index : Eaters)
		{
			double& Credit = InOutCredits->FindOrAdd(EatenMgByFish[Index].Key, 0.0);
			const double Carried = FMath::IsFinite(Credit) ? Credit : 0.0;
			const double Owed = Carried + Shares[Index] - Result[Index].Value;
			Credit = FMath::IsFinite(Owed) ? Owed : 0.0;
		}
	}
	return Result;
}

int32 FAquariaFishSchoolSim::FindFishAlongRay(const FVector& Origin, const FVector& Direction, double MaxDistanceCm, double* OutDistanceCm) const
{
	const FVector Unit = Direction.GetSafeNormal();
	if (Unit.IsNearlyZero() || Origin.ContainsNaN() || !(MaxDistanceCm > 0.0))
	{
		return INDEX_NONE;
	}

	int32 Best = INDEX_NONE;
	double BestDistance = MaxDistanceCm;
	for (int32 Index = 0; Index < Fish.Num(); ++Index)
	{
		if (Fish[Index].bHidden)
		{
			continue;
		}
		const double Radius = Derived[Fish[Index].ProfileIndex].Clearance;
		const FVector ToCenter = Fish[Index].Position - Origin;
		const double Along = FVector::DotProduct(ToCenter, Unit);
		const double MissSquared = ToCenter.SizeSquared() - Along * Along;
		if (MissSquared > Radius * Radius)
		{
			continue;
		}
		const double HalfChord = FMath::Sqrt(FMath::Max(Radius * Radius - MissSquared, 0.0));
		if (Along + HalfChord < 0.0)
		{
			continue; // Behind the origin.
		}
		const double Distance = FMath::Max(Along - HalfChord, 0.0);
		if (Distance <= BestDistance)
		{
			BestDistance = Distance;
			Best = Index;
		}
	}
	if (Best != INDEX_NONE && OutDistanceCm)
	{
		*OutDistanceCm = BestDistance;
	}
	return Best;
}

int32 FAquariaFishSchoolSim::FindFishIndex(const FGuid& FishId) const
{
	return Fish.IndexOfByPredicate([&FishId](const FFish& Agent) { return Agent.FishId == FishId; });
}

// ---------------------------------------------------------------------------------------------
// Death and vigor

bool FAquariaFishSchoolSim::SetFishDead(const FGuid& FishId, bool bAtRest)
{
	const int32 Index = FindFishIndex(FishId);
	if (Index == INDEX_NONE || !Fish[Index].IsSwimming())
	{
		return false;
	}
	FFish& Agent = Fish[Index];
	Agent.bDead = true;
	StopChasing(Agent);
	Agent.Activity = EFishActivity::Wander;
	Agent.Speed = 0.0;
	Agent.YawRateDegPerSec = 0.0;
	Agent.TailPhaseRad = AquariaFishBodyPlan::StraightTailPhaseRad;
	// Level, so it lies flat; a fish swimming straight up or down keeps its last horizontal facing.
	Agent.Heading = FVector(Agent.Heading.X, Agent.Heading.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector2D Band = GetDeadBand(Agent.ProfileIndex);
	const FVector Before = Agent.Position;
	Agent.Position.Z = FMath::Clamp(Agent.Position.Z, Band.X, Band.Y);
	if (!IsValidFishPosition(Agent.ProfileIndex, Agent.Position))
	{
		Agent.Position = Before;
	}
	if (bAtRest)
	{
		SettleDeadFish(Agent);
		Agent.DeadSeconds = FMath::Max(Settings.DeadRollSeconds, 0.0);
		Agent.RollDeg = FMath::Clamp(Settings.DeadRollDeg, 0.0, 90.0);
	}
	ReleasePellets(Index);
	return true;
}

bool FAquariaFishSchoolSim::HideFish(const FGuid& FishId)
{
	const int32 Index = FindFishIndex(FishId);
	if (Index == INDEX_NONE || Fish[Index].bHidden)
	{
		return false;
	}
	FFish& Agent = Fish[Index];
	Agent.bHidden = true;
	StopChasing(Agent);
	Agent.Speed = 0.0;
	Agent.YawRateDegPerSec = 0.0;
	ReleasePellets(Index);
	return true;
}

bool FAquariaFishSchoolSim::SetFishVigor(const FGuid& FishId, double Vigor)
{
	const int32 Index = FindFishIndex(FishId);
	if (Index == INDEX_NONE || !FMath::IsFinite(Vigor))
	{
		return false;
	}
	const double Clamped = FMath::Clamp(Vigor, 0.0, 1.0);
	if (Fish[Index].Vigor == Clamped)
	{
		return false;
	}
	Fish[Index].Vigor = Clamped;
	return true;
}

int32 FAquariaFishSchoolSim::GetSwimmingCount() const
{
	int32 Count = 0;
	for (const FFish& Agent : Fish)
	{
		Count += Agent.IsSwimming() ? 1 : 0;
	}
	return Count;
}

FVector2D FAquariaFishSchoolSim::GetDeadBand(int32 ProfileIndex) const
{
	if (!Derived.IsValidIndex(ProfileIndex))
	{
		return FVector2D(SwimBounds.GetCenter().Z);
	}
	const FBox& Cleared = Derived[ProfileIndex].ClearedBounds;
	const double HalfHeight = AquariaFishBodyPlan::GetRestingHalfHeightCm(Profiles[ProfileIndex].GetShape(), Settings.DeadRollDeg) + FAquariaSwimProfile::ClearanceMarginCm;
	const double Low = FMath::Max(Cleared.Min.Z, SwimBounds.Min.Z + HalfHeight);
	const double High = FMath::Min(Cleared.Max.Z, SwimBounds.Max.Z - HalfHeight);
	return Low <= High ? FVector2D(Low, High) : FVector2D(0.5 * (Cleared.Min.Z + Cleared.Max.Z));
}

void FAquariaFishSchoolSim::UpdateDeadFish(FFish& InFish, double Dt) const
{
	InFish.Speed = 0.0;
	InFish.YawRateDegPerSec = 0.0;
	InFish.DeadSeconds += Dt;
	const double RollShare = Settings.DeadRollSeconds > 0.0 ? FMath::Clamp(InFish.DeadSeconds / Settings.DeadRollSeconds, 0.0, 1.0) : 1.0;
	// Eased, so the fish keels over slowly and settles.
	InFish.RollDeg = FMath::Clamp(Settings.DeadRollDeg, 0.0, 90.0) * RollShare * RollShare * (3.0 - 2.0 * RollShare);
	const FVector2D Band = GetDeadBand(InFish.ProfileIndex);
	if (InFish.Position.Z > Band.X)
	{
		const FVector Next(InFish.Position.X, InFish.Position.Y, FMath::Max(InFish.Position.Z - FMath::Max(Settings.DeadSinkSpeedCmPerSec, 0.0) * Dt, Band.X));
		// Blocked by an item below: it rests there.
		if (IsValidFishPosition(InFish.ProfileIndex, Next))
		{
			InFish.Position = Next;
		}
	}
}

void FAquariaFishSchoolSim::SettleDeadFish(FFish& InFish) const
{
	// Coarse steps down while the spot below is free (steps finer than any grown obstacle, so
	// none is skipped), then halving between the last free spot and the first blocked one, so it
	// ends where sinking would stop it (within a thousandth of a millimetre).
	constexpr double StepCm = 0.25;
	constexpr int32 Refinements = 12;
	const double Floor = GetDeadBand(InFish.ProfileIndex).X;
	FVector Free = InFish.Position;
	while (Free.Z > Floor)
	{
		const FVector Next(Free.X, Free.Y, FMath::Max(Free.Z - StepCm, Floor));
		if (!IsValidFishPosition(InFish.ProfileIndex, Next))
		{
			double Blocked = Next.Z;
			for (int32 Pass = 0; Pass < Refinements; ++Pass)
			{
				const FVector Mid(Free.X, Free.Y, 0.5 * (Free.Z + Blocked));
				if (IsValidFishPosition(InFish.ProfileIndex, Mid))
				{
					Free = Mid;
				}
				else
				{
					Blocked = Mid.Z;
				}
			}
			break;
		}
		Free = Next;
	}
	InFish.Position = Free;
}

void FAquariaFishSchoolSim::ReleasePellets(int32 FishIndex)
{
	// Downward, so a removal does not move the pellets still to visit.
	for (int32 Index = Pellets.Num() - 1; Index >= 0; --Index)
	{
		if (Pellets[Index].Owner == FishIndex)
		{
			HandOffPellet(Index);
		}
	}
	for (FQueuedPellet& Queued : PelletQueue)
	{
		if (Queued.Owner == FishIndex)
		{
			Queued.Owner = INDEX_NONE;
		}
	}
	Fish[FishIndex].OwnedPellets = 0;
}

// ---------------------------------------------------------------------------------------------
// Geometry

FBox FAquariaFishSchoolSim::GetClearedBounds(int32 ProfileIndex) const
{
	return Derived.IsValidIndex(ProfileIndex) ? Derived[ProfileIndex].ClearedBounds : SwimBounds;
}

FVector2D FAquariaFishSchoolSim::GetHeightBand(int32 ProfileIndex) const
{
	return Derived.IsValidIndex(ProfileIndex) ? Derived[ProfileIndex].HeightBand : FVector2D(SwimBounds.Min.Z, SwimBounds.Max.Z);
}

double FAquariaFishSchoolSim::GetMaxSinPitchAt(int32 ProfileIndex, double Z) const
{
	if (!Derived.IsValidIndex(ProfileIndex))
	{
		return 0.0;
	}
	const FDerived& Values = Derived[ProfileIndex];
	const double Reach = FMath::Max(Values.AxialReach, UE_KINDA_SMALL_NUMBER);
	const double Room = FMath::Min(Z - Values.ClearedBounds.Min.Z, Values.ClearedBounds.Max.Z - Z);
	return FMath::Clamp(Room / Reach, 0.0, 1.0);
}

double FAquariaFishSchoolSim::DistanceToObstacle(const FAquariaSwimObstacle& Obstacle, const FVector& Point)
{
	return FVector::Dist(Point, AquariaFishSchoolImpl::ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Point)) - Obstacle.RadiusCm;
}

double FAquariaFishSchoolSim::GetObstacleGap(const FVector& Point, double Clearance) const
{
	double Gap = TNumericLimits<double>::Max();
	for (const FAquariaSwimObstacle& Obstacle : Obstacles)
	{
		Gap = FMath::Min(Gap, DistanceToObstacle(Obstacle, Point) - Clearance);
	}
	return Gap;
}

bool FAquariaFishSchoolSim::IsValidFishPosition(int32 ProfileIndex, const FVector& Point, double Tolerance) const
{
	if (!Derived.IsValidIndex(ProfileIndex) || Point.ContainsNaN())
	{
		return false;
	}
	const FDerived& Values = Derived[ProfileIndex];
	return Values.ClearedBounds.ExpandBy(Tolerance).IsInsideOrOn(Point) && GetObstacleGap(Point, Values.Clearance) >= -Tolerance;
}

FVector FAquariaFishSchoolSim::PushOutOfObstacles(const FVector& Point, double Clearance) const
{
	FVector Result = Point;
	for (const FAquariaSwimObstacle& Obstacle : Obstacles)
	{
		const FVector Closest = AquariaFishSchoolImpl::ClosestPointOnSegment(Obstacle.PointA, Obstacle.PointB, Result);
		const FVector Offset = Result - Closest;
		const double Distance = Offset.Size();
		const double MinDistance = Obstacle.RadiusCm + Clearance;
		if (Distance < MinDistance)
		{
			const FVector Direction = Distance > UE_KINDA_SMALL_NUMBER ? Offset / Distance : FVector::UpVector;
			Result = Closest + Direction * MinDistance;
		}
	}
	return Result;
}

FVector FAquariaFishSchoolSim::MakeValidPosition(int32 ProfileIndex, const FVector& Point, const FBox& Box) const
{
	const double Clearance = Derived[ProfileIndex].Clearance;
	FVector Result = Box.GetClosestPointTo(Point);
	for (int32 Round = 0; Round < AquariaFishSchoolImpl::CorrectionRounds; ++Round)
	{
		const FVector Pushed = PushOutOfObstacles(Result, Clearance);
		const FVector Clamped = Box.GetClosestPointTo(Pushed);
		const bool bDone = Clamped.Equals(Result, 1e-9);
		Result = Clamped;
		if (bDone)
		{
			break;
		}
	}
	return Result;
}

FVector FAquariaFishSchoolSim::RandomPointInBand(FRandomStream& Random, int32 ProfileIndex) const
{
	using namespace AquariaFishSchoolImpl;

	if (!Derived.IsValidIndex(ProfileIndex))
	{
		return SwimBounds.GetCenter();
	}
	const FDerived& Values = Derived[ProfileIndex];
	const FBox& Box = Values.TargetBounds;
	FVector Best = Box.GetCenter();
	double BestGap = -TNumericLimits<double>::Max();
	for (int32 Attempt = 0; Attempt < SpawnAttempts; ++Attempt)
	{
		const FVector Point(
			RandRange(Random, Box.Min.X, Box.Max.X),
			RandRange(Random, Box.Min.Y, Box.Max.Y),
			FMath::Clamp(RandRange(Random, Values.HeightBand.X, Values.HeightBand.Y), Box.Min.Z, Box.Max.Z));
		const double Gap = GetObstacleGap(Point, Values.Clearance);
		if (Gap >= 0.0)
		{
			return Point;
		}
		if (Gap > BestGap)
		{
			BestGap = Gap;
			Best = Point;
		}
	}
	// No free spot found by sampling (crowded tank): use the least obstructed sample, corrected.
	return MakeValidPosition(ProfileIndex, Best, Box);
}

int32 FAquariaFishSchoolSim::FindPelletIndex(uint32 PelletId) const
{
	return Pellets.IndexOfByPredicate([PelletId](const FPellet& Pellet) { return Pellet.PelletId == PelletId; });
}

bool FAquariaFishSchoolSim::CanReachPellet(const FFish& InFish, const FPellet& Pellet) const
{
	if (!InFish.IsSwimming())
	{
		return false;
	}
	const FAquariaSwimProfile& Profile = Profiles[InFish.ProfileIndex];
	const FDerived& Values = Derived[InFish.ProfileIndex];
	if (Pellet.bSettled && !Profile.bFeedsFromSubstrate)
	{
		return false;
	}
	if (!Profile.bFeedsFromSubstrate)
	{
		const double DiveLimit = Settings.FoodDiveFraction * (SwimBounds.Max.Z - SwimBounds.Min.Z);
		if (Pellet.Position.Z < Values.HeightBand.X - DiveLimit)
		{
			return false;
		}
	}

	// From the feeding point the fish can at least face the pellet horizontally; the mouth then
	// sweeps the segment below (a steeper approach only gets closer).
	const FVector Point = GetFeedingPoint(InFish.ProfileIndex, Pellet.Position);
	if (!IsValidFishPosition(InFish.ProfileIndex, Point))
	{
		return false;
	}
	FVector Horizontal(Pellet.Position.X - Point.X, Pellet.Position.Y - Point.Y, 0.0);
	Horizontal = Horizontal.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Mouth = Point + Horizontal * Values.MouthReach;
	return AquariaFishSchoolImpl::DistanceToSegment(Pellet.Position, Point, Mouth) <= Values.EatRadius;
}

void FAquariaFishSchoolSim::StopChasing(FFish& InFish)
{
	InFish.TargetPelletId = 0;
	InFish.ChaseSeconds = 0.0;
	if (InFish.Activity == EFishActivity::Feed)
	{
		InFish.Activity = EFishActivity::Wander;
	}
}

bool FAquariaFishSchoolSim::IsFishFinite(const FFish& InFish)
{
	return !InFish.Position.ContainsNaN() && !InFish.Heading.ContainsNaN() && FMath::IsFinite(InFish.Speed)
		&& FMath::IsFinite(InFish.TailPhaseRad) && FMath::IsFinite(InFish.YawRateDegPerSec) && !InFish.WanderTarget.ContainsNaN()
		&& InFish.Heading.IsNormalized();
}
