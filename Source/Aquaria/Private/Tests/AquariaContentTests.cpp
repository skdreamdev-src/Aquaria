// M2 content tests. First the data rules, with transient definitions: tank geometry, validation,
// the tank's starting state and the filter layout. Then the real content: the imported data
// assets and the startup map's tank against Data/*.json, which catches a stale import, a hand
// edit in the editor, or an orphaned asset. Last, the engine shapes the placeholders are drawn
// with, against the sizes the drawing code assumes.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaFiltration.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "Tank/AquariaTankActor.h"
#include "Tank/AquariaTankGeometry.h"
#include <limits>

#if WITH_EDITOR
#include "MeshDescription.h"
#endif

namespace AquariaContentTests
{
	const TCHAR* const SpeciesFolder = TEXT("/Game/Aquaria/Data/Species");
	const TCHAR* const FilterFolder = TEXT("/Game/Aquaria/Data/Filters");
	const TCHAR* const ScapeFolder = TEXT("/Game/Aquaria/Data/Scape");
	const TCHAR* const MediaFolder = TEXT("/Game/Aquaria/Data/Media");
	const TCHAR* const EquipmentFolder = TEXT("/Game/Aquaria/Data/Equipment");
	const TCHAR* const ObjectivesFolder = TEXT("/Game/Aquaria/Data/Objectives");
	const TCHAR* const TanksFolder = TEXT("/Game/Aquaria/Data/Tanks");

	/** Whether a geometry is the JSON "geometry" object's (tank_formats.json). */
	bool SameGeometry(const FJsonObject& Geometry, const FAquariaTankGeometry& Value)
	{
		return Value.InteriorWidthCm == Geometry.GetNumberField(TEXT("interior_width_cm"))
			&& Value.InteriorDepthCm == Geometry.GetNumberField(TEXT("interior_depth_cm"))
			&& Value.InteriorHeightCm == Geometry.GetNumberField(TEXT("interior_height_cm"))
			&& Value.WaterLevelCm == Geometry.GetNumberField(TEXT("water_level_cm"))
			&& Value.SubstrateDepthCm == Geometry.GetNumberField(TEXT("substrate_depth_cm"))
			&& Value.GlassThicknessCm == Geometry.GetNumberField(TEXT("glass_thickness_cm"))
			&& Value.StandHeightCm == Geometry.GetNumberField(TEXT("stand_height_cm"));
	}

	/** Whether a medium spec holds the values of a filter_media.json entry. */
	bool SameMedium(const FJsonObject& Json, const FAquariaMediaSlotSpec& Spec);
	const TCHAR* const StartupMapObject = TEXT("/Game/Aquaria/Maps/L_Aquarium.L_Aquarium");

	bool ContainsText(const TArray<FString>& Messages, const TCHAR* Fragment)
	{
		return Messages.ContainsByPredicate([Fragment](const FString& Message) { return Message.Contains(Fragment); });
	}

	bool SameBox(const FBox& A, const FBox& B, double Tolerance = 1e-9)
	{
		return A.Min.Equals(B.Min, Tolerance) && A.Max.Equals(B.Max, Tolerance);
	}

	/** Whether a size is a whole number of hundredths of a centimetre (as the messages name sizes needed). */
	bool IsWholeHundredth(double SizeCm)
	{
		return FMath::Abs(SizeCm * 100.0 - FMath::RoundToDouble(SizeCm * 100.0)) < 1e-6;
	}

	/**
	 * The size a message names: the number right after Before, where a space and After follow it
	 * ("needs a tank at least " 31.2 " cm wide inside"). False if no message has one.
	 */
	bool FindNamedSize(const TArray<FString>& Messages, const TCHAR* Before, const TCHAR* After, double& OutSize)
	{
		for (const FString& Message : Messages)
		{
			for (int32 At = Message.Find(Before, ESearchCase::CaseSensitive); At != INDEX_NONE; At = Message.Find(Before, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1))
			{
				FString Number;
				FString Tail;
				if (Message.Mid(At + FCString::Strlen(Before)).Split(TEXT(" "), &Number, &Tail) && Number.IsNumeric() && Tail.StartsWith(After, ESearchCase::CaseSensitive))
				{
					OutSize = FCString::Atod(*Number);
					return true;
				}
			}
		}
		return false;
	}

	TSharedPtr<FJsonObject> LoadDataFile(FAutomationTestBase& Test, const TCHAR* FileName)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), FileName);
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			Test.AddError(FString::Printf(TEXT("Cannot read %s."), *Path));
			return nullptr;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			Test.AddError(FString::Printf(TEXT("%s is not valid JSON."), *Path));
			return nullptr;
		}
		// tank_setup.json names its format from schema 2 (M23); the other files are at 1.
		const int32 Expected = FCString::Strcmp(FileName, TEXT("tank_setup.json")) == 0 ? 2 : 1;
		if (Root->GetIntegerField(TEXT("schema_version")) != Expected)
		{
			Test.AddError(FString::Printf(TEXT("%s has an unsupported schema_version."), *Path));
			return nullptr;
		}
		return Root;
	}

	/** JSON enum text ("semi_aggressive") names this enum value ("SemiAggressive"), ignoring case and underscores. */
	template <typename TEnum>
	bool SameEnum(const FString& JsonText, TEnum Value)
	{
		const FString Name = StaticEnum<TEnum>()->GetNameStringByValue(static_cast<int64>(Value));
		return JsonText.Replace(TEXT("_"), TEXT("")).Equals(Name, ESearchCase::IgnoreCase);
	}

	FVector VectorFrom(const TArray<TSharedPtr<FJsonValue>>& Values)
	{
		return Values.Num() == 3 ? FVector(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber()) : FVector(std::numeric_limits<double>::quiet_NaN());
	}

	/** Colours are stored as floats, so compare them with a float tolerance. */
	bool SameColor(const TArray<TSharedPtr<FJsonValue>>& Values, const FLinearColor& Color)
	{
		if (Values.Num() != 3 && Values.Num() != 4)
		{
			return false;
		}
		const FLinearColor Expected(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber(), Values.Num() == 4 ? Values[3]->AsNumber() : 1.0);
		return Color.Equals(Expected, 1e-6f);
	}

	/** An entry's "unlock" (M20) against the imported rule: the reputation exactly, the objectives in order. */
	bool SameUnlock(const FJsonObject& Json, const FAquariaUnlockRule& Rule)
	{
		const TSharedPtr<FJsonObject>* Unlock = nullptr;
		if (!Json.TryGetObjectField(TEXT("unlock"), Unlock) || !Unlock->IsValid() || (*Unlock)->GetNumberField(TEXT("min_reputation")) != Rule.MinReputation)
		{
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>& Objectives = (*Unlock)->GetArrayField(TEXT("objectives"));
		if (Objectives.Num() != Rule.RequiredObjectives.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Objectives.Num(); ++Index)
		{
			if (FName(*Objectives[Index]->AsString()) != Rule.RequiredObjectives[Index])
			{
				return false;
			}
		}
		return true;
	}

	bool SameRange(const FJsonObject& Json, const FAquariaToleranceRange& Range)
	{
		return Range.Min == Json.GetNumberField(TEXT("min")) && Range.Max == Json.GetNumberField(TEXT("max")) && Range.Preferred == Json.GetNumberField(TEXT("preferred"));
	}

	bool SameMedium(const FJsonObject& Json, const FAquariaMediaSlotSpec& Spec)
	{
		return Spec.MediaId == FName(*Json.GetStringField(TEXT("id")))
			&& SameEnum(Json.GetStringField(TEXT("process")), Spec.Process)
			&& Spec.CaptureEfficiency == Json.GetNumberField(TEXT("capture_efficiency"))
			&& Spec.DebrisCapacityMg == Json.GetNumberField(TEXT("debris_capacity_mg"))
			&& Spec.BioCapacityMgNPerDay == Json.GetNumberField(TEXT("bio_capacity_mg_n_per_day"))
			&& SameEnum(Json.GetStringField(TEXT("chemical_target")), Spec.ChemicalTarget)
			&& Spec.ChemicalCapacity == Json.GetNumberField(TEXT("chemical_capacity_mg"))
			&& Spec.ChemicalEfficiency == Json.GetNumberField(TEXT("chemical_efficiency"));
	}

	template <typename T>
	T* LoadContent(const TCHAR* Folder, const FString& AssetName)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), Folder, *AssetName, *AssetName));
	}

	/** Asset names (without extension) in a content folder, read from disk. */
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

// ---------------------------------------------------------------------------------------------
// Data rules (transient definitions)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankGeometryTest, "Aquaria.Content.TankGeometry", AquariaTest::Flags)

bool FAquariaTankGeometryTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const FAquariaTankGeometry Geometry;
	TArray<FString> Errors;
	TestTrue(TEXT("The default (slice) geometry is valid"), Geometry.Validate(Errors));
	TestEqual(TEXT("Water volume: 120 x 45 cm footprint x (47 - 5) cm of water above the sand = 226.8 L"), Geometry.GetWaterVolumeL(), 226.8, 1e-9);
	TestEqual(TEXT("Gross volume: 120 x 45 x 50 cm = 270 L"), Geometry.GetGrossVolumeL(), 270.0, 1e-9);
	TestTrue(TEXT("Water box: inside the glass, from the sand to the surface"), SameBox(Geometry.GetWaterBox(), FBox(FVector(-22.5, -60.0, 5.0), FVector(22.5, 60.0, 47.0))));
	TestTrue(TEXT("Substrate box: the bottom 5 cm inside the glass"), SameBox(Geometry.GetSubstrateBox(), FBox(FVector(-22.5, -60.0, 0.0), FVector(22.5, 60.0, 5.0))));
	TestTrue(TEXT("Outer box: 1 cm glass on the sides and bottom, open top"), SameBox(Geometry.GetOuterBox(), FBox(FVector(-23.5, -61.0, -1.0), FVector(23.5, 61.0, 50.0))));
	TestEqual(TEXT("The room floor is the stand height below the bottom glass"), Geometry.GetFloorZ(), -81.0, 1e-9);

	auto ErrorsOf = [](const FAquariaTankGeometry& Candidate)
	{
		TArray<FString> Found;
		Candidate.Validate(Found);
		return Found;
	};
	FAquariaTankGeometry Overfull;
	Overfull.WaterLevelCm = 55.0;
	TestTrue(TEXT("Water above the top of the glass is rejected"), ContainsText(ErrorsOf(Overfull), TEXT("WaterLevelCm")));
	FAquariaTankGeometry Shallow;
	Shallow.WaterLevelCm = 12.0;
	TestTrue(TEXT("Less than 10 cm of water above the sand is rejected"), ContainsText(ErrorsOf(Shallow), TEXT("at least 10 cm deep")));
	// Decimal sizes carry floating-point error (16.4 - 6.4 is 9.999999999999998): exactly 10 cm passes.
	FAquariaTankGeometry JustDeepEnough;
	JustDeepEnough.SubstrateDepthCm = 6.4;
	JustDeepEnough.WaterLevelCm = 16.4;
	TestTrue(TEXT("Exactly 10 cm of water above 6.4 cm of sand is accepted"), ErrorsOf(JustDeepEnough).IsEmpty());
	JustDeepEnough.WaterLevelCm = 16.39;
	TestTrue(TEXT("9.99 cm of water above the sand is rejected"), ContainsText(ErrorsOf(JustDeepEnough), TEXT("at least 10 cm deep")));
	// The message gives the depth to the nearest 0.000001 cm, so a depth just short of 10 cm does
	// not read as 10 (as %g would print it).
	FAquariaTankGeometry JustShort;
	JustShort.SubstrateDepthCm = 6.0;
	JustShort.WaterLevelCm = 15.999997;
	TestTrue(TEXT("9.999997 cm of water above the sand is rejected and given as it is"), ContainsText(ErrorsOf(JustShort), TEXT("at least 10 cm deep (is 9.999997)")));
	FAquariaTankGeometry NotANumber;
	NotANumber.InteriorWidthCm = std::numeric_limits<double>::quiet_NaN();
	TestTrue(TEXT("A non-finite width is rejected"), ContainsText(ErrorsOf(NotANumber), TEXT("InteriorWidthCm")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDefinitionValidationTest, "Aquaria.Content.DefinitionValidation", AquariaTest::Flags)

bool FAquariaDefinitionValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TStrongObjectPtr<UAquariaSpeciesDefinition> Species = AquariaTest::MakeSpecies(TEXT("species.test"), 4.0, 1.0, 0.3, 0.8);
	TArray<FString> Errors;
	TArray<FString> SpeciesWarnings;
	TestTrue(TEXT("The test species is valid"), Species->Validate(Errors, SpeciesWarnings));
	TestEqual(TEXT("The test species has no warnings"), SpeciesWarnings.Num(), 0);

	// An unusually heavy (or light) build that is still possible is only a warning.
	for (const double MassG : { 6.0, 0.05 })
	{
		const TStrongObjectPtr<UAquariaSpeciesDefinition> Unusual = AquariaTest::MakeSpecies(TEXT("species.test"), 4.0, MassG, 0.3, 0.8);
		TArray<FString> Found;
		TArray<FString> Warnings;
		TestTrue(FString::Printf(TEXT("A 4 cm fish of %g g is valid"), MassG), Unusual->Validate(Found, Warnings));
		TestTrue(FString::Printf(TEXT("A 4 cm fish of %g g gets a warning about its mass"), MassG), ContainsText(Warnings, TEXT("is unusual for AdultLengthCm")));
	}

	// Every broken value is reported, naming what is wrong.
	struct FSpeciesCase
	{
		const TCHAR* Expected;
		TFunction<void(UAquariaSpeciesDefinition&)> Break;
	};
	const FSpeciesCase SpeciesCases[] = {
		{ TEXT("SpeciesId"), [](UAquariaSpeciesDefinition& S) { S.SpeciesId = TEXT("has a space"); } },
		{ TEXT("CommonName"), [](UAquariaSpeciesDefinition& S) { S.CommonName = FText::GetEmpty(); } },
		{ TEXT("Habitat"), [](UAquariaSpeciesDefinition& S) { S.Habitat = FText::GetEmpty(); } },
		{ TEXT("AdultLengthCm"), [](UAquariaSpeciesDefinition& S) { S.AdultLengthCm = 0.1; } },
		{ TEXT("AdultBodyMassG"), [](UAquariaSpeciesDefinition& S) { S.Sim.AdultBodyMassG = 0.0; } },
		{ TEXT("AdultBodyMassG must be within 0.001..10000 g"), [](UAquariaSpeciesDefinition& S) { S.Sim.AdultBodyMassG = 20000.0; } },
		// Body mass against length (condition factor 100 W / L^3): a 4 cm fish of 1 kg or of 1 mg
		// is a unit mix-up.
		{ TEXT("check the units"), [](UAquariaSpeciesDefinition& S) { S.Sim.AdultBodyMassG = 1000.0; } },
		{ TEXT("check the units"), [](UAquariaSpeciesDefinition& S) { S.Sim.AdultBodyMassG = 0.001; } },
		{ TEXT("TemperatureC range is invalid"), [](UAquariaSpeciesDefinition& S) { S.Sim.TemperatureC = FAquariaToleranceRange(28.0, 22.0, 25.0); } },
		{ TEXT("Ph range"), [](UAquariaSpeciesDefinition& S) { S.Sim.Ph = FAquariaToleranceRange(6.0, 16.0, 7.0); } },
		{ TEXT("MaxSpeedCmPerSec"), [](UAquariaSpeciesDefinition& S) { S.MaxSpeedCmPerSec = S.CruiseSpeedCmPerSec - 1.0; } },
		{ TEXT("Swim height fractions"), [](UAquariaSpeciesDefinition& S) { S.SwimHeightMinFraction = 0.9; S.SwimHeightMaxFraction = 0.2; } },
		{ TEXT("BodyHeightRatio"), [](UAquariaSpeciesDefinition& S) { S.BodyHeightRatio = std::numeric_limits<double>::quiet_NaN(); } },
		{ TEXT("PriceCoins must be within 0..1e+06 (is -2)"), [](UAquariaSpeciesDefinition& S) { S.PriceCoins = -2; } },
	};
	for (const FSpeciesCase& Case : SpeciesCases)
	{
		const TStrongObjectPtr<UAquariaSpeciesDefinition> Broken = AquariaTest::MakeSpecies(TEXT("species.test"), 4.0, 1.0, 0.3, 0.8);
		Case.Break(*Broken);
		TArray<FString> Found;
		const bool bValid = Broken->Validate(Found);
		TestTrue(FString::Printf(TEXT("Species: a broken value is reported (%s)"), Case.Expected), !bValid && ContainsText(Found, Case.Expected));
	}

	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	Errors.Reset();
	TestTrue(TEXT("The test filter model is valid"), Model->Validate(Errors));

	struct FFilterCase
	{
		const TCHAR* Expected;
		TFunction<void(UAquariaFilterModelDefinition&)> Break;
	};
	const FFilterCase FilterCases[] = {
		{ TEXT("ModelId"), [](UAquariaFilterModelDefinition& M) { M.Spec.ModelId = NAME_None; } },
		{ TEXT("mechanical medium"), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots.RemoveAt(0); } },
		{ TEXT("biological filtration"), [](UAquariaFilterModelDefinition& M) { for (FAquariaMediaSlotSpec& Slot : M.Spec.MediaSlots) { Slot.BioCapacityMgNPerDay = 0.0; } } },
		{ TEXT("repeats MediaId"), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots[1].MediaId = M.Spec.MediaSlots[0].MediaId; } },
		{ TEXT("negative or non-finite capacity"), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots[0].DebrisCapacityMg = -5.0; } },
		{ TEXT("NominalFlowLph"), [](UAquariaFilterModelDefinition& M) { M.Spec.NominalFlowLph = 0.0; } },
		{ TEXT("FootprintCm"), [](UAquariaFilterModelDefinition& M) { M.FootprintCm.Z = 0.0; } },
		{ TEXT("MaintenanceNotes"), [](UAquariaFilterModelDefinition& M) { M.MaintenanceNotes = FText::GetEmpty(); } },
		{ TEXT("CaptureEfficiency must be within 0..1"), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots[0].CaptureEfficiency = std::numeric_limits<double>::quiet_NaN(); } },
		{ TEXT("mechanical but captures nothing"), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots[0].CaptureEfficiency = 0.0; } },
		{ TEXT("Only a chemical medium may have a ChemicalTarget."), [](UAquariaFilterModelDefinition& M) { M.Spec.MediaSlots[1].ChemicalTarget = EAquariaChemicalTarget::Ammonia; } },
		// Filter types (M14).
		{ TEXT("SurfaceAgitation must be within 0..5"), [](UAquariaFilterModelDefinition& M) { M.Spec.SurfaceAgitation = 6.0; } },
		{ TEXT("AirLiftWaterPerAir must be within 0..10"), [](UAquariaFilterModelDefinition& M) { M.Spec.AirLiftWaterPerAir = -1.0; } },
		{ TEXT("Only a sponge filter is driven by air"), [](UAquariaFilterModelDefinition& M) { M.Spec.AirLiftWaterPerAir = 1.5; M.Spec.PowerW = 0.0; } },
		// Wear (M16): a filter's own pump wears out; an air-driven one has none.
		{ TEXT("A filter with its own pump needs PumpLifeHours > 0"), [](UAquariaFilterModelDefinition& M) { M.Spec.PumpLifeHours = 0.0; } },
		{ TEXT("PumpLifeHours must be within 0..1e+06 (is -1)"), [](UAquariaFilterModelDefinition& M) { M.Spec.PumpLifeHours = -1.0; } },
		// Prices (M18): whole coins, 0 to a million.
		{ TEXT("PriceCoins and ServiceCoins must be within 0..1e+06 (are -1 and 0)"), [](UAquariaFilterModelDefinition& M) { M.PriceCoins = -1; } },
		{ TEXT("PriceCoins and ServiceCoins must be within 0..1e+06 (are 0 and 2000000)"), [](UAquariaFilterModelDefinition& M) { M.ServiceCoins = 2000000; } },
		{ TEXT("An air-driven filter has no pump of its own to wear: PumpLifeHours must be 0."),
			[](UAquariaFilterModelDefinition& M) { M.FilterType = EAquariaFilterType::Sponge; M.Spec.AirLiftWaterPerAir = 1.5; M.Spec.PowerW = 0.0; } },
		{ TEXT("A sponge filter is driven by the air pump's air: it needs AirLiftWaterPerAir > 0."), [](UAquariaFilterModelDefinition& M) { M.FilterType = EAquariaFilterType::Sponge; } },
		{ TEXT("An air-driven filter uses no power of its own"), [](UAquariaFilterModelDefinition& M) { M.FilterType = EAquariaFilterType::Sponge; M.Spec.AirLiftWaterPerAir = 1.5; } },
		{ TEXT("must be at most the body's radius, half the smaller of FootprintCm X and Y (2): the outlet"),
			[](UAquariaFilterModelDefinition& M) { M.FilterType = EAquariaFilterType::Internal; M.FootprintCm = FVector(4.0, 5.0, 18.0); M.OutletPipeRadiusCm = 3.0; } },
		{ TEXT("(2): the lift tube stands on the body's axis"),
			[](UAquariaFilterModelDefinition& M) { M.FilterType = EAquariaFilterType::Sponge; M.Spec.AirLiftWaterPerAir = 1.5; M.Spec.PowerW = 0.0; M.FootprintCm = FVector(4.0, 4.0, 14.0); M.OutletPipeRadiusCm = 2.5; } },
	};
	for (const FFilterCase& Case : FilterCases)
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Broken = AquariaTest::MakeFilterModel();
		Case.Break(*Broken);
		TArray<FString> Found;
		const bool bValid = Broken->Validate(Found);
		TestTrue(FString::Printf(TEXT("Filter: a broken value is reported (%s)"), Case.Expected), !bValid && ContainsText(Found, Case.Expected));
	}

	// A model's chemical slot must take something up (an unimported asset's slot has no target).
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> WithCarbon = AquariaTest::MakeFilterModelWithCarbon();
		TArray<FString> Found;
		TestTrue(FString::Printf(TEXT("The test filter with carbon is valid (%s)"), *FString::Join(Found, TEXT(" | "))), WithCarbon->Validate(Found));
		WithCarbon->Spec.MediaSlots[2].ChemicalTarget = EAquariaChemicalTarget::None;
		Found.Reset();
		TestTrue(TEXT("Filter: a chemical slot that takes up nothing is reported"), !WithCarbon->Validate(Found) && ContainsText(Found, TEXT("chemical but takes up nothing")));
	}

	// Filter media (M11): each process needs the values that make it do anything.
	const AquariaTest::FTestMedia Media;
	for (const UAquariaFilterMediaDefinition* Medium : Media.Catalog->Media)
	{
		TArray<FString> Found;
		TestTrue(FString::Printf(TEXT("%s is valid (%s)"), *Medium->GetMediaId().ToString(), *FString::Join(Found, TEXT(" | "))), Medium->Validate(Found));
	}
	struct FMediumCase
	{
		const TCHAR* Expected;
		const UAquariaFilterMediaDefinition* From;
		TFunction<void(UAquariaFilterMediaDefinition&)> Break;
	};
	const FMediumCase MediumCases[] = {
		{ TEXT("must start with \"media.\""), Media.Sponge.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.MediaId = TEXT("sponge"); } },
		{ TEXT("DisplayName must be set."), Media.Sponge.Get(), [](UAquariaFilterMediaDefinition& M) { M.DisplayName = FText::GetEmpty(); } },
		{ TEXT("CareNotes must be written."), Media.Rings.Get(), [](UAquariaFilterMediaDefinition& M) { M.CareNotes = FText::GetEmpty(); } },
		{ TEXT("Capacities must be within 0..1e+07."), Media.Rings.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.BioCapacityMgNPerDay = 2.0e7; } },
		{ TEXT("A mechanical medium needs DebrisCapacityMg > 0 and CaptureEfficiency > 0."), Media.Floss.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.DebrisCapacityMg = 0.0; } },
		{ TEXT("A biological medium needs BioCapacityMgNPerDay > 0."), Media.Rings.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.BioCapacityMgNPerDay = 0.0; } },
		{ TEXT("A chemical medium needs a ChemicalTarget"), Media.Carbon.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.ChemicalTarget = EAquariaChemicalTarget::None; } },
		{ TEXT("A chemical medium needs a ChemicalTarget"), Media.Zeolite.Get(), [](UAquariaFilterMediaDefinition& M) { M.Spec.ChemicalCapacity = 0.0; } },
		{ TEXT("PriceCoins must be within 0..1e+06 (is -3)"), Media.Floss.Get(), [](UAquariaFilterMediaDefinition& M) { M.PriceCoins = -3; } },
	};
	for (const FMediumCase& Case : MediumCases)
	{
		const TStrongObjectPtr<UAquariaFilterMediaDefinition> Broken = AquariaTest::MakeMedium(Case.From->Spec);
		Case.Break(*Broken);
		TArray<FString> Found;
		const bool bValid = Broken->Validate(Found);
		TestTrue(FString::Printf(TEXT("Medium: a broken value is reported (%s; got: %s)"), Case.Expected, *FString::Join(Found, TEXT(" | "))), !bValid && ContainsText(Found, Case.Expected));
	}
	{
		const TStrongObjectPtr<UAquariaFilterMediaDefinition> Twin = AquariaTest::MakeMedium(Media.Sponge->Spec);
		const TStrongObjectPtr<UAquariaFilterMediaDefinition> Bad = AquariaTest::MakeMedium(Media.Rings->Spec);
		Bad->Spec.MediaId = TEXT("media.bad_rings");
		Bad->Spec.BioCapacityMgNPerDay = 0.0;
		const TStrongObjectPtr<UAquariaFilterMediaCatalog> Catalog(NewObject<UAquariaFilterMediaCatalog>(GetTransientPackage()));
		Catalog->Media = { Media.Sponge.Get(), nullptr, Twin.Get(), Bad.Get() };
		TArray<FString> Found;
		TestFalse(TEXT("A broken media catalog is invalid"), Catalog->Validate(Found));
		const FString All = FString::Join(Found, TEXT(" | "));
		TestTrue(FString::Printf(TEXT("Every media catalog problem is reported (%s)"), *All), Found.Num() == 3 && All.Contains(TEXT("Catalog medium 1 is missing."))
			&& All.Contains(TEXT("Catalog medium 2 repeats the id media.sponge.")) && All.Contains(TEXT("Catalog medium 3 (media.bad_rings): A biological medium needs")));
		TestTrue(TEXT("The catalog finds media by id"), Catalog->FindMedium(TEXT("media.bad_rings")) == Bad.Get() && !Catalog->FindMedium(TEXT("media.nothing")));
		const TArray<const UAquariaFilterMediaDefinition*> Mechanical = Media.Catalog->GetMediaFor(EAquariaFilterProcess::Mechanical);
		TestTrue(TEXT("The catalog lists a process's media in catalog order"), Mechanical.Num() == 2 && Mechanical[0] == Media.Sponge.Get() && Mechanical[1] == Media.Floss.Get());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankStartingStateTest, "Aquaria.Content.TankStartingState", AquariaTest::Flags)

bool FAquariaTankStartingStateTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();

	const AquariaTest::FTestScape Scape;
	FAquariaTankSetup Setup = AquariaTest::MakeSetup(Small.Get(), Large.Get(), Scape);
	Setup.Stocking.Add({ Small.Get(), 3 }); // a second entry of a species continues its ordinals
	auto Place = [](const UAquariaScapeItemDefinition* Item, double X, double Y, double Scale = 1.0, double YawDeg = 0.0)
	{
		FAquariaScapePlacement Placement;
		Placement.Item = const_cast<UAquariaScapeItemDefinition*>(Item);
		Placement.PositionCm = FVector2D(X, Y);
		Placement.Scale = Scale;
		Placement.YawDeg = YawDeg;
		return Placement;
	};
	Setup.Scape.Add(Place(Scape.Fern.Get(), -8.0, 30.0));
	Setup.Scape.Add(Place(Scape.Stone.Get(), 10.0, 0.0, 1.0, -90.0));
	Setup.InitialAobMaturity = 0.4;
	Setup.InitialNobMaturity = 0.2;
	Setup.InitialHunger = 0.7;

	TArray<FString> Errors;
	TArray<FString> Warnings;
	TestTrue(TEXT("The setup is valid"), AquariaTankSetup::Validate(Setup, Model.Get(), Errors, Warnings));
	TestEqual(TEXT("The setup has no warnings"), Warnings.Num(), 0);

	const FGuid TankId(0x1A, 0x2B, 0x3C, 0x4D);
	const FAquariaTankState State = AquariaTankSetup::BuildInitialState(TankId, Setup, *Model);
	TestEqual(TEXT("The state belongs to the tank"), State.TankId, TankId);
	TestEqual(TEXT("Water volume comes from the geometry"), State.Water.VolumeL, Setup.Geometry.GetWaterVolumeL(), 1e-9);
	TestEqual(TEXT("Water temperature comes from the setup"), State.Water.TemperatureC, 25.0, 1e-12);
	TestEqual(TEXT("Water pH comes from the setup"), State.Water.Ph, Setup.Ph, 1e-9);
	TestEqual(TEXT("Water KH comes from the setup"), State.Water.GetKhDkh(), Setup.KhDkh, 1e-9);
	TestEqual(TEXT("Every stocked fish exists (6 + 2 + 3)"), State.Fish.Num(), 11);

	// Heat (M12): the setup's room, the geometry's heat loss and the setup's heater.
	TestTrue(TEXT("The room comes from the setup"), State.Room == Setup.Room);
	TestEqual(TEXT("The heat loss comes from the geometry (glass to the water level, surface and floor)"), State.HeatLossWPerK,
		FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, FAquariaSimTuning()), 1e-12);
	TestTrue(TEXT("...about 14.7 W per degC for the slice tank"), FMath::IsNearlyEqual(State.HeatLossWPerK, 14.7, 0.05));
	TestFalse(TEXT("A new state does not wait for its setup's heaters"), State.bHeatersFromSetup);
	if (TestEqual(TEXT("The tank has the setup's heater"), State.Heaters.Num(), 1))
	{
		const FAquariaHeaterState& Heater = State.Heaters[0];
		TestEqual(TEXT("The heater id derives from the tank id"), Heater.HeaterId, AquariaTankSetup::MakeHeaterId(TankId));
		TestTrue(TEXT("...of the setup's model, at its setpoint, switched on"), Heater.ModelId == FName(TEXT("heater.test_200w")) && Heater.PowerW == 200.0
			&& Heater.SetpointC == 25.0 && Heater.bPowered && Heater.EnergyUsedWh == 0.0);
	}
	{
		FAquariaSimTuning Warmer;
		Warmer.SurfaceHeatLossWPerM2K *= 2.0;
		const FAquariaTankState Tuned = AquariaTankSetup::BuildInitialState(TankId, Setup, *Model, &Warmer);
		TestTrue(TEXT("The heat loss follows the tuning it is built with"), Tuned.HeatLossWPerK > State.HeatLossWPerK);
		FAquariaTankSetup NoHeater = Setup;
		NoHeater.HeaterModel = nullptr;
		TestTrue(TEXT("Without a heater model the tank starts without a heater"), AquariaTankSetup::BuildInitialState(TankId, NoHeater, *Model).Heaters.IsEmpty());
	}

	// Light and air (M13): the setup's light on its timer and its air pump in its mode.
	TestFalse(TEXT("A new state does not wait for its setup's lights or air pumps"), State.bLightsFromSetup || State.bAirPumpsFromSetup);
	if (TestEqual(TEXT("The tank has the setup's light"), State.Lights.Num(), 1))
	{
		const FAquariaLightState& Light = State.Lights[0];
		TestEqual(TEXT("The light id derives from the tank id"), Light.LightId, AquariaTankSetup::MakeLightId(TankId));
		TestTrue(TEXT("...of the setup's model, on the setup's timer, switched on"), Light.ModelId == FName(TEXT("light.test_planted")) && Light.Intensity == 1.0
			&& Light.PowerW == 20.0 && Light.OnHour == 10.0 && Light.OffHour == 20.0 && Light.bPowered && Light.EnergyUsedWh == 0.0);
	}
	if (TestEqual(TEXT("The tank has the setup's air pump"), State.AirPumps.Num(), 1))
	{
		const FAquariaAirPumpState& Pump = State.AirPumps[0];
		TestEqual(TEXT("The air pump id derives from the tank id"), Pump.AirPumpId, AquariaTankSetup::MakeAirPumpId(TankId));
		TestTrue(TEXT("...of the setup's model, in the setup's mode"), Pump.ModelId == FName(TEXT("air_pump.test_medium")) && Pump.AirflowLph == 150.0
			&& Pump.PowerW == 4.0 && Pump.Mode == EAquariaAirPumpMode::Off && Pump.EnergyUsedWh == 0.0);
	}
	{
		FAquariaTankSetup Bare = Setup;
		Bare.LightModel = nullptr;
		Bare.AirPumpModel = nullptr;
		const FAquariaTankState BareState = AquariaTankSetup::BuildInitialState(TankId, Bare, *Model);
		TestTrue(TEXT("Without models the tank starts without a light or an air pump"), BareState.Lights.IsEmpty() && BareState.AirPumps.IsEmpty());
	}

	if (TestEqual(TEXT("The tank has exactly one filter (filtration is mandatory)"), State.Filters.Num(), 1))
	{
		const FAquariaFilterState& Filter = State.Filters[0];
		TestEqual(TEXT("The filter id derives from the tank id"), Filter.FilterId, AquariaTankSetup::MakeFilterId(TankId));
		TestEqual(TEXT("The filter is the assigned model"), Filter.ModelId, FName(TEXT("filter.test_canister")));
		TestEqual(TEXT("The filter's media come from the model"), Filter.MediaSlots.Num(), Model->Spec.MediaSlots.Num());
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (Slot.BioCapacityMgNPerDay > 0.0)
			{
				TestEqual(TEXT("Media start with the setup's ammonia-oxidizer maturity"), Slot.AobMaturity, 0.4, 1e-12);
				TestEqual(TEXT("Media start with the setup's nitrite-oxidizer maturity"), Slot.NobMaturity, 0.2, 1e-12);
			}
		}
	}

	if (State.Fish.Num() == 11)
	{
		// Order: entry 0 (6 small), entry 1 (2 large), entry 2 (3 more small, ordinals 6..8).
		TestEqual(TEXT("First fish id"), State.Fish[0].FishId, AquariaTankSetup::MakeFishId(TankId, TEXT("species.test_small"), 0));
		TestEqual(TEXT("Large fish ids start at ordinal 0"), State.Fish[6].FishId, AquariaTankSetup::MakeFishId(TankId, TEXT("species.test_large"), 0));
		TestEqual(TEXT("A second entry continues the ordinals"), State.Fish[8].FishId, AquariaTankSetup::MakeFishId(TankId, TEXT("species.test_small"), 6));
		TestEqual(TEXT("Fish take their species' adult mass"), State.Fish[7].BodyMassG, 6.0, 1e-12);
		TestEqual(TEXT("Fish start with the setup's hunger"), State.Fish[10].Hunger, 0.7, 1e-12);
	}

	TSet<FGuid> Ids;
	for (const FAquariaFishState& Fish : State.Fish)
	{
		Ids.Add(Fish.FishId);
	}
	for (const FAquariaFilterState& Filter : State.Filters)
	{
		Ids.Add(Filter.FilterId);
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Ids.Add(Slot.SlotId);
		}
	}
	for (const FAquariaScapeItemState& Item : State.ScapeItems)
	{
		Ids.Add(Item.ItemId);
	}
	for (const FAquariaHeaterState& Heater : State.Heaters)
	{
		Ids.Add(Heater.HeaterId);
	}
	for (const FAquariaLightState& Light : State.Lights)
	{
		Ids.Add(Light.LightId);
	}
	for (const FAquariaAirPumpState& Pump : State.AirPumps)
	{
		Ids.Add(Pump.AirPumpId);
	}
	const int32 IdCount = State.Fish.Num() + (State.Filters.Num() > 0 ? 1 + State.Filters[0].MediaSlots.Num() : 0) + State.ScapeItems.Num() + State.Heaters.Num()
		+ State.Lights.Num() + State.AirPumps.Num();
	TestEqual(TEXT("Every fish, filter, medium, aquascape item, heater, light and air pump has its own id"), Ids.Num(), IdCount);

	// The starting aquascape: in setup order, resting on the substrate, ids per definition.
	if (TestEqual(TEXT("Every placed aquascape item is in the state"), State.ScapeItems.Num(), 3))
	{
		const FAquariaScapeItemState& First = State.ScapeItems[0];
		TestEqual(TEXT("The first stone has ordinal 0 of its definition"), First.ItemId, AquariaTankSetup::MakeScapeItemId(TankId, TEXT("scape.test_stone"), 0));
		TestEqual(TEXT("The fern has ordinal 0 of its own definition"), State.ScapeItems[1].ItemId, AquariaTankSetup::MakeScapeItemId(TankId, TEXT("scape.test_fern"), 0));
		TestEqual(TEXT("The second stone has ordinal 1"), State.ScapeItems[2].ItemId, AquariaTankSetup::MakeScapeItemId(TankId, TEXT("scape.test_stone"), 1));
		TestEqual(TEXT("Items keep their definition"), First.DefinitionId, FName(TEXT("scape.test_stone")));
		TestTrue(TEXT("Items stand where placed"), First.PositionCm.X == 5.0 && First.PositionCm.Y == -30.0);
		// 1.6 x 8.5 = 13.6 cm tall, a quarter of it in the 5 cm substrate.
		TestEqual(TEXT("Items rest on the substrate, partly sunk"), First.PositionCm.Z, 5.0 - 0.25 * 13.6, 1e-9);
		TestEqual(TEXT("Items keep their scale"), First.Scale, 1.6, 0.0);
		TestEqual(TEXT("Turns are kept within 0..360"), State.ScapeItems[2].YawDeg, 270.0, 1e-9);
		TestFalse(TEXT("A new state does not wait for its setup's aquascape"), State.bScapeFromSetup);
	}

	// Tannins (M11): an item starts with its definition's tannins for its size (scale squared),
	// times the setup's InitialTanninFraction; items without tannins start without.
	{
		Scape.Branch->TanninMg = 2000.0;
		Scape.Branch->TanninReleasePerDay = 0.05;
		FAquariaTankSetup Tannic = Setup;
		Tannic.InitialTanninFraction = 0.1;
		Tannic.Scape.Add(Place(Scape.Branch.Get(), -8.0, -20.0, 1.5));
		const FAquariaTankState Built = AquariaTankSetup::BuildInitialState(TankId, Tannic, *Model);
		const FAquariaScapeItemState* Wood = Built.ScapeItems.FindByPredicate([](const FAquariaScapeItemState& Item) { return Item.DefinitionId == FName(TEXT("scape.test_branch")); });
		TestTrue(TEXT("Driftwood starts with 2000 mg x 1.5^2 x 0.1 = 450 mg of tannins, released 5% a day"),
			Wood && FMath::IsNearlyEqual(Wood->TanninRemainingMg, 450.0, 1e-9) && Wood->TanninReleasePerDay == 0.05);
		TestTrue(TEXT("Stones start without tannins"), Built.ScapeItems.Num() == 4 && Built.ScapeItems[0].TanninRemainingMg == 0.0 && Built.ScapeItems[0].TanninReleasePerDay == 0.0);
		Scape.Branch->TanninMg = 0.0;
		Scape.Branch->TanninReleasePerDay = 0.0;
	}

	const FAquariaTankState Again = AquariaTankSetup::BuildInitialState(TankId, Setup, *Model);
	bool bSameIds = Again.Fish.Num() == State.Fish.Num() && Again.Filters.Num() == State.Filters.Num();
	for (int32 Index = 0; bSameIds && Index < State.Fish.Num(); ++Index)
	{
		bSameIds = Again.Fish[Index].FishId == State.Fish[Index].FishId;
	}
	TestTrue(TEXT("Building the state again gives the same ids (stable save identity)"),
		bSameIds && Again.Filters.Num() == 1 && State.Filters.Num() == 1 && Again.Filters[0].FilterId == State.Filters[0].FilterId);
	TestTrue(TEXT("Building the state again gives the same aquascape"), Again.ScapeItems == State.ScapeItems);
	TestTrue(TEXT("Building the state again gives the same heater"), Again.Heaters.Num() == 1 && State.Heaters.Num() == 1 && Again.Heaters[0].HeaterId == State.Heaters[0].HeaterId);

	const FAquariaTankState Other = AquariaTankSetup::BuildInitialState(FGuid(0x5E, 0x6F, 0x70, 0x81), Setup, *Model);
	bool bShared = false;
	for (const FAquariaFishState& Fish : Other.Fish)
	{
		bShared |= Ids.Contains(Fish.FishId);
	}
	for (const FAquariaFilterState& Filter : Other.Filters)
	{
		bShared |= Ids.Contains(Filter.FilterId);
	}
	for (const FAquariaScapeItemState& Item : Other.ScapeItems)
	{
		bShared |= Ids.Contains(Item.ItemId);
	}
	for (const FAquariaHeaterState& Heater : Other.Heaters)
	{
		bShared |= Ids.Contains(Heater.HeaterId);
	}
	for (const FAquariaLightState& Light : Other.Lights)
	{
		bShared |= Ids.Contains(Light.LightId);
	}
	for (const FAquariaAirPumpState& Pump : Other.AirPumps)
	{
		bShared |= Ids.Contains(Pump.AirPumpId);
	}
	TestFalse(TEXT("Another tank's fish, filter, aquascape, heater, light and air pump get other ids"), bShared);

	// Problems that keep a tank from running, and problems that are only warnings.
	auto Check = [&](const FAquariaTankSetup& Candidate, const UAquariaFilterModelDefinition* CandidateModel, bool bExpectValid, const TCHAR* Fragment, bool bInWarnings)
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		const bool bValid = AquariaTankSetup::Validate(Candidate, CandidateModel, FoundErrors, FoundWarnings);
		TestTrue(FString::Printf(TEXT("%s: '%s'"), bInWarnings ? TEXT("Warning") : TEXT("Error"), Fragment),
			bValid == bExpectValid && ContainsText(bInWarnings ? FoundWarnings : FoundErrors, Fragment));
	};
	Check(Setup, nullptr, false, TEXT("every tank needs a filter"), false);

	FAquariaTankSetup MissingSpecies = Setup;
	MissingSpecies.Stocking.Add({ nullptr, 2 });
	Check(MissingSpecies, Model.Get(), false, TEXT("has no species"), false);

	FAquariaTankSetup Crowded = Setup;
	Crowded.Stocking.Add({ Large.Get(), 60 });
	Check(Crowded, Model.Get(), false, TEXT("at most 64"), false);

	for (const double Fullness : { 0.0, 2.5, std::numeric_limits<double>::quiet_NaN() })
	{
		FAquariaTankSetup Unplantable = Setup;
		Unplantable.InitialPlantFullness = Fullness;
		Check(Unplantable, Model.Get(), false, TEXT("InitialPlantFullness must be within 0.05..2"), false);
	}
	for (const double Fraction : { -0.1, 1.5, std::numeric_limits<double>::quiet_NaN() })
	{
		FAquariaTankSetup Overleached = Setup;
		Overleached.InitialTanninFraction = Fraction;
		Check(Overleached, Model.Get(), false, TEXT("InitialTanninFraction must be within 0..1"), false);
	}
	{
		FAquariaTankSetup NoMedia = Setup;
		NoMedia.MediaCatalog = nullptr;
		Check(NoMedia, Model.Get(), true, TEXT("No filter media catalog (MediaCatalog) is assigned"), true);
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Unlisted = AquariaTest::MakeFilterModel();
		Unlisted->Spec.MediaSlots[0].MediaId = TEXT("media.unlisted_sponge");
		Check(Setup, Unlisted.Get(), true, TEXT("The filter's medium media.unlisted_sponge is not in media catalog"), true);
		const TStrongObjectPtr<UAquariaFilterMediaCatalog> Broken(NewObject<UAquariaFilterMediaCatalog>(GetTransientPackage()));
		Broken->Media = { Scape.Media.Sponge.Get(), nullptr };
		FAquariaTankSetup BrokenMedia = Setup;
		BrokenMedia.MediaCatalog = Broken.Get();
		Check(BrokenMedia, Model.Get(), false, TEXT("Catalog medium 1 is missing."), false);
	}

	// A setup that fails exactly one check gets exactly that error.
	auto CheckOnly = [&](const TCHAR* What, const FAquariaTankSetup& Candidate, const UAquariaFilterModelDefinition& CandidateModel, const TCHAR* Fragment)
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		const bool bValid = AquariaTankSetup::Validate(Candidate, &CandidateModel, FoundErrors, FoundWarnings);
		TestTrue(FString::Printf(TEXT("%s: the only error is '%s' (errors: %s)"), What, Fragment, *FString::Join(FoundErrors, TEXT(" | "))),
			!bValid && FoundErrors.Num() == 1 && ContainsText(FoundErrors, Fragment));
	};
	auto IsValidSetup = [&](const FAquariaTankSetup& Candidate, const UAquariaFilterModelDefinition& CandidateModel, FString& OutErrors)
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		const bool bValid = AquariaTankSetup::Validate(Candidate, &CandidateModel, FoundErrors, FoundWarnings);
		OutErrors = FString::Join(FoundErrors, TEXT(" | "));
		return bValid;
	};
	FString ValidErrors;

	// The starting aquascape follows the placement rules (Aquaria.Scape.PlacementRules tests them
	// one by one); each problem is named with the item, where it stands and the rule's reason.
	auto WithItem = [&Setup](const FAquariaScapePlacement& Placement)
	{
		FAquariaTankSetup Candidate = Setup;
		Candidate.Scape.Add(Placement);
		return Candidate;
	};
	// 2 x 30 = 60 cm of grass, a tenth of it sunk, reaches 59 cm; the surface is at 47.
	CheckOnly(TEXT("Grass taller than the water"), WithItem(Place(Scape.Grass.Get(), -15.0, 0.0, 2.0)), *Model, TEXT("Aquascape item 3 (scape.test_grass at X=-15.000 Y=0.000): test grass would reach the water's surface: it is 12.5 cm too tall here"));
	CheckOnly(TEXT("A stone against the front glass"), WithItem(Place(Scape.Stone.Get(), -20.0, 0.0)), *Model, TEXT("would poke through the glass. Move it at least 3 cm further in"));
	CheckOnly(TEXT("A stone too large for its definition"), WithItem(Place(Scape.Stone.Get(), -8.0, -5.0, 2.6)), *Model, TEXT("can be sized from 0.5x to 2.5x (this is 2.6x)"));
	CheckOnly(TEXT("A stone on the setup's stone"), WithItem(Place(Scape.Stone.Get(), 5.0, -20.0)), *Model, TEXT("would overlap test stone"));
	CheckOnly(TEXT("A plant where the setup's stone stands"), WithItem(Place(Scape.Fern.Get(), 5.0, -20.0)), *Model, TEXT("cannot root where test stone stands"));
	CheckOnly(TEXT("A branch over the fern"), WithItem(Place(Scape.Branch.Get(), -8.0, 30.0)), *Model, TEXT("would cover test fern"));
	TestTrue(FString::Printf(TEXT("A carpet under the fern is fine: plants may overlap (%s)"), *ValidErrors), IsValidSetup(WithItem(Place(Scape.Carpet.Get(), -8.0, 30.0)), *Model, ValidErrors));

	// Items and the filter's pipes in the water. The intake strainer stands at (18.5, 52) from Z 11
	// (radius 2) and the return nozzle points forward from (19.3, -52) at Z 39 (radius 1.2).
	CheckOnly(TEXT("A stone against the intake strainer"), WithItem(Place(Scape.Stone.Get(), 12.0, 50.0, 1.6)), *Model, TEXT("would be in the way of the filter's intake pipe (back right)"));
	CheckOnly(TEXT("Grass under the return nozzle"), WithItem(Place(Scape.Grass.Get(), 14.0, -52.0, 1.2)), *Model, TEXT("would be in the way of the filter's return pipe and nozzle (back left)"));
	TestTrue(FString::Printf(TEXT("A stone beside the strainer, clear of it, is fine (%s)"), *ValidErrors), IsValidSetup(WithItem(Place(Scape.Stone.Get(), 12.0, 40.0, 1.6)), *Model, ValidErrors));

	FAquariaTankSetup NoItem = WithItem(FAquariaScapePlacement());
	CheckOnly(TEXT("A placement without an item"), NoItem, *Model, TEXT("Aquascape item 3 has no item"));
	const TStrongObjectPtr<UAquariaScapeItemDefinition> Stray = AquariaTest::MakeScapeItem(TEXT("scape.test_stray"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Rounded, FVector(5.0), 0.2);
	CheckOnly(TEXT("An item the catalog lacks"), WithItem(Place(Stray.Get(), -10.0, 0.0)), *Model, TEXT("Aquascape item 3 (scape.test_stray) is not in the tank's aquascape catalog"));
	FAquariaTankSetup NoCatalog = Setup;
	NoCatalog.ScapeCatalog = nullptr;
	CheckOnly(TEXT("Aquascape items without a catalog"), NoCatalog, *Model, TEXT("No aquascape catalog (ScapeCatalog) is assigned, but the setup places 3 aquascape items"));
	NoCatalog.Scape.Reset();
	Check(NoCatalog, Model.Get(), true, TEXT("construction mode offers no items"), true);

	// Water the setup cannot have: too soft for its pH (it starts where it can), or so hard for it
	// that it would need more CO2 than real water holds. Both still run.
	FAquariaTankSetup TooSoft = Setup;
	TooSoft.KhDkh = 0.0;
	TooSoft.Ph = 8.0;
	Check(TooSoft, Model.Get(), true, TEXT("cannot hold pH 8"), true);
	FAquariaTankSetup Fizzy = Setup;
	Fizzy.KhDkh = 10.0;
	Fizzy.Ph = 5.5;
	Check(Fizzy, Model.Get(), true, TEXT("mg/L of free CO2"), true);
	const TStrongObjectPtr<UAquariaScapeCatalog> BrokenCatalog(NewObject<UAquariaScapeCatalog>(GetTransientPackage()));
	BrokenCatalog->Items = { Scape.Stone.Get(), Scape.Fern.Get(), nullptr };
	FAquariaTankSetup BadCatalog = Setup;
	BadCatalog.ScapeCatalog = BrokenCatalog.Get();
	CheckOnly(TEXT("A catalog with an empty entry"), BadCatalog, *Model, TEXT("Aquascape catalog"));

	// The slice canister (6 + 32 + 4 + 3 = 45 cm) on a 40 cm stand; everything else is valid.
	FAquariaTankSetup LowCanisterStand = Setup;
	LowCanisterStand.Geometry.StandHeightCm = 40.0;
	CheckOnly(TEXT("A stand too low for the canister"), LowCanisterStand, *Model, TEXT("needs a stand at least 45 cm tall"));

	// The pump head takes both hoses only on a canister at least 2 * (3 * 0.8 + 0.5) / 0.75 = 7.7333...
	// cm across (named rounded up, 7.74).
	const TStrongObjectPtr<UAquariaFilterModelDefinition> TinyCanister = AquariaTest::MakeFilterModel();
	TinyCanister->FootprintCm = FVector(7.73, 9.0, 10.0);
	CheckOnly(TEXT("A canister too narrow for its hoses"), Setup, *TinyCanister, TEXT("is 7.73 cm across; it needs to be at least 7.74 cm across"));
	TinyCanister->FootprintCm = FVector(7.733332, 9.0, 10.0);
	CheckOnly(TEXT("A canister just narrower than its hoses need is given as it is"), Setup, *TinyCanister, TEXT("is 7.733332 cm across; it needs to be at least 7.74 cm across"));
	TinyCanister->FootprintCm = FVector(9.0, 7.74, 10.0);
	TestTrue(FString::Printf(TEXT("A 7.74 cm canister is valid (%s)"), *ValidErrors), IsValidSetup(Setup, *TinyCanister, ValidErrors));

	// A tank narrower than the filter's pipe rule. The pipes stand 8 cm from each side glass, and
	// the rule takes the strainer as level with the nozzle (the closest they come at any water
	// level), so thick pipes (3 cm) ask for 16 + 3 + 0.8 * 3 + 0.5 = 21.9 cm. No rocks and a small
	// canister, so the pipe rule is the only problem.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> ThickPipes = AquariaTest::MakeFilterModel();
	ThickPipes->IntakePipeRadiusCm = 3.0;
	ThickPipes->OutletPipeRadiusCm = 3.0;
	ThickPipes->FootprintCm = FVector(8.0, 8.0, 17.0);
	FAquariaTankSetup Narrow = Setup;
	Narrow.Scape.Reset();
	// A light bar, an air stone and a feeder need a wider tank than this test is about.
	Narrow.LightModel = nullptr;
	Narrow.AirPumpModel = nullptr;
	Narrow.FeederModel = nullptr;
	Narrow.Geometry.InteriorWidthCm = 21.0;
	CheckOnly(TEXT("A tank narrower than the pipe rule"), Narrow, *ThickPipes, TEXT("needs a tank at least 21.9 cm wide inside for its intake and return pipes"));
	Narrow.Geometry.InteriorWidthCm = 22.0;
	TestTrue(FString::Printf(TEXT("At 22 cm the same setup is valid (%s)"), *ValidErrors), IsValidSetup(Narrow, *ThickPipes, ValidErrors));

	// A hang-on-back filter hangs on the rim, not in the stand (M14), so a stand too low for this
	// canister (6 + 32 + 4 + 3 = 45 cm needed) is fine for it: no error, and no warning about it.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::HangOnBack);
	FAquariaTankSetup LowStand = Setup;
	LowStand.Geometry.StandHeightCm = 40.0;
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		TestTrue(TEXT("A hang-on-back filter does not need the stand's height"), AquariaTankSetup::Validate(LowStand, HangOnBack.Get(), FoundErrors, FoundWarnings));
		TestFalse(FString::Printf(TEXT("...and no warning is about the stand or the filter's drawing (%s)"), *FString::Join(FoundWarnings, TEXT(" | "))),
			ContainsText(FoundWarnings, TEXT("stand")) || ContainsText(FoundWarnings, TEXT("not shown")));
	}

	// An air-driven sponge filter does not flow until an air pump runs: the setup says so.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	Check(Setup, SpongeFilter.Get(), true, TEXT("is driven by the air pump's air, but the tank starts with its air pump off"), true);
	FAquariaTankSetup NoPump = Setup;
	NoPump.AirPumpModel = nullptr;
	Check(NoPump, SpongeFilter.Get(), true, TEXT("is driven by the air pump's air, but the tank starts with no air pump"), true);

	// A catalog that offers filters but not the starting one cannot put it back once swapped.
	const TStrongObjectPtr<UAquariaEquipmentCatalog> FilterCatalog(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient | RF_Public));
	FilterCatalog->Equipment = Setup.EquipmentCatalog->Equipment;
	FilterCatalog->Filters = { SpongeFilter.Get() };
	FAquariaTankSetup Unoffered = Setup;
	Unoffered.EquipmentCatalog = FilterCatalog.Get();
	Check(Unoffered, Model.Get(), true, TEXT("is not among the filters of equipment catalog"), true);
	FilterCatalog->Filters.Add(Model.Get());
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		AquariaTankSetup::Validate(Unoffered, Model.Get(), FoundErrors, FoundWarnings);
		TestFalse(TEXT("...a catalog that offers it does not warn"), ContainsText(FoundWarnings, TEXT("is not among the filters")));
	}

	const TStrongObjectPtr<UAquariaSpeciesDefinition> Chunky = AquariaTest::MakeSpecies(TEXT("species.test_chunky"), 4.0, 6.0, 0.3, 0.8);
	Chunky->SocialGroupMinimum = 1;
	FAquariaTankSetup WithChunky = Setup;
	WithChunky.Stocking.Add({ Chunky.Get(), 1 });
	Check(WithChunky, Model.Get(), true, TEXT("is unusual for AdultLengthCm"), true);

	const TStrongObjectPtr<UAquariaFilterModelDefinition> SmallFilter = AquariaTest::MakeFilterModel();
	SmallFilter->Spec.RatedTankVolumeL = 100.0;
	Check(Setup, SmallFilter.Get(), true, TEXT("is rated for 100 L"), true);

	FAquariaTankSetup Hot = Setup;
	Hot.TemperatureC = 31.0;
	Check(Hot, Model.Get(), true, TEXT("tolerates 22..28 degC"), true);

	const TStrongObjectPtr<UAquariaSpeciesDefinition> Shoaler = AquariaTest::MakeSpecies(TEXT("species.test_shoaler"), 3.0, 0.4, 0.3, 0.7);
	Shoaler->SocialGroupMinimum = 6;
	FAquariaTankSetup Lonely = Setup;
	Lonely.Stocking.Add({ Shoaler.Get(), 2 });
	Check(Lonely, Model.Get(), true, TEXT("groups of at least 6"), true);

	// Heat (M12): the room, the heater and the equipment catalog.
	{
		FAquariaTankSetup NoHeater = Setup;
		NoHeater.HeaterModel = nullptr;
		Check(NoHeater, Model.Get(), true, TEXT("No heater (HeaterModel) is assigned, so the water follows the room (19..23 degC)"), true);
		FAquariaTankSetup NoEquipment = Setup;
		NoEquipment.EquipmentCatalog = nullptr;
		Check(NoEquipment, Model.Get(), true, TEXT("No equipment catalog (EquipmentCatalog) is assigned, so the equipment cannot be swapped"), true);
		const TStrongObjectPtr<UAquariaHeaterDefinition> Unlisted = AquariaTest::MakeHeater(TEXT("heater.unlisted"), 200.0, 30.0, 2.5, 120.0, 300.0);
		FAquariaTankSetup UnlistedHeater = Setup;
		UnlistedHeater.HeaterModel = Unlisted.Get();
		Check(UnlistedHeater, Model.Get(), true, TEXT("Heater heater.unlisted is not in equipment catalog"), true);
		const TStrongObjectPtr<UAquariaEquipmentCatalog> BrokenEquipment(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage()));
		BrokenEquipment->Equipment = { Scape.Equipment.Large.Get(), nullptr };
		FAquariaTankSetup BadEquipment = Setup;
		BadEquipment.EquipmentCatalog = BrokenEquipment.Get();
		CheckOnly(TEXT("An equipment catalog with an empty entry"), BadEquipment, *Model, TEXT("Catalog entry 1 is missing."));

		FAquariaTankSetup OffDial = Setup;
		OffDial.HeaterSetpointC = 35.0;
		CheckOnly(TEXT("A setpoint off the heater's dial"), OffDial, *Model, TEXT("HeaterSetpointC must be on heater heater.test_200w's dial, 18..32 degC (is 35)"));
		FAquariaTankSetup Stormy = Setup;
		Stormy.Room.DailySwingC = 25.0;
		CheckOnly(TEXT("A room that swings too far"), Stormy, *Model, TEXT("Room: DailySwingC must be within 0..20"));

		// The slice tank loses about 14.7 W per degC; the canister's pump gives 0.5 x 10 W. Holding
		// 25 degC when the room is coldest (19 degC) needs about 14.7 x 6 - 5 = 83 W.
		const double NeededW = AquariaTankSetup::GetHeatNeededAtColdestW(Setup, Model.Get(), 25.0, FAquariaSimTuning());
		TestTrue(FString::Printf(TEXT("Holding 25 degC at 19 degC needs about 83 W (%.2f)"), NeededW), FMath::IsNearlyEqual(NeededW, 14.73 * 6.0 - 5.0, 0.5));
		FAquariaTankSetup Weak = Setup;
		Weak.HeaterModel = Scape.Equipment.Small.Get();
		Check(Weak, Model.Get(), true, TEXT("Heater heater.test_50w gives 50 W; holding 25 degC when the room is coldest (19 degC) needs about 83 W"), true);
		Check(Weak, Model.Get(), true, TEXT("Heater heater.test_50w suits tanks of 20..60 L; the tank holds 227 L."), true);
		FAquariaTankSetup Enough = Setup;
		Enough.HeaterModel = Scape.Equipment.Medium.Get();
		TArray<FString> EnoughErrors;
		TArray<FString> EnoughWarnings;
		AquariaTankSetup::Validate(Enough, Model.Get(), EnoughErrors, EnoughWarnings);
		TestFalse(TEXT("A 100 W heater is strong enough here (it is only too small for the tank's volume)"), ContainsText(EnoughWarnings, TEXT("needs about")));

		FAquariaTankSetup TooWarm = Setup;
		TooWarm.HeaterSetpointC = 29.0;
		Check(TooWarm, Model.Get(), true, TEXT("tolerates 22..28 degC; the heater is set to 29 degC"), true);

		// The 35 cm heater stands 3 cm above the substrate and stays 2 cm under the surface: it needs
		// 40 cm of water above the substrate, and the tank has 42 - 5 = 37 at a 42 cm water level.
		FAquariaTankSetup Shallow = Setup;
		Shallow.HeaterModel = Scape.Equipment.Long.Get();
		Shallow.Geometry.WaterLevelCm = 42.0;
		CheckOnly(TEXT("A heater too long for the water"), Shallow, *Model, TEXT("needs at least 40 cm of water above the substrate to stay 2 cm under the surface; the tank has 37 cm"));
		Shallow.Geometry.WaterLevelCm = 45.0;
		TestTrue(FString::Printf(TEXT("At a 45 cm water level the 35 cm heater fits (%s)"), *ValidErrors), IsValidSetup(Shallow, *Model, ValidErrors));

		// The heater stands at (10.5, -57.5); the starting aquascape keeps 1 cm from it.
		CheckOnly(TEXT("A stone against the heater"), WithItem(Place(Scape.Stone.Get(), 10.0, -52.0)), *Model, TEXT("test stone would be in the way of the heater (left side glass, near the back)"));
	}

	// Light and air (M13).
	{
		FAquariaTankSetup NoLight = Setup;
		NoLight.LightModel = nullptr;
		Check(NoLight, Model.Get(), true, TEXT("No light (LightModel) is assigned, so the tank is dark: plants and algae cannot grow."), true);
		FAquariaTankSetup NoAir = Setup;
		NoAir.AirPumpModel = nullptr;
		TestTrue(FString::Printf(TEXT("An air pump is optional (%s)"), *ValidErrors), IsValidSetup(NoAir, *Model, ValidErrors));

		const TStrongObjectPtr<UAquariaLightDefinition> Unlisted = AquariaTest::MakeLight(TEXT("light.unlisted"), 1.0, 20.0, 100.0, 60.0, 400.0);
		FAquariaTankSetup UnlistedLight = Setup;
		UnlistedLight.LightModel = Unlisted.Get();
		Check(UnlistedLight, Model.Get(), true, TEXT("Light light.unlisted is not in equipment catalog"), true);
		FAquariaTankSetup SmallPump = Setup;
		SmallPump.AirPumpModel = Scape.Equipment.SmallAirPump.Get();
		Check(SmallPump, Model.Get(), true, TEXT("Air pump air_pump.test_small suits tanks of 20..150 L; the tank holds 227 L."), true);

		// The slice tank is 120 cm wide inside and 122 outside.
		const TStrongObjectPtr<UAquariaLightDefinition> Overhanging = AquariaTest::MakeLight(TEXT("light.test_overhanging"), 1.0, 20.0, 130.0, 60.0, 400.0);
		FAquariaTankSetup LongLight = Setup;
		LongLight.LightModel = Overhanging.Get();
		CheckOnly(TEXT("A light longer than the tank"), LongLight, *Model, TEXT("is 130 cm long; the tank is 122 cm wide, so it would overhang the glass."));
		const TStrongObjectPtr<UAquariaLightDefinition> Broken = AquariaTest::MakeLight(TEXT("light.test_broken"), 0.0, 20.0, 100.0, 60.0, 400.0);
		FAquariaTankSetup DarkLight = Setup;
		DarkLight.LightModel = Broken.Get();
		CheckOnly(TEXT("A light without brightness"), DarkLight, *Model, TEXT("Light light.test_broken: A light needs Spec.Intensity > 0."));
		FAquariaTankSetup LateTimer = Setup;
		LateTimer.LightOffHour = 25.0;
		CheckOnly(TEXT("A timer past midnight"), LateTimer, *Model, TEXT("LightOnHour and LightOffHour must be within 0..24 (are 10 and 25)."));
		FAquariaTankSetup NoTimer = Setup;
		NoTimer.LightOffHour = NoTimer.LightOnHour;
		TestTrue(FString::Printf(TEXT("A timer set to never is allowed (the equipment panel warns) (%s)"), *ValidErrors), IsValidSetup(NoTimer, *Model, ValidErrors));
		NoTimer.LightOnHour = 24.0;
		NoTimer.LightOffHour = 0.0;
		TArray<FString> NoTimerErrors;
		TArray<FString> NoTimerWarnings;
		AquariaTankSetup::Validate(NoTimer, Model.Get(), NoTimerErrors, NoTimerWarnings);
		TestTrue(FString::Printf(TEXT("...with a warning, also for 24:00 to 00:00, the same hour (%s)"), *FString::Join(NoTimerWarnings, TEXT(" | "))),
			NoTimerWarnings.ContainsByPredicate([](const FString& W) { return W.Contains(TEXT("(on 24, off 0) switches it on and off at the same hour, so it never lights the tank")); }));
		FAquariaTankSetup BadMode = Setup;
		BadMode.AirPumpMode = static_cast<EAquariaAirPumpMode>(7);
		CheckOnly(TEXT("An unknown air pump mode"), BadMode, *Model, TEXT("AirPumpMode must be Off, Always or LightsOff."));

		// The medium stone (8 cm) lies at X = 22.5 - 3 = 19.5, Y = 0.25 x 60 = 15. In a tank 40 cm
		// wide its right end would be at 5 + 4 = 9 of 20: fine; a 30 cm stone reaches 20, past 20 - 1.
		const TStrongObjectPtr<UAquariaAirPumpDefinition> LongStone = AquariaTest::MakeAirPump(TEXT("air_pump.test_long_stone"), 150.0, 4.0, 30.0, 20.0, 400.0);
		FAquariaTankSetup Slim = Setup;
		Slim.Geometry.InteriorWidthCm = 40.0;
		Slim.AirPumpModel = LongStone.Get();
		Check(Slim, Model.Get(), false, TEXT("stone (30 cm long) does not fit inside the glass of a tank 40 cm wide and 45 cm deep."), false);
		CheckOnly(TEXT("Grass on the air stone"), WithItem(Place(Scape.Grass.Get(), 17.0, 15.0)), *Model,
			TEXT("test grass would be in the way of the air stone or its airline (back glass, right of the middle)"));
		FAquariaTankSetup GrassNoAir = WithItem(Place(Scape.Grass.Get(), 17.0, 15.0));
		GrassNoAir.AirPumpModel = nullptr;
		TestTrue(FString::Printf(TEXT("...which is fine without an air pump (%s)"), *ValidErrors), IsValidSetup(GrassNoAir, *Model, ValidErrors));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterLayoutTest, "Aquaria.Content.FilterLayoutIsCompact", AquariaTest::Flags)

