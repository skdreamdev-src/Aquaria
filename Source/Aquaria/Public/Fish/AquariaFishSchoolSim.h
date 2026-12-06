#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.h"
#include "Fish/AquariaFishBodyPlan.h"
#include "Math/RandomStream.h"

/**
 * Movement and body parameters of one species, in tank-local centimetres, seconds and degrees.
 * Filled from UAquariaSpeciesDefinition; the movement code knows nothing about specific species.
 */
struct AQUARIA_API FAquariaSwimProfile
{
	/** Extra distance kept from glass, substrate, surface and obstacles beyond the drawn fish. */
	static constexpr double ClearanceMarginCm = 0.25;

	/** Total length, nose to tail tip. */
	double BodyLengthCm = 4.0;
	double BodyHeightRatio = 0.25;
	double BodyWidthRatio = 0.15;
	double TailSwingDeg = 20.0;
	double CruiseSpeedCmPerSec = 6.0;
	double MaxSpeedCmPerSec = 15.0;
	double TurnRateDegPerSec = 180.0;
	/** 0 = solitary, 1 = tight school with its own species. */
	double SchoolingWeight = 0.0;
	/** Preferred height band as fractions of the swim height (0 = on the substrate, 1 = just below the surface). */
	double MinHeightFraction = 0.0;
	double MaxHeightFraction = 1.0;
	/** How far a fish roams when it picks its next wander target. */
	double WanderRadiusCm = 30.0;
	double TailBeatHz = 3.0;
	/** 0..1: chance to pause (hover or rest) after reaching a wander target. */
	double HoverTendency = 0.0;
	/** Can eat food lying on the substrate or on rocks. */
	bool bFeedsFromSubstrate = false;

	AquariaFishBodyPlan::FShape GetShape() const;

	/** Distance kept between the fish centre and glass or obstacles: covers the whole drawn fish in any pose. */
	double GetClearanceCm() const;

	/** Distance kept between the fish centre and the substrate or the surface (the fish is level there). */
	double GetVerticalClearanceCm() const;

	/** Largest forward or backward reach of the drawn fish from its centre, cm. */
	double GetAxialReachCm() const;

	/** Distance from the fish centre to its mouth (the nose), cm. */
	double GetMouthReachCm() const;

	/** A claimed pellet this close to the fish's centre-to-mouth segment is eaten, cm. */
	double GetEatRadiusCm() const;
};

/** A capsule obstacle in tank-local cm (PointA == PointB gives a sphere). */
struct AQUARIA_API FAquariaSwimObstacle
{
	FVector PointA = FVector::ZeroVector;
	FVector PointB = FVector::ZeroVector;
	double RadiusCm = 0.0;
};

/**
 * Presentation-side fish movement for one tank: steering, schooling, containment and visual
 * food pellets. Plain C++ (no UObjects), so it is tested without a world.
 *
 * Coordinates are tank-local centimetres. Results are deterministic for the same build,
 * configuration, fish ids and sequence of Tick() deltas.
 *
 * Containment invariant, checked after every substep: each fish centre is inside its cleared
 * bounds (the swim bounds shrunk by the fish's clearances) and outside every obstacle grown by
 * its clearance, and its pitch is small enough near the substrate and the surface. Together these
 * keep the whole drawn fish (see AquariaFishBodyPlan) clear of glass, substrate, surface and
 * obstacles. Soft avoidance does the work; hard corrections are a counted fallback.
 *
 * Visual behaviour only: hunger, eating and waste are decided by the simulation (AquariaSim).
 * DropFeeding shows a feeding's outcome: each meal pellet belongs to the fish that ate that food
 * in the simulation and only that fish chases it; waste pellets are never eaten and fade.
 *
 * A fish that died in the simulation (SetFishDead) stays in the school: it stops swimming, sinks
 * and rolls onto its side, and eats nothing. A dead fish taken out, or rotted away, is hidden
 * (HideFish): neither drawn nor simulated. Fish are never removed from the array, so pellets can
 * refer to fish by index. Dead fish keep the containment invariant (they rest in GetDeadBand).
 */
class AQUARIA_API FAquariaFishSchoolSim
{
public:
	enum class EFishActivity : uint8
	{
		Wander,
		Hover,
		Feed
	};

