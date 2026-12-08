#include "Tank/AquariaTankActor.h"

#include "Aquaria.h"
#include "AquariaStocking.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Room/AquariaRoomLayout.h"
#include "Components/StaticMeshComponent.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Effects/AquariaSand.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaEquipmentLook.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankIdentity.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFishView.h"
#include "UI/AquariaPriceView.h"
#include "UI/AquariaUnlockView.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Editor.h"
#include "Engine/Level.h"
#include "Misc/DataValidation.h"
#include "Misc/PackageName.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaTankActor"

namespace AquariaTankActorImpl
{
	/** Drawn parts (Start, End, RadiusCm) as capsules, for the feeder's clearance checks. */
	template <typename PartType>
	TArray<FAquariaSwimObstacle> PartCapsules(const TArray<PartType>& Parts)
	{
		TArray<FAquariaSwimObstacle> Capsules;
		for (const PartType& Part : Parts)
		{
			Capsules.Add({ Part.Start, Part.End, Part.RadiusCm });
		}
		return Capsules;
	}

	constexpr double MeshSizeCm = 100.0;
	constexpr double RimHeightCm = 2.0;
	constexpr double RimOverhangCm = 0.3;
	constexpr double WaterSurfaceThicknessCm = 0.3;
	/**
	 * The tank light's brightness per unit of light level, cd. Set on screen (M28): a planted light
	 * (level 1) gives the sand about 150 lux, some ten times the room's light (its sun is 10 lux), so
	 * a lit aquarium stands out of a dim room; the camera's exposure range suits it.
	 */
	constexpr float TankLightCandelasPerLevel = 30.0f;
	/** The tank light's emitting depth (across the bar), cm. */
	constexpr float TankLightSourceDepthCm = 8.0f;
	/** The fill light (M40): its emitting depth, how far in from the front glass and below the top it sits (cm), and its highlights' share. */
	constexpr float TankFillSourceDepthCm = 2.0f;
	constexpr double TankFillInsetCm = 1.0;
	constexpr float TankFillSpecularScale = 0.5f;
	/** The room light: how far in front of the glass and above the rim its middle hangs, how much wider than the aquarium and how tall it is (cm), its colour temperature and its highlights' share. */
	constexpr double RoomLightAheadCm = 150.0;
	constexpr double RoomLightAboveRimCm = 100.0;
	/**
	 * The room light's cone (full brightness inside the inner, none past the outer), degrees from its
	 * aim, and its size, cm. Wide: a cone fitted to the aquarium's front left the wall and the stand in
	 * view nearly dark.
	 */
	constexpr float RoomLightInnerConeDeg = 35.0f;
	constexpr float RoomLightOuterConeDeg = 70.0f;
	constexpr float RoomLightSourceRadiusCm = 30.0f;
	constexpr float RoomLightTemperatureK = 3500.0f;
	constexpr float RoomLightSpecularScale = 0.2f;
	// The setting's materials' parameters (M40, Scripts/Editor/BuildEffects.py).
	const TCHAR* const SandColorsParameter = TEXT("Albedo");
	const TCHAR* const SandNormalsParameter = TEXT("Normal");
	const TCHAR* const SandTileParameter = TEXT("TileCm");
	const TCHAR* const GlowParameter = TEXT("Glow");
	const TCHAR* const SandSideGlowParameter = TEXT("SideGlow");
	/** The backdrop's glow colour (M40): its clean colour, dimmed by an algae film in front of it. */
	const TCHAR* const GlowColorParameter = TEXT("GlowColor");
	const TCHAR* const BrightnessParameter = TEXT("Brightness");
	/** The bubbles' colour (the water effects draw them, M27). */
	const FLinearColor BubbleColor(0.85f, 0.92f, 0.95f);

	// Placeholder palette (linear colour).
	const FLinearColor FrameColor(0.02f, 0.02f, 0.022f);
	const FLinearColor SubstrateColor(0.62f, 0.52f, 0.36f);
	const FLinearColor BackPanelColor(0.006f, 0.02f, 0.04f);
	const FLinearColor StandColor(0.09f, 0.055f, 0.03f);
	/** The room's wall behind the aquarium: a soft grey the room light warms, how far behind the back glass and how tall, cm. */
	const FLinearColor RoomWallColor(0.24f, 0.235f, 0.225f);
	constexpr double RoomWallBehindCm = 25.0;
	constexpr double RoomWallHeightCm = 260.0;
	/** The room's floor: a warm wood, how far it reaches in front of the glass, and how far above the stand's foot (clear of the level's own floor), cm. */
	const FLinearColor RoomFloorColor(0.26f, 0.18f, 0.12f);
	constexpr double RoomFloorAheadCm = 600.0;
	constexpr double RoomFloorLiftCm = 1.0;
	/** How far the wall and the floor reach past each side of the aquarium's place in the room, cm. */
	constexpr double RoomBeyondPlaceCm = 400.0;
	const FLinearColor GlassColor(0.80f, 0.95f, 1.0f);
	const FLinearColor WaterSurfaceColor(0.45f, 0.75f, 0.85f);
	// How see-through the glass and the water's surface are (M28, M_AquariaGlass): straight on, and
	// at a grazing angle, where glass shows as glass and the surface as a sheen.
	constexpr float GlassOpacity = 0.05f;
	constexpr float GlassEdgeOpacity = 0.4f;
	constexpr float WaterSurfaceOpacity = 0.1f;
	constexpr float WaterSurfaceEdgeOpacity = 0.6f;
	// Algae (placeholder look until material work): a film tints the glass and back panel, green water the surface.
	const FLinearColor AlgaeGlassColor(0.36f, 0.55f, 0.22f);
	const FLinearColor AlgaeBackPanelColor(0.02f, 0.07f, 0.015f);
	const FLinearColor GreenWaterSurfaceColor(0.22f, 0.55f, 0.18f);
	// Tannins (placeholder look until the water material exists): tea-coloured water.
	const FLinearColor TintedWaterSurfaceColor(0.55f, 0.36f, 0.12f);
	/** How far a full coat moves the glass colour toward the algae colour (glass stays see-through). */
	constexpr float MaxGlassAlgaeTint = 0.7f;
	/** How much of the backdrop's glow a full coat on the glass hides (M40): the film is in front of it. */
	constexpr float MaxAlgaeGlowDimming = 0.7f;
	// Construction mode's translucent markers.
	const FLinearColor GhostValidColor(0.35f, 1.0f, 0.55f);
	const FLinearColor GhostInvalidColor(1.0f, 0.25f, 0.2f);
	const FLinearColor SelectionColor(0.55f, 0.85f, 1.0f);
	/** The selection marker is this much larger than the item, so it shows around it. */
	constexpr double SelectionMarkerScale = 1.08;

	FTransform BoxTransform(const FBox& Box)
	{
		return FTransform(FQuat::Identity, Box.GetCenter(), Box.GetSize() / MeshSizeCm);
	}

	/** The items one scape component draws: a definition's, in one art mesh (or in its shape when Art is null). */
	struct FScapePartKey
	{
		const UAquariaScapeItemDefinition* Definition = nullptr;
		UStaticMesh* Art = nullptr;
		int32 Variant = 0;

		bool operator==(const FScapePartKey& Other) const { return Definition == Other.Definition && Art == Other.Art && Variant == Other.Variant; }
		friend uint32 GetTypeHash(const FScapePartKey& Key)
		{
			return HashCombine(HashCombine(::GetTypeHash(Key.Definition), ::GetTypeHash(Key.Art)), ::GetTypeHash(Key.Variant));
		}
	};

	void ConfigurePrimitive(UPrimitiveComponent* Component)
	{
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
	}

	UStaticMeshComponent* CreateMesh(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Component = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(Mesh);
		Component->SetMaterial(0, Material);
		ConfigurePrimitive(Component);
		return Component;
	}

	UInstancedStaticMeshComponent* CreateInstancedMesh(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UInstancedStaticMeshComponent* Component = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(Mesh);
		Component->SetMaterial(0, Material);
		ConfigurePrimitive(Component);
		return Component;
	}

	void SetInstances(UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Transforms)
	{
		Component->ClearInstances();
		if (Transforms.Num() > 0)
		{
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ false, /*bUpdateNavigation*/ false);
		}
	}

	void SetColor(UPrimitiveComponent* Component, UMaterialInterface* Material, const FLinearColor& Color)
	{
		if (Component && Material)
		{
			if (UMaterialInstanceDynamic* Instance = Component->CreateDynamicMaterialInstance(0, Material))
			{
				Instance->SetVectorParameterValue(TEXT("Color"), Color);
			}
		}
	}

	/** Sets how see-through a material instance SetColor made with the glass material is (M28): straight on and at a grazing angle. */
	void SetOpacity(UPrimitiveComponent* Component, float Opacity, float EdgeOpacity)
	{
		if (UMaterialInstanceDynamic* Instance = Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr)
		{
			Instance->SetScalarParameterValue(TEXT("Opacity"), Opacity);
			Instance->SetScalarParameterValue(TEXT("EdgeOpacity"), EdgeOpacity);
		}
	}

	/** Sets a scalar parameter of a component's material instance (does nothing without one). */
	void UpdateScalar(UPrimitiveComponent* Component, const TCHAR* Parameter, float Value)
	{
		if (UMaterialInstanceDynamic* Instance = Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr)
		{
			Instance->SetScalarParameterValue(Parameter, Value);
		}
	}

	/** Changes the colour of a material instance SetColor made (does nothing before it). */
	void UpdateColor(UPrimitiveComponent* Component, const FLinearColor& Color)
	{
		if (UMaterialInstanceDynamic* Instance = Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr)
		{
			Instance->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}

	/** Sets another colour of a material instance SetColor made (does nothing before it, nor to a material without it). */
	void UpdateVector(UPrimitiveComponent* Component, const TCHAR* Parameter, const FLinearColor& Value)
	{
		if (UMaterialInstanceDynamic* Instance = Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr)
		{
			Instance->SetVectorParameterValue(Parameter, Value);
		}
	}

	/**
	 * Mixes all 128 bits of an id into a seed. HashCombine is documented as fixed for backward
	 * compatibility (HashCombineFast and GetTypeHash may change between engine versions).
	 */
	uint32 SeedFromId(const FGuid& Id)
	{
		return HashCombine(HashCombine(Id.A, Id.B), HashCombine(Id.C, Id.D));
	}

#if WITH_EDITOR
	/**
	 * A level whose file may still hold a tank that was deleted from it (cut, or moved away), with
	 * the name of the package that holds the tank there (the level's, or the tank's own with one
	 * file per actor). While its level is loaded, it stops being a source once that package is
	 * saved without the tank, or its file is about to be deleted (see PackageFileUpdated); one
	 * whose level is gone stays until that file is loaded again with the tank.
	 *
	 * A source is lost while its level is not in the editor's view: the level is gone (it left the
	 * editor before the deletion was saved, or went without being seen leaving; reloading or
	 * reverting the open map closes it first), a reload of its package is replacing it (a
	 * revision-control revert or the Content Browser's Reload of a sublevel: the old level is
	 * marked replaced before the new one loads), or it is not in an editor world (a level
	 * loaded only as an asset, by the local side of a diff, changelist validation or a script,
	 * which the editor would not see leave). Its file may still hold the tank. Loading that file
	 * again finds the source again (see AAquariaTankActor::PostLoad); the level found counts once
	 * it is in an editor world.
	 */
	struct FCutSource
	{
		TWeakObjectPtr<const ULevel> Level;
		FName PackageName;

		bool IsLost() const
		{
			const ULevel* SourceLevel = Level.Get();
			const UWorld* SourceWorld = SourceLevel ? SourceLevel->OwningWorld.Get() : nullptr;
			return !SourceWorld || SourceWorld->WorldType != EWorldType::Editor || SourceLevel->HasAnyFlags(RF_NewerVersionExists);
		}
		bool IsSameAs(const FCutSource& Other) const { return Level == Other.Level && PackageName == Other.PackageName; }
	};

	void AddSource(TArray<FCutSource>& Sources, const FCutSource& Source)
	{
		if (!Sources.ContainsByPredicate([&Source](const FCutSource& Known) { return Known.IsSameAs(Source); }))
		{
			Sources.Add(Source);
		}
	}

	bool HasLostSource(const TArray<FCutSource>& Sources)
	{
		return Sources.ContainsByPredicate([](const FCutSource& Source) { return Source.IsLost(); });
	}

	/**
	 * For each tank id, the levels whose files may still hold a tank with the id that was deleted
	 * from them in an editor world this session: the level a tank was cut from, and, for a tank a
	 * paste moved, the levels it was cut from before. A tank deleted again (cut again, or its
	 * paste undone) adds its level. Keyed by id, so the list follows the tank when reinstancing (a
	 * Blueprint compile, Live Coding) replaces it with a copy of itself, and is found again by the
	 * tank loaded from a file that held it. While a source is lost, a paste of the id makes a copy.
	 */
	TMap<FGuid, TArray<FCutSource>>& TankSources()
	{
		static TMap<FGuid, TArray<FCutSource>> Sources;
		return Sources;
	}

	/**
	 * Ids of tanks deleted in an editor world this session (and not brought back by undo) that a
	 * paste takes back. Cut-paste and Move to Level delete the tank before pasting it back, so a
	 * pasted tank whose id is here is the same tank moved and keeps its id (once). An id is not
	 * released while one of its sources is lost, and is forgotten when one is lost later (see
	 * LevelsLeaving) or a level file holding a tank with the id is loaded (see
	 * AAquariaTankActor::PostLoad).
	 */
	TSet<FGuid>& ReleasedEditorTankIds()
	{
		static TSet<FGuid> Ids;
		return Ids;
	}

	bool HasLostSource(const FGuid& Id)
	{
		const TArray<FCutSource>* Sources = TankSources().Find(Id);
		return Sources && HasLostSource(*Sources);
	}

	/**
	 * Whether Level holds a live tank with Id in the package PackageName (the level's, or with one
	 * file per actor the tank's own). With one file per actor, a tank pasted back into the same
	 * level gets a package of its own, so it does not keep a deleted tank's file.
	 */
	bool LevelHoldsTank(const ULevel& Level, const FGuid& Id, FName PackageName)
	{
		return Level.Actors.ContainsByPredicate([&Id, PackageName](const AActor* Actor)
		{
			const AAquariaTankActor* Tank = Cast<AAquariaTankActor>(Actor);
			return IsValid(Tank) && Tank->GetTankId() == Id && Tank->GetPackage()->GetFName() == PackageName;
		});
	}

	FDelegateHandle LevelRemovedHandle;
	FDelegateHandle WorldCleanupHandle;
	FDelegateHandle PackageSavedHandle;
	FDelegateHandle PackageDeletedHandle;

	/**
	 * Releases a deleted tank's id. The level it was deleted from joins the id's sources, next to
	 * any it was cut from before a paste moved it here. The editor's move buffer (a transient
	 * level that a cut or Move to Level passes tanks through when the selection spans several
	 * levels) is never saved, so it is never a source. Nor is a level whose tank was in a package
	 * of its own (one file per actor) that was never written: no file holds the tank there, and
	 * saving the level discards such a package without a save or deletion event, so nothing would
	 * ever settle it. (A level's own package counts even before its first save.) If one of the id's sources was lost (its
	 * level left the editor before the deletion was saved), the id is not released: a paste of the
	 * tank makes a copy. The sources stay listed either way, for when the file of a lost one is
	 * loaded again (see AAquariaTankActor::PostLoad).
	 */
	void ReleaseTankId(const AAquariaTankActor& Tank)
	{
		const FGuid Id = Tank.GetTankId();
		const UPackage* Package = Tank.GetPackage();
		const ULevel* Level = Tank.GetLevel();
		const bool bUnwrittenOwnPackage = Package && Level && Package != Level->GetPackage() && !FPackageName::DoesPackageExist(Package->GetName());
		if (Package && Package != GetTransientPackage() && !bUnwrittenOwnPackage)
		{
			AddSource(TankSources().FindOrAdd(Id), { Level, Package->GetFName() });
		}
		if (HasLostSource(Id))
		{
			ReleasedEditorTankIds().Remove(Id);
		}
		else
		{
			ReleasedEditorTankIds().Add(Id);
		}
	}

	/**
	 * A package was saved into its own file, or its file is about to be deleted (with one file per
	 * actor, saving a level deletes the files of the actors deleted from it): a level of that
	 * package that no longer holds a tank with an id in it stops being a source of the id, since
	 * the file no longer holds the tank. One that does (a tank loaded again with its file, see
	 * AAquariaTankActor::PostLoad) stays: the file still holds that tank. A source whose level is
	 * gone stays as well: it is found again only when its file loads with the tank, so a save
	 * under its name without that is not taken as the tank leaving the file (a paste stays a copy).
	 */
	void PackageFileUpdated(FName PackageName)
	{
		for (auto It = TankSources().CreateIterator(); It; ++It)
		{
			const FGuid& Id = It.Key();
			It.Value().RemoveAll([PackageName, &Id](const FCutSource& Source)
			{
				const ULevel* SourceLevel = Source.Level.Get();
				return SourceLevel && Source.PackageName == PackageName && !LevelHoldsTank(*SourceLevel, Id, PackageName);
			});
			if (It.Value().IsEmpty())
			{
				It.RemoveCurrent();
			}
		}
	}

	/**
	 * UPackage::PackageSavedWithContextEvent (sent only for a save that succeeded). Counts the
	 * saves a user makes: not autosaves (written elsewhere, with the package left dirty), cooking
	 * or other procedural saves, nor a copy saved into another package's file.
	 */
	void HandlePackageSaved(const FString& Filename, UPackage* Package, FObjectPostSaveContext SaveContext)
	{
		if (!Package || SaveContext.IsFromAutoSave() || SaveContext.IsProceduralSave() || SaveContext.IsCooking())
		{
			return;
		}
		FString SavedPackageName;
		if (FPackageName::TryConvertFilenameToLongPackageName(Filename, SavedPackageName) && FName(*SavedPackageName) == Package->GetFName())
		{
			PackageFileUpdated(Package->GetFName());
		}
	}

	/**
	 * FEditorDelegates::OnPackageDeleted: a package's file is about to be deleted. The editor
	 * broadcasts this before it deletes the file, and the deletion can still fail (see the
	 * one-file-per-actor limitation in Docs/TECHNICAL_ARCHITECTURE.md).
	 */
	void HandlePackageDeleted(UPackage* Package)
	{
		if (Package)
		{
			PackageFileUpdated(Package->GetFName());
		}
	}

	/**
	 * A level (Level), or every level of World (Level null), leaves the editor: its file keeps what
	 * was last saved. A source of it still listed was not saved without the tank since the
	 * deletion (that removes it, see PackageFileUpdated), so its file may still hold the tank: it
	 * becomes lost, and stays listed. A released id with a lost source (also one that went without
	 * being seen leaving) is forgotten: a later paste of its text makes a copy.
	 */
	void LevelsLeaving(const UWorld* World, const ULevel* Level)
	{
		for (TPair<FGuid, TArray<FCutSource>>& Entry : TankSources())
		{
			for (FCutSource& Source : Entry.Value)
			{
				const ULevel* SourceLevel = Source.Level.Get();
				if (SourceLevel && (Level ? SourceLevel == Level : SourceLevel->OwningWorld.Get() == World))
				{
					Source.Level.Reset();
				}
			}
		}
		for (auto It = ReleasedEditorTankIds().CreateIterator(); It; ++It)
		{
			if (HasLostSource(*It))
			{
				It.RemoveCurrent();
			}
		}
	}

	/** FWorldDelegates::OnWorldCleanup: every level of the world leaves the editor (a map closes). */
	void HandleWorldCleanup(UWorld* World, bool /*bSessionEnded*/, bool /*bCleanupResources*/)
	{
		LevelsLeaving(World, nullptr);
	}

	/**
	 * FWorldDelegates::LevelRemovedFromWorld. Hiding a sublevel in the editor reports it removed
	 * too, but an editor world keeps a hidden level in its levels (UWorld::RemoveFromWorld): it has
	 * not left, and a cut from it stands. UEditorLevelUtils::RemoveLevelFromWorld (the Levels
	 * panel's Remove Level) takes the level out of the world's levels before it reports the
	 * removal. Closing a map unloads its sublevels as hiding does; the world's cleanup
	 * (HandleWorldCleanup) then settles them with the rest of the world.
	 */
	void HandleLevelRemoved(ULevel* Level, UWorld* World)
	{
		if (Level && World && !World->IsGameWorld() && World->ContainsLevel(Level))
		{
			return;
		}
		LevelsLeaving(World, Level);
	}

	/** Whether another live tank in Tank's world uses Id. */
	bool IsTankIdUsedByAnotherTank(const AAquariaTankActor& Tank, const FGuid& Id)
	{
		const UWorld* World = Tank.GetWorld();
		for (TObjectIterator<AAquariaTankActor> It; It; ++It)
		{
			const AAquariaTankActor* Other = *It;
			if (Other != &Tank && IsValid(Other) && !Other->IsTemplate() && Other->GetWorld() == World && Other->GetTankId() == Id)
			{
				return true;
			}
		}
		return false;
	}

	/** Whether Tank is placed in an editor world (where ids are released and reclaimed). */
	bool IsInEditorWorld(const AAquariaTankActor& Tank)
	{
		const UWorld* World = Tank.GetWorld();
		return !Tank.IsTemplate() && World && World->WorldType == EWorldType::Editor;
	}

	/**
	 * Undo and redo delete a tank or bring it back without Destroyed() or PostEditImport, so the
	 * released ids follow the tank here: a tank that exists again is not released (pasting its
	 * text makes a copy), and one that undo removed is (pasting it back moves it). Undoing the
	 * paste of a moved tank releases it with the levels it was cut from as well as this one.
	 */
	void SyncReleasedTankId(const AAquariaTankActor& Tank)
	{
		const FGuid Id = Tank.GetTankId();
		if (!Id.IsValid() || !IsInEditorWorld(Tank))
		{
			return;
		}
		if (IsValid(&Tank))
		{
			ReleasedEditorTankIds().Remove(Id);
		}
		else if (!IsTankIdUsedByAnotherTank(Tank, Id))
		{
			ReleaseTankId(Tank);
		}
	}
#endif
}