bool FAquariaFilterLayoutTest::RunTest(const FString& Parameters)
{
	const FAquariaTankGeometry Geometry;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Geometry, Model.Get());

	TestEqual(TEXT("No model, no filter parts"), UAquariaFilterComponent::ComputeLayout(Geometry, nullptr).Parts.Num(), 0);
	auto PartsOf = [&Layout](EAquariaFilterPartGroup Group)
	{
		TArray<const FAquariaFilterPart*> Found;
		for (const FAquariaFilterPart& Part : Layout.Parts)
		{
			if (Part.Group == Group)
			{
				Found.Add(&Part);
			}
		}
		return Found;
	};
	TArray<const FAquariaFilterPart*> CanisterParts = PartsOf(EAquariaFilterPartGroup::Canister);
	if (!TestEqual(TEXT("The canister is drawn as a body and a pump head"), CanisterParts.Num(), 2)
		|| !TestTrue(TEXT("The intake and the return are drawn (pipes and hoses)"), PartsOf(EAquariaFilterPartGroup::Intake).Num() >= 2 && PartsOf(EAquariaFilterPartGroup::Return).Num() >= 2))
	{
		return false;
	}

	// Canister and pump head (the narrower part): on the cabinet's bottom shelf, under the tank.
	const FBox Outer = Geometry.GetOuterBox();
	CanisterParts.Sort([](const FAquariaFilterPart& A, const FAquariaFilterPart& B) { return A.RadiusCm > B.RadiusCm; });
	const FAquariaFilterPart& Canister = *CanisterParts[0];
	const FAquariaFilterPart& PumpHead = *CanisterParts[1];
	TestTrue(TEXT("The pump head sits on the canister"), FMath::IsNearlyEqual(FMath::Min(PumpHead.Start.Z, PumpHead.End.Z), FMath::Max(Canister.Start.Z, Canister.End.Z)) && PumpHead.RadiusCm < Canister.RadiusCm);
	TestTrue(TEXT("The canister stands above the room floor"), FMath::Min(Canister.Start.Z, Canister.End.Z) >= Geometry.GetFloorZ());
	TestTrue(TEXT("The canister and pump head stay below the tank's bottom glass"), FMath::Max(PumpHead.Start.Z, PumpHead.End.Z) < -Geometry.GlassThicknessCm);
	TestTrue(TEXT("The canister fits inside the cabinet's footprint"),
		FMath::Abs(Canister.Start.X) + Canister.RadiusCm <= Outer.Max.X && FMath::Abs(Canister.Start.Y) + Canister.RadiusCm <= Outer.Max.Y);
	TestTrue(TEXT("The canister centre is reported"), Layout.CanisterCenter.Equals(0.5 * (Canister.Start + Canister.End), 1e-9));

	// Compact: a small fraction of the water volume, and visually secondary to the tank.
	const double CanisterVolumeL = UE_DOUBLE_PI * FMath::Square(Canister.RadiusCm) * FVector::Dist(Canister.Start, Canister.End) / 1000.0;
	TestTrue(FString::Printf(TEXT("The canister is compact (%.1f L, under 5%% of the %.0f L of water)"), CanisterVolumeL, Geometry.GetWaterVolumeL()),
		CanisterVolumeL < 0.05 * Geometry.GetWaterVolumeL());

	// In the water, fish avoid only the intake pipe and the return (its pipe and nozzle): thin and
	// at the back. Both pipes come in over the rim; the nozzle points forward below the surface.
	const FBox Water = Geometry.GetWaterBox();
	if (TestEqual(TEXT("Three obstacles are in the water (intake pipe, return pipe, return nozzle)"), Layout.Obstacles.Num(), 3))
	{
		TArray<const FAquariaSwimObstacle*> Submerged;
		for (const FAquariaSwimObstacle& Pipe : Layout.Obstacles)
		{
			const double Radius = Pipe.RadiusCm;
			const bool bInside = FMath::Abs(Pipe.PointA.X) + Radius <= Water.Max.X && FMath::Abs(Pipe.PointA.Y) + Radius <= Water.Max.Y
				&& FMath::Abs(Pipe.PointB.X) + Radius <= Water.Max.X && FMath::Abs(Pipe.PointB.Y) + Radius <= Water.Max.Y;
			TestTrue(TEXT("A pipe stays inside the glass"), bInside);
			TestTrue(TEXT("A pipe runs along the back glass"), FMath::Min(Pipe.PointA.X, Pipe.PointB.X) > 0.5 * Water.Max.X);
			TestTrue(TEXT("A pipe is thin (radius at most 2.5 cm)"), Radius > 0.0 && Radius <= 2.5);
			TestTrue(TEXT("A pipe stays clear of the sand"), FMath::Min(Pipe.PointA.Z, Pipe.PointB.Z) - Radius >= Water.Min.Z);
			if (FMath::Max(Pipe.PointA.Z, Pipe.PointB.Z) <= Water.Max.Z)
			{
				Submerged.Add(&Pipe);
			}
		}
		if (TestEqual(TEXT("The intake and return pipes reach out of the water; only the nozzle stays under it"), Submerged.Num(), 1))
		{
			const FAquariaSwimObstacle& Nozzle = *Submerged[0];
			TestTrue(TEXT("The return nozzle is level and points forward"), FMath::IsNearlyEqual(Nozzle.PointA.Z, Nozzle.PointB.Z) && Nozzle.PointB.X < Nozzle.PointA.X);
		}
		TestTrue(TEXT("Each obstacle names its run (the intake pipe, then the return pipe and nozzle)"),
			Layout.ObstacleGroups == TArray<EAquariaFilterPartGroup>({ EAquariaFilterPartGroup::Intake, EAquariaFilterPartGroup::Return, EAquariaFilterPartGroup::Return }));
	}

	// Every drawn part that reaches into the water (anywhere along it, not just at its ends) is a
	// thin pipe at the back, and fish avoid all of it: each in-water point of the part lies inside
	// an obstacle by at least the part's radius. The canister and hoses stay out of the water.
	int32 PartsInWater = 0;
	for (int32 PartIndex = 0; PartIndex < Layout.Parts.Num(); ++PartIndex)
	{
		const FAquariaFilterPart& Part = Layout.Parts[PartIndex];
		const FBox Reach = Water.ExpandBy(Part.RadiusCm);
		if (!FMath::LineBoxIntersection(Reach, Part.Start, Part.End, Part.End - Part.Start))
		{
			continue;
		}
		++PartsInWater;
		TestTrue(FString::Printf(TEXT("Filter part %d in the water is part of the intake or the return"), PartIndex), Part.Group != EAquariaFilterPartGroup::Canister);
		TestTrue(FString::Printf(TEXT("Filter part %d in the water is a thin pipe (radius at most 2.5 cm)"), PartIndex), Part.RadiusCm <= 2.5);
		TestTrue(FString::Printf(TEXT("Filter part %d in the water is near the back glass"), PartIndex), FMath::Min(Part.Start.X, Part.End.X) > 0.5 * Water.Max.X);
		constexpr int32 Samples = 64;
		int32 Uncovered = 0;
		for (int32 Sample = 0; Sample <= Samples; ++Sample)
		{
			const FVector Point = FMath::Lerp(Part.Start, Part.End, double(Sample) / Samples);
			if (!Reach.IsInside(Point))
			{
				continue;
			}
			const bool bCovered = Layout.Obstacles.ContainsByPredicate([&Point, &Part](const FAquariaSwimObstacle& Obstacle)
			{
				return FAquariaFishSchoolSim::DistanceToObstacle(Obstacle, Point) <= -Part.RadiusCm + 1e-6;
			});
			Uncovered += bCovered ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("Fish avoid all of filter part %d in the water (points outside every obstacle)"), PartIndex), Uncovered, 0);
	}
	TestEqual(TEXT("Four drawn parts reach into the water (strainer, intake pipe, return nozzle, return pipe)"), PartsInWater, 4);

	TestEqual(TEXT("The canister takes no air"), Layout.bTakesAir, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterTypeLayoutTest, "Aquaria.Content.FilterTypeLayouts", AquariaTest::Flags)

bool FAquariaFilterTypeLayoutTest::RunTest(const FString& Parameters)
{
	// Each other filter type (M14) has its own compact layout at the back right: fish swim around
	// every part of it in the water, and its messages name its own runs.
	const FAquariaTankGeometry Geometry;
	const FBox Water = Geometry.GetWaterBox();
	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	constexpr double Tolerance = 1e-6;
	for (const EAquariaFilterType Type : { EAquariaFilterType::Internal, EAquariaFilterType::HangOnBack, EAquariaFilterType::Sponge })
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModelOfType(Type);
		const FString Name = Model->DisplayName.ToString();
		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Name), Model->Validate(Errors));
		TestTrue(FString::Printf(TEXT("%s fits the slice tank (%s)"), *Name, *FString::Join(Errors, TEXT(" | "))), UAquariaFilterComponent::CheckFits(Geometry, *Model, Errors));
		TestTrue(FString::Printf(TEXT("%s has a layout and is no canister"), *Name), UAquariaFilterComponent::HasLayout(Model.Get()) && !UAquariaFilterComponent::IsCanister(Model.Get()));
		const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Geometry, Model.Get());
		if (!TestTrue(FString::Printf(TEXT("%s is drawn and fish avoid it"), *Name), Layout.Parts.Num() > 0 && Layout.Obstacles.Num() > 0 && Layout.ObstacleGroups.Num() == Layout.Obstacles.Num()))
		{
			continue;
		}
		TestFalse(FString::Printf(TEXT("%s has no canister parts"), *Name), Layout.Parts.ContainsByPredicate([](const FAquariaFilterPart& Part) { return Part.Group == EAquariaFilterPartGroup::Canister; }));
		TestTrue(FString::Printf(TEXT("%s: each obstacle is its intake or its return"), *Name), !Layout.ObstacleGroups.ContainsByPredicate([](EAquariaFilterPartGroup Group)
		{
			return Group != EAquariaFilterPartGroup::Intake && Group != EAquariaFilterPartGroup::Return;
		}));
		TestTrue(FString::Printf(TEXT("%s names its own runs, at the back right"), *Name), !Layout.IntakeName.IsEmpty() && !Layout.ReturnName.IsEmpty()
			&& !Layout.GetRunName(EAquariaFilterPartGroup::Intake).EqualTo(FAquariaFilterLayout().GetRunName(EAquariaFilterPartGroup::Intake))
			&& Layout.GetRunWhere(EAquariaFilterPartGroup::Intake).ToString() == TEXT("back right") && Layout.GetRunWhere(EAquariaFilterPartGroup::Return).ToString() == TEXT("back right"));
		TestEqual(FString::Printf(TEXT("%s takes the air pump's air only if it is a sponge filter"), *Name), Layout.bTakesAir, Type == EAquariaFilterType::Sponge);

		// Every drawn part that reaches into the water is at the back right, inside the glass and
		// above the substrate, and fish avoid all of it: each in-water point of it lies inside an
		// obstacle by at least its radius. An internal filter's cable is the exception: it lies
		// against the back glass, behind the body.
		double DrawnVolumeL = 0.0;
		for (int32 PartIndex = 0; PartIndex < Layout.Parts.Num(); ++PartIndex)
		{
			const FAquariaFilterPart& Part = Layout.Parts[PartIndex];
			DrawnVolumeL += UE_DOUBLE_PI * FMath::Square(Part.RadiusCm) * FVector::Dist(Part.Start, Part.End) / 1000.0;
			const FBox Reach = Water.ExpandBy(Part.RadiusCm);
			if (!FMath::LineBoxIntersection(Reach, Part.Start, Part.End, Part.End - Part.Start))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%s: part %d in the water is in the back right quarter"), *Name, PartIndex), FMath::Min(Part.Start.X, Part.End.X) > 0.0 && FMath::Min(Part.Start.Y, Part.End.Y) > 0.0);
			TestTrue(FString::Printf(TEXT("%s: part %d in the water stays inside the glass"), *Name, PartIndex),
				FMath::Max(Part.Start.X, Part.End.X) + Part.RadiusCm <= HalfDepth + Tolerance && FMath::Max(Part.Start.Y, Part.End.Y) + Part.RadiusCm <= HalfWidth + Tolerance);
			TestTrue(FString::Printf(TEXT("%s: part %d in the water stays above the substrate"), *Name, PartIndex), FMath::Min(Part.Start.Z, Part.End.Z) >= Water.Min.Z - Tolerance);
			constexpr int32 Samples = 64;
			int32 Uncovered = 0;
			for (int32 Sample = 0; Sample <= Samples; ++Sample)
			{
				const FVector Point = FMath::Lerp(Part.Start, Part.End, double(Sample) / Samples);
				if (!Reach.IsInside(Point))
				{
					continue;
				}
				const bool bCovered = Layout.Obstacles.ContainsByPredicate([&Point, &Part](const FAquariaSwimObstacle& Obstacle)
				{
					return FAquariaFishSchoolSim::DistanceToObstacle(Obstacle, Point) <= -Part.RadiusCm + Tolerance;
				});
				const bool bAgainstBackGlass = Part.Group == EAquariaFilterPartGroup::Cable && Point.X >= HalfDepth - 1.0;
				Uncovered += bCovered || bAgainstBackGlass ? 0 : 1;
			}
			TestEqual(FString::Printf(TEXT("%s: fish avoid all of part %d in the water (points outside every obstacle)"), *Name, PartIndex), Uncovered, 0);
		}
		TestTrue(FString::Printf(TEXT("%s is compact (%.1f L drawn, under 2%% of the %.0f L of water)"), *Name, DrawnVolumeL, Geometry.GetWaterVolumeL()), DrawnVolumeL < 0.02 * Geometry.GetWaterVolumeL());

		auto PartsOf = [&Layout](EAquariaFilterPartGroup Group)
		{
			TArray<const FAquariaFilterPart*> Found;
			for (const FAquariaFilterPart& Part : Layout.Parts)
			{
				if (Part.Group == Group)
				{
					Found.Add(&Part);
				}
			}
			return Found;
		};
		const TArray<const FAquariaFilterPart*> Intake = PartsOf(EAquariaFilterPartGroup::Intake);
		const TArray<const FAquariaFilterPart*> Return = PartsOf(EAquariaFilterPartGroup::Return);
		if (!TestTrue(FString::Printf(TEXT("%s has an intake and a return"), *Name), Intake.Num() > 0 && Return.Num() > 0))
		{
			continue;
		}
		if (Type == EAquariaFilterType::Internal)
		{
			// Its body stands upright under the surface, clear of the substrate; the outlet points
			// forward from near its top; the cable goes over the rim and down behind the tank.
			const FAquariaFilterPart& Body = *Intake[0];
			const double Top = FMath::Max(Body.Start.Z, Body.End.Z);
			TestTrue(TEXT("Internal: the body is upright, under the surface and clear of the substrate"), Body.Start.X == Body.End.X && Body.Start.Y == Body.End.Y
				&& Top <= Geometry.WaterLevelCm - 1.0 && FMath::Min(Body.Start.Z, Body.End.Z) >= Geometry.SubstrateDepthCm + 1.0);
			const FAquariaFilterPart& Outlet = *Return[0];
			TestTrue(TEXT("Internal: the outlet is level, near the body's top, and points forward"), Outlet.Start.Z == Outlet.End.Z && Outlet.End.X < Outlet.Start.X && Outlet.Start.Z < Top && Outlet.Start.Z > Top - 5.0);
			const TArray<const FAquariaFilterPart*> Cable = PartsOf(EAquariaFilterPartGroup::Cable);
			TestTrue(TEXT("Internal: the cable goes over the rim and down behind the tank"), Cable.ContainsByPredicate([&Geometry](const FAquariaFilterPart* Part)
			{
				return FMath::Min(Part->Start.Z, Part->End.Z) > Geometry.InteriorHeightCm;
			}) && Cable.ContainsByPredicate([&Geometry, HalfDepth](const FAquariaFilterPart* Part)
			{
				return Part->Start.X > HalfDepth + Geometry.GlassThicknessCm && FMath::Min(Part->Start.Z, Part->End.Z) < 0.0;
			}));
			TestTrue(TEXT("Internal: the reported centre is the body's"), Layout.CanisterCenter.Equals(0.5 * (Body.Start + Body.End), Tolerance));
		}
		else if (Type == EAquariaFilterType::HangOnBack)
		{
			// The box hangs behind the back glass, its top above the rim; the waterfall lip stays
			// above the water, so the only obstacle is the intake tube.
			const TArray<const FAquariaFilterPart*> Box = PartsOf(EAquariaFilterPartGroup::HangOnBody);
			if (TestEqual(TEXT("Hang-on-back: one box"), Box.Num(), 1))
			{
				const FAquariaFilterPart& Body = *Box[0];
				TestTrue(TEXT("Hang-on-back: the box is behind the back glass"), Body.Start.X - Body.RadiusCm >= HalfDepth + Geometry.GlassThicknessCm - Tolerance);
				TestTrue(TEXT("Hang-on-back: the box hangs on the rim, its top above it"), Body.Start.Z + Body.RadiusCm > Geometry.InteriorHeightCm && Body.Start.Z - Body.RadiusCm < Geometry.InteriorHeightCm);
				TestTrue(TEXT("Hang-on-back: the reported centre is the box's"), Layout.CanisterCenter.Equals(0.5 * (Body.Start + Body.End), Tolerance));
			}
			TestTrue(TEXT("Hang-on-back: the waterfall lip stays above the water"), !Return.ContainsByPredicate([&Geometry](const FAquariaFilterPart* Part)
			{
				return FMath::Min(Part->Start.Z, Part->End.Z) - Part->RadiusCm <= Geometry.WaterLevelCm;
			}));
			TestTrue(TEXT("Hang-on-back: the intake reaches down near the substrate"), FMath::Min(Intake[0]->Start.Z, Intake[0]->End.Z) < Geometry.SubstrateDepthCm + 10.0);
			TestTrue(TEXT("Hang-on-back: fish avoid only the intake tube"), Layout.ObstacleGroups == TArray<EAquariaFilterPartGroup>({ EAquariaFilterPartGroup::Intake }));
		}
		else
		{
			// The sponge sits on the substrate; its lift tube rises above the surface, where the
			// airline goes in, and an elbow under the surface points forward.
			const FAquariaFilterPart& Sponge = *Intake[0];
			TestEqual(TEXT("Sponge: it sits on the substrate"), FMath::Min(Sponge.Start.Z, Sponge.End.Z), Geometry.SubstrateDepthCm);
			TestTrue(TEXT("Sponge: the air goes in at the top of the lift tube, above the water"), Layout.AirInlet.Z > Geometry.WaterLevelCm
				&& Return.ContainsByPredicate([&Layout](const FAquariaFilterPart* Part) { return Part->End.Equals(Layout.AirInlet, Tolerance); }));
			TestTrue(TEXT("Sponge: the airline goes in above the sponge"), FVector2D(Layout.AirInlet).Equals(FVector2D(Sponge.Start), Tolerance));
			TestTrue(TEXT("Sponge: the elbow is under the surface and points forward"), Return.ContainsByPredicate([&Geometry](const FAquariaFilterPart* Part)
			{
				return Part->Start.Z == Part->End.Z && Part->End.X < Part->Start.X && Part->Start.Z < Geometry.WaterLevelCm;
			}));
			TestTrue(TEXT("Sponge: fish avoid the sponge, the lift tube and the elbow"),
				Layout.ObstacleGroups == TArray<EAquariaFilterPartGroup>({ EAquariaFilterPartGroup::Intake, EAquariaFilterPartGroup::Return, EAquariaFilterPartGroup::Return }));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterTypeFitTest, "Aquaria.Content.FilterTypeFits", AquariaTest::Flags)