	struct FFish
	{
		FGuid FishId;
		int32 ProfileIndex = 0;
		FVector Position = FVector::ZeroVector;
		/** Unit swim direction; valid even when the fish is still. Velocity is Heading * Speed. */
		FVector Heading = FVector::ForwardVector;
		double Speed = 0.0;
		/** Personal wander target; the effective target blends it with the school target. */
		FVector WanderTarget = FVector::ZeroVector;
		double RetargetSeconds = 0.0;
		double HoverSeconds = 0.0;
		/** Slowly varying multiplier on cruise speed so fish do not move in lockstep. */
		double SpeedVariation = 1.0;
		double TailPhaseRad = 0.0;
		/** Smoothed yaw rate, degrees per second (drives banking). */
		double YawRateDegPerSec = 0.0;
		EFishActivity Activity = EFishActivity::Wander;
		/** Meal pellets in the tank that belong to this fish (see FPellet::Owner). */
		int32 OwnedPellets = 0;
		/** The owned pellet the fish is chasing (0 = none). Pellet ids are never reused. */
		uint32 TargetPelletId = 0;
		/** How long it has chased TargetPelletId. */
		double ChaseSeconds = 0.0;
		int32 PelletsEaten = 0;
		/** Died in the simulation: it sinks, rolls onto its side and eats nothing (see SetFishDead). */
		bool bDead = false;
		/** Neither drawn nor simulated: a dead fish taken out or rotted away (see HideFish). */
		bool bHidden = false;
		/** 0..1: how lively it swims (from health and stress). Weak fish swim slower and rest more. */
		double Vigor = 1.0;
		/** How long it has been dead, seconds (drives the roll). */
		double DeadSeconds = 0.0;
		/** Roll from lying on its side, degrees. */
		double RollDeg = 0.0;
		/** Stuck detection: where the fish was at the start of the current window. */
		FVector ProgressAnchor = FVector::ZeroVector;
		double ProgressSeconds = 0.0;
		/** Substeps where a hard constraint had to move this fish (diagnostics; see FStats::ConstraintClamps). */
		int64 ConstraintClamps = 0;
		/** Times it picked a new target for making no progress (diagnostics; see FStats::StuckRetargets). */
		int32 StuckRetargets = 0;
		FRandomStream Random;

		AquariaFishBodyPlan::FPose GetPose() const;

		/** Alive and shown: it swims, schools and eats. */
		bool IsSwimming() const { return !bDead && !bHidden; }
	};

	struct FPellet
	{
		uint32 PelletId = 0;
		FVector Position = FVector::ZeroVector;
		double AgeSeconds = 0.0;
		double SettledSeconds = 0.0;
		bool bSettled = false;
		/**
		 * Part of a meal: the simulation counted this food as eaten, so a fish eats it and it never
		 * fades as waste. Otherwise it is uneaten food that sinks, settles and fades.
		 */
		bool bMeal = false;
		/** Index into GetFish() of the fish that eats this meal pellet; INDEX_NONE for waste. */
		int32 Owner = INDEX_NONE;
		/** Times the pellet went to another fish because its owner could not reach it. */
		int32 Handoffs = 0;
	};

	/** One feeding as pellets: how many each fish eats, and how many are waste. */
	struct FFeedingPellets
	{
		/** (FishId, pellets that fish eats). Pellets of a fish not in the school go to fish that can reach them. */
		TArray<TPair<FGuid, int32>> MealPellets;
		int32 WastePellets = 0;

		/** All pellets of the feeding (negative counts count as none). */
		int32 Num() const;
	};