void AquariaTankIdentity::StartupEditorHooks()
{
#if WITH_EDITOR
	using namespace AquariaTankActorImpl;
	if (!LevelRemovedHandle.IsValid())
	{
		LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddStatic(&HandleLevelRemoved);
		WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddStatic(&HandleWorldCleanup);
		PackageSavedHandle = UPackage::PackageSavedWithContextEvent.AddStatic(&HandlePackageSaved);
		PackageDeletedHandle = FEditorDelegates::OnPackageDeleted.AddStatic(&HandlePackageDeleted);
	}
#endif
}

void AquariaTankIdentity::ShutdownEditorHooks()
{
#if WITH_EDITOR
	using namespace AquariaTankActorImpl;
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	UPackage::PackageSavedWithContextEvent.Remove(PackageSavedHandle);
	FEditorDelegates::OnPackageDeleted.Remove(PackageDeletedHandle);
	LevelRemovedHandle.Reset();
	WorldCleanupHandle.Reset();
	PackageSavedHandle.Reset();
	PackageDeletedHandle.Reset();
#endif
}

#if WITH_EDITOR
bool AquariaTankIdentity::IsReleased(const FGuid& TankId)
{
	using namespace AquariaTankActorImpl;
	return ReleasedEditorTankIds().Contains(TankId) && !HasLostSource(TankId);
}
#endif

const float AAquariaTankActor::TankFillShare = 0.5f;
const float AAquariaTankActor::RoomLightCandelas = 150.0f;

void AAquariaTankActor::SetRoomLightOn(bool bOn)
{
	if (RoomLight)
	{
		RoomLight->SetVisibility(bOn);
	}
}
const float AAquariaTankActor::BackdropGlowPerLevel = 120.0f;
const float AAquariaTankActor::BubbleBrightnessInDark = 0.3f;
const float AAquariaTankActor::BubbleBrightnessPerLevel = 3.0f;
const float AAquariaTankActor::SandSideGlowPerLevel = 20.0f;

AAquariaTankActor::AAquariaTankActor()
{
	using namespace AquariaTankActorImpl;

	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MarkerMaterialFinder(TEXT("/Engine/EngineDebugMaterials/M_SimpleTranslucent.M_SimpleTranslucent"));
	CubeMesh = CubeFinder.Object;
	SphereMesh = SphereFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	ConeMesh = ConeFinder.Object;
	ShapeMaterial = ShapeMaterialFinder.Object;
	MarkerMaterial = MarkerMaterialFinder.Object;
	GlassMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaGlass.M_AquariaGlass")));
	SubstrateMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaSubstrate.M_AquariaSubstrate")));
	BackdropMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaBackdrop.M_AquariaBackdrop")));
	BubbleMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaBubble.M_AquariaBubble")));
	EquipmentMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaEquipment.M_AquariaEquipment")));

	TankRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TankRoot"));
	TankRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(TankRoot);

	FrameMesh = CreateInstancedMesh(this, TankRoot, TEXT("Frame"), CubeMesh, ShapeMaterial);
	SubstrateMesh = CreateMesh(this, TankRoot, TEXT("Substrate"), CubeMesh, ShapeMaterial);
	BackPanelMesh = CreateMesh(this, TankRoot, TEXT("BackPanel"), CubeMesh, ShapeMaterial);
	StandMesh = CreateInstancedMesh(this, TankRoot, TEXT("Stand"), CubeMesh, ShapeMaterial);
	// The stand is on a lighting channel no light uses (M42), so the tank's lights do not reach into
	// its open cabinet through the tank's floor: the fill light casts no shadows, and at Low nothing
	// does. Unlit by them it is as dark as the substrate's shadow left it at Epic.
	StandMesh->LightingChannels.bChannel0 = false;
	StandMesh->LightingChannels.bChannel1 = true;
	RoomWallMesh = CreateMesh(this, TankRoot, TEXT("RoomWall"), PlaneFinder.Object, ShapeMaterial);
	RoomWallMesh->LightingChannels.bChannel0 = false;
	RoomWallMesh->LightingChannels.bChannel1 = true;
	RoomWallMesh->SetCastShadow(false);
	RoomFloorMesh = CreateMesh(this, TankRoot, TEXT("RoomFloor"), PlaneFinder.Object, ShapeMaterial);
	RoomFloorMesh->LightingChannels.bChannel0 = false;
	RoomFloorMesh->LightingChannels.bChannel1 = true;
	RoomFloorMesh->SetCastShadow(false);
	ScapeRoundedPreview = CreateInstancedMesh(this, TankRoot, TEXT("ScapeRoundedPreview"), SphereMesh, ShapeMaterial);
	ScapeBlockPreview = CreateInstancedMesh(this, TankRoot, TEXT("ScapeBlockPreview"), CubeMesh, ShapeMaterial);
	ScapeCylinderPreview = CreateInstancedMesh(this, TankRoot, TEXT("ScapeCylinderPreview"), CylinderMesh, ShapeMaterial);
	ScapeConePreview = CreateInstancedMesh(this, TankRoot, TEXT("ScapeConePreview"), ConeMesh, ShapeMaterial);

	// Translucent material is not used with instanced meshes, so glass parts are single meshes.
	// The front glass is left out of the placeholder so it cannot haze the main view.
	// They take the glass material at run time (ApplyRuntimeMaterials).
	LeftGlassMesh = CreateMesh(this, TankRoot, TEXT("LeftGlass"), CubeMesh, MarkerMaterial);
	RightGlassMesh = CreateMesh(this, TankRoot, TEXT("RightGlass"), CubeMesh, MarkerMaterial);
	WaterSurfaceMesh = CreateMesh(this, TankRoot, TEXT("WaterSurface"), CubeMesh, MarkerMaterial);
	for (UStaticMeshComponent* Translucent : { LeftGlassMesh.Get(), RightGlassMesh.Get(), WaterSurfaceMesh.Get() })
	{
		Translucent->SetCastShadow(false);
	}

	Filter = CreateDefaultSubobject<UAquariaFilterComponent>(TEXT("Filter"));
	Filter->SetupAttachment(TankRoot);
	FilterPartsMesh = CreateInstancedMesh(this, Filter, TEXT("FilterParts"), CylinderMesh, ShapeMaterial);
	HeaterPartsMesh = CreateInstancedMesh(this, TankRoot, TEXT("HeaterParts"), CylinderMesh, ShapeMaterial);
	LightPartsMesh = CreateInstancedMesh(this, TankRoot, TEXT("LightParts"), CylinderMesh, ShapeMaterial);
	AirPumpPartsMesh = CreateInstancedMesh(this, TankRoot, TEXT("AirPumpParts"), CylinderMesh, ShapeMaterial);
	FeederPartsMesh = CreateInstancedMesh(this, TankRoot, TEXT("FeederParts"), CylinderMesh, ShapeMaterial);
	// Each part carries its look (M40), which the equipment material reads: DrawEquipmentLooks sets
	// the custom data's size with the looks. Not here: a map saved before M40 holds these meshes'
	// instances without custom data, which a size set here would warn about on every load.
	BubblesMesh = CreateInstancedMesh(this, TankRoot, TEXT("Bubbles"), SphereMesh, ShapeMaterial);
	BubblesMesh->SetCastShadow(false);
	BubblesMesh->SetReceivesDecals(false);
	MotesMesh = CreateInstancedMesh(this, TankRoot, TEXT("Motes"), SphereMesh, ShapeMaterial);
	MotesMesh->SetCastShadow(false);
	MotesMesh->SetReceivesDecals(false);
	CausticsDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("Caustics"));
	CausticsDecal->SetupAttachment(TankRoot);
	CausticsDecal->SetMobility(EComponentMobility::Movable);
	CausticsDecal->SetVisibility(false);
	WaterEffects = CreateDefaultSubobject<UAquariaWaterEffectsComponent>(TEXT("WaterEffects"));
	TankLight = CreateDefaultSubobject<URectLightComponent>(TEXT("TankLight"));
	TankLight->SetupAttachment(TankRoot);
	TankLight->SetMobility(EComponentMobility::Movable);
	// A rect light shines along its X axis: pitched down, it shines into the water.
	TankLight->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
	TankLight->SetIntensityUnits(ELightUnits::Candelas);
	TankLight->SetIntensity(0.0f);
	TankLight->SetVisibility(false);
	TankFillLight = CreateDefaultSubobject<URectLightComponent>(TEXT("TankFillLight"));
	TankFillLight->SetupAttachment(TankRoot);
	TankFillLight->SetMobility(EComponentMobility::Movable);
	TankFillLight->SetIntensityUnits(ELightUnits::Candelas);
	TankFillLight->SetIntensity(0.0f);
	TankFillLight->SetCastShadows(false);
	TankFillLight->SetAffectTranslucentLighting(false);
	TankFillLight->SetSpecularScale(TankFillSpecularScale);
	TankFillLight->SetVisibility(false);
	RoomLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("RoomLight"));
	RoomLight->SetupAttachment(TankRoot);
	RoomLight->SetMobility(EComponentMobility::Movable);
	RoomLight->SetIntensityUnits(ELightUnits::Candelas);
	RoomLight->SetIntensity(RoomLightCandelas);
	RoomLight->SetUseTemperature(true);
	RoomLight->SetTemperature(RoomLightTemperatureK);
	RoomLight->SetCastShadows(false);
	RoomLight->SetAffectTranslucentLighting(false);
	RoomLight->SetSpecularScale(RoomLightSpecularScale);
	// The tank's channel and the stand's (M42), so the cabinet shows in the room's light.
	RoomLight->SetLightingChannels(true, true, false);

	FishSchool = CreateDefaultSubobject<UAquariaFishSchoolComponent>(TEXT("FishSchool"));
	FishSchool->SetupAttachment(TankRoot);
}

// ---------------------------------------------------------------------------------------------
// Identity

void AAquariaTankActor::PostInitProperties()
{
	Super::PostInitProperties();
	// Templates (the class default, Blueprint and child-actor archetypes) never carry an id: a
	// template made from a placed tank (a Child Actor Component's template harvested from one)
	// would otherwise hand that tank's id to every tank spawned from it.
	if (IsTemplate())
	{
		TankId.Invalidate();
	}
}

void AAquariaTankActor::PostActorCreated()
{
	Super::PostActorCreated();
	// Every spawned tank is a new tank: editor placement, scripted and runtime spawns, and a tank
	// spawned with a live tank as its template (FActorSpawnParameters::Template), which copies that
	// tank's id along with its other properties. Templates that are archetypes carry no id.
	// Whoever spawns a tank to stand for an existing one sets the id afterwards: a paste imports
	// it from text (then PostEditImport decides), Blueprint reinstancing copies it from the old
	// tank, a deferred spawn sets it before FinishSpawning. A child actor (spawned by a Child
	// Actor Component) is spawned again whenever its parent is built, loaded or played, so it gets
	// a new id each time (validation warns about such tanks).
	TankId = FGuid::NewGuid();
}

void AAquariaTankActor::PostLoad()
{
	Super::PostLoad();
	if (IsTemplate())
	{
		TankId.Invalidate();
	}
	else if (!TankId.IsValid())
	{
		// A level saved before the id existed: derive an id from the actor's path, so it is the
		// same on every load until the level is saved with it.
		TankId = FGuid::NewDeterministicGuid(GetPathName());
		UE_LOG(LogAquaria, Warning, TEXT("%s was loaded without a TankId; using %s, derived from its path. Save the level to keep it."), *GetPathName(), *TankId.ToString());
	}
#if WITH_EDITOR
	// A level file that holds this tank was loaded in the editor. A deleted tank with the same id
	// is not free to move any more (its file may have been restored after its cut was saved, by a
	// revision-control revert for example), so a later paste of it makes a copy. And a source of
	// the id that was lost (its level left the editor before the tank's deletion was saved, or a
	// reload of this package is replacing it) is this file: it is found again, as this level, so
	// a save of the level without the tank drops it and the level leaving again loses it again.
	// The level counts only once it is in an editor world (see FCutSource): one loaded only as an
	// asset stays lost, since nothing would tell when it leaves. Not for a play-in-editor copy
	// (the same tank as the one in the editor), nor for a revision-control diff, which loads an
	// old revision of the level into a package of its own.
	using namespace AquariaTankActorImpl;
	const UWorld* World = GetWorld();
	const UPackage* Package = GetPackage();
	if (!IsTemplate() && TankId.IsValid() && !Package->HasAnyPackageFlags(PKG_PlayInEditor | PKG_ForDiffing) && !(World && World->IsGameWorld()))
	{
		ReleasedEditorTankIds().Remove(TankId);
		if (TArray<FCutSource>* Sources = TankSources().Find(TankId))
		{
			for (FCutSource& Source : *Sources)
			{
				if (Source.IsLost() && Source.PackageName == Package->GetFName())
				{
					Source.Level = GetLevel();
				}
			}
		}
	}
#endif
}

void AAquariaTankActor::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	// A PIE copy is the same tank. So is a pasted tank PostEditImport found to be moved: the
	// editor's paste (UUnrealEdEngine::PasteActors) calls this after PostEditImport (see
	// MovedTankId). Any other copy is a different tank.
	bool bSameTank = DuplicateMode == EDuplicateMode::PIE;
#if WITH_EDITOR
	bSameTank = bSameTank || (MovedTankId.IsValid() && TankId == MovedTankId);
	MovedTankId.Invalidate();
#endif
	if (IsTemplate())
	{
		TankId.Invalidate();
	}
	else if (!bSameTank)
	{
		TankId = FGuid::NewGuid();
	}
}

void AAquariaTankActor::Destroyed()
{
#if WITH_EDITOR
	using namespace AquariaTankActorImpl;

	// Remember the id of a tank deleted in the editor: if it is pasted back (cut-paste, Move to
	// Level), it is the same tank (see PostEditImport). Not while another tank in the world
	// carries the id on: reinstancing (a Blueprint compile, Live Coding) replaces a tank with a
	// copy of itself and then destroys the old one. Not for a child actor either: it is never
	// pasted (its text is not exported) and gets a new id each time it is spawned.
	if (TankId.IsValid() && !IsChildActor() && IsInEditorWorld(*this) && !IsTankIdUsedByAnotherTank(*this, TankId))
	{
		ReleaseTankId(*this);
	}
#endif
	Super::Destroyed();
}

#if WITH_EDITOR
void AAquariaTankActor::PostEditImport()
{
	using namespace AquariaTankActorImpl;

	Super::PostEditImport();
	// A template imported from text (the template of a pasted Child Actor Component) gets no id.
	if (IsTemplate())
	{
		TankId.Invalidate();
		MovedTankId.Invalidate();
		return;
	}
	// The editor's paste calls this twice for each pasted actor: the first call decides, and the
	// second (and the PostDuplicate that follows) keep the decision (see MovedTankId).
	if (MovedTankId.IsValid() && TankId == MovedTankId)
	{
		return;
	}
	// Copy-paste, Ctrl+D and Alt-drag import a copy while the original still exists: a new tank.
	// Cut-paste and Move to Level delete the original first, so its id was released: the same
	// tank, moved. A second paste of the same text is a copy again. A released id that a live
	// tank in this world uses is a copy too, and so is one whose source level was lost since (it
	// went without being seen leaving, so its file may still hold the tank). A moved tank keeps
	// the id's sources: they stay its sources if it is deleted again.
	const bool bReleased = TankId.IsValid() && ReleasedEditorTankIds().Remove(TankId) > 0;
	const bool bMoved = bReleased && !HasLostSource(TankId) && !IsTankIdUsedByAnotherTank(*this, TankId);
	MovedTankId = bMoved ? TankId : FGuid();
	if (!bMoved)
	{
		// The old id stays with the tank it was copied from (and its sources with it).
		TankId = FGuid::NewGuid();
	}
}

void AAquariaTankActor::PostEditUndo()
{
	Super::PostEditUndo();
	AquariaTankActorImpl::SyncReleasedTankId(*this);
}

void AAquariaTankActor::PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation)
{
	// The transaction calls one of the two overloads, never both.
	Super::PostEditUndo(TransactionAnnotation);
	AquariaTankActorImpl::SyncReleasedTankId(*this);
}

bool AAquariaTankActor::AssignTankIdFromData(const FGuid& NewTankId)
{
	const UWorld* World = GetWorld();
	if (!NewTankId.IsValid() || IsTemplate() || !World || World->WorldType != EWorldType::Editor)
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: AssignTankIdFromData needs a valid id and a tank placed in an editor world."), *GetPathName());
		return false;
	}
	if (AquariaTankActorImpl::IsTankIdUsedByAnotherTank(*this, NewTankId))
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: tank id %s is already used by another tank in this world."), *GetPathName(), *NewTankId.ToString());
		return false;
	}
	// A live tank's id is never released (a later paste of a deleted tank's text is a copy).
	AquariaTankActorImpl::ReleasedEditorTankIds().Remove(NewTankId);
	if (TankId != NewTankId)
	{
		// TankId is non-transactional (undo never brings back an old id), so no Modify(). Where
		// the tank was moved from stays listed under its old id: files that may hold the tank
		// hold it with that id.
		TankId = NewTankId;
		MarkPackageDirty();
	}
	return true;
}

#endif

bool AAquariaTankActor::AssignSpawnedTankId(const FGuid& NewTankId)
{
	UWorld* World = GetWorld();
	if (!NewTankId.IsValid() || IsTemplate() || HasActorBegunPlay() || !World || !World->IsGameWorld())
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: AssignSpawnedTankId needs a valid id and a tank spawned in a game world that has not begun play."), *GetName());
		return false;
	}
	for (TActorIterator<AAquariaTankActor> It(World); It; ++It)
	{
		if (*It != this && It->GetTankId() == NewTankId)
		{
			UE_LOG(LogAquaria, Error, TEXT("%s: tank id %s is already used by %s."), *GetName(), *NewTankId.ToString(), *It->GetName());
			return false;
		}
	}
	TankId = NewTankId;
	bSpawnedByRoom = true;
	return true;
}

