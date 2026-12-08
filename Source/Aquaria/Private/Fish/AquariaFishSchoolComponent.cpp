#include "Fish/AquariaFishSchoolComponent.h"

#include "Aquaria.h"
#include "AquariaTankState.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CoreGlobals.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace AquariaFishSchoolComponentImpl
{
	const FLinearColor PelletColor(0.30f, 0.17f, 0.06f);
	/** Scale of pooled pellet instances that are not in use (effectively invisible). */
	constexpr double HiddenScale = 1.0e-4;
}

UAquariaFishSchoolComponent::UAquariaFishSchoolComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	BodyMesh = SphereFinder.Object;
	TailMesh = ConeFinder.Object;
	PelletMesh = SphereFinder.Object;
	ShapeMaterial = MaterialFinder.Object;
}

void UAquariaFishSchoolComponent::StartSchool(const FAquariaFishSchoolSetup& Setup)
{
	StopSchool();

	TArray<FAquariaSwimProfile> Profiles;
	Profiles.Reserve(Setup.Species.Num());
	for (const UAquariaSpeciesDefinition* Definition : Setup.Species)
	{
		Species.Add(Definition);
		Profiles.Add(Definition ? Definition->MakeSwimProfile() : FAquariaSwimProfile());
	}
	School.Configure(Setup.SwimBounds, Setup.FoodArea, MoveTemp(Profiles), Setup.Obstacles, Setup.Seed);

	FishBySpecies.SetNum(Species.Num());
	int32 Skipped = 0;
	auto AddOne = [this, &Skipped](const TPair<FGuid, int32>& Entry, bool bDead)
	{
		if (!Species.IsValidIndex(Entry.Value) || !Species[Entry.Value])
		{
			++Skipped;
			return;
		}
		const int32 FishIndex = School.AddFish(Entry.Key, Entry.Value);
		if (FishIndex == INDEX_NONE)
		{
			++Skipped;
			return;
		}
		FishBySpecies[Entry.Value].Add(FishIndex);
		if (bDead)
		{
			School.SetFishDead(Entry.Key, /*bAtRest*/ true);
		}
	};
	for (const TPair<FGuid, int32>& Entry : Setup.Fish)
	{
		AddOne(Entry, false);
	}
	for (const TPair<FGuid, int32>& Entry : Setup.DeadFish)
	{
		AddOne(Entry, true);
	}
	if (Skipped > 0)
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: %d fish are not shown (unknown species or more than %d fish)."), *GetPathName(), Skipped, School.GetSettings().MaxFish);
	}

	for (int32 Index = 0; Index < Species.Num(); ++Index)
	{
		const UAquariaSpeciesDefinition* Definition = Species[Index];
		const int32 Count = FishBySpecies[Index].Num();
		UStaticMesh* Art = Definition ? LoadArtMesh(*Definition) : nullptr;
		DrawnWithArt.Add(Art != nullptr);
		if (Art)
		{
			// The art (M39): one mesh per fish in its own material, bent by each instance's custom data.
			BodyInstances.Add(CreateInstances(TEXT("FishArt"), Index, Art, nullptr, Count, AquariaFishBodyPlan::ArtCustomDataCount));
			TailInstances.Add(nullptr);
		}
		else
		{
			BodyInstances.Add(Definition ? CreateInstances(TEXT("FishBodies"), Index, BodyMesh, &Definition->BodyColor, Count) : nullptr);
			TailInstances.Add(Definition ? CreateInstances(TEXT("FishTails"), Index, TailMesh, &Definition->FinColor, Count) : nullptr);
		}
	}
	PelletInstances = CreateInstances(TEXT("FoodPellets"), 0, PelletMesh, &AquariaFishSchoolComponentImpl::PelletColor, School.GetSettings().MaxPellets);
	ShownPellets = 0;

	bRunning = true;
	bReportedUpdateFailure = false;
	UpdateInstanceTransforms();
	SetComponentTickEnabled(true);
}

int32 UAquariaFishSchoolComponent::SetObstacles(const TArray<FAquariaSwimObstacle>& Obstacles)
{
	if (!bRunning)
	{
		return 0;
	}
	const int32 Moved = School.SetObstacles(Obstacles);
	UpdateInstanceTransforms();
	return Moved;
}