	/** Tuning shared by all fish (presentation only). */
	struct FSettings
	{
		/** Longest frame accepted; longer frames are clamped (hitches, debugger). */
		double MaxFrameSeconds = 0.25;
		/** Substep length. Small enough that no fish crosses a thin pipe in one step. */
		double MaxSubstepSeconds = 1.0 / 60.0;
		double PelletSinkSpeedCmPerSec = 3.0;
		double PelletRadiusCm = 0.4;
		/** Waste pellets fade this long after settling. */
		double PelletSettledLifetimeSeconds = 30.0;
		/** Waste fades and an uneaten meal pellet is eaten unseen at this age. */
		double PelletMaxAgeSeconds = 120.0;
		/** Pellets in the tank at once (the instance pool). More wait in a queue. */
		int32 MaxPellets = 120;
		/** Pellets that may wait to drop; a feeding's pellets beyond this are not shown (FStats::PelletsSkipped). */
		int32 MaxQueuedPellets = 480;
		/** Fish drawn at once, living, dead or hidden: as many as a tank may hold (M21). */
		int32 MaxFish = AquariaFishLimits::MaxFishPerTank;
		/** A fish gives up on a pellet it has chased this long; the pellet goes to another fish. */
		double ChaseTimeoutSeconds = 8.0;
		/** A meal pellet changes owner at most this often; after that it is eaten unseen. */
		int32 MaxPelletHandoffs = 2;
		/** How far below its band a fish will chase sinking food, as a fraction of the swim height. */
		double FoodDiveFraction = 0.35;
		double SchoolRetargetMinSeconds = 6.0;
		double SchoolRetargetMaxSeconds = 12.0;
		/** A wandering fish that moved less than this in StuckWindowSeconds picks a new target. */
		double StuckDistanceCm = 1.0;
		double StuckWindowSeconds = 3.0;
		/** Targets are kept this far inside the cleared bounds horizontally, so fish reach them without touching the limit. */
		double TargetInsetCm = 0.5;
		/** Feeding fish slow down near their target: speed <= rate * distance. */
		double ArriveRatePerSec = 2.0;
		/** A dead fish sinks this fast until it rests on the substrate or an item. */
		double DeadSinkSpeedCmPerSec = 1.5;
		/** A dead fish rolls this far onto its side (0..90), over DeadRollSeconds. */
		double DeadRollDeg = 80.0;
		double DeadRollSeconds = 3.0;
		/** The share of its cruise speed a fish with no vigor left still swims at. */
		double MinVigorSpeedShare = 0.35;
		/** A fish with no vigor left rests (hovers) at this chance after reaching a target, if its species rests less. */
		double WeakHoverChance = 0.8;
	};

	/** Counters for tests and diagnostics. */
	struct FStats
	{
		int64 Substeps = 0;
		/** Fish-substeps of swimming fish (dead and hidden fish are not counted). */
		int64 FishSubsteps = 0;
		/** Fish-substeps where a hard constraint (glass, substrate, surface, obstacle) had to move a fish. Expected rare. */
		int64 ConstraintClamps = 0;
		/** Fish-substeps where corrections could not find a valid spot and the fish kept its previous position. */
		int64 ConstraintReverts = 0;
		/** Fish restored to their previous state after a non-finite value appeared. Should stay 0. */
		int64 InvalidStateRecoveries = 0;
		int64 StuckRetargets = 0;
		/** Pellets that entered the tank (from DropFeeding or the queue). */
		int64 PelletsDropped = 0;
		/** Meal pellets eaten by a fish. */
		int64 PelletsEaten = 0;
		/** Meal pellets no fish could reach in time: removed, and still counted as eaten (the simulation's outcome). */
		int64 PelletsEatenUnseen = 0;
		/** Times a meal pellet went to another fish because its owner could not reach it. */
		int64 PelletHandoffs = 0;
		/** Waste pellets that faded. */
		int64 PelletsExpired = 0;
		/** Waste pellets removed early to make room for meal pellets of a newer feeding. */
		int64 PelletsRecycled = 0;
		/** Pellets never shown because the tank and the queue were full (including queued waste a meal pellet replaced). */
		int64 PelletsSkipped = 0;
	};

	FAquariaFishSchoolSim();

	/**
	 * Sets up the tank and removes existing fish and pellets. SwimBounds bounds the drawn fish
	 * (tank-local cm); food sinks from the top to the bottom of FoodArea.
	 */
	void Configure(const FBox& SwimBounds, const FBox& FoodArea, TArray<FAquariaSwimProfile> Profiles, TArray<FAquariaSwimObstacle> Obstacles, uint32 Seed);

