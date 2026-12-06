// Aquascape placement rules, shapes, obstacles and undo history: pure functions and plain data,
// tested without a world. Aquaria.World.Aquascape tests the tank actor that uses them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaTestHelpers.h"
#include "Scape/AquariaScapeHistory.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankGeometry.h"
#include <limits>

namespace AquariaScapeTests
{
	FAquariaScapeFootprint MakeRound(double X, double Y, double Radius)
	{
		FAquariaScapeFootprint Footprint;
		Footprint.Center = FVector2D(X, Y);
		Footprint.bRound = true;
		Footprint.RadiusCm = Radius;
		return Footprint;
	}

	FAquariaScapeFootprint MakeRect(double X, double Y, double HalfX, double HalfY, double YawDeg)
	{
		FAquariaScapeFootprint Footprint;
		Footprint.Center = FVector2D(X, Y);
		Footprint.bRound = false;
		Footprint.HalfExtentsCm = FVector2D(HalfX, HalfY);
		Footprint.YawDeg = YawDeg;
		return Footprint;
	}

	/** Whether every obstacle matches one of Expected (same ends in either order, same radius). */
	bool SameCapsules(const TArray<FAquariaSwimObstacle>& Actual, const TArray<FAquariaSwimObstacle>& Expected, double Tolerance = 1e-9)
	{
		if (Actual.Num() != Expected.Num())
		{
			return false;
		}
		TArray<bool> Used;
		Used.Init(false, Expected.Num());
		for (const FAquariaSwimObstacle& Capsule : Actual)
		{
			bool bFound = false;
			for (int32 Index = 0; Index < Expected.Num() && !bFound; ++Index)
			{
				const FAquariaSwimObstacle& Wanted = Expected[Index];
				const bool bSameEnds = (Capsule.PointA.Equals(Wanted.PointA, Tolerance) && Capsule.PointB.Equals(Wanted.PointB, Tolerance))
					|| (Capsule.PointA.Equals(Wanted.PointB, Tolerance) && Capsule.PointB.Equals(Wanted.PointA, Tolerance));
				if (!Used[Index] && bSameEnds && FMath::IsNearlyEqual(Capsule.RadiusCm, Wanted.RadiusCm, Tolerance))
				{
					Used[Index] = true;
					bFound = true;
				}
			}
			if (!bFound)
			{
				return false;
			}
		}
		return true;
	}