void UAquariaFishSchoolComponent::StopSchool()
{
	SetComponentTickEnabled(false);
	bRunning = false;
	DestroyInstances();
	Species.Reset();
	DrawnWithArt.Reset();
	bWroteArt = false;
	FishBySpecies.Reset();
	PelletRoundingCredits.Reset();
	EatenPelletCredit = 0.0;
	School = FAquariaFishSchoolSim();
	ShownPellets = 0;
	PelletInstanceUpdates = 0;
	bLoggedSkippedPellets = false;
}

int32 UAquariaFishSchoolComponent::ShowFeeding(const FAquariaFeedResult& Result, const FVector& DropPointLocal)
{
	if (!bRunning)
	{
		return 0;
	}
	const FAquariaFishSchoolSim::FFeedingPellets Feeding = MakeFeedingPellets(Result, FoodMgPerPellet, School.GetSettings().MaxPellets, &PelletRoundingCredits, &EatenPelletCredit);
	const int32 Shown = School.DropFeeding(DropPointLocal, FoodSpreadCm, Feeding);
	if (Shown < Feeding.Num() && !bLoggedSkippedPellets)
	{
		// A drawing limit, not a fault: the food is simulated whole. Said once a run; the stats count the rest.
		bLoggedSkippedPellets = true;
		UE_LOG(LogAquaria, Log, TEXT("%s: %d of a feeding's %d pellets are not shown (too much food in the tank at once: %d in the tank, %d waiting); from now on such pellets are only counted."),
			*GetPathName(), Feeding.Num() - Shown, Feeding.Num(), School.GetSettings().MaxPellets, School.GetSettings().MaxQueuedPellets);
	}
	UpdateInstanceTransforms();
	return Shown;
}

int32 UAquariaFishSchoolComponent::SyncWithTank(const FAquariaTankState& State, int32* OutNotJoined)
{
	if (OutNotJoined)
	{
		*OutNotJoined = 0;
	}
	if (!bRunning)
	{
		return 0;
	}
	int32 Changed = 0;
	const TArray<FAquariaFishSchoolSim::FFish>& Shown = School.GetFish();
	for (int32 Index = 0; Index < Shown.Num(); ++Index)
	{
		if (Shown[Index].bHidden)
		{
			continue;
		}
		const FGuid FishId = Shown[Index].FishId;
		if (const FAquariaFishState* Living = State.FindFish(FishId))
		{
			School.SetFishVigor(FishId, GetVigor(Living->Health, Living->Stress));
		}
		else if (State.FindDeadFish(FishId))
		{
			Changed += School.SetFishDead(FishId) ? 1 : 0;
		}
		else
		{
			Changed += School.HideFish(FishId) ? 1 : 0;
		}
	}
	// Fish the tank gained (bought, M21) join the school, each with a body and tail instance of its
	// species (or an instance of its art).
	for (const FAquariaFishState& Living : State.Fish)
	{
		if (School.FindFishIndex(Living.FishId) != INDEX_NONE)
		{
			continue;
		}
		const int32 SpeciesIndex = Species.IndexOfByPredicate([&Living](const TObjectPtr<const UAquariaSpeciesDefinition>& Definition) { return Definition && Definition->SpeciesId == Living.SpeciesId; });
		UInstancedStaticMeshComponent* Bodies = BodyInstances.IsValidIndex(SpeciesIndex) ? BodyInstances[SpeciesIndex].Get() : nullptr;
		UInstancedStaticMeshComponent* Tails = TailInstances.IsValidIndex(SpeciesIndex) ? TailInstances[SpeciesIndex].Get() : nullptr;
		if (!Bodies || (!Tails && !IsDrawnWithArt(SpeciesIndex)))
		{
			continue; // a species the school does not draw (the tank warns about those)
		}
		const int32 FishIndex = School.AddFish(Living.FishId, SpeciesIndex);
		if (FishIndex == INDEX_NONE)
		{
			if (OutNotJoined)
			{
				++*OutNotJoined;
			}
			continue;
		}
		School.SetFishVigor(Living.FishId, GetVigor(Living.Health, Living.Stress));
		FishBySpecies[SpeciesIndex].Add(FishIndex);
		const FTransform Hidden(FQuat::Identity, School.GetFoodArea().GetCenter(), FVector(AquariaFishSchoolComponentImpl::HiddenScale));
		Bodies->AddInstance(Hidden, /*bWorldSpace*/ false);
		if (Tails)
		{
			Tails->AddInstance(Hidden, /*bWorldSpace*/ false);
		}
		++Changed;
	}
	if (Changed > 0)
	{
		UpdateInstanceTransforms();
	}
	return Changed;
}