	/**
	 * Replaces the obstacles (the aquascape changed) and keeps the fish. A fish the change leaves
	 * inside an obstacle gets the same corrections as after a substep (pushed out, its heading
	 * slid along the obstacle and its pitch limited); if that cannot free it (a fish right under a
	 * new item), it moves to a free spot in its height band. So the containment invariant holds at
	 * once. Every fish picks a new wander target. A pellet a new item covers is put on top of it,
	 * and every pellet sinks again, so it settles on what is under it now.
	 * Returns how many fish had to move.
	 */
	int32 SetObstacles(TArray<FAquariaSwimObstacle> Obstacles);

	/**
	 * Adds a fish at a free spot in its height band. Returns its index, or INDEX_NONE (invalid
	 * profile or MaxFish reached).
	 */
	int32 AddFish(const FGuid& FishId, int32 ProfileIndex);

	/**
	 * Shows a fish as dead: it stops, its owned pellets go to other fish, it sinks at
	 * DeadSinkSpeedCmPerSec until it rests in GetDeadBand (or on an item) and rolls onto its side.
	 * With bAtRest it is put where it would come to rest, at once and rolled (a dead fish in a
	 * loaded tank). Returns false,
	 * changing nothing, for an unknown, dead or hidden fish.
	 */
	bool SetFishDead(const FGuid& FishId, bool bAtRest = false);

	/** Stops drawing and simulating a fish (taken out, or rotted away); its pellets go to other fish. Returns false for an unknown or hidden fish. */
	bool HideFish(const FGuid& FishId);

	/** Sets how lively a fish swims, 0..1 (clamped). Returns true if it changed; false for an unknown fish or a non-finite value. */
	bool SetFishVigor(const FGuid& FishId, double Vigor);

	/** Fish alive and shown (see FFish::IsSwimming). */
	int32 GetSwimmingCount() const;

	/**
	 * Height band (min, max Z) a dead fish of this profile rests in: inside its cleared bounds,
	 * and far enough from the substrate and surface for the fish lying on its side.
	 */
	FVector2D GetDeadBand(int32 ProfileIndex) const;

	/** Advances movement by a real frame delta (clamped and split into substeps). Ignores non-finite or non-positive deltas. */
	void Tick(double DeltaSeconds);

	/**
	 * Shows one feeding around Point (XY spread), just below the surface. Each meal pellet belongs
	 * to one fish and only that fish chases it; if the fish cannot reach it or gives up, the pellet
	 * goes to the nearest fish that can, or is eaten unseen. Waste pellets are never eaten: they
	 * sink, settle and fade. When the tank holds MaxPellets, meal pellets push out the oldest waste
	 * pellets; the rest wait in a queue and drop as room frees up (meal pellets first). When the
	 * queue is full too, a meal pellet replaces the newest queued waste pellet, and pellets that
	 * still find no room are never shown (FStats::PelletsSkipped).
	 * Returns how many of the feeding's pellets are shown (dropped now or queued).
	 */
	int32 DropFeeding(const FVector& Point, double SpreadCm, const FFeedingPellets& Feeding);

	/** Pellets waiting for room in the tank. */
	int32 GetQueuedPelletCount() const { return PelletQueue.Num(); }

	/**
	 * Splits PelletCount pellets between fish in proportion to what each ate in the simulation:
	 * each fish gets its whole share, and the pellets left over go one each to the fish with the
	 * largest rounding remainders (ties by order). Entries keep the input order. A share less than
	 * 1e-9 below a whole number counts as that number: meals in whole proportions, computed in
	 * floating point, can give a share an ulp short of it.
	 *
	 * With InOutCredits (per fish id, kept between feedings) the rounding carries over. A fish's
	 * credit is exactly what it is still owed: its shares so far minus the pellets it was shown.
	 * A fish rounded down in one feeding is ahead in the next, so fish with equal meals take turns.
	 * In M2 every fish is equally hungry, so the meal proportions are fixed (to the last bit or
	 * so, which the tolerance above absorbs): for the slice's stocking, with at most 115 pellets
	 * split a feeding (the slice's portion makes 60), each fish's running error stays within 4/3
	 * of a pellet of its share of the pellets split. An exhaustive search found that, and 1.4 for
	 * 116 pellets and 1.5 for 119 or 120 (the cap); Aquaria.Fish.School.PelletRoundingTakesTurns
	 * replays the worst sequence, and Aquaria.Fish.School.SliceFeedingsThroughTheSimulation
	 * replays real feedings that reached 1.5 without the tolerance. Within half a pellet when all
	 * 60 pellets of every slice feeding are eaten (other fixed sizes eaten in full reach up to
	 * 1.25). The tests also measure about 1.2 for changing meals with 4 fish and about 1.0 for
	 * random meals.
	 * No fixed bound holds for meals that change between feedings: a fish gets at most one
	 * leftover pellet per feeding, so meal sequences chosen to be as bad as possible can push one
	 * fish's running error to nearly (n - 1) / 2 pellets for n fish that eat (1.5 for 4, 2.5 for
	 * 6, 9.5 for 20). That matters once fish eat by their own hunger (M3). Pellets are only what
	 * the player sees; the simulation's food and waste are not rounded.
	 */
	static TArray<TPair<FGuid, int32>> AllocatePellets(const TArray<TPair<FGuid, double>>& EatenMgByFish, int32 PelletCount, TMap<FGuid, double>* InOutCredits = nullptr);