#if WITH_EDITOR
EDataValidationResult AAquariaTankActor::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (IsTemplate())
	{
		return Result;
	}
	TArray<FString> Errors;
	TArray<FString> Warnings;
	ValidateConfiguration(Errors, Warnings);
	if (!TankId.IsValid())
	{
		Errors.Add(TEXT("The tank has no TankId."));
	}
	else if (AquariaTankActorImpl::IsTankIdUsedByAnotherTank(*this, TankId))
	{
		Errors.Add(FString::Printf(TEXT("Another tank in this world uses TankId %s."), *TankId.ToString()));
	}
	for (const FString& Warning : Warnings)
	{
		Context.AddWarning(FText::FromString(Warning));
	}
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	if (Errors.Num() > 0)
	{
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif

// ---------------------------------------------------------------------------------------------
// Lifecycle

void AAquariaTankActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateLayout();
}

void AAquariaTankActor::BeginPlay()
{
	Super::BeginPlay();
	UpdateLayout();
	ApplyRuntimeMaterials();
	StartSimulation();
	RefreshScape();
}

void AAquariaTankActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSimulation(EndPlayReason == EEndPlayReason::Destroyed);
	Super::EndPlay(EndPlayReason);
}

bool AAquariaTankActor::ValidateConfiguration(TArray<FString>& OutErrors, TArray<FString>& OutWarnings) const
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const bool bValid = AquariaTankSetup::Validate(Setup, Filter ? Filter->FilterModel.Get() : nullptr, OutErrors, OutWarnings, Simulation ? &Simulation->GetTuning() : nullptr);
	if (!GetActorScale3D().Equals(FVector::OneVector, 1e-3))
	{
		OutWarnings.Add(FString::Printf(TEXT("The tank actor is scaled (%s). Size tanks with Setup.Geometry and keep the scale at 1: the camera limits ignore the scale."), *GetActorScale3D().ToString()));
	}
	if (IsChildActor())
	{
		OutWarnings.Add(TEXT("The tank is spawned by a Child Actor Component, so it gets a new id each time it is spawned (when its parent is built, loaded or played) and its state cannot be kept from one session to the next. Place tanks in the level directly."));
	}
	return bValid;
}

void AAquariaTankActor::StartSimulation()
{
	ConfigurationErrors.Reset();
	ConfigurationWarnings.Reset();
	ValidateConfiguration(ConfigurationErrors, ConfigurationWarnings);

	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation)
	{
		ConfigurationErrors.Add(TEXT("This world has no simulation subsystem."));
	}
	if (!TankId.IsValid())
	{
		ConfigurationErrors.Add(TEXT("The tank has no id."));
	}
	// A bought tank's state is bought or loaded before the room spawns its actor (M23): a fresh one
	// would start at game time 0, out of step with the room's tanks, so none is built for it.
	if (bSpawnedByRoom && Simulation && TankId.IsValid() && !Simulation->FindTank(TankId))
	{
		ConfigurationErrors.Add(TEXT("The room spawned this tank, but the simulation holds no state for it."));
	}
	for (const FString& Warning : ConfigurationWarnings)
	{
		if (bSpawnedByRoom)
		{
			UE_LOG(LogAquaria, Log, TEXT("%s: %s"), *GetName(), *Warning);
		}
		else
		{
			UE_LOG(LogAquaria, Warning, TEXT("%s: %s"), *GetName(), *Warning);
		}
	}
	if (ConfigurationErrors.Num() > 0)
	{
		for (const FString& Error : ConfigurationErrors)
		{
			UE_LOG(LogAquaria, Error, TEXT("%s: %s"), *GetName(), *Error);
		}
		UE_LOG(LogAquaria, Error, TEXT("%s does not run in the simulation until these problems are fixed."), *GetName());
		return;
	}

	const UAquariaFilterModelDefinition& Model = *Filter->FilterModel;
	const FAquariaSimTuning* Tuning = &Simulation->GetTuning();
	FGuid Id = TankId;
	const FAquariaTankState* State = Simulation->AcquireTank(Id, this, [this, &Id, &Model, Tuning]() { return AquariaTankSetup::BuildInitialState(Id, Setup, Model, Tuning); });
	if (!State && !bSpawnedByRoom)
	{
		// Another tank in this world already uses the id (e.g. a copy made outside the editor).
		Id = FGuid::NewGuid();
		const FString Message = FString::Printf(TEXT("Tank id %s is already in use; this tank runs under a temporary id this session and will not be saved."), *TankId.ToString());
		UE_LOG(LogAquaria, Error, TEXT("%s: %s"), *GetName(), *Message);
		ConfigurationWarnings.Add(Message);
		State = Simulation->AcquireTank(Id, this, [this, &Id, &Model, Tuning]() { return AquariaTankSetup::BuildInitialState(Id, Setup, Model, Tuning); }, false);
		bUsingSessionId = State != nullptr;
	}
	if (!State)
	{
		ConfigurationErrors.Add(TEXT("The simulation refused the tank."));
		UE_LOG(LogAquaria, Error, TEXT("%s: the simulation refused the tank."), *GetName());
		return;
	}
	ActiveTankId = Id;
	TankFedHandle = Simulation->OnTankFed.AddUObject(this, &AAquariaTankActor::HandleTankFed);
	TankReplacedHandle = Simulation->OnTankReplaced.AddUObject(this, &AAquariaTankActor::HandleTankReplaced);
	ScapeChangedHandle = Simulation->OnScapeChanged.AddUObject(this, &AAquariaTankActor::HandleScapeChanged);
	TankSteppedHandle = Simulation->OnTankStepped.AddUObject(this, &AAquariaTankActor::HandleTankStepped);
	TankChangedHandle = Simulation->OnTankChanged.AddUObject(this, &AAquariaTankActor::HandleTankChanged);
	TakeScapeFromSetupIfNeeded();
	SyncPlantsWithCatalog();
	SyncSpeciesWithContent();
	SendObjectives();
	SyncClimateWithSetup();
	TakeHeatersFromSetupIfNeeded();
	TakeLightsAndAirFromSetupIfNeeded();
	TakeFeedersFromSetupIfNeeded();
	TakeLivesFromModelsIfNeeded();
	DrawFilter();
	DrawHeater();
	DrawLightAndAir();
	DrawFeeder();
	if (const FAquariaTankState* Current = Simulation->FindTank(ActiveTankId))
	{
		StartFishSchool(*Current);
		UpdateAlgaeLook(*Current, true);
		UpdateLightAndAirLook(*Current, true);
		StartSounds(*Current);
		StartWaterEffects(*Current);
	}
}

void AAquariaTankActor::StartWaterEffects(const FAquariaTankState& State)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!WaterEffects || !Simulation)
	{
		return;
	}
	WaterEffects->SetTargets(MotesMesh, BubblesMesh, CausticsDecal);
	WaterEffects->StartEffects(AquariaTankActorImpl::SeedFromId(ActiveTankId), GetWaterEffectsPlaces(), AquariaWaterEffects::ComputeEffects(State, Simulation->GetTuning()));
}

void AAquariaTankActor::UpdateWaterEffects(const FAquariaTankState& State, bool bPlace)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!WaterEffects || !WaterEffects->IsStarted() || !Simulation)
	{
		return;
	}
	const FAquariaWaterEffectLevels Levels = AquariaWaterEffects::ComputeEffects(State, Simulation->GetTuning());
	if (bPlace)
	{
		WaterEffects->PlaceEffects(GetWaterEffectsPlaces(), Levels);
	}
	else
	{
		WaterEffects->ApplyLevels(Levels);
	}
}

FAquariaWaterEffectsPlaces AAquariaTankActor::GetWaterEffectsPlaces() const
{
	FAquariaWaterEffectsPlaces Places;
	Places.Water = Setup.Geometry.GetWaterBox();
	const FAquariaAirPumpLayout AirLayout = GetAirPumpLayout();
	Places.bHasStone = !AirLayout.IsEmpty();
	Places.Stone = AirLayout.Stone;
	Places.bStoneInTube = AirLayout.bDrivesFilter;
	// The filter returns its water along the top, away from its own end of the tank's length (Y).
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	Places.TopFlowDirection = !FilterLayout.Parts.IsEmpty() && FilterLayout.CanisterCenter.Y > Places.Water.GetCenter().Y ? -1.0 : 1.0;
	return Places;
}

void AAquariaTankActor::StartSounds(const FAquariaTankState& State)
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	if (!Sounds)
	{
		Sounds = NewObject<UAquariaTankSoundscape>(this, MakeUniqueObjectName(this, UAquariaTankSoundscape::StaticClass(), TEXT("Sounds")), RF_Transient);
		Sounds->SetupAttachment(TankRoot);
		Sounds->RegisterComponent();
	}
	Sounds->ApplyLevels(AquariaTankSounds::ComputeLevels(State));
	Sounds->StartSounds(AquariaTankActorImpl::SeedFromId(ActiveTankId), GetSoundPlaces());
}

FAquariaTankSoundPlaces AAquariaTankActor::GetSoundPlaces() const
{
	FAquariaTankSoundPlaces Places;
	Places.Water = Setup.Geometry.GetWaterBox().GetCenter();
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	Places.Filter = FilterLayout.Parts.IsEmpty() ? Places.Water : FilterLayout.CanisterCenter;
	const FAquariaAirPumpLayout AirLayout = GetAirPumpLayout();
	Places.Air = AirLayout.IsEmpty() ? Places.Water : AirLayout.Stone;
	const FAquariaFeederLayout FeederLayout = GetFeederLayout();
	Places.Feeder = FeederLayout.IsEmpty() ? Places.Water : FeederLayout.DrumCenter;
	return Places;
}

void AAquariaTankActor::TakeScapeFromSetupIfNeeded()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || !State->bScapeFromSetup)
	{
		return;
	}
	ScapeHistory.Clear();
	const TMap<FName, FAquariaPlantSpec> PlantSpecs = Setup.ScapeCatalog ? Setup.ScapeCatalog->GetPlantSpecs() : TMap<FName, FAquariaPlantSpec>();
	if (Simulation->SetScape(ActiveTankId, AquariaTankSetup::BuildScapeItems(ActiveTankId, Setup), PlantSpecs, Setup.InitialPlantFullness))
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank had no saved aquascape (an older save), so it starts with the setup's."), *GetName());
	}
	else
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the setup's aquascape could not be given to the loaded tank."), *GetName());
	}
}

void AAquariaTankActor::SyncPlantsWithCatalog()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || !ActiveTankId.IsValid() || !Setup.ScapeCatalog)
	{
		return;
	}
	int32 Added = 0;
	const int32 Changed = Simulation->SyncPlants(ActiveTankId, Setup.ScapeCatalog->GetPlantSpecs(), Setup.InitialPlantFullness, Setup.ScapeCatalog->GetNonPlantIds(), &Added);
	if (Changed == INDEX_NONE)
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the simulation refused the catalog's plant specs (the log says why)."), *GetName());
		return;
	}
	if (Added > 0)
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: %d plant(s) of the aquascape had no growth state (a save made before plants grew); they start %.0f%% grown."),
			*GetName(), Added, 100.0 * Setup.InitialPlantFullness);
	}
	if (Changed > Added)
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: %d plant(s) took new values from the content, or stopped being plants."), *GetName(), Changed - Added);
	}
}

void AAquariaTankActor::SyncSpeciesWithContent()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || !ActiveTankId.IsValid())
	{
		return;
	}
	TArray<FAquariaTankSpecies> Entries;
	for (const UAquariaSpeciesDefinition* Species : GetKnownSpecies())
	{
		Entries.Add(Species->MakeTankSpecies());
	}
	const int32 Changed = Simulation->SetSpecies(ActiveTankId, Entries);
	if (Changed == INDEX_NONE)
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the simulation refused the content's species values (the log says why); the tank keeps the species values it had."), *GetName());
	}
	else if (Changed > 0)
	{
		UE_LOG(LogAquaria, Verbose, TEXT("%s: %d species took new values from the content."), *GetName(), Changed);
	}
}

void AAquariaTankActor::SendObjectives()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || !Setup.ObjectiveCatalog)
	{
		return;
	}
	if (!Simulation->SetObjectiveCatalog(*Setup.ObjectiveCatalog))
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the simulation refused objective catalog %s (the log says why); the game keeps the objectives it had."),
			*GetName(), *Setup.ObjectiveCatalog->GetName());
	}
}

void AAquariaTankActor::SyncClimateWithSetup()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || !ActiveTankId.IsValid())
	{
		return;
	}
	const double LossWPerK = AquariaTankSetup::GetHeatLossWPerK(Setup.Geometry, Simulation->GetTuning());
	if (Simulation->SetClimate(ActiveTankId, Setup.Room, LossWPerK))
	{
		UE_LOG(LogAquaria, Verbose, TEXT("%s: the tank took the setup's room (%g degC, +/- %g) and a heat loss of %.1f W/K."), *GetName(), Setup.Room.MeanTemperatureC, Setup.Room.DailySwingC, LossWPerK);
	}
}

void AAquariaTankActor::TakeHeatersFromSetupIfNeeded()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || !State->bHeatersFromSetup)
	{
		return;
	}
	TArray<FAquariaHeaterState> Heaters;
	if (Setup.HeaterModel)
	{
		FAquariaHeaterState Heater = AquariaTankSetup::BuildHeater(ActiveTankId, Setup);
		Heater.InstalledAtSimSeconds = State->SimTimeSeconds;
		Heaters.Add(Heater);
	}
	if (Simulation->SetHeaters(ActiveTankId, Heaters))
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank had no heaters saved (an older save), so it gets the setup's (%d)."), *GetName(), Heaters.Num());
		// Older saves had no heater to keep clear of: the equipment panel names what is in its way.
		for (const FText& ItemName : GetItemsCrowdingHeater())
		{
			UE_LOG(LogAquaria, Warning, TEXT("%s: the loaded aquascape's %s stands within %g cm of the heater given to it."), *GetName(), *ItemName.ToString(), AquariaHeaterLayout::ClearanceCm);
		}
	}
	else
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the setup's heater could not be given to the loaded tank."), *GetName());
	}
}

const UAquariaHeaterDefinition* AAquariaTankActor::FindHeaterDefinition(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	if (const UAquariaHeaterDefinition* Found = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindHeater(ModelId) : nullptr)
	{
		return Found;
	}
	return Setup.HeaterModel && Setup.HeaterModel->GetEquipmentId() == ModelId ? Setup.HeaterModel.Get() : nullptr;
}

FName AAquariaTankActor::GetInstalledHeaterModelId() const
{
	const FAquariaTankState* State = GetSimulationState();
	if (State && !State->bHeatersFromSetup)
	{
		return State->Heaters.IsEmpty() ? NAME_None : State->Heaters[0].ModelId;
	}
	return Setup.HeaterModel ? Setup.HeaterModel->GetEquipmentId() : NAME_None;
}

const UAquariaHeaterDefinition* AAquariaTankActor::GetInstalledHeaterModel() const
{
	return FindHeaterDefinition(GetInstalledHeaterModelId());
}

FAquariaHeaterLayout AAquariaTankActor::GetHeaterLayout() const
{
	return AquariaHeaterLayout::Compute(Setup.Geometry, GetInstalledHeaterModel());
}

void AAquariaTankActor::DrawHeater()
{
	using namespace AquariaTankActorImpl;

	DrawnHeaterModelId = GetInstalledHeaterModelId();
	const UAquariaHeaterDefinition* Model = FindHeaterDefinition(DrawnHeaterModelId);
	TArray<FTransform> Parts;
	TArray<FAquariaPartLook> Looks;
	TArray<EAquariaPartArt> Arts;
	for (const FAquariaHeaterPart& Part : AquariaHeaterLayout::Compute(Setup.Geometry, Model).Parts)
	{
		Parts.Add(Part.ToCylinderTransform());
		Looks.Add(AquariaEquipmentLook::ForHeater(Part.Kind, Model ? Model->BodyColor : FrameColor));
		Arts.Add(AquariaEquipmentArt::ForHeater(Part.Kind));
	}
	DrawEquipmentParts(EAquariaEquipmentDrawing::Heater, HeaterPartsMesh, Parts, Looks, Arts, Model ? Model->BodyColor : FrameColor, Model != nullptr);
}

bool AAquariaTankActor::CanFitHeater(const UAquariaHeaterDefinition& Model, FText& OutReason) const
{
	const FAquariaTankGeometry& Geometry = Setup.Geometry;
	const double WaterDepth = Geometry.WaterLevelCm - Geometry.SubstrateDepthCm;
	const double NeededDepth = AquariaHeaterLayout::GetMinWaterDepthCm(Model);
	if (WaterDepth < NeededDepth - AquariaTankFit::ToleranceCm)
	{
		OutReason = FText::Format(LOCTEXT("HeaterTooLong", "{0} is too long for this tank: it needs {1} cm of water above the substrate; the tank has {2} cm."),
			Model.DisplayName, FText::AsNumber(FMath::CeilToInt(NeededDepth)), FText::AsNumber(FMath::FloorToInt(WaterDepth)));
		return false;
	}
	TArray<FString> Problems;
	if (!AquariaHeaterLayout::CheckFits(Geometry, Model, GetFilterLayout(), Problems))
	{
		OutReason = FText::Format(LOCTEXT("HeaterDoesNotFit", "{0} does not fit this tank beside the filter."), Model.DisplayName);
		return false;
	}
	// The air stone and its airline keep clear of the heater too (as the setup's validation checks).
	const TArray<FAquariaSwimObstacle> HeaterObstacles = AquariaHeaterLayout::Compute(Geometry, &Model).Obstacles;
	if (!AquariaAirPumpLayout::IsClearOf(GetAirPumpLayout().Obstacles, HeaterObstacles))
	{
		OutReason = FText::Format(LOCTEXT("HeaterAirStone", "{0} would stand against the air stone's airline."), Model.DisplayName);
		return false;
	}
	if (!IsClearOfFeeder(AquariaTankActorImpl::PartCapsules(AquariaHeaterLayout::Compute(Geometry, &Model).Parts)))
	{
		OutReason = FText::Format(LOCTEXT("HeaterFeeder", "{0}'s cable would run against the feeder on the back rim."), Model.DisplayName);
		return false;
	}
	const TArray<FText> Crowding = GetItemsCrowding(HeaterObstacles);
	if (!Crowding.IsEmpty())
	{
		OutReason = FText::Format(LOCTEXT("HeaterBlocked", "{0} stands where {1} would go (left side glass, near the back). Move it first."), Crowding[0], Model.DisplayName);
		return false;
	}
	return true;
}

TArray<FText> AAquariaTankActor::GetItemsCrowdingHeater() const
{
	return GetItemsCrowding(GetHeaterLayout().Obstacles);
}

TArray<FText> AAquariaTankActor::GetItemsCrowding(const TArray<FAquariaSwimObstacle>& HeaterObstacles) const
{
	TArray<FText> Names;
	if (HeaterObstacles.IsEmpty())
	{
		return Names;
	}
	for (const FAquariaScapeItemState& Item : GetScapeItems())
	{
		const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
		if (!Definition)
		{
			continue;
		}
		TArray<FAquariaSwimObstacle> ItemObstacles;
		AquariaScapePlacement::AppendObstacles(*Definition, Item, ItemObstacles);
		if (!AquariaHeaterLayout::IsClearOf(HeaterObstacles, ItemObstacles))
		{
			Names.Add(Definition->DisplayName);
		}
	}
	return Names;
}

TArray<const UAquariaSpeciesDefinition*> AAquariaTankActor::GetKnownSpecies() const
{
	TArray<const UAquariaSpeciesDefinition*> Known;
	auto Add = [&Known](const UAquariaSpeciesDefinition* Species)
	{
		if (Species && !Known.ContainsByPredicate([Species](const UAquariaSpeciesDefinition* Each) { return Each->SpeciesId == Species->SpeciesId; }))
		{
			Known.Add(Species);
		}
	};
	for (const FAquariaStockingEntry& Entry : Setup.Stocking)
	{
		Add(Entry.Species);
	}
	if (Setup.SpeciesCatalog)
	{
		for (const UAquariaSpeciesDefinition* Species : Setup.SpeciesCatalog->Species)
		{
			Add(Species);
		}
	}
	return Known;
}

const UAquariaSpeciesDefinition* AAquariaTankActor::FindOfferedSpecies(FName SpeciesId) const
{
	if (Setup.SpeciesCatalog)
	{
		return Setup.SpeciesCatalog->FindSpecies(SpeciesId);
	}
	for (const FAquariaStockingEntry& Entry : Setup.Stocking)
	{
		if (Entry.Species && Entry.Species->SpeciesId == SpeciesId)
		{
			return Entry.Species;
		}
	}
	return nullptr;
}

