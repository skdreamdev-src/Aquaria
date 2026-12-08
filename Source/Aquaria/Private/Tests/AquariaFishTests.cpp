// M2 fish tests: the placeholder body plan's extent bounds, the school's movement rules, and how
// a feeding is shown as pellets (the split between the fish, and its rounding over feedings).
// The containment test checks the DRAWN fish (sampled points of the body and tail meshes), not
// just the fish centres, against the glass, substrate, surface, aquascape and filter pipes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "AquariaSimTuning.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaTestHelpers.h"
#include "Fish/AquariaFishBodyPlan.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "Misc/Optional.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankGeometry.h"
#include <limits>

namespace AquariaFishTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/** Points on the engine sphere (radius 50) and cone (apex +Z 50, base radius 50 at Z -50) meshes, posed. */
	void AppendDrawnPoints(const AquariaFishBodyPlan::FShape& Shape, const AquariaFishBodyPlan::FPose& Pose, TArray<FVector>& OutPoints)
	{
		FTransform Body;
		FTransform Tail;
		AquariaFishBodyPlan::ComputeTransforms(Shape, Pose, Body, Tail);
		constexpr int32 Rings = 8;
		constexpr int32 Segments = 16;
		for (int32 Ring = 0; Ring <= Rings; ++Ring)
		{
			const double Theta = UE_DOUBLE_PI * Ring / Rings;
			for (int32 Segment = 0; Segment < Segments; ++Segment)
			{
				const double Phi = 2.0 * UE_DOUBLE_PI * Segment / Segments;
				const FVector Direction(FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Sin(Phi), FMath::Cos(Theta));
				OutPoints.Add(Body.TransformPosition(50.0 * Direction));
			}
		}
		OutPoints.Add(Tail.TransformPosition(FVector(0.0, 0.0, 50.0)));
		for (int32 Segment = 0; Segment < 24; ++Segment)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Segment / 24;
			OutPoints.Add(Tail.TransformPosition(FVector(50.0 * FMath::Cos(Angle), 50.0 * FMath::Sin(Angle), -50.0)));
		}
	}

	FAquariaSwimProfile MakeNeon()
	{
		FAquariaSwimProfile Profile;
		Profile.BodyLengthCm = 3.5;
		Profile.BodyHeightRatio = 0.22;
		Profile.BodyWidthRatio = 0.12;
		Profile.TailSwingDeg = 18.0;
		Profile.CruiseSpeedCmPerSec = 6.0;
		Profile.MaxSpeedCmPerSec = 18.0;
		Profile.TurnRateDegPerSec = 240.0;
		Profile.SchoolingWeight = 0.9;
		Profile.MinHeightFraction = 0.35;
		Profile.MaxHeightFraction = 0.75;
		Profile.WanderRadiusCm = 25.0;
		Profile.TailBeatHz = 5.0;
		return Profile;
	}

	FAquariaSwimProfile MakeCory()
	{
		FAquariaSwimProfile Profile;
		Profile.BodyLengthCm = 6.0;
		Profile.BodyHeightRatio = 0.32;
		Profile.BodyWidthRatio = 0.25;
		Profile.TailSwingDeg = 15.0;
		Profile.CruiseSpeedCmPerSec = 4.0;
		Profile.MaxSpeedCmPerSec = 12.0;
		Profile.TurnRateDegPerSec = 150.0;
		Profile.SchoolingWeight = 0.5;
		Profile.MinHeightFraction = 0.0;
		Profile.MaxHeightFraction = 0.25;
		Profile.WanderRadiusCm = 30.0;
		Profile.TailBeatHz = 3.5;
		Profile.HoverTendency = 0.35;
		Profile.bFeedsFromSubstrate = true;
		return Profile;
	}

	FAquariaSwimProfile MakeGourami()
	{
		FAquariaSwimProfile Profile;
		Profile.BodyLengthCm = 11.0;
		Profile.BodyHeightRatio = 0.42;
		Profile.BodyWidthRatio = 0.14;
		Profile.TailSwingDeg = 12.0;
		Profile.CruiseSpeedCmPerSec = 3.5;
		Profile.MaxSpeedCmPerSec = 10.0;
		Profile.TurnRateDegPerSec = 90.0;
		Profile.SchoolingWeight = 0.15;
		Profile.MinHeightFraction = 0.45;
		Profile.MaxHeightFraction = 0.95;
		Profile.WanderRadiusCm = 35.0;
		Profile.TailBeatHz = 1.5;
		Profile.HoverTendency = 0.5;
		return Profile;
	}

	/**
	 * The slice tank's water with its aquascape and filter pipes, as the game builds them for the
	 * startup tank (Aquaria.Content.StartupMapHasConfiguredTank checks that), so the fish are
	 * tested where the game puts them.
	 */
	using FSliceTank = AquariaTest::FSliceSwimSpace;

	/** 12 neons, 6 corydoras and 2 gouramis in the slice tank. Fish ids derive from IdSalt (by default the seed). */
	void StockSliceSchool(FAquariaFishSchoolSim& School, uint32 Seed, TOptional<uint32> IdSalt = {})
	{
		const FSliceTank Tank;
		School.Configure(Tank.Water, Tank.Water, { MakeNeon(), MakeCory(), MakeGourami() }, Tank.Obstacles, Seed);
		const int32 Counts[] = { 12, 6, 2 };
		for (int32 Profile = 0; Profile < 3; ++Profile)
		{
			for (int32 Ordinal = 0; Ordinal < Counts[Profile]; ++Ordinal)
			{
				School.AddFish(FGuid(0xF15A, Profile, Ordinal, IdSalt.Get(Seed)), Profile);
			}
		}
	}

	/** A feeding in which every fish eats an equal share of MealPellets, plus WastePellets of waste. */
	FAquariaFishSchoolSim::FFeedingPellets FeedingForAll(const FAquariaFishSchoolSim& School, int32 MealPellets, int32 WastePellets)
	{
		TArray<TPair<FGuid, double>> Eaten;
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			Eaten.Emplace(Fish.FishId, 1.0);
		}
		FAquariaFishSchoolSim::FFeedingPellets Feeding;
		for (const TPair<FGuid, int32>& Share : FAquariaFishSchoolSim::AllocatePellets(Eaten, MealPellets))
		{
			if (Share.Value > 0)
			{
				Feeding.MealPellets.Add(Share);
			}
		}
		Feeding.WastePellets = WastePellets;
		return Feeding;
	}

	FAquariaFishSchoolSim::FFeedingPellets MealFor(const FGuid& FishId, int32 Pellets, int32 WastePellets = 0)
	{
		FAquariaFishSchoolSim::FFeedingPellets Feeding;
		Feeding.MealPellets.Add({ FishId, Pellets });
		Feeding.WastePellets = WastePellets;
		return Feeding;
	}

	FAquariaFishSchoolSim::FFeedingPellets WasteOnly(int32 Pellets)
	{
		FAquariaFishSchoolSim::FFeedingPellets Feeding;
		Feeding.WastePellets = Pellets;
		return Feeding;
	}

	/**
	 * Empty if each fish's OwnedPellets and TargetPelletId agree with the pellets' owners (every meal
	 * pellet has one, no waste pellet has one); otherwise the first problem found.
	 */
	FString FindPelletBookkeepingProblem(const FAquariaFishSchoolSim& School)
	{
		const TArray<FAquariaFishSchoolSim::FFish>& AllFish = School.GetFish();
		TArray<int32> Owned;
		Owned.SetNumZeroed(AllFish.Num());
		for (const FAquariaFishSchoolSim::FPellet& Pellet : School.GetPellets())
		{
			if (!Pellet.bMeal)
			{
				if (Pellet.Owner != INDEX_NONE)
				{
					return FString::Printf(TEXT("waste pellet %u has an owner"), Pellet.PelletId);
				}
			}
			else if (!Owned.IsValidIndex(Pellet.Owner))
			{
				return FString::Printf(TEXT("meal pellet %u has no owner"), Pellet.PelletId);
			}
			else
			{
				++Owned[Pellet.Owner];
			}
		}
		for (int32 Index = 0; Index < AllFish.Num(); ++Index)
		{
			const FAquariaFishSchoolSim::FFish& Fish = AllFish[Index];
			if (Fish.OwnedPellets != Owned[Index])
			{
				return FString::Printf(TEXT("fish %d counts %d owned pellets, but %d pellets name it"), Index, Fish.OwnedPellets, Owned[Index]);
			}
			if (Fish.TargetPelletId != 0)
			{
				const FAquariaFishSchoolSim::FPellet* Target = School.GetPellets().FindByPredicate(
					[&Fish](const FAquariaFishSchoolSim::FPellet& Pellet) { return Pellet.PelletId == Fish.TargetPelletId; });
				if (!Target || Target->Owner != Index)
				{
					return FString::Printf(TEXT("fish %d chases pellet %u, which is not its own"), Index, Fish.TargetPelletId);
				}
			}
		}
		return FString();
	}

	/** Ticks at 60 Hz until no pellet is in the tank or queued, or MaxSeconds pass. Counts bookkeeping problems. */
	int32 TickUntilFoodIsGone(FAquariaFishSchoolSim& School, double MaxSeconds, FString& OutFirstProblem)
	{
		int32 Problems = 0;
		for (int32 Frame = 0; Frame < FMath::CeilToInt32(MaxSeconds * 60.0) && (School.GetPellets().Num() > 0 || School.GetQueuedPelletCount() > 0); ++Frame)
		{
			School.Tick(1.0 / 60.0);
			const FString Problem = FindPelletBookkeepingProblem(School);
			if (!Problem.IsEmpty() && Problems++ == 0)
			{
				OutFirstProblem = Problem;
			}
		}
		return Problems;
	}

	/** Lower median (conservative for even counts). */
	double LowerMedian(TArray<double> Values)
	{
		if (Values.Num() == 0)
		{
			return 0.0;
		}
		Values.Sort();
		return Values[(Values.Num() - 1) / 2];
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishBodyPlanBoundsTest, "Aquaria.Fish.BodyPlan.ExtentBoundsHold", AquariaFishTests::Flags)

bool FAquariaFishBodyPlanBoundsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishBodyPlan;

	FRandomStream Random(77);
	TArray<FVector> Points;
	int32 Violations = 0;
	for (int32 Sample = 0; Sample < 400; ++Sample)
	{
		FShape Shape;
		Shape.LengthCm = Random.FRandRange(0.5, 60.0);
		Shape.HeightRatio = Random.FRandRange(0.05, 0.6);
		Shape.WidthRatio = Random.FRandRange(0.05, 0.6);
		Shape.TailSwingDeg = Random.FRandRange(0.0, 45.0);
		const double Tolerance = 1e-6 * Shape.LengthCm;

		for (int32 PoseSample = 0; PoseSample < 8; ++PoseSample)
		{
			const bool bLevel = (PoseSample % 2) == 0;
			FPose Pose;
			Pose.Position = Random.VRand() * Random.FRandRange(0.0, 100.0);
			Pose.Heading = bLevel ? FRotator(0.0, Random.FRandRange(-180.0, 180.0), 0.0).Vector() : Random.VRand();
			Pose.YawRateDegPerSec = Random.FRandRange(-1000.0, 1000.0);
			Pose.TailPhaseRad = Random.FRandRange(0.0, 2.0 * UE_DOUBLE_PI);

			Points.Reset();
			AquariaFishTests::AppendDrawnPoints(Shape, Pose, Points);
			const double MaxExtent = GetMaxExtentFraction(Shape) * Shape.LengthCm + Tolerance;
			const double MaxAxial = GetMaxAxialExtentFraction(Shape) * Shape.LengthCm + Tolerance;
			const double HalfHeight = GetLevelHalfHeightCm(Shape) + Tolerance;
			for (const FVector& Point : Points)
			{
				const FVector Offset = Point - Pose.Position;
				Violations += Offset.Size() > MaxExtent ? 1 : 0;
				Violations += FMath::Abs(FVector::DotProduct(Offset, Pose.Heading.GetSafeNormal())) > MaxAxial ? 1 : 0;
				Violations += (bLevel && FMath::Abs(Offset.Z) > HalfHeight) ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("No drawn point exceeds the extent, axial or level-height bounds"), Violations, 0);

	// The slice species' tails stay attached: the hinge lies inside the (swaying) body.
	for (const FAquariaSwimProfile& Profile : { AquariaFishTests::MakeNeon(), AquariaFishTests::MakeCory(), AquariaFishTests::MakeGourami() })
	{
		const FShape Shape = Profile.GetShape();
		for (int32 Step = 0; Step < 32; ++Step)
		{
			FPose Pose;
			Pose.TailPhaseRad = 2.0 * UE_DOUBLE_PI * Step / 32;
			Pose.YawRateDegPerSec = 300.0;
			FTransform Body;
			FTransform Tail;
			ComputeTransforms(Shape, Pose, Body, Tail);
			const FVector HingeInMesh = Body.InverseTransformPosition(ComputeTailHinge(Shape, Pose));
			if (!TestTrue(FString::Printf(TEXT("%.1f cm fish: tail hinge inside the body at phase step %d"), Shape.LengthCm, Step), HingeInMesh.Size() <= 50.0 + 1e-6))
			{
				break;
			}
			const FVector Apex = Tail.TransformPosition(FVector(0.0, 0.0, 50.0));
			TestTrue(TEXT("The tail fin starts at the hinge"), Apex.Equals(ComputeTailHinge(Shape, Pose), 1e-6));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishContainmentTest, "Aquaria.Fish.School.DrawnFishStayInWaterAndClearOfObstacles", AquariaFishTests::Flags)

bool FAquariaFishContainmentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	const FSliceTank Tank;
	// 17 aquascape items: 3 stones, a branch, 7 Vallisneria and 3 ferns are one capsule each; the
	// slab and the 2 carpets are rows of 4. Then the filter's intake, return pipe and nozzle, and
	// the heater (its body, and its cable up through the surface), and the air stone and its airline.
	TestEqual(TEXT("The slice tank has 26 aquascape capsules, three filter pipe runs, the heater's two and the air stone's two"), Tank.Obstacles.Num(), 33);
	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 2024);
	TestEqual(TEXT("All 20 fish were added"), School.GetFish().Num(), 20);

	const FBox Allowed = Tank.Water.ExpandBy(1e-3);
	TArray<FVector> Points;
	int64 OutsideWater = 0;
	int64 InsideObstacles = 0;
	int64 PelletsOutsideWater = 0;
	int32 BookkeepingProblems = 0;
	FString FirstBookkeepingProblem;
	double WorstOutside = 0.0;
	const double Dt = 1.0 / 60.0;
	const int32 Frames = 120 * 60;
	// Two feedings of 36 meal pellets (shared by all fish) and 4 waste pellets each.
	constexpr int32 MealPelletsPerFeeding = 36;
	constexpr int32 WastePelletsPerFeeding = 4;
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		if (Frame == 10 * 60 || Frame == 60 * 60)
		{
			TestEqual(TEXT("A feeding is shown in full"),
				School.DropFeeding(FVector(-15.0, -12.0, 47.0), 6.0, FeedingForAll(School, MealPelletsPerFeeding, WastePelletsPerFeeding)),
				MealPelletsPerFeeding + WastePelletsPerFeeding);
		}
		School.Tick(Dt);
		const FString Problem = FindPelletBookkeepingProblem(School);
		if (!Problem.IsEmpty() && BookkeepingProblems++ == 0)
		{
			FirstBookkeepingProblem = Problem;
		}
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			Points.Reset();
			AppendDrawnPoints(School.GetProfiles()[Fish.ProfileIndex].GetShape(), Fish.GetPose(), Points);
			for (const FVector& Point : Points)
			{
				if (!Allowed.IsInsideOrOn(Point))
				{
					++OutsideWater;
					WorstOutside = FMath::Max(WorstOutside, FMath::Sqrt(Tank.Water.ComputeSquaredDistanceToPoint(Point)));
				}
				for (const FAquariaSwimObstacle& Obstacle : School.GetObstacles())
				{
					InsideObstacles += FAquariaFishSchoolSim::DistanceToObstacle(Obstacle, Point) < -1e-3 ? 1 : 0;
				}
			}
		}
		for (const FAquariaFishSchoolSim::FPellet& Pellet : School.GetPellets())
		{
			PelletsOutsideWater += Allowed.IsInsideOrOn(Pellet.Position) ? 0 : 1;
		}
	}

	const FAquariaFishSchoolSim::FStats& Stats = School.GetStats();
	TestEqual(TEXT("No drawn fish point leaves the water (glass, substrate, surface)"), OutsideWater, int64(0));
	if (OutsideWater > 0)
	{
		AddInfo(FString::Printf(TEXT("Worst excursion outside the water: %.4f cm"), WorstOutside));
	}
	TestEqual(TEXT("No drawn fish point enters a rock or pipe"), InsideObstacles, int64(0));
	TestEqual(TEXT("No pellet leaves the water"), PelletsOutsideWater, int64(0));
	TestEqual(TEXT("No non-finite state had to be repaired"), Stats.InvalidStateRecoveries, int64(0));
	const double ClampShare = Stats.FishSubsteps > 0 ? double(Stats.ConstraintClamps) / Stats.FishSubsteps : 1.0;
	TestTrue(FString::Printf(TEXT("Hard corrections stay rare (%.3f%% of fish-steps; limit 1%%)"), 100.0 * ClampShare), ClampShare < 0.01);
	TestEqual(TEXT("Pellet owners and chase targets always agree with the pellets"), BookkeepingProblems, 0);
	if (BookkeepingProblems > 0)
	{
		AddInfo(FString::Printf(TEXT("First bookkeeping problem: %s"), *FirstBookkeepingProblem));
	}

	// Every pellet is accounted for: meal pellets are eaten (by a fish, or unseen when none could
	// reach them in time), waste pellets fade, and none is left over.
	constexpr int64 MealPellets = 2 * MealPelletsPerFeeding;
	constexpr int64 WastePellets = 2 * WastePelletsPerFeeding;
	TestEqual(TEXT("Every pellet of both feedings entered the tank"), Stats.PelletsDropped, MealPellets + WastePellets);
	TestEqual(TEXT("Every meal pellet was eaten"), Stats.PelletsEaten + Stats.PelletsEatenUnseen, MealPellets);
	TestEqual(TEXT("Every waste pellet faded, uneaten"), Stats.PelletsExpired + Stats.PelletsRecycled, WastePellets);
	TestEqual(TEXT("No pellet was skipped"), Stats.PelletsSkipped, int64(0));
	TestEqual(TEXT("No pellet is left in the tank at the end"), School.GetPellets().Num(), 0);
	TestEqual(TEXT("No pellet is left in the queue at the end"), School.GetQueuedPelletCount(), 0);
	int64 EatenByFish = 0;
	int32 StillOwned = 0;
	for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
	{
		EatenByFish += Fish.PelletsEaten;
		StillOwned += Fish.OwnedPellets;
	}
	TestEqual(TEXT("The fish's own counts add up to the pellets eaten"), EatenByFish, Stats.PelletsEaten);
	TestEqual(TEXT("No fish owns a pellet at the end"), StillOwned, 0);
	const double SeenShare = double(Stats.PelletsEaten) / double(MealPellets);
	TestTrue(FString::Printf(TEXT("Most meal pellets are eaten in view (%.0f%%; at least 75%%)"), 100.0 * SeenShare), SeenShare >= 0.75);
	AddInfo(FString::Printf(TEXT("%lld fish-steps: %lld clamps, %lld reverts, %lld stuck retargets; pellets %lld eaten, %lld eaten unseen, %lld handed off, %lld expired"),
		Stats.FishSubsteps, Stats.ConstraintClamps, Stats.ConstraintReverts, Stats.StuckRetargets, Stats.PelletsEaten, Stats.PelletsEatenUnseen,
		Stats.PelletHandoffs, Stats.PelletsExpired));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishRoamingTest, "Aquaria.Fish.School.FishRoamTheTank", AquariaFishTests::Flags)

bool FAquariaFishRoamingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// Each fish, not just the school as a whole, moves around the tank instead of idling in one
	// spot. Over two minutes, the typical (lower median) fish of every species covers a quarter
	// of the tank's 120 cm width, and no fish stays within a 12 cm strip (a stuck fish covers a
	// few cm). Slow, hovering species (the gourami) roam least.
	constexpr double MinTypicalRoamCm = 30.0;
	constexpr double MinRoamCm = 12.0;
	for (const uint32 Seed : { 99u, 7u, 2024u })
	{
		FAquariaFishSchoolSim Probe;
		StockSliceSchool(Probe, Seed);
		TArray<FBox> Visited;
		Visited.Init(FBox(ForceInit), Probe.GetFish().Num());
		for (int32 Frame = 0; Frame < 120 * 60; ++Frame)
		{
			Probe.Tick(1.0 / 60.0);
			for (int32 Index = 0; Index < Probe.GetFish().Num(); ++Index)
			{
				Visited[Index] += Probe.GetFish()[Index].Position;
			}
		}
		for (int32 Profile = 0; Profile < Probe.GetProfiles().Num(); ++Profile)
		{
			TArray<double> Widths;
			for (int32 Index = 0; Index < Probe.GetFish().Num(); ++Index)
			{
				if (Probe.GetFish()[Index].ProfileIndex == Profile)
				{
					Widths.Add(Visited[Index].GetSize().Y);
				}
			}
			Widths.Sort();
			const double Typical = LowerMedian(Widths);
			const double Least = Widths.Num() > 0 ? Widths[0] : 0.0;
			const FString Measured = FString::Printf(TEXT("Seed %u, species %d: in two minutes the typical fish roams %.0f cm across the tank (least %.0f cm, most %.0f cm)"),
				Seed, Profile, Typical, Least, Widths.Num() > 0 ? Widths.Last() : 0.0);
			AddInfo(Measured);
			TestTrue(FString::Printf(TEXT("%s; the typical fish roams at least %.0f cm"), *Measured, MinTypicalRoamCm), Typical >= MinTypicalRoamCm);
			TestTrue(FString::Printf(TEXT("%s; every fish roams at least %.0f cm"), *Measured, MinRoamCm), Least >= MinRoamCm);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishHeightBandTest, "Aquaria.Fish.School.SpeciesKeepTheirHeightBands", AquariaFishTests::Flags)

bool FAquariaFishHeightBandTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// Without food, fish spend nearly all their time in their species' height band (a fish may
	// briefly leave it to get around a rock or another fish).
	constexpr double ToleranceCm = 3.0;
	constexpr double MinShareInBand = 0.9;
	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 7);
	TArray<int64> InBand = { 0, 0, 0 };
	TArray<int64> Samples = { 0, 0, 0 };
	for (int32 Frame = 0; Frame < 90 * 60; ++Frame)
	{
		School.Tick(1.0 / 60.0);
		if (Frame < 10 * 60)
		{
			continue; // Let them settle into their bands.
		}
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			const FVector2D Band = School.GetHeightBand(Fish.ProfileIndex);
			InBand[Fish.ProfileIndex] += (Fish.Position.Z >= Band.X - ToleranceCm && Fish.Position.Z <= Band.Y + ToleranceCm) ? 1 : 0;
			++Samples[Fish.ProfileIndex];
		}
	}
	for (int32 Profile = 0; Profile < 3; ++Profile)
	{
		const FVector2D Band = School.GetHeightBand(Profile);
		const double Share = double(InBand[Profile]) / double(FMath::Max<int64>(Samples[Profile], 1));
		TestTrue(FString::Printf(TEXT("Species %d: %.1f%% of samples within its band %.1f..%.1f cm (+-%.0f cm; at least %.0f%%)"),
			Profile, 100.0 * Share, Band.X, Band.Y, ToleranceCm, 100.0 * MinShareInBand), Share >= MinShareInBand);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishDeterminismTest, "Aquaria.Fish.School.Deterministic", AquariaFishTests::Flags)

bool FAquariaFishDeterminismTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	auto Run = [](uint32 Seed, uint32 IdSalt)
	{
		FAquariaFishSchoolSim School;
		StockSliceSchool(School, Seed, IdSalt);
		for (int32 Frame = 0; Frame < 20 * 60; ++Frame)
		{
			if (Frame == 120)
			{
				School.DropFeeding(FVector(0.0, 0.0, 47.0), 6.0, FeedingForAll(School, 24, 6));
			}
			School.Tick(Frame % 3 == 0 ? 1.0 / 30.0 : 1.0 / 90.0);
		}
		return School;
	};
	auto SameFish = [](const FAquariaFishSchoolSim& X, const FAquariaFishSchoolSim& Y)
	{
		bool bSame = X.GetFish().Num() == Y.GetFish().Num() && X.GetPellets().Num() == Y.GetPellets().Num();
		for (int32 Index = 0; bSame && Index < X.GetFish().Num(); ++Index)
		{
			bSame = X.GetFish()[Index].Position == Y.GetFish()[Index].Position && X.GetFish()[Index].Heading == Y.GetFish()[Index].Heading
				&& X.GetFish()[Index].PelletsEaten == Y.GetFish()[Index].PelletsEaten;
		}
		for (int32 Index = 0; bSame && Index < X.GetPellets().Num(); ++Index)
		{
			bSame = X.GetPellets()[Index].Position == Y.GetPellets()[Index].Position && X.GetPellets()[Index].Owner == Y.GetPellets()[Index].Owner;
		}
		return bSame;
	};
	auto AnyFishMoved = [](const FAquariaFishSchoolSim& X, const FAquariaFishSchoolSim& Y)
	{
		bool bDifferent = false;
		for (int32 Index = 0; !bDifferent && Index < FMath::Min(X.GetFish().Num(), Y.GetFish().Num()); ++Index)
		{
			bDifferent = X.GetFish()[Index].Position != Y.GetFish()[Index].Position;
		}
		return bDifferent;
	};
	const FAquariaFishSchoolSim A = Run(5, 5);
	const FAquariaFishSchoolSim B = Run(5, 5);
	TestTrue(TEXT("Same seed, fish ids and frame deltas give bit-identical fish and pellets"), SameFish(A, B));
	const FAquariaFishSchoolSim::FStats& StatsA = A.GetStats();
	const FAquariaFishSchoolSim::FStats& StatsB = B.GetStats();
	TestTrue(TEXT("Same seed gives the same feeding outcome"),
		StatsA.PelletsEaten == StatsB.PelletsEaten && StatsA.PelletsEatenUnseen == StatsB.PelletsEatenUnseen
		&& StatsA.PelletHandoffs == StatsB.PelletHandoffs && StatsA.PelletsExpired == StatsB.PelletsExpired);
	TestTrue(TEXT("A different seed with the same fish ids gives a different school"), AnyFishMoved(A, Run(6, 5)));
	TestTrue(TEXT("The same seed with other fish ids gives a different school"), AnyFishMoved(A, Run(5, 6)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishRobustnessTest, "Aquaria.Fish.School.RobustToBadInput", AquariaFishTests::Flags)

bool FAquariaFishRobustnessTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 11);
	TestEqual(TEXT("An unknown profile adds no fish"), School.AddFish(FGuid::NewGuid(), 7), INDEX_NONE);

	const TArray<FAquariaFishSchoolSim::FFish> Before = School.GetFish();
	const int64 SubstepsBefore = School.GetStats().Substeps;
	School.Tick(std::numeric_limits<double>::quiet_NaN());
	School.Tick(-1.0);
	School.Tick(0.0);
	TestEqual(TEXT("NaN, negative and zero frame times are ignored"), School.GetStats().Substeps, SubstepsBefore);
	TestTrue(TEXT("Ignored frames move no fish"), School.GetFish()[0].Position == Before[0].Position);

	School.Tick(1000.0);
	TestEqual(TEXT("A 1000 s hitch is clamped to 0.25 s of 1/60 s substeps"), School.GetStats().Substeps - SubstepsBefore, int64(FMath::CeilToInt32(0.25 / (1.0 / 60.0))));
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		// Max speed for 0.25 s, plus a little for corrections that push a fish off a rock.
		const double MaxMove = School.GetProfiles()[Before[Index].ProfileIndex].MaxSpeedCmPerSec * 0.25 + 1.0;
		TestTrue(TEXT("A clamped hitch moves fish at most max speed x 0.25 s"), FVector::Dist(Before[Index].Position, School.GetFish()[Index].Position) <= MaxMove);
	}

	TestEqual(TEXT("A NaN drop point adds no pellets"), School.DropFeeding(FVector(std::numeric_limits<double>::quiet_NaN()), 3.0, WasteOnly(5)), 0);
	TestEqual(TEXT("A NaN drop point queues no pellets"), School.GetQueuedPelletCount(), 0);
	TestEqual(TEXT("Negative pellet counts count as none"), School.DropFeeding(FVector::ZeroVector, 3.0, MealFor(School.GetFish()[0].FishId, -4, -2)), 0);

	// Food in flight is bounded: MaxPellets in the tank, MaxQueuedPellets waiting, the rest skipped.
	const int32 MaxPellets = School.GetSettings().MaxPellets;
	const int32 MaxQueued = School.GetSettings().MaxQueuedPellets;
	TestEqual(TEXT("A 500-pellet feeding is shown in full (in the tank and queued)"), School.DropFeeding(FVector::ZeroVector, 3.0, WasteOnly(500)), 500);
	TestEqual(TEXT("The tank holds at most MaxPellets pellets"), School.GetPellets().Num(), MaxPellets);
	TestEqual(TEXT("The rest waits in the queue"), School.GetQueuedPelletCount(), 500 - MaxPellets);
	const int32 Fits = MaxPellets + MaxQueued - 500;
	TestEqual(TEXT("A second big feeding fills the queue"), School.DropFeeding(FVector::ZeroVector, 3.0, WasteOnly(500)), Fits);
	TestEqual(TEXT("Pellets beyond the queue are skipped"), School.GetStats().PelletsSkipped, int64(500 - Fits));
	TestEqual(TEXT("Waste never pushes out waste"), School.GetStats().PelletsRecycled, int64(0));

	// A meal still shows when everything is full: it replaces queued waste, then pushes the oldest
	// waste out of the tank.
	TestEqual(TEXT("A meal is shown even when the tank and the queue are full"), School.DropFeeding(FVector::ZeroVector, 3.0, MealFor(School.GetFish()[0].FishId, 3)), 3);
	TestEqual(TEXT("The meal pellets are in the tank at once"), School.GetPellets().FilterByPredicate([](const FAquariaFishSchoolSim::FPellet& Pellet) { return Pellet.bMeal; }).Num(), 3);
	TestEqual(TEXT("They pushed out the three oldest waste pellets"), School.GetStats().PelletsRecycled, int64(3));
	TestEqual(TEXT("The fish owns its three pellets"), School.GetFish()[0].OwnedPellets, 3);
	TestEqual(TEXT("The tank still holds MaxPellets pellets"), School.GetPellets().Num(), MaxPellets);
	TestEqual(TEXT("Every pellet asked for is in the tank, queued or skipped"),
		School.GetStats().PelletsDropped + School.GetQueuedPelletCount() + School.GetStats().PelletsSkipped, int64(500 + 500 + 3));
	const FString Problem = FindPelletBookkeepingProblem(School);
	TestTrue(FString::Printf(TEXT("Pellet bookkeeping holds after the overflow (%s)"), *Problem), Problem.IsEmpty());

	// The queue drains as waste fades.
	const int32 QueuedBefore = School.GetQueuedPelletCount();
	for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
	{
		School.Tick(1.0 / 60.0);
	}
	TestTrue(FString::Printf(TEXT("Queued pellets drop as waste fades (%d queued before, %d after a minute)"), QueuedBefore, School.GetQueuedPelletCount()),
		School.GetQueuedPelletCount() < QueuedBefore);
	TestTrue(TEXT("The tank never holds more than MaxPellets pellets"), School.GetPellets().Num() <= MaxPellets);

	// A meal pellet of a fish that is not in the school goes to a fish that can reach it.
	FAquariaFishSchoolSim Orphans;
	StockSliceSchool(Orphans, 12);
	TestEqual(TEXT("An unknown fish's meal is shown"), Orphans.DropFeeding(FVector(0.0, 0.0, 47.0), 3.0, MealFor(FGuid(7, 7, 7, 7), 2)), 2);
	TestEqual(TEXT("Both pellets went to fish in the school"), Orphans.GetStats().PelletHandoffs, int64(2));
	const FString OrphanProblem = FindPelletBookkeepingProblem(Orphans);
	TestTrue(FString::Printf(TEXT("Pellet bookkeeping holds after a handoff (%s)"), *OrphanProblem), OrphanProblem.IsEmpty());

	// Degenerate configuration: invalid bounds, NaN obstacle, nonsense profile values.
	FAquariaSwimProfile Nonsense;
	Nonsense.BodyLengthCm = -5.0;
	Nonsense.CruiseSpeedCmPerSec = std::numeric_limits<double>::quiet_NaN();
	Nonsense.MaxSpeedCmPerSec = 1.0e9;
	Nonsense.MinHeightFraction = 0.9;
	Nonsense.MaxHeightFraction = 0.1;
	FAquariaFishSchoolSim Odd;
	Odd.Configure(FBox(ForceInit), FBox(FVector(1.0), FVector(-1.0)), { Nonsense }, { { FVector(std::numeric_limits<double>::quiet_NaN()), FVector::ZeroVector, 2.0 } }, 1);
	TestEqual(TEXT("NaN obstacles are dropped"), Odd.GetObstacles().Num(), 0);
	TestTrue(TEXT("Nonsense profile values are sanitized"), Odd.GetProfiles()[0].BodyLengthCm >= 0.5 && FMath::IsFinite(Odd.GetProfiles()[0].CruiseSpeedCmPerSec));
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Odd.AddFish(FGuid(1, 2, 3, Index), 0);
	}
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		Odd.Tick(1.0 / 60.0);
	}
	bool bFinite = true;
	for (const FAquariaFishSchoolSim::FFish& Fish : Odd.GetFish())
	{
		bFinite = bFinite && !Fish.Position.ContainsNaN() && !Fish.Heading.ContainsNaN() && FMath::IsFinite(Fish.Speed);
	}
	TestTrue(TEXT("Fish stay finite in a degenerate tank"), bFinite);

	// A tiny tank: the fish cannot fit, but nothing breaks.
	FAquariaFishSchoolSim Tiny;
	Tiny.Configure(FBox(FVector(-1.0), FVector(1.0)), FBox(FVector(-1.0), FVector(1.0)), { MakeGourami() }, {}, 3);
	Tiny.AddFish(FGuid(9, 9, 9, 9), 0);
	Tiny.Tick(0.5);
	TestFalse(TEXT("A fish in a too-small tank stays finite"), Tiny.GetFish()[0].Position.ContainsNaN());

	// The fish cap.
	FAquariaFishSchoolSim Crowded;
	Crowded.Configure(FSliceTank().Water, FSliceTank().Water, { MakeNeon() }, {}, 4);
	int32 Added = 0;
	for (int32 Index = 0; Index < 70; ++Index)
	{
		Added += Crowded.AddFish(FGuid(4, 4, 4, Index), 0) != INDEX_NONE ? 1 : 0;
	}
	TestEqual(TEXT("At most 64 fish per school"), Added, 64);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishMealOwnershipTest, "Aquaria.Fish.School.OnlyTheOwnerEatsItsMeal", AquariaFishTests::Flags)

bool FAquariaFishMealOwnershipTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// Two neons in a small open tank. A's meal and some waste land right above B: B eats none of
	// it, and A swims over for its own pellet.
	const FBox Water(FVector(-15.0, -20.0, 5.0), FVector(15.0, 20.0, 45.0));
	FAquariaFishSchoolSim School;
	School.Configure(Water, Water, { MakeNeon() }, {}, 17);
	const int32 A = School.AddFish(FGuid(0xB0, 1, 0, 0), 0);
	const int32 B = School.AddFish(FGuid(0xB0, 2, 0, 0), 0);
	if (!TestTrue(TEXT("Both fish were added"), A != INDEX_NONE && B != INDEX_NONE))
	{
		return false;
	}
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		School.Tick(1.0 / 60.0);
	}
	const FVector AboveB(School.GetFish()[B].Position.X, School.GetFish()[B].Position.Y, Water.Max.Z);
	AddInfo(FString::Printf(TEXT("The food lands %.1f cm from B and %.1f cm from A"),
		FVector::Dist(AboveB, School.GetFish()[B].Position), FVector::Dist(AboveB, School.GetFish()[A].Position)));
	TestEqual(TEXT("The feeding is shown in full"), School.DropFeeding(AboveB, 1.0, MealFor(School.GetFish()[A].FishId, 1, 5)), 6);

	FString FirstProblem;
	const int32 Problems = TickUntilFoodIsGone(School, 90.0, FirstProblem);
	TestEqual(FString::Printf(TEXT("Pellet owners and chase targets always agree with the pellets (%s)"), *FirstProblem), Problems, 0);
	const FAquariaFishSchoolSim::FStats& Stats = School.GetStats();
	TestEqual(TEXT("A, the owner, ate its pellet"), School.GetFish()[A].PelletsEaten, 1);
	TestEqual(TEXT("B, next to the food, ate nothing"), School.GetFish()[B].PelletsEaten, 0);
	TestEqual(TEXT("The pellet never changed owner"), Stats.PelletHandoffs, int64(0));
	TestEqual(TEXT("No pellet was eaten unseen"), Stats.PelletsEatenUnseen, int64(0));
	TestEqual(TEXT("All five waste pellets faded, uneaten"), Stats.PelletsExpired, int64(5));
	TestEqual(TEXT("No food is left"), School.GetPellets().Num() + School.GetQueuedPelletCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishMealHandoffTest, "Aquaria.Fish.School.UnreachableMealGoesToAFishThatCanReachIt", AquariaFishTests::Flags)

bool FAquariaFishMealHandoffTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// Food that appears below the gourami's reach (a food area at the bottom of the tank): the
	// gourami cannot eat its pellets, so the corydoras, a substrate feeder, gets them.
	const FBox Water(FVector(-15.0, -25.0, 5.0), FVector(15.0, 25.0, 45.0));
	const FBox LowFood(FVector(-15.0, -25.0, 5.0), FVector(15.0, 25.0, 8.0));
	FAquariaFishSchoolSim School;
	School.Configure(Water, LowFood, { MakeGourami(), MakeCory() }, {}, 41);
	const int32 Gourami = School.AddFish(FGuid(0xC0, 1, 0, 0), 0);
	const int32 Cory = School.AddFish(FGuid(0xC0, 2, 0, 0), 1);
	if (!TestTrue(TEXT("Both fish were added"), Gourami != INDEX_NONE && Cory != INDEX_NONE))
	{
		return false;
	}
	TestEqual(TEXT("The gourami's meal is shown"), School.DropFeeding(FVector(0.0, 0.0, 8.0), 4.0, MealFor(School.GetFish()[Gourami].FishId, 3)), 3);
	School.Tick(1.0 / 60.0);
	TestEqual(TEXT("After one step the corydoras owns the gourami's pellets"), School.GetFish()[Cory].OwnedPellets, 3);
	TestEqual(TEXT("Each pellet changed owner once"), School.GetStats().PelletHandoffs, int64(3));

	FString FirstProblem;
	const int32 Problems = TickUntilFoodIsGone(School, 90.0, FirstProblem);
	TestEqual(FString::Printf(TEXT("Pellet owners and chase targets always agree with the pellets (%s)"), *FirstProblem), Problems, 0);
	TestEqual(TEXT("The corydoras ate all three"), School.GetFish()[Cory].PelletsEaten, 3);
	TestEqual(TEXT("The gourami ate none"), School.GetFish()[Gourami].PelletsEaten, 0);
	TestEqual(TEXT("No pellet was eaten unseen"), School.GetStats().PelletsEatenUnseen, int64(0));

	// With no fish that can reach it, a meal pellet is eaten unseen at once; it never lingers as waste.
	FAquariaFishSchoolSim Alone;
	Alone.Configure(Water, LowFood, { MakeGourami() }, {}, 43);
	const int32 OnlyFish = Alone.AddFish(FGuid(0xC0, 3, 0, 0), 0);
	Alone.DropFeeding(FVector(0.0, 0.0, 8.0), 4.0, MealFor(Alone.GetFish()[OnlyFish].FishId, 2));
	Alone.Tick(1.0 / 60.0);
	TestEqual(TEXT("Pellets no fish can reach are eaten unseen"), Alone.GetStats().PelletsEatenUnseen, int64(2));
	TestEqual(TEXT("Pellets no fish can reach leave the tank at once"), Alone.GetPellets().Num(), 0);
	TestEqual(TEXT("The gourami owns no pellets afterwards"), Alone.GetFish()[OnlyFish].OwnedPellets, 0);

	// A fish that gives up (chase timeout) hands its pellet on; after MaxPelletHandoffs the pellet
	// is eaten unseen, so every chase ends.
	FAquariaFishSchoolSim Slow;
	StockSliceSchool(Slow, 45);
	Slow.GetSettings().ChaseTimeoutSeconds = 0.05;
	Slow.DropFeeding(FVector(0.0, 0.0, 47.0), 3.0, MealFor(Slow.GetFish()[0].FishId, 1));
	FString SlowProblem;
	const int32 SlowProblems = TickUntilFoodIsGone(Slow, 10.0, SlowProblem);
	TestEqual(FString::Printf(TEXT("Pellet bookkeeping holds through handoffs (%s)"), *SlowProblem), SlowProblems, 0);
	TestEqual(TEXT("With a very short chase timeout the pellet changes owner MaxPelletHandoffs times"),
		Slow.GetStats().PelletHandoffs, int64(Slow.GetSettings().MaxPelletHandoffs));
	TestEqual(TEXT("After the last handoff the pellet is eaten unseen"), Slow.GetStats().PelletsEatenUnseen, int64(1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishPelletAllocationTest, "Aquaria.Fish.School.PelletAllocation", AquariaFishTests::Flags)

bool FAquariaFishPelletAllocationTest::RunTest(const FString& Parameters)
{
	const FGuid A(1, 0, 0, 0);
	const FGuid B(2, 0, 0, 0);
	const FGuid C(3, 0, 0, 0);
	auto Allocate = [&](double Ea, double Eb, double Ec, int32 Pellets)
	{
		const TArray<TPair<FGuid, int32>> Result = FAquariaFishSchoolSim::AllocatePellets({ { A, Ea }, { B, Eb }, { C, Ec } }, Pellets);
		return FIntVector(Result[0].Value, Result[1].Value, Result[2].Value);
	};

	TestEqual(TEXT("Proportional split (30:10:0 of 8)"), Allocate(30.0, 10.0, 0.0, 8), FIntVector(6, 2, 0));
	TestEqual(TEXT("Largest remainder (1:1:1 of 2), ties go to the earlier fish"), Allocate(1.0, 1.0, 1.0, 2), FIntVector(1, 1, 0));
	TestEqual(TEXT("Largest remainder (5:3:2 of 4)"), Allocate(5.0, 3.0, 2.0, 4), FIntVector(2, 1, 1));
	TestEqual(TEXT("Nobody ate: no pellets"), Allocate(0.0, 0.0, 0.0, 10), FIntVector(0, 0, 0));
	TestEqual(TEXT("Negative and NaN amounts count as nothing"), Allocate(-4.0, std::numeric_limits<double>::quiet_NaN(), 2.0, 3), FIntVector(0, 0, 3));
	TestEqual(TEXT("Meals too large to add up keep their proportions (2:1:1 of 8)"), Allocate(1e308, 5e307, 5e307, 8), FIntVector(4, 2, 2));
	{
		// A caller's credit that is not a number counts as nothing and is reset.
		TMap<FGuid, double> Credits;
		Credits.Add(A, std::numeric_limits<double>::quiet_NaN());
		Credits.Add(B, std::numeric_limits<double>::infinity());
		const TArray<TPair<FGuid, int32>> Split = FAquariaFishSchoolSim::AllocatePellets({ { A, 1.0 }, { B, 1.0 }, { C, 1.0 } }, 1, &Credits);
		TestTrue(TEXT("Invalid credits count as nothing (the tie goes to the first fish)"), Split[0].Value == 1 && Split[1].Value == 0 && Split[2].Value == 0);
		TestTrue(TEXT("Invalid credits are replaced by what each fish is owed"),
			FMath::IsNearlyEqual(Credits.FindRef(A), 1.0 / 3.0 - 1.0, 1e-12) && FMath::IsNearlyEqual(Credits.FindRef(B), 1.0 / 3.0, 1e-12) && FMath::IsNearlyEqual(Credits.FindRef(C), 1.0 / 3.0, 1e-12));
	}
	TestEqual(TEXT("No pellets to share"), Allocate(1.0, 2.0, 3.0, 0), FIntVector(0, 0, 0));

	FRandomStream Random(3);
	for (int32 Trial = 0; Trial < 200; ++Trial)
	{
		const int32 Pellets = Random.RandRange(1, 60);
		const FIntVector Split = Allocate(Random.FRandRange(0.0, 50.0), Random.FRandRange(0.0, 50.0), Random.FRandRange(0.01, 50.0), Pellets);
		if (!TestEqual(TEXT("Every pellet is allocated"), Split.X + Split.Y + Split.Z, Pellets))
		{
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishPelletRoundingTest, "Aquaria.Fish.School.PelletRoundingTakesTurns", AquariaFishTests::Flags)

bool FAquariaFishPelletRoundingTest::RunTest(const FString& Parameters)
{
	auto MakeFish = [](int32 Count, double EatenMg, int32 FirstId, TArray<TPair<FGuid, double>>& OutMeals)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			OutMeals.Emplace(FGuid(FirstId + Index, 0, 0, 7), EatenMg);
		}
	};
	auto Feed = [](const TArray<TPair<FGuid, double>>& Meals, int32 Pellets, TMap<FGuid, double>* Credits, TArray<int32>& InOutTotals)
	{
		const TArray<TPair<FGuid, int32>> Split = FAquariaFishSchoolSim::AllocatePellets(Meals, Pellets, Credits);
		InOutTotals.SetNumZeroed(Meals.Num());
		for (int32 Index = 0; Index < Split.Num(); ++Index)
		{
			InOutTotals[Index] += Split[Index].Value;
		}
	};

	// Twelve fish that eat the same, six pellets: without carried rounding the first six (by
	// order) get a pellet every feeding and the others never; with it they take turns.
	{
		TArray<TPair<FGuid, double>> Equal;
		MakeFish(12, 2.5, 1, Equal);
		TArray<int32> Plain;
		Feed(Equal, 6, nullptr, Plain);
		Feed(Equal, 6, nullptr, Plain);
		TestTrue(TEXT("Without credits, ties always go to the same fish"), Plain[0] == 2 && Plain[11] == 0);

		TMap<FGuid, double> Credits;
		TArray<int32> Turns;
		Feed(Equal, 6, &Credits, Turns);
		TestEqual(TEXT("The first feeding gives six fish a pellet"), static_cast<int32>(Algo::Count(Turns, 1)), 6);
		Feed(Equal, 6, &Credits, Turns);
		TestEqual(TEXT("After two feedings each of twelve equal fish has had one pellet"), static_cast<int32>(Algo::Count(Turns, 1)), 12);
	}

	// The slice's stocking eating in proportion to its mass: 12 small fish (2.5 mg each), 6
	// medium (20 mg) and 2 large (75 mg) share 60 pellets. Each small fish's share is half a pellet.
	{
		TArray<TPair<FGuid, double>> Slice;
		MakeFish(12, 2.5, 100, Slice);
		MakeFish(6, 20.0, 200, Slice);
		MakeFish(2, 75.0, 300, Slice);
		TMap<FGuid, double> Credits;
		TArray<int32> Totals;
		Feed(Slice, 60, &Credits, Totals);
		Feed(Slice, 60, &Credits, Totals);
		bool bSmallFair = true;
		bool bMediumFair = true;
		for (int32 Index = 0; Index < 12; ++Index)
		{
			bSmallFair &= Totals[Index] == 1;
		}
		for (int32 Index = 12; Index < 18; ++Index)
		{
			bMediumFair &= Totals[Index] == 8;
		}
		TestTrue(TEXT("Over two feedings every small fish gets one pellet"), bSmallFair);
		TestTrue(TEXT("Over two feedings every medium fish gets eight"), bMediumFair);
		TestTrue(TEXT("Over two feedings every large fish gets thirty"), Totals[18] == 30 && Totals[19] == 30);
	}

	// Replays feedings of named fish: "2 A40 B51" shares 2 pellets between fish A (40 mg eaten)
	// and B (51 mg), in that order. Returns the worst running error (pellets shown minus the exact
	// share, computed here independently); OutWorstAfter[i] is the worst after feeding i + 1. After
	// every feeding each fish's credit must be exactly what it is still owed.
	auto Replay = [this](const TCHAR* Label, TConstArrayView<const TCHAR*> Steps, TArray<double>& OutWorstAfter)
	{
		TMap<FGuid, double> Credits;
		TMap<FGuid, double> Owed;
		double Worst = 0.0;
		double WorstMismatch = 0.0;
		OutWorstAfter.Reset();
		for (const TCHAR* Step : Steps)
		{
			TArray<FString> Tokens;
			FString(Step).ParseIntoArrayWS(Tokens);
			const int32 Pellets = FCString::Atoi(*Tokens[0]);
			TArray<TPair<FGuid, double>> Meals;
			double Total = 0.0;
			for (int32 Index = 1; Index < Tokens.Num(); ++Index)
			{
				const double EatenMg = FCString::Atod(*Tokens[Index].RightChop(1));
				Meals.Emplace(FGuid(Tokens[Index][0], 0, 0, 5), EatenMg);
				Total += EatenMg;
			}
			const TArray<TPair<FGuid, int32>> Split = FAquariaFishSchoolSim::AllocatePellets(Meals, Pellets, &Credits);
			for (int32 Index = 0; Index < Meals.Num(); ++Index)
			{
				Owed.FindOrAdd(Meals[Index].Key) += Pellets * Meals[Index].Value / Total - Split[Index].Value;
			}
			for (const TPair<FGuid, double>& Fish : Owed)
			{
				Worst = FMath::Max(Worst, FMath::Abs(Fish.Value));
				const double* Credit = Credits.Find(Fish.Key);
				WorstMismatch = FMath::Max(WorstMismatch, Credit ? FMath::Abs(*Credit - Fish.Value) : TNumericLimits<double>::Max());
			}
			OutWorstAfter.Add(Worst);
		}
		TestTrue(FString::Printf(TEXT("%s: each fish's credit is exactly what it is still owed (worst difference %.2g)"), Label, WorstMismatch), WorstMismatch <= 1e-9);
		return Worst;
	};

	// Meals that change between feedings, from adversarial searches during review. When credits
	// were clamped to -1..1, these drifted: after the ten feedings fish B was 1.56 pellets short,
	// and after the 200 fish D was 9.8 short and still falling behind.
	static const TCHAR* const TenFeedings[] =
	{
		TEXT("2 A40 B51 C51 D51"), TEXT("3 B99 C20"), TEXT("1 A25 B70 C2 D20"), TEXT("1 A40 B40"), TEXT("2 A90 D51"),
		TEXT("2 A98 B10"), TEXT("2 A25 B30"), TEXT("3 A98 C1 D40"), TEXT("2 A40 B2"), TEXT("2 A60 B2"),
	};
	static const TCHAR* const TwoHundredFeedings[] =
	{
		TEXT("3 A41 C94 D42 B42"), TEXT("3 B43 D42"), TEXT("3 D18 C13 A68"), TEXT("2 A92 D31"), TEXT("3 A86 C32"), TEXT("3 A39 D99"),
		TEXT("2 B1 A69 C43"), TEXT("1 D13 C95"), TEXT("2 A30 C37"), TEXT("2 D3 C81"), TEXT("3 B18 A92"), TEXT("2 D2 C49"),
		TEXT("1 B83 C22"), TEXT("2 D87 C67"), TEXT("2 C58 B46"), TEXT("3 A62 D68 C3 B52"), TEXT("1 C39 A48"), TEXT("1 A31 B8"),
		TEXT("2 D72 B60"), TEXT("1 B34 D3"), TEXT("2 A78 B87"), TEXT("2 D59 B48"), TEXT("3 B66 A29"), TEXT("2 D4 B99"),
		TEXT("3 A62 C19"), TEXT("3 D43 B81"), TEXT("1 B89 D3"), TEXT("1 A47 B15"), TEXT("3 A78 D45"), TEXT("2 A49 D58"),
		TEXT("2 B5 C91"), TEXT("3 A73 D1"), TEXT("3 B83 A5"), TEXT("3 B39 D1"), TEXT("2 C55 A43"), TEXT("1 D4 B54"),
		TEXT("3 D1 B90"), TEXT("1 C65 A66"), TEXT("3 A96 B68"), TEXT("2 D6 A2 B97"), TEXT("2 B4 A60"), TEXT("3 D4 B92"),
		TEXT("2 C27 A51"), TEXT("2 B99 D3"), TEXT("1 A79 B29"), TEXT("3 D2 A76"), TEXT("2 D74 A61"), TEXT("2 A35 D1"),
		TEXT("3 D47 A54 B41"), TEXT("3 B93 D53"), TEXT("2 B55 D60"), TEXT("2 A63 C30"), TEXT("2 B12 A86"), TEXT("2 D40 B30"),
		TEXT("2 B61 D70"), TEXT("2 C39 A65"), TEXT("2 D2 B82"), TEXT("3 C60 A38"), TEXT("2 B40 A23"), TEXT("3 B28 D69"),
		TEXT("3 B99 D57"), TEXT("2 A61 B91"), TEXT("2 A67 D81"), TEXT("1 C68 B78"), TEXT("3 A18 D10"), TEXT("2 A13 C93"),
		TEXT("1 D10 C95"), TEXT("3 C63 A94"), TEXT("1 A35 D2"), TEXT("3 C30 A72"), TEXT("3 D9 C4"), TEXT("1 D5 C97"),
		TEXT("1 A88 B85"), TEXT("3 B74 C50"), TEXT("2 B74 D93"), TEXT("2 B40 C36"), TEXT("2 D100 B86"), TEXT("3 A17 C46"),
		TEXT("1 D6 B90"), TEXT("2 A89 C69"), TEXT("3 B44 D93"), TEXT("1 C54 A88"), TEXT("3 B75 C100"), TEXT("2 B60 D3"),
		TEXT("2 D20 B16"), TEXT("3 B6 A92 C40"), TEXT("3 B33 D74"), TEXT("3 B65 D37"), TEXT("2 B77 D83"), TEXT("2 C76 A30"),
		TEXT("1 B32 A94"), TEXT("1 B80 D14"), TEXT("1 A32 C70"), TEXT("1 B6 A20"), TEXT("1 B55 D12"), TEXT("1 A21 C34"),
		TEXT("1 D10 B92"), TEXT("2 C94 B12"), TEXT("1 B37 D7"), TEXT("2 C65 B80"), TEXT("1 B91 D13"), TEXT("3 D22 B11"),
		TEXT("3 B18 D40"), TEXT("2 D84 B79"), TEXT("2 B77 C62"), TEXT("3 B76 D43"), TEXT("2 C33 B55 A31"), TEXT("2 A51 C1 B85"),
		TEXT("3 C65 B58 D71"), TEXT("2 A30 C25"), TEXT("2 B74 D83"), TEXT("3 A68 C94"), TEXT("2 A14 B20"), TEXT("3 D71 B33"),
		TEXT("3 B89 D50"), TEXT("1 A93 B15"), TEXT("3 B46 D2"), TEXT("3 C67 A55"), TEXT("1 C82 B26"), TEXT("3 D57 B22"),
		TEXT("2 B77 D90"), TEXT("1 B7 C95"), TEXT("3 B20 D46"), TEXT("1 A100 C95"), TEXT("2 D88 B78"), TEXT("1 D3 B93"),
		TEXT("1 A90 B28"), TEXT("1 D9 B79"), TEXT("1 C63 A77"), TEXT("2 B41 D48"), TEXT("2 D2 B90"), TEXT("2 C58 B6"),
		TEXT("2 C97 D8 B87"), TEXT("1 B53 D4"), TEXT("2 B27 D29"), TEXT("3 C6 A85"), TEXT("2 C37 B57"), TEXT("2 B74 D3"),
		TEXT("2 B43 D50"), TEXT("2 C10 A94"), TEXT("2 B60 D1"), TEXT("1 B19 C67"), TEXT("3 C68 D2"), TEXT("2 D82 C73"),
		TEXT("2 C7 A69 B61"), TEXT("2 B92 D98"), TEXT("3 C18 A19"), TEXT("3 D43 B21"), TEXT("2 D1 B31"), TEXT("2 C60 A3"),
		TEXT("1 B100 D3"), TEXT("3 A25 B78"), TEXT("1 D14 B78"), TEXT("2 B85 D94"), TEXT("3 A30 C44"), TEXT("3 D99 B46"),
		TEXT("1 A66 B17"), TEXT("1 D8 B64"), TEXT("3 C86 A66"), TEXT("1 A83 B9"), TEXT("3 D25 B42"), TEXT("1 A67 B17"),
		TEXT("3 D34 B56"), TEXT("2 B23 D27"), TEXT("2 C29 A50"), TEXT("3 B12 D26"), TEXT("2 A34 B5"), TEXT("2 D2 B30"),
		TEXT("1 A89 C95"), TEXT("3 B92 D53"), TEXT("3 C15 B10"), TEXT("2 A1 D75 B58"), TEXT("2 D37 B32"), TEXT("2 A48 C89"),
		TEXT("3 B65 C97"), TEXT("2 B92 D7"), TEXT("2 D5 B76 C82"), TEXT("3 B46 D96"), TEXT("2 B7 C94"), TEXT("1 D9 B87"),
		TEXT("2 D58 B53"), TEXT("1 C21 A73"), TEXT("1 C52 B14"), TEXT("1 D15 B97"), TEXT("2 C70 B81"), TEXT("2 B64 D76"),
		TEXT("1 C9 A55"), TEXT("3 C81 B3"), TEXT("3 D49 B85"), TEXT("2 D48 B42"), TEXT("2 B15 C12"), TEXT("1 D4 C60"),
		TEXT("3 D50 C95"), TEXT("1 B8 A12"), TEXT("2 C76 B43"), TEXT("1 B72 D10"), TEXT("2 C89 A49"), TEXT("3 C96 B7"),
		TEXT("2 D80 B60 A4"), TEXT("2 D62 C2 B53"),
	};
	TArray<double> WorstAfter;
	const double TenWorst = Replay(TEXT("Ten changing feedings"), TenFeedings, WorstAfter);
	TestTrue(FString::Printf(TEXT("Over ten changing feedings each fish stays within 1.25 pellets of its share (worst %.3f)"), TenWorst), TenWorst <= 1.25);
	const double LongWorst = Replay(TEXT("200 changing feedings"), TwoHundredFeedings, WorstAfter);
	if (TestEqual(TEXT("All 200 feedings were replayed"), WorstAfter.Num(), 200))
	{
		AddInfo(FString::Printf(TEXT("Changing meals, 4 fish: worst running error %.3f after 10 feedings; %.3f after 50 and %.3f after 200 of the long sequence."), TenWorst, WorstAfter[49], WorstAfter[199]));
		TestTrue(FString::Printf(TEXT("The error does not grow over 200 changing feedings (%.3f after 50, %.3f after 200)"), WorstAfter[49], WorstAfter[199]),
			LongWorst <= 1.2 && WorstAfter[199] <= WorstAfter[49] + 0.05);
	}

	// The slice's stocking through MakeFeedingPellets, with meals in exact proportion (every fish
	// at hunger 0.5; Aquaria.Fish.School.SliceFeedingsThroughTheSimulation feeds through the
	// simulation itself). In M2 every fish is equally hungry, so the meals keep the same
	// proportions and only the number of eaten pellets (of 60) changes. An exhaustive search
	// during review (every eaten count from 1 to 60, exact arithmetic) found the worst running
	// error these proportions can reach: 4/3 of a pellet, after this sequence of six feedings (the
	// same up to 115 eaten pellets a feeding; 116 can reach 1.4, and 119 or 120 reach 1.5). The
	// test checks that the sequence still reaches it, and no further than 1.35, and that each
	// fish's credit is exactly what it is still owed (credits clamped to one pellet would not
	// change this sequence's errors yet, so the errors alone would not catch that).
	{
		TArray<double> Masses;
		Masses.Init(0.5, 12);
		Masses.Append({ 4.0, 4.0, 4.0, 4.0, 4.0, 4.0, 15.0, 15.0 });
		double Appetite = 0.0;
		for (const double Mass : Masses)
		{
			Appetite += ((0.5 * 0.02) * Mass) * 1000.0;
		}
		static const int32 EatenPellets[] = { 36, 45, 47, 59, 4, 9 };
		TMap<FGuid, double> Credits;
		TArray<double> Owed;
		Owed.SetNumZeroed(Masses.Num());
		double SliceWorst = 0.0;
		double SliceMismatch = 0.0;
		bool bCountsRight = true;
		for (const int32 Eaten : EatenPellets)
		{
			FAquariaFeedResult Result;
			Result.FoodMg = 300.0;
			Result.EatenMg = 5.0 * Eaten;
			for (int32 Index = 0; Index < Masses.Num(); ++Index)
			{
				FAquariaFishMeal& Meal = Result.Meals.AddDefaulted_GetRef();
				Meal.FishId = FGuid(Index + 1, 0, 0, 6);
				Meal.EatenMg = Result.EatenMg * ((((0.5 * 0.02) * Masses[Index]) * 1000.0) / Appetite);
			}
			const FAquariaFishSchoolSim::FFeedingPellets Feeding = UAquariaFishSchoolComponent::MakeFeedingPellets(Result, 5.0, 120, &Credits);
			bCountsRight &= Feeding.Num() == 60 && Feeding.WastePellets == 60 - Eaten;
			for (int32 Index = 0; Index < Masses.Num(); ++Index)
			{
				const TPair<FGuid, int32>* Shown = Feeding.MealPellets.FindByPredicate([&Result, Index](const TPair<FGuid, int32>& Entry) { return Entry.Key == Result.Meals[Index].FishId; });
				Owed[Index] += Eaten * (Result.Meals[Index].EatenMg / Result.EatenMg) - (Shown ? Shown->Value : 0);
				SliceWorst = FMath::Max(SliceWorst, FMath::Abs(Owed[Index]));
				const double* Credit = Credits.Find(Result.Meals[Index].FishId);
				SliceMismatch = FMath::Max(SliceMismatch, Credit ? FMath::Abs(*Credit - Owed[Index]) : TNumericLimits<double>::Max());
			}
		}
		TestTrue(TEXT("Every feeding of the slice sequence is 60 pellets with the eaten ones as meals"), bCountsRight);
		TestTrue(FString::Printf(TEXT("Slice sequence: each fish's credit is exactly what it is still owed (worst difference %.2g)"), SliceMismatch), SliceMismatch <= 1e-9);
		AddInfo(FString::Printf(TEXT("Slice stocking, worst eaten-pellet sequence (6 feedings): worst running error %.3f pellets."), SliceWorst));
		TestTrue(FString::Printf(TEXT("The slice's worst sequence still reaches 4/3 of a pellet (worst %.3f)"), SliceWorst), SliceWorst >= 4.0 / 3.0 - 1e-9);
		TestTrue(FString::Printf(TEXT("The slice's fish stay within 1.35 pellets of their shares (worst %.3f)"), SliceWorst), SliceWorst <= 1.35);
	}

	// Random feedings, with fish that sometimes do not eat: every pellet is given out, each fish's
	// credit is exactly what it is still owed, and each fish's running total stays close to its
	// exact share (computed here independently).
	FRandomStream Random(7);
	double WorstError = 0.0;
	double WorstMismatch = 0.0;
	int32 Feedings = 0;
	bool bAllGiven = true;
	for (int32 Trial = 0; Trial < 40; ++Trial)
	{
		const int32 FishCount = Random.RandRange(1, 25);
		TArray<double> Given;
		TArray<double> Exact;
		Given.SetNumZeroed(FishCount);
		Exact.SetNumZeroed(FishCount);
		TMap<FGuid, double> Credits;
		const int32 Rounds = Random.RandRange(1, 200);
		for (int32 Round = 0; Round < Rounds; ++Round, ++Feedings)
		{
			TArray<TPair<FGuid, double>> Meals;
			double Total = 0.0;
			for (int32 Index = 0; Index < FishCount; ++Index)
			{
				const int32 Kind = Random.RandRange(0, 2);
				const double Eaten = Kind == 0 ? 0.0 : (Kind == 1 ? Random.FRandRange(0.01, 100.0) : Random.FRandRange(0.01, 1.0));
				Meals.Emplace(FGuid(Index + 1, 0, 0, 9), Eaten);
				Total += Eaten;
			}
			const int32 Pellets = Random.RandRange(0, 120);
			const TArray<TPair<FGuid, int32>> Split = FAquariaFishSchoolSim::AllocatePellets(Meals, Pellets, &Credits);
			int32 Sum = 0;
			for (int32 Index = 0; Index < FishCount; ++Index)
			{
				Sum += Split[Index].Value;
				Given[Index] += Split[Index].Value;
				Exact[Index] += Total > 0.0 ? Pellets * Meals[Index].Value / Total : 0.0;
				WorstError = FMath::Max(WorstError, FMath::Abs(Given[Index] - Exact[Index]));
				const double* Credit = Credits.Find(Meals[Index].Key);
				WorstMismatch = FMath::Max(WorstMismatch, FMath::Abs((Credit ? *Credit : 0.0) - (Exact[Index] - Given[Index])));
			}
			bAllGiven &= Sum == (Total > 0.0 ? Pellets : 0);
		}
	}
	AddInfo(FString::Printf(TEXT("%d random feedings: worst running error %.3f pellets."), Feedings, WorstError));
	TestTrue(TEXT("Every pellet of every random feeding is given out"), bAllGiven);
	TestTrue(FString::Printf(TEXT("Each fish's credit is exactly what it is still owed (worst difference %.2g)"), WorstMismatch), WorstMismatch <= 1e-9);
	TestTrue(FString::Printf(TEXT("Each fish's running total stays within 1.1 pellets of its exact share (worst %.3f)"), WorstError), WorstError <= 1.1);
	return true;
}

// The slice's stocking fed through the simulation itself (FAquariaTankSimulator: one 60 s step per
// game minute; each feeding is the tank's portion, a quarter of the daily ration) and shown as
// pellets as the school shows them. Every fish is equally hungry in exact arithmetic, but the
// species' hungers drift apart in the last bit, so a share that should be whole can come out an
// ulp short of it. On these feedings (from a search during review: two at once, then waits in
// game minutes) a gourami ended 1.5 pellets from its share of the pellets split, above the
// documented 4/3, until AllocatePellets floored with a tolerance. They are replayed without the
// eaten count's carry (which changes the counts so that this sequence no longer needs the
// tolerance) and with it, as the school does.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishSliceFeedingsTest, "Aquaria.Fish.School.SliceFeedingsThroughTheSimulation", AquariaFishTests::Flags)

bool FAquariaFishSliceFeedingsTest::RunTest(const FString& Parameters)
{
	static const int32 WaitMinutes[] = { 0, 0, 196, 63, 22, 1, 22, 51, 8, 22, 2, 22, 22, 354, 180, 45, 3 };
	const FAquariaSimTuning Tuning;

	struct FRun
	{
		/** Pellets a fish was shown minus its share of the pellets split, worst over fish and feedings. */
		double WorstSplit = 0.0;
		/** Pellets a fish was shown minus the food it ate (in pellets), worst over fish and feedings. */
		double WorstIntake = 0.0;
		/** Meal pellets shown minus the food eaten (in pellets), all fish, worst over feedings. */
		double WorstEatenDrift = 0.0;
		double WorstCreditMismatch = 0.0;
		double WorstEatenCreditMismatch = 0.0;
		/** Whether a share came out just short of a whole number (what the floor's tolerance is for). */
		bool bShortWholeShare = false;
		TArray<int32> EatenCounts;
	};
	auto Replay = [&Tuning](bool bCarryEaten)
	{
		FRun Out;
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(0x51CE, 0, 0, 1), 226.8, 25.0, 7.0, 2.0);
		const TCHAR* const SpeciesIds[] = { TEXT("species.neon"), TEXT("species.cory"), TEXT("species.gourami") };
		const double MassesG[] = { 0.5, 4.0, 15.0 };
		const int32 Counts[] = { 12, 6, 2 };
		for (int32 Species = 0; Species < 3; ++Species)
		{
			for (int32 Ordinal = 0; Ordinal < Counts[Species]; ++Ordinal)
			{
				FAquariaTankSimulator::AddFish(Tank, FGuid(0x51CE, Species + 1, Ordinal, 2), FName(SpeciesIds[Species]), MassesG[Species], 0.5);
			}
		}
		TMap<FGuid, double> Credits;
		double EatenCredit = 0.0;
		TMap<FGuid, double> SplitOwed;
		TMap<FGuid, double> Intake;
		TMap<FGuid, int32> Shown;
		double ExactEaten = 0.0;
		int32 ShownEaten = 0;
		for (const int32 Wait : WaitMinutes)
		{
			for (int32 Minute = 0; Minute < Wait; ++Minute)
			{
				FAquariaTankSimulator::Step(Tank, Tuning, 60.0);
			}
			FAquariaFeedResult Result;
			FAquariaTankSimulator::Feed(Tank, Tuning, FMath::Max(0.25 * FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning), 10.0), &Result);
			const FAquariaFishSchoolSim::FFeedingPellets Feeding = UAquariaFishSchoolComponent::MakeFeedingPellets(Result, 5.0, 120, &Credits, bCarryEaten ? &EatenCredit : nullptr);
			const int32 Eaten = Feeding.Num() - Feeding.WastePellets;
			Out.EatenCounts.Add(Eaten);

			double Largest = 0.0;
			double MealsMg = 0.0;
			for (const FAquariaFishMeal& Meal : Result.Meals)
			{
				Largest = FMath::Max(Largest, Meal.EatenMg);
				MealsMg += Meal.EatenMg;
			}
			double Relative = 0.0;
			for (const FAquariaFishMeal& Meal : Result.Meals)
			{
				Relative += Meal.EatenMg / Largest;
			}
			for (const FAquariaFishMeal& Meal : Result.Meals)
			{
				// The share as AllocatePellets computes it.
				const double Share = Eaten * ((Meal.EatenMg / Largest) / Relative);
				const double Nearest = FMath::RoundToDouble(Share);
				Out.bShortWholeShare |= Share < Nearest && Nearest - Share < 1e-9;

				const TPair<FGuid, int32>* Pellets = Feeding.MealPellets.FindByPredicate([&Meal](const TPair<FGuid, int32>& Entry) { return Entry.Key == Meal.FishId; });
				const int32 Count = Pellets ? Pellets->Value : 0;
				SplitOwed.FindOrAdd(Meal.FishId) += Eaten * (Meal.EatenMg / MealsMg) - Count;
				Intake.FindOrAdd(Meal.FishId) += Feeding.Num() * (Meal.EatenMg / Result.FoodMg);
				Shown.FindOrAdd(Meal.FishId) += Count;
			}
			for (const TPair<FGuid, double>& Fish : SplitOwed)
			{
				Out.WorstSplit = FMath::Max(Out.WorstSplit, FMath::Abs(Fish.Value));
				Out.WorstCreditMismatch = FMath::Max(Out.WorstCreditMismatch, FMath::Abs(Credits.FindRef(Fish.Key) - Fish.Value));
				Out.WorstIntake = FMath::Max(Out.WorstIntake, FMath::Abs(Shown.FindRef(Fish.Key) - Intake.FindRef(Fish.Key)));
			}
			ExactEaten += Feeding.Num() * (Result.EatenMg / Result.FoodMg);
			ShownEaten += Eaten;
			Out.WorstEatenDrift = FMath::Max(Out.WorstEatenDrift, FMath::Abs(ShownEaten - ExactEaten));
			if (bCarryEaten)
			{
				Out.WorstEatenCreditMismatch = FMath::Max(Out.WorstEatenCreditMismatch, FMath::Abs(EatenCredit - (ExactEaten - ShownEaten)));
			}
		}
		return Out;
	};

	const FRun Plain = Replay(false);
	const FRun AsShown = Replay(true);
	auto Join = [](const TArray<int32>& Counts) { return FString::JoinBy(Counts, TEXT(" "), [](int32 Count) { return FString::FromInt(Count); }); };
	AddInfo(FString::Printf(TEXT("Slice feedings through the simulation: without the eaten carry %s eaten pellets, split error %.3f, eaten drift %.3f; with it (as shown) %s, split error %.3f, intake error %.3f, eaten drift %.3f."),
		*Join(Plain.EatenCounts), Plain.WorstSplit, Plain.WorstEatenDrift, *Join(AsShown.EatenCounts), AsShown.WorstSplit, AsShown.WorstIntake, AsShown.WorstEatenDrift));
	TestEqual(TEXT("Every feeding was replayed"), Plain.EatenCounts.Num(), static_cast<int32>(UE_ARRAY_COUNT(WaitMinutes)));
	TestTrue(TEXT("The feedings still give a share just short of a whole number (else find a new sequence)"), Plain.bShortWholeShare);
	TestTrue(FString::Printf(TEXT("Each fish stays within 4/3 of a pellet of its share of the pellets split (worst %.3f; 1.5 without the tolerance)"), Plain.WorstSplit),
		Plain.WorstSplit <= 4.0 / 3.0 + 1e-9);
	TestTrue(FString::Printf(TEXT("Each fish's credit is exactly what it is still owed (worst difference %.2g)"), Plain.WorstCreditMismatch), Plain.WorstCreditMismatch <= 1e-9);
	TestTrue(FString::Printf(TEXT("As the school shows them: each fish stays within 4/3 of a pellet of its share (worst %.3f)"), AsShown.WorstSplit), AsShown.WorstSplit <= 4.0 / 3.0 + 1e-9);
	TestTrue(FString::Printf(TEXT("As the school shows them: each fish's credit is what it is still owed (worst difference %.2g)"), AsShown.WorstCreditMismatch), AsShown.WorstCreditMismatch <= 1e-9);
	TestTrue(FString::Printf(TEXT("As the school shows them: the meal pellets stay within half a pellet of the food eaten (worst %.3f)"), AsShown.WorstEatenDrift), AsShown.WorstEatenDrift <= 0.5 + 1e-9);
	TestTrue(FString::Printf(TEXT("As the school shows them: the eaten credit is what is still owed (worst difference %.2g)"), AsShown.WorstEatenCreditMismatch), AsShown.WorstEatenCreditMismatch <= 1e-9);
	// Against the food a fish ate, the eaten count's rounding adds at most half a pellet times the
	// fish's share of the meals (a quarter for a gourami, the largest).
	TestTrue(FString::Printf(TEXT("As the school shows them: each fish stays within 4/3 + 1/8 of a pellet of the food it ate (worst %.3f)"), AsShown.WorstIntake),
		AsShown.WorstIntake <= 4.0 / 3.0 + 0.125 + 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishFeedingPelletsTest, "Aquaria.Fish.School.FeedingAsPellets", AquariaFishTests::Flags)

