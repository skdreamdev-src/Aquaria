// The art meshes (M37): what Scripts/Editor/ImportArt.py imported from what the Blender generators
// wrote to Art/Export (Scripts/Art/Blender), checked against the generators' records
// (Art/Export/<Kind>/<name>.json) and against the item each mesh draws: inside the envelope of
// the item's shape (so drawing it changes nothing the fish swim around or the player picks),
// coloured, within the triangle budget, and drawn with the art material. Aquaria.World.ScapeArt
// tests the tank drawing them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaTestHelpers.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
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
	const TCHAR* const ScapeCatalogPath = TEXT("/Game/Aquaria/Data/Scape/DA_ScapeCatalog_Slice.DA_ScapeCatalog_Slice");
	/** The metadata tag ImportArt.py gives a mesh: the geometry hash of the export it came from. */
	const TCHAR* const GeometryTag = TEXT("AquariaGeometry");

	/** Half the engine shapes' size: the art is built in the same 100 cm box (aquaria_art.py). */
	constexpr double HalfCm = 50.0;
	/** The generators allow 0.002 of the box (0.2 cm) outside the envelope; the rest is FBX rounding. */
	constexpr double EnvelopeToleranceCm = 0.25;
	/** ImportArt.py's budget for one mesh (MAX_TRIANGLES). */
	constexpr int32 MaxTriangles = 25000;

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

	// The art material: lit, opaque, and allowed on the tank's instanced meshes.
	const UMaterial* Material = LoadObject<UMaterial>(nullptr, ScapeMaterialPath);
	if (TestNotNull(TEXT("The aquascape art material is imported"), Material))
	{
		TestEqual(TEXT("It is opaque"), Material->GetBlendMode(), BLEND_Opaque);
		TestTrue(TEXT("It is lit"), Material->GetShadingModels().HasOnlyShadingModel(MSM_DefaultLit));
		TestTrue(TEXT("It may be used on instanced meshes (the tank draws the aquascape instanced)"), Material->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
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
		if (Item->Category != EAquariaScapeCategory::Plant)
		{
			TestTrue(FString::Printf(TEXT("%s (hardscape) has art meshes"), *Id), Item->Meshes.Num() > 0);
		}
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
			TestTrue(FString::Printf(TEXT("%s draws with the art material alone"), *What), Materials.Num() == 1 && Materials[0].MaterialInterface == Material);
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

#endif