bool AAquariaTankActor::BuyFish(FName SpeciesId, int32 Count, FText& OutReason)
{
	OutReason = FText::GetEmpty();
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		OutReason = LOCTEXT("BuyFishNotRunning", "This aquarium is not running, so it takes no fish.");
		return false;
	}
	const UAquariaSpeciesDefinition* Species = FindOfferedSpecies(SpeciesId);
	if (!Species)
	{
		OutReason = FText::Format(LOCTEXT("BuyFishNotOffered", "{0} is not a species this aquarium offers."), FText::FromName(SpeciesId));
		return false;
	}
	const FText Name = Species->CommonName.IsEmpty() ? FText::FromName(SpeciesId) : Species->CommonName;
	if (Count < 1)
	{
		OutReason = FText::Format(LOCTEXT("BuyFishNone", "Choose how many {0} to buy."), Name);
		return false;
	}
	const int32 Room = AquariaStocking::GetRoomForFish(*State);
	if (Count > Room)
	{
		OutReason = AquariaEncyclopediaView::NoRoomReason(Room);
		return false;
	}
	const FText Label = FText::Format(LOCTEXT("BuyFishLabel", "{0} x {1}"), Name, Count);
	if (!AquariaEconomy::IsValidPrice(static_cast<double>(Species->PriceCoins) * Count))
	{
		OutReason = AquariaEncyclopediaView::OverPriceLimitReason();
		return false;
	}
	TArray<FGuid> Added;
	if (!BuySwap(*Simulation, Label, Species->PriceCoins * Count, Species->Unlock, [&]()
		{
			Added = Simulation->AddTankFish(ActiveTankId, SpeciesId, Count);
			return Added.Num() == Count;
		}, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("BuyFishFailed", "The aquarium could not take the {0} (the log says why)."), Name);
		}
		return false;
	}
	UE_LOG(LogAquaria, Verbose, TEXT("%s: bought %d fish of %s."), *GetName(), Added.Num(), *SpeciesId.ToString());
	return true;
}

bool AAquariaTankActor::RehomeFish(const FGuid& FishId, FText& OutReason)
{
	OutReason = FText::GetEmpty();
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		OutReason = LOCTEXT("RehomeNotRunning", "This aquarium is not running.");
		return false;
	}
	const FAquariaFishState* Fish = State->FindFish(FishId);
	if (!Fish)
	{
		OutReason = State->FindDeadFish(FishId)
			? LOCTEXT("RehomeDead", "That fish has died: take the dead fish out instead.")
			: LOCTEXT("RehomeUnknown", "That fish is not in this aquarium.");
		return false;
	}
	// No one takes a sick fish, so a dying one cannot be moved out to spare the day its death.
	if (!AquariaStocking::CanRehome(*Fish, Simulation->GetTuning()))
	{
		OutReason = AquariaFishView::TooWeakToRehome(LOCTEXT("ThatFish", "That fish"), Simulation->GetTuning());
		return false;
	}
	return Simulation->RemoveTankFish(ActiveTankId, FishId);
}

bool AAquariaTankActor::BuySwap(UAquariaSimulationSubsystem& Simulation, const FText& Name, int32 PriceCoins, const FAquariaUnlockRule& Unlock, TFunctionRef<bool()> Swap, FText& OutReason) const
{
	OutReason = FText::GetEmpty();
	// Locked content is not sold (M20): the panels show what unlocks it.
	const FAquariaUnlockView Lock = AquariaUnlockView::Make(Unlock, &Simulation.GetProgression(), Simulation.GetObjectiveCatalog());
	if (!Lock.bUnlocked)
	{
		OutReason = FText::Format(LOCTEXT("SwapLocked", "{0} is locked. {1}"), Name, Lock.Reason);
		return false;
	}
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, Name, PriceCoins, ActiveTankId);
	switch (Simulation.Buy(Charge, Swap))
	{
	case EAquariaPurchaseResult::Done:
		return true;
	case EAquariaPurchaseResult::CannotAfford:
		OutReason = AquariaPriceView::ShortOfCoins(Name, PriceCoins, Simulation.GetEconomy().Funds);
		return false;
	default:
		return false; // the caller says the tank could not take it
	}
}

bool AAquariaTankActor::ReplaceHeater(FName ModelId, FText& OutReason)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || State->Heaters.IsEmpty())
	{
		OutReason = LOCTEXT("NoHeaterToReplace", "This tank has no heater to replace.");
		return false;
	}
	const UAquariaHeaterDefinition* Model = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindHeater(ModelId) : nullptr;
	if (!Model)
	{
		OutReason = LOCTEXT("HeaterNotOffered", "That heater is not offered for this tank.");
		return false;
	}
	if (!CanFitHeater(*Model, OutReason))
	{
		return false;
	}
	const FGuid HeaterId = State->Heaters[0].HeaterId;
	const FGuid PartId = HeaterId;
	if (!BuySwap(*Simulation, Model->DisplayName, Model->PriceCoins, Model->Unlock, [&]() { return Simulation->ReplaceHeater(ActiveTankId, PartId, Model->Spec); }, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("HeaterRefused", "The tank could not take {0}."), Model->DisplayName);
		}
		return false;
	}
	// OnTankChanged redrew the heater and moved the fish's obstacles (HandleTankChanged).
	return true;
}

// ---------------------------------------------------------------------------------------------
// Lights and air pumps (M13)

void AAquariaTankActor::TakeLightsAndAirFromSetupIfNeeded()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		return;
	}
	const double Now = State->SimTimeSeconds;
	if (State->bLightsFromSetup)
	{
		TArray<FAquariaLightState> Lights = AquariaTankSetup::BuildLights(ActiveTankId, Setup);
		for (FAquariaLightState& Light : Lights)
		{
			Light.InstalledAtSimSeconds = Now;
		}
		if (Simulation->SetLights(ActiveTankId, Lights))
		{
			UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank had no lights saved (an older save), so it gets the setup's (%d)."), *GetName(), Lights.Num());
		}
		else
		{
			UE_LOG(LogAquaria, Error, TEXT("%s: the setup's light could not be given to the loaded tank."), *GetName());
		}
	}
	State = Simulation->FindTank(ActiveTankId);
	if (State && State->bAirPumpsFromSetup)
	{
		TArray<FAquariaAirPumpState> AirPumps = AquariaTankSetup::BuildAirPumps(ActiveTankId, Setup);
		for (FAquariaAirPumpState& Pump : AirPumps)
		{
			Pump.InstalledAtSimSeconds = Now;
		}
		if (Simulation->SetAirPumps(ActiveTankId, AirPumps))
		{
			UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank had no air pumps saved (an older save), so it gets the setup's (%d)."), *GetName(), AirPumps.Num());
			// Older saves had no air stone to keep clear of: the equipment panel names what is in its way.
			for (const FText& ItemName : GetItemsCrowdingAirStone())
			{
				UE_LOG(LogAquaria, Warning, TEXT("%s: the loaded aquascape's %s stands within %g cm of the air stone given to it."), *GetName(), *ItemName.ToString(), AquariaAirPumpLayout::ClearanceCm);
			}
		}
		else
		{
			UE_LOG(LogAquaria, Error, TEXT("%s: the setup's air pump could not be given to the loaded tank."), *GetName());
		}
	}
}

const UAquariaLightDefinition* AAquariaTankActor::FindLightDefinition(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	if (const UAquariaLightDefinition* Found = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindLight(ModelId) : nullptr)
	{
		return Found;
	}
	return Setup.LightModel && Setup.LightModel->GetEquipmentId() == ModelId ? Setup.LightModel.Get() : nullptr;
}

FName AAquariaTankActor::GetInstalledLightModelId() const
{
	const FAquariaTankState* State = GetSimulationState();
	if (State && !State->bLightsFromSetup)
	{
		return State->Lights.IsEmpty() ? NAME_None : State->Lights[0].ModelId;
	}
	return Setup.LightModel ? Setup.LightModel->GetEquipmentId() : NAME_None;
}

const UAquariaLightDefinition* AAquariaTankActor::GetInstalledLightModel() const
{
	return FindLightDefinition(GetInstalledLightModelId());
}

FAquariaLightLayout AAquariaTankActor::GetLightLayout() const
{
	return AquariaLightLayout::Compute(Setup.Geometry, GetInstalledLightModel());
}

bool AAquariaTankActor::CanFitLight(const UAquariaLightDefinition& Model, FText& OutReason) const
{
	TArray<FString> Problems;
	if (!AquariaLightLayout::CheckFits(Setup.Geometry, Model, Problems))
	{
		OutReason = FText::Format(LOCTEXT("LightTooLong", "{0} is longer than this tank is wide ({1} cm)."), Model.DisplayName,
			FText::AsNumber(FMath::FloorToInt(Setup.Geometry.InteriorWidthCm + 2.0 * Setup.Geometry.GlassThicknessCm)));
		return false;
	}
	if (!IsClearOfFeeder(AquariaTankActorImpl::PartCapsules(AquariaLightLayout::Compute(Setup.Geometry, &Model).Parts)))
	{
		OutReason = FText::Format(LOCTEXT("LightFeeder", "{0} would lie against the feeder on the back rim."), Model.DisplayName);
		return false;
	}
	return true;
}

bool AAquariaTankActor::ReplaceLight(FName ModelId, FText& OutReason)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || State->Lights.IsEmpty())
	{
		OutReason = LOCTEXT("NoLightToReplace", "This tank has no light to replace.");
		return false;
	}
	const UAquariaLightDefinition* Model = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindLight(ModelId) : nullptr;
	if (!Model)
	{
		OutReason = LOCTEXT("LightNotOffered", "That light is not offered for this tank.");
		return false;
	}
	if (!CanFitLight(*Model, OutReason))
	{
		return false;
	}
	const FGuid PartId = State->Lights[0].LightId;
	if (!BuySwap(*Simulation, Model->DisplayName, Model->PriceCoins, Model->Unlock, [&]() { return Simulation->ReplaceLight(ActiveTankId, PartId, Model->Spec); }, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("LightRefused", "The tank could not take {0}."), Model->DisplayName);
		}
		return false;
	}
	return true; // OnTankChanged redrew it (HandleTankChanged).
}

const UAquariaAirPumpDefinition* AAquariaTankActor::FindAirPumpDefinition(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	if (const UAquariaAirPumpDefinition* Found = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindAirPump(ModelId) : nullptr)
	{
		return Found;
	}
	return Setup.AirPumpModel && Setup.AirPumpModel->GetEquipmentId() == ModelId ? Setup.AirPumpModel.Get() : nullptr;
}

FName AAquariaTankActor::GetInstalledAirPumpModelId() const
{
	const FAquariaTankState* State = GetSimulationState();
	if (State && !State->bAirPumpsFromSetup)
	{
		return State->AirPumps.IsEmpty() ? NAME_None : State->AirPumps[0].ModelId;
	}
	return Setup.AirPumpModel ? Setup.AirPumpModel->GetEquipmentId() : NAME_None;
}

const UAquariaAirPumpDefinition* AAquariaTankActor::GetInstalledAirPumpModel() const
{
	return FindAirPumpDefinition(GetInstalledAirPumpModelId());
}

FAquariaAirPumpLayout AAquariaTankActor::GetAirPumpLayout() const
{
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	return AquariaAirPumpLayout::Compute(Setup.Geometry, GetInstalledAirPumpModel(), &FilterLayout);
}

bool AAquariaTankActor::CanFitAirPump(const UAquariaAirPumpDefinition& Model, FText& OutReason) const
{
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	const TArray<EAquariaAirPumpFitProblem> Problems = AquariaAirPumpLayout::GetFitProblems(Setup.Geometry, Model, FilterLayout, GetHeaterLayout().Obstacles);
	if (!Problems.IsEmpty())
	{
		switch (Problems[0])
		{
		case EAquariaAirPumpFitProblem::Glass:
			OutReason = FText::Format(LOCTEXT("AirPumpGlass", "{0}'s air stone is too long for this tank."), Model.DisplayName);
			break;
		case EAquariaAirPumpFitProblem::FilterPipes:
			OutReason = FText::Format(LOCTEXT("AirPumpPipes", "{0}'s air stone would stand against the filter in the water."), Model.DisplayName);
			break;
		case EAquariaAirPumpFitProblem::FilterBody:
			OutReason = FText::Format(LOCTEXT("AirPumpHangOn", "{0}'s airline would run against the filter hanging on the back of the tank."), Model.DisplayName);
			break;
		case EAquariaAirPumpFitProblem::Heater:
			OutReason = FText::Format(LOCTEXT("AirPumpHeater", "{0}'s air stone would stand against the heater."), Model.DisplayName);
			break;
		default:
			OutReason = FText::Format(LOCTEXT("AirPumpCanister", "{0} does not fit on the stand's shelf beside the filter's canister."), Model.DisplayName);
			break;
		}
		return false;
	}
	const FAquariaAirPumpLayout NewLayout = AquariaAirPumpLayout::Compute(Setup.Geometry, &Model, &FilterLayout);
	if (!IsClearOfFeeder(AquariaTankActorImpl::PartCapsules(NewLayout.Parts)))
	{
		OutReason = FText::Format(LOCTEXT("AirPumpFeeder", "{0}'s airline would run against the feeder on the back rim."), Model.DisplayName);
		return false;
	}
	const TArray<FAquariaSwimObstacle> Obstacles = NewLayout.Obstacles;
	for (const FAquariaScapeItemState& Item : GetScapeItems())
	{
		const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
		TArray<FAquariaSwimObstacle> ItemObstacles;
		if (Definition)
		{
			AquariaScapePlacement::AppendObstacles(*Definition, Item, ItemObstacles);
		}
		if (Definition && !AquariaAirPumpLayout::IsClearOf(Obstacles, ItemObstacles))
		{
			OutReason = FText::Format(LOCTEXT("AirStoneBlocked", "{0} stands where {1}'s air stone would go (back glass, right of the middle). Move it first."), Definition->DisplayName, Model.DisplayName);
			return false;
		}
	}
	return true;
}

TArray<FText> AAquariaTankActor::GetItemsCrowdingAirStone() const
{
	TArray<FText> Names;
	const TArray<FAquariaSwimObstacle> Obstacles = GetAirPumpLayout().Obstacles;
	if (Obstacles.IsEmpty())
	{
		return Names;
	}
	for (const FAquariaScapeItemState& Item : GetScapeItems())
	{
		const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
		if (!Definition)
		{
			continue;
		}
		TArray<FAquariaSwimObstacle> ItemObstacles;
		AquariaScapePlacement::AppendObstacles(*Definition, Item, ItemObstacles);
		if (!AquariaAirPumpLayout::IsClearOf(Obstacles, ItemObstacles))
		{
			Names.Add(Definition->DisplayName);
		}
	}
	return Names;
}

bool AAquariaTankActor::ReplaceAirPump(FName ModelId, FText& OutReason)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || State->AirPumps.IsEmpty())
	{
		OutReason = LOCTEXT("NoAirPumpToReplace", "This tank has no air pump to replace.");
		return false;
	}
	const UAquariaAirPumpDefinition* Model = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindAirPump(ModelId) : nullptr;
	if (!Model)
	{
		OutReason = LOCTEXT("AirPumpNotOffered", "That air pump is not offered for this tank.");
		return false;
	}
	if (!CanFitAirPump(*Model, OutReason))
	{
		return false;
	}
	const FGuid PartId = State->AirPumps[0].AirPumpId;
	if (!BuySwap(*Simulation, Model->DisplayName, Model->PriceCoins, Model->Unlock, [&]() { return Simulation->ReplaceAirPump(ActiveTankId, PartId, Model->Spec); }, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("AirPumpRefused", "The tank could not take {0}."), Model->DisplayName);
		}
		return false;
	}
	return true; // OnTankChanged redrew it and moved the fish's obstacles (HandleTankChanged).
}

// ---------------------------------------------------------------------------------------------
// Automatic feeder (M15)

void AAquariaTankActor::TakeFeedersFromSetupIfNeeded()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || !State->bFeedersFromSetup)
	{
		return;
	}
	// The setup's feeder was checked against the setup's equipment; the save's may have been
	// swapped since (filter types came before feeders), so it must fit beside what is installed.
	TArray<FAquariaFeederState> Feeders;
	FText Reason;
	if (Setup.FeederModel && !CanFitFeeder(*Setup.FeederModel, Reason))
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: the loaded tank had no feeders saved (an older save), and the setup's feeder does not fit beside its equipment now (%s), so it has none."),
			*GetName(), *Reason.ToString());
	}
	else
	{
		Feeders = AquariaTankSetup::BuildFeeders(ActiveTankId, Setup);
	}
	for (FAquariaFeederState& Feeder : Feeders)
	{
		Feeder.InstalledAtSimSeconds = State->SimTimeSeconds;
	}
	if (Simulation->SetFeeders(ActiveTankId, Feeders))
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank had no feeders saved (an older save), so it gets the setup's (%d)."), *GetName(), Feeders.Num());
	}
	else
	{
		UE_LOG(LogAquaria, Error, TEXT("%s: the setup's feeder could not be given to the loaded tank."), *GetName());
	}
}

void AAquariaTankActor::TakeLivesFromModelsIfNeeded()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || !State->bLivesFromModels)
	{
		return;
	}
	// A model the catalog no longer offers gives no life: that part does not wear.
	int32 Unknown = 0;
	const bool bTaken = Simulation->TakeEquipmentLives(ActiveTankId, [this, &Unknown](EAquariaEquipmentKind Kind, FName ModelId) -> double
	{
		double Life = -1.0;
		switch (Kind)
		{
		case EAquariaEquipmentKind::Filter:
			if (const UAquariaFilterModelDefinition* Model = FindFilterDefinition(ModelId)) { Life = Model->Spec.PumpLifeHours; }
			break;
		case EAquariaEquipmentKind::Heater:
			if (const UAquariaHeaterDefinition* Model = FindHeaterDefinition(ModelId)) { Life = Model->Spec.LifeHours; }
			break;
		case EAquariaEquipmentKind::AirPump:
			if (const UAquariaAirPumpDefinition* Model = FindAirPumpDefinition(ModelId)) { Life = Model->Spec.LifeHours; }
			break;
		case EAquariaEquipmentKind::Feeder:
			if (const UAquariaFeederDefinition* Model = FindFeederDefinition(ModelId)) { Life = Model->Spec.LifeFeedings; }
			break;
		default:
			return 0.0;
		}
		Unknown += Life < 0.0 ? 1 : 0;
		return FMath::Max(Life, 0.0);
	});
	if (bTaken)
	{
		UE_LOG(LogAquaria, Log, TEXT("%s: the loaded tank's equipment did not wear (an older save): each part now has its model's life, as new%s."),
			*GetName(), Unknown > 0 ? *FString::Printf(TEXT(" (%d not in the catalog, which do not wear)"), Unknown) : TEXT(""));
	}
}

const UAquariaFeederDefinition* AAquariaTankActor::FindFeederDefinition(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	if (const UAquariaFeederDefinition* Found = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindFeeder(ModelId) : nullptr)
	{
		return Found;
	}
	return Setup.FeederModel && Setup.FeederModel->GetEquipmentId() == ModelId ? Setup.FeederModel.Get() : nullptr;
}

FName AAquariaTankActor::GetInstalledFeederModelId() const
{
	const FAquariaTankState* State = GetSimulationState();
	if (State && !State->bFeedersFromSetup)
	{
		return State->Feeders.IsEmpty() ? NAME_None : State->Feeders[0].ModelId;
	}
	return Setup.FeederModel ? Setup.FeederModel->GetEquipmentId() : NAME_None;
}

const UAquariaFeederDefinition* AAquariaTankActor::GetInstalledFeederModel() const
{
	return FindFeederDefinition(GetInstalledFeederModelId());
}

FAquariaFeederLayout AAquariaTankActor::GetFeederLayout() const
{
	return AquariaFeederLayout::Compute(Setup.Geometry, GetInstalledFeederModel());
}

FVector AAquariaTankActor::GetFeederDropPointLocal() const
{
	const FAquariaFeederLayout Layout = GetFeederLayout();
	return Layout.IsEmpty() ? GetFeedingPointLocal() : Layout.DropPoint;
}

