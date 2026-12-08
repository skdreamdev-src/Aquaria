// The art meshes (M37): what Scripts/Editor/ImportArt.py imported from what the Blender generators
// wrote to Art/Export (Scripts/Art/Blender), checked against the generators' records
// (Art/Export/<Kind>/<name>.json) and against the item each mesh draws: inside the envelope of
// the item's shape (so drawing it changes nothing the fish swim around or the player picks),
// coloured, within the triangle budget, and drawn with the art material: the plants (M38) with the
// plant material, which sways each vertex by its "Sway" UV channel times the motion collection's
// Sway. Aquaria.World.ScapeArt tests the tank drawing them, Aquaria.World.WaterEffects the sway's
// following reduced motion. The fish (M39, Aquaria.Art.FishMeshes): one mesh per species, drawn
// with the fish material, which bends it by its "Bend" UV channel and each instance's custom data;
// bent as far as it bends, each keeps within the bounds the swim keeps clear for its species.
// Aquaria.World.FishArt tests the school drawing them. The equipment (M41, Aquaria.Art.EquipmentMeshes):
// one mesh for each part with its own, inside the engine cylinder it replaces, drawn with the
// equipment's material in each part's look; Aquaria.World.TankSetting tests the tank drawing them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaTestHelpers.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Dom/JsonObject.h"
#include "Effects/AquariaWaterEffectsComponent.h"
#include "Fish/AquariaFishBodyPlan.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Effects/AquariaSand.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Tank/AquariaEquipmentArt.h"
#include "Tank/AquariaEquipmentLook.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionParameter.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPreviousFrameSwitch.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionTextureSampleParameter.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Scape/AquariaScapePlacement.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#endif
#if WITH_METADATA
#include "UObject/MetaData.h"
#endif

namespace AquariaArtTests
{
	const TCHAR* const ScapeArtFolder = TEXT("/Game/Aquaria/Art/Scape");
	const TCHAR* const ScapeMaterialPath = TEXT("/Game/Aquaria/Art/Materials/M_AquariaScape.M_AquariaScape");
	const TCHAR* const PlantMaterialPath = TEXT("/Game/Aquaria/Art/Materials/M_AquariaPlant.M_AquariaPlant");
	const TCHAR* const ScapeCatalogPath = TEXT("/Game/Aquaria/Data/Scape/DA_ScapeCatalog_Slice.DA_ScapeCatalog_Slice");
	const TCHAR* const FishArtFolder = TEXT("/Game/Aquaria/Art/Fish");
	const TCHAR* const FishMaterialPath = TEXT("/Game/Aquaria/Art/Materials/M_AquariaFish.M_AquariaFish");
	const TCHAR* const SpeciesCatalogPath = TEXT("/Game/Aquaria/Data/Species/DA_SpeciesCatalog_Slice.DA_SpeciesCatalog_Slice");
	const TCHAR* const EquipmentArtFolder = TEXT("/Game/Aquaria/Art/Equipment");
	const TCHAR* const EquipmentMaterialPath = TEXT("/Game/Aquaria/Effects/M_AquariaEquipment.M_AquariaEquipment");
	/** A fish's vertex may lie this share of its length beyond a swim bound: MakeFish.py keeps 0.002 inside; the rest is FBX rounding. */
	constexpr double FishBoundToleranceShare = 0.001;
	/** The metadata tag ImportArt.py gives a mesh: the geometry hash of the export it came from. */
	const TCHAR* const GeometryTag = TEXT("AquariaGeometry");

	/** Half the engine shapes' size: the art is built in the same 100 cm box (aquaria_art.py). */
	constexpr double HalfCm = 50.0;
	/** The generators allow 0.002 of the box (0.2 cm) outside the envelope; the rest is FBX rounding. */
	constexpr double EnvelopeToleranceCm = 0.25;
	/** ImportArt.py's budget for one mesh (MAX_TRIANGLES). */
	constexpr int32 MaxTriangles = 25000;
	/** A plant's sway (its UV channel 1): its roots (its lowest RootBandCm of the box) stay put, something of it sways. */
	constexpr float RootSwayAtMost = 0.01f;
	constexpr float RootBandCm = 1.0f;
	constexpr float TipSwayAtLeast = 0.1f;

	/**
	 * How far a point of a plant's mesh (cm, mesh space) lies inside the item's footprint, sideways,
	 * at the item's smallest scale, in cm. The placement rules keep the footprint (its shape's widest
	 * outline) GlassClearanceCm from the glass however the item is turned, so the point can move this
	 * much plus the clearance toward the glass before it reaches it.
	 */
	double FootprintRoomCm(const FVector& Point, const UAquariaScapeItemDefinition& Item)
	{
		const FVector ItemCm = Point / (2.0 * HalfCm) * Item.BaseSizeCm;
		const double Room = Item.Shape == EAquariaScapeShape::Block
			? FMath::Min(0.5 * Item.BaseSizeCm.X - FMath::Abs(ItemCm.X), 0.5 * Item.BaseSizeCm.Y - FMath::Abs(ItemCm.Y))
			: 0.5 * FMath::Min(Item.BaseSizeCm.X, Item.BaseSizeCm.Y) - FVector2D(ItemCm.X, ItemCm.Y).Size();
		return Room * Item.MinScale;
	}

	/** What every art material is: lit, opaque, and allowed on the tank's instanced meshes. */
	void TestArtMaterial(FAutomationTestBase& Test, const UMaterial& Material)
	{
		const FString Name = Material.GetName();
		Test.TestEqual(FString::Printf(TEXT("%s is opaque"), *Name), Material.GetBlendMode(), BLEND_Opaque);
		Test.TestTrue(FString::Printf(TEXT("%s is lit"), *Name), Material.GetShadingModels().HasOnlyShadingModel(MSM_DefaultLit));
		Test.TestTrue(FString::Printf(TEXT("%s may be used on instanced meshes (the tank draws the aquascape instanced)"), *Name), Material.GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
	}

	/**
	 * How far a point of a mesh (cm, mesh space) lies outside the engine shape it stands in for
	 * (0 inside). GetShapeTransform sizes an art mesh as it sizes that shape, so a mesh inside it
	 * is drawn inside the item's footprint, height and obstacles. A lying item's mesh stands along
	 * Z like the engine cylinder; the placement rolls it onto the item's width.
	 */
	double EnvelopeExcessCm(const FVector& Point, EAquariaScapeShape Shape)
	{
		const double Box = FMath::Max3(FMath::Abs(Point.X), FMath::Abs(Point.Y), FMath::Abs(Point.Z)) - HalfCm;
		const double Radial = FVector2D(Point.X, Point.Y).Size();
		switch (Shape)
		{
		case EAquariaScapeShape::Rounded:
			return FMath::Max3(Box, Point.Size() - HalfCm, 0.0);
		case EAquariaScapeShape::Upright:
		case EAquariaScapeShape::Lying:
			return FMath::Max3(Box, Radial - HalfCm, 0.0);
		case EAquariaScapeShape::Cone:
			// Radius 50 at Z -50, the point at Z +50 (the engine cone).
			return FMath::Max3(Box, Radial - (HalfCm - Point.Z) * 0.5, 0.0);
		default:
			return FMath::Max(Box, 0.0);
		}
	}

	FString ShapeName(EAquariaScapeShape Shape)
	{
		return StaticEnum<EAquariaScapeShape>()->GetNameStringByValue(static_cast<int64>(Shape)).ToLower();
	}

	/** The generators' records of one kind of art (Art/Export/<Kind>/<name>.json), by mesh name. */
	TMap<FString, TSharedPtr<FJsonObject>> ReadExportRecords(FAutomationTestBase& Test, const TCHAR* Kind)
	{
		TMap<FString, TSharedPtr<FJsonObject>> Records;
		const FString Folder = FPaths::Combine(FPaths::ProjectDir(), TEXT("Art"), TEXT("Export"), Kind);
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Folder, TEXT("*.json")), true, false);
		for (const FString& File : Files)
		{
			FString Text;
			TSharedPtr<FJsonObject> Json;
			if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Folder, File)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
			{
				Test.AddError(FString::Printf(TEXT("Art/Export/%s/%s could not be read"), Kind, *File));
				continue;
			}
			Records.Add(FPaths::GetBaseFilename(File), Json);
		}
		return Records;
	}

	/** Asset names in a content folder, read from disk. */
	TArray<FString> AssetNamesOnDisk(const TCHAR* Folder)
	{
		FString Relative = Folder;
		Relative.RemoveFromStart(TEXT("/Game/"));
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(FPaths::ProjectContentDir(), Relative, TEXT("*.uasset")), true, false);
		for (FString& File : Files)
		{
			File = FPaths::GetBaseFilename(File);
		}
		return Files;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeArtTest, "Aquaria.Art.ScapeMeshes", AquariaTest::Flags)

