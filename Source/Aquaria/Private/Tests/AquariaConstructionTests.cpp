// Construction mode's pure helpers: where the cursor points on the tank's floor, which item it
// points at, and the snapped steps of turning, sizing and moving. Aquaria.World.ConstructionMode
// tests the component and visuals that use them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaTestHelpers.h"
#include "Scape/AquariaConstruction.h"
#include "Tank/AquariaTankGeometry.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaConstructionFloorTest, "Aquaria.Scape.Construction.RayToFloor", AquariaTest::Flags)

bool FAquariaConstructionFloorTest::RunTest(const FString& Parameters)
{
	using namespace AquariaConstruction;

	// The slice tank: 120 wide (Y), 45 deep (X), the substrate's top at 5 cm, the surface at 47 cm.
	const FAquariaTankGeometry Geometry;
	FVector2D Point;
	auto Hits = [&](const FVector& Origin, const FVector& Direction, const FVector2D& Expected)
	{
		Point = FVector2D(std::numeric_limits<double>::quiet_NaN());
		return RayToFloor(Geometry, Origin, Direction, Point) && Point.Equals(Expected, 1e-9);
	};

	TestTrue(TEXT("A ray from the front and above meets the substrate"), Hits(FVector(-100.0, 10.0, 60.0), FVector(100.0, 0.0, -55.0), FVector2D(0.0, 10.0)));
	TestTrue(TEXT("A ray from above, through the surface, meets the substrate"), Hits(FVector(0.0, -30.0, 100.0), FVector(0.1, 0.0, -1.0), FVector2D(9.5, -30.0)));
	TestTrue(TEXT("A level ray at the back glass points at the foot of it"), Hits(FVector(-100.0, 20.0, 30.0), FVector(1.0, 0.0, 0.0), FVector2D(22.5, 20.0)));
	TestTrue(TEXT("A ray at a side glass points at the foot of it"), Hits(FVector(-30.0, 50.0, 20.0), FVector(1.0, 1.0, 0.0), FVector2D(-20.0, 60.0)));
	TestTrue(TEXT("The ray's length does not matter"), Hits(FVector(-100.0, 10.0, 60.0), FVector(100.0, 0.0, -55.0) * 0.001, FVector2D(0.0, 10.0)));

	TestFalse(TEXT("A ray that leaves through the surface points at no floor"), RayToFloor(Geometry, FVector(-30.0, 0.0, 40.0), FVector(1.0, 0.0, 0.2), Point));
	TestFalse(TEXT("A ray that passes over the tank points at no floor"), RayToFloor(Geometry, FVector(-100.0, 0.0, 30.0), FVector(1.0, 0.0, 0.5), Point));
	TestFalse(TEXT("A ray pointing away from the tank points at no floor"), RayToFloor(Geometry, FVector(-100.0, 0.0, 20.0), FVector(-1.0, 0.0, 0.0), Point));
	TestFalse(TEXT("A ray beside the tank points at no floor"), RayToFloor(Geometry, FVector(-100.0, 80.0, 20.0), FVector(1.0, 0.0, 0.0), Point));
	TestFalse(TEXT("A ray without a direction points at no floor"), RayToFloor(Geometry, FVector(-100.0, 0.0, 20.0), FVector::ZeroVector, Point));
	TestFalse(TEXT("A ray with an invalid number points at no floor"), RayToFloor(Geometry, FVector(std::numeric_limits<double>::quiet_NaN(), 0.0, 20.0), FVector(1.0, 0.0, 0.0), Point));

	// Items stop at the glass, 0.5 cm inside it: the back glass is 22.5 cm behind the middle and
	// the side glass 60 cm beside it.
	const FBox2D Round6(FVector2D(-6.0, -6.0), FVector2D(6.0, 6.0));
	TestEqual(TEXT("An item at the foot of the back glass stands in front of it"), KeepInsideGlass(Geometry, Round6, FVector2D(22.5, 20.0), true), FVector2D(16.0, 20.0));
	TestEqual(TEXT("...and at the foot of the left glass beside it"), KeepInsideGlass(Geometry, Round6, FVector2D(5.0, -60.0), false), FVector2D(5.0, -53.5));
	TestEqual(TEXT("...on the grid inside, with snapping on"), KeepInsideGlass(Geometry, Round6, FVector2D(5.0, -60.0), true), FVector2D(5.0, -53.0));
	const FBox2D Round63(FVector2D(-6.3, -6.3), FVector2D(6.3, 6.3));
	TestTrue(TEXT("A wider item stops further in, on the grid line inside"), KeepInsideGlass(Geometry, Round63, FVector2D(22.5, 0.0), true).Equals(FVector2D(15.0, 0.0), 1e-9));
	TestTrue(TEXT("...or exactly at the clearance without snapping"), KeepInsideGlass(Geometry, Round63, FVector2D(22.5, 0.0), false).Equals(FVector2D(15.7, 0.0), 1e-9));
	TestEqual(TEXT("An item well inside stays where it is"), KeepInsideGlass(Geometry, Round6, FVector2D(-3.4, 10.2), true), FVector2D(-3.4, 10.2));
	TestTrue(TEXT("A footprint off its centre keeps each side inside"), KeepInsideGlass(Geometry, FBox2D(FVector2D(-2.0, -1.0), FVector2D(4.0, 1.0)), FVector2D(30.0, 0.0), false).Equals(FVector2D(18.0, 0.0), 1e-9));
	TestTrue(TEXT("An item deeper than the tank is centred on its depth"), KeepInsideGlass(Geometry, FBox2D(FVector2D(-30.0, -5.0), FVector2D(30.0, 5.0)), FVector2D(10.0, 0.0), true).Equals(FVector2D(0.0, 0.0), 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaConstructionPickTest, "Aquaria.Scape.Construction.PickAndSteps", AquariaTest::Flags)

bool FAquariaConstructionPickTest::RunTest(const FString& Parameters)
{
	using namespace AquariaConstruction;

	// A stone at the centre (10 x 10 x 8.5, from Z 2.875 to 11.375) and a branch along Y at Y 30
	// (6 deep, 30 long, 6 tall, from Z 3.8 to 9.8). A second stone behind the first comes first in
	// the list, so the nearest wins, not the first.
	const AquariaTest::FTestScape Scape;
	const FAquariaScapeItemState Stone = Scape.MakeItem(*Scape.Stone, 0.0, 0.0);
	const FAquariaScapeItemState BackStone = Scape.MakeItem(*Scape.Stone, 12.0, 0.0);
	const FAquariaScapeItemState Branch = Scape.MakeItem(*Scape.Branch, 0.0, 30.0);
	FAquariaScapeItemState Unknown = Scape.MakeItem(*Scape.Stone, 0.0, -30.0);
	Unknown.DefinitionId = TEXT("scape.ghost");
	const TArray<FAquariaScapeItemState> Items = { BackStone, Stone, Branch, Unknown };
	const UAquariaScapeCatalog* Catalog = Scape.Catalog.Get();
	const FVector Forward(1.0, 0.0, 0.0);

	double Distance = -1.0;
	TestTrue(TEXT("A level ray finds the nearest stone"), FindItemAlongRay(Catalog, Items, FVector(-100.0, 0.0, 7.0), Forward, 1000.0, &Distance) == Stone.ItemId);
	TestEqual(TEXT("...at its front face"), Distance, 95.0, 1e-9);
	TestTrue(TEXT("A ray along Y 30 finds the branch"), FindItemAlongRay(Catalog, Items, FVector(-100.0, 30.0, 7.0), Forward, 1000.0, &Distance) == Branch.ItemId);
	TestEqual(TEXT("...at its front face"), Distance, 97.0, 1e-9);
	const FAquariaScapeItemState TurnedBranch = Scape.MakeItem(*Scape.Branch, 0.0, 30.0, 1.0, 90.0, Branch.ItemId);
	TestTrue(TEXT("A turned branch is found along its new length"), FindItemAlongRay(Catalog, { TurnedBranch }, FVector(-100.0, 30.0, 7.0), Forward, 1000.0, &Distance) == Branch.ItemId);
	TestEqual(TEXT("...which now starts 15 cm in front of its pivot"), Distance, 85.0, 1e-9);
	TestFalse(TEXT("A ray over the stone misses it"), FindItemAlongRay(Catalog, Items, FVector(-100.0, 0.0, 12.0), Forward, 1000.0).IsValid());
	TestFalse(TEXT("Items the catalog lacks are not found"), FindItemAlongRay(Catalog, Items, FVector(-100.0, -30.0, 7.0), Forward, 1000.0).IsValid());
	TestFalse(TEXT("Items beyond the reach are not found"), FindItemAlongRay(Catalog, Items, FVector(-100.0, 0.0, 7.0), Forward, 50.0).IsValid());
	TestFalse(TEXT("Without a catalog nothing is found"), FindItemAlongRay(nullptr, Items, FVector(-100.0, 0.0, 7.0), Forward, 1000.0).IsValid());
	TestTrue(TEXT("A ray from inside an item finds it at once"), FindItemAlongRay(Catalog, { Stone }, FVector(0.0, 0.0, 7.0), Forward, 1000.0, &Distance) == Stone.ItemId && Distance == 0.0);
	TestFalse(TEXT("A ray pointing away misses"), FindItemAlongRay(Catalog, { Stone }, FVector(-100.0, 0.0, 7.0), -Forward, 1000.0).IsValid());

	// Snapping.
	TestEqual(TEXT("Positions snap to the 1 cm grid"), SnapPosition(FVector2D(1.4, -2.6), true), FVector2D(1.0, -3.0));
	TestEqual(TEXT("...only with snapping on"), SnapPosition(FVector2D(1.4, -2.6), false), FVector2D(1.4, -2.6));

	TestEqual(TEXT("A snapped turn steps 15 degrees"), TurnYaw(0.0, 1, true), 15.0, 1e-9);
	TestEqual(TEXT("...from between grid lines, to the next line in the turn's direction"), TurnYaw(7.0, 1, true), 15.0, 1e-9);
	TestEqual(TEXT("...either way"), TurnYaw(7.0, -1, true), 0.0, 1e-9);
	TestEqual(TEXT("...and from a line, to the next one"), TurnYaw(15.0, -1, true), 0.0, 1e-9);
	TestEqual(TEXT("Turning past 0 wraps round"), TurnYaw(0.0, -1, true), 345.0, 1e-9);
	TestEqual(TEXT("...and past 360"), TurnYaw(350.0, 1, true), 0.0, 1e-9);
	TestEqual(TEXT("A fine turn steps 1 degree"), TurnYaw(7.0, 1, false), 8.0, 1e-9);
	TestEqual(TEXT("...several at once"), TurnYaw(0.0, -3, false), 357.0, 1e-9);
	TestEqual(TEXT("An invalid yaw becomes 0"), TurnYaw(std::numeric_limits<double>::quiet_NaN(), 0, true), 0.0);

	const UAquariaScapeItemDefinition& StoneDefinition = *Scape.Stone;
	TestEqual(TEXT("A snapped size step is 0.1"), StepScale(StoneDefinition, 1.0, 1, true), 1.1, 1e-9);
	TestEqual(TEXT("...from between grid lines, to the next line in the step's direction"), StepScale(StoneDefinition, 1.03, 1, true), 1.1, 1e-9);
	TestEqual(TEXT("...either way"), StepScale(StoneDefinition, 1.03, -1, true), 1.0, 1e-9);
	TestEqual(TEXT("Sizes stay within the item's range, at the top"), StepScale(StoneDefinition, StoneDefinition.MaxScale, 1, true), StoneDefinition.MaxScale);
	TestEqual(TEXT("...and at the bottom"), StepScale(StoneDefinition, StoneDefinition.MinScale, -1, true), StoneDefinition.MinScale);
	TestEqual(TEXT("A fine size step is 0.02"), StepScale(StoneDefinition, 1.0, 1, false), 1.02, 1e-9);
	TestEqual(TEXT("...several at once"), StepScale(StoneDefinition, 1.0, -3, false), 0.94, 1e-9);
	TestEqual(TEXT("An invalid size becomes 1"), StepScale(StoneDefinition, std::numeric_limits<double>::quiet_NaN(), 0, true), 1.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