double UAquariaFishSchoolComponent::GetVigor(double Health, double Stress)
{
	const double SafeHealth = FMath::IsFinite(Health) ? FMath::Clamp(Health, 0.0, 1.0) : 1.0;
	const double SafeStress = FMath::IsFinite(Stress) ? FMath::Clamp(Stress, 0.0, 1.0) : 0.0;
	return SafeHealth * (1.0 - 0.5 * SafeStress);
}

FAquariaFishSchoolSim::FFeedingPellets UAquariaFishSchoolComponent::MakeFeedingPellets(const FAquariaFeedResult& Result, double MgPerPellet, int32 MaxPellets,
	TMap<FGuid, double>* InOutRoundingCredits, double* InOutEatenCredit)
{
	FAquariaFishSchoolSim::FFeedingPellets Feeding;
	if (!FMath::IsFinite(Result.FoodMg) || Result.FoodMg <= 0.0)
	{
		return Feeding;
	}
	const double PelletMg = FMath::Max(FMath::IsFinite(MgPerPellet) ? MgPerPellet : 5.0, 0.5);
	const int32 Cap = FMath::Max(MaxPellets, 1);
	const int32 Total = FMath::Clamp(FMath::CeilToInt32(FMath::Min(Result.FoodMg / PelletMg, static_cast<double>(Cap))), 1, Cap);

	// The eaten share goes to the fish that ate, in proportion to their meals; the rest is waste.
	// The eaten count is rounded with what earlier feedings' rounding left owed (at most half a
	// pellet either way, so the clamp only guards a caller's value).
	const double EatenShare = FMath::IsFinite(Result.EatenMg) ? FMath::Clamp(Result.EatenMg / Result.FoodMg, 0.0, 1.0) : 0.0;
	const double Carried = InOutEatenCredit && FMath::IsFinite(*InOutEatenCredit) ? *InOutEatenCredit : 0.0;
	const double OwedPellets = Total * EatenShare + Carried;
	const int32 EatenPellets = FMath::Clamp(FMath::RoundToInt32(OwedPellets), 0, Total);
	TArray<TPair<FGuid, double>> Meals;
	Meals.Reserve(Result.Meals.Num());
	bool bAnyoneAte = false;
	for (const FAquariaFishMeal& Meal : Result.Meals)
	{
		Meals.Emplace(Meal.FishId, Meal.EatenMg);
		bAnyoneAte = bAnyoneAte || (FMath::IsFinite(Meal.EatenMg) && Meal.EatenMg > 0.0);
	}
	int32 Allocated = 0;
	for (const TPair<FGuid, int32>& Allocation : FAquariaFishSchoolSim::AllocatePellets(Meals, EatenPellets, InOutRoundingCredits))
	{
		if (Allocation.Value > 0)
		{
			Feeding.MealPellets.Add(Allocation);
			Allocated += Allocation.Value;
		}
	}
	Feeding.WastePellets = Total - Allocated;
	if (InOutEatenCredit)
	{
		// When a fish ate, AllocatePellets hands out every eaten pellet, and the carry is what is
		// still owed. When none did (no meal), no meal pellet is shown and the carry stays as it
		// was, however much the result says was eaten.
		const double Remaining = OwedPellets - EatenPellets;
		*InOutEatenCredit = bAnyoneAte && FMath::IsFinite(Remaining) ? Remaining : Carried;
	}
	return Feeding;
}

