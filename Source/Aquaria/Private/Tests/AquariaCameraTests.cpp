// M2 camera tests: framing math (checked against the engine's own projection), the orbit limits
// under random input, smoothing, and the aspect-ratio rules. M25: the preset views, the other
// tanks as obstacles, the drift, and panning along the screen. Pure math, no world needed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/AquariaOrbitCamera.h"
#include "Camera/CameraTypes.h"
#include "Math/RandomStream.h"
#include "SceneView.h"
#include <limits>

namespace AquariaCameraTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	const FBox SliceOuterLocal(FVector(-23.5, -61.0, -1.0), FVector(23.5, 61.0, 50.0));
	const FBox SliceWaterLocal(FVector(-22.5, -60.0, 5.0), FVector(22.5, 60.0, 47.0));

	/** The slice tank (outer glass 122 x 47 x 51 cm) standing on an 80 cm stand, front facing -X. */
	FAquariaOrbitCameraScene MakeSliceScene(double FrontYawDeg = 0.0, const FVector& Location = FVector(0.0, 0.0, 81.0))
	{
		FAquariaOrbitCameraScene Scene;
		const FTransform Tank(FRotator(0.0, FrontYawDeg, 0.0), Location);
		const FBox OuterLocal = SliceOuterLocal;
		FBox KeepOutLocal = OuterLocal;
		KeepOutLocal.Min.Z = -81.0;
		Scene.TankToWorld = Tank;
		Scene.FocusBounds = SliceWaterLocal;
		Scene.KeepOutBounds = KeepOutLocal;
		Scene.FloorZ = Location.Z - 81.0;
		Scene.DefaultFocus = Tank.TransformPosition(FVector(0.0, 0.0, OuterLocal.GetCenter().Z));
		Scene.FrontYawDeg = FrontYawDeg;
		Scene.FrontWidthCm = 122.0;
		Scene.FrontHeightCm = 51.0;
		Scene.DepthCm = 47.0;
		return Scene;
	}

	/** Engine view-projection for a camera state, as the game viewport would build it. */
	FMatrix MakeViewProjection(const FAquariaOrbitCameraState& State, double HorizontalFovDeg, const FIntRect& ViewRect)
	{
		FMinimalViewInfo ViewInfo;
		ViewInfo.Location = State.GetCameraLocation();
		ViewInfo.Rotation = State.GetRotation();
		ViewInfo.FOV = static_cast<float>(HorizontalFovDeg);
		ViewInfo.bConstrainAspectRatio = false;

		FSceneViewProjectionData Projection;
		Projection.ViewOrigin = ViewInfo.Location;
		Projection.SetViewRectangle(ViewRect);
		// World to view axes, as ULocalPlayer::GetProjectionData does.
		Projection.ViewRotationMatrix = FInverseRotationMatrix(ViewInfo.Rotation) * FMatrix(
			FPlane(0, 0, 1, 0),
			FPlane(1, 0, 0, 0),
			FPlane(0, 1, 0, 0),
			FPlane(0, 0, 0, 1));
		FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(ViewInfo, EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV, ViewRect, Projection);
		return Projection.ComputeViewProjectionMatrix();
	}

	bool SameState(const FAquariaOrbitCameraState& A, const FAquariaOrbitCameraState& B, double Tolerance)
	{
		return A.Focus.Equals(B.Focus, Tolerance) && FMath::IsNearlyEqual(A.YawDeg, B.YawDeg, Tolerance)
			&& FMath::IsNearlyEqual(A.PitchDeg, B.PitchDeg, Tolerance) && FMath::IsNearlyEqual(A.ArmCm, B.ArmCm, Tolerance);
	}

	/** A bought tank as the room places one (M23): the slice tank's twin, the widest format plus 80 cm along its right (+Y), stand included. */
	FBox MakeNeighbour(double SideSign = 1.0)
	{
		FBox Box(FVector(SliceOuterLocal.Min.X, SliceOuterLocal.Min.Y, -81.0), SliceOuterLocal.Max);
		return Box.ShiftBy(FVector(0.0, SideSign * (122.0 + 80.0), 0.0));
	}

	/** The camera's offset from the focus along the tank's right (positive: on the right of one facing the front). */
	double RightOfFocus(const FAquariaOrbitCamera& Camera, const FAquariaOrbitCameraState& State)
	{
		const FVector Right = FRotator(0.0, Camera.GetScene().FrontYawDeg, 0.0).RotateVector(FVector::RightVector);
		return FVector::DotProduct(State.GetCameraLocation() - State.Focus, Right);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraFramingMathTest, "Aquaria.Camera.FramingDistance", AquariaCameraTests::Flags)

