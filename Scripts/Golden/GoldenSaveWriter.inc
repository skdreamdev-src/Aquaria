
// --- AQUARIA golden save writer (appended by Scripts/MakeGoldenFiles.ps1; never committed here) ---
// Appended to Source/Aquaria/Private/Tests/AquariaSaveTests.cpp in a worktree of an older commit,
// so it builds against that commit's code: it writes that version's test save
// (AquariaSaveTests::MakeSave) through that version's own codec and storage, exactly as its game
// would write the file, into the folder AQUARIA_GOLDEN_OUT names. It uses only what every version
// since M4 has.
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaGoldenSaveWriterTest, "Aquaria.GoldenWriter.Save", AquariaTest::Flags)

bool FAquariaGoldenSaveWriterTest::RunTest(const FString& Parameters)
{
	const FString OutDir = FPlatformMisc::GetEnvironmentVariable(TEXT("AQUARIA_GOLDEN_OUT"));
	if (OutDir.IsEmpty())
	{
		AddError(TEXT("AQUARIA_GOLDEN_OUT is not set."));
		return false;
	}
	const FString Text = AquariaSaveCodec::ToJsonString(AquariaSaveTests::MakeSave());
	TArray<FString> Errors;
	const bool bWritten = FAquariaSaveStorage(OutDir).Write(TEXT("golden"), Text, [](const FString&) { return EAquariaSaveFileState::Usable; }, Errors);
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}
	if (bWritten)
	{
		AddInfo(FString::Printf(TEXT("[AQUARIA] Golden save written: version %d, %s"), AquariaSave::CurrentSchemaVersion, *FAquariaSaveStorage(OutDir).GetSlotPath(TEXT("golden"))));
	}
	return bWritten;
}
#endif // WITH_DEV_AUTOMATION_TESTS