FGuid UAquariaFishSchoolComponent::FindFishAlongWorldRay(const FVector& WorldOrigin, const FVector& WorldDirection, double MaxDistanceCm) const
{
	const FVector Direction = WorldDirection.GetSafeNormal();
	if (!bRunning || Direction.IsZero() || !FMath::IsFinite(MaxDistanceCm) || MaxDistanceCm <= 0.0)
	{
		return FGuid();
	}
	// The school simulates in this component's space (the fish instances are attached with no
	// offset), so the ray moves there; its far end moves too, which keeps the length right under scale.
	const FTransform& ToWorld = GetComponentTransform();
	const FVector LocalOrigin = ToWorld.InverseTransformPosition(WorldOrigin);
	const FVector LocalEnd = ToWorld.InverseTransformPosition(WorldOrigin + Direction * MaxDistanceCm);
	const FVector LocalRay = LocalEnd - LocalOrigin;
	const int32 Index = School.FindFishAlongRay(LocalOrigin, LocalRay, LocalRay.Size());
	return School.GetFish().IsValidIndex(Index) ? School.GetFish()[Index].FishId : FGuid();
}

const UAquariaSpeciesDefinition* UAquariaFishSchoolComponent::GetSpecies(int32 SpeciesIndex) const
{
	return Species.IsValidIndex(SpeciesIndex) ? Species[SpeciesIndex].Get() : nullptr;
}

const UInstancedStaticMeshComponent* UAquariaFishSchoolComponent::GetBodyInstances(int32 SpeciesIndex) const
{
	return BodyInstances.IsValidIndex(SpeciesIndex) ? BodyInstances[SpeciesIndex].Get() : nullptr;
}

const UInstancedStaticMeshComponent* UAquariaFishSchoolComponent::GetTailInstances(int32 SpeciesIndex) const
{
	return TailInstances.IsValidIndex(SpeciesIndex) ? TailInstances[SpeciesIndex].Get() : nullptr;
}

void UAquariaFishSchoolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bRunning)
	{
		return;
	}
	School.Tick(DeltaTime);
	UpdateInstanceTransforms();
}

void UAquariaFishSchoolComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSchool();
	Super::EndPlay(EndPlayReason);
}

UStaticMesh* UAquariaFishSchoolComponent::LoadArtMesh(const UAquariaSpeciesDefinition& Definition)
{
	if (Definition.Mesh.IsNull())
	{
		return nullptr;
	}
	UStaticMesh* Mesh = Definition.Mesh.Get();
	if (!Mesh && !MissingArt.Contains(Definition.Mesh.ToSoftObjectPath()))
	{
		Mesh = Definition.Mesh.LoadSynchronous();
		if (!Mesh)
		{
			MissingArt.Add(Definition.Mesh.ToSoftObjectPath());
			UE_LOG(LogAquaria, Warning, TEXT("%s: %s's mesh %s could not be loaded; its placeholder is drawn."), *GetPathName(), *Definition.SpeciesId.ToString(), *Definition.Mesh.ToString());
		}
	}
	return Mesh;
}

UInstancedStaticMeshComponent* UAquariaFishSchoolComponent::CreateInstances(const TCHAR* BaseName, int32 Index, UStaticMesh* Mesh, const FLinearColor* Color, int32 Count, int32 CustomDataFloats)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Mesh || !GetWorld())
	{
		return nullptr;
	}

	const FName Name = MakeUniqueObjectName(Owner, UInstancedStaticMeshComponent::StaticClass(), FName(*FString::Printf(TEXT("%s_%d"), BaseName, Index)));
	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Owner, Name, RF_Transient);
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetupAttachment(this);
	Instances->SetStaticMesh(Mesh);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetGenerateOverlapEvents(false);
	Instances->SetCanEverAffectNavigation(false);
	Instances->RegisterComponent();
	if (Color && ShapeMaterial)
	{
		if (UMaterialInstanceDynamic* ColorInstance = Instances->CreateDynamicMaterialInstance(0, ShapeMaterial))
		{
			ColorInstance->SetVectorParameterValue(TEXT("Color"), *Color);
		}
	}
	if (CustomDataFloats > 0)
	{
		Instances->SetNumCustomDataFloats(CustomDataFloats);
	}

	if (Count > 0)
	{
		TArray<FTransform> Initial;
		Initial.Init(FTransform(FQuat::Identity, School.GetFoodArea().GetCenter(), FVector(AquariaFishSchoolComponentImpl::HiddenScale)), Count);
		Instances->AddInstances(Initial, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ false, /*bUpdateNavigation*/ false);
	}
	return Instances;
}