bool AAquariaTankActor::IsClearOfFeeder(const TArray<FAquariaSwimObstacle>& Parts) const
{
	const FAquariaFeederLayout Layout = GetFeederLayout();
	return Layout.IsEmpty() || AquariaFeederLayout::IsClearOf(Layout, Parts);
}

void AAquariaTankActor::DrawFeeder()
{
	using namespace AquariaTankActorImpl;

	DrawnFeederModelId = GetInstalledFeederModelId();
	const UAquariaFeederDefinition* Model = FindFeederDefinition(DrawnFeederModelId);
	TArray<FTransform> Parts;
	TArray<FAquariaPartLook> Looks;
	TArray<EAquariaPartArt> Arts;
	for (const FAquariaFeederPart& Part : AquariaFeederLayout::Compute(Setup.Geometry, Model).Parts)
	{
		Parts.Add(Part.ToCylinderTransform());
		Looks.Add(AquariaEquipmentLook::ForFeeder(Part.Kind, Model ? Model->BodyColor : FrameColor));
		Arts.Add(AquariaEquipmentArt::ForFeeder(Part.Kind));
	}
	DrawEquipmentParts(EAquariaEquipmentDrawing::Feeder, FeederPartsMesh, Parts, Looks, Arts, Model ? Model->BodyColor : FrameColor, Model != nullptr);
}

bool AAquariaTankActor::CanFitFeeder(const UAquariaFeederDefinition& Model, FText& OutReason) const
{
	const FAquariaLightLayout Light = GetLightLayout();
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	const FAquariaHeaterLayout Heater = GetHeaterLayout();
	const FAquariaAirPumpLayout Air = GetAirPumpLayout();
	const TArray<EAquariaFeederFitProblem> Problems = AquariaFeederLayout::GetFitProblems(Setup.Geometry, Model, &Light, &FilterLayout, &Heater, &Air);
	if (Problems.IsEmpty())
	{
		return true;
	}
	switch (Problems[0])
	{
	case EAquariaFeederFitProblem::Rim:
		OutReason = FText::Format(LOCTEXT("FeederRim", "{0}'s drum does not fit on this tank's back rim."), Model.DisplayName);
		break;
	case EAquariaFeederFitProblem::Light:
		OutReason = FText::Format(LOCTEXT("FeederLight", "{0} would stand against the light bar."), Model.DisplayName);
		break;
	case EAquariaFeederFitProblem::Filter:
		OutReason = FText::Format(LOCTEXT("FeederFilter", "{0} would stand against the filter's pipes."), Model.DisplayName);
		break;
	case EAquariaFeederFitProblem::Heater:
		OutReason = FText::Format(LOCTEXT("FeederHeater", "{0} would stand against the heater's cable."), Model.DisplayName);
		break;
	default:
		OutReason = FText::Format(LOCTEXT("FeederAirPump", "{0} would stand against the air pump's airline."), Model.DisplayName);
		break;
	}
	return false;
}

bool AAquariaTankActor::ReplaceFeeder(FName ModelId, FText& OutReason)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || State->Feeders.IsEmpty())
	{
		OutReason = LOCTEXT("NoFeederToReplace", "This tank has no feeder to replace.");
		return false;
	}
	const UAquariaFeederDefinition* Model = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindFeeder(ModelId) : nullptr;
	if (!Model)
	{
		OutReason = LOCTEXT("FeederNotOffered", "That feeder is not offered for this tank.");
		return false;
	}
	if (!CanFitFeeder(*Model, OutReason))
	{
		return false;
	}
	const FGuid PartId = State->Feeders[0].FeederId;
	if (!BuySwap(*Simulation, Model->DisplayName, Model->PriceCoins, Model->Unlock, [&]() { return Simulation->ReplaceFeeder(ActiveTankId, PartId, Model->Spec); }, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("FeederRefused", "The tank could not take {0}."), Model->DisplayName);
		}
		return false;
	}
	return true; // OnTankChanged redrew it (HandleTankChanged).
}

// ---------------------------------------------------------------------------------------------
// Installing and removing equipment (M22)

bool AAquariaTankActor::InstallEquipment(EAquariaEquipmentKind Kind, FName ModelId, FText& OutReason)
{
	OutReason = FText::GetEmpty();
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		OutReason = LOCTEXT("InstallNotRunning", "This aquarium is not running.");
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Setup.EquipmentCatalog;
	const FGuid PartId = FGuid::NewGuid();
	const UAquariaEquipmentDefinition* Bought = nullptr;
	TFunction<bool()> Install;
	switch (Kind)
	{
	case EAquariaEquipmentKind::Heater:
	{
		const UAquariaHeaterDefinition* Model = Catalog ? Catalog->FindHeater(ModelId) : nullptr;
		if (!State->Heaters.IsEmpty())
		{
			OutReason = LOCTEXT("InstallHasHeater", "This tank already has a heater: swap it for another model instead.");
			return false;
		}
		if (!Model)
		{
			OutReason = LOCTEXT("InstallHeaterNotOffered", "That heater is not offered for this tank.");
			return false;
		}
		if (!CanFitHeater(*Model, OutReason))
		{
			return false;
		}
		Bought = Model;
		Install = [this, Simulation, Model, PartId]() { return Simulation->InstallHeater(ActiveTankId, Model->Spec, PartId, Model->DefaultSetpointC); };
		break;
	}
	case EAquariaEquipmentKind::Light:
	{
		const UAquariaLightDefinition* Model = Catalog ? Catalog->FindLight(ModelId) : nullptr;
		if (!State->Lights.IsEmpty())
		{
			OutReason = LOCTEXT("InstallHasLight", "This tank already has a light: swap it for another model instead.");
			return false;
		}
		if (!Model)
		{
			OutReason = LOCTEXT("InstallLightNotOffered", "That light is not offered for this tank.");
			return false;
		}
		if (!CanFitLight(*Model, OutReason))
		{
			return false;
		}
		Bought = Model;
		Install = [this, Simulation, Model, PartId]() { return Simulation->InstallLight(ActiveTankId, Model->Spec, PartId, Model->DefaultOnHour, Model->DefaultOffHour); };
		break;
	}
	case EAquariaEquipmentKind::AirPump:
	{
		const UAquariaAirPumpDefinition* Model = Catalog ? Catalog->FindAirPump(ModelId) : nullptr;
		if (!State->AirPumps.IsEmpty())
		{
			OutReason = LOCTEXT("InstallHasAirPump", "This tank already has an air pump: swap it for another model instead.");
			return false;
		}
		if (!Model)
		{
			OutReason = LOCTEXT("InstallAirPumpNotOffered", "That air pump is not offered for this tank.");
			return false;
		}
		if (!CanFitAirPump(*Model, OutReason))
		{
			return false;
		}
		Bought = Model;
		const EAquariaAirPumpMode Mode = AquariaEquipmentView::GetNewAirPumpMode(*Model, *State);
		Install = [this, Simulation, Model, PartId, Mode]() { return Simulation->InstallAirPump(ActiveTankId, Model->Spec, PartId, Mode); };
		break;
	}
	case EAquariaEquipmentKind::Feeder:
	{
		const UAquariaFeederDefinition* Model = Catalog ? Catalog->FindFeeder(ModelId) : nullptr;
		if (!State->Feeders.IsEmpty())
		{
			OutReason = LOCTEXT("InstallHasFeeder", "This tank already has a feeder: swap it for another model instead.");
			return false;
		}
		if (!Model)
		{
			OutReason = LOCTEXT("InstallFeederNotOffered", "That feeder is not offered for this tank.");
			return false;
		}
		if (!CanFitFeeder(*Model, OutReason))
		{
			return false;
		}
		Bought = Model;
		// Switched off: it starts feeding when the player has seen its times.
		Install = [this, Simulation, Model, PartId]() { return Simulation->InstallFeeder(ActiveTankId, Model->Spec, PartId, Model->DefaultFeedingHours, Model->DefaultPortionMg, false); };
		break;
	}
	default:
		OutReason = LOCTEXT("InstallFilter", "A filter is not added: every tank keeps its one filter. Swap it for another model instead.");
		return false;
	}
	if (!BuySwap(*Simulation, Bought->DisplayName, Bought->PriceCoins, Bought->Unlock, Install, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("InstallRefused", "The tank could not take {0}."), Bought->DisplayName);
		}
		return false;
	}
	return true; // OnTankChanged drew it and moved the fish's obstacles (HandleTankChanged).
}

bool AAquariaTankActor::RemoveEquipment(const FGuid& EquipmentId, FText& OutReason)
{
	OutReason = FText::GetEmpty();
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;
	if (!State || !FAquariaTankSimulator::FindEquipmentKind(*State, EquipmentId, Kind))
	{
		OutReason = LOCTEXT("RemoveUnknown", "That part is not in this aquarium.");
		return false;
	}
	if (Kind == EAquariaEquipmentKind::Filter)
	{
		OutReason = LOCTEXT("RemoveFilter", "The filter stays: every tank needs one. Swap it for another model instead.");
		return false;
	}
	if (!Simulation->RemoveEquipment(ActiveTankId, EquipmentId))
	{
		OutReason = LOCTEXT("RemoveRefused", "That part could not be taken out.");
		return false;
	}
	return true; // OnTankChanged took it from the view and the fish's obstacles (HandleTankChanged).
}

// ---------------------------------------------------------------------------------------------
// Filter types (M14)

const UAquariaFilterModelDefinition* AAquariaTankActor::FindFilterDefinition(FName ModelId) const
{
	if (ModelId.IsNone())
	{
		return nullptr;
	}
	if (const UAquariaFilterModelDefinition* Found = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindFilter(ModelId) : nullptr)
	{
		return Found;
	}
	const UAquariaFilterModelDefinition* Starting = Filter ? Filter->FilterModel.Get() : nullptr;
	return Starting && Starting->GetModelId() == ModelId ? Starting : nullptr;
}

FName AAquariaTankActor::GetInstalledFilterModelId() const
{
	if (const FAquariaTankState* State = GetSimulationState())
	{
		return State->Filters.IsEmpty() ? NAME_None : State->Filters[0].ModelId;
	}
	return Filter && Filter->FilterModel ? Filter->FilterModel->GetModelId() : NAME_None;
}

const UAquariaFilterModelDefinition* AAquariaTankActor::GetInstalledFilterModel() const
{
	return FindFilterDefinition(GetInstalledFilterModelId());
}

int32 AAquariaTankActor::GetServiceCoins(const FGuid& EquipmentId) const
{
	const FAquariaTankState* State = GetSimulationState();
	if (!State)
	{
		return 0;
	}
	if (const FAquariaFilterState* InstalledFilter = State->FindFilter(EquipmentId))
	{
		const UAquariaFilterModelDefinition* Model = FindFilterDefinition(InstalledFilter->ModelId);
		return Model ? Model->ServiceCoins : 0;
	}
	// The same lookups the panels price the service with: the catalog, then the setup's starting model.
	const UAquariaEquipmentDefinition* Model = nullptr;
	if (const FAquariaHeaterState* Heater = State->FindHeater(EquipmentId))
	{
		Model = FindHeaterDefinition(Heater->ModelId);
	}
	else if (const FAquariaAirPumpState* Pump = State->FindAirPump(EquipmentId))
	{
		Model = FindAirPumpDefinition(Pump->ModelId);
	}
	else if (const FAquariaFeederState* Feeder = State->FindFeeder(EquipmentId))
	{
		Model = FindFeederDefinition(Feeder->ModelId);
	}
	return Model ? Model->ServiceCoins : 0;
}

FAquariaFilterLayout AAquariaTankActor::GetFilterLayout() const
{
	return UAquariaFilterComponent::ComputeLayout(Setup.Geometry, GetInstalledFilterModel());
}

void AAquariaTankActor::DrawFilter()
{
	using namespace AquariaTankActorImpl;

	DrawnFilterModelId = GetInstalledFilterModelId();
	const UAquariaFilterModelDefinition* Model = FindFilterDefinition(DrawnFilterModelId);
	TArray<FTransform> Parts;
	TArray<FAquariaPartLook> Looks;
	TArray<EAquariaPartArt> Arts;
	for (const FAquariaFilterPart& Part : UAquariaFilterComponent::ComputeLayout(Setup.Geometry, Model).Parts)
	{
		Parts.Add(Part.ToCylinderTransform());
		Looks.Add(AquariaEquipmentLook::ForFilter(Model ? Model->FilterType : EAquariaFilterType::Canister, Part.Group, Model ? Model->BodyColor : FrameColor));
		Arts.Add(Part.Art);
	}
	DrawEquipmentParts(EAquariaEquipmentDrawing::Filter, FilterPartsMesh, Parts, Looks, Arts, Model ? Model->BodyColor : FrameColor, Model != nullptr);
}

UMaterialInterface* AAquariaTankActor::LoadSettingMaterial(const TSoftObjectPtr<UMaterialInterface>& Material)
{
	const FSoftObjectPath& Path = Material.ToSoftObjectPath();
	if (MissingSettingMaterials.Contains(Path))
	{
		return nullptr;
	}
	UMaterialInterface* Loaded = Material.LoadSynchronous();
	if (!Loaded)
	{
		MissingSettingMaterials.Add(Path);
		UE_LOG(LogAquaria, Warning, TEXT("%s: no material at %s (Scripts/Editor/BuildEffects.py builds it); that part of the aquarium keeps its placeholder look."),
			*GetPathName(), *Path.ToString());
	}
	return Loaded;
}

void AAquariaTankActor::DrawEquipmentLooks(UInstancedStaticMeshComponent* Mesh, const TArray<FAquariaPartLook>& Looks, const FLinearColor& Body)
{
	using namespace AquariaTankActorImpl;

	if (!Mesh || Mesh->GetInstanceCount() != Looks.Num())
	{
		return;
	}
	if (Mesh->NumCustomDataFloats != AquariaEquipmentLook::CustomDataCount)
	{
		Mesh->SetNumCustomDataFloats(AquariaEquipmentLook::CustomDataCount);
	}
	for (int32 Index = 0; Index < Looks.Num(); ++Index)
	{
		Mesh->SetCustomData(Index, AquariaEquipmentLook::ToCustomData(Looks[Index]), /*bMarkRenderStateDirty*/ Index == Looks.Num() - 1);
	}
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	if (UMaterialInterface* Equipment = LoadSettingMaterial(EquipmentMaterial))
	{
		if (Mesh->GetMaterial(0) != Equipment)
		{
			Mesh->SetMaterial(0, Equipment);
		}
	}
	// Without it, one material instance in the body's colour, made on first use; a swap only recolours it.
	else if (Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
	{
		UpdateColor(Mesh, Body);
	}
	else
	{
		SetColor(Mesh, ShapeMaterial, Body);
	}
}

void AAquariaTankActor::DrawEquipmentParts(EAquariaEquipmentDrawing Drawing, UInstancedStaticMeshComponent* Cylinders, const TArray<FTransform>& Transforms,
	const TArray<FAquariaPartLook>& Looks, const TArray<EAquariaPartArt>& Arts, const FLinearColor& Body, bool bHasModel)
{
	using namespace AquariaTankActorImpl;

	// Which mesh draws each part: its art's where it has one and the mesh is there, else the cylinders.
	TArray<FTransform> CylinderParts;
	TArray<FAquariaPartLook> CylinderLooks;
	TArray<FTransform> ArtParts[AquariaEquipmentArt::ArtCount];
	TArray<FAquariaPartLook> ArtLooks[AquariaEquipmentArt::ArtCount];
	TArray<EAquariaPartArt>& Drawn = DrawnPartArts[static_cast<int32>(Drawing)];
	Drawn.Reset();
	USceneComponent* Parent = Cylinders && Cylinders->GetAttachParent() ? Cylinders->GetAttachParent() : TankRoot.Get();
	for (int32 Index = 0; Index < Transforms.Num(); ++Index)
	{
		const FAquariaPartLook Look = Looks.IsValidIndex(Index) ? Looks[Index] : FAquariaPartLook();
		const EAquariaPartArt Art = bHasModel && Arts.IsValidIndex(Index) ? Arts[Index] : EAquariaPartArt::None;
		if (Art != EAquariaPartArt::None && FindOrAddEquipmentArtMesh(Art, Parent))
		{
			ArtParts[static_cast<int32>(Art)].Add(Transforms[Index]);
			ArtLooks[static_cast<int32>(Art)].Add(Look);
			Drawn.Add(Art);
		}
		else
		{
			CylinderParts.Add(Transforms[Index]);
			CylinderLooks.Add(Look);
			Drawn.Add(EAquariaPartArt::None);
		}
	}
	if (Cylinders)
	{
		SetInstances(Cylinders, CylinderParts);
		if (bHasModel)
		{
			DrawEquipmentLooks(Cylinders, CylinderLooks, Body);
		}
	}
	// Every art mesh of this drawing, so one no part uses now (a filter swapped for another type) is emptied.
	for (int32 ArtIndex = 1; ArtIndex < AquariaEquipmentArt::ArtCount && ArtIndex < EquipmentArtMeshes.Num(); ++ArtIndex)
	{
		UInstancedStaticMeshComponent* Mesh = EquipmentArtMeshes[ArtIndex];
		if (Mesh && AquariaEquipmentArt::GetDrawing(static_cast<EAquariaPartArt>(ArtIndex)) == Drawing)
		{
			SetInstances(Mesh, ArtParts[ArtIndex]);
			DrawEquipmentLooks(Mesh, ArtLooks[ArtIndex], Body);
		}
	}
}

UInstancedStaticMeshComponent* AAquariaTankActor::FindOrAddEquipmentArtMesh(EAquariaPartArt Art, USceneComponent* Parent)
{
	using namespace AquariaTankActorImpl;

	const int32 Index = static_cast<int32>(Art);
	if (Art == EAquariaPartArt::None || Index >= AquariaEquipmentArt::ArtCount)
	{
		return nullptr;
	}
	if (EquipmentArtMeshes.IsValidIndex(Index) && EquipmentArtMeshes[Index])
	{
		return EquipmentArtMeshes[Index];
	}
	// Game worlds draw the art; the editor's preview keeps the cylinders, as it keeps the aquascape's shapes.
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return nullptr;
	}
	const FSoftObjectPath Path = AquariaEquipmentArt::GetMeshPath(Art);
	if (MissingArt.Contains(Path))
	{
		return nullptr;
	}
	UStaticMesh* Mesh = Cast<UStaticMesh>(Path.TryLoad());
	if (!Mesh)
	{
		MissingArt.Add(Path);
		UE_LOG(LogAquaria, Warning, TEXT("%s: the equipment mesh %s could not be loaded (Scripts/Editor/ImportArt.py imports it); that part is drawn as its cylinder."), *GetName(), *Path.ToString());
		return nullptr;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this, MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), TEXT("EquipmentArt")), RF_Transient);
	Component->SetupAttachment(Parent ? Parent : TankRoot.Get());
	Component->SetStaticMesh(Mesh);
	ConfigurePrimitive(Component);
	Component->RegisterComponent();
	if (EquipmentArtMeshes.Num() < AquariaEquipmentArt::ArtCount)
	{
		EquipmentArtMeshes.SetNum(AquariaEquipmentArt::ArtCount);
	}
	EquipmentArtMeshes[Index] = Component;
	return Component;
}

const UInstancedStaticMeshComponent* AAquariaTankActor::GetEquipmentArtMesh(EAquariaPartArt Art) const
{
	const int32 Index = static_cast<int32>(Art);
	return EquipmentArtMeshes.IsValidIndex(Index) ? EquipmentArtMeshes[Index].Get() : nullptr;
}

const TArray<EAquariaPartArt>& AAquariaTankActor::GetDrawnPartArts(EAquariaEquipmentDrawing Drawing) const
{
	static const TArray<EAquariaPartArt> None;
	const int32 Index = static_cast<int32>(Drawing);
	return Index >= 0 && Index < AquariaEquipmentArt::DrawingCount ? DrawnPartArts[Index] : None;
}