bool FAquariaFishFeedingPelletsTest::RunTest(const FString& Parameters)
{
	const FGuid A(1, 0, 0, 3);
	const FGuid B(2, 0, 0, 3);
	auto MakeResult = [](double FoodMg, double EatenMg, const TArray<TPair<FGuid, double>>& Meals)
	{
		FAquariaFeedResult Result;
		Result.FoodMg = FoodMg;
		Result.EatenMg = EatenMg;
		Result.UneatenMg = FMath::Max(FoodMg - EatenMg, 0.0);
		for (const TPair<FGuid, double>& Meal : Meals)
		{
			FAquariaFishMeal& Entry = Result.Meals.AddDefaulted_GetRef();
			Entry.FishId = Meal.Key;
			Entry.EatenMg = Meal.Value;
		}
		return Result;
	};
	auto PelletsOf = [](const FAquariaFishSchoolSim::FFeedingPellets& Feeding, const FGuid& FishId)
	{
		const TPair<FGuid, int32>* Entry = Feeding.MealPellets.FindByPredicate([&FishId](const TPair<FGuid, int32>& Pair) { return Pair.Key == FishId; });
		return Entry ? Entry->Value : 0;
	};
	constexpr double MgPerPellet = 5.0;
	constexpr int32 MaxPellets = 120;

	// 300 mg is 60 pellets; 65 mg eaten is 13 of them (65/300 of 60), split 50:15 between the fish.
	const FAquariaFishSchoolSim::FFeedingPellets Slice = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(300.0, 65.0, { { A, 50.0 }, { B, 15.0 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("300 mg, 65 eaten 50:15: 10 and 3 pellets eaten, 47 waste"), PelletsOf(Slice, A) == 10 && PelletsOf(Slice, B) == 3 && Slice.WastePellets == 47 && Slice.Num() == 60);

	// 75 mg is 15 pellets; 15 mg eaten is 3 of them, split 10:5.
	const FAquariaFishSchoolSim::FFeedingPellets Small = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(75.0, 15.0, { { A, 10.0 }, { B, 5.0 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("75 mg, 15 eaten 10:5: 2 and 1 pellets eaten, 12 waste"), PelletsOf(Small, A) == 2 && PelletsOf(Small, B) == 1 && Small.WastePellets == 12);

	// Amounts that are not whole pellets: the pellet count rounds up, the eaten share rounds to
	// the nearest pellet (a half rounds up: 5.5 and 4.5 rule out rounding a half down, to zero or
	// to even).
	const FAquariaFishSchoolSim::FFeedingPellets Partial = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(12.0, 4.4, { { A, 4.4 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("12 mg (2.4 pellets) is 3 pellets; 4.4 mg eaten (1.1 of them) is 1 meal pellet"), Partial.Num() == 3 && PelletsOf(Partial, A) == 1 && Partial.WastePellets == 2);
	const FAquariaFishSchoolSim::FFeedingPellets MoreEaten = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(12.0, 6.6, { { A, 6.6 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("12 mg with 6.6 mg eaten (1.65 of 3 pellets) is 2 meal pellets"), MoreEaten.Num() == 3 && PelletsOf(MoreEaten, A) == 2 && MoreEaten.WastePellets == 1);
	const FAquariaFishSchoolSim::FFeedingPellets Half = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(52.0, 26.0, { { A, 26.0 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("52 mg (10.4 pellets) is 11 pellets; half eaten (5.5 of them) is 6 meal pellets"), Half.Num() == 11 && PelletsOf(Half, A) == 6 && Half.WastePellets == 5);
	const FAquariaFishSchoolSim::FFeedingPellets EvenHalf = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(45.0, 22.5, { { A, 22.5 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("45 mg is 9 pellets; half eaten (4.5 of them) is 5 meal pellets"), EvenHalf.Num() == 9 && PelletsOf(EvenHalf, A) == 5 && EvenHalf.WastePellets == 4);
	const FAquariaFishSchoolSim::FFeedingPellets CappedHalf = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(1000.0, 500.0, { { A, 500.0 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("1000 mg, half eaten: half of the 120 capped pellets are meals"), CappedHalf.Num() == MaxPellets && PelletsOf(CappedHalf, A) == 60 && CappedHalf.WastePellets == 60);
	const double Huge = 1e308;
	const FAquariaFishSchoolSim::FFeedingPellets HugeMeals = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(Huge, Huge, { { A, Huge }, { B, Huge } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("Meals too large to add up are still split evenly (60 and 60 of 120)"), PelletsOf(HugeMeals, A) == 60 && PelletsOf(HugeMeals, B) == 60 && HugeMeals.WastePellets == 0);

	TestEqual(TEXT("A large feeding is capped at MaxPellets (each pellet stands for more food)"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(1000.0, 0.0, {}), MgPerPellet, MaxPellets).Num(), MaxPellets);
	TestEqual(TEXT("A pinch of food (3 mg) is still one pellet"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(3.0, 0.0, {}), MgPerPellet, MaxPellets).Num(), 1);
	TestEqual(TEXT("No food: no pellets"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(0.0, 0.0, {}), MgPerPellet, MaxPellets).Num(), 0);
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("An invalid food amount: no pellets"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(NaN, 0.0, {}), MgPerPellet, MaxPellets).Num(), 0);
	const FAquariaFishSchoolSim::FFeedingPellets NoEaten = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(50.0, NaN, { { A, 10.0 } }), MgPerPellet, MaxPellets);
	TestTrue(TEXT("An invalid eaten amount: every pellet is waste"), NoEaten.MealPellets.Num() == 0 && NoEaten.WastePellets == 10);
	TestEqual(TEXT("An invalid pellet size counts as 5 mg"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(50.0, 0.0, {}), NaN, MaxPellets).Num(), 10);
	TestEqual(TEXT("A cap below one still shows one pellet"), UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(50.0, 0.0, {}), MgPerPellet, 0).Num(), 1);

	// The rounding credits pass through: twelve fish eating the same take turns.
	TArray<TPair<FGuid, double>> Equal;
	for (int32 Index = 0; Index < 12; ++Index)
	{
		Equal.Emplace(FGuid(Index + 1, 0, 0, 4), 2.5);
	}
	TMap<FGuid, double> Credits;
	TMap<FGuid, int32> Totals;
	for (int32 Feeding = 0; Feeding < 2; ++Feeding)
	{
		// 60 mg is 12 pellets; half the food (30 mg) is eaten, so 6 pellets for 12 equal meals.
		const FAquariaFishSchoolSim::FFeedingPellets Pellets = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(60.0, 30.0, Equal), MgPerPellet, MaxPellets, &Credits);
		TestTrue(TEXT("Half of 12 pellets are eaten"), Pellets.WastePellets == 6 && Pellets.Num() == 12);
		for (const TPair<FGuid, int32>& Meal : Pellets.MealPellets)
		{
			Totals.FindOrAdd(Meal.Key) += Meal.Value;
		}
	}
	bool bTurns = Totals.Num() == 12;
	for (const TPair<FGuid, int32>& Total : Totals)
	{
		bTurns &= Total.Value == 1;
	}
	TestTrue(TEXT("Over two feedings each of twelve equal fish is shown one pellet"), bTurns);

	// The eaten count's rounding carries over too (InOutEatenCredit, as the school passes it), so
	// the meal pellets shown follow the food eaten. 300 mg is 60 pellets: 83.3 mg eaten (16.67
	// pellets) rounds to 17 every time without the carry, and a third of a pellet to none.
	auto MealPelletsOver = [&](double EatenMg, double* EatenCredit, double& OutWorstDrift, double& OutWorstMismatch)
	{
		TMap<FGuid, double> SplitCredits;
		int32 ShownMeals = 0;
		double ExactMeals = 0.0;
		OutWorstDrift = 0.0;
		OutWorstMismatch = 0.0;
		for (int32 Feeding = 0; Feeding < 30; ++Feeding)
		{
			const FAquariaFishSchoolSim::FFeedingPellets Pellets = UAquariaFishSchoolComponent::MakeFeedingPellets(
				MakeResult(300.0, EatenMg, { { A, 0.75 * EatenMg }, { B, 0.25 * EatenMg } }), MgPerPellet, MaxPellets, &SplitCredits, EatenCredit);
			ShownMeals += Pellets.Num() - Pellets.WastePellets;
			ExactMeals += 60.0 * (EatenMg / 300.0);
			OutWorstDrift = FMath::Max(OutWorstDrift, FMath::Abs(ShownMeals - ExactMeals));
			OutWorstMismatch = EatenCredit ? FMath::Max(OutWorstMismatch, FMath::Abs(*EatenCredit - (ExactMeals - ShownMeals))) : OutWorstMismatch;
		}
		return ShownMeals;
	};
	double Drift = 0.0;
	double Mismatch = 0.0;
	TestEqual(TEXT("Without the eaten carry, 30 feedings of 16.67 eaten pellets show 510 meal pellets (17 each)"), MealPelletsOver(250.0 / 3.0, nullptr, Drift, Mismatch), 510);
	double EatenCredit = 0.0;
	TestEqual(TEXT("With it, they show 500"), MealPelletsOver(250.0 / 3.0, &EatenCredit, Drift, Mismatch), 500);
	TestTrue(FString::Printf(TEXT("With it, the meal pellets shown stay within half a pellet of the food eaten (worst %.3f)"), Drift), Drift <= 0.5 + 1e-9);
	TestTrue(FString::Printf(TEXT("The eaten credit is what is still owed (worst difference %.2g)"), Mismatch), Mismatch <= 1e-9);
	TestEqual(TEXT("Without the eaten carry, a third of a pellet eaten never shows a meal pellet"), MealPelletsOver(5.0 / 3.0, nullptr, Drift, Mismatch), 0);
	EatenCredit = 0.0;
	TestEqual(TEXT("With it, a third of a pellet eaten shows a meal pellet every third feeding (10 in 30)"), MealPelletsOver(5.0 / 3.0, &EatenCredit, Drift, Mismatch), 10);
	TestTrue(FString::Printf(TEXT("With it, small feedings stay within half a pellet of the food eaten (worst %.3f)"), Drift), Drift <= 0.5 + 1e-9);

	// Eaten food with no finite meal above 0 mg (no meals at all, or only empty or invalid ones) has
	// nobody to show it: every pellet is waste and the carry stays as it was, whether the food
	// reported eaten rounds to pellets (30.2 of them here, so 30.45 owed with the carry) or to none
	// (0.2, so 0.45 owed). Storing what is left after the rounded eaten count (30.45 - 30, or
	// 0.45 - 0), as a feeding with a meal does, would leave about 0.45 either way.
	struct FNoMealCase
	{
		const TCHAR* What;
		TArray<TPair<FGuid, double>> Meals;
	};
	const FNoMealCase NoMealCases[] = {
		{ TEXT("without meals"), {} },
		{ TEXT("with only a 0 mg meal"), { { A, 0.0 } } },
		{ TEXT("with only an infinite meal"), { { A, std::numeric_limits<double>::infinity() } } },
	};
	for (const double EatenMg : { 151.0, 1.0 })
	{
		for (const FNoMealCase& NoMealCase : NoMealCases)
		{
			double Kept = 0.25;
			const FAquariaFishSchoolSim::FFeedingPellets NoMeals = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(300.0, EatenMg, NoMealCase.Meals), MgPerPellet, MaxPellets, nullptr, &Kept);
			TestTrue(FString::Printf(TEXT("%g mg eaten %s: all 60 pellets are waste and the eaten credit is kept (%.17g)"), EatenMg, NoMealCase.What, Kept),
				NoMeals.MealPellets.Num() == 0 && NoMeals.WastePellets == 60 && Kept == 0.25);
		}
	}
	// A credit that is not a number counts as nothing and is replaced.
	double Invalid = NaN;
	const FAquariaFishSchoolSim::FFeedingPellets AfterInvalid = UAquariaFishSchoolComponent::MakeFeedingPellets(MakeResult(300.0, 65.0, { { A, 50.0 }, { B, 15.0 } }), MgPerPellet, MaxPellets, nullptr, &Invalid);
	TestTrue(TEXT("An invalid eaten credit counts as nothing (13 meal pellets) and is replaced by what is owed (none)"),
		AfterInvalid.Num() - AfterInvalid.WastePellets == 13 && FMath::Abs(Invalid) <= 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishPickingTest, "Aquaria.Fish.School.RayPicking", AquariaFishTests::Flags)

bool FAquariaFishPickingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 21);
	const FAquariaFishSchoolSim::FFish& Target = School.GetFish()[3];
	const FVector Origin(-200.0, Target.Position.Y, Target.Position.Z);
	double Distance = 0.0;
	const int32 Hit = School.FindFishAlongRay(Origin, FVector::ForwardVector, 1000.0, &Distance);
	TestTrue(TEXT("A ray through a fish hits a fish"), Hit != INDEX_NONE);
	TestTrue(TEXT("The hit is no farther than the aimed-at fish"), Distance <= FVector::Dist(Origin, Target.Position));
	TestEqual(TEXT("A ray pointing away hits nothing"), School.FindFishAlongRay(Origin, -FVector::ForwardVector, 1000.0), INDEX_NONE);
	TestEqual(TEXT("A zero direction hits nothing"), School.FindFishAlongRay(Origin, FVector::ZeroVector, 1000.0), INDEX_NONE);
	TestEqual(TEXT("A too-short ray hits nothing"), School.FindFishAlongRay(Origin, FVector::ForwardVector, 10.0), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishPerformanceTest, "Aquaria.Fish.School.PerformanceProbe64Fish", AquariaFishTests::Flags)

bool FAquariaFishPerformanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	const FSliceTank Tank;
	FAquariaFishSchoolSim School;
	School.Configure(Tank.Water, Tank.Water, { MakeNeon(), MakeCory(), MakeGourami() }, Tank.Obstacles, 64);
	for (int32 Index = 0; Index < 64; ++Index)
	{
		School.AddFish(FGuid(6, 4, 0, Index), Index % 3);
	}
	School.DropFeeding(FVector(0.0, 0.0, 47.0), 8.0, FeedingForAll(School, 60, 0));

	const int32 Frames = 10 * 60;
	const double Start = FPlatformTime::Seconds();
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		School.Tick(1.0 / 60.0);
	}
	const double MsPerFrame = 1000.0 * (FPlatformTime::Seconds() - Start) / Frames;
	AddInfo(FString::Printf(TEXT("64 fish + 60 pellets: %.3f ms per 60 Hz frame on this machine (development build)"), MsPerFrame));
	// Loose guard against accidental O(n^3) work; real budgets are set after profiling on the target PC.
	TestTrue(TEXT("Under 4 ms per frame for a full tank"), MsPerFrame < 4.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishSetObstaclesTest, "Aquaria.Fish.School.ObstaclesChangeWithoutRestart", AquariaFishTests::Flags)

bool FAquariaFishSetObstaclesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// The aquascape changes while the fish swim: an item appears right where a fish is.
	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 7);
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		School.Tick(1.0 / 60.0);
	}
	const int32 FishCount = School.GetFish().Num();
	const FGuid FirstFish = School.GetFish()[0].FishId;
	const FVector Where = School.GetFish()[0].Position;
	TArray<FAquariaSwimObstacle> Obstacles = School.GetObstacles();
	Obstacles.Add({ Where, Where + FVector(0.0, 3.0, 0.0), 4.0 });
	const int32 Moved = School.SetObstacles(Obstacles);
	TestTrue(FString::Printf(TEXT("The fish in the new item's way moved out of it (%d moved)"), Moved), Moved >= 1);
	TestEqual(TEXT("The school has the new obstacles"), School.GetObstacles().Num(), Obstacles.Num());
	TestTrue(TEXT("The fish are kept, not restarted"), School.GetFish().Num() == FishCount && School.GetFish()[0].FishId == FirstFish);
	auto AllValid = [&School]()
	{
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			if (!School.IsValidFishPosition(Fish.ProfileIndex, Fish.Position))
			{
				return false;
			}
		}
		return true;
	};
	TestTrue(TEXT("Every fish is clear of the obstacles at once"), AllValid());
	bool bStayedValid = true;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		School.Tick(1.0 / 60.0);
		bStayedValid &= AllValid();
	}
	TestTrue(TEXT("...and stays clear while it swims on"), bStayedValid);

	Obstacles.Add({ FVector(std::numeric_limits<double>::quiet_NaN()), FVector::ZeroVector, 2.0 });
	Obstacles.Add({ FVector::ZeroVector, FVector::ZeroVector, -1.0 });
	School.SetObstacles(Obstacles);
	TestEqual(TEXT("Obstacles that are not usable are dropped"), School.GetObstacles().Num(), Obstacles.Num() - 2);
	TestEqual(TEXT("Taking every obstacle away moves no fish"), School.SetObstacles({}), 0);
	return true;
}

namespace AquariaFishTests
{
	/** Counts drawn points of every shown fish outside the water or inside an obstacle. */
	void CountContainmentFailures(const FAquariaFishSchoolSim& School, const FBox& Water, int64& InOutOutside, int64& InOutInside, double& InOutWorstOutside)
	{
		const FBox Allowed = Water.ExpandBy(1e-3);
		TArray<FVector> Points;
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			if (Fish.bHidden)
			{
				continue;
			}
			Points.Reset();
			AppendDrawnPoints(School.GetProfiles()[Fish.ProfileIndex].GetShape(), Fish.GetPose(), Points);
			for (const FVector& Point : Points)
			{
				if (!Allowed.IsInsideOrOn(Point))
				{
					++InOutOutside;
					InOutWorstOutside = FMath::Max(InOutWorstOutside, FMath::Sqrt(Water.ComputeSquaredDistanceToPoint(Point)));
				}
				for (const FAquariaSwimObstacle& Obstacle : School.GetObstacles())
				{
					InOutInside += FAquariaFishSchoolSim::DistanceToObstacle(Obstacle, Point) < -1e-3 ? 1 : 0;
				}
			}
		}
	}

	/** A dead fish at rest: in its dead band, and either on the band's floor or unable to sink further (on an item). */
	bool IsDeadFishAtRest(const FAquariaFishSchoolSim& School, const FAquariaFishSchoolSim::FFish& Fish, bool& bOutOnFloor)
	{
		const FVector2D Band = School.GetDeadBand(Fish.ProfileIndex);
		bOutOnFloor = Fish.Position.Z <= Band.X + 1e-6;
		const double Step = FMath::Max(School.GetSettings().DeadSinkSpeedCmPerSec, 0.0) / 60.0;
		const FVector Below(Fish.Position.X, Fish.Position.Y, FMath::Max(Fish.Position.Z - Step, Band.X));
		return Fish.Position.Z >= Band.X - 1e-6 && Fish.Position.Z <= Band.Y + 1e-6
			&& (bOutOnFloor || !School.IsValidFishPosition(Fish.ProfileIndex, Below));
	}

	/** Fish-substeps counted by one more frame, and the substeps it took. */
	TPair<int64, int64> CountOneFrame(FAquariaFishSchoolSim& School)
	{
		const int64 FishBefore = School.GetStats().FishSubsteps;
		const int64 StepsBefore = School.GetStats().Substeps;
		School.Tick(1.0 / 60.0);
		return { School.GetStats().FishSubsteps - FishBefore, School.GetStats().Substeps - StepsBefore };
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishSchoolDeathTest, "Aquaria.Fish.School.DeadFishSinkRollAndStayContained", AquariaFishTests::Flags)

bool FAquariaFishSchoolDeathTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	const FSliceTank Tank;
	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 4242);
	const FAquariaFishSchoolSim::FSettings& Settings = School.GetSettings();
	const double Dt = 1.0 / 60.0;
	for (int32 Frame = 0; Frame < 5 * 60; ++Frame)
	{
		School.Tick(Dt);
	}

	// Every other fish dies, one every 2 s, while a feeding shared by all is in the water, so the
	// dying fish's pellets must go to the living: 6 neons, 3 corydoras and a gourami die.
	constexpr int32 MealPellets = 40;
	constexpr int32 WastePellets = 4;
	TestEqual(TEXT("The feeding is shown in full"),
		School.DropFeeding(FVector(-15.0, -12.0, 47.0), 6.0, FeedingForAll(School, MealPellets, WastePellets)), MealPellets + WastePellets);
	TArray<int32> Dying;
	for (int32 Index = 0; Index < School.GetFish().Num(); Index += 2)
	{
		Dying.Add(Index);
	}
	TArray<int32> EatenAtDeath;
	EatenAtDeath.Init(0, School.GetFish().Num());

	int64 OutsideWater = 0;
	int64 InsideObstacles = 0;
	double WorstOutside = 0.0;
	int32 BookkeepingProblems = 0;
	FString FirstBookkeepingProblem;
	int32 DeadFishChasing = 0;
	int32 Deaths = 0;
	for (int32 Frame = 0; Frame < 90 * 60; ++Frame)
	{
		if (Deaths < Dying.Num() && Frame == (1 + 2 * Deaths) * 60)
		{
			const int32 Index = Dying[Deaths++];
			const FGuid VictimId = School.GetFish()[Index].FishId;
			EatenAtDeath[Index] = School.GetFish()[Index].PelletsEaten;
			TestTrue(TEXT("A swimming fish can die"), School.SetFishDead(VictimId));
			TestEqual(TEXT("A dead fish owns no pellets"), School.GetFish()[Index].OwnedPellets, 0);
		}
		School.Tick(Dt);
		const FString Problem = FindPelletBookkeepingProblem(School);
		if (!Problem.IsEmpty() && BookkeepingProblems++ == 0)
		{
			FirstBookkeepingProblem = Problem;
		}
		for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
		{
			DeadFishChasing += Fish.bDead && (Fish.OwnedPellets != 0 || Fish.TargetPelletId != 0) ? 1 : 0;
		}
		CountContainmentFailures(School, Tank.Water, OutsideWater, InsideObstacles, WorstOutside);
	}

	TestEqual(TEXT("Every chosen fish died"), Deaths, Dying.Num());
	TestEqual(TEXT("No drawn point of a living or dead fish leaves the water"), OutsideWater, int64(0));
	if (OutsideWater > 0)
	{
		AddInfo(FString::Printf(TEXT("Worst excursion outside the water: %.4f cm"), WorstOutside));
	}
	TestEqual(TEXT("No drawn point of a living or dead fish enters a rock or pipe"), InsideObstacles, int64(0));
	TestEqual(TEXT("Pellet owners and chase targets always agree with the pellets"), BookkeepingProblems, 0);
	if (BookkeepingProblems > 0)
	{
		AddInfo(FString::Printf(TEXT("First bookkeeping problem: %s"), *FirstBookkeepingProblem));
	}
	TestEqual(TEXT("A dead fish never owns or chases a pellet"), DeadFishChasing, 0);
	const FAquariaFishSchoolSim::FStats& Stats = School.GetStats();
	TestEqual(TEXT("No non-finite state had to be repaired"), Stats.InvalidStateRecoveries, int64(0));
	TestEqual(TEXT("Every meal pellet was eaten (by the living, or unseen)"), Stats.PelletsEaten + Stats.PelletsEatenUnseen, int64(MealPellets));
	TestEqual(TEXT("No pellet is left in the tank"), School.GetPellets().Num(), 0);
	TestEqual(TEXT("No pellet is left in the queue"), School.GetQueuedPelletCount(), 0);
	TestEqual(TEXT("Ten fish still swim"), School.GetSwimmingCount(), 10);

	int32 OnFloor = 0;
	FString Heights;
	for (const int32 Index : Dying)
	{
		const FAquariaFishSchoolSim::FFish& Fish = School.GetFish()[Index];
		const FString Name = FString::Printf(TEXT("Dead fish %d (profile %d)"), Index, Fish.ProfileIndex);
		TestTrue(Name + TEXT(" is dead and shown"), Fish.bDead && !Fish.bHidden && !Fish.IsSwimming());
		TestEqual(Name + TEXT(" ate nothing after it died"), Fish.PelletsEaten, EatenAtDeath[Index]);
		TestEqual(Name + TEXT(" lies on its side"), Fish.RollDeg, Settings.DeadRollDeg, 1e-9);
		TestEqual(Name + TEXT(" is still"), Fish.Speed, 0.0);
		TestEqual(Name + TEXT(" has a straight tail"), Fish.TailPhaseRad, AquariaFishBodyPlan::StraightTailPhaseRad);
		TestEqual(Name + TEXT(" lies level"), Fish.Heading.Z, 0.0, 1e-9);
		bool bOnFloor = false;
		TestTrue(Name + TEXT(" rests on the bottom or on an item"), IsDeadFishAtRest(School, Fish, bOnFloor));
		OnFloor += bOnFloor ? 1 : 0;
		Heights += FString::Printf(TEXT(" %.1f"), Fish.Position.Z - School.GetDeadBand(Fish.ProfileIndex).X);
	}
	AddInfo(FString::Printf(TEXT("%d of %d dead fish rest on the bottom, the rest on items; cm above the bottom:%s"), OnFloor, Dying.Num(), *Heights));

	const TPair<int64, int64> Counted = CountOneFrame(School);
	TestEqual(TEXT("Only swimming fish count as fish-substeps"), Counted.Key, 10 * Counted.Value);

	// Taking a dead fish out hides it.
	const FGuid FirstDead = School.GetFish()[Dying[0]].FishId;
	TestFalse(TEXT("A dead fish cannot die again"), School.SetFishDead(FirstDead));
	TestFalse(TEXT("An unknown fish cannot die"), School.SetFishDead(FGuid(1, 2, 3, 4)));
	TestTrue(TEXT("A dead fish can be taken out"), School.HideFish(FirstDead));
	TestFalse(TEXT("A hidden fish cannot be hidden again"), School.HideFish(FirstDead));
	TestFalse(TEXT("A hidden fish cannot die"), School.SetFishDead(FirstDead));
	TestEqual(TEXT("Hiding a dead fish leaves the swimming count alone"), School.GetSwimmingCount(), 10);

	// Hiding a living fish (gone from the simulation) stops it at once.
	const int32 Living = 1;
	const FGuid LivingId = School.GetFish()[Living].FishId;
	TestTrue(TEXT("A living fish can be hidden"), School.HideFish(LivingId));
	TestEqual(TEXT("A hidden fish does not swim"), School.GetSwimmingCount(), 9);
	const FVector HiddenAt = School.GetFish()[Living].Position;
	for (int32 Frame = 0; Frame < 2 * 60; ++Frame)
	{
		School.Tick(Dt);
	}
	TestEqual(TEXT("A hidden fish is not simulated"), School.GetFish()[Living].Position, HiddenAt);
	const TPair<int64, int64> CountedAfterHiding = CountOneFrame(School);
	TestEqual(TEXT("A hidden fish is not counted"), CountedAfterHiding.Key, 9 * CountedAfterHiding.Value);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishDeadAtRestTest, "Aquaria.Fish.School.DeadFishLoadedAtRestAreContained", AquariaFishTests::Flags)

bool FAquariaFishDeadAtRestTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	// A loaded tank shows its dead fish lying on the bottom (or on an item) at once.
	const FSliceTank Tank;
	FAquariaFishSchoolSim School;
	StockSliceSchool(School, 99);
	for (int32 Frame = 0; Frame < 3 * 60; ++Frame)
	{
		School.Tick(1.0 / 60.0);
	}
	int32 PlacedOnFloor = 0;
	for (const FAquariaFishSchoolSim::FFish& Fish : TArray<FAquariaFishSchoolSim::FFish>(School.GetFish()))
	{
		TestTrue(TEXT("Each fish can be placed dead"), School.SetFishDead(Fish.FishId, true));
		const FAquariaFishSchoolSim::FFish& Dead = School.GetFish()[School.FindFishIndex(Fish.FishId)];
		TestEqual(TEXT("It is rolled onto its side at once"), Dead.RollDeg, School.GetSettings().DeadRollDeg, 1e-9);
		bool bOnFloor = false;
		TestTrue(TEXT("It is put where it comes to rest: on the bottom or on an item"), IsDeadFishAtRest(School, Dead, bOnFloor));
		PlacedOnFloor += bOnFloor ? 1 : 0;
	}
	TestEqual(TEXT("No fish swims"), School.GetSwimmingCount(), 0);
	AddInfo(FString::Printf(TEXT("%d of 20 dead fish were put on the bottom, the rest on items"), PlacedOnFloor));
	int64 OutsideWater = 0;
	int64 InsideObstacles = 0;
	double WorstOutside = 0.0;
	CountContainmentFailures(School, Tank.Water, OutsideWater, InsideObstacles, WorstOutside);

	// None of them moves after that.
	TArray<FVector> Placed;
	for (const FAquariaFishSchoolSim::FFish& Fish : School.GetFish())
	{
		Placed.Add(Fish.Position);
	}
	for (int32 Frame = 0; Frame < 40 * 60; ++Frame)
	{
		School.Tick(1.0 / 60.0);
		CountContainmentFailures(School, Tank.Water, OutsideWater, InsideObstacles, WorstOutside);
	}
	TestEqual(TEXT("No drawn point of a dead fish leaves the water"), OutsideWater, int64(0));
	TestEqual(TEXT("No drawn point of a dead fish enters a rock or pipe"), InsideObstacles, int64(0));
	int32 Moved = 0;
	for (int32 Index = 0; Index < School.GetFish().Num(); ++Index)
	{
		const FAquariaFishSchoolSim::FFish& Fish = School.GetFish()[Index];
		bool bOnFloor = false;
		TestTrue(FString::Printf(TEXT("Dead fish %d rests"), Index), IsDeadFishAtRest(School, Fish, bOnFloor));
		Moved += Fish.Position.Equals(Placed[Index], 1e-9) ? 0 : 1;
	}
	TestEqual(TEXT("No fish placed at rest moves afterwards"), Moved, 0);
	const TPair<int64, int64> Counted = CountOneFrame(School);
	TestEqual(TEXT("No fish-substeps are counted with every fish dead"), Counted.Key, int64(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishVigorTest, "Aquaria.Fish.School.WeakFishSwimSlower", AquariaFishTests::Flags)

bool FAquariaFishVigorTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	FAquariaFishSchoolSim Healthy;
	FAquariaFishSchoolSim Weak;
	StockSliceSchool(Healthy, 31);
	StockSliceSchool(Weak, 31);
	const FGuid First = Weak.GetFish()[0].FishId;
	TestFalse(TEXT("Full vigor is the default: setting it changes nothing"), Weak.SetFishVigor(First, 1.0));
	TestFalse(TEXT("A non-finite vigor is refused"), Weak.SetFishVigor(First, std::numeric_limits<double>::quiet_NaN()));
	TestFalse(TEXT("An unknown fish's vigor cannot be set"), Weak.SetFishVigor(FGuid(1, 2, 3, 4), 0.5));
	for (const FAquariaFishSchoolSim::FFish& Fish : TArray<FAquariaFishSchoolSim::FFish>(Weak.GetFish()))
	{
		TestTrue(TEXT("Vigor can be lowered"), Weak.SetFishVigor(Fish.FishId, -0.5));
	}
	TestEqual(TEXT("Vigor is clamped to 0..1"), Weak.GetFish()[0].Vigor, 0.0);

	double HealthyPath = 0.0;
	double WeakPath = 0.0;
	for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
	{
		TArray<FVector> HealthyBefore;
		TArray<FVector> WeakBefore;
		for (int32 Index = 0; Index < Healthy.GetFish().Num(); ++Index)
		{
			HealthyBefore.Add(Healthy.GetFish()[Index].Position);
			WeakBefore.Add(Weak.GetFish()[Index].Position);
		}
		Healthy.Tick(1.0 / 60.0);
		Weak.Tick(1.0 / 60.0);
		for (int32 Index = 0; Index < Healthy.GetFish().Num(); ++Index)
		{
			HealthyPath += FVector::Dist(Healthy.GetFish()[Index].Position, HealthyBefore[Index]);
			WeakPath += FVector::Dist(Weak.GetFish()[Index].Position, WeakBefore[Index]);
		}
	}
	const double Share = HealthyPath > 0.0 ? WeakPath / HealthyPath : 1.0;
	TestTrue(FString::Printf(TEXT("Fish with no vigor swim much less (%.0f%% of the healthy school's path; at most 75%%)"), 100.0 * Share), Share <= 0.75);
	AddInfo(FString::Printf(TEXT("In 60 s fish with no vigor swam %.0f%% as far as healthy fish"), 100.0 * Share));
	TestTrue(TEXT("Weak fish still move"), WeakPath > 0.0);
	TestEqual(TEXT("Weak fish still swim (they are alive)"), Weak.GetSwimmingCount(), 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishRestingHeightTest, "Aquaria.Fish.BodyPlan.RestingHalfHeightBoundsTheDrawnFish", AquariaFishTests::Flags)

bool FAquariaFishRestingHeightTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishTests;

	const FAquariaSwimProfile Profiles[] = { MakeNeon(), MakeCory(), MakeGourami() };
	const double Rolls[] = { 0.0, 20.0, 45.0, 70.0, 80.0, 90.0, -80.0 };
	const FVector Headings[] = { FVector::ForwardVector, FVector(1.0, 1.0, 0.0).GetSafeNormal(), FVector(-0.3, 1.0, 0.0).GetSafeNormal() };
	TArray<FVector> Points;
	double LoosestShare = 1.0;
	for (const FAquariaSwimProfile& Profile : Profiles)
	{
		const AquariaFishBodyPlan::FShape Shape = Profile.GetShape();
		for (const double Roll : Rolls)
		{
			const double Bound = AquariaFishBodyPlan::GetRestingHalfHeightCm(Shape, FMath::Abs(Roll));
			for (const FVector& Heading : Headings)
			{
				AquariaFishBodyPlan::FPose Pose;
				Pose.Position = FVector(3.0, -2.0, 10.0);
				Pose.Heading = Heading;
				Pose.TailPhaseRad = AquariaFishBodyPlan::StraightTailPhaseRad;
				Pose.RollDeg = Roll;
				Points.Reset();
				AppendDrawnPoints(Shape, Pose, Points);
				double HalfHeight = 0.0;
				for (const FVector& Point : Points)
				{
					HalfHeight = FMath::Max(HalfHeight, FMath::Abs(Point.Z - Pose.Position.Z));
				}
				TestTrue(FString::Printf(TEXT("The bound covers a %.1f cm fish rolled %.0f degrees (%.4f <= %.4f cm)"), Shape.LengthCm, Roll, HalfHeight, Bound),
					HalfHeight <= Bound + 1e-6);
				LoosestShare = FMath::Min(LoosestShare, Bound > 0.0 ? HalfHeight / Bound : 0.0);
			}
		}
	}
	// Not wastefully loose: the band a dead fish rests in stays close to the bottom.
	AddInfo(FString::Printf(TEXT("The drawn fish reaches at least %.0f%% of the resting half-height bound"), 100.0 * LoosestShare));
	TestTrue(FString::Printf(TEXT("The bound is reasonably tight (the drawn fish reaches at least %.0f%% of it; at least 60%%)"), 100.0 * LoosestShare), LoosestShare >= 0.6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishIndividualLookTest, "Aquaria.Fish.BodyPlan.IndividualSizeAndTone", AquariaFishTests::Flags)

bool FAquariaFishIndividualLookTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishBodyPlan;

	// Each fish a little different (M43): a size share and a tone fixed by its id, within their
	// ranges, never bigger than its species' length, spread across the ranges and independent.
	TestEqual(TEXT("An invalid id: the species' own size"), GetIndividualSizeShare(FGuid()), 1.0);
	TestEqual(TEXT("...and tone"), GetIndividualTone(FGuid()), 1.0);
	const FGuid Id(0x12345678u, 0x9abcdef0u, 0x0fedcba9u, 0x87654321u);
	TestEqual(TEXT("The same id: the same size"), GetIndividualSizeShare(Id), GetIndividualSizeShare(FGuid(0x12345678u, 0x9abcdef0u, 0x0fedcba9u, 0x87654321u)));
	TestEqual(TEXT("...and tone"), GetIndividualTone(Id), GetIndividualTone(FGuid(0x12345678u, 0x9abcdef0u, 0x0fedcba9u, 0x87654321u)));
	// The draws are the two halves of the id's MurmurHash3 (x86, 32-bit, seed 0): here 0x3bc9bef7,
	// so 48887 and 15305 of 65535. Fixed, whatever engine builds the game.
	TestEqual(TEXT("The size is the low half of the id's MurmurHash3"), GetIndividualSizeShare(Id), 1.0 - (1.0 - IndividualSizeShareMin) * FMath::Square(48887.0 / 65535.0), 1e-12);
	TestEqual(TEXT("...the tone its high half"), GetIndividualTone(Id), IndividualToneMin + (IndividualToneMax - IndividualToneMin) * (15305.0 / 65535.0), 1e-12);
	TestTrue(TEXT("The tone stays near 1: a white fin barely clips"), IndividualToneMax <= 1.06 + 1e-12 && IndividualToneMin < 1.0);

	constexpr int32 Count = 2000;
	double SizeLow = 2.0, SizeHigh = -1.0, ToneLow = 2.0, ToneHigh = -1.0, SizeSum = 0.0, ToneSum = 0.0, Cross = 0.0, SizeSquares = 0.0, ToneSquares = 0.0;
	int32 NearFull = 0;
	TArray<double> Sizes;
	TArray<double> Tones;
	// Fixed ids, so the test gives the same answer every run: random ones (as FGuid::NewGuid makes,
	// here from a seeded stream) and counting ones (as a seeded run might).
	const FRandomStream Stream(0x41515541);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		uint32 Words[4] = { static_cast<uint32>(Index), 0u, 0u, 1u };
		if (Index % 2 == 0)
		{
			for (uint32& Word : Words)
			{
				Word = Stream.GetUnsignedInt();
			}
		}
		const FGuid Fish(Words[0], Words[1], Words[2], Words[3]);
		const double Size = GetIndividualSizeShare(Fish);
		const double Tone = GetIndividualTone(Fish);
		Sizes.Add(Size);
		Tones.Add(Tone);
		SizeLow = FMath::Min(SizeLow, Size);
		SizeHigh = FMath::Max(SizeHigh, Size);
		ToneLow = FMath::Min(ToneLow, Tone);
		ToneHigh = FMath::Max(ToneHigh, Tone);
		SizeSum += Size;
		ToneSum += Tone;
		NearFull += Size >= 0.97 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("Sizes lie within %.2f..1 (%.4f..%.4f): never bigger than the species"), IndividualSizeShareMin, SizeLow, SizeHigh),
		SizeLow >= IndividualSizeShareMin && SizeHigh <= 1.0);
	TestTrue(FString::Printf(TEXT("...and spread across it (%.4f..%.4f)"), SizeLow, SizeHigh), SizeLow < IndividualSizeShareMin + 0.01 && SizeHigh > 0.995);
	// Half are expected at 97% or more (1 - 0.12 v^2 >= 0.97 for v <= 0.5); 45% allows for the draw.
	TestTrue(FString::Printf(TEXT("Most fish are near their species' length (%d of %d at 97%% or more; at least 45%%)"), NearFull, Count), NearFull >= Count * 45 / 100);
	TestTrue(FString::Printf(TEXT("Tones lie within %.2f..%.2f (%.4f..%.4f)"), IndividualToneMin, IndividualToneMax, ToneLow, ToneHigh),
		ToneLow >= IndividualToneMin && ToneHigh <= IndividualToneMax);
	TestTrue(FString::Printf(TEXT("...spread across it (%.4f..%.4f)"), ToneLow, ToneHigh), ToneLow < IndividualToneMin + 0.01 && ToneHigh > IndividualToneMax - 0.01);
	const double ToneMean = ToneSum / Count;
	TestTrue(FString::Printf(TEXT("...and centred (mean %.4f)"), ToneMean), FMath::Abs(ToneMean - 0.5 * (IndividualToneMin + IndividualToneMax)) < 0.01);
	const double SizeMean = SizeSum / Count;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Cross += (Sizes[Index] - SizeMean) * (Tones[Index] - ToneMean);
		SizeSquares += FMath::Square(Sizes[Index] - SizeMean);
		ToneSquares += FMath::Square(Tones[Index] - ToneMean);
	}
	const double Correlation = Cross / FMath::Sqrt(SizeSquares * ToneSquares);
	TestTrue(FString::Printf(TEXT("A fish's size says nothing of its tone (correlation %.3f)"), Correlation), FMath::Abs(Correlation) < 0.1);

	// The drawn size: the share scales the art; it never draws a fish bigger than its species.
	FShape Shape;
	Shape.LengthCm = 5.0;
	FPose Pose;
	TestTrue(TEXT("The art is drawn at the share of the species' length"),
		ComputeArtTransform(Shape, Pose, 0.9).GetScale3D().Equals(FVector(0.9 * 5.0 / ArtMeshLengthCm), 1e-12));
	TestTrue(TEXT("...at the species' length by default"), ComputeArtTransform(Shape, Pose).GetScale3D().Equals(FVector(5.0 / ArtMeshLengthCm), 1e-12));
	TestTrue(TEXT("...never bigger"), ComputeArtTransform(Shape, Pose, 1.5).GetScale3D().Equals(FVector(5.0 / ArtMeshLengthCm), 1e-12));
	TestTrue(TEXT("...and a share that is not a number draws it at its species' length"), ComputeArtTransform(Shape, Pose, NAN).GetScale3D().Equals(FVector(5.0 / ArtMeshLengthCm), 1e-12));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