void UAquariaFishSchoolComponent::DestroyInstances()
{
	auto Destroy = [](UInstancedStaticMeshComponent* Instances)
	{
		if (IsValid(Instances))
		{
			Instances->DestroyComponent();
		}
	};
	for (const TObjectPtr<UInstancedStaticMeshComponent>& Instances : BodyInstances)
	{
		Destroy(Instances);
	}
	for (const TObjectPtr<UInstancedStaticMeshComponent>& Instances : TailInstances)
	{
		Destroy(Instances);
	}
	Destroy(PelletInstances);
	BodyInstances.Reset();
	TailInstances.Reset();
	PelletInstances = nullptr;
}

bool UAquariaFishSchoolComponent::UpdateInstanceTransforms()
{
	using namespace AquariaFishSchoolComponentImpl;

	bool bAllUpdated = true;
	// The art's custom data keeps the last frame's values beside this frame's (for motion vectors):
	// only an update in a new frame makes this frame's values the last's.
	const bool bNewArtFrame = !bWroteArt || LastArtFrame != GFrameCounter;
	bool bWroteArtNow = false;
	const TArray<FAquariaFishSchoolSim::FFish>& AllFish = School.GetFish();
	for (int32 SpeciesIndex = 0; SpeciesIndex < Species.Num(); ++SpeciesIndex)
	{
		UInstancedStaticMeshComponent* Bodies = BodyInstances.IsValidIndex(SpeciesIndex) ? BodyInstances[SpeciesIndex].Get() : nullptr;
		UInstancedStaticMeshComponent* Tails = TailInstances.IsValidIndex(SpeciesIndex) ? TailInstances[SpeciesIndex].Get() : nullptr;
		const bool bArt = IsDrawnWithArt(SpeciesIndex);
		const TArray<int32>& Members = FishBySpecies[SpeciesIndex];
		if (!Bodies || (!Tails && !bArt) || Members.Num() == 0)
		{
			continue;
		}

		// The school's (sanitized) profile gives the shape, so the drawn fish matches the
		// clearances the school keeps from glass and obstacles.
		const AquariaFishBodyPlan::FShape Shape = School.GetProfiles()[SpeciesIndex].GetShape();
		BodyTransforms.Reset(Members.Num());
		TailTransforms.Reset(Members.Num());
		for (const int32 FishIndex : Members)
		{
			FTransform Body;
			FTransform Tail;
			if (AllFish[FishIndex].bHidden)
			{
				// Instances are never removed (they are indexed by school order): a hidden fish shrinks to nothing.
				Body = FTransform(FQuat::Identity, AllFish[FishIndex].Position, FVector(HiddenScale));
				Tail = Body;
			}
			else if (bArt)
			{
				// Each fish at its own share of the species' length (M43).
				Body = AquariaFishBodyPlan::ComputeArtTransform(Shape, AllFish[FishIndex].GetPose(), AquariaFishBodyPlan::GetIndividualSizeShare(AllFish[FishIndex].FishId));
			}
			else
			{
				AquariaFishBodyPlan::ComputeTransforms(Shape, AllFish[FishIndex].GetPose(), Body, Tail);
			}
			BodyTransforms.Add(Body);
			if (!bArt)
			{
				TailTransforms.Add(Tail);
			}
		}
		// Instance changes reach the renderer through the instance data manager, so the render
		// state need not be marked dirty (that would rebuild the scene proxy every frame).
		bAllUpdated &= Bodies->BatchUpdateInstancesTransforms(0, BodyTransforms, /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ false);
		if (bArt)
		{
			bAllUpdated &= UpdateArtCustomData(*Bodies, Members, Shape, bNewArtFrame);
			bWroteArtNow = true;
		}
		else
		{
			bAllUpdated &= Tails->BatchUpdateInstancesTransforms(0, TailTransforms, false, false, false);
		}
	}
	if (bWroteArtNow)
	{
		LastArtFrame = GFrameCounter;
		bWroteArt = true;
	}

	if (PelletInstances)
	{
		// Only the slots in use now or at the last update are rewritten: most of the time there
		// is no food, and then nothing is sent to the renderer.
		const TArray<FAquariaFishSchoolSim::FPellet>& Pellets = School.GetPellets();
		const int32 Capacity = PelletInstances->GetInstanceCount();
		const int32 ToShow = FMath::Min(Pellets.Num(), Capacity);
		const int32 ToWrite = FMath::Min(FMath::Max(ToShow, ShownPellets), Capacity);
		if (ToWrite > 0)
		{
			const FVector PelletScale(2.0 * School.GetSettings().PelletRadiusCm / AquariaFishBodyPlan::MeshSizeCm);
			const FTransform Hidden(FQuat::Identity, School.GetFoodArea().GetCenter(), FVector(HiddenScale));
			PelletTransforms.Reset(ToWrite);
			for (int32 Index = 0; Index < ToWrite; ++Index)
			{
				PelletTransforms.Add(Index < ToShow ? FTransform(FQuat::Identity, Pellets[Index].Position, PelletScale) : Hidden);
			}
			bAllUpdated &= PelletInstances->BatchUpdateInstancesTransforms(0, PelletTransforms, false, false, false);
			++PelletInstanceUpdates;
		}
		ShownPellets = ToShow;
	}

	if (!bAllUpdated && !bReportedUpdateFailure)
	{
		bReportedUpdateFailure = true;
		UE_LOG(LogAquaria, Error, TEXT("%s: updating fish or pellet instances failed; visuals may be stale."), *GetPathName());
	}
	return bAllUpdated;
}