int32 AAquariaTankActor::CountDrawnParts(EAquariaEquipmentDrawing Drawing) const
{
	const UInstancedStaticMeshComponent* Cylinders = nullptr;
	switch (Drawing)
	{
	case EAquariaEquipmentDrawing::Filter: Cylinders = FilterPartsMesh; break;
	case EAquariaEquipmentDrawing::Heater: Cylinders = HeaterPartsMesh; break;
	case EAquariaEquipmentDrawing::Light: Cylinders = LightPartsMesh; break;
	case EAquariaEquipmentDrawing::AirPump: Cylinders = AirPumpPartsMesh; break;
	case EAquariaEquipmentDrawing::Feeder: Cylinders = FeederPartsMesh; break;
	default: break;
	}
	int32 Count = Cylinders ? Cylinders->GetInstanceCount() : 0;
	for (int32 ArtIndex = 1; ArtIndex < EquipmentArtMeshes.Num(); ++ArtIndex)
	{
		const UInstancedStaticMeshComponent* Mesh = EquipmentArtMeshes[ArtIndex];
		if (Mesh && AquariaEquipmentArt::GetDrawing(static_cast<EAquariaPartArt>(ArtIndex)) == Drawing)
		{
			Count += Mesh->GetInstanceCount();
		}
	}
	return Count;
}

bool AAquariaTankActor::FindItemBlockingFilter(const FAquariaFilterLayout& Layout, FText& OutName, EAquariaFilterPartGroup& OutGroup) const
{
	for (const FAquariaScapeItemState& Item : GetScapeItems())
	{
		const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
		if (!Definition)
		{
			continue;
		}
		TArray<FAquariaSwimObstacle> ItemObstacles;
		AquariaScapePlacement::AppendObstacles(*Definition, Item, ItemObstacles);
		for (int32 Index = 0; Index < Layout.Obstacles.Num(); ++Index)
		{
			const FAquariaSwimObstacle& Part = Layout.Obstacles[Index];
			const bool bBlocks = ItemObstacles.ContainsByPredicate([&Part](const FAquariaSwimObstacle& Capsule)
			{
				return AquariaHeaterLayout::CapsuleGapCm(Capsule, Part) < AquariaScapePlacement::FilterClearanceCm - AquariaTankFit::ToleranceCm;
			});
			if (bBlocks)
			{
				OutName = Definition->DisplayName;
				OutGroup = Layout.ObstacleGroups.IsValidIndex(Index) ? Layout.ObstacleGroups[Index] : EAquariaFilterPartGroup::Intake;
				return true;
			}
		}
	}
	return false;
}

bool AAquariaTankActor::CanFitFilter(const UAquariaFilterModelDefinition& Model, FText& OutReason) const
{
	const FAquariaTankGeometry& Geometry = Setup.Geometry;
	TArray<FString> Problems;
	if (!UAquariaFilterComponent::CheckFits(Geometry, Model, Problems))
	{
		const double WaterDepth = Geometry.WaterLevelCm - Geometry.SubstrateDepthCm;
		const double NeededDepth = UAquariaFilterComponent::GetMinWaterDepthCm(Model);
		OutReason = WaterDepth < NeededDepth - AquariaTankFit::ToleranceCm
			? FText::Format(LOCTEXT("FilterTooTall", "{0} needs {1} cm of water above the substrate; the tank has {2} cm."),
				Model.DisplayName, FText::AsNumber(FMath::CeilToInt(NeededDepth)), FText::AsNumber(FMath::FloorToInt(WaterDepth)))
			: FText::Format(LOCTEXT("FilterTooBig", "{0} does not fit this tank."), Model.DisplayName);
		return false;
	}
	const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Geometry, &Model);
	Problems.Reset();
	if (const UAquariaHeaterDefinition* Heater = GetInstalledHeaterModel())
	{
		if (!AquariaHeaterLayout::CheckFits(Geometry, *Heater, Layout, Problems))
		{
			OutReason = FText::Format(LOCTEXT("FilterHeater", "{0} would stand against the heater."), Model.DisplayName);
			return false;
		}
	}
	if (const UAquariaAirPumpDefinition* Pump = GetInstalledAirPumpModel())
	{
		const TArray<EAquariaAirPumpFitProblem> PumpProblems = AquariaAirPumpLayout::GetFitProblems(Geometry, *Pump, Layout, GetHeaterLayout().Obstacles);
		if (PumpProblems.Contains(EAquariaAirPumpFitProblem::FilterPipes) || PumpProblems.Contains(EAquariaAirPumpFitProblem::FilterBody)
			|| PumpProblems.Contains(EAquariaAirPumpFitProblem::Canister))
		{
			OutReason = FText::Format(LOCTEXT("FilterAirPump", "{0} would stand against the air pump's stone or airline."), Model.DisplayName);
			return false;
		}
		// In a sponge filter's place (M14), a filter without an air lift gives the air pump its
		// stone back: the stone must fit where it goes, as for a swapped pump (CanFitAirPump).
		if (GetFilterLayout().bTakesAir && !Layout.bTakesAir)
		{
			if (PumpProblems.Contains(EAquariaAirPumpFitProblem::Glass) || PumpProblems.Contains(EAquariaAirPumpFitProblem::Heater))
			{
				OutReason = FText::Format(LOCTEXT("FilterStoneBack", "{0} has no air lift, so {1} would feed its air stone again, and the stone does not fit here ({2})."),
					Model.DisplayName, Pump->DisplayName, PumpProblems.Contains(EAquariaAirPumpFitProblem::Glass)
						? LOCTEXT("StoneTooLong", "it is too long for this tank") : LOCTEXT("StoneAtHeater", "it would stand against the heater"));
				return false;
			}
			const TArray<FAquariaSwimObstacle> Stone = AquariaAirPumpLayout::Compute(Geometry, Pump, &Layout).Obstacles;
			for (const FAquariaScapeItemState& Item : GetScapeItems())
			{
				const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
				TArray<FAquariaSwimObstacle> ItemObstacles;
				if (Definition)
				{
					AquariaScapePlacement::AppendObstacles(*Definition, Item, ItemObstacles);
				}
				if (Definition && !AquariaAirPumpLayout::IsClearOf(Stone, ItemObstacles))
				{
					OutReason = FText::Format(LOCTEXT("FilterStoneBlocked", "{0} has no air lift, so {1} would feed its air stone again, and {2} stands where the stone goes (back glass, right of the middle). Move it first."),
						Model.DisplayName, Pump->DisplayName, Definition->DisplayName);
					return false;
				}
			}
		}
	}
	if (!IsClearOfFeeder(AquariaTankActorImpl::PartCapsules(Layout.Parts)))
	{
		OutReason = FText::Format(LOCTEXT("FilterFeeder", "{0} would stand against the feeder on the back rim."), Model.DisplayName);
		return false;
	}
	if (const UAquariaAirPumpDefinition* Pump = GetInstalledAirPumpModel())
	{
		// A new filter type can move the air pump's airline (into a sponge filter's lift tube, or back to its stone).
		if (!IsClearOfFeeder(AquariaTankActorImpl::PartCapsules(AquariaAirPumpLayout::Compute(Geometry, Pump, &Layout).Parts)))
		{
			OutReason = FText::Format(LOCTEXT("FilterAirlineFeeder", "With {0}, the air pump's airline would run against the feeder on the back rim."), Model.DisplayName);
			return false;
		}
	}
	FText BlockingName;
	EAquariaFilterPartGroup BlockedRun = EAquariaFilterPartGroup::Intake;
	if (FindItemBlockingFilter(Layout, BlockingName, BlockedRun))
	{
		OutReason = FText::Format(LOCTEXT("FilterBlocked", "{0} stands where {1} would go ({2}). Move it first."), BlockingName, Model.DisplayName,
			Layout.GetRunWhere(BlockedRun));
		return false;
	}
	return true;
}

bool AAquariaTankActor::ReplaceFilter(FName ModelId, FText& OutReason)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State || State->Filters.IsEmpty())
	{
		OutReason = LOCTEXT("NoFilterToReplace", "This tank has no filter to replace.");
		return false;
	}
	const UAquariaFilterModelDefinition* Model = Setup.EquipmentCatalog ? Setup.EquipmentCatalog->FindFilter(ModelId) : nullptr;
	if (!Model)
	{
		OutReason = LOCTEXT("FilterNotOffered", "That filter is not offered for this tank.");
		return false;
	}
	if (!CanFitFilter(*Model, OutReason))
	{
		return false;
	}
	const FGuid PartId = State->Filters[0].FilterId;
	if (!BuySwap(*Simulation, Model->DisplayName, Model->PriceCoins, Model->Unlock, [&]() { return Simulation->ReplaceFilter(ActiveTankId, PartId, Model->Spec); }, OutReason))
	{
		if (OutReason.IsEmpty())
		{
			OutReason = FText::Format(LOCTEXT("FilterRefused", "The tank could not take {0}."), Model->DisplayName);
		}
		return false;
	}
	return true; // OnTankChanged redrew it (and the air pump's airline) and moved the fish's obstacles (HandleTankChanged).
}

void AAquariaTankActor::DrawLightAndAir()
{
	using namespace AquariaTankActorImpl;

	DrawnLightModelId = GetInstalledLightModelId();
	DrawnAirPumpModelId = GetInstalledAirPumpModelId();
	const UAquariaLightDefinition* Light = FindLightDefinition(DrawnLightModelId);
	const UAquariaAirPumpDefinition* Pump = FindAirPumpDefinition(DrawnAirPumpModelId);
	const FAquariaLightLayout LightLayout = AquariaLightLayout::Compute(Setup.Geometry, Light);
	const FAquariaFilterLayout FilterLayout = GetFilterLayout();
	const FAquariaAirPumpLayout PumpLayout = AquariaAirPumpLayout::Compute(Setup.Geometry, Pump, &FilterLayout);
	TArray<FTransform> LightParts;
	TArray<FAquariaPartLook> LightLooks;
	TArray<EAquariaPartArt> LightArts;
	for (const FAquariaLightAirPart& Part : LightLayout.Parts)
	{
		LightParts.Add(Part.ToCylinderTransform());
		LightLooks.Add(AquariaEquipmentLook::ForLightAir(Part.Kind, Light ? Light->BodyColor : FrameColor));
		LightArts.Add(AquariaEquipmentArt::ForLightAir(Part.Kind));
	}
	TArray<FTransform> PumpParts;
	TArray<FAquariaPartLook> PumpLooks;
	TArray<EAquariaPartArt> PumpArts;
	for (const FAquariaLightAirPart& Part : PumpLayout.Parts)
	{
		PumpParts.Add(Part.ToCylinderTransform());
		PumpLooks.Add(AquariaEquipmentLook::ForLightAir(Part.Kind, Pump ? Pump->BodyColor : FrameColor));
		PumpArts.Add(AquariaEquipmentArt::ForLightAir(Part.Kind));
	}
	DrawEquipmentParts(EAquariaEquipmentDrawing::Light, LightPartsMesh, LightParts, LightLooks, LightArts, Light ? Light->BodyColor : FrameColor, Light != nullptr);
	DrawEquipmentParts(EAquariaEquipmentDrawing::AirPump, AirPumpPartsMesh, PumpParts, PumpLooks, PumpArts, Pump ? Pump->BodyColor : FrameColor, Pump != nullptr);
	// The bubbles and specks are placed and moved by the water's effects (M27). Their materials
	// are set at run time (ApplyRuntimeMaterials); before that, the placeholder's in their colour.
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld())
	{
		for (const TPair<UInstancedStaticMeshComponent*, FLinearColor>& Specks : { TPair<UInstancedStaticMeshComponent*, FLinearColor>(BubblesMesh, BubbleColor),
			TPair<UInstancedStaticMeshComponent*, FLinearColor>(MotesMesh, UAquariaWaterEffectsComponent::MoteColor) })
		{
			if (!Specks.Key)
			{
				continue;
			}
			if (Cast<UMaterialInstanceDynamic>(Specks.Key->GetMaterial(0)))
			{
				UpdateColor(Specks.Key, Specks.Value);
			}
			else
			{
				SetColor(Specks.Key, ShapeMaterial, Specks.Value);
			}
		}
	}
	if (TankLight)
	{
		TankLight->SetRelativeLocation(LightLayout.Emitter);
		TankLight->SetSourceWidth(static_cast<float>(FMath::Max(LightLayout.LengthCm, 1.0)));
		TankLight->SetSourceHeight(TankLightSourceDepthCm);
		TankLight->SetAttenuationRadius(static_cast<float>(Setup.Geometry.InteriorHeightCm + 100.0));
		if (Light)
		{
			TankLight->SetLightColor(Light->LightColor);
		}
	}
	if (TankFillLight)
	{
		// Along the top of the front glass, shining at the back of the floor.
		const FAquariaTankGeometry& Geometry = Setup.Geometry;
		const double Depth = FMath::Max(Geometry.InteriorDepthCm - 2.0 * TankFillInsetCm, 1.0);
		const double Drop = FMath::Max(Geometry.InteriorHeightCm - TankFillInsetCm - Geometry.SubstrateDepthCm, 1.0);
		TankFillLight->SetRelativeLocation(FVector(-0.5 * Geometry.InteriorDepthCm + TankFillInsetCm, 0.0, Geometry.InteriorHeightCm - TankFillInsetCm));
		TankFillLight->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(FMath::Atan2(Drop, Depth)), 0.0, 0.0));
		TankFillLight->SetSourceWidth(static_cast<float>(FMath::Max(Geometry.InteriorWidthCm - 2.0 * TankFillInsetCm, 1.0)));
		TankFillLight->SetSourceHeight(TankFillSourceDepthCm);
		// Its reach is measured from its middle: to the far corners of the floor, and a little more.
		TankFillLight->SetAttenuationRadius(static_cast<float>(FVector(Geometry.InteriorDepthCm, 0.5 * Geometry.InteriorWidthCm, Geometry.InteriorHeightCm).Size() + 10.0));
		if (Light)
		{
			TankFillLight->SetLightColor(Light->LightColor);
		}
	}
	if (RoomLight)
	{
		// In front of the aquarium and above, shining at its front halfway between the floor and the rim.
		const FAquariaTankGeometry& Geometry = Setup.Geometry;
		const FBox Outer = Geometry.GetOuterBox();
		const FVector Target(Outer.Min.X, 0.0, 0.5 * (Geometry.GetFloorZ() + Outer.Max.Z));
		const FVector Source(Outer.Min.X - RoomLightAheadCm, 0.0, Outer.Max.Z + RoomLightAboveRimCm);
		RoomLight->SetRelativeLocation(Source);
		RoomLight->SetRelativeRotation((Target - Source).Rotation());
		RoomLight->SetInnerConeAngle(RoomLightInnerConeDeg);
		RoomLight->SetOuterConeAngle(RoomLightOuterConeDeg);
		RoomLight->SetSourceRadius(RoomLightSourceRadiusCm);
		// To the floor behind the stand, and a little more.
		RoomLight->SetAttenuationRadius(static_cast<float>(FVector::Dist(Source, FVector(Outer.Max.X, Outer.Max.Y, Geometry.GetFloorZ())) + 100.0));
	}
	DrawnLightLevel = -1.0;
}

void AAquariaTankActor::UpdateLightAndAirLook(const FAquariaTankState& State, bool bForce)
{
	using namespace AquariaTankActorImpl;

	const double Level = FAquariaTankSimulator::GetLightLevel(State);
	if (bForce || Level != DrawnLightLevel)
	{
		DrawnLightLevel = Level;
		const bool bLit = Level > 0.0 && !GetLightLayout().IsEmpty();
		if (TankLight)
		{
			TankLight->SetIntensity(static_cast<float>(TankLightCandelasPerLevel * Level));
			TankLight->SetVisibility(bLit);
		}
		if (TankFillLight)
		{
			TankFillLight->SetIntensity(static_cast<float>(TankFillShare * TankLightCandelasPerLevel * Level));
			TankFillLight->SetVisibility(bLit);
		}
		// The backdrop glows and the bubbles catch the light as it is lit (M40), and the sand's sides (M42).
		const double ShownLevel = bLit ? Level : 0.0;
		UpdateScalar(BackPanelMesh, GlowParameter, static_cast<float>(BackdropGlowPerLevel * ShownLevel));
		UpdateScalar(SubstrateMesh, SandSideGlowParameter, static_cast<float>(SandSideGlowPerLevel * ShownLevel));
		UpdateScalar(BubblesMesh, BrightnessParameter, static_cast<float>(BubbleBrightnessInDark + BubbleBrightnessPerLevel * ShownLevel));
	}
	// The bubbles rise in the water's effects (M27), at the rate heard.
}

void AAquariaTankActor::StartFishSchool(const FAquariaTankState& State)
{
	// The fish come from the live state (which a save may have provided), not from Setup.
	FAquariaFishSchoolSetup SchoolSetup;
	SchoolSetup.SwimBounds = Setup.Geometry.GetWaterBox();
	SchoolSetup.FoodArea = Setup.Geometry.GetWaterBox();
	SchoolSetup.Obstacles = BuildSwimObstacles();
	SchoolSetup.Seed = AquariaTankActorImpl::SeedFromId(ActiveTankId);
	// Every species the tank knows has a place in the school, so a fish bought later can join it (M21).
	TMap<FName, int32> SpeciesIndex;
	for (const UAquariaSpeciesDefinition* Species : GetKnownSpecies())
	{
		SpeciesIndex.Add(Species->SpeciesId, SchoolSetup.Species.Add(Species));
	}
	int32 UnknownSpecies = 0;
	for (const FAquariaFishState& Fish : State.Fish)
	{
		if (const int32* Index = SpeciesIndex.Find(Fish.SpeciesId))
		{
			SchoolSetup.Fish.Emplace(Fish.FishId, *Index);
		}
		else
		{
			++UnknownSpecies;
		}
	}
	for (const FAquariaDeadFish& Dead : State.DeadFish)
	{
		if (const int32* Index = SpeciesIndex.Find(Dead.SpeciesId))
		{
			SchoolSetup.DeadFish.Emplace(Dead.FishId, *Index);
		}
	}
	// A loaded save can change which fish there are: the warning describes the fish of now.
	const TCHAR* UnknownSpeciesWarning = TEXT("fish belong to species this tank has no definition for; they are simulated but not shown.");
	ConfigurationWarnings.RemoveAll([UnknownSpeciesWarning](const FString& Warning) { return Warning.EndsWith(UnknownSpeciesWarning); });
	if (UnknownSpecies > 0)
	{
		const FString Message = FString::Printf(TEXT("%d %s"), UnknownSpecies, UnknownSpeciesWarning);
		UE_LOG(LogAquaria, Warning, TEXT("%s: %s"), *GetName(), *Message);
		ConfigurationWarnings.Add(Message);
	}
	FishSchool->StartSchool(SchoolSetup);
}

void AAquariaTankActor::HandleTankReplaced(const FGuid& ReplacedTankId)
{
	if (ReplacedTankId != ActiveTankId || !FishSchool)
	{
		return;
	}
	// The edits recorded before the load are not in the loaded aquascape.
	ScapeHistory.Clear();
	TakeScapeFromSetupIfNeeded();
	SyncPlantsWithCatalog();
	SyncSpeciesWithContent();
	SyncClimateWithSetup();
	TakeHeatersFromSetupIfNeeded();
	TakeLightsAndAirFromSetupIfNeeded();
	TakeFeedersFromSetupIfNeeded();
	TakeLivesFromModelsIfNeeded();
	DrawFilter();
	DrawHeater();
	DrawLightAndAir();
	DrawFeeder();
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (const FAquariaTankState* State = Simulation ? Simulation->FindTank(ActiveTankId) : nullptr)
	{
		StartFishSchool(*State);
		UpdateLightAndAirLook(*State, true);
		if (Sounds)
		{
			Sounds->PlaceVoices(GetSoundPlaces());
			Sounds->ApplyLevels(AquariaTankSounds::ComputeLevels(*State));
		}
		UpdateWaterEffects(*State, /*bPlace*/ true);
	}
	RefreshScape();
}

void AAquariaTankActor::HandleScapeChanged(const FGuid& ChangedTankId)
{
	if (ChangedTankId == ActiveTankId)
	{
		RefreshScape();
	}
}

void AAquariaTankActor::HandleTankStepped(const FGuid& SteppedTankId, const FAquariaStepReport& Report)
{
	// The feeder's feedings of these steps (M15) drop their pellets under its drum, as a hand
	// feeding drops them at the feeding point (HandleTankFed), and its drum is heard (M26).
	if (SteppedTankId == ActiveTankId && !Report.FeederFeedings.IsEmpty())
	{
		const FVector DropPoint = GetFeederDropPointLocal();
		int32 Given = 0;
		for (const FAquariaFeederFeeding& Feeding : Report.FeederFeedings)
		{
			if (!Feeding.bMissed && Feeding.Result.FoodMg > 0.0)
			{
				++Given;
				if (FishSchool)
				{
					FishSchool->ShowFeeding(Feeding.Result, DropPoint);
				}
			}
		}
		if (Sounds)
		{
			Sounds->PlayFeederFeedings(Given);
		}
	}
	HandleTankChanged(SteppedTankId);
}