bool FAquariaFilterTypeFitTest::RunTest(const FString& Parameters)
{
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	// Each other filter type (M14) checks its own fit: water deep enough where it stands, and room
	// across and front to back. The canister's stand and pipe checks do not apply to it.
	struct FCase
	{
		EAquariaFilterType Type;
		double MinWaterDepthCm;
		const TCHAR* Axis;
		double MinSizeCm;
	};
	// Internal: 2 cm above the substrate + 18 cm body + 2 cm under the surface; 2 x (7 + 2) cm wide.
	// Hang-on-back: the canister's intake strainer covered; 2 x (22 + 2) cm wide for the box.
	// Sponge: 14 cm sponge + 3 cm of lift tube + 1.5 cm for the elbow; 2 x (10 + 2) cm wide.
	const FCase Cases[] = {
		{ EAquariaFilterType::Internal, 22.0, TEXT("wide"), 18.0 },
		{ EAquariaFilterType::HangOnBack, 20.0, TEXT("wide"), 48.0 },
		{ EAquariaFilterType::Sponge, 18.5, TEXT("wide"), 24.0 },
		{ EAquariaFilterType::Internal, 22.0, TEXT("deep"), 14.5 },
		{ EAquariaFilterType::Sponge, 18.5, TEXT("deep"), 12.0 },
	};
	for (const FCase& Case : Cases)
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModelOfType(Case.Type);
		const FString Name = Model->DisplayName.ToString();
		TestEqual(FString::Printf(TEXT("%s needs %g cm of water above the substrate"), *Name, Case.MinWaterDepthCm), UAquariaFilterComponent::GetMinWaterDepthCm(*Model), Case.MinWaterDepthCm);

		TArray<FString> Errors;
		FAquariaTankGeometry Shallow;
		Shallow.WaterLevelCm = Shallow.SubstrateDepthCm + Case.MinWaterDepthCm;
		TestTrue(FString::Printf(TEXT("%s fits at exactly its water depth (%s)"), *Name, *FString::Join(Errors, TEXT(" | "))), UAquariaFilterComponent::CheckFits(Shallow, *Model, Errors));
		Shallow.WaterLevelCm -= 0.5;
		Errors.Reset();
		const FString DepthText = FString::Printf(TEXT("Filter %s needs at least %s cm of water above the substrate"), *Model->GetName(), *FormatCm(RoundUpForMessage(Case.MinWaterDepthCm)));
		TestTrue(FString::Printf(TEXT("%s: half a centimetre shallower, the only error is '%s' (errors: %s)"), *Name, *DepthText, *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckFits(Shallow, *Model, Errors) && Errors.Num() == 1 && Errors[0].StartsWith(DepthText));

		FAquariaTankGeometry Small;
		double& Size = FCString::Strcmp(Case.Axis, TEXT("wide")) == 0 ? Small.InteriorWidthCm : Small.InteriorDepthCm;
		Size = Case.MinSizeCm;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("%s fits a tank exactly %g cm %s (%s)"), *Name, Case.MinSizeCm, Case.Axis, *FString::Join(Errors, TEXT(" | "))), UAquariaFilterComponent::CheckFits(Small, *Model, Errors));
		Size -= 0.5;
		Errors.Reset();
		const FString SizeText = FString::Printf(TEXT("needs a tank at least %s cm %s inside"), *FormatCm(Case.MinSizeCm), Case.Axis);
		TestTrue(FString::Printf(TEXT("%s: half a centimetre less %s, the only error is '%s' (errors: %s)"), *Name, Case.Axis, *SizeText, *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckFits(Small, *Model, Errors) && Errors.Num() == 1 && Errors[0].Contains(SizeText));

		// The canister-only checks pass it: it does not stand in the stand or run pipes over the rim.
		FAquariaTankGeometry LowStand;
		LowStand.StandHeightCm = 30.0;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("%s does not need the stand's height"), *Name), UAquariaFilterComponent::CheckFits(LowStand, *Model, Errors));
		TestEqual(FString::Printf(TEXT("%s: no canister-only rule"), *Name), UAquariaFilterComponent::GetMinTankWidthForPipesCm(*Model) + UAquariaFilterComponent::GetMinWaterDepthForPipesCm(*Model), 0.0);
	}

	// A hang-on-back's box hangs at the rim: a tank too short for half of it fails.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::HangOnBack);
	HangOnBack->FootprintCm = FVector(30.0, 40.0, 30.0);
	// It reaches 2 cm above the rim, so a tank must be at least 30 - 2 = 28 cm tall inside.
	FAquariaTankGeometry Short;
	Short.InteriorHeightCm = 28.0;
	Short.WaterLevelCm = 27.0;
	TArray<FString> Errors;
	const bool bFitsShort = UAquariaFilterComponent::CheckFits(Short, *HangOnBack, Errors);
	TestTrue(FString::Printf(TEXT("A hang-on-back box 30 cm tall hangs on a tank 28 cm tall (%s)"), *FString::Join(Errors, TEXT(" | "))), bFitsShort);
	Short.InteriorHeightCm = 27.0;
	Short.WaterLevelCm = 26.0;
	Errors.Reset();
	const bool bFitsShorter = UAquariaFilterComponent::CheckFits(Short, *HangOnBack, Errors);
	TestTrue(FString::Printf(TEXT("...but not on one 27 cm tall (errors: %s)"), *FString::Join(Errors, TEXT(" | "))),
		!bFitsShorter && Errors.Num() == 1 && Errors[0].Contains(TEXT("needs a tank at least 28 cm tall inside")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentLivesTest, "Aquaria.Content.EquipmentLives", AquariaTest::Flags)

bool FAquariaEquipmentLivesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;
	// Wear (M16): every heater and air pump says how long it lasts in use.
	const AquariaTest::FTestEquipment Equipment;
	TArray<FString> Errors;
	TestTrue(FString::Printf(TEXT("The test heater and air pump are valid (%s)"), *FString::Join(Errors, TEXT(" | "))),
		Equipment.Large->Validate(Errors) && Equipment.SmallAirPump->Validate(Errors) && Errors.IsEmpty());
	auto Refused = [this](UAquariaEquipmentDefinition& Model, const TCHAR* Fragment)
	{
		TArray<FString> Found;
		const bool bValid = Model.Validate(Found);
		TestFalse(FString::Printf(TEXT("%s is refused"), Fragment), bValid);
		TestTrue(FString::Printf(TEXT("...saying \"%s\" (%s)"), Fragment, *FString::Join(Found, TEXT(" | "))),
			Found.ContainsByPredicate([Fragment](const FString& Error) { return Error.Contains(Fragment); }));
	};
	const TStrongObjectPtr<UAquariaHeaterDefinition> Heater = AquariaTest::MakeHeater(TEXT("heater.test_lifeless"), 100.0, 25.0, 2.5, 50.0, 150.0);
	Heater->Spec.LifeHours = 0.0;
	Refused(*Heater, TEXT("A heater needs Spec.LifeHours > 0"));
	Heater->Spec.LifeHours = std::numeric_limits<double>::quiet_NaN();
	Refused(*Heater, TEXT("LifeHours must be within"));
	const TStrongObjectPtr<UAquariaAirPumpDefinition> Pump = AquariaTest::MakeAirPump(TEXT("air_pump.test_lifeless"), 60.0, 2.0, 4.0, 20.0, 150.0);
	Pump->Spec.LifeHours = 0.0;
	Refused(*Pump, TEXT("An air pump needs Spec.LifeHours > 0"));
	Pump->Spec.LifeHours = 2.0 * AquariaWear::MaxLifeHours;
	Refused(*Pump, TEXT("LifeHours must be within"));

	// Prices (M18): whole coins, 0 to a million, on every equipment model and the catalog's supplies.
	const TStrongObjectPtr<UAquariaLightDefinition> Light = AquariaTest::MakeLight(TEXT("light.test_priced"), 1.0, 20.0, 100.0, 60.0, 400.0);
	Light->PriceCoins = -1;
	Refused(*Light, TEXT("PriceCoins and ServiceCoins must be within 0..1e+06 (are -1 and 0)"));
	Light->PriceCoins = 90;
	Light->ServiceCoins = 2000000;
	Refused(*Light, TEXT("PriceCoins and ServiceCoins must be within 0..1e+06 (are 90 and 2000000)"));
	Light->ServiceCoins = 0;
	Errors.Reset();
	TestTrue(TEXT("A priced light is valid"), Light->Validate(Errors));
	struct FCatalogCase
	{
		const TCHAR* Expected;
		TFunction<void(UAquariaEquipmentCatalog&)> Break;
	};
	const FCatalogCase CatalogCases[] = {
		{ TEXT("FoodCoinsPerGram must be within 0..1000"), [](UAquariaEquipmentCatalog& C) { C.FoodCoinsPerGram = -0.5; } },
		{ TEXT("FoodCoinsPerGram must be within 0..1000"), [](UAquariaEquipmentCatalog& C) { C.FoodCoinsPerGram = 5000.0; } },
		{ TEXT("FoodCoinsPerGram must be within 0..1000"), [](UAquariaEquipmentCatalog& C) { C.FoodCoinsPerGram = std::numeric_limits<double>::quiet_NaN(); } },
		{ TEXT("BufferDoseCoins must be within 0..1e+06 (is -2)"), [](UAquariaEquipmentCatalog& C) { C.BufferDoseCoins = -2; } },
	};
	for (const FCatalogCase& Case : CatalogCases)
	{
		const AquariaTest::FTestEquipment Priced;
		Priced.Catalog->FoodCoinsPerGram = 0.4;
		Priced.Catalog->BufferDoseCoins = 3;
		TArray<FString> Found;
		TestTrue(TEXT("A priced catalog is valid"), Priced.Catalog->Validate(Found));
		Case.Break(*Priced.Catalog);
		Found.Reset();
		const bool bValid = Priced.Catalog->Validate(Found);
		TestTrue(FString::Printf(TEXT("Catalog: a broken price is reported (%s; got: %s)"), Case.Expected, *FString::Join(Found, TEXT(" | "))), !bValid && ContainsText(Found, Case.Expected));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHeaterLayoutTest, "Aquaria.Content.HeaterLayoutIsCompact", AquariaTest::Flags)

bool FAquariaHeaterLayoutTest::RunTest(const FString& Parameters)
{
	const FAquariaTankGeometry Geometry;
	const AquariaTest::FTestEquipment Equipment;
	const UAquariaHeaterDefinition& Model = *Equipment.Large;
	const FAquariaHeaterLayout Layout = AquariaHeaterLayout::Compute(Geometry, &Model);
	TestTrue(TEXT("No model, no heater"), AquariaHeaterLayout::Compute(Geometry, nullptr).IsEmpty());
	if (!TestEqual(TEXT("A tube, a head and a cable of three runs"), Layout.Parts.Num(), 5))
	{
		return false;
	}

	// Upright against the left side glass, near the back: 12 cm in front of the back glass (X 22.5),
	// 1 cm from the left glass (Y -60) plus its head's radius (1.2 x 1.25), 3 cm above the substrate.
	const FBox Water = Geometry.GetWaterBox();
	TestTrue(TEXT("It stands upright"), Layout.Bottom.X == Layout.Top.X && Layout.Bottom.Y == Layout.Top.Y && Layout.Top.Z > Layout.Bottom.Z);
	TestTrue(TEXT("...12 cm in front of the back glass"), FMath::IsNearlyEqual(Layout.Bottom.X, Water.Max.X - 12.0, 1e-9));
	TestTrue(TEXT("...against the left side glass"), FMath::IsNearlyEqual(Layout.Bottom.Y, Water.Min.Y + 1.0 + 1.5, 1e-9));
	TestTrue(TEXT("...3 cm above the substrate"), FMath::IsNearlyEqual(Layout.Bottom.Z, Geometry.SubstrateDepthCm + 3.0, 1e-9));
	TestTrue(TEXT("...its length tall"), FMath::IsNearlyEqual(Layout.Top.Z - Layout.Bottom.Z, Model.LengthCm, 1e-9));
	TestTrue(TEXT("Its head stays under the water"), Layout.Top.Z + AquariaHeaterLayout::MinCoverCm <= Water.Max.Z);

	// Compact and secondary: about 0.2 L at its head's width, a sliver of the tank's 227 L, in the back corner.
	const double VolumeL = UE_DOUBLE_PI * FMath::Square(0.5 * 1.2 * Model.DiameterCm) * Model.LengthCm / 1000.0;
	TestTrue(FString::Printf(TEXT("The heater is compact (%.2f L, under 0.1%% of the water)"), VolumeL), VolumeL < 0.001 * Geometry.GetWaterVolumeL());
	TestTrue(TEXT("It stands in the back half of the tank"), Layout.Bottom.X > 0.0);
	for (const FAquariaHeaterPart& Part : Layout.Parts)
	{
		if (Part.Kind != EAquariaHeaterPart::Cable)
		{
			TestTrue(TEXT("The tube and head stay inside the water"), Water.IsInside(Part.Start) && Water.IsInside(Part.End)
				&& FMath::Abs(Part.Start.Y) + Part.RadiusCm <= Water.Max.Y);
		}
	}
	const FAquariaHeaterPart& Cable = Layout.Parts.Last();
	TestTrue(TEXT("The cable runs down behind the tank"), Cable.Kind == EAquariaHeaterPart::Cable && Cable.Start.X > Water.Max.X + Geometry.GlassThicknessCm && Cable.End.Z < 0.0);

	// Fish avoid all of it: the body at the head's radius, and the cable up through the surface.
	if (TestEqual(TEXT("Two obstacles: the body and the cable"), Layout.Obstacles.Num(), 2))
	{
		TestTrue(TEXT("The body's obstacle covers the tube and the head"), Layout.Obstacles[0].PointA == Layout.Bottom && Layout.Obstacles[0].PointB == Layout.Top
			&& FMath::IsNearlyEqual(Layout.Obstacles[0].RadiusCm, 1.5, 1e-9));
		TestTrue(TEXT("The cable's obstacle reaches above the water"), Layout.Obstacles[1].PointB.Z > Water.Max.Z);
	}

	// It stays clear of the filter's return pipe in the same back-left corner.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Filter = AquariaTest::MakeFilterModel();
	const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, Filter.Get());
	TArray<FString> Errors;
	TestTrue(TEXT("The slice heater fits the slice tank beside the filter"), AquariaHeaterLayout::CheckFits(Geometry, Model, FilterLayout, Errors) && Errors.IsEmpty());
	for (const FAquariaSwimObstacle& Pipe : FilterLayout.Obstacles)
	{
		for (const FAquariaSwimObstacle& Part : Layout.Obstacles)
		{
			TestTrue(TEXT("It keeps 1 cm from each filter pipe"), AquariaHeaterLayout::CapsuleGapCm(Part, Pipe) >= AquariaHeaterLayout::ClearanceCm - 1e-9);
		}
	}
	TestEqual(TEXT("Every slice heater needs its length + 5 cm of water"), AquariaHeaterLayout::GetMinWaterDepthCm(*Equipment.Long), 40.0, 1e-12);

	// Too shallow, too shallow a tank, too close to the pipes: each named.
	FAquariaTankGeometry Shallow = Geometry;
	Shallow.WaterLevelCm = 30.0;
	Errors.Reset();
	TestTrue(TEXT("A heater in water too shallow is refused, naming the depth"), !AquariaHeaterLayout::CheckFits(Shallow, Model, FilterLayout, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("needs at least 35 cm of water above the substrate")) && Errors[0].Contains(TEXT("the tank has 25 cm")));
	FAquariaTankGeometry Thin = Geometry;
	Thin.InteriorDepthCm = 13.0;
	Errors.Reset();
	TestTrue(TEXT("A tank too shallow front to back is refused"), !AquariaHeaterLayout::CheckFits(Thin, Model, FAquariaFilterLayout(), Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("needs a tank at least 13.5 cm deep inside")));
	FAquariaFilterLayout Crowded;
	Crowded.Obstacles.Add({ Layout.Bottom + FVector(0.0, 2.0, 0.0), Layout.Top + FVector(0.0, 2.0, 0.0), 0.8 });
	Crowded.ObstacleGroups.Add(EAquariaFilterPartGroup::Return);
	Errors.Reset();
	TestTrue(TEXT("A filter pipe in its way is named"), !AquariaHeaterLayout::CheckFits(Geometry, Model, Crowded, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("would stand 0 cm from the filter's return pipe and nozzle; it needs 1 cm")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAirLayoutTest, "Aquaria.Content.LightAndAirLayoutIsCompact", AquariaTest::Flags)

bool FAquariaLightAirLayoutTest::RunTest(const FString& Parameters)
{
	const FAquariaTankGeometry Geometry;
	const AquariaTest::FTestEquipment Equipment;
	const FBox Water = Geometry.GetWaterBox();
	TestTrue(TEXT("No model, no light and no air pump"), AquariaLightLayout::Compute(Geometry, nullptr).IsEmpty() && AquariaAirPumpLayout::Compute(Geometry, nullptr).IsEmpty());

	// The light: one thin bar across the top of the tank, centred, a little behind the middle
	// (0.2 of the half depth: X 4.5), out of the water, on two arms that rest on the side glass.
	const UAquariaLightDefinition& Light = *Equipment.PlantedLight;
	const FAquariaLightLayout LightLayout = AquariaLightLayout::Compute(Geometry, &Light);
	if (!TestEqual(TEXT("A light is one bar and its two arms"), LightLayout.Parts.Num(), 3))
	{
		return false;
	}
	const FAquariaLightAirPart& Bar = LightLayout.Parts[0];
	TestTrue(TEXT("It lies across the tank's width, centred, its model's length"), Bar.Kind == EAquariaLightAirPart::LightBar && Bar.Start.X == Bar.End.X && Bar.Start.Z == Bar.End.Z
		&& FMath::IsNearlyEqual(Bar.End.Y - Bar.Start.Y, Light.LengthCm, 1e-9) && FMath::IsNearlyEqual(Bar.Start.Y + Bar.End.Y, 0.0, 1e-9));
	TestTrue(TEXT("...a little behind the middle"), FMath::IsNearlyEqual(Bar.Start.X, 4.5, 1e-9));
	TestTrue(TEXT("...on the rim, out of the water"), Bar.Start.Z - Bar.RadiusCm >= Geometry.InteriorHeightCm - 1e-9 && Bar.Start.Z - Bar.RadiusCm > Water.Max.Z);
	TestTrue(TEXT("It is thin (3 cm across) and lights the tank from the rim"), FMath::IsNearlyEqual(2.0 * Bar.RadiusCm, 3.0, 1e-9)
		&& FMath::IsNearlyEqual(LightLayout.Emitter.Z, Geometry.InteriorHeightCm, 1e-9) && FMath::IsNearlyEqual(LightLayout.LengthCm, Light.LengthCm, 1e-9));
	// The 100 cm bar ends 10 cm short of the 120 cm tank's side glass (1 cm thick): an arm from under
	// each end (1 cm in, inside its bracket) along the rim to the middle of the glass's top (Y 60.5),
	// lying on it.
	const double GlassY = 0.5 * Geometry.InteriorWidthCm + 0.5 * Geometry.GlassThicknessCm;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FAquariaLightAirPart& Arm = LightLayout.Parts[1 + Side];
		const double Sign = Side == 0 ? -1.0 : 1.0;
		const double ArmZ = Geometry.InteriorHeightCm + Arm.RadiusCm;
		TestTrue(FString::Printf(TEXT("Arm %d runs from the bar's end along the rim to the middle of the side glass's top, lying on it"), Side),
			Arm.Kind == EAquariaLightAirPart::LightArm && Arm.Start.Equals(FVector(Bar.Start.X, Sign * (0.5 * Light.LengthCm - AquariaLightLayout::ArmUnderBarCm), ArmZ), 1e-9)
			&& Arm.End.Equals(FVector(Bar.Start.X, Sign * GlassY, ArmZ), 1e-9) && FMath::IsNearlyEqual(GlassY, 60.5, 1e-9));
		TestTrue(FString::Printf(TEXT("...thin, and meeting the bar (arm %d)"), Side), Arm.RadiusCm > 0.0 && Arm.RadiusCm < 0.5 * Bar.RadiusCm
			&& ArmZ + Arm.RadiusCm > Bar.Start.Z - Bar.RadiusCm);
	}
	// A bar that reaches the middle of the side glass's top stands on the glass by its brackets.
	auto PartsOnWidth = [&](double WidthCm)
	{
		FAquariaTankGeometry Other = Geometry;
		Other.InteriorWidthCm = WidthCm;
		return AquariaLightLayout::Compute(Other, &Light).Parts.Num();
	};
	TestEqual(TEXT("A bar ending over the middle of the side glass needs no arms"), PartsOnWidth(Light.LengthCm - Geometry.GlassThicknessCm), 1);
	TestEqual(TEXT("...nor one ending at the glass's outer face"), PartsOnWidth(Light.LengthCm - 2.0 * Geometry.GlassThicknessCm), 1);
	TestEqual(TEXT("...but one ending on the glass's inner half has them"), PartsOnWidth(Light.LengthCm - 0.5 * Geometry.GlassThicknessCm), 3);
	TestEqual(TEXT("...as has one as long as the tank is wide inside"), PartsOnWidth(Light.LengthCm), 3);
	TArray<FString> Errors;
	TestTrue(TEXT("The slice light fits the slice tank (122 cm wide outside)"), AquariaLightLayout::CheckFits(Geometry, Light, Errors) && Errors.IsEmpty());
	FAquariaTankGeometry Small = Geometry;
	Small.InteriorWidthCm = 60.0;
	Errors.Reset();
	TestTrue(TEXT("A light longer than the tank is wide is refused, naming both"), !AquariaLightLayout::CheckFits(Small, Light, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("is 100 cm long; the tank is 62 cm wide, so it would overhang the glass")));

	// The air pump: a short stone on the substrate near the back glass (3 cm in front of it: X 19.5),
	// right of the middle (a quarter of the half width: Y 15); the airline up the back glass, over
	// the rim and down to the pump on the stand's shelf, left of the middle.
	const UAquariaAirPumpDefinition& Pump = *Equipment.MediumAirPump;
	const FAquariaAirPumpLayout AirLayout = AquariaAirPumpLayout::Compute(Geometry, &Pump);
	if (!TestEqual(TEXT("A stone, an airline of six runs and the pump's body"), AirLayout.Parts.Num(), 8))
	{
		return false;
	}
	TestTrue(TEXT("The stone lies near the back glass, right of the middle, on the substrate"), AirLayout.Stone.Equals(FVector(19.5, 15.0, Geometry.SubstrateDepthCm + AquariaAirPumpLayout::StoneRadiusCm), 1e-9));
	const FAquariaLightAirPart& Stone = AirLayout.Parts[0];
	TestTrue(TEXT("...its model's length, inside the water"), Stone.Kind == EAquariaLightAirPart::AirStone && FMath::IsNearlyEqual(FVector::Dist(Stone.Start, Stone.End), Pump.StoneLengthCm, 1e-9)
		&& Water.IsInside(Stone.Start) && Water.IsInside(Stone.End));
	const double StoneVolumeL = UE_DOUBLE_PI * FMath::Square(Stone.RadiusCm) * Pump.StoneLengthCm / 1000.0;
	TestTrue(FString::Printf(TEXT("The stone is compact (%.3f L, under 0.1%% of the water)"), StoneVolumeL), StoneVolumeL < 0.001 * Geometry.GetWaterVolumeL());
	int32 AirLines = 0;
	for (const FAquariaLightAirPart& Part : AirLayout.Parts)
	{
		AirLines += Part.Kind == EAquariaLightAirPart::AirLine ? 1 : 0;
		if (Part.Kind == EAquariaLightAirPart::AirLine)
		{
			TestTrue(TEXT("The airline is thin"), FMath::IsNearlyEqual(Part.RadiusCm, AquariaAirPumpLayout::AirLineRadiusCm, 1e-9));
		}
	}
	TestEqual(TEXT("Six airline runs"), AirLines, 6);
	const FAquariaLightAirPart& Body = AirLayout.Parts.Last();
	const double ShelfTop = Geometry.GetFloorZ() + AquariaStandLayout::ShelfCm;
	TestTrue(TEXT("The pump's body lies on the stand's shelf, left of the middle"), Body.Kind == EAquariaLightAirPart::PumpBody && FMath::IsNearlyEqual(Body.Start.Z - Body.RadiusCm, ShelfTop, 1e-9)
		&& FMath::IsNearlyEqual(0.5 * (Body.Start.Y + Body.End.Y), -15.0, 1e-9) && FMath::IsNearlyEqual(FVector::Dist(Body.Start, Body.End), AquariaAirPumpLayout::PumpLengthCm, 1e-9));
	if (TestEqual(TEXT("Two obstacles in the water: the stone and the airline"), AirLayout.Obstacles.Num(), 2))
	{
		TestTrue(TEXT("The airline's obstacle climbs the back glass through the surface"), AirLayout.Obstacles[1].PointB.Z > Water.Max.Z && AirLayout.Obstacles[1].PointA.X > AirLayout.Stone.X);
	}

	// Beside the slice's filter and heater: 1 cm from each pipe, the heater and the canister.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Filter = AquariaTest::MakeFilterModel();
	const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Geometry, Filter.Get());
	const TArray<FAquariaSwimObstacle> HeaterObstacles = AquariaHeaterLayout::Compute(Geometry, Equipment.Large.Get()).Obstacles;
	Errors.Reset();
	TestTrue(TEXT("The slice air pump fits the slice tank beside the filter and the heater"), AquariaAirPumpLayout::CheckFits(Geometry, Pump, FilterLayout, HeaterObstacles, Errors) && Errors.IsEmpty());
	TestTrue(TEXT("...clear of the pipes and the heater"), AquariaAirPumpLayout::IsClearOf(AirLayout.Obstacles, FilterLayout.Obstacles) && AquariaAirPumpLayout::IsClearOf(AirLayout.Obstacles, HeaterObstacles));

	// Each problem named: a tank too shallow for the stone, a pipe or the heater in its way, the canister in the pump's.
	FAquariaTankGeometry Thin = Geometry;
	Thin.InteriorDepthCm = 5.0;
	Errors.Reset();
	TestTrue(TEXT("A tank too shallow front to back for the stone is refused"), !AquariaAirPumpLayout::CheckFits(Thin, Pump, FAquariaFilterLayout(), {}, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("does not fit inside the glass of a tank 120 cm wide and 5 cm deep")));
	FAquariaFilterLayout Crowded;
	Crowded.Obstacles.Add({ AirLayout.Stone + FVector(0.0, 0.0, 1.5), AirLayout.Stone + FVector(0.0, 0.0, 20.0), 0.8 });
	Crowded.ObstacleGroups.Add(EAquariaFilterPartGroup::Return);
	Errors.Reset();
	TestTrue(TEXT("A filter pipe at the stone is named"), !AquariaAirPumpLayout::CheckFits(Geometry, Pump, Crowded, {}, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("would stand within 1 cm of the filter's pipes")));
	Errors.Reset();
	TestTrue(TEXT("A heater at the stone is named"), !AquariaAirPumpLayout::CheckFits(Geometry, Pump, FAquariaFilterLayout(), Crowded.Obstacles, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("would stand within 1 cm of the heater")));
	FAquariaFilterLayout CanisterBeside;
	CanisterBeside.Parts.Add({ FVector(0.0, Body.End.Y + 3.5, ShelfTop), FVector(0.0, Body.End.Y + 3.5, ShelfTop + 30.0), 3.0, EAquariaFilterPartGroup::Canister });
	Errors.Reset();
	TestTrue(TEXT("A canister crowding the pump on the shelf is named"), !AquariaAirPumpLayout::CheckFits(Geometry, Pump, CanisterBeside, {}, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("within 1 cm of the filter's canister")));

	// With an air-driven sponge filter (M14) the pump drives the filter: its airline goes from the
	// top of the lift tube over the rim and down to the pump; there is no stone, and nothing of it
	// is in the water.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	const FAquariaFilterLayout SpongeLayout = UAquariaFilterComponent::ComputeLayout(Geometry, SpongeFilter.Get());
	const FAquariaAirPumpLayout Driving = AquariaAirPumpLayout::Compute(Geometry, &Pump, &SpongeLayout);
	TestTrue(TEXT("With a sponge filter the pump drives it: no stone and no obstacle"), Driving.bDrivesFilter && Driving.Obstacles.IsEmpty()
		&& !Driving.Parts.ContainsByPredicate([](const FAquariaLightAirPart& Part) { return Part.Kind == EAquariaLightAirPart::AirStone; }));
	TestTrue(TEXT("...its airline starts at the top of the filter's lift tube"), !Driving.Parts.IsEmpty() && Driving.Parts[0].Kind == EAquariaLightAirPart::AirLine
		&& Driving.Parts[0].Start.Equals(SpongeLayout.AirInlet, 1e-9));
	TestTrue(TEXT("...the airline stays out of the water"), !Driving.Parts.ContainsByPredicate([&Water](const FAquariaLightAirPart& Part)
	{
		return Part.Kind == EAquariaLightAirPart::AirLine && FMath::LineBoxIntersection(Water.ExpandBy(Part.RadiusCm), Part.Start, Part.End, Part.End - Part.Start);
	}));
	TestTrue(TEXT("...and ends at the same pump on the shelf"), !Driving.Parts.IsEmpty() && Driving.Parts.Last().Kind == EAquariaLightAirPart::PumpBody
		&& Driving.Parts.Last().Start.Equals(Body.Start, 1e-9) && Driving.Parts.Last().End.Equals(Body.End, 1e-9));
	TestTrue(TEXT("Its 'stone' point marks the bottom of the lift tube"), Driving.Stone.Equals(FVector(SpongeLayout.AirInlet.X, SpongeLayout.AirInlet.Y, Geometry.SubstrateDepthCm), 1e-9));
	Errors.Reset();
	TestTrue(FString::Printf(TEXT("The slice air pump drives the sponge filter beside the heater (%s)"), *FString::Join(Errors, TEXT(" | "))),
		AquariaAirPumpLayout::CheckFits(Geometry, Pump, SpongeLayout, HeaterObstacles, Errors));

	// A hang-on-back filter's box hangs behind the tank: the airline down the back must clear it.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::HangOnBack);
	Errors.Reset();
	TestTrue(FString::Printf(TEXT("The slice air pump fits beside a hang-on-back filter (%s)"), *FString::Join(Errors, TEXT(" | "))),
		AquariaAirPumpLayout::CheckFits(Geometry, Pump, UAquariaFilterComponent::ComputeLayout(Geometry, HangOnBack.Get()), HeaterObstacles, Errors));
	// 48 cm wide: the box (22 cm wide, 2 cm from the right glass) reaches the middle, and the
	// airline comes down behind the tank 2 cm right of the middle, through it.
	FAquariaTankGeometry Narrow = Geometry;
	Narrow.InteriorWidthCm = 48.0;
	const FAquariaFilterLayout NarrowHangOn = UAquariaFilterComponent::ComputeLayout(Narrow, HangOnBack.Get());
	TestTrue(TEXT("On a tank 48 cm wide the airline runs into the hang-on-back's box"), AquariaAirPumpLayout::GetFitProblems(Narrow, Pump, NarrowHangOn, {})
		== TArray<EAquariaAirPumpFitProblem>({ EAquariaAirPumpFitProblem::FilterBody }));
	Errors.Reset();
	TestTrue(FString::Printf(TEXT("...and the message names it (%s)"), *FString::Join(Errors, TEXT(" | "))), !AquariaAirPumpLayout::CheckFits(Narrow, Pump, NarrowHangOn, {}, Errors)
		&& Errors.Num() == 1 && Errors[0].Contains(TEXT("airline would run within 1 cm of the hang-on-back filter's box behind the tank")));
	// The box is drawn with flat ends, and the airline comes down beside its left end: it is
	// measured to that end, not to a rounded cap 6 cm further out. 57 cm wide: the airline (Y 3.1)
	// passes 1.1 cm from the box's end (Y 4.5); 56 cm wide: 0.75 cm, too close.
	for (const double Width : { 56.0, 57.0, 60.0, 70.0 })
	{
		FAquariaTankGeometry Sized = Geometry;
		Sized.InteriorWidthCm = Width;
		const TArray<EAquariaAirPumpFitProblem> Problems = AquariaAirPumpLayout::GetFitProblems(Sized, Pump, UAquariaFilterComponent::ComputeLayout(Sized, HangOnBack.Get()), {});
		TestEqual(FString::Printf(TEXT("A tank %.0f cm wide: the airline %s the hang-on-back's box"), Width, Width >= 57.0 ? TEXT("clears") : TEXT("does not clear")),
			Problems.IsEmpty(), Width >= 57.0);
	}
	// The gap to a flat-ended cylinder: beside its end, along it, and past its end square to it.
	const FAquariaSwimObstacle Box{ FVector(0.0, 0.0, 0.0), FVector(0.0, 10.0, 0.0), 2.0 };
	TestEqual(TEXT("A line square to the box, 1 cm past its end and inside its radius: 1 cm (less the line's radius)"),
		AquariaAirPumpLayout::CylinderGapCm({ FVector(-5.0, 11.0, 1.0), FVector(5.0, 11.0, 1.0), 0.25 }, Box), 0.75, 1e-9);
	TestEqual(TEXT("...beside the box along its length: the radial gap"), AquariaAirPumpLayout::CylinderGapCm({ FVector(3.0, 5.0, -5.0), FVector(3.0, 5.0, 5.0), 0.25 }, Box), 0.75, 1e-9);
	TestEqual(TEXT("...past the end and outside the radius: to the end's rim"), AquariaAirPumpLayout::CylinderGapCm({ FVector(6.0, 13.0, -5.0), FVector(6.0, 13.0, 5.0), 0.0 }, Box), 5.0, 1e-9);
	TestEqual(TEXT("A line along the box: the capsule gap"), AquariaAirPumpLayout::CylinderGapCm({ FVector(4.0, 0.0, 0.0), FVector(4.0, 10.0, 0.0), 0.0 }, Box), 2.0, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeederLayoutTest, "Aquaria.Content.FeederLayoutAndFit", AquariaTest::Flags)

bool FAquariaFeederLayoutTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const FAquariaTankGeometry Geometry;
	const AquariaTest::FTestEquipment Equipment;
	const FBox Water = Geometry.GetWaterBox();
	const UAquariaFeederDefinition& Feeder = *Equipment.CompactFeeder;

	// The definition: the simulation's checks on its spec, its default schedule and portion, and the drum's size.
	TArray<FString> Errors;
	TestTrue(FString::Printf(TEXT("The test feeders are valid (%s)"), *FString::Join(Errors, TEXT(" | "))), Feeder.Validate(Errors) && Equipment.LargeFeeder->Validate(Errors) && Errors.IsEmpty());
	struct FBreak
	{
		const TCHAR* Fragment;
		TFunction<void(UAquariaFeederDefinition&)> Apply;
	};
	const FBreak Breaks[] = {
		{ TEXT("The id must start with \"feeder.\""), [](UAquariaFeederDefinition& M) { M.Spec.ModelId = TEXT("heater.feeder"); } },
		{ TEXT("Spec: HopperCapacityMg must be above 0"), [](UAquariaFeederDefinition& M) { M.Spec.HopperCapacityMg = 0.0; } },
		{ TEXT("Spec: portions must satisfy 0 < MinPortionMg <= MaxPortionMg"), [](UAquariaFeederDefinition& M) { M.Spec.MinPortionMg = 700.0; } },
		{ TEXT("Spec: MaxFeedingsPerDay must be within 1..12"), [](UAquariaFeederDefinition& M) { M.Spec.MaxFeedingsPerDay = 13; } },
		{ TEXT("DefaultFeedingHours: feeding hours must rise, at least 1 h apart"), [](UAquariaFeederDefinition& M) { M.DefaultFeedingHours = { 11.0, 11.5 }; } },
		{ TEXT("DefaultFeedingHours: 5 feedings a day; it gives at most 4"), [](UAquariaFeederDefinition& M) { M.DefaultFeedingHours = { 8.0, 10.0, 12.0, 14.0, 16.0 }; } },
		{ TEXT("DefaultFeedingHours: feeding hour 24 is not on the clock"), [](UAquariaFeederDefinition& M) { M.DefaultFeedingHours = { 11.0, 24.0 }; } },
		{ TEXT("DefaultPortionMg must be within Spec's 50..600 (is 700)"), [](UAquariaFeederDefinition& M) { M.DefaultPortionMg = 700.0; } },
		{ TEXT("DrumDiameterCm must be within 2..20"), [](UAquariaFeederDefinition& M) { M.DrumDiameterCm = 1.0; } },
		{ TEXT("DrumLengthCm must be within 3..40"), [](UAquariaFeederDefinition& M) { M.DrumLengthCm = std::numeric_limits<double>::quiet_NaN(); } },
		// Wear (M16): its drum jams after its life's feedings.
		{ TEXT("A feeder needs Spec.LifeFeedings > 0"), [](UAquariaFeederDefinition& M) { M.Spec.LifeFeedings = 0; } },
		{ TEXT("Spec: LifeFeedings must be within 0..1000000 (is 2000000)"), [](UAquariaFeederDefinition& M) { M.Spec.LifeFeedings = 2000000; } },
	};
	for (const FBreak& Break : Breaks)
	{
		const TStrongObjectPtr<UAquariaFeederDefinition> Broken = AquariaTest::MakeFeeder(TEXT("feeder.test_broken"), 10000.0, 50.0, 600.0, 4, 300.0, 5.0, 9.0, 20.0, 300.0);
		Break.Apply(*Broken);
		TArray<FString> Found;
		const bool bValid = Broken->Validate(Found);
		TestTrue(FString::Printf(TEXT("Refused: '%s' (%s)"), Break.Fragment, *FString::Join(Found, TEXT(" | "))), !bValid && ContainsText(Found, Break.Fragment));
	}

	// The layout: the drum lies along the tank's width on the back rim, a quarter of the half width
	// left of the middle (Y -15), half over the back glass (X 22.5 - 1.25); the clamp's arm runs
	// over the glass and its leg down behind it, 0.8 cm clear of the glass (X 24.3), to 5 cm below the rim.
	TestTrue(TEXT("No model, no feeder"), AquariaFeederLayout::Compute(Geometry, nullptr).IsEmpty());
	const FAquariaFeederLayout Layout = AquariaFeederLayout::Compute(Geometry, &Feeder);
	if (!TestEqual(TEXT("A drum, the clamp's arm and its leg"), Layout.Parts.Num(), 3))
	{
		return false;
	}
	const FAquariaFeederPart& Drum = Layout.Parts[0];
	TestTrue(TEXT("The drum: its model's size, along the width, on the rim"), Drum.Kind == EAquariaFeederPart::Drum && FMath::IsNearlyEqual(Drum.RadiusCm, 2.5, 1e-9)
		&& Drum.Start.Equals(FVector(21.25, -19.5, 52.9), 1e-9) && Drum.End.Equals(FVector(21.25, -10.5, 52.9), 1e-9));
	TestTrue(TEXT("...its centre between them"), Layout.DrumCenter.Equals(FVector(21.25, -15.0, 52.9), 1e-9));
	TestTrue(TEXT("The clamp's arm runs from under the drum over the glass"), Layout.Parts[1].Kind == EAquariaFeederPart::Clamp
		&& Layout.Parts[1].Start.Equals(FVector(21.25, -15.0, 50.4), 1e-9) && Layout.Parts[1].End.Equals(FVector(24.3, -15.0, 50.4), 1e-9));
	TestTrue(TEXT("...and its leg down behind the glass"), Layout.Parts[2].Kind == EAquariaFeederPart::Clamp
		&& Layout.Parts[2].Start.Equals(FVector(24.3, -15.0, 50.4), 1e-9) && Layout.Parts[2].End.Equals(FVector(24.3, -15.0, 45.0), 1e-9));
	TestTrue(TEXT("Its food falls on the water under the drum's opening, in front of the back glass"), Layout.DropPoint.Equals(FVector(19.5, -15.0, Geometry.WaterLevelCm), 1e-9)
		&& Layout.DropPoint.X < 0.5 * Geometry.InteriorDepthCm);
	TestTrue(TEXT("No part is in the water"), !Layout.Parts.ContainsByPredicate([&Water](const FAquariaFeederPart& Part)
	{
		return FMath::LineBoxIntersection(Water.ExpandBy(Part.RadiusCm), Part.Start, Part.End, Part.End - Part.Start);
	}));
	const double GlassOuterX = 0.5 * Geometry.InteriorDepthCm + Geometry.GlassThicknessCm;
	TestTrue(TEXT("...nor in the back glass: the leg stands behind it"), Layout.Parts[2].Start.X - Layout.Parts[2].RadiusCm > GlassOuterX);
	const double DrumVolumeL = UE_DOUBLE_PI * FMath::Square(Drum.RadiusCm) * FVector::Dist(Drum.Start, Drum.End) / 1000.0;
	TestTrue(FString::Printf(TEXT("The feeder is compact (its drum %.3f L, under 0.1%% of the water)"), DrumVolumeL), DrumVolumeL < 0.001 * Geometry.GetWaterVolumeL());

	// Beside the slice's light, canister filter, heater and air pump it fits, 1 cm clear of each.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
	const FAquariaLightLayout Light = AquariaLightLayout::Compute(Geometry, Equipment.PlantedLight.Get());
	const FAquariaHeaterLayout Heater = AquariaHeaterLayout::Compute(Geometry, Equipment.Large.Get());
	const FAquariaFilterLayout Filter = UAquariaFilterComponent::ComputeLayout(Geometry, Canister.Get());
	const FAquariaAirPumpLayout Air = AquariaAirPumpLayout::Compute(Geometry, Equipment.MediumAirPump.Get(), &Filter);
	Errors.Reset();
	TestTrue(FString::Printf(TEXT("The slice feeder fits the slice tank beside its equipment (%s)"), *FString::Join(Errors, TEXT(" | "))),
		AquariaFeederLayout::CheckFits(Geometry, Feeder, &Light, &Filter, &Heater, &Air, Errors));
	TestTrue(TEXT("...and so does the large feeder"), AquariaFeederLayout::GetFitProblems(Geometry, *Equipment.LargeFeeder, &Light, &Filter, &Heater, &Air).IsEmpty());
	// ...and beside each other kind of filter (M14), with the air pump driving a sponge filter.
	for (const EAquariaFilterType Type : { EAquariaFilterType::HangOnBack, EAquariaFilterType::Internal, EAquariaFilterType::Sponge })
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModelOfType(Type);
		const FAquariaFilterLayout Other = UAquariaFilterComponent::ComputeLayout(Geometry, Model.Get());
		const FAquariaAirPumpLayout OtherAir = AquariaAirPumpLayout::Compute(Geometry, Equipment.MediumAirPump.Get(), &Other);
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("The slice feeder fits beside a %s filter (%s)"), *UEnum::GetValueAsString(Type), *FString::Join(Errors, TEXT(" | "))),
			AquariaFeederLayout::CheckFits(Geometry, Feeder, &Light, &Other, &Heater, &OtherAir, Errors));
	}

	// Each problem named, in order: no room on the rim, then each piece of equipment in its way.
	FAquariaTankGeometry Narrow = Geometry;
	Narrow.InteriorWidthCm = 10.0;
	Errors.Reset();
	TestTrue(FString::Printf(TEXT("A tank too narrow for the drum left of the middle is refused (%s)"), *FString::Join(Errors, TEXT(" | "))),
		!AquariaFeederLayout::CheckFits(Narrow, Feeder, nullptr, nullptr, nullptr, nullptr, Errors) && Errors.Num() == 1
		&& Errors[0].Contains(TEXT("drum (9 cm long, 5 cm across) does not fit on the back rim of a tank 10 cm wide and 45 cm deep")));
	FAquariaTankGeometry Shallow = Geometry;
	Shallow.InteriorDepthCm = 6.0;
	TestTrue(TEXT("...as is one too shallow front to back for the drum"), AquariaFeederLayout::GetFitProblems(Shallow, Feeder, nullptr, nullptr, nullptr, nullptr)
		== TArray<EAquariaFeederFitProblem>({ EAquariaFeederFitProblem::Rim }));
	TestTrue(TEXT("A tank 12 cm wide just has room"), [&]() { FAquariaTankGeometry Just = Geometry; Just.InteriorWidthCm = 12.0;
		return AquariaFeederLayout::GetFitProblems(Just, Feeder, nullptr, nullptr, nullptr, nullptr).IsEmpty(); }());
	// A part of each kind of equipment 0.5 cm above the drum.
	const FVector Over = Layout.DrumCenter + FVector(0.0, 0.0, Drum.RadiusCm + 0.5 + 0.5);
	FAquariaLightLayout LightOver;
	LightOver.Parts.Add({ Over - FVector(5.0, 0.0, 0.0), Over + FVector(5.0, 0.0, 0.0), 0.5, EAquariaLightAirPart::LightBar });
	FAquariaFilterLayout FilterOver;
	FilterOver.Parts.Add({ Over - FVector(5.0, 0.0, 0.0), Over + FVector(5.0, 0.0, 0.0), 0.5, EAquariaFilterPartGroup::Return });
	FAquariaHeaterLayout HeaterOver;
	HeaterOver.Parts.Add({ Over - FVector(5.0, 0.0, 0.0), Over + FVector(5.0, 0.0, 0.0), 0.5, EAquariaHeaterPart::Cable });
	FAquariaAirPumpLayout AirOver;
	AirOver.Parts.Add({ Over - FVector(5.0, 0.0, 0.0), Over + FVector(5.0, 0.0, 0.0), 0.5, EAquariaLightAirPart::AirLine });
	TestTrue(TEXT("The light, the filter, the heater and the air pump in its way are each named, in order"),
		AquariaFeederLayout::GetFitProblems(Geometry, Feeder, &LightOver, &FilterOver, &HeaterOver, &AirOver)
		== TArray<EAquariaFeederFitProblem>({ EAquariaFeederFitProblem::Light, EAquariaFeederFitProblem::Filter, EAquariaFeederFitProblem::Heater, EAquariaFeederFitProblem::AirPump }));
	Errors.Reset();
	AquariaFeederLayout::CheckFits(Geometry, Feeder, &LightOver, &FilterOver, &HeaterOver, &AirOver, Errors);
	TestTrue(FString::Printf(TEXT("...with a message each (%s)"), *FString::Join(Errors, TEXT(" | "))), Errors.Num() == 4 && Errors[0].Contains(TEXT("within 1 cm of the light bar"))
		&& Errors[1].Contains(TEXT("within 1 cm of the filter's parts")) && Errors[2].Contains(TEXT("within 1 cm of the heater's cable")) && Errors[3].Contains(TEXT("within 1 cm of the air pump's airline")));

	// The drum is drawn with flat ends: a pipe past its end is measured to that end, not to a
	// rounded cap 2.5 cm further out. 1.2 cm past it is clear; 0.8 cm is not.
	auto PipePastEnd = [&](double Gap) -> TArray<FAquariaSwimObstacle>
	{
		const double Y = Drum.End.Y + Gap;
		return { { FVector(Layout.DrumCenter.X, Y, 40.0), FVector(Layout.DrumCenter.X, Y, 60.0), 0.0 } };
	};
	TestTrue(TEXT("A pipe 1.2 cm past the drum's end is clear of it"), AquariaFeederLayout::IsClearOf(Layout, PipePastEnd(1.2)));
	TestFalse(TEXT("...one 0.8 cm past it is not"), AquariaFeederLayout::IsClearOf(Layout, PipePastEnd(0.8)));

	// The setup: a feeder that does not fit is an error; one off the catalog or for other tank sizes a warning.
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
	const AquariaTest::FTestScape Scape;
	const FAquariaTankSetup Setup = AquariaTest::MakeSetup(Small.Get(), Large.Get(), Scape);
	auto Check = [&](const FAquariaTankSetup& Candidate, bool bExpectValid, const TCHAR* Fragment, bool bInWarnings)
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		const bool bValid = AquariaTankSetup::Validate(Candidate, Canister.Get(), FoundErrors, FoundWarnings);
		TestTrue(FString::Printf(TEXT("%s: '%s' (%s)"), bInWarnings ? TEXT("Warning") : TEXT("Error"), Fragment, *FString::Join(bInWarnings ? FoundWarnings : FoundErrors, TEXT(" | "))),
			bValid == bExpectValid && ContainsText(bInWarnings ? FoundWarnings : FoundErrors, Fragment));
	};
	{
		TArray<FString> FoundErrors;
		TArray<FString> FoundWarnings;
		TestTrue(FString::Printf(TEXT("The setup with its feeder is valid (%s)"), *FString::Join(FoundErrors, TEXT(" | "))),
			AquariaTankSetup::Validate(Setup, Canister.Get(), FoundErrors, FoundWarnings) && FoundWarnings.IsEmpty());
	}
	{
		const TStrongObjectPtr<UAquariaFeederDefinition> Long = AquariaTest::MakeFeeder(TEXT("feeder.test_long"), 10000.0, 50.0, 600.0, 4, 300.0, 5.0, 40.0, 20.0, 300.0);
		FAquariaTankSetup Crowded = Setup;
		Crowded.Geometry.InteriorWidthCm = 40.0;
		Crowded.Scape.Reset();
		Crowded.LightModel = nullptr;
		Crowded.AirPumpModel = nullptr;
		Crowded.HeaterModel = nullptr;
		Crowded.FeederModel = Long.Get();
		Check(Crowded, false, TEXT("'s drum (40 cm long, 5 cm across) does not fit on the back rim of a tank 40 cm wide"), false);
		FAquariaTankSetup Unlisted = Setup;
		Unlisted.FeederModel = Long.Get();
		Unlisted.Geometry.InteriorWidthCm = 180.0;
		Unlisted.Scape.Reset();
		Check(Unlisted, true, TEXT("Feeder feeder.test_long is not in equipment catalog"), true);
		FAquariaTankSetup Big = Setup;
		Big.FeederModel = Equipment.CompactFeeder.Get();
		Big.EquipmentCatalog = Equipment.Catalog.Get();
		Big.Geometry.InteriorDepthCm = 60.0;
		Big.Geometry.InteriorHeightCm = 60.0;
		Big.Geometry.WaterLevelCm = 57.0;
		Check(Big, true, TEXT("Feeder feeder.test_compact suits tanks of 20..300 L"), true);
		FAquariaTankSetup BrokenFeeder = Setup;
		const TStrongObjectPtr<UAquariaFeederDefinition> NoHopper = AquariaTest::MakeFeeder(TEXT("feeder.test_empty"), 0.0, 50.0, 600.0, 4, 300.0, 5.0, 9.0, 20.0, 300.0);
		BrokenFeeder.FeederModel = NoHopper.Get();
		Check(BrokenFeeder, false, TEXT("Feeder feeder.test_empty: Spec: HopperCapacityMg must be above 0"), false);
	}

	// The tank starts with its setup's feeder: its default times and portion, its hopper full, as switched.
	const FGuid TankId(0x1A, 0x2B, 0x3C, 0x4D);
	const FAquariaTankState State = AquariaTankSetup::BuildInitialState(TankId, Setup, *Canister);
	TestFalse(TEXT("A new state does not wait for its setup's feeders"), State.bFeedersFromSetup);
	if (TestEqual(TEXT("The tank has the setup's feeder"), State.Feeders.Num(), 1))
	{
		const FAquariaFeederState& Installed = State.Feeders[0];
		TestEqual(TEXT("The feeder id derives from the tank id"), Installed.FeederId, AquariaTankSetup::MakeFeederId(TankId));
		TestTrue(TEXT("...of the setup's model, on its default times and portion, its hopper full, switched off"), Installed.ModelId == FName(TEXT("feeder.test_compact"))
			&& Installed.FeedingHours == TArray<double>({ 11.0, 18.0 }) && Installed.PortionMg == 300.0 && Installed.FoodInHopperMg == 10000.0 && Installed.HopperCapacityMg == 10000.0
			&& !Installed.bPowered && Installed.FeedingsGiven == 0 && Installed.FeedingsMissed == 0);
	}
	{
		FAquariaTankSetup Bare = Setup;
		Bare.FeederModel = nullptr;
		TestTrue(TEXT("Without a model the tank starts without a feeder"), AquariaTankSetup::BuildInitialState(TankId, Bare, *Canister).Feeders.IsEmpty());
	}
	TestNotEqual(TEXT("The feeder's id is its own, not another equipment's"), AquariaTankSetup::MakeFeederId(TankId), AquariaTankSetup::MakeAirPumpId(TankId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterFitTest, "Aquaria.Content.FilterFitsTheStand", AquariaTest::Flags)

bool FAquariaFilterFitTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;
	using namespace AquariaStandLayout;

	// The cabinet's free space as the tank draws it (tank-local cm): above the shelf, under the top
	// board, between the side panels, from the open front to the back panel.
	auto CabinetInside = [](const FAquariaTankGeometry& Geometry)
	{
		const FBox Outer = Geometry.GetOuterBox();
		return FBox(FVector(Outer.Min.X, Outer.Min.Y + SidePanelCm, Geometry.GetFloorZ() + ShelfCm),
			FVector(Outer.Max.X - BackPanelCm, Outer.Max.Y - SidePanelCm, -Geometry.GlassThicknessCm - TopBoardCm));
	};
	// Whether the drawn canister and pump head (upright cylinders) lie inside the cabinet.
	auto DrawnInside = [&CabinetInside](const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model)
	{
		const FBox Cabinet = CabinetInside(Geometry).ExpandBy(1e-6);
		const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Geometry, &Model);
		int32 CanisterParts = 0;
		for (const FAquariaFilterPart& Part : Layout.Parts)
		{
			if (Part.Group != EAquariaFilterPartGroup::Canister)
			{
				continue;
			}
			++CanisterParts;
			const FVector Radius(Part.RadiusCm, Part.RadiusCm, 0.0);
			if (!Cabinet.IsInsideOrOn(Part.Start - Radius) || !Cabinet.IsInsideOrOn(Part.Start + Radius)
				|| !Cabinet.IsInsideOrOn(Part.End - Radius) || !Cabinet.IsInsideOrOn(Part.End + Radius))
			{
				return false;
			}
		}
		return CanisterParts == 2;
	};

	const FAquariaTankGeometry Slice;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	TArray<FString> Errors;
	TestTrue(TEXT("The slice canister fits the slice stand"), UAquariaFilterComponent::CheckFitsStand(Slice, *Model, Errors) && Errors.Num() == 0);
	TestTrue(TEXT("The slice canister is drawn inside the stand"), DrawnInside(Slice, *Model));

	FAquariaTankGeometry Short;
	Short.StandHeightCm = 40.0;
	Errors.Reset();
	TestFalse(TEXT("A 32 cm canister does not fit a 40 cm stand"), UAquariaFilterComponent::CheckFitsStand(Short, *Model, Errors));
	TestTrue(TEXT("The message gives the stand height needed (6 + 32 + 4 + 3 = 45 cm)"), ContainsText(Errors, TEXT("needs a stand at least 45 cm tall")));
	// A size the check rejects never reads as the size needed: a stand 0.00001 cm short is given as
	// 44.99999 cm (six significant digits would show 45).
	Short.StandHeightCm = 44.99999;
	Errors.Reset();
	const bool bShortByLittle = !UAquariaFilterComponent::CheckFitsStand(Short, *Model, Errors);
	TestTrue(FString::Printf(TEXT("A stand just short of the size needed is given as it is (%s)"), *FString::Join(Errors, TEXT(" | "))),
		bShortByLittle && ContainsText(Errors, TEXT("needs a stand at least 45 cm tall")) && ContainsText(Errors, TEXT("the stand is 44.99999 cm")));

	// The width and depth messages name the tank size needed. With 3 cm glass, a 45 cm canister
	// needs 45 + 6 + 2.5 - 3 = 50.5 cm of width (the cabinet's sides are outside the glass) and
	// 45 - 6 + 3 = 42 cm of depth.
	FAquariaTankGeometry ThickGlass;
	ThickGlass.GlassThicknessCm = 3.0;
	ThickGlass.InteriorWidthCm = 50.0;
	ThickGlass.InteriorDepthCm = 41.0;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Wide = AquariaTest::MakeFilterModel();
	Wide->FootprintCm = FVector(45.0, 45.0, 30.0);
	Errors.Reset();
	TestFalse(TEXT("A 45 cm canister does not fit a 50 x 41 cm tank with 3 cm glass"), UAquariaFilterComponent::CheckFitsStand(ThickGlass, *Wide, Errors));
	TestTrue(FString::Printf(TEXT("The messages give the width and depth needed (%s)"), *FString::Join(Errors, TEXT(" | "))), Errors.Num() == 2
		&& ContainsText(Errors, TEXT("needs a tank at least 50.5 cm wide inside")) && ContainsText(Errors, TEXT("needs a tank at least 42 cm deep inside")));
	ThickGlass.InteriorWidthCm = 50.5;
	ThickGlass.InteriorDepthCm = 42.0;
	Errors.Reset();
	TestTrue(TEXT("At 50.5 x 42 cm it fits"), UAquariaFilterComponent::CheckFitsStand(ThickGlass, *Wide, Errors) && DrawnInside(ThickGlass, *Wide));

	// Sums of decimal sizes carry floating-point error (23.7 + 6 + 2.5 - 1 is 31.200000000000003,
	// and 6 + 3.06 + 4 + 3 is 16.060000000000002, which stays above 1606 when scaled by 100): the
	// size a message names, set as it reads, passes, and is the hundredth the sum stands for.
	// Needed sizes between hundredths are named rounded up (30.8333333 as 30.84, 30.123444 as
	// 30.13), and so are those a millionth over one (31.150001 as 31.16, 40.980001 as 40.99,
	// 41.660001 as 41.67: 31.15, 40.98 and 41.66 would be rejected).
	struct FDecimalCase
	{
		const TCHAR* What;
		FVector Footprint;
		double GlassCm;
		double FAquariaTankGeometry::* Field;
		double TooSmall;
		const TCHAR* Before;
		const TCHAR* After;
		double Expected;
	};
	for (const FDecimalCase& Case : {
		FDecimalCase{ TEXT("tank width"), FVector(23.7, 23.7, 20.0), 1.0, &FAquariaTankGeometry::InteriorWidthCm, 31.0, TEXT("needs a tank at least "), TEXT("cm wide inside"), 31.2 },
		FDecimalCase{ TEXT("tank depth"), FVector(32.2, 32.2, 20.0), 0.4, &FAquariaTankGeometry::InteriorDepthCm, 34.0, TEXT("needs a tank at least "), TEXT("cm deep inside"), 34.4 },
		FDecimalCase{ TEXT("stand height"), FVector(20.0, 20.0, 15.06), 1.0, &FAquariaTankGeometry::StandHeightCm, 28.0, TEXT("needs a stand at least "), TEXT("cm tall"), 28.06 },
		FDecimalCase{ TEXT("stand height (float error that survives scaling)"), FVector(20.0, 20.0, 3.06), 1.0, &FAquariaTankGeometry::StandHeightCm, 16.0, TEXT("needs a stand at least "), TEXT("cm tall"), 16.06 },
		FDecimalCase{ TEXT("tank width (between hundredths)"), FVector(23.3333333, 23.3333333, 20.0), 1.0, &FAquariaTankGeometry::InteriorWidthCm, 30.0, TEXT("needs a tank at least "), TEXT("cm wide inside"), 30.84 },
		FDecimalCase{ TEXT("stand height (between hundredths)"), FVector(20.0, 20.0, 17.123444), 1.0, &FAquariaTankGeometry::StandHeightCm, 28.0, TEXT("needs a stand at least "), TEXT("cm tall"), 30.13 },
		FDecimalCase{ TEXT("tank width (a millionth over a hundredth)"), FVector(23.650001, 23.650001, 20.0), 1.0, &FAquariaTankGeometry::InteriorWidthCm, 31.0, TEXT("needs a tank at least "), TEXT("cm wide inside"), 31.16 },
		FDecimalCase{ TEXT("stand height (a millionth over a hundredth)"), FVector(20.0, 20.0, 27.980001), 1.0, &FAquariaTankGeometry::StandHeightCm, 40.0, TEXT("needs a stand at least "), TEXT("cm tall"), 40.99 },
		FDecimalCase{ TEXT("tank depth (a millionth over a hundredth)"), FVector(39.460001, 39.460001, 20.0), 0.4, &FAquariaTankGeometry::InteriorDepthCm, 41.0, TEXT("needs a tank at least "), TEXT("cm deep inside"), 41.67 } })
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Decimal = AquariaTest::MakeFilterModel();
		Decimal->FootprintCm = Case.Footprint;
		FAquariaTankGeometry Tight;
		Tight.GlassThicknessCm = Case.GlassCm;
		Tight.*Case.Field = Case.TooSmall;
		Errors.Reset();
		double Named = 0.0;
		const bool bNamed = !UAquariaFilterComponent::CheckFitsStand(Tight, *Decimal, Errors) && FindNamedSize(Errors, Case.Before, Case.After, Named);
		TestTrue(FString::Printf(TEXT("Too small a %s names the %g cm needed (%s)"), Case.What, Case.Expected, *FString::Join(Errors, TEXT(" | "))), bNamed && Named == Case.Expected);
		Tight.*Case.Field = Named;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("At the %s named, the canister fits"), Case.What), UAquariaFilterComponent::CheckFitsStand(Tight, *Decimal, Errors) && Errors.IsEmpty());
	}

	// Each message gives the current size to the nearest 0.000001 cm: a tank 0.000002 cm short of
	// the 31.15 cm wide or 34.4 cm deep it needs reads as 31.149998 or 34.399998 cm, not as the
	// size needed.
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Snug = AquariaTest::MakeFilterModel();
		Snug->FootprintCm = FVector(23.65, 23.65, 20.0);
		FAquariaTankGeometry JustNarrow;
		JustNarrow.InteriorWidthCm = 31.149998;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("A tank just narrower than needed is given as it is (%s)"), *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckFitsStand(JustNarrow, *Snug, Errors) && ContainsText(Errors, TEXT("at least 31.15 cm wide inside")) && ContainsText(Errors, TEXT("the tank is 31.149998 cm wide")));
		Snug->FootprintCm = FVector(32.2, 32.2, 20.0);
		FAquariaTankGeometry JustShallow;
		JustShallow.GlassThicknessCm = 0.4;
		JustShallow.InteriorDepthCm = 34.399998;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("A tank just shallower than needed is given as it is (%s)"), *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckFitsStand(JustShallow, *Snug, Errors) && ContainsText(Errors, TEXT("at least 34.4 cm deep inside")) && ContainsText(Errors, TEXT("the tank is 34.399998 cm deep")));

		// A canister 1.2200005 cm tall needs a 14.2200005 cm stand. A 14.2199995 cm stand is rejected
		// (by 1.8e-15 cm beyond the tolerance) and prints, to the nearest millionth, as 14.22. The
		// message rounds up from 0.4 of the tolerance below the need, so it names 14.23 (which 14.22
		// would also pass) rather than the 14.22 the stand reads as.
		Snug->FootprintCm = FVector(20.0, 20.0, 1.2200005);
		FAquariaTankGeometry Boundary;
		Boundary.StandHeightCm = 14.2199995;
		Errors.Reset();
		double Named = 0.0;
		const bool bRejected = !UAquariaFilterComponent::CheckFitsStand(Boundary, *Snug, Errors) && FindNamedSize(Errors, TEXT("needs a stand at least "), TEXT("cm tall"), Named);
		TestTrue(FString::Printf(TEXT("A rejected stand never reads as the height named (%s)"), *FString::Join(Errors, TEXT(" | "))),
			bRejected && Named == 14.23 && ContainsText(Errors, TEXT("the stand is 14.22 cm")));
		Boundary.StandHeightCm = 14.22;
		Errors.Reset();
		TestTrue(TEXT("14.22 cm, a hundredth under the height named, passes"), UAquariaFilterComponent::CheckFitsStand(Boundary, *Snug, Errors) && Errors.IsEmpty());
	}

	// The check accepts exactly what is drawn inside the cabinet, and each rejection names the size
	// needed: sweep tanks, glass and canisters (square and oblong footprints; the drawn canister is
	// as wide as the narrower side), including the limits (the tallest canister for a stand, the
	// widest for a tank, with 1 and 3 cm glass).
	int32 Accepted = 0;
	int32 Rejected = 0;
	int32 Disagreements = 0;
	int32 WrongMessages = 0;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Candidate = AquariaTest::MakeFilterModel();
	for (const double GlassCm : { 1.0, 3.0 })
	{
		for (const double WidthCm : { 20.0, 60.0, 120.0 })
		{
			for (const double DepthCm : { 20.0, 45.0 })
			{
				for (const double StandCm : { 30.0, 45.0, 80.0 })
				{
					for (const double AcrossCm : { 10.0, 12.5, 12.6, 14.5, 14.6, 20.0, 22.0, 44.0, 44.02, 48.0, 48.02 })
					{
						for (const double TallCm : { 17.0, 32.0, 32.01, 67.0 })
						{
							for (const FVector& Footprint : { FVector(AcrossCm, AcrossCm, TallCm), FVector(AcrossCm, AcrossCm + 7.0, TallCm), FVector(AcrossCm + 7.0, AcrossCm, TallCm) })
							{
								FAquariaTankGeometry Geometry;
								Geometry.InteriorWidthCm = WidthCm;
								Geometry.InteriorDepthCm = DepthCm;
								Geometry.StandHeightCm = StandCm;
								Geometry.GlassThicknessCm = GlassCm;
								Candidate->FootprintCm = Footprint;
								TArray<FString> Found;
								const bool bFits = UAquariaFilterComponent::CheckFitsStand(Geometry, *Candidate, Found);
								const bool bInside = DrawnInside(Geometry, *Candidate);
								(bFits ? Accepted : Rejected) += 1;
								if (bFits != bInside && Disagreements++ == 0)
								{
									AddError(FString::Printf(TEXT("Tank %g x %g cm (glass %g cm) on a %g cm stand, canister %s cm: the check says %s, but it is drawn %s the cabinet."),
										WidthCm, DepthCm, GlassCm, StandCm, *Footprint.ToString(), bFits ? TEXT("it fits") : TEXT("it does not fit"), bInside ? TEXT("inside") : TEXT("outside")));
								}
								// A message for each size that is short, naming the size needed rounded up to
								// 0.01 cm: it passes once set, and the hundredth below it is short by more than
								// the tolerance, so it is the smallest that passes. (A need 0.4 to 1 millionth
								// above a hundredth is named as the next one by design; the sweep's needs are
								// within float error of a hundredth, well clear of that.)
								const double NeededHeight = ShelfCm + TallCm + PumpHeadCm + TopBoardCm;
								const double NeededDepth = AcrossCm - 2.0 * GlassCm + 2.0 * BackPanelCm;
								const double NeededWidth = AcrossCm + CanisterInsetFromRightCm + SidePanelCm - GlassCm;
								auto NamesWhatPasses = [&](const TCHAR* Before, const TCHAR* After, double Needed, bool bShort, double FAquariaTankGeometry::* Field)
								{
									double Named = 0.0;
									if (!FindNamedSize(Found, Before, After, Named))
									{
										return !bShort;
									}
									FAquariaTankGeometry Fixed = Geometry;
									Fixed.*Field = Named;
									TArray<FString> Again;
									UAquariaFilterComponent::CheckFitsStand(Fixed, *Candidate, Again);
									double Unused = 0.0;
									return bShort && IsWholeHundredth(Named) && Named >= Needed - AquariaTankFit::ToleranceCm && Named - 0.01 < Needed - AquariaTankFit::ToleranceCm && !FindNamedSize(Again, Before, After, Unused);
								};
								const bool bMessagesRight = bFits == Found.IsEmpty()
									&& NamesWhatPasses(TEXT("needs a stand at least "), TEXT("cm tall"), NeededHeight, StandCm < NeededHeight - AquariaTankFit::ToleranceCm, &FAquariaTankGeometry::StandHeightCm)
									&& NamesWhatPasses(TEXT("needs a tank at least "), TEXT("cm deep inside"), NeededDepth, DepthCm < NeededDepth - AquariaTankFit::ToleranceCm, &FAquariaTankGeometry::InteriorDepthCm)
									&& NamesWhatPasses(TEXT("needs a tank at least "), TEXT("cm wide inside"), NeededWidth, WidthCm < NeededWidth - AquariaTankFit::ToleranceCm, &FAquariaTankGeometry::InteriorWidthCm);
								if (!bMessagesRight && WrongMessages++ == 0)
								{
									AddError(FString::Printf(TEXT("Tank %g x %g cm (glass %g cm) on a %g cm stand, canister %s cm: the messages [%s] do not name each size needed (stand %g, depth %g, width %g cm)."),
										WidthCm, DepthCm, GlassCm, StandCm, *Footprint.ToString(), *FString::Join(Found, TEXT(" | ")), NeededHeight, NeededDepth, NeededWidth));
								}
							}
						}
					}
				}
			}
		}
	}
	TestEqual(TEXT("The fit check agrees with the drawn cabinet for every tank and canister"), Disagreements, 0);
	TestEqual(TEXT("Every rejection names each size needed (and that size passes), and only rejections have messages"), WrongMessages, 0);
	TestTrue(FString::Printf(TEXT("The sweep has accepted and rejected canisters (%d accepted, %d rejected)"), Accepted, Rejected), Accepted > 0 && Rejected > 0);

	// Filters without a placeholder layout are not checked against the stand.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModel();
	HangOnBack->FilterType = EAquariaFilterType::HangOnBack;
	HangOnBack->FootprintCm = FVector(500.0, 500.0, 500.0);
	Errors.Reset();
	TestTrue(TEXT("A hang-on-back filter is not checked against the stand"), UAquariaFilterComponent::CheckFitsStand(Slice, *HangOnBack, Errors) && Errors.Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterPipesTest, "Aquaria.Content.FilterPipesStayApart", AquariaTest::Flags)