bool FAquariaCameraFramingMathTest::RunTest(const FString& Parameters)
{
	const double Fov = 55.0;
	for (const double Aspect : { 16.0 / 9.0, 2560.0 / 1080.0, 1920.0 / 1200.0, 4.0 / 3.0, 9.0 / 16.0 })
	{
		const double Distance = FAquariaOrbitCamera::ComputeFramingDistance(122.0, 51.0, Fov, Aspect, 0.75, 0.9, 0.9);
		const FVector2D Fill = FAquariaOrbitCamera::ComputeViewFill(122.0, 51.0, Distance, Fov, Aspect);
		const FString Context = FString::Printf(TEXT("aspect %.3f"), Aspect);
		TestTrue(Context + TEXT(": width share <= 90%"), Fill.X <= 0.9 + 1e-9);
		TestTrue(Context + TEXT(": height share <= 90%"), Fill.Y <= 0.9 + 1e-9);
		TestTrue(Context + TEXT(": area share <= 75%"), Fill.X * Fill.Y <= 0.75 + 1e-9);
		// The binding limit is met exactly: the tank is as large as the rules allow.
		const bool bAtLimit = FMath::IsNearlyEqual(Fill.X, 0.9, 1e-9) || FMath::IsNearlyEqual(Fill.Y, 0.9, 1e-9) || FMath::IsNearlyEqual(Fill.X * Fill.Y, 0.75, 1e-9);
		TestTrue(Context + TEXT(": one framing limit is binding"), bAtLimit);
	}

	// A tank shaped like the screen fills exactly 75% of it.
	const double Square = FAquariaOrbitCamera::ComputeFramingDistance(160.0, 90.0, Fov, 16.0 / 9.0, 0.75, 0.9, 0.9);
	const FVector2D SquareFill = FAquariaOrbitCamera::ComputeViewFill(160.0, 90.0, Square, Fov, 16.0 / 9.0);
	TestEqual(TEXT("Screen-shaped tank: 75% of the area"), SquareFill.X * SquareFill.Y, 0.75, 1e-9);

	// Bad inputs fall back instead of producing NaN.
	const double Fallback = FAquariaOrbitCamera::ComputeFramingDistance(122.0, 51.0, Fov, std::numeric_limits<double>::quiet_NaN(), 0.75, 0.9, 0.9);
	TestEqual(TEXT("NaN aspect uses 16:9"), Fallback, FAquariaOrbitCamera::ComputeFramingDistance(122.0, 51.0, Fov, 16.0 / 9.0, 0.75, 0.9, 0.9), 1e-9);
	TestEqual(TEXT("Zero aspect uses 16:9"), FAquariaOrbitCamera::SanitizeAspectRatio(0.0), 16.0 / 9.0, 1e-12);
	TestTrue(TEXT("Zero-size tank gives a finite distance"), FMath::IsFinite(FAquariaOrbitCamera::ComputeFramingDistance(0.0, 0.0, Fov, 1.5, 0.75, 0.9, 0.9)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraProjectionTest, "Aquaria.Camera.DefaultViewMatchesEngineProjection", AquariaCameraTests::Flags)

bool FAquariaCameraProjectionTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	const FAquariaOrbitCameraScene Scene = MakeSliceScene();
	const FBox Outer = FBox(FVector(-23.5, -61.0, 80.0), FVector(23.5, 61.0, 131.0));
	const FIntPoint Resolutions[] = { { 1920, 1080 }, { 2560, 1080 }, { 1920, 1200 }, { 1600, 1200 } };

	// Screen rectangle of the front glass for a camera state, as the engine projects it.
	auto ProjectFront = [&Outer](const FAquariaOrbitCameraState& State, double Fov, const FIntRect& ViewRect)
	{
		const FMatrix ViewProjection = MakeViewProjection(State, Fov, ViewRect);
		FBox2D Front(ForceInit);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			FVector2D Pixel;
			FSceneView::ProjectWorldToScreen(FVector(Outer.Min.X, (Corner & 1) ? Outer.Max.Y : Outer.Min.Y, (Corner & 2) ? Outer.Max.Z : Outer.Min.Z), ViewRect, ViewProjection, Pixel);
			Front += Pixel;
		}
		return Front;
	};

	for (const FIntPoint& Resolution : Resolutions)
	{
		const double Aspect = double(Resolution.X) / Resolution.Y;
		const FIntRect ViewRect(0, 0, Resolution.X, Resolution.Y);
		const FString Context = FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);

		// Head-on, the engine's projection (fixed horizontal FOV) must cover exactly what the framing math predicts.
		FAquariaOrbitCameraSettings HeadOnSettings;
		HeadOnSettings.DefaultPitchDeg = 0.0;
		FAquariaOrbitCamera HeadOn;
		HeadOn.Configure(Scene, HeadOnSettings);
		HeadOn.ResetView(Aspect);
		const FBox2D HeadOnFront = ProjectFront(HeadOn.GetCurrent(), HeadOnSettings.HorizontalFovDeg, ViewRect);
		const FVector2D Predicted = FAquariaOrbitCamera::ComputeViewFill(Scene.FrontWidthCm, Scene.FrontHeightCm,
			HeadOn.GetCurrent().ArmCm - 0.5 * Scene.DepthCm, HeadOnSettings.HorizontalFovDeg, Aspect);
		TestEqual(Context + TEXT(": head-on front width share matches the framing math"), HeadOnFront.GetSize().X / Resolution.X, Predicted.X, 2e-3);
		TestEqual(Context + TEXT(": head-on front height share matches the framing math"), HeadOnFront.GetSize().Y / Resolution.Y, Predicted.Y, 2e-3);

		// The default view (slightly from above) keeps the whole glass box on screen.
		FAquariaOrbitCamera Camera;
		Camera.Configure(Scene, FAquariaOrbitCameraSettings());
		Camera.ResetView(Aspect);
		const FAquariaOrbitCameraState& State = Camera.GetCurrent();
		TestTrue(Context + TEXT(": default view satisfies the limits"), Camera.SatisfiesLimits(State));
		TestEqual(Context + TEXT(": default view faces the front"), State.YawDeg, 0.0, 1e-9);

		const FMatrix ViewProjection = MakeViewProjection(State, Camera.GetSettings().HorizontalFovDeg, ViewRect);
		FBox2D Screen(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Point((Corner & 1) ? Outer.Max.X : Outer.Min.X, (Corner & 2) ? Outer.Max.Y : Outer.Min.Y, (Corner & 4) ? Outer.Max.Z : Outer.Min.Z);
			FVector2D Pixel;
			const bool bInFront = FSceneView::ProjectWorldToScreen(Point, ViewRect, ViewProjection, Pixel);
			TestTrue(Context + TEXT(": corner in front of the camera"), bInFront);
			TestTrue(Context + TEXT(": corner inside the view horizontally"), Pixel.X >= 0.0 && Pixel.X <= Resolution.X);
			TestTrue(Context + TEXT(": corner inside the view vertically"), Pixel.Y >= 0.0 && Pixel.Y <= Resolution.Y);
			Screen += Pixel;
		}
		const FBox2D Front = ProjectFront(State, Camera.GetSettings().HorizontalFovDeg, ViewRect);
		const double WidthShare = Front.GetSize().X / Resolution.X;
		const double HeightShare = Front.GetSize().Y / Resolution.Y;
		TestTrue(Context + TEXT(": the tank is the main subject (front glass >= 40% of the view)"), WidthShare * HeightShare >= 0.40);
		AddInfo(FString::Printf(TEXT("%s: front glass covers %.0f%% x %.0f%% (%.0f%% of the view); whole tank %.0f%% x %.0f%%; arm %.1f cm"),
			*Context, 100.0 * WidthShare, 100.0 * HeightShare, 100.0 * WidthShare * HeightShare,
			100.0 * Screen.GetSize().X / Resolution.X, 100.0 * Screen.GetSize().Y / Resolution.Y, State.ArmCm));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraLimitsTest, "Aquaria.Camera.LimitsHoldUnderRandomInput", AquariaCameraTests::Flags)