void AAquariaTankActor::HandleTankChanged(const FGuid& ChangedTankId)
{
	if (ChangedTankId != ActiveTankId)
	{
		return;
	}
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		return;
	}
	UpdateAlgaeLook(*State);
	if (FishSchool)
	{
		int32 NotJoined = 0;
		FishSchool->SyncWithTank(*State, &NotJoined);
		// Hidden fish (rehomed, taken out, rotted away) keep their places, so a school can fill before
		// the tank does: a fresh one frees them. Without hidden places a fresh school would be as full
		// (a tank holding more fish than a school can, from an edited save), so it is not restarted.
		if (NotJoined > 0 && FishSchool->GetSchool().GetFish().ContainsByPredicate([](const FAquariaFishSchoolSim::FFish& Shown) { return Shown.bHidden; }))
		{
			StartFishSchool(*State);
		}
	}
	const bool bHeaterChanged = GetInstalledHeaterModelId() != DrawnHeaterModelId;
	const bool bFilterChanged = GetInstalledFilterModelId() != DrawnFilterModelId;
	// A new filter type may take the air pump's airline (a sponge filter), so it redraws the air pump too.
	const bool bLightOrAirChanged = bFilterChanged || GetInstalledLightModelId() != DrawnLightModelId || GetInstalledAirPumpModelId() != DrawnAirPumpModelId;
	if (bHeaterChanged)
	{
		DrawHeater();
	}
	const bool bFeederChanged = GetInstalledFeederModelId() != DrawnFeederModelId;
	if (bFeederChanged)
	{
		DrawFeeder(); // out of the water: the fish's obstacles stay
	}
	if (bFilterChanged)
	{
		DrawFilter();
	}
	if (bLightOrAirChanged)
	{
		DrawLightAndAir();
	}
	UpdateLightAndAirLook(*State, bLightOrAirChanged);
	if ((bHeaterChanged || bFilterChanged || bLightOrAirChanged) && FishSchool && FishSchool->IsRunning())
	{
		FishSchool->SetObstacles(BuildSwimObstacles());
	}
	if (Sounds)
	{
		if (bFilterChanged || bLightOrAirChanged || bFeederChanged)
		{
			Sounds->PlaceVoices(GetSoundPlaces());
		}
		Sounds->ApplyLevels(AquariaTankSounds::ComputeLevels(*State));
	}
	UpdateWaterEffects(*State, bFilterChanged || bLightOrAirChanged);
	if (!Setup.ScapeCatalog)
	{
		return;
	}
	// Redraw only when a plant's drawn height moved by a step: growth is slow.
	for (const FAquariaPlantState& Plant : State->Plants)
	{
		if (Plant.ItemId == HiddenScapeItem)
		{
			continue; // Being moved: not drawn.
		}
		const FAquariaScapeItemState* Item = State->FindScapeItem(Plant.ItemId);
		const UAquariaScapeItemDefinition* Definition = Item ? Setup.ScapeCatalog->FindItem(Item->DefinitionId) : nullptr;
		const double* Drawn = DrawnHeightFactors.Find(Plant.ItemId);
		if (Definition && (!Drawn || *Drawn != ComputeHeightFactor(State, *Definition, *Item)))
		{
			DrawScapeItems();
			return;
		}
	}
}

void AAquariaTankActor::UpdateAlgaeLook(const FAquariaTankState& State, bool bForce)
{
	using namespace AquariaTankActorImpl;
	const UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation)
	{
		return;
	}
	const FAquariaSimTuning& Tuning = Simulation->GetTuning();
	const double Glass = FMath::RoundToDouble(FAquariaTankSimulator::GetAlgaeFilmCoverage(State, Tuning) * AlgaeLookSteps) / AlgaeLookSteps;
	const double Green = FMath::RoundToDouble(FMath::Clamp(1.0 - FAquariaTankSimulator::GetAlgaeClarityPercent(State.Water, Tuning) / 100.0, 0.0, 1.0) * AlgaeLookSteps) / AlgaeLookSteps;
	const double Tint = FMath::RoundToDouble(FMath::Clamp(1.0 - FAquariaTankSimulator::GetTintTransmission(State.Water, Tuning), 0.0, 1.0) * AlgaeLookSteps) / AlgaeLookSteps;
	if (!bForce && Glass == DrawnGlassAlgae && Green == DrawnGreenWater && Tint == DrawnTint)
	{
		return;
	}
	DrawnGlassAlgae = Glass;
	DrawnGreenWater = Green;
	DrawnTint = Tint;
	const FLinearColor GlassTint = FLinearColor::LerpUsingHSV(GlassColor, AlgaeGlassColor, static_cast<float>(Glass) * MaxGlassAlgaeTint);
	UpdateColor(LeftGlassMesh, GlassTint);
	UpdateColor(RightGlassMesh, GlassTint);
	UpdateColor(BackPanelMesh, FMath::Lerp(BackPanelColor, AlgaeBackPanelColor, static_cast<float>(Glass)));
	// The backdrop's glow stays its own blue, dimmed by the film: a green film would otherwise make it glow brighter.
	UpdateVector(BackPanelMesh, GlowColorParameter, BackPanelColor * (1.0f - MaxAlgaeGlowDimming * static_cast<float>(Glass)));
	UpdateColor(WaterSurfaceMesh, FMath::Lerp(FMath::Lerp(WaterSurfaceColor, GreenWaterSurfaceColor, static_cast<float>(Green)), TintedWaterSurfaceColor, static_cast<float>(Tint)));
}

void AAquariaTankActor::StopSimulation(bool bRemoveState)
{
	if (UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem())
	{
		Simulation->OnTankFed.Remove(TankFedHandle);
		Simulation->OnTankReplaced.Remove(TankReplacedHandle);
		Simulation->OnScapeChanged.Remove(ScapeChangedHandle);
		Simulation->OnTankStepped.Remove(TankSteppedHandle);
		Simulation->OnTankChanged.Remove(TankChangedHandle);
		if (ActiveTankId.IsValid())
		{
			// A temporary id is never reused, so its state goes with the tank.
			Simulation->ReleaseTank(ActiveTankId, this, bRemoveState || bUsingSessionId);
		}
	}
	if (Sounds)
	{
		Sounds->StopSounds();
	}
	if (WaterEffects)
	{
		WaterEffects->StopEffects();
	}
	TankFedHandle.Reset();
	TankReplacedHandle.Reset();
	ScapeChangedHandle.Reset();
	TankSteppedHandle.Reset();
	TankChangedHandle.Reset();
	DrawnHeightFactors.Reset();
	ScapeHistory.Clear();
	ActiveTankId.Invalidate();
	bUsingSessionId = false;
	SelectedScapeItem.Invalidate();
	HiddenScapeItem.Invalidate();
	HideScapeGhost();
	if (ScapeSelectionMesh)
	{
		ScapeSelectionMesh->SetVisibility(false);
	}
	if (FishSchool)
	{
		FishSchool->StopSchool();
	}
}

void AAquariaTankActor::HandleTankFed(const FGuid& FedTankId, const FAquariaFeedResult& Result)
{
	if (FedTankId == ActiveTankId && FishSchool)
	{
		FishSchool->ShowFeeding(Result, GetFeedingPointLocal());
	}
	if (FedTankId == ActiveTankId && Sounds && Result.FoodMg > 0.0)
	{
		Sounds->PlayHandFeeding();
	}
}

UAquariaSimulationSubsystem* AAquariaTankActor::GetSimulationSubsystem() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

// ---------------------------------------------------------------------------------------------
// Simulation access

const FAquariaTankState* AAquariaTankActor::GetSimulationState() const
{
	const UAquariaSimulationSubsystem* Simulation = ActiveTankId.IsValid() ? GetSimulationSubsystem() : nullptr;
	return Simulation ? Simulation->FindTank(ActiveTankId) : nullptr;
}

bool AAquariaTankActor::Feed()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	if (!Simulation || !ActiveTankId.IsValid())
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s cannot be fed: it is not running in the simulation."), *GetName());
		return false;
	}
	FAquariaFeedResult Result;
	return Simulation->FeedTank(ActiveTankId, GetFeedPortionMg(), Result);
}

double AAquariaTankActor::GetFeedPortionMg() const
{
	const UAquariaSimulationSubsystem* Simulation = ActiveTankId.IsValid() ? GetSimulationSubsystem() : nullptr;
	const double RationMg = Simulation ? Simulation->GetDailyRationMg(ActiveTankId) : 0.0;
	return FMath::Max(FeedPortionFractionOfDailyRation * RationMg, MinFeedPortionMg);
}

TArray<FAquariaSwimObstacle> AAquariaTankActor::BuildSwimObstacles() const
{
	TArray<FAquariaSwimObstacle> Obstacles = AquariaScapePlacement::GetObstacles(Setup.ScapeCatalog, GetScapeItems());
	Obstacles.Append(GetFilterLayout().Obstacles);
	Obstacles.Append(GetHeaterLayout().Obstacles);
	Obstacles.Append(GetAirPumpLayout().Obstacles);
	return Obstacles;
}

// ---------------------------------------------------------------------------------------------
// Aquascape

TArray<FAquariaScapeItemState> AAquariaTankActor::GetScapeItems() const
{
	const FAquariaTankState* State = GetSimulationState();
	if (State && !State->bScapeFromSetup)
	{
		return State->ScapeItems;
	}
	return AquariaTankSetup::BuildScapeItems(ActiveTankId.IsValid() ? ActiveTankId : TankId, Setup);
}

FAquariaScapeContext AAquariaTankActor::MakeScapeContext() const
{
	FAquariaScapeContext Context;
	Context.Geometry = Setup.Geometry;
	Context.FilterLayout = GetFilterLayout();
	Context.HeaterObstacles = GetHeaterLayout().Obstacles;
	Context.AirObstacles = GetAirPumpLayout().Obstacles;
	Context.Catalog = Setup.ScapeCatalog;
	Context.Items = GetScapeItems();
	return Context;
}

FAquariaScapeCheck AAquariaTankActor::CheckScapeItem(const FAquariaScapeItemState& Candidate) const
{
	return AquariaScapePlacement::Check(MakeScapeContext(), Candidate);
}

bool AAquariaTankActor::PlaceScapeItem(const FAquariaScapeItemState& Candidate, FAquariaScapeCheck& OutCheck)
{
	OutCheck = CheckScapeItem(Candidate);
	if (!OutCheck.IsValid())
	{
		return false;
	}
	const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Candidate.DefinitionId) : nullptr;
	const FText Name = Definition ? Definition->DisplayName : FText::FromName(Candidate.DefinitionId);
	auto Refuse = [&OutCheck](const FText& Reason)
	{
		OutCheck.Problems.Add(EAquariaScapeProblem::NotApplied);
		OutCheck.Reasons.Add(Reason);
		return false;
	};
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	if (!State)
	{
		return Refuse(LOCTEXT("ScapeTankNotRunning", "This aquarium isn't running, so its aquascape can't be changed. Fix the problems its setup reports first."));
	}
	if (!Candidate.ItemId.IsValid())
	{
		return Refuse(FText::Format(LOCTEXT("ScapeNoId", "{0} has no id, so it can't be placed."), Name));
	}
	FAquariaScapeEdit Edit;
	if (const FAquariaScapeItemState* Existing = State->FindScapeItem(Candidate.ItemId))
	{
		Edit.Before = *Existing;
		// Its tannins are simulation state: the simulation keeps them, scaled with a new size.
		OutCheck.Placed.TanninRemainingMg = Existing->TanninRemainingMg;
		OutCheck.Placed.TanninReleasePerDay = Existing->TanninReleasePerDay;
	}
	else if (Definition)
	{
		// A new item: all its tannins, whatever the candidate carried.
		Definition->FillTannins(OutCheck.Placed);
	}
	Edit.After = OutCheck.Placed;
	if (Edit.Before.IsSet() && *Edit.Before == *Edit.After)
	{
		return true;
	}
	// The history first, so listeners of the change (OnScapeChanged) see it; put back if the
	// simulation refuses.
	const FAquariaScapeHistory Previous = ScapeHistory;
	ScapeHistory.Record(Edit);
	if (!Simulation->PutScapeItem(ActiveTankId, OutCheck.Placed, Definition ? Definition->FindPlantSpec() : nullptr))
	{
		ScapeHistory = Previous;
		return Refuse(FText::Format(LOCTEXT("ScapeRefused", "{0} could not be placed: the aquarium refused the change (the log says why)."), Name));
	}
	return true;
}

bool AAquariaTankActor::RemoveScapeItem(const FGuid& ItemId)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	const FAquariaScapeItemState* Existing = State ? State->FindScapeItem(ItemId) : nullptr;
	if (!Existing)
	{
		return false;
	}
	FAquariaScapeEdit Edit;
	Edit.Before = *Existing;
	// The history first, so listeners of the change see it; put back if the simulation refuses.
	const FAquariaScapeHistory Previous = ScapeHistory;
	ScapeHistory.Record(Edit);
	if (!Simulation->RemoveScapeItem(ActiveTankId, ItemId))
	{
		ScapeHistory = Previous;
		return false;
	}
	return true;
}

bool AAquariaTankActor::UndoScape()
{
	return StepScapeHistory(true);
}

bool AAquariaTankActor::RedoScape()
{
	return StepScapeHistory(false);
}

bool AAquariaTankActor::StepScapeHistory(bool bUndo)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulationSubsystem();
	const FAquariaTankState* State = Simulation && ActiveTankId.IsValid() ? Simulation->FindTank(ActiveTankId) : nullptr;
	const FAquariaScapeEdit* Peeked = bUndo ? ScapeHistory.PeekUndo() : ScapeHistory.PeekRedo();
	if (!State || !Peeked)
	{
		return false;
	}
	const FAquariaScapeEdit Edit = *Peeked;
	const TCHAR* Verb = bUndo ? TEXT("undo") : TEXT("redo");
	auto GiveUp = [this, Verb](const FString& Why)
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: could not %s an aquascape edit: %s The undo history was cleared."), *GetName(), Verb, *Why);
		ScapeHistory.Clear();
		return false;
	};

	// The item must still be as the edit left it (undo) or found it (redo). Anything else means
	// the aquascape was changed without this history, which it would then overwrite unchecked.
	const TOptional<FAquariaScapeItemState>& Expected = bUndo ? Edit.After : Edit.Before;
	const FAquariaScapeItemState* Current = State->FindScapeItem(Edit.GetItemId());
	if (Expected.IsSet() ? (!Current || *Current != *Expected) : Current != nullptr)
	{
		return GiveUp(TEXT("the aquascape was changed outside its undo history."));
	}
	// With every edit made through the history, the target always passes: it stood there before.
	// Checking it catches an item placed elsewhere without the history, in the target's way.
	const TOptional<FAquariaScapeItemState>& Target = bUndo ? Edit.Before : Edit.After;
	if (Target.IsSet())
	{
		const FAquariaScapeCheck Check = CheckScapeItem(*Target);
		if (!Check.IsValid())
		{
			TArray<FString> Reasons;
			for (const FText& Reason : Check.Reasons)
			{
				Reasons.Add(Reason.ToString());
			}
			return GiveUp(FString::Join(Reasons, TEXT(" ")));
		}
	}

	// The history first, so listeners of the change (OnScapeChanged) see it.
	if (bUndo)
	{
		ScapeHistory.CommitUndo(Current);
	}
	else
	{
		ScapeHistory.CommitRedo(Current);
	}
	const UAquariaScapeItemDefinition* TargetDefinition = Target.IsSet() && Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Target->DefinitionId) : nullptr;
	const bool bApplied = Target.IsSet()
		? Simulation->PutScapeItem(ActiveTankId, *Target, TargetDefinition ? TargetDefinition->FindPlantSpec() : nullptr)
		: Simulation->RemoveScapeItem(ActiveTankId, Edit.GetItemId());
	return bApplied || GiveUp(TEXT("the simulation refused it."));
}

UStaticMesh* AAquariaTankActor::GetShapeMesh(EAquariaScapeShape Shape) const
{
	switch (Shape)
	{
	case EAquariaScapeShape::Block:
		return CubeMesh;
	case EAquariaScapeShape::Upright:
	case EAquariaScapeShape::Lying:
		return CylinderMesh;
	case EAquariaScapeShape::Cone:
		return ConeMesh;
	default:
		return SphereMesh;
	}
}

UStaticMesh* AAquariaTankActor::GetScapeArtMesh(const UAquariaScapeItemDefinition& Definition, const FGuid& ItemId, int32& OutVariant) const
{
	// Every item without its art is drawn by the definition's one placeholder component, whatever
	// variant its id picks, so a missing mesh reports no variant.
	OutVariant = INDEX_NONE;
	const int32 Variant = AquariaScapePlacement::GetMeshVariant(ItemId, Definition.Meshes.Num());
	if (!Definition.Meshes.IsValidIndex(Variant))
	{
		return nullptr;
	}
	const TSoftObjectPtr<UStaticMesh>& Art = Definition.Meshes[Variant];
	UStaticMesh* Mesh = Art.Get();
	if (!Mesh && !MissingArt.Contains(Art.ToSoftObjectPath()))
	{
		Mesh = Art.LoadSynchronous();
		if (!Mesh)
		{
			MissingArt.Add(Art.ToSoftObjectPath());
			UE_LOG(LogAquaria, Warning, TEXT("%s: %s's mesh %s could not be loaded; its placeholder shape is drawn."), *GetName(), *Definition.ItemId.ToString(), *Art.ToString());
		}
	}
	if (Mesh)
	{
		OutVariant = Variant;
	}
	return Mesh;
}

FName AAquariaTankActor::GetScapePartName(FName ItemId, int32 ArtVariant)
{
	return ArtVariant == INDEX_NONE ? ItemId : FName(*FString::Printf(TEXT("%s#%d"), *ItemId.ToString(), ArtVariant));
}

UStaticMesh* AAquariaTankActor::GetItemMesh(const UAquariaScapeItemDefinition& Definition, const FGuid& ItemId) const
{
	// A plant's markers are its shape (M38): its leaves are single sheets, which the one-sided
	// marker material would draw by halves, and a still copy would cut through its swaying leaves.
	if (Definition.Category == EAquariaScapeCategory::Plant)
	{
		return GetShapeMesh(Definition.Shape);
	}
	int32 Variant = 0;
	UStaticMesh* Art = GetScapeArtMesh(Definition, ItemId, Variant);
	return Art ? Art : GetShapeMesh(Definition.Shape);
}

UInstancedStaticMeshComponent* AAquariaTankActor::FindOrAddScapeItemMesh(const UAquariaScapeItemDefinition& Definition, UStaticMesh* ArtMesh, int32 Variant)
{
	using namespace AquariaTankActorImpl;

	const FName Key = GetScapePartName(Definition.ItemId, ArtMesh ? Variant : INDEX_NONE);
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Found = ScapeItemMeshes.Find(Key))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this, MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), TEXT("ScapeItems")), RF_Transient);
	Component->SetupAttachment(TankRoot);
	if (ArtMesh)
	{
		// The art mesh draws with its own material (vertex colours: ImportArt.py).
		Component->SetStaticMesh(ArtMesh);
		ConfigurePrimitive(Component);
		Component->RegisterComponent();
	}
	else
	{
		Component->SetStaticMesh(GetShapeMesh(Definition.Shape));
		Component->SetMaterial(0, ShapeMaterial);
		ConfigurePrimitive(Component);
		Component->RegisterComponent();
		SetColor(Component, ShapeMaterial, Definition.Color);
	}
	ScapeItemMeshes.Add(Key, Component);
	return Component;
}