bool FAquariaFilterPipesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const FAquariaTankGeometry Slice;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SliceModel = AquariaTest::MakeFilterModel();
	TArray<FString> Errors;
	TestTrue(TEXT("The slice filter's pipes fit the slice tank"), UAquariaFilterComponent::CheckPipesFit(Slice, *SliceModel, Errors) && Errors.Num() == 0);

	// Closest distance between the surfaces of two drawn parts (negative: they overlap).
	auto Gap = [](const FAquariaFilterPart& A, const FAquariaFilterPart& B)
	{
		FVector OnA;
		FVector OnB;
		FMath::SegmentDistToSegmentSafe(A.Start, A.End, B.Start, B.End, OnA, OnB);
		return FVector::Dist(OnA, OnB) - A.RadiusCm - B.RadiusCm;
	};

	// The pump head takes the intake hose at its centre and the return hose beside it (a hose's
	// width and a 0.5 cm gap away), so canisters narrower than 2 * (3 * 0.8 + 0.5) / 0.75 cm are
	// rejected, with the size named (rounded up to 0.01 cm).
	TestEqual(TEXT("The narrowest canister drawn is 2 * (3 * 0.8 + 0.5) / 0.75 cm across"), UAquariaFilterComponent::GetMinCanisterAcrossCm(), 2.0 * (3.0 * 0.8 + 0.5) / 0.75, 1e-9);
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Tiny = AquariaTest::MakeFilterModel();
		Tiny->FootprintCm = FVector(7.73, 7.73, 10.0);
		Errors.Reset();
		TestTrue(TEXT("A 7.73 cm canister is rejected, naming the 7.74 cm needed"),
			!UAquariaFilterComponent::CheckCanisterSize(*Tiny, Errors) && Errors.Num() == 1 && ContainsText(Errors, TEXT("it needs to be at least 7.74 cm across")));
		Tiny->FootprintCm = FVector(7.74, 7.74, 10.0);
		Errors.Reset();
		TestTrue(TEXT("A 7.74 cm canister is accepted"), UAquariaFilterComponent::CheckCanisterSize(*Tiny, Errors) && Errors.Num() == 0);
		Tiny->FilterType = EAquariaFilterType::HangOnBack;
		Tiny->FootprintCm = FVector(2.0, 2.0, 10.0);
		Errors.Reset();
		TestTrue(TEXT("A hang-on-back filter's size is not checked"), UAquariaFilterComponent::CheckCanisterSize(*Tiny, Errors) && Errors.Num() == 0);
	}

	// Decimal sizes carry floating-point error. Pipes of 0.6 and 3.7 cm need a tank
	// 16 + 0.6 + 0.8 x 3.7 + 0.5 = 20.060000000000002 cm wide: the message names 20.06, which
	// passes. A need between hundredths is named rounded up (20.43333328 as 20.44), and so is one
	// a millionth over a hundredth (20.580001 as 20.59: 20.58 would be rejected). 32.3 - 12.3 is
	// 19.999999999999996: it counts as the 20 cm of water needed.
	{
		struct FPipeCase
		{
			double IntakeCm;
			double OutletCm;
			double Expected;
		};
		for (const FPipeCase& Case : { FPipeCase{ 0.6, 3.7, 20.06 }, FPipeCase{ 0.6, 4.1666666, 20.44 }, FPipeCase{ 0.48, 4.50000125, 20.59 } })
		{
			const TStrongObjectPtr<UAquariaFilterModelDefinition> Decimal = AquariaTest::MakeFilterModel();
			Decimal->IntakePipeRadiusCm = Case.IntakeCm;
			Decimal->OutletPipeRadiusCm = Case.OutletCm;
			FAquariaTankGeometry Narrow;
			Narrow.InteriorWidthCm = 20.0;
			Errors.Reset();
			double Named = 0.0;
			const bool bNamed = !UAquariaFilterComponent::CheckPipesFit(Narrow, *Decimal, Errors) && FindNamedSize(Errors, TEXT("needs a tank at least "), TEXT("cm wide inside"), Named);
			TestTrue(FString::Printf(TEXT("Pipes of %g and %g cm in a 20 cm wide tank name the %g cm needed (%s)"), Case.IntakeCm, Case.OutletCm, Case.Expected, *FString::Join(Errors, TEXT(" | "))),
				bNamed && Named == Case.Expected);
			Narrow.InteriorWidthCm = Named;
			Errors.Reset();
			TestTrue(FString::Printf(TEXT("At the width named for pipes of %g and %g cm, the pipes fit"), Case.IntakeCm, Case.OutletCm), UAquariaFilterComponent::CheckPipesFit(Narrow, *Decimal, Errors) && Errors.IsEmpty());
		}

		// The pipe messages give the current size to the nearest 0.000001 cm too.
		FAquariaTankGeometry JustNarrowForPipes;
		JustNarrowForPipes.InteriorWidthCm = 19.459998;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("A tank just narrower than its pipes need is given as it is (%s)"), *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckPipesFit(JustNarrowForPipes, *SliceModel, Errors) && ContainsText(Errors, TEXT("at least 19.46 cm wide inside")) && ContainsText(Errors, TEXT("the tank is 19.459998 cm wide")));
		FAquariaTankGeometry JustShallowWater;
		JustShallowWater.SubstrateDepthCm = 5.0;
		JustShallowWater.WaterLevelCm = 24.999998;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("Water just shallower than the strainer needs is given as it is (%s)"), *FString::Join(Errors, TEXT(" | "))),
			!UAquariaFilterComponent::CheckPipesFit(JustShallowWater, *SliceModel, Errors) && ContainsText(Errors, TEXT("at least 20 cm of water")) && ContainsText(Errors, TEXT("the tank has 19.999998 cm")));

		FAquariaTankGeometry JustDeepEnough;
		JustDeepEnough.SubstrateDepthCm = 12.3;
		JustDeepEnough.WaterLevelCm = 32.3;
		Errors.Reset();
		TestTrue(TEXT("Exactly 20 cm of water above 12.3 cm of substrate covers the strainer"), UAquariaFilterComponent::CheckPipesFit(JustDeepEnough, *SliceModel, Errors) && Errors.IsEmpty());
		JustDeepEnough.WaterLevelCm = 32.29;
		Errors.Reset();
		TestFalse(TEXT("19.99 cm of water does not"), UAquariaFilterComponent::CheckPipesFit(JustDeepEnough, *SliceModel, Errors));
	}

	// Wherever the checks accept a tank (the canister's size, the pipes, and the canister in the
	// stand), everything is drawn where it belongs:
	// - no part of the intake run (strainer, pipe, hoses) comes within 0.5 cm of a part of the
	//   return run (RunGapCm);
	// - the strainer stands above the substrate and at least 2 cm under the surface, and the return
	//   nozzle is under water and clear of the substrate;
	// - the parts inside the tank stay inside the glass, the hoses over the rim clear the glass,
	//   and the hoses behind the tank clear the back glass and the stand and stay above the floor;
	// - both hoses end inside the pump head.
	// A rejection names what is needed. Sweep tank sizes (including each model's smallest accepted
	// width and just below it), water depths (including too shallow for the strainer, and short
	// tanks where it comes closest to the rim), glass, pipe radii over their whole valid range
	// (0.3..5 cm), canisters from the narrowest accepted (whose return hose just fits the pump
	// head) to large, tank depths and stands.
	constexpr double RunGapCm = 0.5;
	constexpr double StrainerCoverCm = 2.0;
	struct FTankShape
	{
		double HeightCm;
		double SubstrateCm;
		double WaterLevelCm;
	};
	int32 Accepted = 0;
	int32 Rejected = 0;
	int32 Problems = 0;
	double ClosestGap = TNumericLimits<double>::Max();
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	for (const double IntakeRadius : { 0.3, 1.2, 2.0, 3.5, 5.0 })
	{
		for (const double OutletRadius : { 0.3, 1.2, 2.0, 3.5, 5.0 })
		{
			for (const FVector& Footprint : { FVector(7.8, 7.8, 10.0), FVector(8.0, 8.0, 17.0), FVector(20.0, 20.0, 32.0), FVector(44.0, 44.0, 60.0) })
			{
				Model->IntakePipeRadiusCm = IntakeRadius;
				Model->OutletPipeRadiusCm = OutletRadius;
				Model->FootprintCm = Footprint;
				const double MinWidth = UAquariaFilterComponent::GetMinTankWidthForPipesCm(*Model);
				const double MinWaterDepth = UAquariaFilterComponent::GetMinWaterDepthForPipesCm(*Model);
				for (const FTankShape& Shape : { FTankShape{ 50.0, 5.0, 47.0 }, FTankShape{ 22.0, 0.0, 20.0 }, FTankShape{ 30.0, 5.0, 25.0 }, FTankShape{ 25.0, 5.0, 22.0 }, FTankShape{ 60.0, 30.0, 55.0 } })
				{
					for (const double Width : { 20.0, 22.0, 24.0, 30.0, 60.0, 120.0, MinWidth - 0.01, MinWidth })
					{
						for (const double Depth : { 20.0, 45.0 })
						{
							for (const double Stand : { 30.0, 80.0 })
							{
								for (const double Glass : { 1.0, 3.0 })
								{
									FAquariaTankGeometry Geometry;
									Geometry.InteriorWidthCm = Width;
									Geometry.InteriorDepthCm = Depth;
									Geometry.InteriorHeightCm = Shape.HeightCm;
									Geometry.SubstrateDepthCm = Shape.SubstrateCm;
									Geometry.WaterLevelCm = Shape.WaterLevelCm;
									Geometry.StandHeightCm = Stand;
									Geometry.GlassThicknessCm = Glass;
									const double WaterDepth = Shape.WaterLevelCm - Shape.SubstrateCm;
									const FString Case = FString::Printf(TEXT("Tank %g cm wide (pipes need %g), %g deep, %g tall with %g cm of water over %g cm of substrate, glass %g cm, on a %g cm stand; pipe radii %g and %g cm; canister %g cm across"),
										Width, MinWidth, Depth, Shape.HeightCm, WaterDepth, Shape.SubstrateCm, Glass, Stand, IntakeRadius, OutletRadius, Footprint.X);
									auto Problem = [&](const FString& What)
									{
										if (Problems++ < 5)
										{
											AddError(FString::Printf(TEXT("%s: %s"), *Case, *What));
										}
									};
									TArray<FString> Found;
									const bool bPipesFit = UAquariaFilterComponent::CheckPipesFit(Geometry, *Model, Found);
									// A message for each size that is short, naming the size needed rounded up
									// to 0.01 cm: it passes once set, and the hundredth below it is short by more
									// than the tolerance (the needs are within float error of a hundredth, see
									// the stand sweep).
									const bool bWideEnough = Width >= MinWidth - AquariaTankFit::ToleranceCm;
									const bool bDeepEnough = WaterDepth >= MinWaterDepth - AquariaTankFit::ToleranceCm;
									auto NamesWhatPasses = [&](const TCHAR* Before, const TCHAR* After, double Needed, bool bShort, TFunctionRef<void(FAquariaTankGeometry&, double)> Set)
									{
										double Named = 0.0;
										if (!FindNamedSize(Found, Before, After, Named))
										{
											return !bShort;
										}
										FAquariaTankGeometry Fixed = Geometry;
										Set(Fixed, Named);
										TArray<FString> Again;
										UAquariaFilterComponent::CheckPipesFit(Fixed, *Model, Again);
										double Unused = 0.0;
										return bShort && IsWholeHundredth(Named) && Named >= Needed - AquariaTankFit::ToleranceCm && Named - 0.01 < Needed - AquariaTankFit::ToleranceCm && !FindNamedSize(Again, Before, After, Unused);
									};
									const bool bMessagesRight = bPipesFit == (bWideEnough && bDeepEnough) && bPipesFit == Found.IsEmpty()
										&& NamesWhatPasses(TEXT("needs a tank at least "), TEXT("cm wide inside for its intake and return pipes"), MinWidth, !bWideEnough,
											[](FAquariaTankGeometry& Fixed, double Named) { Fixed.InteriorWidthCm = Named; })
										&& NamesWhatPasses(TEXT("needs at least "), TEXT("cm of water above the substrate"), MinWaterDepth, !bDeepEnough,
											[](FAquariaTankGeometry& Fixed, double Named) { Fixed.WaterLevelCm = Fixed.SubstrateDepthCm + Named; });
									if (!bMessagesRight)
									{
										Problem(FString::Printf(TEXT("the check says %s with the messages [%s]."), bPipesFit ? TEXT("it fits") : TEXT("it does not fit"), *FString::Join(Found, TEXT(" | "))));
									}
									TArray<FString> OtherErrors;
									if (!bPipesFit || !UAquariaFilterComponent::CheckCanisterSize(*Model, OtherErrors) || !UAquariaFilterComponent::CheckFitsStand(Geometry, *Model, OtherErrors))
									{
										++Rejected;
										continue;
									}
									++Accepted;
									const FAquariaFilterLayout Layout = UAquariaFilterComponent::ComputeLayout(Geometry, Model.Get());

									// The runs stay apart.
									for (int32 IntakeIndex = 0; IntakeIndex < Layout.Parts.Num(); ++IntakeIndex)
									{
										const FAquariaFilterPart& Intake = Layout.Parts[IntakeIndex];
										if (Intake.Group != EAquariaFilterPartGroup::Intake)
										{
											continue;
										}
										for (int32 ReturnIndex = 0; ReturnIndex < Layout.Parts.Num(); ++ReturnIndex)
										{
											const FAquariaFilterPart& Return = Layout.Parts[ReturnIndex];
											if (Return.Group != EAquariaFilterPartGroup::Return)
											{
												continue;
											}
											const double PartGap = Gap(Intake, Return);
											ClosestGap = FMath::Min(ClosestGap, PartGap);
											if (PartGap < RunGapCm - 1e-6)
											{
												Problem(FString::Printf(TEXT("intake part %d and return part %d are %.3f cm apart."), IntakeIndex, ReturnIndex, PartGap));
											}
										}
									}

									// The pump head (the narrower canister part), the strainer (the intake run's first
									// part) and the nozzle (the return run's first part).
									const FAquariaFilterPart* Head = nullptr;
									const FAquariaFilterPart* Strainer = nullptr;
									const FAquariaFilterPart* Nozzle = nullptr;
									for (const FAquariaFilterPart& Part : Layout.Parts)
									{
										Head = Part.Group == EAquariaFilterPartGroup::Canister && (!Head || Part.RadiusCm < Head->RadiusCm) ? &Part : Head;
										Strainer = Part.Group == EAquariaFilterPartGroup::Intake && !Strainer ? &Part : Strainer;
										Nozzle = Part.Group == EAquariaFilterPartGroup::Return && !Nozzle ? &Part : Nozzle;
									}
									if (!Head || !Strainer || !Nozzle)
									{
										Problem(TEXT("the pump head, strainer or nozzle is missing."));
										continue;
									}
									const double StrainerBottom = FMath::Min(Strainer->Start.Z, Strainer->End.Z);
									const double StrainerTop = FMath::Max(Strainer->Start.Z, Strainer->End.Z);
									if (Strainer->Start.X != Strainer->End.X || Strainer->Start.Y != Strainer->End.Y || Strainer->RadiusCm != IntakeRadius)
									{
										Problem(TEXT("the intake run does not start with an upright strainer of the intake pipe's radius."));
									}
									else if (!(StrainerBottom > Shape.SubstrateCm) || !(StrainerTop <= Shape.WaterLevelCm - StrainerCoverCm + 1e-9))
									{
										Problem(FString::Printf(TEXT("the strainer (Z %g..%g) is not above the substrate and %g cm under the surface."), StrainerBottom, StrainerTop, StrainerCoverCm));
									}
									const double NozzleZ = Nozzle->Start.Z;
									if (Nozzle->Start.Z != Nozzle->End.Z || !(Nozzle->End.X < Nozzle->Start.X))
									{
										Problem(TEXT("the return run does not start with a level nozzle pointing forward."));
									}
									else if (!(NozzleZ - Nozzle->RadiusCm > Shape.SubstrateCm) || !(NozzleZ + Nozzle->RadiusCm < Shape.WaterLevelCm))
									{
										Problem(FString::Printf(TEXT("the nozzle (Z %g, radius %g) is not under water and clear of the substrate."), NozzleZ, Nozzle->RadiusCm));
									}

									// Inside the glass, over the rim, behind the tank, and into the pump head.
									const double HalfDepth = 0.5 * Depth;
									const double HalfWidth = 0.5 * Width;
									const double HeadBottom = FMath::Min(Head->Start.Z, Head->End.Z);
									const double HeadTop = FMath::Max(Head->Start.Z, Head->End.Z);
									int32 HoseEnds = 0;
									for (int32 PartIndex = 0; PartIndex < Layout.Parts.Num(); ++PartIndex)
									{
										const FAquariaFilterPart& Part = Layout.Parts[PartIndex];
										if (Part.Group == EAquariaFilterPartGroup::Canister)
										{
											continue;
										}
										const double R = Part.RadiusCm;
										const double MinX = FMath::Min(Part.Start.X, Part.End.X);
										const double MaxX = FMath::Max(Part.Start.X, Part.End.X);
										const double MinZ = FMath::Min(Part.Start.Z, Part.End.Z);
										const double MaxAbsY = FMath::Max(FMath::Abs(Part.Start.Y), FMath::Abs(Part.End.Y));
										if (MaxX <= HalfDepth)
										{
											if (!(MinX - R >= -HalfDepth - 1e-9 && MaxX + R <= HalfDepth + 1e-9 && MaxAbsY + R <= HalfWidth + 1e-9))
											{
												Problem(FString::Printf(TEXT("part %d (%s to %s, radius %g) pokes through the glass."), PartIndex, *Part.Start.ToString(), *Part.End.ToString(), R));
											}
										}
										else if (MinX > HalfDepth)
										{
											if (!(MinX - R >= HalfDepth + Glass - 1e-9) || !(MinZ - R >= Geometry.GetFloorZ() - 1e-9))
											{
												Problem(FString::Printf(TEXT("part %d (%s to %s, radius %g) behind the tank touches the back glass, the stand or the floor."), PartIndex, *Part.Start.ToString(), *Part.End.ToString(), R));
											}
										}
										else if (MinZ > 0.0)
										{
											if (!(MinZ - R > Shape.HeightCm))
											{
												Problem(FString::Printf(TEXT("part %d (%s to %s, radius %g) over the rim touches the glass."), PartIndex, *Part.Start.ToString(), *Part.End.ToString(), R));
											}
										}
										else
										{
											// A hose from behind the tank into the cabinet: it must end inside the pump head.
											++HoseEnds;
											const FVector& HoseEnd = Part.Start.X < Part.End.X ? Part.Start : Part.End;
											const bool bInHead = FMath::Abs(HoseEnd.Y - Head->Start.Y) + R <= Head->RadiusCm + 1e-6 && FMath::Abs(HoseEnd.X - Head->Start.X) <= 1e-9
												&& HoseEnd.Z - R >= HeadBottom - 1e-6 && HoseEnd.Z + R <= HeadTop + 1e-6;
											if (!bInHead)
											{
												Problem(FString::Printf(TEXT("part %d ends at %s (radius %g), not inside the pump head (centre Y %g, radius %g, Z %g..%g)."),
													PartIndex, *HoseEnd.ToString(), R, Head->Start.Y, Head->RadiusCm, HeadBottom, HeadTop));
											}
										}
									}
									if (HoseEnds != 2)
									{
										Problem(FString::Printf(TEXT("%d hoses run into the cabinet (2 expected)."), HoseEnds));
									}
								}
							}
						}
					}
				}
			}
		}
	}
	TestEqual(TEXT("Every accepted tank draws the filter where it belongs, and every rejection says what is needed"), Problems, 0);
	TestTrue(FString::Printf(TEXT("The sweep accepts and rejects tanks (%d accepted, %d rejected; closest runs %.3f cm apart)"), Accepted, Rejected, ClosestGap),
		Accepted > 0 && Rejected > 0);
	AddInfo(FString::Printf(TEXT("Pipe sweep: %d tanks accepted, %d rejected; the closest intake and return parts are %.3f cm apart (at least %g cm required)"), Accepted, Rejected, ClosestGap, RunGapCm));
	TestTrue(TEXT("The strainer needs 20 cm of water (6 above the substrate, 12 long, 2 under the surface)"), FMath::IsNearlyEqual(UAquariaFilterComponent::GetMinWaterDepthForPipesCm(*SliceModel), 20.0));

	// Filters without a placeholder layout draw no pipes, so any width is accepted.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModel();
	HangOnBack->FilterType = EAquariaFilterType::HangOnBack;
	HangOnBack->IntakePipeRadiusCm = 5.0;
	FAquariaTankGeometry Narrow;
	Narrow.InteriorWidthCm = 20.0;
	Errors.Reset();
	TestTrue(TEXT("A hang-on-back filter's pipes are not checked"), UAquariaFilterComponent::CheckPipesFit(Narrow, *HangOnBack, Errors) && Errors.Num() == 0);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Imported content and the startup map

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedContentTest, "Aquaria.Content.ImportedAssetsMatchJson", AquariaTest::Flags)

