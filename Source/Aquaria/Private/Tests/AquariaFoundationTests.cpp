// M0 foundation tests: prove that the project modules load, the default game mode and startup
// map are wired correctly, and that the headless automation pipeline runs project tests.
// Run: Scripts/RunTests.ps1  (filter "Aquaria")

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Core/AquariaGameMode.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Level.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "GameMapsSettings.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"

namespace AquariaFoundationTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	const TCHAR* const StartupMapPackage = TEXT("/Game/Aquaria/Maps/L_Aquarium");
	const TCHAR* const StartupMapObject = TEXT("/Game/Aquaria/Maps/L_Aquarium.L_Aquarium");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaModulesLoadedTest, "Aquaria.Foundation.ModulesLoaded", AquariaFoundationTests::TestFlags)

bool FAquariaModulesLoadedTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("AquariaSim module is loaded"), FModuleManager::Get().IsModuleLoaded(TEXT("AquariaSim")));
	TestTrue(TEXT("Aquaria module is loaded"), FModuleManager::Get().IsModuleLoaded(TEXT("Aquaria")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDefaultGameModeTest, "Aquaria.Foundation.DefaultGameMode", AquariaFoundationTests::TestFlags)

bool FAquariaDefaultGameModeTest::RunTest(const FString& Parameters)
{
	const FString GameModePath = UGameMapsSettings::GetGlobalDefaultGameMode();
	UClass* GameModeClass = LoadClass<AGameModeBase>(nullptr, *GameModePath);

	if (!TestNotNull(FString::Printf(TEXT("Default game mode '%s' resolves to a class"), *GameModePath), GameModeClass))
	{
		return false;
	}

	TestTrue(TEXT("Default game mode is AAquariaGameMode (or a subclass)"), GameModeClass->IsChildOf(AAquariaGameMode::StaticClass()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStartupMapTest, "Aquaria.Foundation.StartupMap", AquariaFoundationTests::TestFlags)

bool FAquariaStartupMapTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFoundationTests;

	TestEqual(TEXT("Game default map setting"), UGameMapsSettings::GetGameDefaultMap(), FString(StartupMapPackage));

	if (!TestTrue(TEXT("Startup map package exists on disk"), FPackageName::DoesPackageExist(StartupMapPackage)))
	{
		return false;
	}

	const UWorld* World = LoadObject<UWorld>(nullptr, StartupMapObject);
	if (!TestNotNull(TEXT("Startup map loads as a UWorld"), World) || !TestNotNull(TEXT("Startup map has a persistent level"), World->PersistentLevel.Get()))
	{
		return false;
	}

	int32 DirectionalLights = 0;
	int32 SkyLights = 0;
	int32 PlayerStarts = 0;
	for (const AActor* Actor : World->PersistentLevel->Actors)
	{
		DirectionalLights += (Actor && Actor->IsA<ADirectionalLight>()) ? 1 : 0;
		SkyLights += (Actor && Actor->IsA<ASkyLight>()) ? 1 : 0;
		PlayerStarts += (Actor && Actor->IsA<APlayerStart>()) ? 1 : 0;
	}

	TestEqual(TEXT("Startup map has exactly one directional light"), DirectionalLights, 1);
	TestEqual(TEXT("Startup map has exactly one sky light"), SkyLights, 1);
	TestEqual(TEXT("Startup map has exactly one player start"), PlayerStarts, 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