	/**
	 * Nearest fish whose bounding sphere (centre, clearance) the ray hits, for picking without
	 * physics. Returns its index, or INDEX_NONE. Direction need not be normalized.
	 */
	int32 FindFishAlongRay(const FVector& Origin, const FVector& Direction, double MaxDistanceCm, double* OutDistanceCm = nullptr) const;

	int32 FindFishIndex(const FGuid& FishId) const;

	const TArray<FFish>& GetFish() const { return Fish; }
	const TArray<FPellet>& GetPellets() const { return Pellets; }
	const TArray<FAquariaSwimProfile>& GetProfiles() const { return Profiles; }
	const TArray<FAquariaSwimObstacle>& GetObstacles() const { return Obstacles; }
	const FBox& GetSwimBounds() const { return SwimBounds; }
	const FBox& GetFoodArea() const { return FoodArea; }
	const FStats& GetStats() const { return Stats; }
	FSettings& GetSettings() { return Settings; }
	const FSettings& GetSettings() const { return Settings; }

	/** Box a fish centre must stay in: SwimBounds shrunk by the profile's clearances. */
	FBox GetClearedBounds(int32 ProfileIndex) const;

	/** Preferred height band (min, max Z) of a profile inside its cleared bounds. */
	FVector2D GetHeightBand(int32 ProfileIndex) const;

	/** Largest |sin(pitch)| a fish of this profile may have at height Z, so its nose and tail stay clear of substrate and surface. */
	double GetMaxSinPitchAt(int32 ProfileIndex, double Z) const;

	/** Distance from Point to an obstacle's surface (negative inside). */
	static double DistanceToObstacle(const FAquariaSwimObstacle& Obstacle, const FVector& Point);

	/** Smallest DistanceToObstacle over all obstacles minus Clearance (very large when there are none). */
	double GetObstacleGap(const FVector& Point, double Clearance) const;

	/** True if a fish of this profile may have its centre at Point (inside cleared bounds, outside grown obstacles). */
	bool IsValidFishPosition(int32 ProfileIndex, const FVector& Point, double Tolerance = 1e-3) const;

private:
	/** A pellet waiting for room in the tank. */
	struct FQueuedPellet
	{
		FVector Point = FVector::ZeroVector;
		double SpreadCm = 0.0;
		bool bMeal = false;
		int32 Owner = INDEX_NONE;
	};

	/** Values derived from one profile and the tank, computed in Configure. */
	struct FDerived
	{
		double Clearance = 0.0;
		double VerticalClearance = 0.0;
		double AxialReach = 0.0;
		double MouthReach = 0.0;
		double EatRadius = 0.0;
		double AvoidDistance = 0.0;
		FBox ClearedBounds = FBox(ForceInit);
		/** Cleared bounds inset horizontally by TargetInsetCm: wander and feeding targets lie in here. */
		FBox TargetBounds = FBox(ForceInit);
		FVector2D HeightBand = FVector2D::ZeroVector;
	};