bool FAquariaImportedContentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TSharedPtr<FJsonObject> SpeciesFile = LoadDataFile(*this, TEXT("species.json"));
	const TSharedPtr<FJsonObject> MediaFile = LoadDataFile(*this, TEXT("filter_media.json"));
	const TSharedPtr<FJsonObject> FilterFile = LoadDataFile(*this, TEXT("filter_models.json"));
	const TSharedPtr<FJsonObject> ScapeFile = LoadDataFile(*this, TEXT("scape_items.json"));
	if (!SpeciesFile || !MediaFile || !FilterFile || !ScapeFile)
	{
		return false;
	}

	TSet<FString> ExpectedMediaAssets;
	TArray<const UAquariaFilterMediaDefinition*> ExpectedCatalogMedia;
	TMap<FString, TSharedPtr<FJsonObject>> MediaJsonById;
	for (const TSharedPtr<FJsonValue>& Value : MediaFile->GetArrayField(TEXT("media")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedMediaAssets.Add(AssetName);
		MediaJsonById.Add(Id, Value->AsObject());

		const UAquariaFilterMediaDefinition* Medium = LoadContent<UAquariaFilterMediaDefinition>(MediaFolder, AssetName);
		ExpectedCatalogMedia.Add(Medium);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, MediaFolder, *AssetName), Medium))
		{
			continue;
		}
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches filter_media.json"), *Id, Field), bSame);
		};
		Same(TEXT("display_name"), Medium->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Medium->DataStatus));
		Same(TEXT("description"), Medium->Description.ToString() == Json.GetStringField(TEXT("description")));
		Same(TEXT("care_notes"), Medium->CareNotes.ToString() == Json.GetStringField(TEXT("care_notes")));
		Same(TEXT("id, process, efficiencies, capacities and chemical target"), SameMedium(Json, Medium->Spec));
		Same(TEXT("price_coins"), Medium->PriceCoins == Json.GetIntegerField(TEXT("price_coins")));
		Same(TEXT("unlock"), SameUnlock(Json, Medium->Unlock));

		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Medium->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
	}
	const FString MediaCatalogName = MediaFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedMediaAssets.Add(MediaCatalogName);
	if (const UAquariaFilterMediaCatalog* Catalog = LoadContent<UAquariaFilterMediaCatalog>(MediaFolder, MediaCatalogName); TestNotNull(TEXT("The media catalog is imported"), Catalog))
	{
		bool bSameMedia = Catalog->Media.Num() == ExpectedCatalogMedia.Num();
		for (int32 Index = 0; bSameMedia && Index < ExpectedCatalogMedia.Num(); ++Index)
		{
			bSameMedia = Catalog->Media[Index] == ExpectedCatalogMedia[Index];
		}
		TestTrue(TEXT("The media catalog lists every medium of filter_media.json, in order"), bSameMedia);
		TArray<FString> Errors;
		TestTrue(TEXT("The media catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Media catalog: %s"), *Error));
		}
		TestTrue(TEXT("The media catalog offers two chemical media (carbon and zeolite) and two mechanical ones (sponge and floss)"),
			Catalog->GetMediaFor(EAquariaFilterProcess::Chemical).Num() == 2 && Catalog->GetMediaFor(EAquariaFilterProcess::Mechanical).Num() == 2);
	}

	TSet<FString> ExpectedSpeciesAssets;
	TArray<const UAquariaSpeciesDefinition*> ExpectedCatalogSpecies;
	TSet<FName> SpeciesIds;
	for (const TSharedPtr<FJsonValue>& Value : SpeciesFile->GetArrayField(TEXT("species")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedSpeciesAssets.Add(AssetName);
		TestFalse(FString::Printf(TEXT("%s: species ids are unique"), *Id), SpeciesIds.Contains(FName(*Id)));
		SpeciesIds.Add(FName(*Id));

		const UAquariaSpeciesDefinition* Species = LoadContent<UAquariaSpeciesDefinition>(SpeciesFolder, AssetName);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, SpeciesFolder, *AssetName), Species))
		{
			continue;
		}
		const FJsonObject& Movement = *Json.GetObjectField(TEXT("movement"));
		const FJsonObject& Animation = *Json.GetObjectField(TEXT("animation"));
		const FJsonObject& Visual = *Json.GetObjectField(TEXT("visual"));
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches species.json"), *Id, Field), bSame);
		};
		Same(TEXT("id"), Species->SpeciesId == FName(*Id));
		Same(TEXT("common_name"), Species->CommonName.ToString() == Json.GetStringField(TEXT("common_name")));
		Same(TEXT("scientific_name"), Species->ScientificName.ToString() == Json.GetStringField(TEXT("scientific_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Species->DataStatus));
		Same(TEXT("source_notes"), Species->SourceNotes.ToString() == Json.GetStringField(TEXT("source_notes")));
		Same(TEXT("water_type"), SameEnum(Json.GetStringField(TEXT("water_type")), Species->WaterType));
		Same(TEXT("adult_length_cm"), Species->AdultLengthCm == Json.GetNumberField(TEXT("adult_length_cm")));
		Same(TEXT("adult_body_mass_g"), Species->Sim.AdultBodyMassG == Json.GetNumberField(TEXT("adult_body_mass_g")));
		Same(TEXT("temperature_c"), SameRange(*Json.GetObjectField(TEXT("temperature_c")), Species->Sim.TemperatureC));
		Same(TEXT("ph"), SameRange(*Json.GetObjectField(TEXT("ph")), Species->Sim.Ph));
		Same(TEXT("diet"), SameEnum(Json.GetStringField(TEXT("diet")), Species->Diet));
		Same(TEXT("temperament"), SameEnum(Json.GetStringField(TEXT("temperament")), Species->Temperament));
		Same(TEXT("social_group_minimum"), Species->SocialGroupMinimum == Json.GetIntegerField(TEXT("social_group_minimum")));
		Same(TEXT("care_difficulty"), SameEnum(Json.GetStringField(TEXT("care_difficulty")), Species->CareDifficulty));
		Same(TEXT("habitat"), Species->Habitat.ToString() == Json.GetStringField(TEXT("habitat")));
		Same(TEXT("care_notes"), Species->CareNotes.ToString() == Json.GetStringField(TEXT("care_notes")));
		Same(TEXT("unlock"), SameUnlock(Json, Species->Unlock));
		Same(TEXT("price_coins"), Species->PriceCoins == Json.GetIntegerField(TEXT("price_coins")));
		Same(TEXT("movement.cruise_speed_cm_per_s"), Species->CruiseSpeedCmPerSec == Movement.GetNumberField(TEXT("cruise_speed_cm_per_s")));
		Same(TEXT("movement.max_speed_cm_per_s"), Species->MaxSpeedCmPerSec == Movement.GetNumberField(TEXT("max_speed_cm_per_s")));
		Same(TEXT("movement.turn_rate_deg_per_s"), Species->TurnRateDegPerSec == Movement.GetNumberField(TEXT("turn_rate_deg_per_s")));
		Same(TEXT("movement.schooling_weight"), Species->SchoolingWeight == Movement.GetNumberField(TEXT("schooling_weight")));
		Same(TEXT("movement.swim_height_min_fraction"), Species->SwimHeightMinFraction == Movement.GetNumberField(TEXT("swim_height_min_fraction")));
		Same(TEXT("movement.swim_height_max_fraction"), Species->SwimHeightMaxFraction == Movement.GetNumberField(TEXT("swim_height_max_fraction")));
		Same(TEXT("movement.wander_radius_cm"), Species->WanderRadiusCm == Movement.GetNumberField(TEXT("wander_radius_cm")));
		Same(TEXT("movement.hover_tendency"), Species->HoverTendency == Movement.GetNumberField(TEXT("hover_tendency")));
		Same(TEXT("movement.feeds_from_substrate"), Species->bFeedsFromSubstrate == Movement.GetBoolField(TEXT("feeds_from_substrate")));
		Same(TEXT("animation.tail_beat_hz"), Species->TailBeatHz == Animation.GetNumberField(TEXT("tail_beat_hz")));
		Same(TEXT("animation.tail_swing_deg"), Species->TailSwingDeg == Animation.GetNumberField(TEXT("tail_swing_deg")));
		Same(TEXT("visual.body_color"), SameColor(Visual.GetArrayField(TEXT("body_color")), Species->BodyColor));
		Same(TEXT("visual.fin_color"), SameColor(Visual.GetArrayField(TEXT("fin_color")), Species->FinColor));
		Same(TEXT("visual.body_height_ratio"), Species->BodyHeightRatio == Visual.GetNumberField(TEXT("body_height_ratio")));
		Same(TEXT("visual.body_width_ratio"), Species->BodyWidthRatio == Visual.GetNumberField(TEXT("body_width_ratio")));
		// The art mesh (M39), by name in the fish art folder; null: the placeholder.
		FString MeshName;
		Same(TEXT("visual.mesh"), Visual.TryGetStringField(TEXT("mesh"), MeshName)
			? Species->Mesh.ToSoftObjectPath() == FSoftObjectPath(FString::Printf(TEXT("/Game/Aquaria/Art/Fish/%s.%s"), *MeshName, *MeshName))
			: Species->Mesh.IsNull());

		TArray<FString> Errors;
		TArray<FString> Warnings;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Species->Validate(Errors, Warnings));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
		for (const FString& Warning : Warnings)
		{
			AddError(FString::Printf(TEXT("%s has a warning: %s"), *Id, *Warning));
		}
		ExpectedCatalogSpecies.Add(Species);
	}
	// The species catalog (M20): every species, in the file's order.
	const FString SpeciesCatalogName = SpeciesFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedSpeciesAssets.Add(SpeciesCatalogName);
	if (const UAquariaSpeciesCatalog* Catalog = LoadContent<UAquariaSpeciesCatalog>(SpeciesFolder, SpeciesCatalogName); TestNotNull(TEXT("The species catalog is imported (M20)"), Catalog))
	{
		TestTrue(TEXT("The species catalog lists every species of species.json, in order"), Catalog->GetSpecies() == ExpectedCatalogSpecies && Catalog->Species.Num() == ExpectedCatalogSpecies.Num());
		TArray<FString> Errors;
		TestTrue(TEXT("The species catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Species catalog: %s"), *Error));
		}
		const FAquariaProgressionState NewGame;
		int32 Locked = 0;
		for (const UAquariaSpeciesDefinition* Species : Catalog->GetSpecies())
		{
			Locked += AquariaUnlocks::IsUnlocked(Species->Unlock, NewGame) ? 0 : 1;
		}
		TestTrue(TEXT("...with species to unlock and species offered from the start"), Locked > 0 && Locked < Catalog->Species.Num());
	}

	TSet<FString> ExpectedFilterAssets;
	for (const TSharedPtr<FJsonValue>& Value : FilterFile->GetArrayField(TEXT("filters")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedFilterAssets.Add(AssetName);

		const UAquariaFilterModelDefinition* Model = LoadContent<UAquariaFilterModelDefinition>(FilterFolder, AssetName);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, FilterFolder, *AssetName), Model))
		{
			continue;
		}
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches filter_models.json"), *Id, Field), bSame);
		};
		const FAquariaFilterModelSpec& Spec = Model->Spec;
		Same(TEXT("id"), Spec.ModelId == FName(*Id));
		Same(TEXT("display_name"), Model->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Model->DataStatus));
		Same(TEXT("source_notes"), Model->SourceNotes.ToString() == Json.GetStringField(TEXT("source_notes")));
		Same(TEXT("type"), SameEnum(Json.GetStringField(TEXT("type")), Model->FilterType));
		Same(TEXT("nominal_flow_lph"), Spec.NominalFlowLph == Json.GetNumberField(TEXT("nominal_flow_lph")));
		Same(TEXT("power_w"), Spec.PowerW == Json.GetNumberField(TEXT("power_w")));
		Same(TEXT("rated_tank_volume_l"), Spec.RatedTankVolumeL == Json.GetNumberField(TEXT("rated_tank_volume_l")));
		Same(TEXT("media_resistance_factor"), Spec.MediaResistanceFactor == Json.GetNumberField(TEXT("media_resistance_factor")));
		Same(TEXT("surface_agitation"), Spec.SurfaceAgitation == Json.GetNumberField(TEXT("surface_agitation")));
		Same(TEXT("air_lift_water_per_air"), Spec.AirLiftWaterPerAir == Json.GetNumberField(TEXT("air_lift_water_per_air")));
		Same(TEXT("pump_life_hours"), Spec.PumpLifeHours == Json.GetNumberField(TEXT("pump_life_hours")));
		Same(TEXT("price_coins and service_coins"), Model->PriceCoins == Json.GetIntegerField(TEXT("price_coins")) && Model->ServiceCoins == Json.GetIntegerField(TEXT("service_coins")));
		Same(TEXT("unlock"), SameUnlock(Json, Model->Unlock));

		const TArray<TSharedPtr<FJsonValue>>& Slots = Json.GetArrayField(TEXT("media_slots"));
		if (TestEqual(FString::Printf(TEXT("%s: number of media slots"), *Id), Spec.MediaSlots.Num(), Slots.Num()))
		{
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				// Each slot is a copy of the filter_media.json medium it names.
				const TSharedPtr<FJsonObject>* MediumJson = MediaJsonById.Find(Slots[Index]->AsString());
				Same(TEXT("media_slots (copies of the named media)"), MediumJson && SameMedium(**MediumJson, Spec.MediaSlots[Index]));
			}
		}
		const FJsonObject& Footprint = *Json.GetObjectField(TEXT("footprint_cm"));
		Same(TEXT("footprint_cm"), Model->FootprintCm == FVector(Footprint.GetNumberField(TEXT("depth")), Footprint.GetNumberField(TEXT("width")), Footprint.GetNumberField(TEXT("height"))));
		Same(TEXT("intake_pipe_radius_cm"), Model->IntakePipeRadiusCm == Json.GetNumberField(TEXT("intake_pipe_radius_cm")));
		Same(TEXT("outlet_pipe_radius_cm"), Model->OutletPipeRadiusCm == Json.GetNumberField(TEXT("outlet_pipe_radius_cm")));
		Same(TEXT("body_color"), SameColor(Json.GetArrayField(TEXT("body_color")), Model->BodyColor));
		Same(TEXT("maintenance_notes"), Model->MaintenanceNotes.ToString() == Json.GetStringField(TEXT("maintenance_notes")));

		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Model->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
	}

	TSet<FString> ExpectedScapeAssets;
	TArray<const UAquariaScapeItemDefinition*> ExpectedCatalogItems;
	for (const TSharedPtr<FJsonValue>& Value : ScapeFile->GetArrayField(TEXT("items")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedScapeAssets.Add(AssetName);

		const UAquariaScapeItemDefinition* Item = LoadContent<UAquariaScapeItemDefinition>(ScapeFolder, AssetName);
		ExpectedCatalogItems.Add(Item);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, ScapeFolder, *AssetName), Item))
		{
			continue;
		}
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches scape_items.json"), *Id, Field), bSame);
		};
		const FJsonObject& Size = *Json.GetObjectField(TEXT("base_size_cm"));
		Same(TEXT("id"), Item->ItemId == FName(*Id));
		Same(TEXT("display_name"), Item->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Item->DataStatus));
		Same(TEXT("description"), Item->Description.ToString() == Json.GetStringField(TEXT("description")));
		Same(TEXT("category"), SameEnum(Json.GetStringField(TEXT("category")), Item->Category));
		Same(TEXT("plant_zone"), SameEnum(Json.GetStringField(TEXT("plant_zone")), Item->PlantZone));
		Same(TEXT("shape"), SameEnum(Json.GetStringField(TEXT("shape")), Item->Shape));
		Same(TEXT("base_size_cm"), Item->BaseSizeCm == FVector(Size.GetNumberField(TEXT("depth")), Size.GetNumberField(TEXT("width")), Size.GetNumberField(TEXT("height"))));
		Same(TEXT("min_scale"), Item->MinScale == Json.GetNumberField(TEXT("min_scale")));
		Same(TEXT("max_scale"), Item->MaxScale == Json.GetNumberField(TEXT("max_scale")));
		Same(TEXT("sink_fraction"), Item->SinkFraction == Json.GetNumberField(TEXT("sink_fraction")));
		Same(TEXT("tannin_mg"), Item->TanninMg == Json.GetNumberField(TEXT("tannin_mg")));
		Same(TEXT("tannin_release_per_day"), Item->TanninReleasePerDay == Json.GetNumberField(TEXT("tannin_release_per_day")));
		Same(TEXT("color"), SameColor(Json.GetArrayField(TEXT("color")), Item->Color));
		Same(TEXT("unlock"), SameUnlock(Json, Item->Unlock));
		// The art meshes (M37), by name, in order: the order picks each placed item's variant.
		const TArray<TSharedPtr<FJsonValue>>& Meshes = Json.GetArrayField(TEXT("meshes"));
		bool bSameMeshes = Meshes.Num() == Item->Meshes.Num();
		for (int32 Index = 0; bSameMeshes && Index < Meshes.Num(); ++Index)
		{
			const FString Name = Meshes[Index]->AsString();
			bSameMeshes = Item->Meshes[Index].ToSoftObjectPath() == FSoftObjectPath(FString::Printf(TEXT("/Game/Aquaria/Art/Scape/%s.%s"), *Name, *Name));
		}
		Same(TEXT("meshes"), bSameMeshes);

		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Item->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
	}
	const FString CatalogName = ScapeFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedScapeAssets.Add(CatalogName);
	if (const UAquariaScapeCatalog* Catalog = LoadContent<UAquariaScapeCatalog>(ScapeFolder, CatalogName); TestNotNull(TEXT("The aquascape catalog is imported"), Catalog))
	{
		bool bSameItems = Catalog->Items.Num() == ExpectedCatalogItems.Num();
		for (int32 Index = 0; bSameItems && Index < ExpectedCatalogItems.Num(); ++Index)
		{
			bSameItems = Catalog->Items[Index] == ExpectedCatalogItems[Index];
		}
		TestTrue(TEXT("The catalog lists every item of scape_items.json, in order"), bSameItems);
		TArray<FString> Errors;
		TestTrue(TEXT("The catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Catalog: %s"), *Error));
		}
	}

	// No orphans: an asset nobody imports would keep stale values in the game.
	for (const FString& AssetName : AssetNamesOnDisk(ScapeFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from scape_items.json"), ScapeFolder, *AssetName), ExpectedScapeAssets.Contains(AssetName));
	}
	for (const FString& AssetName : AssetNamesOnDisk(SpeciesFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from species.json"), SpeciesFolder, *AssetName), ExpectedSpeciesAssets.Contains(AssetName));
	}
	for (const FString& AssetName : AssetNamesOnDisk(FilterFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from filter_models.json"), FilterFolder, *AssetName), ExpectedFilterAssets.Contains(AssetName));
	}
	for (const FString& AssetName : AssetNamesOnDisk(MediaFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from filter_media.json"), MediaFolder, *AssetName), ExpectedMediaAssets.Contains(AssetName));
	}
	TestEqual(TEXT("The slice has six species and their catalog (M20)"), ExpectedSpeciesAssets.Num(), 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedEquipmentTest, "Aquaria.Content.ImportedEquipmentMatchesJson", AquariaTest::Flags)

bool FAquariaImportedEquipmentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TSharedPtr<FJsonObject> EquipmentFile = LoadDataFile(*this, TEXT("equipment.json"));
	if (!EquipmentFile)
	{
		return false;
	}
	TSet<FString> ExpectedAssets;
	TArray<const UAquariaEquipmentDefinition*> ExpectedCatalog;
	for (const TSharedPtr<FJsonValue>& Value : EquipmentFile->GetArrayField(TEXT("equipment")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		const FString Kind = Json.GetStringField(TEXT("kind"));
		ExpectedAssets.Add(AssetName);
		TestTrue(FString::Printf(TEXT("%s: the kind is heater, light, air_pump or feeder (is %s)"), *Id, *Kind),
			Kind == TEXT("heater") || Kind == TEXT("light") || Kind == TEXT("air_pump") || Kind == TEXT("feeder"));

		const UAquariaEquipmentDefinition* Definition = Kind == TEXT("heater") ? static_cast<const UAquariaEquipmentDefinition*>(LoadContent<UAquariaHeaterDefinition>(EquipmentFolder, AssetName))
			: Kind == TEXT("light") ? static_cast<const UAquariaEquipmentDefinition*>(LoadContent<UAquariaLightDefinition>(EquipmentFolder, AssetName))
			: Kind == TEXT("feeder") ? static_cast<const UAquariaEquipmentDefinition*>(LoadContent<UAquariaFeederDefinition>(EquipmentFolder, AssetName))
			: static_cast<const UAquariaEquipmentDefinition*>(LoadContent<UAquariaAirPumpDefinition>(EquipmentFolder, AssetName));
		ExpectedCatalog.Add(Definition);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported as a %s (%s/%s)"), *Id, *Kind, EquipmentFolder, *AssetName), Definition))
		{
			continue;
		}
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches equipment.json"), *Id, Field), bSame);
		};
		auto SameColor = [](const TArray<TSharedPtr<FJsonValue>>& Color, const FLinearColor& Value)
		{
			return Color.Num() == 3 && Value.Equals(FLinearColor(Color[0]->AsNumber(), Color[1]->AsNumber(), Color[2]->AsNumber()), 1e-6f);
		};
		Same(TEXT("id"), Definition->GetEquipmentId() == FName(*Id));
		Same(TEXT("display_name"), Definition->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Definition->DataStatus));
		Same(TEXT("description"), Definition->Description.ToString() == Json.GetStringField(TEXT("description")));
		Same(TEXT("care_notes"), Definition->CareNotes.ToString() == Json.GetStringField(TEXT("care_notes")));
		Same(TEXT("tank volumes"), Definition->MinTankVolumeL == Json.GetNumberField(TEXT("min_tank_volume_l")) && Definition->MaxTankVolumeL == Json.GetNumberField(TEXT("max_tank_volume_l")));
		Same(TEXT("price_coins and service_coins"), Definition->PriceCoins == Json.GetIntegerField(TEXT("price_coins")) && Definition->ServiceCoins == Json.GetIntegerField(TEXT("service_coins")));
		Same(TEXT("unlock"), SameUnlock(Json, Definition->Unlock));
		const TArray<TSharedPtr<FJsonValue>>& Color = Json.GetArrayField(TEXT("body_color"));
		const FJsonObject& Values = *Json.GetObjectField(Kind);
		if (const UAquariaHeaterDefinition* Heater = Cast<UAquariaHeaterDefinition>(Definition))
		{
			Same(TEXT("body_color"), SameColor(Color, Heater->BodyColor));
			Same(TEXT("power, dial, band and default setpoint"), Heater->Spec.PowerW == Values.GetNumberField(TEXT("power_w"))
				&& Heater->Spec.MinSetpointC == Values.GetNumberField(TEXT("min_setpoint_c")) && Heater->Spec.MaxSetpointC == Values.GetNumberField(TEXT("max_setpoint_c"))
				&& Heater->Spec.ThermostatBandC == Values.GetNumberField(TEXT("thermostat_band_c")) && Heater->DefaultSetpointC == Values.GetNumberField(TEXT("default_setpoint_c")));
			Same(TEXT("life_hours"), Heater->Spec.LifeHours == Values.GetNumberField(TEXT("life_hours")));
			Same(TEXT("size"), Heater->LengthCm == Values.GetNumberField(TEXT("length_cm")) && Heater->DiameterCm == Values.GetNumberField(TEXT("diameter_cm")));
		}
		else if (const UAquariaLightDefinition* Light = Cast<UAquariaLightDefinition>(Definition))
		{
			Same(TEXT("body_color"), SameColor(Color, Light->BodyColor));
			Same(TEXT("power, intensity and timer"), Light->Spec.PowerW == Values.GetNumberField(TEXT("power_w")) && Light->Spec.Intensity == Values.GetNumberField(TEXT("intensity"))
				&& Light->DefaultOnHour == Values.GetNumberField(TEXT("default_on_hour")) && Light->DefaultOffHour == Values.GetNumberField(TEXT("default_off_hour")));
			Same(TEXT("length and light colour"), Light->LengthCm == Values.GetNumberField(TEXT("length_cm")) && SameColor(Values.GetArrayField(TEXT("light_color")), Light->LightColor));
		}
		else if (const UAquariaAirPumpDefinition* Pump = Cast<UAquariaAirPumpDefinition>(Definition))
		{
			Same(TEXT("body_color"), SameColor(Color, Pump->BodyColor));
			Same(TEXT("power, airflow and stone"), Pump->Spec.PowerW == Values.GetNumberField(TEXT("power_w")) && Pump->Spec.AirflowLph == Values.GetNumberField(TEXT("airflow_lph"))
				&& Pump->StoneLengthCm == Values.GetNumberField(TEXT("stone_length_cm")));
			Same(TEXT("default_mode"), SameEnum(Values.GetStringField(TEXT("default_mode")), Pump->DefaultMode));
			Same(TEXT("life_hours"), Pump->Spec.LifeHours == Values.GetNumberField(TEXT("life_hours")));
		}
		else if (const UAquariaFeederDefinition* Feeder = Cast<UAquariaFeederDefinition>(Definition))
		{
			Same(TEXT("body_color"), SameColor(Color, Feeder->BodyColor));
			Same(TEXT("hopper, portions and feedings a day"), Feeder->Spec.HopperCapacityMg == Values.GetNumberField(TEXT("hopper_capacity_mg"))
				&& Feeder->Spec.MinPortionMg == Values.GetNumberField(TEXT("min_portion_mg")) && Feeder->Spec.MaxPortionMg == Values.GetNumberField(TEXT("max_portion_mg"))
				&& Feeder->Spec.MaxFeedingsPerDay == Values.GetIntegerField(TEXT("max_feedings_per_day")));
			Same(TEXT("life_feedings"), Feeder->Spec.LifeFeedings == Values.GetIntegerField(TEXT("life_feedings")));
			TArray<double> Hours;
			for (const TSharedPtr<FJsonValue>& Hour : Values.GetArrayField(TEXT("default_feeding_hours")))
			{
				Hours.Add(Hour->AsNumber());
			}
			Same(TEXT("default schedule and portion"), Feeder->DefaultFeedingHours == Hours && Feeder->DefaultPortionMg == Values.GetNumberField(TEXT("default_portion_mg")));
			Same(TEXT("drum"), Feeder->DrumDiameterCm == Values.GetNumberField(TEXT("drum_diameter_cm")) && Feeder->DrumLengthCm == Values.GetNumberField(TEXT("drum_length_cm")));
		}

		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Definition->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
	}
	const FString CatalogName = EquipmentFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedAssets.Add(CatalogName);
	if (const UAquariaEquipmentCatalog* Catalog = LoadContent<UAquariaEquipmentCatalog>(EquipmentFolder, CatalogName); TestNotNull(TEXT("The equipment catalog is imported"), Catalog))
	{
		bool bSame = Catalog->Equipment.Num() == ExpectedCatalog.Num();
		for (int32 Index = 0; bSame && Index < ExpectedCatalog.Num(); ++Index)
		{
			bSame = Catalog->Equipment[Index] == ExpectedCatalog[Index];
		}
		TestTrue(TEXT("The equipment catalog lists everything in equipment.json, in order"), bSame);
		TArray<FString> Errors;
		TestTrue(TEXT("The equipment catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Equipment catalog: %s"), *Error));
		}
		const FJsonObject& Supplies = *EquipmentFile->GetObjectField(TEXT("supplies"));
		TestTrue(TEXT("The supplies' prices match equipment.json"), Catalog->FoodCoinsPerGram == Supplies.GetNumberField(TEXT("food_coins_per_g"))
			&& Catalog->BufferDoseCoins == Supplies.GetIntegerField(TEXT("buffer_dose_coins")));
		TestTrue(TEXT("...and are priced (M18)"), Catalog->FoodCoinsPerGram > 0.0 && Catalog->BufferDoseCoins > 0);
		TestEqual(TEXT("The slice offers four heaters"), Catalog->GetHeaters().Num(), 4);
		TestEqual(TEXT("...five lights"), Catalog->GetLights().Num(), 5);
		TestEqual(TEXT("...two air pumps"), Catalog->GetAirPumps().Num(), 2);
		TestEqual(TEXT("...two feeders"), Catalog->GetFeeders().Num(), 2);

		// Its filters (M14) are filter_models.json's, in order: one of each type.
		if (const TSharedPtr<FJsonObject> FilterFile = LoadDataFile(*this, TEXT("filter_models.json")))
		{
			TArray<const UAquariaFilterModelDefinition*> ExpectedFilters;
			for (const TSharedPtr<FJsonValue>& Value : FilterFile->GetArrayField(TEXT("filters")))
			{
				ExpectedFilters.Add(LoadContent<UAquariaFilterModelDefinition>(FilterFolder, Value->AsObject()->GetStringField(TEXT("asset_name"))));
			}
			TestTrue(TEXT("The equipment catalog offers every filter in filter_models.json, in order"), Catalog->GetFilters() == ExpectedFilters);
			TSet<EAquariaFilterType> Types;
			for (const UAquariaFilterModelDefinition* Filter : Catalog->GetFilters())
			{
				Types.Add(Filter ? Filter->FilterType : EAquariaFilterType::Canister);
			}
			TestEqual(TEXT("...and four filters, one of each type"), Types.Num(), 4);
		}
	}
	for (const FString& AssetName : AssetNamesOnDisk(EquipmentFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from equipment.json"), EquipmentFolder, *AssetName), ExpectedAssets.Contains(AssetName));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedTankFormatsTest, "Aquaria.Content.ImportedTankFormatsMatchJson", AquariaTest::Flags)

bool FAquariaImportedTankFormatsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TSharedPtr<FJsonObject> FormatsFile = LoadDataFile(*this, TEXT("tank_formats.json"));
	const TSharedPtr<FJsonObject> FilterFile = LoadDataFile(*this, TEXT("filter_models.json"));
	if (!FormatsFile || !FilterFile)
	{
		return false;
	}
	TMap<FString, FString> FilterAssetById;
	for (const TSharedPtr<FJsonValue>& Value : FilterFile->GetArrayField(TEXT("filters")))
	{
		FilterAssetById.Add(Value->AsObject()->GetStringField(TEXT("id")), Value->AsObject()->GetStringField(TEXT("asset_name")));
	}
	TSet<FString> ExpectedAssets;
	TArray<const UAquariaTankFormatDefinition*> ExpectedCatalog;
	double LastVolumeL = 0.0;
	for (const TSharedPtr<FJsonValue>& Value : FormatsFile->GetArrayField(TEXT("formats")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedAssets.Add(AssetName);
		const UAquariaTankFormatDefinition* Format = LoadContent<UAquariaTankFormatDefinition>(TanksFolder, AssetName);
		ExpectedCatalog.Add(Format);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, TanksFolder, *AssetName), Format))
		{
			continue;
		}
		auto Same = [this, &Id](const TCHAR* Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches tank_formats.json"), *Id, Field), bSame);
		};
		Same(TEXT("id"), Format->FormatId == FName(*Id));
		Same(TEXT("display_name"), Format->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Format->DataStatus));
		Same(TEXT("description"), Format->Description.ToString() == Json.GetStringField(TEXT("description")));
		Same(TEXT("care_notes"), Format->CareNotes.ToString() == Json.GetStringField(TEXT("care_notes")));
		Same(TEXT("geometry"), SameGeometry(*Json.GetObjectField(TEXT("geometry")), Format->Geometry));
		const FString* FilterAsset = FilterAssetById.Find(Json.GetStringField(TEXT("starter_filter")));
		Same(TEXT("starter_filter"), FilterAsset && Format->StarterFilter && Format->StarterFilter.Get() == LoadContent<UAquariaFilterModelDefinition>(FilterFolder, *FilterAsset));
		Same(TEXT("price_coins"), Format->PriceCoins == Json.GetIntegerField(TEXT("price_coins")));
		Same(TEXT("unlock"), SameUnlock(Json, Format->Unlock));
		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Format->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
		// The Tanks panel lists them smallest first, and the slice sells every one for coins.
		TestTrue(FString::Printf(TEXT("%s holds more water than the format before it (%.1f L)"), *Id, Format->GetWaterVolumeL()), Format->GetWaterVolumeL() > LastVolumeL);
		LastVolumeL = Format->GetWaterVolumeL();
		TestTrue(FString::Printf(TEXT("%s has a price"), *Id), Format->PriceCoins > 0);
	}
	TestTrue(TEXT("The first format is offered from the start, so a new game can buy a tank"),
		!ExpectedCatalog.IsEmpty() && ExpectedCatalog[0] && ExpectedCatalog[0]->Unlock.MinReputation <= 0.0 && ExpectedCatalog[0]->Unlock.RequiredObjectives.IsEmpty());
	const FString CatalogName = FormatsFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedAssets.Add(CatalogName);
	if (const UAquariaTankFormatCatalog* Catalog = LoadContent<UAquariaTankFormatCatalog>(TanksFolder, CatalogName); TestNotNull(TEXT("The tank format catalog is imported"), Catalog))
	{
		TestTrue(TEXT("The tank format catalog lists every format in tank_formats.json, in order"), Catalog->GetFormats() == ExpectedCatalog);
		TArray<FString> Errors;
		TestTrue(TEXT("The tank format catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Tank format catalog: %s"), *Error));
		}
		TestEqual(TEXT("The slice sells four formats"), Catalog->GetFormats().Num(), 4);
		TestEqual(TEXT("The room spaces tanks by the widest, the 120 cm format with its glass"), Catalog->GetWidestOuterWidthCm(), 122.0, 1e-9);

		// A tank is bought bare (M23): the Equipment panel must offer every format a heater and a
		// light rated for its water that fit it beside its starter filter (M32: the soak found no
		// light short enough for the Nano 45 or the Cube 60).
		const TSharedPtr<FJsonObject> EquipmentFile = LoadDataFile(*this, TEXT("equipment.json"));
		const UAquariaEquipmentCatalog* Equipment = EquipmentFile
			? LoadContent<UAquariaEquipmentCatalog>(EquipmentFolder, EquipmentFile->GetStringField(TEXT("catalog_asset_name"))) : nullptr;
		if (TestNotNull(TEXT("The equipment catalog is imported"), Equipment))
		{
			for (const UAquariaTankFormatDefinition* Format : Catalog->GetFormats())
			{
				if (!Format)
				{
					continue;
				}
				const double VolumeL = Format->GetWaterVolumeL();
				const FAquariaFilterLayout FilterLayout = UAquariaFilterComponent::ComputeLayout(Format->Geometry, Format->StarterFilter.Get());
				TArray<FString> Heaters;
				for (const UAquariaHeaterDefinition* Heater : Equipment->GetHeaters())
				{
					TArray<FString> Ignored;
					if (Heater && Heater->SuitsTankVolume(VolumeL) && AquariaHeaterLayout::CheckFits(Format->Geometry, *Heater, FilterLayout, Ignored))
					{
						Heaters.Add(Heater->Spec.ModelId.ToString());
					}
				}
				TArray<FString> Lights;
				for (const UAquariaLightDefinition* Light : Equipment->GetLights())
				{
					TArray<FString> Ignored;
					if (Light && Light->SuitsTankVolume(VolumeL) && AquariaLightLayout::CheckFits(Format->Geometry, *Light, Ignored))
					{
						Lights.Add(Light->Spec.ModelId.ToString());
					}
				}
				TestTrue(FString::Printf(TEXT("%s (%.1f L) can take a heater rated for it that fits"), *Format->FormatId.ToString(), VolumeL), !Heaters.IsEmpty());
				TestTrue(FString::Printf(TEXT("%s (%.1f L) can take a light rated for it that fits"), *Format->FormatId.ToString(), VolumeL), !Lights.IsEmpty());
				AddInfo(FString::Printf(TEXT("%s: heaters %s; lights %s"), *Format->FormatId.ToString(), *FString::Join(Heaters, TEXT(", ")), *FString::Join(Lights, TEXT(", "))));
			}
		}
	}
	for (const FString& AssetName : AssetNamesOnDisk(TanksFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from tank_formats.json"), TanksFolder, *AssetName), ExpectedAssets.Contains(AssetName));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaTankFormatValidationTest, "Aquaria.Content.TankFormatValidation", AquariaTest::Flags)

bool FAquariaTankFormatValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	// Transient formats around the imported filters: what a format must be.
	UAquariaFilterModelDefinition* Canister = LoadContent<UAquariaFilterModelDefinition>(FilterFolder, TEXT("DA_Filter_CompactCanister"));
	UAquariaFilterModelDefinition* Internal = LoadContent<UAquariaFilterModelDefinition>(FilterFolder, TEXT("DA_Filter_InternalCompact"));
	if (!TestNotNull(TEXT("The canister is imported"), Canister) || !TestNotNull(TEXT("The internal filter is imported"), Internal))
	{
		return false;
	}
	auto MakeFormat = [Internal](const TCHAR* Id)
	{
		UAquariaTankFormatDefinition* Format = NewObject<UAquariaTankFormatDefinition>();
		Format->FormatId = FName(Id);
		Format->DisplayName = FText::FromString(TEXT("Test tank"));
		Format->Description = FText::FromString(TEXT("A tank."));
		Format->CareNotes = FText::FromString(TEXT("Look after it."));
		Format->Geometry.InteriorWidthCm = 60.0;
		Format->Geometry.InteriorDepthCm = 35.0;
		Format->Geometry.InteriorHeightCm = 40.0;
		Format->Geometry.WaterLevelCm = 37.0;
		Format->Geometry.SubstrateDepthCm = 4.0;
		Format->StarterFilter = Internal;
		Format->PriceCoins = 100;
		return Format;
	};
	auto ErrorsOf = [](const UAquariaTankFormatDefinition& Format)
	{
		TArray<FString> Errors;
		Format.Validate(Errors);
		return FString::Join(Errors, TEXT(" | "));
	};
	UAquariaTankFormatDefinition* Good = MakeFormat(TEXT("tank.test_60"));
	TestEqual(TEXT("A complete format is valid"), ErrorsOf(*Good), FString());

	UAquariaTankFormatDefinition* BadId = MakeFormat(TEXT("format.test"));
	TestTrue(TEXT("An id without the tank. prefix is refused"), ErrorsOf(*BadId).Contains(TEXT("must start with \"tank.\"")));
	UAquariaTankFormatDefinition* Untexted = MakeFormat(TEXT("tank.untexted"));
	Untexted->DisplayName = FText::GetEmpty();
	Untexted->CareNotes = FText::GetEmpty();
	TestTrue(TEXT("A format must be named and its care written"), ErrorsOf(*Untexted).Contains(TEXT("DisplayName")) && ErrorsOf(*Untexted).Contains(TEXT("CareNotes")));
	UAquariaTankFormatDefinition* NoFilter = MakeFormat(TEXT("tank.no_filter"));
	NoFilter->StarterFilter = nullptr;
	TestTrue(TEXT("A format without a starter filter is refused: every tank needs one"), ErrorsOf(*NoFilter).Contains(TEXT("StarterFilter must be set")));
	UAquariaTankFormatDefinition* BadGeometry = MakeFormat(TEXT("tank.bad_geometry"));
	BadGeometry->Geometry.WaterLevelCm = 80.0;
	TestTrue(TEXT("A format's geometry is checked"), ErrorsOf(*BadGeometry).Contains(TEXT("Geometry: WaterLevelCm")));
	UAquariaTankFormatDefinition* Shallow = MakeFormat(TEXT("tank.shallow"));
	Shallow->Geometry.InteriorHeightCm = 22.0;
	Shallow->Geometry.WaterLevelCm = 20.0;
	TestTrue(TEXT("A starter filter that does not fit is refused"), ErrorsOf(*Shallow).Contains(TEXT("does not fit")));
	UAquariaTankFormatDefinition* Undersized = MakeFormat(TEXT("tank.undersized"));
	Undersized->Geometry.InteriorWidthCm = 120.0;
	Undersized->Geometry.InteriorDepthCm = 45.0;
	Undersized->Geometry.InteriorHeightCm = 50.0;
	Undersized->Geometry.WaterLevelCm = 47.0;
	Undersized->Geometry.SubstrateDepthCm = 5.0;
	TestTrue(TEXT("A starter filter rated for less water than the format holds is refused"), ErrorsOf(*Undersized).Contains(TEXT("is rated for 120 L; the format holds 227 L")));
	Undersized->StarterFilter = Canister;
	TestEqual(TEXT("...and the canister, rated for 250 L, suits it"), ErrorsOf(*Undersized), FString());
	UAquariaTankFormatDefinition* Overpriced = MakeFormat(TEXT("tank.overpriced"));
	Overpriced->PriceCoins = -1;
	TestTrue(TEXT("A negative price is refused"), ErrorsOf(*Overpriced).Contains(TEXT("PriceCoins")));

	UAquariaTankFormatCatalog* Catalog = NewObject<UAquariaTankFormatCatalog>();
	TArray<FString> Errors;
	TestFalse(TEXT("An empty catalog is refused"), Catalog->Validate(Errors));
	Catalog->Formats = { Good, Undersized };
	Errors.Reset();
	TestTrue(TEXT("A catalog of valid formats is valid"), Catalog->Validate(Errors));
	TestTrue(TEXT("FindFormat finds a format by id"), Catalog->FindFormat(TEXT("tank.undersized")) == Undersized && Catalog->FindFormat(TEXT("tank.none")) == nullptr);
	TestEqual(TEXT("The widest outer width is the 120 cm format's with its glass"), Catalog->GetWidestOuterWidthCm(), 122.0, 1e-9);
	Catalog->Formats = { Good, nullptr, MakeFormat(TEXT("tank.test_60")) };
	Errors.Reset();
	Catalog->Validate(Errors);
	const FString Joined = FString::Join(Errors, TEXT(" | "));
	TestTrue(TEXT("A missing entry and an id listed twice are refused"), Joined.Contains(TEXT("format 1 is missing")) && Joined.Contains(TEXT("listed twice")));
	TestEqual(TEXT("GetFormats skips the missing entry"), Catalog->GetFormats().Num(), 2);
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedObjectivesTest, "Aquaria.Content.ImportedObjectivesMatchJson", AquariaTest::Flags)

bool FAquariaImportedObjectivesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TSharedPtr<FJsonObject> ObjectivesFile = LoadDataFile(*this, TEXT("objectives.json"));
	if (!ObjectivesFile)
	{
		return false;
	}
	TSet<FString> ExpectedAssets;
	TArray<const UAquariaObjectiveDefinition*> ExpectedCatalog;
	for (const TSharedPtr<FJsonValue>& Value : ObjectivesFile->GetArrayField(TEXT("objectives")))
	{
		const FJsonObject& Json = *Value->AsObject();
		const FString AssetName = Json.GetStringField(TEXT("asset_name"));
		const FString Id = Json.GetStringField(TEXT("id"));
		ExpectedAssets.Add(AssetName);

		const UAquariaObjectiveDefinition* Objective = LoadContent<UAquariaObjectiveDefinition>(ObjectivesFolder, AssetName);
		ExpectedCatalog.Add(Objective);
		if (!TestNotNull(FString::Printf(TEXT("%s is imported (%s/%s)"), *Id, ObjectivesFolder, *AssetName), Objective))
		{
			continue;
		}
		auto Same = [this, &Id](const FString& Field, bool bSame)
		{
			TestTrue(FString::Printf(TEXT("%s: %s matches objectives.json"), *Id, *Field), bSame);
		};
		const FAquariaObjectiveSpec& Spec = Objective->Spec;
		Same(TEXT("id"), Objective->GetObjectiveId() == FName(*Id));
		Same(TEXT("display_name"), Objective->DisplayName.ToString() == Json.GetStringField(TEXT("display_name")));
		Same(TEXT("data_status"), SameEnum(Json.GetStringField(TEXT("data_status")), Objective->DataStatus));
		Same(TEXT("description"), Objective->Description.ToString() == Json.GetStringField(TEXT("description")));
		Same(TEXT("hint"), Objective->Hint.ToString() == Json.GetStringField(TEXT("hint")));
		Same(TEXT("kind"), SameEnum(Json.GetStringField(TEXT("kind")), Spec.Kind));
		TArray<FName> Requires;
		for (const TSharedPtr<FJsonValue>& Required : Json.GetArrayField(TEXT("requires")))
		{
			Requires.Add(FName(*Required->AsString()));
		}
		Same(TEXT("requires"), Spec.Requires == Requires);

		// The condition sets exactly its own values: every other one stays 0.
		const FJsonObject& Condition = *Json.GetObjectField(TEXT("condition"));
		const TPair<const TCHAR*, double> Values[] = {
			{ TEXT("hold_hours"), Spec.HoldHours }, { TEXT("min_bio_maturity"), Spec.MinBioMaturity }, { TEXT("min_health"), Spec.MinHealth },
			{ TEXT("min_plants"), Spec.MinPlants }, { TEXT("min_plant_fullness"), Spec.MinPlantFullness }, { TEXT("min_species"), Spec.MinSpecies },
			{ TEXT("clog_load_fraction"), Spec.ClogLoadFraction }, { TEXT("clean_load_fraction"), Spec.CleanLoadFraction }, { TEXT("days"), Spec.Days },
			{ TEXT("min_care"), Spec.MinCare }, { TEXT("min_reputation"), Spec.MinReputation } };
		int32 Known = 0;
		for (const TPair<const TCHAR*, double>& Field : Values)
		{
			double Expected = 0.0;
			Known += Condition.TryGetNumberField(Field.Key, Expected) ? 1 : 0;
			Same(FString::Printf(TEXT("condition %s (is %g)"), Field.Key, Field.Value), Field.Value == Expected);
		}
		Same(TEXT("condition (no unknown field)"), Known == Condition.Values.Num());

		const FJsonObject& Reward = *Json.GetObjectField(TEXT("reward"));
		Same(TEXT("reward"), Spec.RewardCoins == Reward.GetIntegerField(TEXT("coins")) && Spec.RewardReputation == Reward.GetNumberField(TEXT("reputation"))
			&& Spec.RewardLabel == Reward.GetStringField(TEXT("label")));

		TArray<FString> Errors;
		TestTrue(FString::Printf(TEXT("%s is valid"), *Id), Objective->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Id, *Error));
		}
	}
	const FString CatalogName = ObjectivesFile->GetStringField(TEXT("catalog_asset_name"));
	ExpectedAssets.Add(CatalogName);
	if (const UAquariaObjectiveCatalog* Catalog = LoadContent<UAquariaObjectiveCatalog>(ObjectivesFolder, CatalogName); TestNotNull(TEXT("The objective catalog is imported"), Catalog))
	{
		TestTrue(TEXT("The objective catalog lists every objective in objectives.json, in order"), Catalog->GetObjectives() == ExpectedCatalog && Catalog->Objectives.Num() == ExpectedCatalog.Num());
		TArray<FString> Errors;
		TestTrue(TEXT("The objective catalog is valid"), Catalog->Validate(Errors));
		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("Objective catalog: %s"), *Error));
		}
		TestEqual(TEXT("The slice offers nine objectives"), Catalog->GetObjectives().Num(), 9);
		int32 Unlocked = 0;
		for (const FAquariaObjectiveSpec& Spec : Catalog->GetSpecs())
		{
			Unlocked += Spec.Requires.IsEmpty() ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("...most of them open from the start (%d)"), Unlocked), Unlocked >= 5);
	}
	for (const FString& AssetName : AssetNamesOnDisk(ObjectivesFolder))
	{
		TestTrue(FString::Printf(TEXT("%s/%s comes from objectives.json"), ObjectivesFolder, *AssetName), ExpectedAssets.Contains(AssetName));
	}
	return true;
}