bool FAquariaCameraLimitsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	for (const double FrontYaw : { 0.0, 90.0, -135.0, 45.0, 30.0 })
	{
		FAquariaOrbitCamera Camera;
		Camera.Configure(MakeSliceScene(FrontYaw), FAquariaOrbitCameraSettings());
		Camera.ResetView(16.0 / 9.0);
		FRandomStream Random(1234 + static_cast<int32>(FrontYaw));
		int32 GoalViolations = 0;
		int32 CurrentViolations = 0;
		for (int32 Step = 0; Step < 4000; ++Step)
		{
			switch (Random.RandRange(0, 3))
			{
			case 0: Camera.Orbit(Random.FRandRange(-60.0, 60.0), Random.FRandRange(-40.0, 40.0)); break;
			case 1: Camera.Pan(Random.FRandRange(-80.0, 80.0), Random.FRandRange(-80.0, 80.0)); break;
			case 2: Camera.Zoom(Random.FRandRange(-6.0, 6.0)); break;
			default: Camera.OnAspectRatioChanged(Random.FRandRange(0.5, 3.5)); break;
			}
			Camera.Tick(Random.FRandRange(0.0, 0.1));
			GoalViolations += Camera.SatisfiesLimits(Camera.GetGoal()) ? 0 : 1;
			CurrentViolations += Camera.SatisfiesLimits(Camera.GetCurrent()) ? 0 : 1;
		}
		const FString Context = FString::Printf(TEXT("front yaw %.0f"), FrontYaw);
		TestEqual(Context + TEXT(": goal state never breaks a limit"), GoalViolations, 0);
		TestEqual(Context + TEXT(": smoothed state never breaks a limit"), CurrentViolations, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraClampTest, "Aquaria.Camera.OrbitPanZoomClamps", AquariaCameraTests::Flags)

bool FAquariaCameraClampTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	FAquariaOrbitCamera Camera;
	const FAquariaOrbitCameraSettings Settings;
	const FAquariaOrbitCameraScene Scene = MakeSliceScene();
	Camera.Configure(Scene, Settings);
	Camera.ResetView(16.0 / 9.0);

	Camera.Orbit(1000.0, 0.0);
	TestEqual(TEXT("Yaw stops 80 degrees right of the front"), Camera.GetGoal().YawDeg, 80.0, 1e-9);
	Camera.Orbit(-5000.0, 0.0);
	TestEqual(TEXT("Yaw stops 80 degrees left of the front"), Camera.GetGoal().YawDeg, -80.0, 1e-9);
	Camera.Orbit(150.0, 0.0);
	Camera.Orbit(120.0, 0.0);
	TestEqual(TEXT("A fast flick past 180 degrees from the front stops at the limit in its own direction"), Camera.GetGoal().YawDeg, 80.0, 1e-9);
	Camera.Orbit(-80.0, 0.0);

	Camera.Orbit(0.0, -1000.0);
	TestEqual(TEXT("Pitch stops at 70 degrees down"), Camera.GetGoal().PitchDeg, Settings.MinPitchDeg, 1e-9);
	Camera.Orbit(0.0, 1000.0);
	TestTrue(TEXT("Pitch stops at 10 degrees up (or lower near the floor)"), Camera.GetGoal().PitchDeg <= Settings.MaxPitchDeg + 1e-9);
	TestTrue(TEXT("Looking up keeps the camera above the floor"), Camera.SatisfiesLimits(Camera.GetGoal()));

	Camera.Zoom(-100.0);
	TestEqual(TEXT("Zooming out stops at the maximum arm"), Camera.GetGoal().ArmCm, Settings.MaxArmCm, 1e-9);
	Camera.Orbit(0.0, -1000.0);
	Camera.Zoom(100.0);
	TestTrue(TEXT("Zooming in keeps the camera outside the glass"), Camera.SatisfiesLimits(Camera.GetGoal()));
	TestTrue(TEXT("Zooming in reaches at least the minimum arm"), Camera.GetGoal().ArmCm >= Settings.MinArmCm - 1e-9);
	TestTrue(TEXT("Zooming marks the view as user-zoomed"), Camera.HasUserZoomed());

	Camera.Pan(1.0e5, 1.0e5);
	TestTrue(TEXT("Panning keeps the focus inside the water"), Scene.FocusBounds.ExpandBy(1e-9).IsInsideOrOn(Camera.ToTankFrame(Camera.GetGoal().Focus)));
	Camera.Pan(-1.0e5, -1.0e5);
	TestTrue(TEXT("Panning keeps the focus inside the water"), Scene.FocusBounds.ExpandBy(1e-9).IsInsideOrOn(Camera.ToTankFrame(Camera.GetGoal().Focus)));

	const FAquariaOrbitCameraState Before = Camera.GetGoal();
	Camera.Orbit(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity());
	Camera.Pan(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity());
	Camera.Zoom(std::numeric_limits<double>::quiet_NaN());
	Camera.Tick(std::numeric_limits<double>::quiet_NaN());
	TestTrue(TEXT("Non-finite input is ignored"), SameState(Before, Camera.GetGoal(), 1e-9));

	FAquariaOrbitCameraState Broken;
	Broken.Focus = FVector(std::numeric_limits<double>::quiet_NaN());
	Camera.ApplyLimits(Broken);
	TestTrue(TEXT("A non-finite state is repaired to a valid one"), Camera.SatisfiesLimits(Broken));

	Camera.ResetView(16.0 / 9.0);
	TestTrue(TEXT("Reset snaps the view (no smoothing)"), SameState(Camera.GetGoal(), Camera.GetCurrent(), 0.0));
	TestFalse(TEXT("Reset clears the user-zoomed flag"), Camera.HasUserZoomed());
	TestTrue(TEXT("Reset focuses the tank centre"), Camera.GetGoal().Focus.Equals(Scene.DefaultFocus, 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraSmoothingTest, "Aquaria.Camera.SmoothingIsFrameRateIndependent", AquariaCameraTests::Flags)

bool FAquariaCameraSmoothingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	auto Run = [](int32 Frames, double Dt)
	{
		FAquariaOrbitCamera Camera;
		Camera.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
		Camera.ResetView(16.0 / 9.0);
		Camera.Orbit(30.0, -15.0);
		Camera.Zoom(1.0);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Camera.Tick(Dt);
		}
		return Camera;
	};
	const FAquariaOrbitCamera At30 = Run(15, 1.0 / 30.0);
	const FAquariaOrbitCamera At144 = Run(72, 1.0 / 144.0);
	TestTrue(TEXT("Half a second at 30 FPS and at 144 FPS end in the same view"), SameState(At30.GetCurrent(), At144.GetCurrent(), 1e-6));
	TestFalse(TEXT("After half a second the view is still moving towards the goal"), SameState(At30.GetCurrent(), At30.GetGoal(), 1e-3));

	const FAquariaOrbitCamera Settled = Run(300, 1.0 / 60.0);
	TestTrue(TEXT("After five seconds the view has reached the goal"), SameState(Settled.GetCurrent(), Settled.GetGoal(), 1e-6));

	// A wide yaw limit: swinging from one limit to the other goes round the front, never behind.
	FAquariaOrbitCameraSettings Wide;
	Wide.MaxYawOffsetDeg = 120.0;
	FAquariaOrbitCamera Swing;
	Swing.Configure(MakeSliceScene(), Wide);
	Swing.ResetView(16.0 / 9.0);
	Swing.Orbit(-120.0, 0.0);
	for (int32 Frame = 0; Frame < 300; ++Frame)
	{
		Swing.Tick(1.0 / 60.0);
	}
	Swing.Orbit(240.0, 0.0);
	TestEqual(TEXT("Wide limit: the goal reaches the opposite limit"), Swing.GetGoal().YawDeg, 120.0, 1e-9);
	double WorstOffset = 0.0;
	for (int32 Frame = 0; Frame < 300; ++Frame)
	{
		Swing.Tick(1.0 / 60.0);
		WorstOffset = FMath::Max(WorstOffset, FMath::Abs(Swing.GetCurrent().YawDeg));
	}
	TestTrue(TEXT("Wide limit: the swing never passes behind the tank"), WorstOffset <= 120.0 + 1e-9);
	TestEqual(TEXT("Wide limit: the swing arrives at the goal"), Swing.GetCurrent().YawDeg, 120.0, 1e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraAspectTest, "Aquaria.Camera.ReframesOnResizeUnlessZoomed", AquariaCameraTests::Flags)

bool FAquariaCameraAspectTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	FAquariaOrbitCamera Camera;
	Camera.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
	Camera.ResetView(16.0 / 9.0);
	const double StandardArm = Camera.GetGoal().ArmCm;
	TestEqual(TEXT("Default arm matches the framing formula"), StandardArm, Camera.ComputeDefaultArm(16.0 / 9.0), 1e-9);

	// At 16:9 the tank's width limits the framing; at 21:9 its area does, so the arms differ.
	// (Without this precondition the re-frame checks below could pass with the arm untouched.)
	const double UltraWideArm = Camera.ComputeDefaultArm(21.0 / 9.0);
	TestTrue(FString::Printf(TEXT("Precondition: 16:9 and 21:9 frame at different distances (%.2f vs %.2f cm)"), StandardArm, UltraWideArm), UltraWideArm > StandardArm + 1.0);
	Camera.OnAspectRatioChanged(21.0 / 9.0);
	TestEqual(TEXT("A wider window re-frames"), Camera.GetGoal().ArmCm, UltraWideArm, 1e-9);
	TestTrue(TEXT("A wider window moves the camera back (fixed horizontal FOV)"), Camera.GetGoal().ArmCm > StandardArm);
	Camera.OnAspectRatioChanged(16.0 / 9.0);
	TestEqual(TEXT("Back to 16:9 re-frames again"), Camera.GetGoal().ArmCm, StandardArm, 1e-9);

	Camera.Zoom(2.0);
	const double ZoomedArm = Camera.GetGoal().ArmCm;
	Camera.OnAspectRatioChanged(21.0 / 9.0);
	TestEqual(TEXT("After the player zooms, a resize keeps their distance"), Camera.GetGoal().ArmCm, ZoomedArm, 1e-9);

	Camera.ResetView(0.0);
	TestEqual(TEXT("Reset with an unknown window shape frames for 16:9"), Camera.GetGoal().ArmCm, Camera.ComputeDefaultArm(16.0 / 9.0), 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraTurnedTankTest, "Aquaria.Camera.TurnedTankKeepsTankFrameLimits", AquariaCameraTests::Flags)

bool FAquariaCameraTurnedTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	// The same input on a tank at yaw 0 and on one turned (and moved) must give the same view in
	// each tank's own frame: the limits turn with the tank instead of growing to a world-aligned box.
	for (const double Yaw : { 45.0, 30.0, -100.0 })
	{
		const FString Context = FString::Printf(TEXT("yaw %.0f"), Yaw);
		FAquariaOrbitCamera Straight;
		Straight.Configure(MakeSliceScene(0.0), FAquariaOrbitCameraSettings());
		FAquariaOrbitCamera Turned;
		Turned.Configure(MakeSliceScene(Yaw, FVector(300.0, -150.0, 81.0)), FAquariaOrbitCameraSettings());

		// How far apart the two views are in their tanks' frames (focus and camera), cm. The turned
		// tank's transform and the camera's rotations go through the engine's vectorized sine and
		// cosine, so the views differ by round-off of a few micrometres; a limit that does not turn
		// with the tank would differ by centimetres.
		auto Deviation = [&Straight, &Turned](const FAquariaOrbitCameraState& A, const FAquariaOrbitCameraState& B)
		{
			return FMath::Max(FVector::Dist(Straight.ToTankFrame(A.Focus), Turned.ToTankFrame(B.Focus)),
				FVector::Dist(Straight.ToTankFrame(A.GetCameraLocation()), Turned.ToTankFrame(B.GetCameraLocation())));
		};

		FRandomStream Random(77);
		double WorstDeviation = 0.0;
		for (int32 Step = 0; Step < 600; ++Step)
		{
			const int32 Action = Random.RandRange(0, 2);
			const double A = Random.FRandRange(-60.0, 60.0);
			const double B = Random.FRandRange(-60.0, 60.0);
			for (FAquariaOrbitCamera* Camera : { &Straight, &Turned })
			{
				switch (Action)
				{
				case 0: Camera->Orbit(A, 0.5 * B); break;
				case 1: Camera->Pan(A, B); break;
				default: Camera->Zoom(A / 10.0); break;
				}
			}
			WorstDeviation = FMath::Max(WorstDeviation, Deviation(Straight.GetGoal(), Turned.GetGoal()));
		}
		AddInfo(FString::Printf(TEXT("%s: worst difference between the straight and turned views %.2e cm"), *Context, WorstDeviation));
		TestTrue(FString::Printf(TEXT("%s: the same input gives the same view in the tank's frame (worst difference %.2e cm; limit 1e-3 cm)"), *Context, WorstDeviation),
			WorstDeviation < 1e-3);

		// Head-on and fully zoomed in, the camera stops as close to the front glass as at yaw 0.
		Turned.ResetView(16.0 / 9.0);
		Turned.Orbit(0.0, 8.0);
		Turned.Zoom(100.0);
		const FVector CameraLocal = Turned.ToTankFrame(Turned.GetGoal().GetCameraLocation());
		const double GapToGlass = SliceOuterLocal.Min.X - CameraLocal.X;
		TestTrue(FString::Printf(TEXT("%s: zoomed in, the camera stops %.1f cm in front of the glass (margin 10 cm, arm at least 60 cm)"), *Context, GapToGlass),
			GapToGlass >= 10.0 - 1e-6 && GapToGlass <= 37.0);

		// Panning far to the side stops at the water's edge, in the tank's frame.
		Turned.Pan(1.0e5, 0.0);
		const FVector FocusLocal = Turned.ToTankFrame(Turned.GetGoal().Focus);
		TestTrue(Context + TEXT(": panning right stops at the right side of the water"), FMath::IsNearlyEqual(FocusLocal.Y, SliceWaterLocal.Max.Y, 1e-6));
		TestTrue(Context + TEXT(": the focus stays inside the turned water box"), SliceWaterLocal.ExpandBy(1e-6).IsInsideOrOn(FocusLocal));
		TestTrue(Context + TEXT(": the view satisfies the limits"), Turned.SatisfiesLimits(Turned.GetGoal()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraViewsTest, "Aquaria.Camera.Views", AquariaCameraTests::Flags)

bool FAquariaCameraViewsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	// Every view keeps the whole tank on screen, as the engine projects it, and fills a good share of the view.
	const FBox Outer = FBox(FVector(-23.5, -61.0, 80.0), FVector(23.5, 61.0, 131.0));
	const FIntPoint Resolutions[] = { { 1920, 1080 }, { 2560, 1080 }, { 1600, 1200 } };
	const TCHAR* Names[] = { TEXT("front"), TEXT("top"), TEXT("left"), TEXT("right") };
	for (const FIntPoint& Resolution : Resolutions)
	{
		const double Aspect = double(Resolution.X) / Resolution.Y;
		const FIntRect ViewRect(0, 0, Resolution.X, Resolution.Y);
		for (int32 ViewIndex = 0; ViewIndex < static_cast<int32>(EAquariaCameraView::Count); ++ViewIndex)
		{
			const EAquariaCameraView View = static_cast<EAquariaCameraView>(ViewIndex);
			const FString Context = FString::Printf(TEXT("%dx%d, %s view"), Resolution.X, Resolution.Y, Names[ViewIndex]);
			FAquariaOrbitCamera Camera;
			Camera.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
			Camera.ResetView(Aspect);
			const FAquariaOrbitCameraState Before = Camera.GetCurrent();
			Camera.SetView(View, Aspect);
			TestEqual(Context + TEXT(": the camera knows its view"), Camera.GetView(), View);
			TestTrue(Context + TEXT(": the goal satisfies every limit"), Camera.SatisfiesLimits(Camera.GetGoal()));
			if (View != EAquariaCameraView::Front)
			{
				TestTrue(Context + TEXT(": the camera glides there (nothing moves before a tick)"), SameState(Camera.GetCurrent(), Before, 0.0));
			}
			for (int32 Frame = 0; Frame < 600; ++Frame)
			{
				Camera.Tick(1.0 / 60.0);
				if (!Camera.SatisfiesLimits(Camera.GetCurrent()))
				{
					AddError(Context + TEXT(": the gliding view broke a limit"));
					break;
				}
			}
			const FAquariaOrbitCameraState& State = Camera.GetCurrent();
			TestTrue(Context + TEXT(": after ten seconds the view is there"), SameState(State, Camera.GetGoal(), 1e-6));

			const FMatrix ViewProjection = MakeViewProjection(State, Camera.GetSettings().HorizontalFovDeg, ViewRect);
			FBox2D Screen(ForceInit);
			bool bAllInView = true;
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Point((Corner & 1) ? Outer.Max.X : Outer.Min.X, (Corner & 2) ? Outer.Max.Y : Outer.Min.Y, (Corner & 4) ? Outer.Max.Z : Outer.Min.Z);
				FVector2D Pixel;
				const bool bInFront = FSceneView::ProjectWorldToScreen(Point, ViewRect, ViewProjection, Pixel);
				bAllInView = bAllInView && bInFront && Pixel.X >= 0.0 && Pixel.X <= Resolution.X && Pixel.Y >= 0.0 && Pixel.Y <= Resolution.Y;
				Screen += Pixel;
			}
			const double WidthShare = Screen.GetSize().X / Resolution.X;
			const double HeightShare = Screen.GetSize().Y / Resolution.Y;
			TestTrue(Context + TEXT(": every corner of the tank is on screen"), bAllInView);
			TestTrue(FString::Printf(TEXT("%s: the tank is the subject (its outline covers %.0f%% x %.0f%%; at least 70%% one way)"), *Context, 100.0 * WidthShare, 100.0 * HeightShare),
				FMath::Max(WidthShare, HeightShare) >= 0.70);
			AddInfo(FString::Printf(TEXT("%s: the tank's outline covers %.0f%% x %.0f%% of the view; yaw %.0f, pitch %.0f, arm %.1f cm"),
				*Context, 100.0 * WidthShare, 100.0 * HeightShare, State.YawDeg, State.PitchDeg, State.ArmCm));

			switch (View)
			{
			case EAquariaCameraView::Front:
			{
				FAquariaOrbitCamera Reset;
				Reset.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
				Reset.ResetView(Aspect);
				TestTrue(Context + TEXT(": the front view is the default view"), SameState(State, Reset.GetCurrent(), 1e-6));
				break;
			}
			case EAquariaCameraView::Top:
				TestEqual(Context + TEXT(": the top view looks down from the lowest pitch"), State.PitchDeg, Camera.GetSettings().MinPitchDeg, 1e-9);
				TestEqual(Context + TEXT(": ...from the front"), State.YawDeg, 0.0, 1e-9);
				break;
			case EAquariaCameraView::Left:
				TestEqual(Context + TEXT(": the left view stands at the yaw limit"), State.YawDeg, Camera.GetSettings().MaxYawOffsetDeg, 1e-9);
				TestEqual(Context + TEXT(": ...level"), State.PitchDeg, 0.0, 1e-9);
				TestTrue(Context + TEXT(": ...on the left of one facing the front"), RightOfFocus(Camera, State) < -50.0);
				break;
			case EAquariaCameraView::Right:
				TestEqual(Context + TEXT(": the right view stands at the other yaw limit"), State.YawDeg, -Camera.GetSettings().MaxYawOffsetDeg, 1e-9);
				TestTrue(Context + TEXT(": ...on the right"), RightOfFocus(Camera, State) > 50.0);
				break;
			default:
				break;
			}
		}
	}

	// Left and right are the tank's, whichever way it faces.
	for (const double FrontYaw : { 90.0, -135.0 })
	{
		FAquariaOrbitCamera Turned;
		Turned.Configure(MakeSliceScene(FrontYaw), FAquariaOrbitCameraSettings());
		Turned.SetView(EAquariaCameraView::Left, 16.0 / 9.0);
		const double LeftSide = RightOfFocus(Turned, Turned.GetGoal());
		Turned.SetView(EAquariaCameraView::Right, 16.0 / 9.0);
		const double RightSide = RightOfFocus(Turned, Turned.GetGoal());
		TestTrue(FString::Printf(TEXT("Front yaw %.0f: the left view is on the tank's left and the right on its right"), FrontYaw), LeftSide < -50.0 && RightSide > 50.0);
		TestTrue(FString::Printf(TEXT("Front yaw %.0f: both satisfy the limits"), FrontYaw), Turned.SatisfiesLimits(Turned.GetGoal()));
	}

	// Reduced motion: straight there at the next tick.
	FAquariaOrbitCameraSettings Instant;
	Instant.bInstant = true;
	FAquariaOrbitCamera Jumping;
	Jumping.Configure(MakeSliceScene(), Instant);
	Jumping.SetView(EAquariaCameraView::Top, 16.0 / 9.0);
	Jumping.Tick(1.0 / 60.0);
	TestTrue(TEXT("With reduced motion the view jumps to the top at the next tick"), SameState(Jumping.GetCurrent(), Jumping.GetGoal(), 1e-9));

	// The view's framing follows the window's shape until the player zooms, as the default view's does.
	FAquariaOrbitCamera Framed;
	Framed.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
	Framed.SetView(EAquariaCameraView::Top, 16.0 / 9.0);
	Framed.OnAspectRatioChanged(3.0);
	TestEqual(TEXT("A wider window reframes the top view for its shape"), Framed.GetGoal().ArmCm, Framed.MakeViewState(EAquariaCameraView::Top, 3.0).ArmCm, 1e-9);
	TestTrue(TEXT("...which, seeing less height, takes a longer arm than at 16:9"), Framed.GetGoal().ArmCm > Framed.MakeViewState(EAquariaCameraView::Top, 16.0 / 9.0).ArmCm + 1.0);
	Framed.Zoom(1.0);
	const double Zoomed = Framed.GetGoal().ArmCm;
	Framed.OnAspectRatioChanged(4.0 / 3.0);
	TestEqual(TEXT("After a zoom the window's shape no longer reframes it"), Framed.GetGoal().ArmCm, Zoomed, 1e-9);
	Framed.ResetView(16.0 / 9.0);
	TestEqual(TEXT("A reset goes back to the front view"), Framed.GetView(), EAquariaCameraView::Front);

	// Panning follows the screen at any pitch (M25): from the top view, up pans across the floor, not towards the camera.
	FAquariaOrbitCamera Top;
	Top.Configure(MakeSliceScene(), Instant);
	Top.SetView(EAquariaCameraView::Top, 16.0 / 9.0);
	Top.Tick(1.0 / 60.0);
	const FAquariaOrbitCameraState Above = Top.GetGoal();
	Top.Pan(0.0, 10.0);
	const FVector Moved = Top.GetGoal().Focus - Above.Focus;
	const FVector CameraUp = FRotationMatrix(Above.GetRotation()).GetUnitAxis(EAxis::Z);
	TestTrue(FString::Printf(TEXT("From the top, panning up 10 cm moves the focus 10 cm along the camera's up (moved %s)"), *Moved.ToString()), Moved.Equals(CameraUp * 10.0, 1e-6));
	TestTrue(TEXT("...which from there is mostly towards the back of the tank"), Moved.X > 9.0);
	FAquariaOrbitCamera Level;
	Level.Configure(MakeSliceScene(), Instant);
	Level.ResetView(16.0 / 9.0);
	const FVector LevelFocus = Level.GetGoal().Focus;
	Level.Pan(0.0, 10.0);
	TestTrue(TEXT("From the front, panning up still moves the focus up"), Level.GetGoal().Focus.Z - LevelFocus.Z > 9.8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraObstaclesTest, "Aquaria.Camera.KeepsClearOfOtherTanks", AquariaCameraTests::Flags)

bool FAquariaCameraObstaclesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;

	// The ray test the rule rests on.
	const FBox Unit(FVector(0.0), FVector(10.0));
	TestEqual(TEXT("A ray towards a box enters it where it reaches its face"), FAquariaOrbitCamera::RayEntryDistance(Unit, FVector(-5.0, 5.0, 5.0), FVector(1.0, 0.0, 0.0)), 5.0, 1e-9);
	TestEqual(TEXT("A ray from inside a box is in it at once"), FAquariaOrbitCamera::RayEntryDistance(Unit, FVector(5.0), FVector(0.0, 1.0, 0.0)), 0.0, 1e-9);
	TestTrue(TEXT("A ray away from a box never enters it"), FAquariaOrbitCamera::RayEntryDistance(Unit, FVector(-5.0, 5.0, 5.0), FVector(-1.0, 0.0, 0.0)) > 1.0e30);
	TestTrue(TEXT("A ray beside a box never enters it"), FAquariaOrbitCamera::RayEntryDistance(Unit, FVector(-5.0, 20.0, 5.0), FVector(1.0, 0.0, 0.0)) > 1.0e30);

	// A bought tank on the right, where the room puts the first one.
	const FBox Neighbour = MakeNeighbour();
	const FBox NeighbourWithMargin = Neighbour.ExpandBy(FAquariaOrbitCameraSettings().KeepOutMarginCm);
	FAquariaOrbitCamera Alone;
	Alone.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
	const FAquariaOrbitCameraState RightAlone = Alone.MakeViewState(EAquariaCameraView::Right, 16.0 / 9.0);
	const FVector BackwardAlone = -RightAlone.GetRotation().Vector();
	TestTrue(TEXT("Without obstacles, the right view would look from behind the neighbouring tank (the case this rule is for)"),
		FAquariaOrbitCamera::RayEntryDistance(NeighbourWithMargin, Alone.ToTankFrame(RightAlone.Focus), BackwardAlone) < RightAlone.ArmCm);

	FAquariaOrbitCameraScene Room = MakeSliceScene();
	Room.Obstacles = { Neighbour };
	FAquariaOrbitCamera Camera;
	Camera.Configure(Room, FAquariaOrbitCameraSettings());
	const FAquariaOrbitCameraState RightView = Camera.MakeViewState(EAquariaCameraView::Right, 16.0 / 9.0);
	const FVector CameraLocal = Camera.ToTankFrame(RightView.GetCameraLocation());
	TestTrue(TEXT("With the neighbour known, the right view satisfies every limit"), Camera.SatisfiesLimits(RightView));
	TestFalse(TEXT("...the camera stands outside the neighbour and its margin"), NeighbourWithMargin.ExpandBy(-1e-6).IsInside(CameraLocal));
	TestTrue(TEXT("...and nothing of it stands between the camera and the focus"),
		FAquariaOrbitCamera::RayEntryDistance(NeighbourWithMargin, Camera.ToTankFrame(RightView.Focus), -RightView.GetRotation().Vector()) >= RightView.ArmCm - 1e-6);
	TestTrue(FString::Printf(TEXT("...so it stands closer (arm %.1f cm, %.1f cm without the neighbour)"), RightView.ArmCm, RightAlone.ArmCm), RightView.ArmCm < RightAlone.ArmCm - 1.0);
	TestTrue(TEXT("...though still outside this tank's glass"), CameraLocal.Y > SliceOuterLocal.Max.Y + 10.0 - 1e-6);
	TestTrue(TEXT("The left view, away from the neighbour, is as without it"),
		SameState(Camera.MakeViewState(EAquariaCameraView::Left, 16.0 / 9.0), Alone.MakeViewState(EAquariaCameraView::Left, 16.0 / 9.0), 1e-9));

	// A tank bought while the camera looks: both states move clear.
	FAquariaOrbitCamera Late;
	Late.Configure(MakeSliceScene(), FAquariaOrbitCameraSettings());
	Late.SetView(EAquariaCameraView::Right, 16.0 / 9.0);
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		Late.Tick(1.0 / 60.0);
	}
	Late.SetObstacles({ Neighbour });
	TestTrue(TEXT("A tank set up beside the one in view moves the camera clear of it at once"), Late.SatisfiesLimits(Late.GetGoal()) && Late.SatisfiesLimits(Late.GetCurrent()));
	Late.SetObstacles({});
	TestEqual(TEXT("A tank taken away gives the view its arm back"), Late.GetGoal().ArmCm, RightAlone.ArmCm, 1e-6);

	// The arm the player chose comes back once the camera has turned away from the tank.
	FAquariaOrbitCamera Turning;
	Turning.Configure(Room, FAquariaOrbitCameraSettings());
	Turning.Zoom(-4.0);
	const double Chosen = Turning.GetGoal().ArmCm;
	Turning.Orbit(-80.0, 0.0);
	const double Held = Turning.GetGoal().ArmCm;
	TestTrue(FString::Printf(TEXT("Turned towards the neighbour, the arm is held short of it (%.1f cm of %.1f)"), Held, Chosen), Held < Chosen - 1.0 && Turning.SatisfiesLimits(Turning.GetGoal()));
	Turning.Orbit(80.0, 0.0);
	TestEqual(TEXT("...and turned back to the front, the arm chosen comes back"), Turning.GetGoal().ArmCm, Chosen, 1e-6);
	{
		// A drift that sways past the neighbour keeps its arm too.
		FAquariaOrbitCameraSettings WideSway;
		WideSway.DriftAmplitudeDeg = 80.0;
		FAquariaOrbitCamera Drifting;
		Drifting.Configure(Room, WideSway);
		Drifting.Zoom(-4.0);
		const double DriftChosen = Drifting.GetGoal().ArmCm;
		Drifting.SetDrifting(true);
		double Shortest = DriftChosen;
		for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
		{
			Drifting.Tick(1.0 / 60.0);
			Shortest = FMath::Min(Shortest, Drifting.GetGoal().ArmCm);
		}
		TestTrue(FString::Printf(TEXT("A sway past the neighbour is held short of it (%.1f cm of %.1f)"), Shortest, DriftChosen), Shortest < DriftChosen - 1.0);
		TestTrue(TEXT("...and back at the front after one sway, the arm is as chosen"), Drifting.IsDrifting()
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(Drifting.GetScene().FrontYawDeg, Drifting.GetGoal().YawDeg)) < 0.5 && FMath::IsNearlyEqual(Drifting.GetGoal().ArmCm, DriftChosen, 1e-6));
	}

	// Neighbours on both sides, under random input: no limit is ever broken.
	for (const double FrontYaw : { 0.0, 90.0, -135.0 })
	{
		FAquariaOrbitCameraScene Between = MakeSliceScene(FrontYaw);
		Between.Obstacles = { MakeNeighbour(1.0), MakeNeighbour(-1.0) };
		FAquariaOrbitCamera Random;
		Random.Configure(Between, FAquariaOrbitCameraSettings());
		FRandomStream Stream(77 + static_cast<int32>(FrontYaw));
		int32 Violations = 0;
		for (int32 Step = 0; Step < 4000; ++Step)
		{
			switch (Stream.RandRange(0, 4))
			{
			case 0: Random.Orbit(Stream.FRandRange(-60.0, 60.0), Stream.FRandRange(-40.0, 40.0)); break;
			case 1: Random.Pan(Stream.FRandRange(-80.0, 80.0), Stream.FRandRange(-80.0, 80.0)); break;
			case 2: Random.Zoom(Stream.FRandRange(-6.0, 6.0)); break;
			case 3: Random.SetView(static_cast<EAquariaCameraView>(Stream.RandRange(0, 3)), Stream.FRandRange(0.5, 3.5)); break;
			default: Random.OnAspectRatioChanged(Stream.FRandRange(0.5, 3.5)); break;
			}
			Random.Tick(Stream.FRandRange(0.0, 0.1));
			Violations += (Random.SatisfiesLimits(Random.GetGoal()) ? 0 : 1) + (Random.SatisfiesLimits(Random.GetCurrent()) ? 0 : 1);
		}
		TestEqual(FString::Printf(TEXT("Front yaw %.0f, a tank on each side: no state ever stands in or behind one"), FrontYaw), Violations, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaCameraDriftTest, "Aquaria.Camera.Drift", AquariaCameraTests::Flags)

bool FAquariaCameraDriftTest::RunTest(const FString& Parameters)
{
	using namespace AquariaCameraTests;
	const FAquariaOrbitCameraSettings Settings;
	const double Amplitude = Settings.DriftAmplitudeDeg;
	const double MaxSpeed = UE_TWO_PI * Amplitude / Settings.DriftPeriodSeconds;

	FAquariaOrbitCamera Camera;
	Camera.Configure(MakeSliceScene(), Settings);
	Camera.ResetView(16.0 / 9.0);
	const FAquariaOrbitCameraState Start = Camera.GetGoal();
	Camera.SetDrifting(true);
	TestTrue(TEXT("The drift starts"), Camera.IsDrifting());
	double Widest = 0.0;
	double FastestStep = 0.0;
	int32 Violations = 0;
	bool bKeepsTheRest = true;
	double Previous = Camera.GetGoal().YawDeg;
	for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
	{
		Camera.Tick(1.0 / 60.0);
		const double Yaw = Camera.GetGoal().YawDeg;
		Widest = FMath::Max(Widest, FMath::Abs(Yaw));
		FastestStep = FMath::Max(FastestStep, FMath::Abs(FMath::FindDeltaAngleDegrees(Previous, Yaw)));
		Previous = Yaw;
		Violations += Camera.SatisfiesLimits(Camera.GetCurrent()) ? 0 : 1;
		bKeepsTheRest = bKeepsTheRest && Camera.GetGoal().Focus.Equals(Start.Focus, 1e-9) && Camera.GetGoal().PitchDeg == Start.PitchDeg && Camera.GetGoal().ArmCm == Start.ArmCm;
	}
	TestTrue(FString::Printf(TEXT("Over one sway the camera reaches %.2f degrees to each side (amplitude %.0f)"), Widest, Amplitude), Widest <= Amplitude + 1e-9 && Widest >= Amplitude - 0.1);
	TestTrue(FString::Printf(TEXT("...gently: at most %.3f degrees a frame at 60 FPS"), FastestStep), FastestStep <= MaxSpeed / 60.0 + 1e-9);
	TestTrue(TEXT("...keeping the focus, pitch and arm"), bKeepsTheRest);
	TestEqual(TEXT("...and every limit"), Violations, 0);
	TestTrue(TEXT("After a whole sway it is back at the front"), FMath::Abs(Camera.GetGoal().YawDeg) < 0.1);

	// The same real time gives the same sway at any frame rate.
	auto Sway = [&Settings](int32 Frames, double Dt)
	{
		FAquariaOrbitCamera Run;
		Run.Configure(MakeSliceScene(), Settings);
		Run.SetDrifting(true);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Run.Tick(Dt);
		}
		return Run.GetGoal().YawDeg;
	};
	TestEqual(TEXT("Seven seconds of drift at 30 and at 144 FPS end at the same yaw"), Sway(210, 1.0 / 30.0), Sway(1008, 1.0 / 144.0), 1e-6);

	// It picks up the sway where the camera is.
	FAquariaOrbitCamera Turned;
	Turned.Configure(MakeSliceScene(), Settings);
	Turned.Orbit(10.0, 0.0);
	Turned.SetDrifting(true);
	Turned.Tick(1.0 / 60.0);
	TestTrue(TEXT("Started 10 degrees off the front, the drift carries on from there"), FMath::Abs(Turned.GetGoal().YawDeg - 10.0) <= MaxSpeed / 60.0 + 1e-6);

	// Camera commands stop it; empty or broken ones do not.
	FAquariaOrbitCamera Stops;
	Stops.Configure(MakeSliceScene(), Settings);
	auto Restart = [&Stops]() { Stops.SetDrifting(true); return Stops.IsDrifting(); };
	Restart();
	Stops.Orbit(0.0, 0.0);
	Stops.Pan(0.0, 0.0);
	Stops.Zoom(0.0);
	Stops.Orbit(std::numeric_limits<double>::quiet_NaN(), 0.0);
	TestTrue(TEXT("Commands that move nothing leave the drift"), Stops.IsDrifting());
	Stops.Orbit(1.0, 0.0);
	TestFalse(TEXT("Orbiting stops it"), Stops.IsDrifting());
	Restart();
	Stops.Pan(5.0, 0.0);
	TestFalse(TEXT("Panning stops it"), Stops.IsDrifting());
	Restart();
	Stops.Zoom(1.0);
	TestFalse(TEXT("Zooming stops it"), Stops.IsDrifting());
	Restart();
	Stops.SetView(EAquariaCameraView::Top, 16.0 / 9.0);
	TestFalse(TEXT("A view stops it"), Stops.IsDrifting());
	Restart();
	Stops.ResetView(16.0 / 9.0);
	TestFalse(TEXT("A reset stops it"), Stops.IsDrifting());

	// Reduced motion: the camera is where the drift is at every tick (the sway itself is the motion asked for).
	FAquariaOrbitCameraSettings Instant = Settings;
	Instant.bInstant = true;
	FAquariaOrbitCamera Jumping;
	Jumping.Configure(MakeSliceScene(), Instant);
	Jumping.SetDrifting(true);
	bool bFollows = true;
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		Jumping.Tick(1.0 / 60.0);
		bFollows = bFollows && SameState(Jumping.GetCurrent(), Jumping.GetGoal(), 1e-9);
	}
	TestTrue(TEXT("With reduced motion the camera keeps to the drift exactly"), bFollows);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