bool UAquariaFishSchoolComponent::UpdateArtCustomData(UInstancedStaticMeshComponent& Instances, const TArray<int32>& Members, const AquariaFishBodyPlan::FShape& Shape, bool bNewFrame)
{
	using namespace AquariaFishBodyPlan;

	const int32 Count = Members.Num();
	if (Count == 0 || Instances.NumCustomDataFloats != ArtCustomDataCount || Instances.PerInstanceSMCustomData.Num() < Count * ArtCustomDataCount)
	{
		return false;
	}
	const TArray<FAquariaFishSchoolSim::FFish>& AllFish = School.GetFish();
	const TArray<float>& Old = Instances.PerInstanceSMCustomData;
	ArtCustomData.SetNumUninitialized(Count * ArtCustomDataCount);
	for (int32 Instance = 0; Instance < Count; ++Instance)
	{
		const FAquariaFishSchoolSim::FFish& Fish = AllFish[Members[Instance]];
		const float* Was = &Old[Instance * ArtCustomDataCount];
		float* Now = &ArtCustomData[Instance * ArtCustomDataCount];
		Now[ArtCustomDataPhase] = static_cast<float>(FMath::IsFinite(Fish.TailPhaseRad) ? Fish.TailPhaseRad : 0.0);
		Now[ArtCustomDataSwing] = static_cast<float>(GetArtSwingSine(Shape, Fish.bDead));
		Now[ArtCustomDataTone] = static_cast<float>(GetIndividualTone(Fish.FishId));
		// An instance never written (just made, or a fish that just joined) has all zeros: its last
		// frame is this one, so it does not seem to move from a straight pose.
		const bool bFresh = Was[ArtCustomDataPhase] == 0.0f && Was[ArtCustomDataSwing] == 0.0f && Was[ArtCustomDataPreviousPhase] == 0.0f && Was[ArtCustomDataPreviousSwing] == 0.0f;
		if (bFresh)
		{
			Now[ArtCustomDataPreviousPhase] = Now[ArtCustomDataPhase];
			Now[ArtCustomDataPreviousSwing] = Now[ArtCustomDataSwing];
		}
		else
		{
			Now[ArtCustomDataPreviousPhase] = bNewFrame ? Was[ArtCustomDataPhase] : Was[ArtCustomDataPreviousPhase];
			Now[ArtCustomDataPreviousSwing] = bNewFrame ? Was[ArtCustomDataSwing] : Was[ArtCustomDataPreviousSwing];
		}
	}
	// Like the transforms, the custom data reaches the renderer through the instance data manager.
	return Instances.SetCustomData(0, Count - 1, ArtCustomData, /*bMarkRenderStateDirty*/ false);
}