namespace AquariaContentTests
{
	/**
	 * The slice's real content in a game world, its fish swimming for 15 s. Everything random in the
	 * school derives from the tank id: an invalid ForcedTankId gives the tank a new one, as a game does.
	 */
	bool RunImportedSwim(FAutomationTestBase& Test, const FGuid& ForcedTankId)
	{
		// The slice's real content (imported species and filter assets, stocked as in
		// tank_setup.json) running in a game world: the school uses each species' own swim profile.
		const TSharedPtr<FJsonObject> SpeciesFile = LoadDataFile(Test, TEXT("species.json"));
		const TSharedPtr<FJsonObject> FilterFile = LoadDataFile(Test, TEXT("filter_models.json"));
		const TSharedPtr<FJsonObject> SetupFile = LoadDataFile(Test, TEXT("tank_setup.json"));
		if (!SpeciesFile || !FilterFile || !SetupFile)
		{
			return false;
		}
		TMap<FString, UAquariaSpeciesDefinition*> SpeciesById;
		for (const TSharedPtr<FJsonValue>& Value : SpeciesFile->GetArrayField(TEXT("species")))
		{
			const FJsonObject& Json = *Value->AsObject();
			UAquariaSpeciesDefinition* Species = LoadContent<UAquariaSpeciesDefinition>(SpeciesFolder, Json.GetStringField(TEXT("asset_name")));
			if (!Test.TestNotNull(FString::Printf(TEXT("%s is imported"), *Json.GetStringField(TEXT("id"))), Species))
			{
				return false;
			}
			SpeciesById.Add(Json.GetStringField(TEXT("id")), Species);
		}
		UAquariaFilterModelDefinition* Model = nullptr;
		for (const TSharedPtr<FJsonValue>& Value : FilterFile->GetArrayField(TEXT("filters")))
		{
			const FJsonObject& Json = *Value->AsObject();
			if (Json.GetStringField(TEXT("id")) == SetupFile->GetStringField(TEXT("filter_model")))
			{
				Model = LoadContent<UAquariaFilterModelDefinition>(FilterFolder, Json.GetStringField(TEXT("asset_name")));
			}
		}
		if (!Test.TestNotNull(TEXT("The tank's filter model is imported"), Model))
		{
			return false;
		}

		AquariaTest::FWorld World;
		if (!World.Begin(Test))
		{
			return false;
		}
		const FTransform Transform(FVector(0.0, 0.0, 81.0));
		AAquariaTankActor* Tank = World.Get()->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), Transform);
		if (!Test.TestNotNull(TEXT("The tank spawns"), Tank))
		{
			World.End(Test);
			return false;
		}
		Tank->Setup.Stocking.Reset();
		int32 FishCount = 0;
		// The species the tank is stocked with (species.json also lists species to buy, M20).
		TSet<FString> StockedSpecies;
		for (const TSharedPtr<FJsonValue>& Value : SetupFile->GetArrayField(TEXT("stocking")))
		{
			const FJsonObject& Entry = *Value->AsObject();
			Tank->Setup.Stocking.Add({ SpeciesById.FindRef(Entry.GetStringField(TEXT("species"))), static_cast<int32>(Entry.GetIntegerField(TEXT("count"))) });
			FishCount += static_cast<int32>(Entry.GetIntegerField(TEXT("count")));
			StockedSpecies.Add(Entry.GetStringField(TEXT("species")));
		}
		Tank->GetFilter()->FilterModel = Model;
		// The startup tank's aquascape, from the imported catalog.
		const TSharedPtr<FJsonObject> ScapeFile = LoadDataFile(Test, TEXT("scape_items.json"));
		UAquariaScapeCatalog* Catalog = ScapeFile ? LoadContent<UAquariaScapeCatalog>(ScapeFolder, ScapeFile->GetStringField(TEXT("catalog_asset_name"))) : nullptr;
		Test.TestNotNull(TEXT("The aquascape catalog is imported"), Catalog);
		Tank->Setup.ScapeCatalog = Catalog;
		// ...and its filter media catalog.
		const TSharedPtr<FJsonObject> MediaFile = LoadDataFile(Test, TEXT("filter_media.json"));
		Tank->Setup.MediaCatalog = MediaFile ? LoadContent<UAquariaFilterMediaCatalog>(MediaFolder, MediaFile->GetStringField(TEXT("catalog_asset_name"))) : nullptr;
		Test.TestNotNull(TEXT("The filter media catalog is imported"), Tank->Setup.MediaCatalog.Get());
		// ...its objectives (M19).
		const TSharedPtr<FJsonObject> ObjectivesFile = LoadDataFile(Test, TEXT("objectives.json"));
		Tank->Setup.ObjectiveCatalog = ObjectivesFile ? LoadContent<UAquariaObjectiveCatalog>(ObjectivesFolder, ObjectivesFile->GetStringField(TEXT("catalog_asset_name"))) : nullptr;
		Test.TestNotNull(TEXT("The objective catalog is imported"), Tank->Setup.ObjectiveCatalog.Get());
		// ...its equipment catalog, heater and room.
		const TSharedPtr<FJsonObject> EquipmentFile = LoadDataFile(Test, TEXT("equipment.json"));
		Tank->Setup.EquipmentCatalog = EquipmentFile ? LoadContent<UAquariaEquipmentCatalog>(EquipmentFolder, EquipmentFile->GetStringField(TEXT("catalog_asset_name"))) : nullptr;
		if (Test.TestNotNull(TEXT("The equipment catalog is imported"), Tank->Setup.EquipmentCatalog.Get()))
		{
			const FName HeaterId(*SetupFile->GetObjectField(TEXT("heater"))->GetStringField(TEXT("model")));
			Tank->Setup.HeaterModel = const_cast<UAquariaHeaterDefinition*>(Tank->Setup.EquipmentCatalog->FindHeater(HeaterId));
			Test.TestNotNull(TEXT("The setup's heater is in the equipment catalog"), Tank->Setup.HeaterModel.Get());
			const TSharedPtr<FJsonObject> Light = SetupFile->GetObjectField(TEXT("light"));
			Tank->Setup.LightModel = const_cast<UAquariaLightDefinition*>(Tank->Setup.EquipmentCatalog->FindLight(FName(*Light->GetStringField(TEXT("model")))));
			Tank->Setup.LightOnHour = Light->GetNumberField(TEXT("on_hour"));
			Tank->Setup.LightOffHour = Light->GetNumberField(TEXT("off_hour"));
			Test.TestNotNull(TEXT("The setup's light is in the equipment catalog"), Tank->Setup.LightModel.Get());
			// The air pump stays off, as in the slice (it only changes the gases, not the fish's room).
			Tank->Setup.AirPumpModel = const_cast<UAquariaAirPumpDefinition*>(Tank->Setup.EquipmentCatalog->FindAirPump(FName(*SetupFile->GetObjectField(TEXT("air_pump"))->GetStringField(TEXT("model")))));
			Tank->Setup.AirPumpMode = EAquariaAirPumpMode::Off;
			Test.TestNotNull(TEXT("The setup's air pump is in the equipment catalog"), Tank->Setup.AirPumpModel.Get());
		}
		const TSharedPtr<FJsonObject> Room = SetupFile->GetObjectField(TEXT("room"));
		Tank->Setup.Room.MeanTemperatureC = Room->GetNumberField(TEXT("mean_temperature_c"));
		Tank->Setup.Room.DailySwingC = Room->GetNumberField(TEXT("daily_swing_c"));
		Tank->Setup.Room.WarmestHour = Room->GetNumberField(TEXT("warmest_hour"));
		Tank->Setup.Scape.Reset();
		for (const TSharedPtr<FJsonValue>& Value : SetupFile->GetArrayField(TEXT("scape")))
		{
			const FJsonObject& Entry = *Value->AsObject();
			FAquariaScapePlacement Placement;
			Placement.Item = Catalog ? const_cast<UAquariaScapeItemDefinition*>(Catalog->FindItem(FName(*Entry.GetStringField(TEXT("item"))))) : nullptr;
			const TArray<TSharedPtr<FJsonValue>>& Position = Entry.GetArrayField(TEXT("position_cm"));
			Placement.PositionCm = Position.Num() == 2 ? FVector2D(Position[0]->AsNumber(), Position[1]->AsNumber()) : FVector2D::ZeroVector;
			Placement.YawDeg = Entry.GetNumberField(TEXT("yaw_deg"));
			Placement.Scale = Entry.GetNumberField(TEXT("scale"));
			Tank->Setup.Scape.Add(Placement);
		}
		if (ForcedTankId.IsValid())
		{
			// The id a run is given (PostActorCreated makes a new one), as the world tests force it.
			const FStructProperty* Property = FindFProperty<FStructProperty>(AAquariaTankActor::StaticClass(), TEXT("TankId"));
			if (Test.TestNotNull(TEXT("The tank has a TankId property"), Property))
			{
				*Property->ContainerPtrToValuePtr<FGuid>(Tank) = ForcedTankId;
			}
		}
		Tank->FinishSpawning(Transform);
		if (ForcedTankId.IsValid())
		{
			Test.TestEqual(TEXT("The tank keeps the forced id"), Tank->GetActiveTankId(), ForcedTankId);
		}

		Test.TestTrue(TEXT("The tank runs with the imported content"), Tank->IsRunningInSimulation());
		const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
		Test.TestEqual(TEXT("Every stocked fish swims"), School->GetSchool().GetFish().Num(), FishCount);
		if (Test.TestEqual(TEXT("Every stocked species is drawn"), School->GetSpeciesCount(), StockedSpecies.Num()))
		{
			for (int32 Index = 0; Index < School->GetSpeciesCount(); ++Index)
			{
				const UAquariaSpeciesDefinition* Species = School->GetSpecies(Index);
				const FAquariaSwimProfile Expected = Species ? Species->MakeSwimProfile() : FAquariaSwimProfile();
				const FAquariaSwimProfile& Actual = School->GetSchool().GetProfiles()[Index];
				Test.TestTrue(FString::Printf(TEXT("%s swims with its own profile (size, speeds, height band)"), *GetNameSafe(Species)),
					Species && FMath::IsNearlyEqual(Actual.BodyLengthCm, Expected.BodyLengthCm) && FMath::IsNearlyEqual(Actual.CruiseSpeedCmPerSec, Expected.CruiseSpeedCmPerSec)
					&& FMath::IsNearlyEqual(Actual.MaxSpeedCmPerSec, Expected.MaxSpeedCmPerSec) && FMath::IsNearlyEqual(Actual.TurnRateDegPerSec, Expected.TurnRateDegPerSec)
					&& FMath::IsNearlyEqual(Actual.MinHeightFraction, Expected.MinHeightFraction) && FMath::IsNearlyEqual(Actual.MaxHeightFraction, Expected.MaxHeightFraction)
					&& Actual.bFeedsFromSubstrate == Expected.bFeedsFromSubstrate);
			}
		}

		TArray<FVector> Start;
		for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
		{
			Start.Add(Fish.Position);
		}
		// Every fish leaves its starting spot. Gouramis and corydoras hover for up to 5 s after reaching
		// a target, so the farthest each gets over 15 s counts, not where it is after a 5 s window.
		TArray<double> Farthest;
		Farthest.Init(0.0, Start.Num());
		for (int32 Second = 0; Second < 15; ++Second)
		{
			World.Tick(1.0);
			for (int32 Index = 0; Index < Start.Num() && Index < School->GetSchool().GetFish().Num(); ++Index)
			{
				Farthest[Index] = FMath::Max(Farthest[Index], FVector::Dist(Start[Index], School->GetSchool().GetFish()[Index].Position));
			}
		}
		int32 Moved = 0;
		FString Still;
		for (int32 Index = 0; Index < Farthest.Num(); ++Index)
		{
			Moved += Farthest[Index] > 1.0 ? 1 : 0;
			Still += Farthest[Index] > 1.0 ? FString() : FString::Printf(TEXT(" fish %d at (%.1f, %.1f, %.1f)"), Index, Start[Index].X, Start[Index].Y, Start[Index].Z);
		}
		Test.TestEqual(FString::Printf(TEXT("Every fish moves (still:%s)"), *Still), Moved, FishCount);
		const FAquariaFishSchoolSim::FStats& Stats = School->GetSchool().GetStats();
		Test.TestEqual(TEXT("No fish needed recovery from invalid values"), Stats.InvalidStateRecoveries, int64(0));
		const double ClampShare = Stats.FishSubsteps > 0 ? double(Stats.ConstraintClamps) / double(Stats.FishSubsteps) : 1.0;
		Test.TestTrue(FString::Printf(TEXT("Hard corrections stay rare with the real species (%.3f%% of fish-steps; limit 1%%)"), 100.0 * ClampShare), ClampShare < 0.01);
		// A fish wedged between surfaces now slides instead of being corrected (fixed after M17), so it
		// would show as a fish that keeps making no progress: one stuck the whole run retargets about 4
		// times (every StuckWindowSeconds, 3 s); swimming fish do it at most now and then.
		int32 MostStuck = 0;
		for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
		{
			MostStuck = FMath::Max(MostStuck, Fish.StuckRetargets);
		}
		Test.TestTrue(FString::Printf(TEXT("No fish stays stuck (most retargets for no progress by one fish: %d; limit 2)"), MostStuck), MostStuck <= 2);
		if (ClampShare >= 0.01 || MostStuck > 2)
		{
			// Everything random in the school derives from the tank id: log it and where each fish ended
			// up, so a recurrence can be reproduced (as ImportedSpeciesSwimFixedTank does).
			FString Where;
			for (const FAquariaFishSchoolSim::FFish& Fish : School->GetSchool().GetFish())
			{
				Where += FString::Printf(TEXT(" %s@(%.1f, %.1f, %.1f) profile %d, %lld clamps, %d stuck"), *Fish.FishId.ToString(), Fish.Position.X, Fish.Position.Y, Fish.Position.Z, Fish.ProfileIndex,
					Fish.ConstraintClamps, Fish.StuckRetargets);
			}
			Test.AddInfo(FString::Printf(TEXT("Tank id %s; swim bounds %s; fish:%s"), *Tank->GetActiveTankId().ToString(), *School->GetSchool().GetSwimBounds().ToString(), *Where));
		}
		World.End(Test);
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedSpeciesSwimTest, "Aquaria.Content.ImportedSpeciesSwimInATank", AquariaTest::Flags)

bool FAquariaImportedSpeciesSwimTest::RunTest(const FString& Parameters)
{
	return AquariaContentTests::RunImportedSwim(*this, FGuid());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaImportedSpeciesSwimFixedTankTest, "Aquaria.Content.ImportedSpeciesSwimFixedTank", AquariaTest::Flags)

bool FAquariaImportedSpeciesSwimFixedTankTest::RunTest(const FString& Parameters)
{
	// The tank id of the one full run (M17) where a corydoras wedged between the java fern, the
	// driftwood and the sand was corrected on 1516 of its 1800 substeps (4.236% of all fish-steps).
	return AquariaContentTests::RunImportedSwim(*this, FGuid(0x5E41A5D8, 0x4B45D5AA, 0xA252E5B5, 0xEB8196AF));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStartupMapTankTest, "Aquaria.Content.StartupMapHasConfiguredTank", AquariaTest::Flags)

bool FAquariaStartupMapTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;

	const TSharedPtr<FJsonObject> SetupFile = LoadDataFile(*this, TEXT("tank_setup.json"));
	const UWorld* World = LoadObject<UWorld>(nullptr, StartupMapObject);
	if (!SetupFile || !TestNotNull(TEXT("The startup map loads"), World) || !TestNotNull(TEXT("The startup map has a persistent level"), World->PersistentLevel.Get()))
	{
		return false;
	}

	TArray<const AAquariaTankActor*> Tanks;
	for (const AActor* Actor : World->PersistentLevel->Actors)
	{
		if (const AAquariaTankActor* Tank = Cast<AAquariaTankActor>(Actor))
		{
			Tanks.Add(Tank);
		}
	}
	if (!TestEqual(TEXT("The startup map has exactly one aquarium"), Tanks.Num(), 1))
	{
		return false;
	}
	const AAquariaTankActor& Tank = *Tanks[0];
	const FJsonObject& Json = *SetupFile;

	TestTrue(TEXT("The tank has a saved, valid id"), Tank.GetTankId().IsValid());
	TestTrue(FString::Printf(TEXT("TankId %s matches tank_setup.json's tank_id"), *Tank.GetTankId().ToString(EGuidFormats::Digits)),
		Tank.GetTankId().ToString(EGuidFormats::Digits).Equals(Json.GetStringField(TEXT("tank_id")), ESearchCase::IgnoreCase));