UStaticMeshComponent* AAquariaTankActor::FindOrAddScapeMarker(TObjectPtr<UStaticMeshComponent>& Marker, const TCHAR* Name)
{
	using namespace AquariaTankActorImpl;

	const UWorld* World = GetWorld();
	if (Marker || !World || !World->IsGameWorld())
	{
		return Marker;
	}
	Marker = NewObject<UStaticMeshComponent>(this, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(Name)), RF_Transient);
	Marker->SetupAttachment(TankRoot);
	Marker->SetMaterial(0, MarkerMaterial);
	ConfigurePrimitive(Marker);
	Marker->SetCastShadow(false);
	Marker->SetVisibility(false);
	Marker->RegisterComponent();
	return Marker;
}

FTransform AAquariaTankActor::GetTankLocalToWorld() const
{
	return TankRoot ? TankRoot->GetComponentTransform() : GetActorTransform();
}

bool AAquariaTankActor::WorldRayToLocal(const FVector& WorldOrigin, const FVector& WorldDirection, double MaxDistanceCm, FVector& OutOrigin, FVector& OutRay) const
{
	const FVector Direction = WorldDirection.GetSafeNormal();
	if (Direction.IsZero() || !FMath::IsFinite(MaxDistanceCm) || MaxDistanceCm <= 0.0 || WorldOrigin.ContainsNaN() || !TankRoot)
	{
		return false;
	}
	// The far end moves too, which keeps the ray's length right under scale.
	const FTransform& ToWorld = TankRoot->GetComponentTransform();
	OutOrigin = ToWorld.InverseTransformPosition(WorldOrigin);
	OutRay = ToWorld.InverseTransformPosition(WorldOrigin + Direction * MaxDistanceCm) - OutOrigin;
	return !OutRay.IsNearlyZero();
}

void AAquariaTankActor::ShowScapeGhost(const FAquariaScapeItemState& Ghost, bool bValid)
{
	using namespace AquariaTankActorImpl;

	const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Ghost.DefinitionId) : nullptr;
	UStaticMeshComponent* Marker = Definition ? FindOrAddScapeMarker(ScapeGhostMesh, TEXT("ScapeGhost")) : nullptr;
	if (!Marker || Ghost.PositionCm.ContainsNaN() || !FMath::IsFinite(Ghost.Scale) || Ghost.Scale <= 0.0)
	{
		HideScapeGhost();
		return;
	}
	Marker->SetStaticMesh(GetItemMesh(*Definition, Ghost.ItemId));
	Marker->SetRelativeTransform(AquariaScapePlacement::GetShapeTransform(*Definition, Ghost));
	const uint8 Look = bValid ? 1 : 2;
	if (GhostLook != Look)
	{
		SetColor(Marker, MarkerMaterial, bValid ? GhostValidColor : GhostInvalidColor);
		GhostLook = Look;
	}
	Marker->SetVisibility(true);
}

void AAquariaTankActor::HideScapeGhost()
{
	if (ScapeGhostMesh)
	{
		ScapeGhostMesh->SetVisibility(false);
	}
}

void AAquariaTankActor::SetSelectedScapeItem(const FGuid& ItemId)
{
	SelectedScapeItem = ItemId;
	UpdateSelectionMarker();
}

void AAquariaTankActor::SetHiddenScapeItem(const FGuid& ItemId)
{
	if (HiddenScapeItem != ItemId)
	{
		HiddenScapeItem = ItemId;
		RefreshScape();
	}
}

void AAquariaTankActor::UpdateSelectionMarker()
{
	using namespace AquariaTankActorImpl;

	const FAquariaTankState* State = GetSimulationState();
	const FAquariaScapeItemState* Item = State && SelectedScapeItem.IsValid() ? State->FindScapeItem(SelectedScapeItem) : nullptr;
	const UAquariaScapeItemDefinition* Definition = Item && Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item->DefinitionId) : nullptr;
	UStaticMeshComponent* Marker = Definition ? FindOrAddScapeMarker(ScapeSelectionMesh, TEXT("ScapeSelection")) : ScapeSelectionMesh.Get();
	if (!Marker)
	{
		return;
	}
	if (!Definition || Item->ItemId == HiddenScapeItem)
	{
		Marker->SetVisibility(false);
		return;
	}
	FTransform Transform = AquariaScapePlacement::GetShapeTransform(*Definition, *Item);
	Transform.SetScale3D(Transform.GetScale3D() * SelectionMarkerScale);
	Marker->SetStaticMesh(GetItemMesh(*Definition, Item->ItemId));
	Marker->SetRelativeTransform(Transform);
	// Coloured once: a new material instance on every selection would only make garbage.
	if (!Cast<UMaterialInstanceDynamic>(Marker->GetMaterial(0)))
	{
		SetColor(Marker, MarkerMaterial, SelectionColor);
	}
	Marker->SetVisibility(true);
}

void AAquariaTankActor::RefreshScape()
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	DrawScapeItems();
	UpdateSelectionMarker();
	if (FishSchool && FishSchool->IsRunning())
	{
		FishSchool->SetObstacles(BuildSwimObstacles());
	}
}

double AAquariaTankActor::ComputeHeightFactor(const FAquariaTankState* State, const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item) const
{
	const FAquariaPlantState* Plant = State && Definition.IsPlant() ? State->FindPlant(Item.ItemId) : nullptr;
	return Plant ? AquariaScapePlacement::GetGrowthHeightFactor(Setup.Geometry, Definition, Item, Plant->GetFullness()) : 1.0;
}

double AAquariaTankActor::GetDrawnHeightFactor(const FGuid& ItemId) const
{
	const double* Drawn = DrawnHeightFactors.Find(ItemId);
	return Drawn ? *Drawn : 1.0;
}

void AAquariaTankActor::DrawScapeItems()
{
	using namespace AquariaTankActorImpl;

	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	const FAquariaTankState* State = GetSimulationState();
	const bool bLive = State && !State->bScapeFromSetup;
	DrawnHeightFactors.Reset();
	TMap<FScapePartKey, TArray<FTransform>> Parts;
	int32 Unknown = 0;
	for (const FAquariaScapeItemState& Item : GetScapeItems())
	{
		// A running tank's items are valid states; a tank that doesn't run shows its setup's
		// starting aquascape, which may hold the bad values setup validation reported.
		if (Item.PositionCm.ContainsNaN() || !FMath::IsFinite(Item.YawDeg) || !FMath::IsFinite(Item.Scale) || Item.Scale <= 0.0)
		{
			continue;
		}
		if (Item.ItemId.IsValid() && Item.ItemId == HiddenScapeItem)
		{
			// Being moved: its ghost is drawn instead. It is still an obstacle for the fish.
			continue;
		}
		const UAquariaScapeItemDefinition* Definition = Setup.ScapeCatalog ? Setup.ScapeCatalog->FindItem(Item.DefinitionId) : nullptr;
		if (Definition)
		{
			const double HeightFactor = ComputeHeightFactor(bLive ? State : nullptr, *Definition, Item);
			if (bLive && State->FindPlant(Item.ItemId))
			{
				DrawnHeightFactors.Add(Item.ItemId, HeightFactor);
			}
			FScapePartKey Key;
			Key.Definition = Definition;
			Key.Art = GetScapeArtMesh(*Definition, Item.ItemId, Key.Variant);
			Parts.FindOrAdd(Key).Add(AquariaScapePlacement::GetShapeTransform(*Definition, Item, HeightFactor));
		}
		else
		{
			++Unknown;
		}
	}
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : ScapeItemMeshes)
	{
		SetInstances(Pair.Value, {});
	}
	for (const TPair<FScapePartKey, TArray<FTransform>>& Pair : Parts)
	{
		SetInstances(FindOrAddScapeItemMesh(*Pair.Key.Definition, Pair.Key.Art, Pair.Key.Variant), Pair.Value);
	}

	// A loaded save can hold items this tank's catalog lacks: the warning describes the aquascape
	// of now, and is logged once per change, not on every edit. (A tank that doesn't run has no
	// saved items; its setup's problems are reported by setup validation.)
	const TCHAR* UnknownItemWarning = TEXT("aquascape items are not in this tank's catalog; they are kept in the save but not shown.");
	ConfigurationWarnings.RemoveAll([UnknownItemWarning](const FString& Warning) { return Warning.EndsWith(UnknownItemWarning); });
	if (!IsRunningInSimulation())
	{
		Unknown = 0;
	}
	if (Unknown > 0)
	{
		const FString Message = FString::Printf(TEXT("%d %s"), Unknown, UnknownItemWarning);
		if (Unknown != LoggedUnknownScapeItems)
		{
			UE_LOG(LogAquaria, Warning, TEXT("%s: %s"), *GetName(), *Message);
		}
		ConfigurationWarnings.Add(Message);
	}
	LoggedUnknownScapeItems = Unknown;
}

FVector AAquariaTankActor::GetFeedingPointLocal() const
{
	// Front half of the surface, a little left of centre (the return pipe stirs the back left).
	const FBox Water = Setup.Geometry.GetWaterBox();
	const FVector Size = Water.GetSize();
	return FVector(Water.Min.X + 0.3 * Size.X, Water.GetCenter().Y - 0.1 * Size.Y, Water.Max.Z);
}

FBox AAquariaTankActor::GetOuterBoxWorld() const
{
	return Setup.Geometry.GetOuterBox().TransformBy(GetActorTransform());
}

FBox AAquariaTankActor::GetWaterBoxWorld() const
{
	return Setup.Geometry.GetWaterBox().TransformBy(GetActorTransform());
}

double AAquariaTankActor::GetFloorZWorld() const
{
	return GetActorTransform().TransformPosition(FVector(0.0, 0.0, Setup.Geometry.GetFloorZ())).Z;
}

double AAquariaTankActor::GetFrontYawDeg() const
{
	// The viewer looks along the tank's +X.
	return GetActorRotation().Yaw;
}

// ---------------------------------------------------------------------------------------------
// Placeholder visuals

void AAquariaTankActor::UpdateLayout()
{
	using namespace AquariaTankActorImpl;
	using namespace AquariaStandLayout;

	const FAquariaTankGeometry& Geometry = Setup.Geometry;
	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double Glass = Geometry.GlassThicknessCm;
	const double Height = Geometry.InteriorHeightCm;
	const FBox Outer = Geometry.GetOuterBox();

	SubstrateMesh->SetRelativeTransform(BoxTransform(Geometry.GetSubstrateBox()));
	if (RoomWallMesh && RoomFloorMesh)
	{
		// The plane faces +Z; pitched up 90 degrees it faces the front (-X), its X up and its Y along the room.
		const UAquariaTankFormatCatalog* Formats = Setup.TankFormatCatalog;
		const double PlaceCm = AquariaRoom::GetSlotSpacingCm(Geometry, Formats ? Formats->GetWidestOuterWidthCm() : 0.0) + 2.0 * RoomBeyondPlaceCm;
		const double WallX = Outer.Max.X + RoomWallBehindCm;
		RoomWallMesh->SetRelativeTransform(FTransform(FRotator(90.0, 0.0, 0.0), FVector(WallX, 0.0, Geometry.GetFloorZ() + 0.5 * RoomWallHeightCm),
			FVector(RoomWallHeightCm / MeshSizeCm, PlaceCm / MeshSizeCm, 1.0)));
		const double FloorFrontX = Outer.Min.X - RoomFloorAheadCm;
		RoomFloorMesh->SetRelativeTransform(FTransform(FQuat::Identity, FVector(0.5 * (WallX + FloorFrontX), 0.0, Geometry.GetFloorZ() + RoomFloorLiftCm),
			FVector((WallX - FloorFrontX) / MeshSizeCm, PlaceCm / MeshSizeCm, 1.0)));
	}
	BackPanelMesh->SetRelativeTransform(BoxTransform(FBox(FVector(HalfDepth, Outer.Min.Y, Outer.Min.Z), FVector(HalfDepth + Glass, Outer.Max.Y, Height))));
	LeftGlassMesh->SetRelativeTransform(BoxTransform(FBox(FVector(-HalfDepth, -HalfWidth - Glass, 0.0), FVector(HalfDepth, -HalfWidth, Height))));
	RightGlassMesh->SetRelativeTransform(BoxTransform(FBox(FVector(-HalfDepth, HalfWidth, 0.0), FVector(HalfDepth, HalfWidth + Glass, Height))));
	const double WaterTop = FMath::Min(Geometry.WaterLevelCm, Height);
	WaterSurfaceMesh->SetRelativeTransform(BoxTransform(FBox(FVector(-HalfDepth, -HalfWidth, WaterTop - WaterSurfaceThicknessCm), FVector(HalfDepth, HalfWidth, WaterTop))));

	// Frame: bottom glass plus rims around the top and bottom edges.
	TArray<FTransform> FrameParts;
	FrameParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Min.Y, -Glass), FVector(Outer.Max.X, Outer.Max.Y, 0.0))));
	for (const double RimBottom : { -Glass, Height - RimHeightCm })
	{
		const double RimTop = RimBottom + RimHeightCm;
		const double O = RimOverhangCm;
		FrameParts.Add(BoxTransform(FBox(FVector(Outer.Min.X - O, Outer.Min.Y - O, RimBottom), FVector(-HalfDepth + O, Outer.Max.Y + O, RimTop))));
		FrameParts.Add(BoxTransform(FBox(FVector(HalfDepth - O, Outer.Min.Y - O, RimBottom), FVector(Outer.Max.X + O, Outer.Max.Y + O, RimTop))));
		FrameParts.Add(BoxTransform(FBox(FVector(-HalfDepth, Outer.Min.Y - O, RimBottom), FVector(HalfDepth, -HalfWidth + O, RimTop))));
		FrameParts.Add(BoxTransform(FBox(FVector(-HalfDepth, HalfWidth - O, RimBottom), FVector(HalfDepth, Outer.Max.Y + O, RimTop))));
	}
	SetInstances(FrameMesh, FrameParts);

	// Stand: open-front cabinet from the floor to the bottom glass; one too low for a cabinet
	// (shelf and top board) is a solid plinth, so the tank never floats above the floor.
	const double FloorZ = Geometry.GetFloorZ();
	TArray<FTransform> StandParts;
	if (Geometry.StandHeightCm > 0.0 && Geometry.StandHeightCm <= TopBoardCm + ShelfCm)
	{
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Min.Y, FloorZ), FVector(Outer.Max.X, Outer.Max.Y, -Glass))));
	}
	else if (Geometry.StandHeightCm > TopBoardCm + ShelfCm)
	{
		const double TopBottom = -Glass - TopBoardCm;
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Min.Y, TopBottom), FVector(Outer.Max.X, Outer.Max.Y, -Glass))));
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Min.Y, FloorZ), FVector(Outer.Max.X, Outer.Max.Y, FloorZ + ShelfCm))));
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Min.Y, FloorZ), FVector(Outer.Max.X, Outer.Min.Y + SidePanelCm, TopBottom))));
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Min.X, Outer.Max.Y - SidePanelCm, FloorZ), FVector(Outer.Max.X, Outer.Max.Y, TopBottom))));
		StandParts.Add(BoxTransform(FBox(FVector(Outer.Max.X - BackPanelCm, Outer.Min.Y, FloorZ + ShelfCm), FVector(Outer.Max.X, Outer.Max.Y, TopBottom))));
	}
	SetInstances(StandMesh, StandParts);

	// Editor preview of the starting aquascape; game worlds draw the live one (RefreshScape).
	TArray<FTransform> RoundedParts;
	TArray<FTransform> BlockParts;
	TArray<FTransform> CylinderParts;
	TArray<FTransform> ConeParts;
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		for (const FAquariaScapePlacement& Placement : Setup.Scape)
		{
			if (!Placement.Item || !FMath::IsFinite(Placement.Scale) || Placement.Scale <= 0.0 || Placement.PositionCm.ContainsNaN() || !FMath::IsFinite(Placement.YawDeg))
			{
				continue;
			}
			FAquariaScapeItemState Item;
			Item.DefinitionId = Placement.Item->ItemId;
			Item.PositionCm = FVector(Placement.PositionCm, AquariaScapePlacement::GetRestingZ(Geometry, *Placement.Item, Placement.Scale));
			Item.YawDeg = Placement.YawDeg;
			Item.Scale = Placement.Scale;
			const FTransform Transform = AquariaScapePlacement::GetShapeTransform(*Placement.Item, Item);
			switch (Placement.Item->Shape)
			{
			case EAquariaScapeShape::Block: BlockParts.Add(Transform); break;
			case EAquariaScapeShape::Upright:
			case EAquariaScapeShape::Lying: CylinderParts.Add(Transform); break;
			case EAquariaScapeShape::Cone: ConeParts.Add(Transform); break;
			default: RoundedParts.Add(Transform); break;
			}
		}
	}
	SetInstances(ScapeRoundedPreview, RoundedParts);
	SetInstances(ScapeBlockPreview, BlockParts);
	SetInstances(ScapeCylinderPreview, CylinderParts);
	SetInstances(ScapeConePreview, ConeParts);

	DrawFilter();
	DrawHeater();
	DrawLightAndAir();
	DrawFeeder();
}

void AAquariaTankActor::ApplyRuntimeMaterials()
{
	using namespace AquariaTankActorImpl;

	SetColor(FrameMesh, ShapeMaterial, FrameColor);
	SetColor(StandMesh, ShapeMaterial, StandColor);
	SetColor(RoomWallMesh, ShapeMaterial, RoomWallColor);
	SetColor(RoomFloorMesh, ShapeMaterial, RoomFloorColor);

	// The substrate's sand (M40): the shared tile, repeated TileCm to a tile.
	UTexture2D* SandColors = nullptr;
	UTexture2D* SandNormals = nullptr;
	UMaterialInterface* Substrate = LoadSettingMaterial(SubstrateMaterial);
	const bool bSandTextures = Substrate && AquariaSand::GetSharedTextures(SandColors, SandNormals);
	if (Substrate && !bSandTextures)
	{
		UE_LOG(LogAquaria, Warning, TEXT("%s: the sand's textures could not be made; the substrate keeps its placeholder look."), *GetPathName());
	}
	if (bSandTextures)
	{
		if (UMaterialInstanceDynamic* Sand = SubstrateMesh->CreateDynamicMaterialInstance(0, Substrate))
		{
			Sand->SetTextureParameterValue(SandColorsParameter, SandColors);
			Sand->SetTextureParameterValue(SandNormalsParameter, SandNormals);
			Sand->SetScalarParameterValue(SandTileParameter, static_cast<float>(AquariaSand::TileCm));
		}
	}
	else
	{
		SetColor(SubstrateMesh, ShapeMaterial, SubstrateColor);
	}
	// The backdrop (M40): its colour as the placeholder's (the algae film moves it), glowing as lit.
	UMaterialInterface* Backdrop = LoadSettingMaterial(BackdropMaterial);
	SetColor(BackPanelMesh, Backdrop ? Backdrop : ShapeMaterial.Get(), BackPanelColor);
	UpdateVector(BackPanelMesh, GlowColorParameter, BackPanelColor);
	// The bubbles (M40): light caught on their rims, as lit.
	if (UMaterialInterface* Bubble = LoadSettingMaterial(BubbleMaterial))
	{
		SetColor(BubblesMesh, Bubble, BubbleColor);
	}
	DrawnLightLevel = -1.0;
	const UAquariaFilterModelDefinition* InstalledFilter = GetInstalledFilterModel();
	if (!InstalledFilter)
	{
		SetColor(FilterPartsMesh, ShapeMaterial, FrameColor);
	}
	UMaterialInterface* Glass = GlassMaterial.LoadSynchronous();
	if (!Glass)
	{
		if (!bWarnedNoGlassMaterial)
		{
			bWarnedNoGlassMaterial = true;
			UE_LOG(LogAquaria, Warning, TEXT("%s: no glass material at %s (Scripts/Editor/BuildEffects.py builds it); the glass and the water's surface use a plain see-through one."),
				*GetPathName(), *GlassMaterial.ToString());
		}
		Glass = MarkerMaterial;
	}
	SetColor(LeftGlassMesh, Glass, GlassColor);
	SetColor(RightGlassMesh, Glass, GlassColor);
	SetColor(WaterSurfaceMesh, Glass, WaterSurfaceColor);
	SetOpacity(LeftGlassMesh, GlassOpacity, GlassEdgeOpacity);
	SetOpacity(RightGlassMesh, GlassOpacity, GlassEdgeOpacity);
	SetOpacity(WaterSurfaceMesh, WaterSurfaceOpacity, WaterSurfaceEdgeOpacity);
}

#undef LOCTEXT_NAMESPACE