bool FAquariaScapeArtTest::RunTest(const FString& Parameters)
{
	using namespace AquariaArtTests;

	// The art materials. The plants' also draws both sides of a leaf and sways, by the motion
	// collection's Sway (the game's water effects set it; reduced motion sets it to 0).
	const UMaterial* ScapeMaterial = LoadObject<UMaterial>(nullptr, ScapeMaterialPath);
	if (TestNotNull(TEXT("The aquascape art material is imported"), ScapeMaterial))
	{
		TestArtMaterial(*this, *ScapeMaterial);
	}
	const UMaterial* PlantMaterial = LoadObject<UMaterial>(nullptr, PlantMaterialPath);
	const UAquariaWaterEffectsComponent* Effects = GetDefault<UAquariaWaterEffectsComponent>();
	const UMaterialParameterCollection* Motion = Effects->MotionCollection.LoadSynchronous();
	const FName Sway = UAquariaWaterEffectsComponent::SwayParameter;
	if (TestNotNull(FString::Printf(TEXT("The motion collection the water effects set (%s) is imported"), *Effects->MotionCollection.ToString()), Motion))
	{
		bool bFound = false;
		const float Default = Motion->GetScalarParameterDefaultValue(Sway, bFound);
		TestTrue(TEXT("It has Sway, 1 by default (the plants sway unless the game stills them)"), bFound && Default == 1.0f);
	}
	if (TestNotNull(TEXT("The plant art material is imported"), PlantMaterial))
	{
		TestArtMaterial(*this, *PlantMaterial);
		TestTrue(TEXT("The plant material draws both sides (a leaf is one sheet)"), PlantMaterial->IsTwoSided());
		TestTrue(TEXT("The plant material moves its vertices (World Position Offset: the sway)"), PlantMaterial->HasVertexPositionOffsetConnected());
#if WITH_EDITORONLY_DATA
		bool bReadsSway = false;
		for (const UMaterialExpression* Expression : PlantMaterial->GetExpressions())
		{
			const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression);
			bReadsSway |= Parameter && Motion && Parameter->Collection == Motion && Parameter->ParameterName == Sway && Parameter->ParameterId == Motion->GetParameterId(Sway);
		}
		TestTrue(TEXT("The plant material reads the motion collection's Sway"), bReadsSway);
#endif
	}

	const TMap<FString, TSharedPtr<FJsonObject>> Records = ReadExportRecords(*this, TEXT("Scape"));
	TestTrue(TEXT("The generators' records are in Art/Export/Scape"), Records.Num() > 0);
	const UAquariaScapeCatalog* Catalog = LoadObject<UAquariaScapeCatalog>(nullptr, ScapeCatalogPath);
	if (!TestNotNull(TEXT("The aquascape catalog is imported"), Catalog))
	{
		return false;
	}

	TSet<FString> Drawn;
	for (const UAquariaScapeItemDefinition* Item : Catalog->Items)
	{
		if (!Item)
		{
			continue;
		}
		const FString Id = Item->ItemId.ToString();
		TestTrue(FString::Printf(TEXT("%s has art meshes"), *Id), Item->Meshes.Num() > 0);
		const bool bPlant = Item->Category == EAquariaScapeCategory::Plant;
		const UMaterial* Material = bPlant ? PlantMaterial : ScapeMaterial;
		const TCHAR* const MaterialKey = bPlant ? TEXT("plant") : TEXT("scape");
		for (const TSoftObjectPtr<UStaticMesh>& Art : Item->Meshes)
		{
			const FString Name = Art.GetAssetName();
			const FString What = FString::Printf(TEXT("%s's mesh %s"), *Id, *Name);
			TestEqual(FString::Printf(TEXT("%s is in %s"), *What, ScapeArtFolder), Art.ToSoftObjectPath().GetLongPackageName(), FString::Printf(TEXT("%s/%s"), ScapeArtFolder, *Name));
			TestFalse(FString::Printf(TEXT("%s is used once"), *What), Drawn.Contains(Name));
			Drawn.Add(Name);

			// What the generator wrote it for.
			const TSharedPtr<FJsonObject>* Record = Records.Find(Name);
			if (TestNotNull(FString::Printf(TEXT("%s has a generator record (Art/Export/Scape/%s.json)"), *What, *Name), Record))
			{
				TestEqual(FString::Printf(TEXT("%s was made for this item"), *What), (*Record)->GetStringField(TEXT("item")), Id);
				TestEqual(FString::Printf(TEXT("%s was made for the item's shape"), *What), (*Record)->GetStringField(TEXT("shape")), ShapeName(Item->Shape));
				// ImportArt.py gives a mesh the material its record names ("scape" when none).
				FString RecordMaterial = TEXT("scape");
				(*Record)->TryGetStringField(TEXT("material"), RecordMaterial);
				TestEqual(FString::Printf(TEXT("%s was made for the %s material"), *What, MaterialKey), RecordMaterial, FString(MaterialKey));
			}

			const UStaticMesh* Mesh = Art.LoadSynchronous();
			if (!TestNotNull(FString::Printf(TEXT("%s loads"), *What), Mesh))
			{
				continue;
			}
#if WITH_EDITORONLY_DATA
			TestFalse(FString::Printf(TEXT("%s does not use Nanite (it is small, drawn instanced and lit by vertex colour)"), *What), Mesh->IsNaniteEnabled());
#endif
			TestFalse(FString::Printf(TEXT("%s has no Nanite data to draw"), *What), Mesh->HasValidNaniteData());
			TestEqual(FString::Printf(TEXT("%s has one level of detail"), *What), Mesh->GetNumLODs(), 1);
			const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
			TestTrue(FString::Printf(TEXT("%s draws with %s alone"), *What, Material ? *Material->GetName() : TEXT("its art material")),
				Material && Materials.Num() == 1 && Materials[0].MaterialInterface == Material);
			const UBodySetup* Body = Mesh->GetBodySetup();
			TestTrue(FString::Printf(TEXT("%s has no collision (picking and the fish use the item's shape)"), *What), !Body || Body->AggGeom.GetElementCount() == 0);
			const FBox Bounds = Mesh->GetBoundingBox();
			TestTrue(FString::Printf(TEXT("%s fits the 100 cm box (bounds %s)"), *What, *Bounds.ToString()),
				Bounds.IsValid && Bounds.Min.GetMin() >= -HalfCm - EnvelopeToleranceCm && Bounds.Max.GetMax() <= HalfCm + EnvelopeToleranceCm);

			// What is drawn: the triangles the generator wrote, and a colour for every vertex.
			const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
			if (TestTrue(FString::Printf(TEXT("%s has render data"), *What), RenderData && RenderData->LODResources.Num() > 0))
			{
				const FStaticMeshLODResources& Lod = RenderData->LODResources[0];
				const int32 Triangles = Lod.GetNumTriangles();
				TestTrue(FString::Printf(TEXT("%s has at most %d triangles (%d)"), *What, MaxTriangles, Triangles), Triangles > 0 && Triangles <= MaxTriangles);
				if (Record)
				{
					TestEqual(FString::Printf(TEXT("%s has the generator's triangles"), *What), Triangles, static_cast<int32>((*Record)->GetNumberField(TEXT("triangles"))));
				}
				const uint32 Vertices = Lod.VertexBuffers.PositionVertexBuffer.GetNumVertices();
				TestTrue(FString::Printf(TEXT("%s draws a colour for each of its %u vertices"), *What, Vertices),
					Vertices > 0 && Lod.VertexBuffers.ColorVertexBuffer.GetNumVertices() == Vertices);
				if (bPlant)
				{
					TestTrue(FString::Printf(TEXT("%s draws its sway (UV channel 1; it has %u)"), *What, Lod.GetNumTexCoords()), Lod.GetNumTexCoords() >= 2);
				}
			}

#if WITH_EDITOR
			// The build keeps the file's normals (the generators' hard rims) and makes no lightmap UVs.
			if (TestTrue(FString::Printf(TEXT("%s has a source model"), *What), Mesh->GetNumSourceModels() > 0))
			{
				const FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
				TestFalse(FString::Printf(TEXT("%s keeps the file's normals"), *What), Build.bRecomputeNormals);
				TestFalse(FString::Printf(TEXT("%s makes no lightmap UVs"), *What), Build.bGenerateLightmapUVs);
			}

			// The source mesh: every vertex inside the shape's envelope, and coloured.
			const FMeshDescription* Description = Mesh->GetMeshDescription(0);
			if (TestNotNull(FString::Printf(TEXT("%s has a source mesh"), *What), Description))
			{
				double WorstCm = 0.0;
				for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
				{
					WorstCm = FMath::Max(WorstCm, EnvelopeExcessCm(FVector(Description->GetVertexPosition(Vertex)), Item->Shape));
				}
				TestTrue(FString::Printf(TEXT("%s lies inside its '%s' envelope (worst vertex %.3f cm outside; %.2f allowed)"), *What, *ShapeName(Item->Shape), WorstCm, EnvelopeToleranceCm),
					Description->Vertices().Num() > 0 && WorstCm <= EnvelopeToleranceCm);

				// Colour in RGB, roughness in alpha (ImportArt.py's material reads both): they must
				// vary over the mesh, or the export lost them and the mesh draws in one flat colour.
				const TVertexInstanceAttributesConstRef<FVector4f> Colors = FStaticMeshConstAttributes(*Description).GetVertexInstanceColors();
				FVector4f Low(TNumericLimits<float>::Max());
				FVector4f High(-TNumericLimits<float>::Max());
				for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
				{
					const FVector4f Color = Colors.Get(Instance);
					Low = FVector4f(FMath::Min(Low.X, Color.X), FMath::Min(Low.Y, Color.Y), FMath::Min(Low.Z, Color.Z), FMath::Min(Low.W, Color.W));
					High = FVector4f(FMath::Max(High.X, Color.X), FMath::Max(High.Y, Color.Y), FMath::Max(High.Z, Color.Z), FMath::Max(High.W, Color.W));
				}
				const float Spread = FMath::Max3(High.X - Low.X, High.Y - Low.Y, High.Z - Low.Z);
				TestTrue(FString::Printf(TEXT("%s's colours vary (by %.3f)"), *What, Spread), Spread >= 0.02f);
				TestTrue(FString::Printf(TEXT("%s's colours and roughness are within 0..1"), *What),
					FMath::Min(FMath::Min3(Low.X, Low.Y, Low.Z), Low.W) >= 0.0f && FMath::Max(FMath::Max3(High.X, High.Y, High.Z), High.W) <= 1.0f);

				// A plant's sway (U of UV channel 1, whose V is one value throughout, 0 flipped to 1 by
				// the import: the channel is the generator's "Sway", not its leaf UVs, whose V runs
				// along each leaf): within 0..1, 0 at its roots so it stays
				// planted, enough at its tips to be seen, and never far enough to reach the glass.
				const TVertexInstanceAttributesConstRef<FVector2f> UVs = FStaticMeshConstAttributes(*Description).GetVertexInstanceUVs();
				if (bPlant && TestTrue(FString::Printf(TEXT("%s has a sway channel (UV 1)"), *What), UVs.GetNumChannels() >= 2))
				{
					double ReachCm = 0.0;
					double ClearanceCm = 0.0;
					if (Record)
					{
						(*Record)->TryGetNumberField(TEXT("sway_reach_cm"), ReachCm);
						(*Record)->TryGetNumberField(TEXT("glass_clearance_cm"), ClearanceCm);
					}
					TestTrue(FString::Printf(TEXT("%s was made for a sway reach (%.2f cm) and the placement rules' glass clearance (%.2f cm; the rules' %.2f)"), *What, ReachCm, ClearanceCm, AquariaScapePlacement::GlassClearanceCm),
						ReachCm > 0.0 && FMath::IsNearlyEqual(ClearanceCm, AquariaScapePlacement::GlassClearanceCm));
					float LowestZ = TNumericLimits<float>::Max();
					for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
					{
						LowestZ = FMath::Min(LowestZ, Description->GetVertexPosition(Vertex).Z);
					}
					float LeastSway = TNumericLimits<float>::Max();
					float MostSway = -TNumericLimits<float>::Max();
					float RootSway = 0.0f;
					float LeastV = TNumericLimits<float>::Max();
					float MostV = -TNumericLimits<float>::Max();
					double WorstGlassCm = TNumericLimits<double>::Max();
					for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
					{
						const FVector2f SwayUV = UVs.Get(Instance, 1);
						const FVector Position(Description->GetVertexPosition(Description->GetVertexInstanceVertex(Instance)));
						LeastSway = FMath::Min(LeastSway, SwayUV.X);
						MostSway = FMath::Max(MostSway, SwayUV.X);
						LeastV = FMath::Min(LeastV, SwayUV.Y);
						MostV = FMath::Max(MostV, SwayUV.Y);
						if (Position.Z <= LowestZ + RootBandCm)
						{
							RootSway = FMath::Max(RootSway, SwayUV.X);
						}
						WorstGlassCm = FMath::Min(WorstGlassCm, FootprintRoomCm(Position, *Item) + AquariaScapePlacement::GlassClearanceCm - SwayUV.X * ReachCm);
					}
					TestTrue(FString::Printf(TEXT("%s's sway channel is its sway (V is one value throughout; %.3f..%.3f)"), *What, LeastV, MostV), LeastV == MostV);
					TestTrue(FString::Printf(TEXT("%s's sway is within 0..1 (%.3f..%.3f)"), *What, LeastSway, MostSway), LeastSway >= 0.0f && MostSway <= 1.0f);
					TestTrue(FString::Printf(TEXT("%s's roots (its lowest %.0f cm of the box) stay put (sway at most %.3f; allowed %.2f)"), *What, RootBandCm, RootSway, RootSwayAtMost), RootSway <= RootSwayAtMost);
					TestTrue(FString::Printf(TEXT("%s sways enough to be seen (at most %.3f; at least %.2f wanted)"), *What, MostSway, TipSwayAtLeast), MostSway >= TipSwayAtLeast);
					TestTrue(FString::Printf(TEXT("%s's leaves cannot sway into the glass at the item's smallest scale, wherever it stands (nearest %.3f cm)"), *What, WorstGlassCm), WorstGlassCm >= 0.0);
				}
			}
#endif
#if WITH_METADATA
			// The import is of the export as it is now: Scripts/RunBlender.ps1 changed it otherwise,
			// and Scripts/Editor/ImportArt.py was not run since.
			if (Record)
			{
				const FString* Imported = Mesh->GetPackage()->GetMetaData().FindValue(Mesh, GeometryTag);
				const FString Exported = (*Record)->GetStringField(TEXT("geometry_sha256"));
				TestTrue(FString::Printf(TEXT("%s is imported from its export as it is now (run Scripts/Editor/ImportArt.py after Scripts/RunBlender.ps1)"), *What),
					Imported && *Imported == Exported);
			}
#endif
		}
	}

	// Nothing made or imported that no item draws: a stale mesh would be cooked for nothing.
	for (const TPair<FString, TSharedPtr<FJsonObject>>& Record : Records)
	{
		TestTrue(FString::Printf(TEXT("Art/Export/Scape/%s is drawn by an item"), *Record.Key), Drawn.Contains(Record.Key));
	}
	for (const FString& AssetName : AssetNamesOnDisk(ScapeArtFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s has a generator record"), ScapeArtFolder, *AssetName), Records.Contains(AssetName));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishArtTest, "Aquaria.Art.FishMeshes", AquariaTest::Flags)

bool FAquariaFishArtTest::RunTest(const FString& Parameters)
{
	using namespace AquariaArtTests;
	using namespace AquariaFishBodyPlan;

	// The fish material: the art material's colour, both sides of a fin, and the bend, from the
	// constants the code and the generator use.
	const UMaterial* FishMaterial = LoadObject<UMaterial>(nullptr, FishMaterialPath);
	if (TestNotNull(TEXT("The fish art material is imported"), FishMaterial))
	{
		TestArtMaterial(*this, *FishMaterial);
		TestTrue(TEXT("The fish material draws both sides (a fin is one sheet)"), FishMaterial->IsTwoSided());
		TestTrue(TEXT("The fish material moves its vertices (World Position Offset: the bend)"), FishMaterial->HasVertexPositionOffsetConnected());
		const TPair<const TCHAR*, double> Bend[] = { { TEXT("BendHead"), ArtBendHeadShare }, { TEXT("BendTail"), ArtBendTailShare }, { TEXT("BendWave"), ArtBendWaveRad } };
		for (const TPair<const TCHAR*, double>& Parameter : Bend)
		{
			float Value = -1.0f;
			const bool bFound = FishMaterial->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(Parameter.Key), Value);
			TestTrue(FString::Printf(TEXT("The fish material's %s is AquariaFishBodyPlan's (%g; it has %g)"), Parameter.Key, Parameter.Value, Value),
				bFound && FMath::IsNearlyEqual(static_cast<double>(Value), Parameter.Value, 1e-6));
		}
#if WITH_EDITORONLY_DATA
		// The wiring the bounds were checked for: each frame switch takes this frame's and the
		// last frame's of one value (the phase into the wave, the swing scaled to the mesh's
		// length), u from UV channel 1, a sine of period 2 pi, and the offset turned from the
		// instance's space into the world's.
		const UMaterialExpressionPreviousFrameSwitch* PhaseSwitch = nullptr;
		const UMaterialExpressionPreviousFrameSwitch* SwingSwitch = nullptr;
		int32 Switches = 0;
		bool bSinesWhole = true;
		bool bBendUV = true;
		bool bToWorld = false;
		for (const UMaterialExpression* Expression : FishMaterial->GetExpressions())
		{
			Switches += Cast<UMaterialExpressionPreviousFrameSwitch>(Expression) ? 1 : 0;
			if (const UMaterialExpressionSubtract* Subtract = Cast<UMaterialExpressionSubtract>(Expression))
			{
				PhaseSwitch = Cast<UMaterialExpressionPreviousFrameSwitch>(Subtract->A.Expression) ? Cast<UMaterialExpressionPreviousFrameSwitch>(Subtract->A.Expression) : PhaseSwitch;
			}
			if (const UMaterialExpressionMultiply* Multiply = Cast<UMaterialExpressionMultiply>(Expression))
			{
				const UMaterialExpressionPreviousFrameSwitch* Scaled = Cast<UMaterialExpressionPreviousFrameSwitch>(Multiply->A.Expression);
				if (Scaled)
				{
					SwingSwitch = Scaled;
					TestTrue(FString::Printf(TEXT("The fish material scales the swing to the mesh's %.0f cm (x %g)"), ArtMeshLengthCm, Multiply->ConstB),
						!Multiply->B.Expression && FMath::IsNearlyEqual(static_cast<double>(Multiply->ConstB), ArtMeshLengthCm));
				}
			}
			if (const UMaterialExpressionSine* Sine = Cast<UMaterialExpressionSine>(Expression))
			{
				bSinesWhole &= FMath::IsNearlyEqual(static_cast<double>(Sine->Period), UE_DOUBLE_TWO_PI, 1e-5);
			}
			if (const UMaterialExpressionTextureCoordinate* Coordinate = Cast<UMaterialExpressionTextureCoordinate>(Expression))
			{
				bBendUV &= Coordinate->CoordinateIndex == 1;
			}
			if (const UMaterialExpressionTransform* Transform = Cast<UMaterialExpressionTransform>(Expression))
			{
				bToWorld |= Transform->TransformSourceType == TRANSFORMSOURCE_Local && Transform->TransformType == TRANSFORM_World;
			}
		}
		auto Reads = [](const UMaterialExpressionPreviousFrameSwitch* Switch, int32 Now, int32 Last)
		{
			const UMaterialExpressionPerInstanceCustomData* Current = Switch ? Cast<UMaterialExpressionPerInstanceCustomData>(Switch->CurrentFrame.Expression) : nullptr;
			const UMaterialExpressionPerInstanceCustomData* Previous = Switch ? Cast<UMaterialExpressionPerInstanceCustomData>(Switch->PreviousFrame.Expression) : nullptr;
			return Current && Previous && Current->DataIndex == static_cast<uint32>(Now) && Previous->DataIndex == static_cast<uint32>(Last);
		};
		TestEqual(TEXT("The fish material switches two values to the last frame's (phase and swing)"), Switches, 2);
		TestTrue(FString::Printf(TEXT("Its wave's phase is custom data %d, %d at the last frame"), ArtCustomDataPhase, ArtCustomDataPreviousPhase), Reads(PhaseSwitch, ArtCustomDataPhase, ArtCustomDataPreviousPhase));
		TestTrue(FString::Printf(TEXT("Its swing is custom data %d, %d at the last frame"), ArtCustomDataSwing, ArtCustomDataPreviousSwing), Reads(SwingSwitch, ArtCustomDataSwing, ArtCustomDataPreviousSwing));
		TestTrue(TEXT("Its sines have a period of 2 pi (radians)"), bSinesWhole);
		TestTrue(TEXT("It reads u from UV channel 1 (the Bend channel)"), bBendUV);
		TestTrue(TEXT("It turns the bend from the instance's space into the world's (so it scales with the fish)"), bToWorld);
		// Each fish in its own tone (M43): the colour times custom data ArtCustomDataTone, 1 if unset.
		const UMaterialEditorOnlyData* FishInputs = FishMaterial->GetEditorOnlyData();
		const UMaterialExpressionMultiply* Toned = FishInputs ? Cast<UMaterialExpressionMultiply>(FishInputs->BaseColor.Expression) : nullptr;
		const UMaterialExpressionPerInstanceCustomData* Tone = Toned ? Cast<UMaterialExpressionPerInstanceCustomData>(Toned->B.Expression) : nullptr;
		TestTrue(FString::Printf(TEXT("Its colour is the vertex colour times the fish's tone (custom data %d, 1 if unset)"), ArtCustomDataTone),
			Toned && Cast<UMaterialExpressionPower>(Toned->A.Expression) && Tone && Tone->DataIndex == static_cast<uint32>(ArtCustomDataTone) && Tone->ConstDefaultValue == 1.0f);
#endif
	}

	// The bend itself: still at no swing, at most its envelope, a wave that lags toward the tail.
	TestEqual(TEXT("No swing: no bend"), GetArtBendFraction(0.7, 1.3, 0.0), 0.0);
	TestEqual(TEXT("u is 0 at the snout"), GetArtBendU(0.5), 0.0);
	TestEqual(TEXT("...and 1 at the tail's tip"), GetArtBendU(-0.5), 1.0);
	TestEqual(TEXT("At the snout, the bend is the head's share"), GetArtBendFraction(0.0, HALF_PI, 1.0), ArtBendHeadShare, 1e-12);
	TestEqual(TEXT("At the tail's tip, the head's and the tail's"), GetArtBendFraction(1.0, HALF_PI + ArtBendWaveRad, 1.0), ArtBendHeadShare + ArtBendTailShare, 1e-12);
	TestEqual(TEXT("Not a number bends nothing"), GetArtBendFraction(0.5, NAN, 1.0), 0.0);
	FShape Dead;
	Dead.TailSwingDeg = 30.0;
	TestEqual(TEXT("A dead fish lies straight"), GetArtSwingSine(Dead, true), 0.0);
	TestEqual(TEXT("A living one swings by the sine of its swing"), GetArtSwingSine(Dead, false), 0.5, 1e-12);

	const TMap<FString, TSharedPtr<FJsonObject>> Records = ReadExportRecords(*this, TEXT("Fish"));
	TestTrue(TEXT("The generator's records are in Art/Export/Fish"), Records.Num() > 0);
	const UAquariaSpeciesCatalog* Catalog = LoadObject<UAquariaSpeciesCatalog>(nullptr, SpeciesCatalogPath);
	if (!TestNotNull(TEXT("The species catalog is imported"), Catalog))
	{
		return false;
	}

	TSet<FString> Drawn;
	for (const UAquariaSpeciesDefinition* Species : Catalog->GetSpecies())
	{
		if (!Species)
		{
			continue;
		}
		const FString Id = Species->SpeciesId.ToString();
		if (Species->Mesh.IsNull())
		{
			// Allowed (visual.mesh null): the species is drawn as the placeholder.
			AddInfo(FString::Printf(TEXT("%s has no art mesh: it is drawn as the placeholder"), *Id));
			continue;
		}
		const FString Name = Species->Mesh.GetAssetName();
		const FString What = FString::Printf(TEXT("%s's mesh %s"), *Id, *Name);
		TestEqual(FString::Printf(TEXT("%s is in %s"), *What, FishArtFolder), Species->Mesh.ToSoftObjectPath().GetLongPackageName(), FString::Printf(TEXT("%s/%s"), FishArtFolder, *Name));
		TestFalse(FString::Printf(TEXT("%s is used once"), *What), Drawn.Contains(Name));
		Drawn.Add(Name);
		// The shape the game swims and draws the species with.
		const FShape Shape = Species->MakeSwimProfile().GetShape();

		// What the generator made it for: this species, its proportions and swing, and the bend.
		const TSharedPtr<FJsonObject>* Record = Records.Find(Name);
		if (TestNotNull(FString::Printf(TEXT("%s has a generator record (Art/Export/Fish/%s.json)"), *What, *Name), Record))
		{
			const FJsonObject& Made = **Record;
			TestEqual(FString::Printf(TEXT("%s was made for this species"), *What), Made.GetStringField(TEXT("species")), Id);
			TestEqual(FString::Printf(TEXT("%s was made for the fish material"), *What), Made.GetStringField(TEXT("material")), FString(TEXT("fish")));
			const TPair<const TCHAR*, double> MadeFor[] = {
				{ TEXT("length_cm"), Shape.LengthCm }, { TEXT("height_ratio"), Shape.HeightRatio }, { TEXT("width_ratio"), Shape.WidthRatio },
				{ TEXT("tail_swing_deg"), Shape.TailSwingDeg }, { TEXT("bend_head"), ArtBendHeadShare }, { TEXT("bend_tail"), ArtBendTailShare },
				{ TEXT("bend_wave"), ArtBendWaveRad } };
			for (const TPair<const TCHAR*, double>& Field : MadeFor)
			{
				double Value = -1.0;
				const bool bSame = Made.TryGetNumberField(Field.Key, Value) && FMath::IsNearlyEqual(Value, Field.Value, 1e-9);
				TestTrue(FString::Printf(TEXT("%s was made and checked for %s %g (it was for %g: run Scripts/Art/Blender/MakeFish.py and ImportArt.py again)"), *What, Field.Key, Field.Value, Value), bSame);
			}
		}

		const UStaticMesh* Mesh = Species->Mesh.LoadSynchronous();
		if (!TestNotNull(FString::Printf(TEXT("%s loads"), *What), Mesh))
		{
			continue;
		}
#if WITH_EDITORONLY_DATA
		TestFalse(FString::Printf(TEXT("%s does not use Nanite"), *What), Mesh->IsNaniteEnabled());
#endif
		TestFalse(FString::Printf(TEXT("%s has no Nanite data to draw"), *What), Mesh->HasValidNaniteData());
		TestEqual(FString::Printf(TEXT("%s has one level of detail"), *What), Mesh->GetNumLODs(), 1);
		const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
		TestTrue(FString::Printf(TEXT("%s draws with M_AquariaFish alone"), *What), FishMaterial && Materials.Num() == 1 && Materials[0].MaterialInterface == FishMaterial);
		const UBodySetup* Body = Mesh->GetBodySetup();
		TestTrue(FString::Printf(TEXT("%s has no collision (picking and the swim use the fish's bounds)"), *What), !Body || Body->AggGeom.GetElementCount() == 0);

		const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
		if (TestTrue(FString::Printf(TEXT("%s has render data"), *What), RenderData && RenderData->LODResources.Num() > 0))
		{
			const FStaticMeshLODResources& Lod = RenderData->LODResources[0];
			const int32 Triangles = Lod.GetNumTriangles();
			TestTrue(FString::Printf(TEXT("%s has at most %d triangles (%d)"), *What, MaxTriangles, Triangles), Triangles > 0 && Triangles <= MaxTriangles);
			if (Record)
			{
				TestEqual(FString::Printf(TEXT("%s has the generator's triangles"), *What), Triangles, static_cast<int32>((*Record)->GetNumberField(TEXT("triangles"))));
			}
			const uint32 Vertices = Lod.VertexBuffers.PositionVertexBuffer.GetNumVertices();
			TestTrue(FString::Printf(TEXT("%s draws a colour for each of its %u vertices"), *What, Vertices), Vertices > 0 && Lod.VertexBuffers.ColorVertexBuffer.GetNumVertices() == Vertices);
			TestTrue(FString::Printf(TEXT("%s draws its bend (UV channel 1; it has %u)"), *What, Lod.GetNumTexCoords()), Lod.GetNumTexCoords() >= 2);
		}

#if WITH_EDITOR
		if (TestTrue(FString::Printf(TEXT("%s has a source model"), *What), Mesh->GetNumSourceModels() > 0))
		{
			const FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
			TestFalse(FString::Printf(TEXT("%s keeps the file's normals"), *What), Build.bRecomputeNormals);
			TestFalse(FString::Printf(TEXT("%s makes no lightmap UVs"), *What), Build.bGenerateLightmapUVs);
		}

		const FMeshDescription* Description = Mesh->GetMeshDescription(0);
		if (TestNotNull(FString::Printf(TEXT("%s has a source mesh"), *What), Description) && Description->Vertices().Num() > 0)
		{
			const TVertexInstanceAttributesConstRef<FVector2f> UVs = FStaticMeshConstAttributes(*Description).GetVertexInstanceUVs();
			const TVertexInstanceAttributesConstRef<FVector4f> Colors = FStaticMeshConstAttributes(*Description).GetVertexInstanceColors();
			if (TestTrue(FString::Printf(TEXT("%s has a bend channel (UV 1)"), *What), UVs.GetNumChannels() >= 2))
			{
				// Every vertex, bent as far as the material bends it at the species' swing (its
				// envelope: the bend at the phase whose sine is 1), within the bounds the swim keeps
				// clear for the species, and straight within a dead fish's at every roll.
				const double SwingSine = GetArtSwingSine(Shape, false);
				const double LevelHalf = GetLevelHalfHeightCm(Shape) / Shape.LengthCm;
				double RestingHalf[91];
				for (int32 Roll = 0; Roll <= 90; ++Roll)
				{
					RestingHalf[Roll] = GetRestingHalfHeightCm(Shape, Roll) / Shape.LengthCm;
				}
				double Worst = -1.0;
				FString WorstBound;
				FVector WorstPoint = FVector::ZeroVector;
				auto Consider = [&](double Excess, const TCHAR* Bound, const FVector& Point)
				{
					if (Excess > Worst)
					{
						Worst = Excess;
						WorstBound = Bound;
						WorstPoint = Point;
					}
				};
				double WorstU = 0.0;
				float LeastV = TNumericLimits<float>::Max();
				float MostV = -TNumericLimits<float>::Max();
				double WidestBentCm = 0.0;
				FVector4f Low(TNumericLimits<float>::Max());
				FVector4f High(-TNumericLimits<float>::Max());
				for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
				{
					const FVector MeshCm(Description->GetVertexPosition(Description->GetVertexInstanceVertex(Instance)));
					const FVector P = MeshCm / ArtMeshLengthCm;
					const FVector2f BendUV = UVs.Get(Instance, 1);
					WorstU = FMath::Max(WorstU, FMath::Abs(BendUV.X - GetArtBendU(P.X)));
					LeastV = FMath::Min(LeastV, BendUV.Y);
					MostV = FMath::Max(MostV, BendUV.Y);
					const double Bend = FMath::Abs(GetArtBendFraction(BendUV.X, HALF_PI + ArtBendWaveRad * BendUV.X, SwingSine));
					const double ReachY = FMath::Abs(P.Y) + Bend;
					WidestBentCm = FMath::Max(WidestBentCm, ReachY * ArtMeshLengthCm);
					Consider(FMath::Sqrt(P.X * P.X + ReachY * ReachY + P.Z * P.Z) - GetMaxExtentFraction(Shape), TEXT("reach from the centre"), P);
					Consider(FMath::Abs(P.X) - GetMaxAxialExtentFraction(Shape), TEXT("length"), P);
					for (int32 Bank = 0; Bank <= static_cast<int32>(MaxBankDeg); ++Bank)
					{
						const double Rad = FMath::DegreesToRadians(static_cast<double>(Bank));
						Consider(ReachY * FMath::Sin(Rad) + FMath::Abs(P.Z) * FMath::Cos(Rad) - LevelHalf, TEXT("height swimming level, banked"), P);
					}
					for (int32 Roll = 0; Roll <= 90; ++Roll)
					{
						const double Rad = FMath::DegreesToRadians(static_cast<double>(Roll));
						Consider(FMath::Abs(P.Y) * FMath::Sin(Rad) + FMath::Abs(P.Z) * FMath::Cos(Rad) - RestingHalf[Roll], TEXT("height lying dead"), P);
					}
					const FVector4f Color = Colors.Get(Instance);
					Low = FVector4f(FMath::Min(Low.X, Color.X), FMath::Min(Low.Y, Color.Y), FMath::Min(Low.Z, Color.Z), FMath::Min(Low.W, Color.W));
					High = FVector4f(FMath::Max(High.X, Color.X), FMath::Max(High.Y, Color.Y), FMath::Max(High.Z, Color.Z), FMath::Max(High.W, Color.W));
				}
				TestTrue(FString::Printf(TEXT("%s's bend channel is u along the fish, 0.5 - x (worst off by %.5f)"), *What, WorstU), WorstU <= 1e-4);
				TestTrue(FString::Printf(TEXT("%s's bend channel is its bend (V is one value throughout; %.3f..%.3f)"), *What, LeastV, MostV), LeastV == MostV);
				TestTrue(FString::Printf(TEXT("%s, bent as far as it bends, keeps within the swim's bounds (worst %.4f of its length beyond the %s, at %s; %.4f allowed)"),
					*What, Worst, *WorstBound, *WorstPoint.ToString(), FishBoundToleranceShare), Worst <= FishBoundToleranceShare);
				const float Spread = FMath::Max3(High.X - Low.X, High.Y - Low.Y, High.Z - Low.Z);
				TestTrue(FString::Printf(TEXT("%s's colours vary (by %.3f)"), *What, Spread), Spread >= 0.02f);
				TestTrue(FString::Printf(TEXT("%s's colours and roughness are within 0..1"), *What),
					FMath::Min(FMath::Min3(Low.X, Low.Y, Low.Z), Low.W) >= 0.0f && FMath::Max(FMath::Max3(High.X, High.Y, High.Z), High.W) <= 1.0f);
				// Its bounds reach as far sideways as its tail bends, so a bent tail is never culled.
				const FBox Bounds = Mesh->GetBoundingBox();
				TestTrue(FString::Printf(TEXT("%s's bounds hold it bent (%.2f cm to each side; bounds %s)"), *What, WidestBentCm, *Bounds.ToString()),
					Bounds.IsValid && Bounds.Max.Y >= WidestBentCm && Bounds.Min.Y <= -WidestBentCm);
				TestTrue(FString::Printf(TEXT("%s fits the 100 cm box (bounds %s)"), *What, *Bounds.ToString()),
					Bounds.Min.GetMin() >= -HalfCm - EnvelopeToleranceCm && Bounds.Max.GetMax() <= HalfCm + EnvelopeToleranceCm);
			}
		}
#endif
#if WITH_METADATA
		if (Record)
		{
			const FString* Imported = Mesh->GetPackage()->GetMetaData().FindValue(Mesh, GeometryTag);
			TestTrue(FString::Printf(TEXT("%s is imported from its export as it is now (run Scripts/Editor/ImportArt.py after Scripts/RunBlender.ps1)"), *What),
				Imported && *Imported == (*Record)->GetStringField(TEXT("geometry_sha256")));
		}
#endif
	}

	for (const TPair<FString, TSharedPtr<FJsonObject>>& Record : Records)
	{
		TestTrue(FString::Printf(TEXT("Art/Export/Fish/%s is drawn by a species"), *Record.Key), Drawn.Contains(Record.Key));
	}
	for (const FString& AssetName : AssetNamesOnDisk(FishArtFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s has a generator record"), FishArtFolder, *AssetName), Records.Contains(AssetName));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaMeshVariantTest, "Aquaria.Scape.MeshVariant", AquariaTest::Flags)

bool FAquariaMeshVariantTest::RunTest(const FString& Parameters)
{
	using namespace AquariaScapePlacement;

	const FGuid Id(0x12345678u, 0x9abcdef0u, 0x0fedcba9u, 0x87654321u);
	TestEqual(TEXT("No meshes: variant 0"), GetMeshVariant(Id, 0), 0);
	TestEqual(TEXT("One mesh: variant 0"), GetMeshVariant(Id, 1), 0);
	TestEqual(TEXT("A negative count: variant 0"), GetMeshVariant(Id, -3), 0);
	TestEqual(TEXT("The same id always gets the same variant"), GetMeshVariant(Id, 3), GetMeshVariant(FGuid(Id.A, Id.B, Id.C, Id.D), 3));
	// Pinned: the variant is part of how a saved aquarium looks, so it must not change between
	// versions or machines. The values are 32-bit FNV-1a over the id's sixteen bytes (A, B, C, D,
	// each least significant byte first), worked out apart from the game's code.
	TestEqual(TEXT("Pinned: 1-2-3-4 hashes to 1041505217"), GetMeshVariant(FGuid(1u, 2u, 3u, 4u), 1041505218), 1041505217);
	TestEqual(TEXT("Pinned: 1-2-3-4 of 7 is 4"), GetMeshVariant(FGuid(1u, 2u, 3u, 4u), 7), 4);
	TestEqual(TEXT("Pinned: 1-2-3-4 of 3 is 2"), GetMeshVariant(FGuid(1u, 2u, 3u, 4u), 3), 2);
	TestEqual(TEXT("Pinned: the test id hashes to 911079637"), GetMeshVariant(Id, 911079638), 911079637);
	TestEqual(TEXT("Pinned: the test id of 7 is 6"), GetMeshVariant(Id, 7), 6);

	// Spread: ids made one after another use every variant, in roughly equal shares.
	constexpr int32 Count = 3;
	constexpr int32 Ids = 3000;
	int32 Uses[Count] = {};
	bool bInRange = true;
	for (int32 Index = 0; Index < Ids; ++Index)
	{
		const int32 Variant = GetMeshVariant(FGuid(0xA0000000u + Index, 0x1000u * Index, 77u, 0xFFFFFFFFu - Index), Count);
		bInRange &= Variant >= 0 && Variant < Count;
		Uses[FMath::Clamp(Variant, 0, Count - 1)] += 1;
	}
	TestTrue(TEXT("Every variant is within the count"), bInRange);
	for (int32 Variant = 0; Variant < Count; ++Variant)
	{
		TestTrue(FString::Printf(TEXT("Variant %d is used about a third of the time (%d of %d)"), Variant, Uses[Variant], Ids), Uses[Variant] > Ids / Count * 8 / 10 && Uses[Variant] < Ids / Count * 12 / 10);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSettingMaterialsTest, "Aquaria.Art.SettingMaterials", AquariaTest::Flags)

bool FAquariaSettingMaterialsTest::RunTest(const FString& Parameters)
{
	// The tank's setting (M40): what Scripts/Editor/BuildEffects.py builds and the tank relies on.
	auto Load = [this](const TCHAR* Name) -> const UMaterial*
	{
		const UMaterial* Material = LoadObject<UMaterial>(nullptr, *FString::Printf(TEXT("/Game/Aquaria/Effects/%s.%s"), Name, Name));
		TestNotNull(FString::Printf(TEXT("%s is built (Scripts/Editor/BuildEffects.py)"), Name), Material);
		return Material;
	};
	auto HasParameter = [](const UMaterial& Material, EMaterialParameterType Type, const TCHAR* Name)
	{
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Material.GetAllParameterInfoOfType(Type, Infos, Ids);
		return Infos.ContainsByPredicate([Name](const FMaterialParameterInfo& Info) { return Info.Name == FName(Name); });
	};

	if (const UMaterial* Caustics = Load(TEXT("M_AquariaCaustics")))
	{
		TestEqual(TEXT("The caustics are a decal"), Caustics->MaterialDomain.GetValue(), MD_DeferredDecal);
#if WITH_EDITORONLY_DATA
		// The slope from the scene's normal, not from the position's change across the screen,
		// which broke along outlines (dots) and could not tell up from down (streaks under stones).
		bool bReadsNormal = false;
		bool bDerivatives = false;
		for (const UMaterialExpression* Expression : Caustics->GetExpressions())
		{
			const UMaterialExpressionSceneTexture* Scene = Cast<UMaterialExpressionSceneTexture>(Expression);
			bReadsNormal |= Scene && Scene->SceneTextureId == PPI_WorldNormal;
			bDerivatives |= Expression && (Expression->IsA<UMaterialExpressionDDX>() || Expression->IsA<UMaterialExpressionDDY>());
		}
		TestTrue(TEXT("The caustics fade by the surface's own normal (the scene's world normal)"), bReadsNormal);
		TestFalse(TEXT("...not by screen derivatives of the position"), bDerivatives);
#endif
	}

	if (const UMaterial* Substrate = Load(TEXT("M_AquariaSubstrate")))
	{
		TestEqual(TEXT("The substrate is opaque"), Substrate->GetBlendMode(), BLEND_Opaque);
		TestTrue(TEXT("...and lit"), Substrate->GetShadingModels().HasOnlyShadingModel(MSM_DefaultLit));
		TestFalse(TEXT("...writing a world-space normal (each face takes the sand along its own axes)"), static_cast<bool>(Substrate->bTangentSpaceNormal));
		TestTrue(TEXT("...with the sand's colours and normals as parameters"),
			HasParameter(*Substrate, EMaterialParameterType::Texture, TEXT("Albedo")) && HasParameter(*Substrate, EMaterialParameterType::Texture, TEXT("Normal")));
		float Tile = -1.0f;
		TestTrue(FString::Printf(TEXT("...repeating it every AquariaSand::TileCm (%g cm; its default is %g)"), AquariaSand::TileCm, Tile),
			Substrate->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(TEXT("TileCm")), Tile) && FMath::IsNearlyEqual(static_cast<double>(Tile), AquariaSand::TileCm));
		float SideGlow = -1.0f;
		TestTrue(TEXT("...its sides glowing by SideGlow (M42), 0 until the tank sets it"),
			Substrate->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(TEXT("SideGlow")), SideGlow) && SideGlow == 0.0f);
#if WITH_EDITORONLY_DATA
		// The glow: the sand's own colour (Albedo) x SideGlow, shaped by the face's normal (none on
		// the top, lit directly) and by its height in the box (local position).
		TSet<FName> GlowFrom;
		bool bByNormal = false;
		bool bByHeight = false;
		TArray<const UMaterialExpression*> Open;
		const UMaterialExpression* Emissive = Substrate->GetEditorOnlyData() ? Substrate->GetEditorOnlyData()->EmissiveColor.Expression : nullptr;
		if (Emissive)
		{
			Open.Add(Emissive);
		}
		for (int32 Visited = 0; !Open.IsEmpty() && Visited < 256; ++Visited)
		{
			UMaterialExpression* Expression = const_cast<UMaterialExpression*>(Open.Pop());
			if (const UMaterialExpressionParameter* Parameter = Cast<UMaterialExpressionParameter>(Expression))
			{
				GlowFrom.Add(Parameter->ParameterName);
			}
			if (const UMaterialExpressionTextureSampleParameter* Texture = Cast<UMaterialExpressionTextureSampleParameter>(Expression))
			{
				GlowFrom.Add(Texture->ParameterName);
			}
			bByNormal |= Expression->IsA<UMaterialExpressionVertexNormalWS>();
			bByHeight |= Expression->IsA<UMaterialExpressionLocalPosition>();
			for (FExpressionInputIterator Input(Expression); Input; ++Input)
			{
				if (Input.Input->Expression)
				{
					Open.Add(Input.Input->Expression);
				}
			}
		}
		TestTrue(TEXT("...glowing (Emissive Color) in its own colour x SideGlow, by the face's normal and its height"),
			Emissive && GlowFrom.Contains(TEXT("Albedo")) && GlowFrom.Contains(TEXT("SideGlow")) && bByNormal && bByHeight);
#endif
	}

	if (const UMaterial* Backdrop = Load(TEXT("M_AquariaBackdrop")))
	{
		TestEqual(TEXT("The backdrop is opaque"), Backdrop->GetBlendMode(), BLEND_Opaque);
		TestTrue(TEXT("...with its colour (the algae film moves it), its glow's colour and its glow as parameters"),
			HasParameter(*Backdrop, EMaterialParameterType::Vector, TEXT("Color")) && HasParameter(*Backdrop, EMaterialParameterType::Vector, TEXT("GlowColor"))
			&& HasParameter(*Backdrop, EMaterialParameterType::Scalar, TEXT("Glow")));
#if WITH_EDITORONLY_DATA
		// The parameters the glow is made from: GlowColor and Glow, not Color, which an algae film
		// turns green and brighter.
		TSet<FName> GlowFrom;
		TArray<const UMaterialExpression*> Open;
		const UMaterialExpression* Emissive = Backdrop->GetEditorOnlyData() ? Backdrop->GetEditorOnlyData()->EmissiveColor.Expression : nullptr;
		if (Emissive)
		{
			Open.Add(Emissive);
		}
		for (int32 Visited = 0; !Open.IsEmpty() && Visited < 256; ++Visited)
		{
			UMaterialExpression* Expression = const_cast<UMaterialExpression*>(Open.Pop());
			if (const UMaterialExpressionParameter* Parameter = Cast<UMaterialExpressionParameter>(Expression))
			{
				GlowFrom.Add(Parameter->ParameterName);
			}
			for (FExpressionInputIterator Input(Expression); Input; ++Input)
			{
				if (Input.Input->Expression)
				{
					Open.Add(Input.Input->Expression);
				}
			}
		}
		TestTrue(TEXT("...glowing (Emissive Color) in GlowColor x Glow, not in its surface's Color"),
			Emissive && GlowFrom.Contains(TEXT("GlowColor")) && GlowFrom.Contains(TEXT("Glow")) && !GlowFrom.Contains(TEXT("Color")));
#endif
	}

	if (const UMaterial* Bubble = Load(TEXT("M_AquariaBubble")))
	{
		TestEqual(TEXT("A bubble adds light to what is behind it"), Bubble->GetBlendMode(), BLEND_Additive);
		TestTrue(TEXT("...unlit"), Bubble->GetShadingModels().HasOnlyShadingModel(MSM_Unlit));
		TestTrue(TEXT("...on instanced meshes (the bubbles are drawn instanced)"), Bubble->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
		TestTrue(TEXT("...with its colour and brightness as parameters"),
			HasParameter(*Bubble, EMaterialParameterType::Vector, TEXT("Color")) && HasParameter(*Bubble, EMaterialParameterType::Scalar, TEXT("Brightness")));
	}

	if (const UMaterial* Equipment = Load(TEXT("M_AquariaEquipment")))
	{
		TestEqual(TEXT("The equipment is opaque"), Equipment->GetBlendMode(), BLEND_Opaque);
		TestTrue(TEXT("...and lit"), Equipment->GetShadingModels().HasOnlyShadingModel(MSM_DefaultLit));
		TestTrue(TEXT("...on instanced meshes"), Equipment->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
#if WITH_EDITORONLY_DATA
		// Each part's look from its instance's custom data (AquariaEquipmentLook): the colour from
		// 0, 1 and 2 (appended in that order), shaded by the mesh's vertex colour decoded from sRGB
		// (M41: the art's greys; white on the engine cylinder), the roughness from 3 and the
		// metallic from 4.
		const UMaterialEditorOnlyData* Inputs = Equipment->GetEditorOnlyData();
		auto DataIndex = [](const UMaterialExpression* Expression)
		{
			const UMaterialExpressionPerInstanceCustomData* Data = Cast<UMaterialExpressionPerInstanceCustomData>(Expression);
			return Data ? static_cast<int32>(Data->DataIndex) : INDEX_NONE;
		};
		const UMaterialExpressionMultiply* Shaded = Inputs ? Cast<UMaterialExpressionMultiply>(Inputs->BaseColor.Expression) : nullptr;
		const UMaterialExpressionAppendVector* Color = Shaded ? Cast<UMaterialExpressionAppendVector>(Shaded->A.Expression) : nullptr;
		const UMaterialExpressionAppendVector* RedGreen = Color ? Cast<UMaterialExpressionAppendVector>(Color->A.Expression) : nullptr;
		TestTrue(TEXT("Its colour is custom data 0, 1 and 2"), RedGreen && DataIndex(RedGreen->A.Expression) == 0 && DataIndex(RedGreen->B.Expression) == 1
			&& DataIndex(Color->B.Expression) == 2);
		const UMaterialExpressionPower* Decoded = Shaded ? Cast<UMaterialExpressionPower>(Shaded->B.Expression) : nullptr;
		TestTrue(TEXT("...shaded by the vertex colour, decoded from sRGB (a power of 2.2)"),
			Decoded && Cast<UMaterialExpressionVertexColor>(Decoded->Base.Expression) && FMath::IsNearlyEqual(Decoded->ConstExponent, 2.2f));
		TestTrue(FString::Printf(TEXT("Its roughness is custom data %d"), AquariaEquipmentLook::CustomDataRoughness),
			Inputs && DataIndex(Inputs->Roughness.Expression) == AquariaEquipmentLook::CustomDataRoughness);
		TestTrue(FString::Printf(TEXT("Its metallic is custom data %d"), AquariaEquipmentLook::CustomDataMetallic),
			Inputs && DataIndex(Inputs->Metallic.Expression) == AquariaEquipmentLook::CustomDataMetallic);
		TestEqual(TEXT("A look is five floats"), AquariaEquipmentLook::CustomDataCount, 5);
#endif
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentArtTest, "Aquaria.Art.EquipmentMeshes", AquariaTest::Flags)

bool FAquariaEquipmentArtTest::RunTest(const FString& Parameters)
{
	using namespace AquariaArtTests;

	// The equipment's art (M41): one mesh for each part that has its own, made by
	// Scripts/Art/Blender/MakeEquipment.py and drawn with the equipment's material, which takes each
	// part's look from its instance (AquariaEquipmentLook) and shades it by the mesh's vertex colour.
	const UMaterial* Material = LoadObject<UMaterial>(nullptr, EquipmentMaterialPath);
	TestNotNull(TEXT("The equipment's material is built (Scripts/Editor/BuildEffects.py)"), Material);
	const TMap<FString, TSharedPtr<FJsonObject>> Records = ReadExportRecords(*this, TEXT("Equipment"));
	TestEqual(TEXT("Art/Export/Equipment holds one record for each part with its own mesh"), Records.Num(), AquariaEquipmentArt::ArtCount - 1);

	TSet<FString> Drawn;
	for (int32 Index = 1; Index < AquariaEquipmentArt::ArtCount; ++Index)
	{
		const EAquariaPartArt Art = static_cast<EAquariaPartArt>(Index);
		const FString Name = AquariaEquipmentArt::GetMeshName(Art).ToString();
		const FString What = FString::Printf(TEXT("%s (%s)"), *Name, *AquariaEquipmentArt::GetPartKey(Art));
		Drawn.Add(Name);
		TestEqual(FString::Printf(TEXT("%s is in %s"), *What, EquipmentArtFolder), AquariaEquipmentArt::GetMeshPath(Art).GetLongPackageName(), FString::Printf(TEXT("%s/%s"), EquipmentArtFolder, *Name));

		const TSharedPtr<FJsonObject>* Record = Records.Find(Name);
		if (TestNotNull(FString::Printf(TEXT("%s has a generator record (Art/Export/Equipment/%s.json)"), *What, *Name), Record))
		{
			TestEqual(FString::Printf(TEXT("%s was made for its part"), *What), (*Record)->GetStringField(TEXT("part")), AquariaEquipmentArt::GetPartKey(Art));
			TestEqual(FString::Printf(TEXT("%s was made inside the engine cylinder"), *What), (*Record)->GetStringField(TEXT("shape")), FString(TEXT("upright")));
			FString RecordMaterial;
			(*Record)->TryGetStringField(TEXT("material"), RecordMaterial);
			TestEqual(FString::Printf(TEXT("%s was made for the equipment's material"), *What), RecordMaterial, FString(TEXT("equipment")));
		}

		const UStaticMesh* Mesh = Cast<UStaticMesh>(AquariaEquipmentArt::GetMeshPath(Art).TryLoad());
		if (!TestNotNull(FString::Printf(TEXT("%s loads"), *What), Mesh))
		{
			continue;
		}
		TestFalse(FString::Printf(TEXT("%s has no Nanite data to draw"), *What), Mesh->HasValidNaniteData());
		TestEqual(FString::Printf(TEXT("%s has one level of detail"), *What), Mesh->GetNumLODs(), 1);
		const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
		TestTrue(FString::Printf(TEXT("%s draws with the equipment's material alone"), *What),
			Material && Materials.Num() == 1 && Materials[0].MaterialInterface == Material);
		const UBodySetup* Body = Mesh->GetBodySetup();
		TestTrue(FString::Printf(TEXT("%s has no collision"), *What), !Body || Body->AggGeom.GetElementCount() == 0);

		const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
		if (TestTrue(FString::Printf(TEXT("%s has render data"), *What), RenderData && RenderData->LODResources.Num() > 0))
		{
			const FStaticMeshLODResources& Lod = RenderData->LODResources[0];
			const int32 Triangles = Lod.GetNumTriangles();
			TestTrue(FString::Printf(TEXT("%s has at most %d triangles (%d)"), *What, MaxTriangles, Triangles), Triangles > 0 && Triangles <= MaxTriangles);
			if (Record)
			{
				TestEqual(FString::Printf(TEXT("%s has the generator's triangles"), *What), Triangles, static_cast<int32>((*Record)->GetNumberField(TEXT("triangles"))));
			}
			const uint32 Vertices = Lod.VertexBuffers.PositionVertexBuffer.GetNumVertices();
			TestTrue(FString::Printf(TEXT("%s draws a shade for each of its %u vertices"), *What, Vertices),
				Vertices > 0 && Lod.VertexBuffers.ColorVertexBuffer.GetNumVertices() == Vertices);
		}

#if WITH_EDITOR
		// Inside the cylinder it replaces, so the layout's transform keeps it within the part.
		const FMeshDescription* Description = Mesh->GetMeshDescription(0);
		if (TestNotNull(FString::Printf(TEXT("%s has a source mesh"), *What), Description))
		{
			double WorstCm = 0.0;
			for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
			{
				WorstCm = FMath::Max(WorstCm, EnvelopeExcessCm(FVector(Description->GetVertexPosition(Vertex)), EAquariaScapeShape::Upright));
			}
			TestTrue(FString::Printf(TEXT("%s lies inside the engine cylinder (worst vertex %.3f cm outside; %.2f allowed)"), *What, WorstCm, EnvelopeToleranceCm),
				Description->Vertices().Num() > 0 && WorstCm <= EnvelopeToleranceCm);
			// Shades, not colours: grey (R = G = B), varying over the mesh (grooves, slots, dials).
			const TVertexInstanceAttributesConstRef<FVector4f> Colors = FStaticMeshConstAttributes(*Description).GetVertexInstanceColors();
			float Low = TNumericLimits<float>::Max();
			float High = -TNumericLimits<float>::Max();
			float WorstGrey = 0.0f;
			for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
			{
				const FVector4f Color = Colors.Get(Instance);
				Low = FMath::Min(Low, Color.X);
				High = FMath::Max(High, Color.X);
				WorstGrey = FMath::Max(WorstGrey, FMath::Max(FMath::Abs(Color.X - Color.Y), FMath::Abs(Color.X - Color.Z)));
			}
			TestTrue(FString::Printf(TEXT("%s's shades are greys (worst %.4f off)"), *What, WorstGrey), WorstGrey <= 0.002f);
			TestTrue(FString::Printf(TEXT("%s's shades vary (%.3f..%.3f) and stay within 0..1"), *What, Low, High), High - Low >= 0.1f && Low >= 0.0f && High <= 1.0f);
		}
#endif
#if WITH_METADATA
		if (Record)
		{
			const FString* Imported = Mesh->GetPackage()->GetMetaData().FindValue(Mesh, GeometryTag);
			TestTrue(FString::Printf(TEXT("%s is imported from its export as it is now (run Scripts/Editor/ImportArt.py after Scripts/RunBlender.ps1)"), *What),
				Imported && *Imported == (*Record)->GetStringField(TEXT("geometry_sha256")));
		}
#endif
	}
	for (const TPair<FString, TSharedPtr<FJsonObject>>& Record : Records)
	{
		TestTrue(FString::Printf(TEXT("Art/Export/Equipment/%s draws a part"), *Record.Key), Drawn.Contains(Record.Key));
	}
	for (const FString& AssetName : AssetNamesOnDisk(EquipmentArtFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s has a generator record"), EquipmentArtFolder, *AssetName), Records.Contains(AssetName));
	}
	return true;
}

#endif
