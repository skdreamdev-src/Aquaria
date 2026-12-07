
// --- AQUARIA golden settings writer (appended by Scripts/MakeGoldenFiles.ps1; never committed here) ---
// Appended to Source/Aquaria/Private/Tests/AquariaSettingsTests.cpp in a worktree of an older
// commit, so it builds against that commit's code: it writes that version's settings file, every
// setting stepped once away from its default, through that version's AquariaSettings::ToJson and
// in the encoding its game writes (UTF-8 without a BOM), into the folder AQUARIA_GOLDEN_OUT names.
// It uses only what every version since M24 has.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaGoldenSettingsWriterTest, "Aquaria.GoldenWriter.Settings", AquariaTest::Flags)

bool FAquariaGoldenSettingsWriterTest::RunTest(const FString& Parameters)
{
	const FString OutDir = FPlatformMisc::GetEnvironmentVariable(TEXT("AQUARIA_GOLDEN_OUT"));
	if (OutDir.IsEmpty())
	{
		AddError(TEXT("AQUARIA_GOLDEN_OUT is not set."));
		return false;
	}
	FAquariaSettings Settings;
	for (int32 Index = 0; Index < static_cast<int32>(EAquariaSetting::Count); ++Index)
	{
		const EAquariaSetting Setting = static_cast<EAquariaSetting>(Index);
		if (!AquariaSettings::Step(Settings, Setting, 1))
		{
			AquariaSettings::Step(Settings, Setting, -1);
		}
	}
	const FString Path = FPaths::Combine(OutDir, TEXT("settings.json"));
	if (!FFileHelper::SaveStringToFile(AquariaSettings::ToJson(Settings), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		AddError(FString::Printf(TEXT("Could not write %s."), *Path));
		return false;
	}
	AddInfo(FString::Printf(TEXT("[AQUARIA] Golden settings written: version %d, %s"), AquariaSettings::SchemaVersion, *Path));
	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