	FString Describe(const FAquariaScapeCheck& Check)
	{
		TArray<FString> Reasons;
		for (const FText& Reason : Check.Reasons)
		{
			Reasons.Add(Reason.ToString());
		}
		return Reasons.IsEmpty() ? TEXT("no problems") : FString::Join(Reasons, TEXT(" | "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeFootprintTest, "Aquaria.Scape.Footprints", AquariaTest::Flags)

bool FAquariaScapeFootprintTest::RunTest(const FString& Parameters)
{
	using namespace AquariaScapeTests;

	// Touching is not overlapping; overlapping by a tenth of a millimetre is.
	TestFalse(TEXT("Circles that touch do not overlap"), MakeRound(0.0, 0.0, 5.0).Overlaps(MakeRound(10.0, 0.0, 5.0)));
	TestTrue(TEXT("Circles closer than their radii overlap"), MakeRound(0.0, 0.0, 5.0).Overlaps(MakeRound(9.99, 0.0, 5.0)));

	TestFalse(TEXT("A circle touching a rectangle's side does not overlap it"), MakeRound(0.0, 0.0, 5.0).Overlaps(MakeRect(9.0, 0.0, 4.0, 6.0, 0.0)));
	TestTrue(TEXT("A circle into a rectangle's side overlaps it"), MakeRound(0.0, 0.0, 5.0).Overlaps(MakeRect(8.9, 0.0, 4.0, 6.0, 0.0)));
	TestTrue(TEXT("Circle and rectangle overlap either way round"), MakeRect(8.9, 0.0, 4.0, 6.0, 0.0).Overlaps(MakeRound(0.0, 0.0, 5.0)));
	// Off the corner (4, 4): 1.5 cm out on both axes is 2.12 cm away, 1.3 cm out is 1.84 cm.
	TestFalse(TEXT("A circle off a rectangle's corner does not overlap it"), MakeRect(0.0, 0.0, 4.0, 4.0, 0.0).Overlaps(MakeRound(5.5, 5.5, 2.0)));
	TestTrue(TEXT("A circle over a rectangle's corner overlaps it"), MakeRect(0.0, 0.0, 4.0, 4.0, 0.0).Overlaps(MakeRound(5.3, 5.3, 2.0)));
	TestTrue(TEXT("A circle inside a rectangle overlaps it"), MakeRect(0.0, 0.0, 10.0, 10.0, 0.0).Overlaps(MakeRound(1.0, 1.0, 0.5)));
	// Turned: the circle sits off the end of a rectangle turned 90 degrees, then beside it.
	TestFalse(TEXT("A circle past the end of a turned rectangle does not overlap it"), MakeRect(0.0, 0.0, 10.0, 1.0, 90.0).Overlaps(MakeRound(0.0, 12.0, 1.5)));
	TestTrue(TEXT("A circle over the side of a turned rectangle overlaps it"), MakeRect(0.0, 0.0, 10.0, 1.0, 90.0).Overlaps(MakeRound(1.5, 5.0, 1.0)));

	TestFalse(TEXT("Parallel strips apart do not overlap"), MakeRect(0.0, 0.0, 10.0, 1.0, 0.0).Overlaps(MakeRect(0.0, 5.0, 10.0, 1.0, 0.0)));
	TestTrue(TEXT("Crossed strips overlap"), MakeRect(0.0, 0.0, 10.0, 1.0, 0.0).Overlaps(MakeRect(0.0, 5.0, 10.0, 1.0, 90.0)));
	TestFalse(TEXT("A diagonal strip just above a strip's end does not overlap it"), MakeRect(0.0, 0.0, 10.0, 1.0, 0.0).Overlaps(MakeRect(9.0, 9.0, 10.0, 1.0, 45.0)));
	TestTrue(TEXT("A diagonal strip over a strip's end overlaps it"), MakeRect(0.0, 0.0, 10.0, 1.0, 0.0).Overlaps(MakeRect(8.0, 8.0, 10.0, 1.0, 45.0)));
	// Their bounding boxes overlap, but the strips run side by side 7.07 cm apart.
	const FAquariaScapeFootprint DiagonalA = MakeRect(0.0, 0.0, 10.0, 0.5, 45.0);
	const FAquariaScapeFootprint DiagonalB = MakeRect(5.0, -5.0, 10.0, 0.5, 45.0);
	TestTrue(TEXT("The side-by-side diagonal strips' bounds overlap"), DiagonalA.GetBounds().Intersect(DiagonalB.GetBounds()));
	TestFalse(TEXT("Side-by-side diagonal strips do not overlap (turned shapes, not their bounds)"), DiagonalA.Overlaps(DiagonalB));

	const FBox2D Bounds = MakeRect(1.0, 1.0, 4.0, 2.0, 90.0).GetBounds();
	TestTrue(TEXT("A turned rectangle's bounds swap its sides"), Bounds.Min.Equals(FVector2D(-1.0, -3.0), 1e-9) && Bounds.Max.Equals(FVector2D(3.0, 5.0), 1e-9));
	const FBox2D RoundBounds = MakeRound(2.0, -1.0, 3.0).GetBounds();
	TestTrue(TEXT("A circle's bounds"), RoundBounds.Min.Equals(FVector2D(-1.0, -4.0), 1e-12) && RoundBounds.Max.Equals(FVector2D(5.0, 2.0), 1e-12));

	TestEqual(TEXT("Yaw -90 is 270"), AquariaScapePlacement::NormalizeYaw(-90.0), 270.0, 1e-12);
	TestEqual(TEXT("Yaw 725 is 5"), AquariaScapePlacement::NormalizeYaw(725.0), 5.0, 1e-12);
	TestEqual(TEXT("Yaw 360 is 0"), AquariaScapePlacement::NormalizeYaw(360.0), 0.0, 0.0);
	TestEqual(TEXT("A yaw that is not a number is 0"), AquariaScapePlacement::NormalizeYaw(std::numeric_limits<double>::quiet_NaN()), 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeObstacleTest, "Aquaria.Scape.ObstaclesAndShapes", AquariaTest::Flags)

bool FAquariaScapeObstacleTest::RunTest(const FString& Parameters)
{
	using namespace AquariaScapeTests;
	using namespace AquariaScapePlacement;

	const AquariaTest::FTestScape Scape;
	auto ObstaclesOf = [](const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item)
	{
		TArray<FAquariaSwimObstacle> Obstacles;
		AppendObstacles(Definition, Item, Obstacles);
		return Obstacles;
	};

	// A 2x stone: 20 x 20 x 17 cm, its pivot a quarter of 17 below the substrate top (5 cm), so its
	// middle is at 5 - 4.25 + 8.5 = 9.25. A sphere as wide as the stone.
	const FAquariaScapeItemState Stone = Scape.MakeItem(*Scape.Stone, 8.0, -32.0, 2.0);
	TestEqual(TEXT("A stone rests partly sunk in the substrate"), Stone.PositionCm.Z, 0.75, 1e-12);
	TestEqual(TEXT("Sizes scale"), GetSizeCm(*Scape.Stone, 2.0), FVector(20.0, 20.0, 17.0));
	TestTrue(TEXT("A round stone is one sphere"), SameCapsules(ObstaclesOf(*Scape.Stone, Stone), { { FVector(8.0, -32.0, 9.25), FVector(8.0, -32.0, 9.25), 10.0 } }));
	const FAquariaScapeFootprint StoneFootprint = GetFootprint(*Scape.Stone, Stone);
	TestTrue(TEXT("A round stone covers a circle as wide as it is"), StoneFootprint.bRound && StoneFootprint.RadiusCm == 10.0 && StoneFootprint.Center == FVector2D(8.0, -32.0));
	const FTransform StoneShape = GetShapeTransform(*Scape.Stone, Stone);
	TestTrue(TEXT("The stone's sphere is stretched to its size, centred halfway up"),
		StoneShape.GetLocation().Equals(FVector(8.0, -32.0, 9.25), 1e-9) && StoneShape.GetScale3D().Equals(FVector(0.2, 0.2, 0.17), 1e-12) && StoneShape.GetRotation().Equals(FQuat::Identity, 1e-12));
	bool bStoneInside = true;
	for (int32 Step = 0; Step < 64; ++Step)
	{
		// Points on the drawn ellipsoid lie inside the sphere fish avoid.
		const double Theta = Step * 0.37;
		const double Phi = Step * 0.91;
		const FVector OnShape = StoneShape.TransformPosition(50.0 * FVector(FMath::Cos(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Phi)));
		bStoneInside &= FVector::Dist(OnShape, FVector(8.0, -32.0, 9.25)) <= 10.0 + 1e-9;
	}
	TestTrue(TEXT("The drawn stone stays inside its obstacle"), bStoneInside);

	// A branch lies along its width: one capsule along Y (along X once turned 90 degrees).
	const FAquariaScapeItemState Branch = Scape.MakeItem(*Scape.Branch, 0.0, 0.0);
	const double BranchMid = (5.0 - 0.2 * 6.0) + 3.0;
	TestTrue(TEXT("A branch is one capsule along its length"), SameCapsules(ObstaclesOf(*Scape.Branch, Branch), { { FVector(0.0, -12.0, BranchMid), FVector(0.0, 12.0, BranchMid), 3.0 } }));
	const FAquariaScapeItemState TurnedBranch = Scape.MakeItem(*Scape.Branch, 0.0, 0.0, 1.0, 90.0);
	TestTrue(TEXT("A branch turned 90 degrees lies along X"), SameCapsules(ObstaclesOf(*Scape.Branch, TurnedBranch), { { FVector(-12.0, 0.0, BranchMid), FVector(12.0, 0.0, BranchMid), 3.0 } }));
	const FTransform BranchShape = GetShapeTransform(*Scape.Branch, Branch);
	const FVector BranchEnd = BranchShape.TransformPosition(FVector(0.0, 0.0, 50.0));
	TestTrue(FString::Printf(TEXT("The cylinder's axis lies along the branch's width (end at %s)"), *BranchEnd.ToString()),
		FMath::IsNearlyEqual(FMath::Abs(BranchEnd.Y), 15.0, 1e-9) && FMath::IsNearlyZero(BranchEnd.X, 1e-9) && FMath::IsNearlyEqual(BranchEnd.Z, BranchMid, 1e-9));
	TestTrue(TEXT("The branch is as deep as its depth"), BranchShape.TransformPosition(FVector(50.0, 0.0, 0.0)).Equals(FVector(3.0, 0.0, BranchMid), 1e-9));
	TestTrue(TEXT("The branch is as tall as its height"), FMath::IsNearlyEqual(FMath::Abs(BranchShape.TransformPosition(FVector(0.0, 50.0, 0.0)).Z - BranchMid), 3.0, 1e-9));
	const FVector TurnedEnd = GetShapeTransform(*Scape.Branch, TurnedBranch).TransformPosition(FVector(0.0, 0.0, 50.0));
	TestTrue(FString::Printf(TEXT("A turned branch's cylinder lies along X (end at %s)"), *TurnedEnd.ToString()), FMath::IsNearlyEqual(FMath::Abs(TurnedEnd.X), 15.0, 1e-9) && FMath::IsNearlyZero(TurnedEnd.Y, 1e-9));
	const FAquariaScapeFootprint BranchFootprint = GetFootprint(*Scape.Branch, TurnedBranch);
	TestTrue(TEXT("A branch covers a turned rectangle"), !BranchFootprint.bRound && BranchFootprint.HalfExtentsCm == FVector2D(3.0, 15.0) && BranchFootprint.YawDeg == 90.0);

	// A slab (16 deep, 24 wide, 4 tall) is flat: four capsules as thick as it is, along its width,
	// spread across its depth, so fish may swim over it.
	TArray<FAquariaSwimObstacle> SlabExpected;
	for (const double X : { -6.0, -2.0, 2.0, 6.0 })
	{
		SlabExpected.Add({ FVector(X, -10.0, 6.0), FVector(X, 10.0, 6.0), 2.0 });
	}
	TestTrue(TEXT("A slab is a row of thin capsules"), SameCapsules(ObstaclesOf(*Scape.Slab, Scape.MakeItem(*Scape.Slab, 0.0, 0.0)), SlabExpected));
	const FAquariaScapeItemState TurnedSlab = Scape.MakeItem(*Scape.Slab, 0.0, 0.0, 1.0, 30.0);
	const FTransform SlabShape = GetShapeTransform(*Scape.Slab, TurnedSlab);
	const FVector SlabCorner = SlabShape.TransformPosition(FVector(50.0, 50.0, 50.0));
	const FVector ExpectedCorner = FVector(0.0, 0.0, 6.0) + FRotator(0.0, 30.0, 0.0).RotateVector(FVector(8.0, 12.0, 2.0));
	TestTrue(FString::Printf(TEXT("A turned block's corner (%s, expected %s)"), *SlabCorner.ToString(), *ExpectedCorner.ToString()), SlabCorner.Equals(ExpectedCorner, 1e-6));

	// A carpet (20 x 20 x 2, on the substrate): four capsules of radius 2.5, thicker than the
	// carpet, so they are lowered until their tops meet its top (7 cm); the rest is in the sand.
	TArray<FAquariaSwimObstacle> CarpetExpected;
	for (const double Y : { -7.5, -2.5, 2.5, 7.5 })
	{
		CarpetExpected.Add({ FVector(-7.5, Y, 4.5), FVector(7.5, Y, 4.5), 2.5 });
	}
	TestTrue(TEXT("A carpet is a row of capsules (at most four), no taller than the carpet"), SameCapsules(ObstaclesOf(*Scape.Carpet, Scape.MakeItem(*Scape.Carpet, 0.0, 0.0)), CarpetExpected));
	// The review's case: a 2x carpet (40 x 40 x 4) beside the intake strainer, 2 cm below it.
	TArray<FAquariaSwimObstacle> BigCarpet;
	AppendObstacles(*Scape.Carpet, Scape.MakeItem(*Scape.Carpet, 0.0, 0.0, 2.0), BigCarpet);
	double CarpetTop = -UE_DOUBLE_BIG_NUMBER;
	for (const FAquariaSwimObstacle& Capsule : BigCarpet)
	{
		CarpetTop = FMath::Max(CarpetTop, FMath::Max(Capsule.PointA.Z, Capsule.PointB.Z) + Capsule.RadiusCm);
	}
	TestEqual(TEXT("A large carpet's capsules end at its top"), CarpetTop, 9.0, 1e-9);

	// A fern (a cone 12 across, 15 tall) stands as one upright capsule as wide as its base.
	TestTrue(TEXT("A fern is one upright capsule"), SameCapsules(ObstaclesOf(*Scape.Fern, Scape.MakeItem(*Scape.Fern, 0.0, 0.0)), { { FVector(0.0, 0.0, 11.0), FVector(0.0, 0.0, 14.0), 6.0 } }));

	// GetObstacles skips items the catalog lacks.
	FAquariaScapeItemState Ghost = Scape.MakeItem(*Scape.Stone, -10.0, 0.0);
	Ghost.DefinitionId = TEXT("scape.ghost");
	TestEqual(TEXT("Items the catalog lacks have no obstacle"), GetObstacles(Scape.Catalog.Get(), { Stone, Ghost }).Num(), 1);
	TestEqual(TEXT("Without a catalog there are no obstacles"), GetObstacles(nullptr, { Stone }).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapePlacementRulesTest, "Aquaria.Scape.PlacementRules", AquariaTest::Flags)

bool FAquariaScapePlacementRulesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaScapeTests;
	using namespace AquariaScapePlacement;

	const AquariaTest::FTestScape Scape;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	FAquariaScapeContext Context;
	Context.FilterLayout = UAquariaFilterComponent::ComputeLayout(Context.Geometry, Model.Get());
	Context.HeaterObstacles = AquariaHeaterLayout::Compute(Context.Geometry, Scape.Equipment.Large.Get()).Obstacles;
	Context.Catalog = Scape.Catalog.Get();
	const FGuid StoneId(1, 0, 0, 1);
	const FGuid FernId(1, 0, 0, 2);
	Context.Items.Add(Scape.MakeItem(*Scape.Stone, 5.0, -30.0, 1.6, 0.0, StoneId));
	Context.Items.Add(Scape.MakeItem(*Scape.Fern, -8.0, 30.0, 1.0, 0.0, FernId));

	auto Expect = [&](const TCHAR* What, const FAquariaScapeItemState& Candidate, TArray<EAquariaScapeProblem> Problems, const TCHAR* Fragment = nullptr)
	{
		const FAquariaScapeCheck Result = Check(Context, Candidate);
		const bool bProblems = Result.Problems == Problems && Result.Reasons.Num() == Problems.Num();
		const bool bReason = !Fragment || Describe(Result).Contains(Fragment, ESearchCase::CaseSensitive);
		TestTrue(FString::Printf(TEXT("%s (%s)"), What, *Describe(Result)), bProblems && bReason);
		return Result;
	};

	const FAquariaScapeCheck Valid = Expect(TEXT("A branch in open substrate is fine"), Scape.MakeItem(*Scape.Branch, -10.0, 0.0, 1.0, -180.0), {});
	TestEqual(TEXT("The check settles the item on the substrate"), Valid.Placed.PositionCm.Z, 5.0 - 0.2 * 6.0, 1e-12);
	TestEqual(TEXT("The check keeps the yaw within 0..360"), Valid.Placed.YawDeg, 180.0, 1e-12);
	FAquariaScapeItemState Floating = Scape.MakeItem(*Scape.Branch, -10.0, 0.0);
	Floating.PositionCm.Z = 30.0;
	TestEqual(TEXT("An item given any height comes to rest on the substrate"), Check(Context, Floating).Placed.PositionCm.Z, 5.0 - 0.2 * 6.0, 1e-12);

	FAquariaScapeItemState Unknown = Scape.MakeItem(*Scape.Stone, -10.0, 0.0);
	Unknown.DefinitionId = TEXT("scape.nope");
	Expect(TEXT("An item the catalog lacks"), Unknown, { EAquariaScapeProblem::UnknownItem }, TEXT("\"scape.nope\" is not an aquascape item this tank offers."));
	{
		FAquariaScapeContext NoCatalog = Context;
		NoCatalog.Catalog = nullptr;
		TestTrue(TEXT("Without a catalog no item is known"), Check(NoCatalog, Scape.MakeItem(*Scape.Stone, -10.0, 0.0)).Problems == TArray<EAquariaScapeProblem>{ EAquariaScapeProblem::UnknownItem });
	}

	Expect(TEXT("A stone larger than its definition allows"), Scape.MakeItem(*Scape.Stone, -5.0, 0.0, 3.0), { EAquariaScapeProblem::ScaleOutOfRange }, TEXT("test stone can be sized from 0.5x to 2.5x (this is 3x)."));
	Expect(TEXT("A stone smaller than its definition allows"), Scape.MakeItem(*Scape.Stone, -5.0, 0.0, 0.4), { EAquariaScapeProblem::ScaleOutOfRange });
	FAquariaScapeItemState Flat = Scape.MakeItem(*Scape.Stone, -5.0, 0.0);
	Flat.Scale = 0.0;
	Expect(TEXT("A stone of scale 0 is checked no further"), Flat, { EAquariaScapeProblem::ScaleOutOfRange });
	Flat.Scale = std::numeric_limits<double>::quiet_NaN();
	Expect(TEXT("A scale that is not a number is checked no further"), Flat, { EAquariaScapeProblem::ScaleOutOfRange });
	FAquariaScapeItemState Nowhere = Scape.MakeItem(*Scape.Stone, -5.0, 0.0);
	Nowhere.PositionCm.Y = std::numeric_limits<double>::infinity();
	Expect(TEXT("A position that is not finite"), Nowhere, { EAquariaScapeProblem::OutsideGlass }, TEXT("has no valid position"));

	// The front glass is at X -22.5; items keep 0.5 cm from it. A stone 5 cm across at -20 reaches -25.
	Expect(TEXT("A stone through the front glass"), Scape.MakeItem(*Scape.Stone, -20.0, 0.0), { EAquariaScapeProblem::OutsideGlass }, TEXT("would poke through the glass. Move it at least 3 cm further in."));
	Expect(TEXT("A stone through the right glass"), Scape.MakeItem(*Scape.Stone, 0.0, 57.0), { EAquariaScapeProblem::OutsideGlass }, TEXT("Move it at least 2.5 cm further in."));
	Expect(TEXT("A stone 0.5 cm from the glass is fine"), Scape.MakeItem(*Scape.Stone, -17.0, 0.0), {});
	// 2x slab turned 90 degrees: 48 cm across a 45 cm deep tank.
	Expect(TEXT("A slab longer than the tank is deep, turned across it"), Scape.MakeItem(*Scape.Slab, 0.0, 0.0, 2.0, 90.0), { EAquariaScapeProblem::OutsideGlass }, TEXT("is too big for this tank at this size and angle"));

	// 2 x 30 cm of grass, a tenth sunk, reaches 59 cm; it may reach 46.5 (0.5 under the surface).
	Expect(TEXT("Grass taller than the water"), Scape.MakeItem(*Scape.Grass, -15.0, 0.0, 2.0), { EAquariaScapeProblem::AboveWater }, TEXT("test grass would reach the water's surface: it is 12.5 cm too tall here. Make it smaller."));
	Expect(TEXT("Grass 1.4x tall (top at 42.8) is fine"), Scape.MakeItem(*Scape.Grass, -15.0, 0.0, 1.4), {});

	Expect(TEXT("A stone against the intake strainer"), Scape.MakeItem(*Scape.Stone, 12.0, 50.0, 1.6), { EAquariaScapeProblem::BlocksIntake }, TEXT("in the way of the filter's intake pipe (back right). Keep it 1 cm away"));
	Expect(TEXT("Grass under the return nozzle"), Scape.MakeItem(*Scape.Grass, 14.0, -52.0, 1.2), { EAquariaScapeProblem::BlocksReturn }, TEXT("in the way of the filter's return pipe and nozzle (back left)"));
	Expect(TEXT("A stone beside the strainer is fine"), Scape.MakeItem(*Scape.Stone, 12.0, 40.0, 1.6), {});
	Expect(TEXT("Tall grass under the nozzle reports every problem, in order"), Scape.MakeItem(*Scape.Grass, 14.0, -52.0, 2.0),
		{ EAquariaScapeProblem::AboveWater, EAquariaScapeProblem::BlocksReturn });

	// The heater stands upright at (10.5, -57.5), its head 1.5 cm in radius, from 3 cm above the
	// substrate to 2 cm under the surface's reach; items keep 1 cm from it. A stone 10 cm across at
	// (10, -52) comes within 5.5 cm of its axis; at (10, -47) it is 10.5 cm away, 4 cm clear.
	Expect(TEXT("A stone against the heater"), Scape.MakeItem(*Scape.Stone, 10.0, -52.0), { EAquariaScapeProblem::BlocksHeater },
		TEXT("test stone would be in the way of the heater (left side glass, near the back). Keep it 1 cm away so its warmth spreads."));
	Expect(TEXT("A stone clear of the heater is fine"), Scape.MakeItem(*Scape.Stone, 10.0, -47.0), {});
	{
		FAquariaScapeContext NoHeater = Context;
		NoHeater.HeaterObstacles.Reset();
		TestTrue(TEXT("Without a heater the same place is fine"), Check(NoHeater, Scape.MakeItem(*Scape.Stone, 10.0, -52.0)).IsValid());
	}

	const FAquariaScapeCheck OnStone = Expect(TEXT("A stone on another stone"), Scape.MakeItem(*Scape.Stone, 5.0, -20.0), { EAquariaScapeProblem::OverlapsHardscape }, TEXT("test stone would overlap test stone."));
	TestEqual(TEXT("The overlap names the other item"), OnStone.OtherItemId, StoneId);
	const FAquariaScapeCheck PlantOnStone = Expect(TEXT("A plant where a stone stands"), Scape.MakeItem(*Scape.Fern, 5.0, -20.0), { EAquariaScapeProblem::PlantOnHardscape }, TEXT("test fern cannot root where test stone stands."));
	TestEqual(TEXT("The plant's overlap names the stone"), PlantOnStone.OtherItemId, StoneId);
	const FAquariaScapeCheck OverPlant = Expect(TEXT("A branch over a plant"), Scape.MakeItem(*Scape.Branch, -8.0, 30.0), { EAquariaScapeProblem::CoversPlant }, TEXT("test branch would cover test fern."));
	TestEqual(TEXT("Covering names the plant"), OverPlant.OtherItemId, FernId);
	Expect(TEXT("Plants may grow into each other"), Scape.MakeItem(*Scape.Carpet, -8.0, 30.0), {});
	Expect(TEXT("Moving a stone checks it against the others only"), Scape.MakeItem(*Scape.Stone, 5.0, -28.0, 1.6, 0.0, StoneId), {});

	// At most MaxItemsPerTank items. Items the catalog lacks count, though they cannot overlap.
	FAquariaScapeContext Full = Context;
	Full.Items.Reset();
	for (int32 Index = 0; Index < MaxItemsPerTank; ++Index)
	{
		FAquariaScapeItemState Ghost = Scape.MakeItem(*Scape.Stone, 0.0, 0.0, 1.0, 0.0, FGuid(2, 0, 0, uint32(Index) + 1));
		Ghost.DefinitionId = TEXT("scape.ghost");
		Full.Items.Add(Ghost);
	}
	const FAquariaScapeCheck TooMany = Check(Full, Scape.MakeItem(*Scape.Stone, -10.0, 0.0));
	TestTrue(FString::Printf(TEXT("A full tank takes no new item (%s)"), *Describe(TooMany)), TooMany.Problems == TArray<EAquariaScapeProblem>{ EAquariaScapeProblem::TooManyItems });
	TestTrue(TEXT("A full tank still lets an item move"), Check(Full, Scape.MakeItem(*Scape.Stone, -10.0, 0.0, 1.0, 0.0, FGuid(2, 0, 0, 1))).IsValid());
	Full.Items.Pop();
	TestTrue(TEXT("One below the limit takes a new item"), Check(Full, Scape.MakeItem(*Scape.Stone, -10.0, 0.0)).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeHistoryTest, "Aquaria.Scape.History", AquariaTest::Flags)

bool FAquariaScapeHistoryTest::RunTest(const FString& Parameters)
{
	const AquariaTest::FTestScape Scape;
	auto Added = [&Scape](uint32 Id)
	{
		FAquariaScapeEdit Edit;
		Edit.After = Scape.MakeItem(*Scape.Stone, -10.0, 0.0, 1.0, 0.0, FGuid(3, 0, 0, Id));
		return Edit;
	};

	FAquariaScapeHistory History;
	TestFalse(TEXT("A new history has nothing to undo"), History.CanUndo() || History.CanRedo() || History.PeekUndo() || History.PeekRedo());

	History.Record(FAquariaScapeEdit());
	FAquariaScapeEdit Mismatched = Added(1);
	Mismatched.Before = Scape.MakeItem(*Scape.Stone, -10.0, 0.0, 1.0, 0.0, FGuid(3, 0, 0, 2));
	History.Record(Mismatched);
	FAquariaScapeEdit NoId;
	NoId.After = Scape.MakeItem(*Scape.Stone, -10.0, 0.0, 1.0, 0.0, FGuid());
	History.Record(NoId);
	TestEqual(TEXT("Edits that name no item, or two, are ignored"), History.GetUndoCount(), 0);

	History.Record(Added(1));
	History.Record(Added(2));
	TestEqual(TEXT("Two edits to undo"), History.GetUndoCount(), 2);
	TestEqual(TEXT("Undo takes back the latest edit first"), History.PeekUndo() ? History.PeekUndo()->GetItemId() : FGuid(), FGuid(3, 0, 0, 2));
	History.CommitUndo();
	TestTrue(TEXT("An undone edit can be redone"), History.CanRedo() && History.GetUndoCount() == 1 && History.PeekRedo() && History.PeekRedo()->GetItemId() == FGuid(3, 0, 0, 2));
	History.CommitRedo();
	TestTrue(TEXT("A redone edit can be undone again"), History.GetUndoCount() == 2 && !History.CanRedo());
	History.CommitUndo();
	History.Record(Added(3));
	TestTrue(TEXT("A new edit forgets what could be redone"), !History.CanRedo() && History.GetUndoCount() == 2);

	FAquariaScapeEdit Removed;
	Removed.Before = Scape.MakeItem(*Scape.Stone, -10.0, 0.0, 1.0, 0.0, FGuid(3, 0, 0, 9));
	TestTrue(TEXT("A removal names its item"), Removed.IsValid() && Removed.GetItemId() == FGuid(3, 0, 0, 9));

	History.Clear();
	for (uint32 Id = 1; Id <= uint32(FAquariaScapeHistory::MaxEdits) + 5; ++Id)
	{
		History.Record(Added(Id));
	}
	TestEqual(TEXT("At most MaxEdits edits are kept"), History.GetUndoCount(), FAquariaScapeHistory::MaxEdits);
	for (int32 Step = 0; Step < FAquariaScapeHistory::MaxEdits - 1; ++Step)
	{
		History.CommitUndo();
	}
	TestEqual(TEXT("The oldest edits went first"), History.PeekUndo() ? History.PeekUndo()->GetItemId() : FGuid(), FGuid(3, 0, 0, 6));
	History.Clear();
	TestFalse(TEXT("Clear forgets everything"), History.CanUndo() || History.CanRedo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeDefinitionValidationTest, "Aquaria.Content.ScapeDefinitionValidation", AquariaTest::Flags)

bool FAquariaScapeDefinitionValidationTest::RunTest(const FString& Parameters)
{
	const AquariaTest::FTestScape Scape;
	for (const UAquariaScapeItemDefinition* Item : Scape.Catalog->Items)
	{
		TArray<FString> Errors;
		const bool bValid = Item->Validate(Errors);
		TestTrue(FString::Printf(TEXT("%s is valid (%s)"), *Item->ItemId.ToString(), *FString::Join(Errors, TEXT(" | "))), bValid);
	}
	TArray<FString> CatalogErrors;
	TestTrue(TEXT("The test catalog is valid"), Scape.Catalog->Validate(CatalogErrors));

	struct FCase
	{
		const TCHAR* Expected;
		TFunction<void(UAquariaScapeItemDefinition&)> Break;
	};
	const TArray<FCase> Cases = {
		{ TEXT("ItemId must start with \"scape.\""), [](UAquariaScapeItemDefinition& Item) { Item.ItemId = TEXT("stone"); } },
		{ TEXT("DisplayName must be set."), [](UAquariaScapeItemDefinition& Item) { Item.DisplayName = FText::GetEmpty(); } },
		{ TEXT("Description must be written."), [](UAquariaScapeItemDefinition& Item) { Item.Description = FText::GetEmpty(); } },
		{ TEXT("BaseSizeCm must be within 0.5..100 cm on every axis"), [](UAquariaScapeItemDefinition& Item) { Item.BaseSizeCm.Z = 0.2; } },
		{ TEXT("BaseSizeCm must be within"), [](UAquariaScapeItemDefinition& Item) { Item.BaseSizeCm.X = std::numeric_limits<double>::quiet_NaN(); } },
		{ TEXT("MinScale not above MaxScale"), [](UAquariaScapeItemDefinition& Item) { Item.MinScale = 2.0; Item.MaxScale = 1.0; } },
		{ TEXT("MinScale and MaxScale must be within 0.1..10"), [](UAquariaScapeItemDefinition& Item) { Item.MaxScale = 20.0; } },
		{ TEXT("SinkFraction must be within 0..0.5"), [](UAquariaScapeItemDefinition& Item) { Item.SinkFraction = 0.6; } },
		{ TEXT("A plant needs a PlantZone"), [](UAquariaScapeItemDefinition& Item) { Item.Category = EAquariaScapeCategory::Plant; } },
		{ TEXT("Only plants have a PlantZone."), [](UAquariaScapeItemDefinition& Item) { Item.PlantZone = EAquariaPlantZone::Background; } },
		{ TEXT("TanninMg must be within 0..1e+06"), [](UAquariaScapeItemDefinition& Item) { Item.TanninMg = -1.0; Item.TanninReleasePerDay = 0.1; } },
		{ TEXT("TanninMg must be within 0..1e+06 and TanninReleasePerDay within 0..1"), [](UAquariaScapeItemDefinition& Item) { Item.TanninMg = 100.0; Item.TanninReleasePerDay = 1.5; } },
		{ TEXT("An item with tannins needs TanninReleasePerDay > 0"), [](UAquariaScapeItemDefinition& Item) { Item.TanninMg = 100.0; } },
	};
	for (const FCase& Case : Cases)
	{
		const TStrongObjectPtr<UAquariaScapeItemDefinition> Broken = AquariaTest::MakeScapeItem(TEXT("scape.test_broken"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Rounded, FVector(10.0), 0.2);
		Case.Break(*Broken);
		TArray<FString> Errors;
		const bool bValid = Broken->Validate(Errors);
		TestTrue(FString::Printf(TEXT("A broken item is reported: %s (got: %s)"), Case.Expected, *FString::Join(Errors, TEXT(" | "))),
			!bValid && Errors.Num() == 1 && Errors[0].Contains(Case.Expected, ESearchCase::CaseSensitive));
	}

	const TStrongObjectPtr<UAquariaScapeItemDefinition> Twin = AquariaTest::MakeScapeItem(TEXT("scape.test_stone"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Block, FVector(5.0), 0.1);
	const TStrongObjectPtr<UAquariaScapeItemDefinition> Bad = AquariaTest::MakeScapeItem(TEXT("scape.test_bad"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Block, FVector(5.0), 0.9);
	const TStrongObjectPtr<UAquariaScapeCatalog> Catalog(NewObject<UAquariaScapeCatalog>(GetTransientPackage()));
	Catalog->Items = { Scape.Stone.Get(), nullptr, Twin.Get(), Bad.Get() };
	TArray<FString> Errors;
	TestFalse(TEXT("A broken catalog is invalid"), Catalog->Validate(Errors));
	const FString All = FString::Join(Errors, TEXT(" | "));
	TestTrue(FString::Printf(TEXT("Every catalog problem is reported (%s)"), *All),
		Errors.Num() == 3 && All.Contains(TEXT("Catalog item 1 is missing.")) && All.Contains(TEXT("Catalog item 2 repeats the id scape.test_stone."))
		&& All.Contains(TEXT("Catalog item 3 (scape.test_bad): SinkFraction must be within 0..0.5")));
	TestTrue(TEXT("The catalog finds items by id"), Catalog->FindItem(TEXT("scape.test_bad")) == Bad.Get() && Catalog->FindItem(TEXT("scape.nothing")) == nullptr);
	TestTrue(TEXT("The first of two items with one id is found"), Catalog->FindItem(TEXT("scape.test_stone")) == Scape.Stone.Get());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