#if WITH_EDITOR
	TestEqual(TEXT("Actor label matches tank_setup.json"), Tank.GetActorLabel(), Json.GetStringField(TEXT("actor_label")));
#endif
	const USceneComponent* Root = Tank.GetRootComponent();
	if (TestNotNull(TEXT("The tank has a root component"), Root))
	{
		TestTrue(TEXT("Location matches tank_setup.json"), Root->GetRelativeLocation().Equals(VectorFrom(Json.GetArrayField(TEXT("location_cm"))), 1e-6));
		TestEqual(TEXT("Yaw matches tank_setup.json"), Root->GetRelativeRotation().Yaw, Json.GetNumberField(TEXT("yaw_deg")), 1e-6);
	}

	const FAquariaTankSetup& Setup = Tank.Setup;
	// Its size is its format's (M23): tank_setup.json names a tank_formats.json format.
	TestEqual(TEXT("tank_setup.json is schema 2 (it names its format)"), static_cast<int32>(Json.GetNumberField(TEXT("schema_version"))), 2);
	TestFalse(TEXT("...and gives no geometry of its own"), Json.HasField(TEXT("geometry")));
	if (const TSharedPtr<FJsonObject> FormatsFile = LoadDataFile(*this, TEXT("tank_formats.json")))
	{
		const FString FormatId = Json.GetStringField(TEXT("format"));
		const FJsonObject* FormatJson = nullptr;
		for (const TSharedPtr<FJsonValue>& Value : FormatsFile->GetArrayField(TEXT("formats")))
		{
			if (Value->AsObject()->GetStringField(TEXT("id")) == FormatId)
			{
				FormatJson = Value->AsObject().Get();
			}
		}
		if (TestNotNull(FString::Printf(TEXT("tank_setup.json's format %s is in tank_formats.json"), *FormatId), FormatJson))
		{
			TestTrue(TEXT("Geometry matches the format in tank_formats.json"), SameGeometry(*FormatJson->GetObjectField(TEXT("geometry")), Setup.Geometry));
			TestTrue(TEXT("The tank's format is the imported one"), Setup.TankFormat
				&& Setup.TankFormat.Get() == LoadContent<UAquariaTankFormatDefinition>(TanksFolder, FormatJson->GetStringField(TEXT("asset_name"))));
		}
		TestTrue(TEXT("The tank's format catalog is the imported one (M23)"), Setup.TankFormatCatalog
			&& Setup.TankFormatCatalog.Get() == LoadContent<UAquariaTankFormatCatalog>(TanksFolder, FormatsFile->GetStringField(TEXT("catalog_asset_name"))));
	}
	const FJsonObject& Water = *Json.GetObjectField(TEXT("water"));
	TestTrue(TEXT("Water matches tank_setup.json"), Setup.TemperatureC == Water.GetNumberField(TEXT("temperature_c")) && Setup.Ph == Water.GetNumberField(TEXT("ph"))
		&& Setup.KhDkh == Water.GetNumberField(TEXT("kh_dkh")));
	const FJsonObject& FilterStart = *Json.GetObjectField(TEXT("filter_start"));
	TestTrue(TEXT("Filter start matches tank_setup.json"),
		Setup.InitialAobMaturity == FilterStart.GetNumberField(TEXT("initial_aob_maturity")) && Setup.InitialNobMaturity == FilterStart.GetNumberField(TEXT("initial_nob_maturity")));
	TestEqual(TEXT("Initial hunger matches tank_setup.json"), Setup.InitialHunger, Json.GetNumberField(TEXT("initial_hunger")), 0.0);
	TestEqual(TEXT("Initial tannin fraction matches tank_setup.json"), Setup.InitialTanninFraction, Json.GetNumberField(TEXT("initial_tannin_fraction")), 0.0);
	if (const TSharedPtr<FJsonObject> MediaFile = LoadDataFile(*this, TEXT("filter_media.json")))
	{
		TestEqual(TEXT("The tank's media catalog is the imported one"), Setup.MediaCatalog.Get(),
			LoadContent<UAquariaFilterMediaCatalog>(MediaFolder, MediaFile->GetStringField(TEXT("catalog_asset_name"))));
	}
	const FJsonObject& Room = *Json.GetObjectField(TEXT("room"));
	TestTrue(TEXT("Room matches tank_setup.json"), Setup.Room.MeanTemperatureC == Room.GetNumberField(TEXT("mean_temperature_c"))
		&& Setup.Room.DailySwingC == Room.GetNumberField(TEXT("daily_swing_c")) && Setup.Room.WarmestHour == Room.GetNumberField(TEXT("warmest_hour")));
	const FJsonObject& Heater = *Json.GetObjectField(TEXT("heater"));
	TestTrue(TEXT("Heater model matches tank_setup.json"), Setup.HeaterModel && Setup.HeaterModel->GetEquipmentId() == FName(*Heater.GetStringField(TEXT("model"))));
	TestEqual(TEXT("Heater setpoint matches tank_setup.json"), Setup.HeaterSetpointC, Heater.GetNumberField(TEXT("setpoint_c")), 0.0);
	const FJsonObject& Light = *Json.GetObjectField(TEXT("light"));
	TestTrue(TEXT("Light matches tank_setup.json"), Setup.LightModel && Setup.LightModel->GetEquipmentId() == FName(*Light.GetStringField(TEXT("model")))
		&& Setup.LightOnHour == Light.GetNumberField(TEXT("on_hour")) && Setup.LightOffHour == Light.GetNumberField(TEXT("off_hour")));
	const FJsonObject& AirPump = *Json.GetObjectField(TEXT("air_pump"));
	const FString AirMode = AirPump.GetStringField(TEXT("mode"));
	const EAquariaAirPumpMode ExpectedMode = AirMode == TEXT("always") ? EAquariaAirPumpMode::Always : AirMode == TEXT("lights_off") ? EAquariaAirPumpMode::LightsOff : EAquariaAirPumpMode::Off;
	TestTrue(FString::Printf(TEXT("Air pump matches tank_setup.json (mode '%s')"), *AirMode), Setup.AirPumpModel && Setup.AirPumpModel->GetEquipmentId() == FName(*AirPump.GetStringField(TEXT("model")))
		&& Setup.AirPumpMode == ExpectedMode && (AirMode == TEXT("off") || AirMode == TEXT("always") || AirMode == TEXT("lights_off")));
	const FJsonObject& Feeder = *Json.GetObjectField(TEXT("feeder"));
	TestTrue(TEXT("Feeder matches tank_setup.json"), Setup.FeederModel && Setup.FeederModel->GetEquipmentId() == FName(*Feeder.GetStringField(TEXT("model")))
		&& Setup.bFeederPowered == Feeder.GetBoolField(TEXT("powered")));
	if (const TSharedPtr<FJsonObject> EquipmentFile = LoadDataFile(*this, TEXT("equipment.json")))
	{
		const UAquariaEquipmentCatalog* Equipment = LoadContent<UAquariaEquipmentCatalog>(EquipmentFolder, EquipmentFile->GetStringField(TEXT("catalog_asset_name")));
		TestTrue(TEXT("The tank's equipment catalog is the imported one"), Equipment && Setup.EquipmentCatalog.Get() == Equipment);
		TestTrue(TEXT("The tank's heater is the catalog's"), Equipment && Setup.HeaterModel && Equipment->FindHeater(Setup.HeaterModel->GetEquipmentId()) == Setup.HeaterModel.Get());
		TestTrue(TEXT("The tank's light is the catalog's"), Equipment && Setup.LightModel && Equipment->FindLight(Setup.LightModel->GetEquipmentId()) == Setup.LightModel.Get());
		TestTrue(TEXT("The tank's air pump is the catalog's"), Equipment && Setup.AirPumpModel && Equipment->FindAirPump(Setup.AirPumpModel->GetEquipmentId()) == Setup.AirPumpModel.Get());
		TestTrue(TEXT("The tank's feeder is the catalog's"), Equipment && Setup.FeederModel && Equipment->FindFeeder(Setup.FeederModel->GetEquipmentId()) == Setup.FeederModel.Get());
	}
	if (const TSharedPtr<FJsonObject> ObjectivesFile = LoadDataFile(*this, TEXT("objectives.json")))
	{
		const UAquariaObjectiveCatalog* Objectives = LoadContent<UAquariaObjectiveCatalog>(ObjectivesFolder, ObjectivesFile->GetStringField(TEXT("catalog_asset_name")));
		TestTrue(TEXT("The tank's objective catalog is the imported one (M19)"), Objectives && Setup.ObjectiveCatalog.Get() == Objectives);
	}
	if (const TSharedPtr<FJsonObject> SpeciesFile = LoadDataFile(*this, TEXT("species.json")))
	{
		const UAquariaSpeciesCatalog* Catalog = LoadContent<UAquariaSpeciesCatalog>(SpeciesFolder, SpeciesFile->GetStringField(TEXT("catalog_asset_name")));
		TestTrue(TEXT("The tank's species catalog is the imported one (M20)"), Catalog && Setup.SpeciesCatalog.Get() == Catalog);
	}

	const TArray<TSharedPtr<FJsonValue>>& Stocking = Json.GetArrayField(TEXT("stocking"));
	if (TestEqual(TEXT("Number of stocking entries matches tank_setup.json"), Setup.Stocking.Num(), Stocking.Num()))
	{
		for (int32 Index = 0; Index < Stocking.Num(); ++Index)
		{
			const FJsonObject& Entry = *Stocking[Index]->AsObject();
			const FAquariaStockingEntry& Actual = Setup.Stocking[Index];
			TestTrue(FString::Printf(TEXT("Stocking entry %d matches tank_setup.json"), Index),
				Actual.Species && Actual.Species->SpeciesId == FName(*Entry.GetStringField(TEXT("species"))) && Actual.Count == Entry.GetIntegerField(TEXT("count")));
		}
	}
	const TSharedPtr<FJsonObject> ScapeFile = LoadDataFile(*this, TEXT("scape_items.json"));
	if (ScapeFile)
	{
		const FString CatalogName = ScapeFile->GetStringField(TEXT("catalog_asset_name"));
		TestEqual(TEXT("The tank's aquascape catalog is the imported one"), Setup.ScapeCatalog.Get(), LoadContent<UAquariaScapeCatalog>(ScapeFolder, CatalogName));
	}
	const TArray<TSharedPtr<FJsonValue>>& Scape = Json.GetArrayField(TEXT("scape"));
	if (TestEqual(TEXT("Number of aquascape items matches tank_setup.json"), Setup.Scape.Num(), Scape.Num()))
	{
		for (int32 Index = 0; Index < Scape.Num(); ++Index)
		{
			const FJsonObject& Entry = *Scape[Index]->AsObject();
			const FAquariaScapePlacement& Placement = Setup.Scape[Index];
			const TArray<TSharedPtr<FJsonValue>>& Position = Entry.GetArrayField(TEXT("position_cm"));
			TestTrue(FString::Printf(TEXT("Aquascape item %d matches tank_setup.json"), Index),
				Placement.Item && Placement.Item->ItemId == FName(*Entry.GetStringField(TEXT("item")))
				&& Position.Num() == 2 && Placement.PositionCm == FVector2D(Position[0]->AsNumber(), Position[1]->AsNumber())
				&& Placement.YawDeg == Entry.GetNumberField(TEXT("yaw_deg")) && Placement.Scale == Entry.GetNumberField(TEXT("scale")));
		}
	}

	const UAquariaFilterModelDefinition* Model = Tank.GetFilter() ? Tank.GetFilter()->FilterModel.Get() : nullptr;
	if (TestNotNull(TEXT("The tank has a filter model"), Model))
	{
		TestEqual(TEXT("Filter model matches tank_setup.json"), Model->GetModelId(), FName(*Json.GetStringField(TEXT("filter_model"))));
	}

	TArray<FString> Errors;
	TArray<FString> Warnings;
	TestTrue(TEXT("The startup tank's configuration is valid"), Tank.ValidateConfiguration(Errors, Warnings));
	for (const FString& Problem : Errors)
	{
		AddError(FString::Printf(TEXT("Startup tank: %s"), *Problem));
	}
	for (const FString& Problem : Warnings)
	{
		AddError(FString::Printf(TEXT("Startup tank has a warning: %s"), *Problem));
	}
	TestEqual(TEXT("The startup tank holds 226.8 L"), Setup.Geometry.GetWaterVolumeL(), 226.8, 1e-9);

	// The fish tests' slice fixture is what the startup tank's fish swim in: the same water, and
	// the same stones, filter pipes and heater in the same order.
	const AquariaTest::FSliceSwimSpace Fixture;
	const TArray<FAquariaSwimObstacle> Obstacles = Tank.BuildSwimObstacles();
	bool bSameObstacles = Obstacles.Num() == Fixture.Obstacles.Num();
	for (int32 Index = 0; bSameObstacles && Index < Obstacles.Num(); ++Index)
	{
		const FAquariaSwimObstacle& Game = Obstacles[Index];
		const FAquariaSwimObstacle& Fixed = Fixture.Obstacles[Index];
		bSameObstacles = Game.PointA.Equals(Fixed.PointA, 1e-9) && Game.PointB.Equals(Fixed.PointB, 1e-9) && FMath::IsNearlyEqual(Game.RadiusCm, Fixed.RadiusCm, 1e-9);
	}
	TestTrue(TEXT("The fish tests' slice fixture has the startup tank's water"), AquariaContentTests::SameBox(Setup.Geometry.GetWaterBox(), Fixture.Water));
	TestTrue(FString::Printf(TEXT("The fish tests' slice fixture has the startup tank's %d obstacles (aquascape, filter pipes, heater, air stone and airline), in order"), Obstacles.Num()), bSameObstacles);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Engine placeholder shapes

// The placeholder drawing assumes the engine's basic shapes: 100 cm across with the pivot at the
// centre; the sphere has radius 50, the cylinder stands along Z with radius 50, and the cone has
// its apex at +Z 50 over a radius-50 base at Z -50 (see AquariaFishBodyPlan.h and
// FAquariaFilterPart). The fish containment test checks drawn fish against these numbers, so this
// checks the numbers against the meshes, and that the swim clearance margin covers the small
// difference at the engine cone's tip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEngineShapesTest, "Aquaria.Content.EngineShapesMatchThePlaceholderPlan", AquariaTest::Flags)

bool FAquariaEngineShapesTest::RunTest(const FString& Parameters)
{
	constexpr double ToleranceCm = 0.05;
	const FBox Expected(FVector(-50.0), FVector(50.0));
	auto Load = [this](const TCHAR* Path) -> const UStaticMesh*
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Path), Mesh);
		return Mesh;
	};
	for (const TCHAR* Path : { TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone") })
	{
		if (const UStaticMesh* Mesh = Load(Path))
		{
			const FBox Box = Mesh->GetBoundingBox();
			TestTrue(FString::Printf(TEXT("%s spans -50..50 cm on every axis (bounds %s)"), Path, *Box.ToString()),
				Box.Min.Equals(Expected.Min, ToleranceCm) && Box.Max.Equals(Expected.Max, ToleranceCm));
		}
	}

#if WITH_EDITOR
	// The vertices themselves (the source mesh, editor only).
	auto Vertices = [this](const UStaticMesh* Mesh)
	{
		TArray<FVector> Positions;
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (TestNotNull(FString::Printf(TEXT("%s has a source mesh"), *GetNameSafe(Mesh)), Description))
		{
			for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
			{
				Positions.Add(FVector(Description->GetVertexPosition(Vertex)));
			}
		}
		return Positions;
	};

	const TArray<FVector> Sphere = Vertices(Load(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	double MinRadius = TNumericLimits<double>::Max();
	double MaxRadius = 0.0;
	for (const FVector& Point : Sphere)
	{
		MinRadius = FMath::Min(MinRadius, Point.Size());
		MaxRadius = FMath::Max(MaxRadius, Point.Size());
	}
	TestTrue(FString::Printf(TEXT("Every sphere vertex is 50 cm from the centre (%.4f..%.4f cm over %d vertices)"), MinRadius, MaxRadius, Sphere.Num()),
		Sphere.Num() > 0 && FMath::Abs(MinRadius - 50.0) <= ToleranceCm && FMath::Abs(MaxRadius - 50.0) <= ToleranceCm);

	// The cylinder's axis is Z, which FAquariaFilterPart::ToCylinderTransform turns along the part
	// (its bounds alone cannot tell, being a cube for any axis): every vertex lies within 50 cm of
	// the Z axis and of the centre along it, and both caps (Z -50 and +50) have radius 50.
	const TArray<FVector> Cylinder = Vertices(Load(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	double WidestFromAxis = 0.0;
	double FarthestAlongAxis = 0.0;
	double BottomCapRadius = 0.0;
	double TopCapRadius = 0.0;
	for (const FVector& Point : Cylinder)
	{
		const double Radius = FVector2D(Point.X, Point.Y).Size();
		WidestFromAxis = FMath::Max(WidestFromAxis, Radius);
		FarthestAlongAxis = FMath::Max(FarthestAlongAxis, FMath::Abs(Point.Z));
		BottomCapRadius = FMath::IsNearlyEqual(Point.Z, -50.0, ToleranceCm) ? FMath::Max(BottomCapRadius, Radius) : BottomCapRadius;
		TopCapRadius = FMath::IsNearlyEqual(Point.Z, 50.0, ToleranceCm) ? FMath::Max(TopCapRadius, Radius) : TopCapRadius;
	}
	TestTrue(FString::Printf(TEXT("The cylinder stands along Z with radius 50 (%d vertices; at most %.4f cm from the axis and %.4f cm along it; caps of radius %.4f and %.4f cm)"),
		Cylinder.Num(), WidestFromAxis, FarthestAlongAxis, BottomCapRadius, TopCapRadius),
		Cylinder.Num() > 0 && WidestFromAxis <= 50.0 + ToleranceCm && FarthestAlongAxis <= 50.0 + ToleranceCm
		&& FMath::Abs(BottomCapRadius - 50.0) <= ToleranceCm && FMath::Abs(TopCapRadius - 50.0) <= ToleranceCm);

	// The cone narrows from radius 50 at Z -50 to its tip at Z +50. The engine's tip is a tiny ring,
	// not a point, so its vertices sit slightly outside the ideal cone the plan uses. The mesh lies
	// inside the convex hull of its vertices, and a point's distance outside the cone (radius minus
	// the allowed radius at its height) is convex, so the worst vertex bounds the whole mesh.
	const TArray<FVector> Cone = Vertices(Load(TEXT("/Engine/BasicShapes/Cone.Cone")));
	double WorstOutside = 0.0;
	double TipZ = -TNumericLimits<double>::Max();
	double WidestBase = 0.0;
	for (const FVector& Point : Cone)
	{
		const double Radius = FVector2D(Point.X, Point.Y).Size();
		const double AllowedRadius = 50.0 * (50.0 - Point.Z) / 100.0;
		WorstOutside = FMath::Max(WorstOutside, Radius - AllowedRadius);
		TipZ = FMath::Max(TipZ, Point.Z);
		if (FMath::IsNearlyEqual(Point.Z, -50.0, ToleranceCm))
		{
			WidestBase = FMath::Max(WidestBase, Radius);
		}
	}
	double TipRadius = 0.0;
	for (const FVector& Point : Cone)
	{
		if (FMath::IsNearlyEqual(Point.Z, TipZ, ToleranceCm))
		{
			TipRadius = FMath::Max(TipRadius, FVector2D(Point.X, Point.Y).Size());
		}
	}
	AddInfo(FString::Printf(TEXT("Engine cone: %d vertices, tip at Z %.4f cm with radius %.4f cm, worst vertex %.4f cm outside the ideal cone"), Cone.Num(), TipZ, TipRadius, WorstOutside));
	// Far smaller than the fish it draws: 0.25 of 100 cm is 0.25% of a tail fin's height.
	constexpr double MaxTipRadiusCm = 0.25;
	TestTrue(TEXT("The cone has vertices"), Cone.Num() > 0);
	TestEqual(TEXT("The cone's tip is at +Z 50"), TipZ, 50.0, ToleranceCm);
	TestTrue(FString::Printf(TEXT("The cone's tip is within %g cm of its axis (radius %.4f cm)"), MaxTipRadiusCm, TipRadius), TipRadius <= MaxTipRadiusCm);
	TestEqual(TEXT("The cone's base at Z -50 has radius 50"), WidestBase, 50.0, ToleranceCm);
	TestTrue(FString::Printf(TEXT("No cone vertex lies more than %g cm outside the ideal cone (worst %.4f cm)"), MaxTipRadiusCm, WorstOutside), WorstOutside <= MaxTipRadiusCm);

	// The swim clearance margin covers that difference on the largest tail fin a species may have
	// (UAquariaSpeciesDefinition::IsDataValid: at most 60 cm long with a body height ratio of 0.6).
	// The mesh is scaled per axis, so a point WorstOutside from the cone ends up at most WorstOutside
	// times the largest scale (the fin's height / 100) from the drawn fin.
	constexpr double LongestFishCm = 60.0;
	constexpr double TallestBodyRatio = 0.6;
	const double TallestTailFinCm = AquariaFishBodyPlan::TailHeightShare * TallestBodyRatio * LongestFishCm;
	const double WorstOnTheLargestFinCm = WorstOutside * TallestTailFinCm / AquariaFishBodyPlan::MeshSizeCm;
	TestTrue(FString::Printf(TEXT("On the largest tail fin (%.1f cm tall), the drawn tip is at most %.4f cm outside the planned cone, within the %.2f cm swim clearance margin"),
		TallestTailFinCm, WorstOnTheLargestFinCm, FAquariaSwimProfile::ClearanceMarginCm), WorstOnTheLargestFinCm <= FAquariaSwimProfile::ClearanceMarginCm);
#endif
	return true;
}

// M20: unlock rules on content. Each definition's rule is validated with it; a tank's setup
// refuses a rule that needs a goal its objective catalog lacks (it could never unlock), validates
// its species catalog, and warns about starting content a new game has not unlocked.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSetupUnlocksTest, "Aquaria.Content.SetupUnlocks", AquariaTest::Flags)

bool FAquariaSetupUnlocksTest::RunTest(const FString& Parameters)
{
	using namespace AquariaContentTests;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Small = AquariaTest::MakeSpecies(TEXT("species.test_small"), 3.5, 0.5, 0.35, 0.75);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Large = AquariaTest::MakeSpecies(TEXT("species.test_large"), 8.0, 6.0, 0.4, 0.9);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const AquariaTest::FTestScape Scape;
	const AquariaTest::FTestObjectives Objectives;
	FAquariaUnlockRule Broken;
	Broken.MinReputation = 150.0;

	// Each kind of definition validates its rule.
	{
		auto Refuses = [&](const TCHAR* What, TFunctionRef<bool(TArray<FString>&)> Validate)
		{
			TArray<FString> Errors;
			const bool bValid = Validate(Errors);
			TestTrue(FString::Printf(TEXT("%s with reputation 150 to unlock is refused (%s)"), What, *FString::Join(Errors, TEXT(" | "))),
				!bValid && ContainsText(Errors, TEXT("Unlock: MinReputation must be within 0..100")));
		};
		const TStrongObjectPtr<UAquariaSpeciesDefinition> Species = AquariaTest::MakeSpecies(TEXT("species.test_rule"), 4.0, 1.0, 0.3, 0.7);
		Species->Unlock = Broken;
		Refuses(TEXT("A species"), [&](TArray<FString>& Errors) { return Species->Validate(Errors); });
		const TStrongObjectPtr<UAquariaHeaterDefinition> Heater = AquariaTest::MakeHeater(TEXT("heater.test_rule"), 100.0, 25.0, 2.5, 50.0, 150.0);
		Heater->Unlock = Broken;
		Refuses(TEXT("A heater"), [&](TArray<FString>& Errors) { return Heater->Validate(Errors); });
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Filter = AquariaTest::MakeFilterModel();
		Filter->Unlock = Broken;
		Refuses(TEXT("A filter model"), [&](TArray<FString>& Errors) { return Filter->Validate(Errors); });
		const TStrongObjectPtr<UAquariaFilterMediaDefinition> Medium = AquariaTest::MakeMedium(Model->Spec.MediaSlots[0]);
		Medium->Unlock = Broken;
		Refuses(TEXT("A medium"), [&](TArray<FString>& Errors) { return Medium->Validate(Errors); });
		const TStrongObjectPtr<UAquariaScapeItemDefinition> Item = AquariaTest::MakeScapeItem(TEXT("scape.test_rule"), EAquariaScapeCategory::Rock, EAquariaScapeShape::Rounded, FVector(10.0), 0.25);
		Item->Unlock = Broken;
		Refuses(TEXT("An aquascape item"), [&](TArray<FString>& Errors) { return Item->Validate(Errors); });
	}

	FAquariaTankSetup Setup = AquariaTest::MakeSetup(Small.Get(), Large.Get(), Scape);
	Setup.ObjectiveCatalog = Objectives.Catalog.Get();
	auto Validate = [&](const FAquariaTankSetup& Candidate, TArray<FString>& OutErrors, TArray<FString>& OutWarnings)
	{
		OutErrors.Reset();
		OutWarnings.Reset();
		return AquariaTankSetup::Validate(Candidate, Model.Get(), OutErrors, OutWarnings);
	};
	TArray<FString> Errors;
	TArray<FString> Warnings;
	TestTrue(FString::Printf(TEXT("The setup is valid with nothing locked (%s)"), *FString::Join(Errors, TEXT(" | "))), Validate(Setup, Errors, Warnings) && Warnings.IsEmpty());

	// A catalog offer that needs a goal the catalog has: fine; one it lacks: it could never unlock.
	Scape.Equipment.Long->Unlock.RequiredObjectives = { TEXT("objective.test.cycle") };
	Scape.Media.Floss->Unlock.MinReputation = 30.0;
	TestTrue(TEXT("Offers that unlock with a known goal or a reputation are fine"), Validate(Setup, Errors, Warnings) && Warnings.IsEmpty());
	Scape.Equipment.Long->Unlock.RequiredObjectives = { TEXT("objective.test.never") };
	TestFalse(TEXT("An offer that needs a goal the catalog lacks is refused"), Validate(Setup, Errors, Warnings));
	TestTrue(FString::Printf(TEXT("...saying it could never unlock (%s)"), *FString::Join(Errors, TEXT(" | "))),
		ContainsText(Errors, TEXT("heater.test_300w unlocks with objective.test.never, which the objective catalog does not offer: it could never unlock.")) && Errors.Num() == 1);
	Scape.Equipment.Long->Unlock = FAquariaUnlockRule();
	Scape.Carpet->Unlock.RequiredObjectives = { TEXT("objective.test.never") };
	TestTrue(TEXT("...an aquascape item too"), !Validate(Setup, Errors, Warnings) && ContainsText(Errors, TEXT("scape.test_carpet unlocks with objective.test.never")));
	Scape.Carpet->Unlock = FAquariaUnlockRule();
	{
		FAquariaTankSetup NoGoals = Setup;
		NoGoals.ObjectiveCatalog = Scape.NoObjectives.Get();
		Scape.Media.Zeolite->Unlock.RequiredObjectives = { TEXT("objective.test.cycle") };
		TestTrue(TEXT("...and a medium, against a catalog with no goals"), !Validate(NoGoals, Errors, Warnings) && ContainsText(Errors, TEXT("media.zeolite unlocks with objective.test.cycle")));
		// The objectives are the player's: a tank with no catalog of its own may rely on another tank's.
		NoGoals.ObjectiveCatalog = nullptr;
		TestTrue(FString::Printf(TEXT("Without an objective catalog it is allowed (%s)"), *FString::Join(Errors, TEXT(" | "))), Validate(NoGoals, Errors, Warnings));
		TestTrue(FString::Printf(TEXT("...with a warning (%s)"), *FString::Join(Warnings, TEXT(" | "))),
			ContainsText(Warnings, TEXT("media.zeolite unlocks with objective.test.cycle, and this tank has no objective catalog: it unlocks only if another tank's catalog offers it.")));
		Scape.Media.Zeolite->Unlock = FAquariaUnlockRule();
	}
	// A filter offered with media that unlock later than it: a warning, since they would come early
	// with it (after the review). The catalog offers the starting filter.
	{
		UAquariaEquipmentCatalog* Equipment = Scape.Equipment.Catalog.Get();
		Equipment->Filters.Add(Model.Get());
		{
			const bool bValid = Validate(Setup, Errors, Warnings);
			TestTrue(FString::Printf(TEXT("A filter offered with media as free as it is fine (%s | %s)"), *FString::Join(Errors, TEXT(" | ")), *FString::Join(Warnings, TEXT(" | "))), bValid && Warnings.IsEmpty());
		}
		Scape.Media.Rings->Unlock.MinReputation = 30.0;
		TestTrue(FString::Printf(TEXT("A filter whose media unlock later is allowed, with a warning (%s)"), *FString::Join(Warnings, TEXT(" | "))), Validate(Setup, Errors, Warnings)
			&& ContainsText(Warnings, TEXT("Filter filter.test_canister comes with media.rings, which unlocks later than the filter: swapping the filter in gives it early.")));
		Model->Unlock.MinReputation = 30.0;
		TestFalse(TEXT("...not once the filter asks as much"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, TEXT("Filter filter.test_canister comes with")));
		Scape.Media.Rings->Unlock.RequiredObjectives = { TEXT("objective.test.cycle") };
		TestTrue(TEXT("...or a goal it does not ask"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, TEXT("Filter filter.test_canister comes with media.rings")));
		Scape.Media.Rings->Unlock = FAquariaUnlockRule();
		Model->Unlock = FAquariaUnlockRule();
		Equipment->Filters.Remove(Model.Get());
	}

	// Starting content a new game has not unlocked: allowed, with a warning.
	Scape.Equipment.Large->Unlock.MinReputation = 30.0;
	TestTrue(TEXT("A starting heater that asks for reputation 30 is allowed"), Validate(Setup, Errors, Warnings));
	TestTrue(FString::Printf(TEXT("...with a warning (%s)"), *FString::Join(Warnings, TEXT(" | "))),
		Warnings.Num() == 1 && ContainsText(Warnings, TEXT("The tank starts with heater.test_200w, which a new game has not unlocked yet.")));
	Scape.Equipment.Large->Unlock = FAquariaUnlockRule();
	Scape.Media.Sponge->Unlock.RequiredObjectives = { TEXT("objective.test.cycle") };
	TestTrue(TEXT("...a starting medium"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, TEXT("The tank starts with media.sponge")));
	Scape.Media.Sponge->Unlock = FAquariaUnlockRule();
	Small->Unlock.MinReputation = 25.0;
	TestTrue(TEXT("...a stocked species"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, TEXT("The tank starts with species.test_small")));
	Small->Unlock = FAquariaUnlockRule();
	Scape.Stone->Unlock.MinReputation = 25.0;
	TestTrue(TEXT("...a starting aquascape item"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, TEXT("The tank starts with scape.test_stone")));
	Scape.Stone->Unlock = FAquariaUnlockRule();
	Model->Unlock.MinReputation = 25.0;
	TestTrue(TEXT("...the starting filter"), Validate(Setup, Errors, Warnings) && ContainsText(Warnings, *FString::Printf(TEXT("The tank starts with %s"), *Model->GetModelId().ToString())));
	Model->Unlock = FAquariaUnlockRule();
	Scape.Equipment.Large->Unlock.MinReputation = AquariaEconomy::StartingReputation;
	TestTrue(TEXT("A rule a new game already meets is no warning"), Validate(Setup, Errors, Warnings) && Warnings.IsEmpty());
	Scape.Equipment.Large->Unlock = FAquariaUnlockRule();

	// The species catalog: checked whole, its rules against the goals, and the stocking against it.
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Rare = AquariaTest::MakeSpecies(TEXT("species.test_rare"), 5.0, 2.0, 0.3, 0.7);
	const TStrongObjectPtr<UAquariaSpeciesCatalog> Catalog(NewObject<UAquariaSpeciesCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Catalog->Species = { Small.Get(), Large.Get(), Rare.Get() };
	Setup.SpeciesCatalog = Catalog.Get();
	TestTrue(TEXT("A species catalog with the stocked species is fine"), Validate(Setup, Errors, Warnings) && Warnings.IsEmpty());
	Rare->Unlock.RequiredObjectives = { TEXT("objective.test.never") };
	TestTrue(TEXT("A catalog species that needs a missing goal is refused"), !Validate(Setup, Errors, Warnings) && ContainsText(Errors, TEXT("species.test_rare unlocks with objective.test.never")));
	Rare->Unlock = Broken;
	TestTrue(FString::Printf(TEXT("A catalog species with a broken rule is refused (%s)"), *FString::Join(Errors, TEXT(" | "))), !Validate(Setup, Errors, Warnings)
		&& ContainsText(Errors, TEXT("Species catalog")) && ContainsText(Errors, TEXT("(species.test_rare): Unlock: MinReputation must be within 0..100")));
	Rare->Unlock = FAquariaUnlockRule();
	Catalog->Species = { Small.Get(), Large.Get(), nullptr, Small.Get() };
	TestTrue(TEXT("...as is a catalog with a missing entry or a species twice"), !Validate(Setup, Errors, Warnings) && ContainsText(Errors, TEXT("Catalog species 2 is missing."))
		&& ContainsText(Errors, TEXT("Catalog species 3: species.test_small is listed twice.")));
	Catalog->Species = { Small.Get(), Rare.Get() };
	TestTrue(TEXT("A stocked species the catalog lacks is allowed"), Validate(Setup, Errors, Warnings));
	TestTrue(FString::Printf(TEXT("...with a warning that the encyclopedia does not list it (%s)"), *FString::Join(Warnings, TEXT(" | "))),
		Warnings.Num() == 1 && ContainsText(Warnings, TEXT("species.test_large is stocked but not in the species catalog, so the encyclopedia does not list it.")));
	TestTrue(TEXT("UAquariaSpeciesCatalog finds a species by id"), Catalog->FindSpecies(TEXT("species.test_rare")) == Rare.Get() && !Catalog->FindSpecies(TEXT("species.test_large"))
		&& Catalog->GetSpecies().Num() == 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