	void Substep(double Dt);
	void UpdatePellets(double Dt);
	void UpdateSchoolTargets(double Dt);
	void UpdateFeeding(int32 FishIndex, double Dt);
	FVector ComputeDesiredDirection(int32 FishIndex) const;
	/**
	 * Vector less its part that points into the surfaces a fish at Position touches (glass, substrate,
	 * water surface, obstacles: within ContactMarginCm), so a desire or a move slides along them
	 * instead of being corrected back each substep. OutNormalSum, if given, gets the sum of their
	 * outward normals (zero when it touches nothing).
	 */
	FVector SlideAlongContacts(int32 ProfileIndex, const FVector& Position, const FVector& Vector, FVector* OutNormalSum = nullptr) const;
	double ComputeTargetSpeed(const FFish& InFish) const;
	void Steer(FFish& InFish, const FVector& DesiredDirection, double Dt) const;
	/** Applies the hard constraints after a move. Returns true if they had to move the fish. */
	bool ApplyHardConstraints(FFish& InFish) const;
	void LimitPitch(FFish& InFish) const;
	void TryEatClaimedPellet(int32 FishIndex);
	void UpdateWanderAndHover(FFish& InFish, double Dt);
	void UpdateDeadFish(FFish& InFish, double Dt) const;
	/** Sinks a dead fish at once as far as it would sink: to its dead band's floor, or onto the first item below it. */
	void SettleDeadFish(FFish& InFish) const;
	/** Hands every pellet the fish owns to other fish (it died or was hidden). */
	void ReleasePellets(int32 FishIndex);
	void PickWanderTarget(FFish& InFish);
	FVector GetEffectiveTarget(const FFish& InFish) const;
	/** Where a fish of this profile should put its centre to eat a pellet at PelletPosition. */
	FVector GetFeedingPoint(int32 ProfileIndex, const FVector& PelletPosition) const;
	FVector PushOutOfObstacles(const FVector& Point, double Clearance) const;
	/** Obstacles without NaN points or a negative or non-finite radius. */
	static TArray<FAquariaSwimObstacle> SanitizedObstacles(TArray<FAquariaSwimObstacle> InObstacles);
	/** Moves Point into Box and out of grown obstacles (a few alternating rounds; may not succeed in wedges). */
	FVector MakeValidPosition(int32 ProfileIndex, const FVector& Point, const FBox& Box) const;
	FVector RandomPointInBand(FRandomStream& Random, int32 ProfileIndex) const;
	int32 FindPelletIndex(uint32 PelletId) const;
	bool CanReachPellet(const FFish& InFish, const FPellet& Pellet) const;
	/** Moves queued pellets into the tank while there is room (meal pellets may push out old waste). */
	void DropQueuedPellets();
	/** Removes the newest waste pellet from the queue (counted as skipped). Returns false if there is none. */
	bool DiscardNewestQueuedWaste();
	void DropPellet(const FQueuedPellet& Queued);
	/** Removes the oldest waste pellet. Returns false if there is none. */
	bool RecycleOldestWaste();
	/** Removes a pellet and updates its owner. */
	void RemovePellet(int32 PelletIndex);
	/**
	 * Gives a meal pellet to the nearest other fish that can reach it, or removes it as eaten
	 * unseen (no such fish, or MaxPelletHandoffs reached). Returns true if the pellet was removed.
	 */
	bool HandOffPellet(int32 PelletIndex);
	int32 FindNearestFishThatCanReach(const FPellet& Pellet, int32 ExcludedFish) const;
	static void StopChasing(FFish& InFish);
	static bool IsFishFinite(const FFish& InFish);

	FSettings Settings;
	FStats Stats;
	FBox SwimBounds;
	FBox FoodArea;
	TArray<FAquariaSwimProfile> Profiles;
	TArray<FDerived> Derived;
	TArray<FAquariaSwimObstacle> Obstacles;
	TArray<FFish> Fish;
	/** Pellets in the tank, oldest first. */
	TArray<FPellet> Pellets;
	TArray<FQueuedPellet> PelletQueue;
	/** One shared roaming target per profile (used by schooling species). */
	TArray<FVector> SchoolTargets;
	TArray<double> SchoolRetargetSeconds;
	FRandomStream SchoolRandom;
	FRandomStream FoodRandom;
	uint32 NextPelletId = 1;
	uint32 BaseSeed = 0;
};
