// M20 panel content tests: the words for unlocks, the offers each panel locks (swaps, media,
// aquascape items), what the HUD announces when the player unlocks something, and the species
// encyclopedia. All are pure functions of content, progression and tank state (no widgets); the
// widgets that show them are tested in AquariaHudTests and the gating in AquariaWorldTests.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaObjectiveState.h"
#include "AquariaSimTuning.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "UI/AquariaConstructionView.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaUnlockView.h"

namespace AquariaUnlockViewTest
{
	bool Contains(const FText& Text, const TCHAR* Fragment)
	{
		return Text.ToString().Contains(Fragment);
	}

	void Complete(FAquariaProgressionState& Progression, const TCHAR* ObjectiveId)
	{
		FAquariaObjectiveCompletion& Done = Progression.Completed.AddDefaulted_GetRef();
		Done.ObjectiveId = ObjectiveId;
		Done.TankId = FGuid(1, 2, 3, 4);
		Done.Day = 1;
	}

	FAquariaUnlockRule Rule(double MinReputation, TArray<FName> Objectives = {})
	{
		FAquariaUnlockRule Out;
		Out.MinReputation = MinReputation;
		Out.RequiredObjectives = MoveTemp(Objectives);
		return Out;
	}

	/** A 200 L tank at 25 °C, pH 7, with clean water, a mature test canister and a light. */
	FAquariaTankState MakeTank(const UAquariaFilterModelDefinition& Model)
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
		FAquariaLightSpec Light;
		Light.ModelId = TEXT("light.test.bar");
		Light.Intensity = 1.0;
		Light.PowerW = 20.0;
		FAquariaTankSimulator::InstallLight(Tank, Light, FGuid(1, 2, 3, 0x11), 10.0, 20.0);
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model.Spec, FGuid(5, 6, 7, 8));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.9, 0.9);
		Filter.CurrentFlowLph = 650.0;
		Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
		return Tank;
	}

	const FAquariaFishFact* FindFact(const TArray<FAquariaFishFact>& Facts, const TCHAR* Label)
	{
		return Facts.FindByPredicate([Label](const FAquariaFishFact& Fact) { return Fact.Label.ToString() == Label; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlockWordsTest, "Aquaria.UI.Panels.Unlocks", AquariaTest::Flags)

bool FAquariaUnlockWordsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlockViewTest;
	const AquariaTest::FTestObjectives Objectives;
	const UAquariaObjectiveCatalog* Catalog = Objectives.Catalog.Get();
	FAquariaProgressionState Progression;

	// What a rule asks, and what is still missing.
	FAquariaUnlockView View = AquariaUnlockView::Make(FAquariaUnlockRule(), &Progression, Catalog);
	TestTrue(TEXT("A free rule is unlocked and says nothing"), View.bUnlocked && View.Reason.IsEmpty() && View.Requirement.IsEmpty());

	View = AquariaUnlockView::Make(Rule(30.0), &Progression, Catalog);
	TestFalse(TEXT("Reputation 30 against a new game's 20 is locked"), View.bUnlocked);
	TestEqual(TEXT("...saying the reputation needed and the best so far"), View.Reason.ToString(), FString(TEXT("Unlocks at reputation 30 (your best so far: 20).")));
	TestEqual(TEXT("...and the whole rule"), View.Requirement.ToString(), FString(TEXT("Reputation 30")));
	Progression.PeakReputation = 29.9;
	TestTrue(TEXT("The best so far never rounds up to the one needed"), Contains(AquariaUnlockView::Make(Rule(30.0), &Progression, Catalog).Reason, TEXT("your best so far: 29)")));
	View = AquariaUnlockView::Make(Rule(30.0), nullptr, Catalog);
	TestTrue(TEXT("Without a progression it is offered, the rule still said"), View.bUnlocked && View.Reason.IsEmpty() && View.Requirement.ToString() == TEXT("Reputation 30"));

	View = AquariaUnlockView::Make(Rule(0.0, { TEXT("objective.test.steady") }), &Progression, Catalog);
	TestEqual(TEXT("A goal is named from the catalog"), View.Reason.ToString(), FString(TEXT("Unlocks with the goal A steady week.")));
	TestEqual(TEXT("...and the rule starts with it"), View.Requirement.ToString(), FString(TEXT("The goal A steady week")));

	const FAquariaUnlockRule Both = Rule(50.0, { TEXT("objective.test.cycle"), TEXT("objective.test.steady") });
	View = AquariaUnlockView::Make(Both, &Progression, Catalog);
	TestEqual(TEXT("Reputation and two goals"), View.Requirement.ToString(), FString(TEXT("Reputation 50 and the goals A cycled filter, A steady week")));
	TestEqual(TEXT("...all missing"), View.Reason.ToString(), FString(TEXT("Unlocks at reputation 50 (your best so far: 29) and with the goals A cycled filter, A steady week.")));
	Complete(Progression, TEXT("objective.test.cycle"));
	TestEqual(TEXT("...one goal done: only the other is said"), AquariaUnlockView::Make(Both, &Progression, Catalog).Reason.ToString(),
		FString(TEXT("Unlocks at reputation 50 (your best so far: 29) and with the goal A steady week.")));
	Progression.PeakReputation = 50.0;
	TestEqual(TEXT("...the reputation reached: only the goal"), AquariaUnlockView::Make(Both, &Progression, Catalog).Reason.ToString(), FString(TEXT("Unlocks with the goal A steady week.")));
	Complete(Progression, TEXT("objective.test.steady"));
	View = AquariaUnlockView::Make(Both, &Progression, Catalog);
	TestTrue(TEXT("...everything met: unlocked, the rule still said"), View.bUnlocked && View.Reason.IsEmpty() && !View.Requirement.IsEmpty());

	TestEqual(TEXT("A goal the catalog lacks is named from its id"), AquariaUnlockView::ObjectiveName(TEXT("objective.test.lost_goal"), Catalog).ToString(), FString(TEXT("Lost goal")));
	TestEqual(TEXT("...as is any without a catalog"), AquariaUnlockView::ObjectiveName(TEXT("objective.test.cycle"), nullptr).ToString(), FString(TEXT("Cycle")));
	TestEqual(TEXT("A locked label"), AquariaUnlockView::LockedLabel(FText::FromString(TEXT("Swap for: Test light"))).ToString(), FString(TEXT("Swap for: Test light (locked)")));

	// Gathering a setup's offers: every catalog, free ones left out, each once, in a fixed order.
	const AquariaTest::FTestScape Scape;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 0.4, 0.4, 0.8);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Loach = AquariaTest::MakeSpecies(TEXT("species.test_loach"), 8.0, 5.0, 0.0, 0.3);
	Loach->CommonName = FText::FromString(TEXT("Test loach"));
	Loach->Unlock = Rule(30.0);
	const TStrongObjectPtr<UAquariaSpeciesCatalog> Species(NewObject<UAquariaSpeciesCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Species->Species = { Tetra.Get(), Loach.Get(), Loach.Get() };
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	Internal->Unlock = Rule(30.0);
	Scape.Equipment.Catalog->Filters = { Canister.Get(), Internal.Get() };
	Scape.Equipment.Long->Unlock = Rule(30.0);
	Scape.Equipment.HighLight->Unlock = Rule(0.0, { TEXT("objective.test.cycle") });
	Scape.Equipment.LargeFeeder->Unlock = Rule(60.0);
	Scape.Media.Zeolite->Unlock = Rule(30.0);
	Scape.Carpet->Unlock = Rule(0.0, { TEXT("objective.test.steady") });
	FAquariaTankSetup Setup;
	Setup.SpeciesCatalog = Species.Get();
	Setup.EquipmentCatalog = Scape.Equipment.Catalog.Get();
	Setup.MediaCatalog = Scape.Media.Catalog.Get();
	Setup.ScapeCatalog = Scape.Catalog.Get();
	const TArray<FAquariaUnlockable> Offers = AquariaUnlockView::Gather(Setup);
	TArray<FString> Ids;
	for (const FAquariaUnlockable& Offer : Offers)
	{
		Ids.Add(Offer.Id.ToString());
	}
	TestEqual(TEXT("Every locked offer once, by catalog: species, filters, heaters, lights, feeders, media, aquascape"), FString::Join(Ids, TEXT(" ")),
		FString::Printf(TEXT("species.test_loach %s heater.test_300w light.test_high feeder.test_large media.zeolite scape.test_carpet"), *Internal->GetModelId().ToString()));
	TestTrue(TEXT("...each named"), Offers.Num() == 7 && Offers[0].Name.ToString() == TEXT("Test loach") && Offers[2].Name.ToString() == TEXT("Test heater 300 W")
		&& Offers[6].Name.ToString() == TEXT("test carpet"));
	TestEqual(TEXT("An empty setup offers nothing to unlock"), AquariaUnlockView::Gather(FAquariaTankSetup()).Num(), 0);

	// What is unlocked, and what a rise unlocks.
	FAquariaProgressionState Player;
	const TSet<FName> AtStart = AquariaUnlockView::GetUnlockedIds(Offers, Player);
	TestEqual(TEXT("A new game has none of them"), AtStart.Num(), 0);
	Player.PeakReputation = 30.0;
	const TSet<FName> At30 = AquariaUnlockView::GetUnlockedIds(Offers, Player);
	TestTrue(TEXT("Reputation 30 unlocks the four that ask for it"), At30.Num() == 4 && At30.Contains(TEXT("species.test_loach")) && At30.Contains(TEXT("media.zeolite"))
		&& !At30.Contains(TEXT("feeder.test_large")) && !At30.Contains(TEXT("light.test_high")));
	const TArray<FText> New = AquariaUnlockView::GetNewlyUnlocked(Offers, AtStart, At30);
	TestTrue(TEXT("...said in the offers' order"), New.Num() == 4 && New[0].ToString() == TEXT("Test loach") && New[3].ToString() == TEXT("zeolite"));
	TestEqual(TEXT("Nothing new when nothing changed"), AquariaUnlockView::GetNewlyUnlocked(Offers, At30, At30).Num(), 0);
	Complete(Player, TEXT("objective.test.cycle"));
	const TArray<FText> AfterGoal = AquariaUnlockView::GetNewlyUnlocked(Offers, At30, AquariaUnlockView::GetUnlockedIds(Offers, Player));
	TestTrue(TEXT("A goal done unlocks what asks for it"), AfterGoal.Num() == 1 && AfterGoal[0].ToString() == TEXT("Test light 1.6"));

	// The announcement: a few by name, the rest counted.
	auto Names = [](std::initializer_list<const TCHAR*> In)
	{
		TArray<FText> Out;
		for (const TCHAR* Name : In)
		{
			Out.Add(FText::FromString(Name));
		}
		return Out;
	};
	TestTrue(TEXT("Nothing to announce"), AquariaUnlockView::Announcement({}).IsEmpty());
	TestEqual(TEXT("One"), AquariaUnlockView::Announcement(Names({ TEXT("Otocinclus") })).ToString(), FString(TEXT("Unlocked: Otocinclus.")));
	TestEqual(TEXT("Two"), AquariaUnlockView::Announcement(Names({ TEXT("Lava rock"), TEXT("Zeolite") })).ToString(), FString(TEXT("Unlocked: Lava rock and Zeolite.")));
	TestEqual(TEXT("Three"), AquariaUnlockView::Announcement(Names({ TEXT("A"), TEXT("B"), TEXT("C") })).ToString(), FString(TEXT("Unlocked: A, B and C.")));
	TestEqual(TEXT("Five: three named"), AquariaUnlockView::Announcement(Names({ TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E") })).ToString(), FString(TEXT("Unlocked: A, B, C and 2 more.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLockedOffersTest, "Aquaria.UI.Panels.LockedOffers", AquariaTest::Flags)

bool FAquariaLockedOffersTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlockViewTest;
	const AquariaTest::FTestObjectives Objectives;
	FAquariaProgressionState Progression;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank(*Model);

	// Equipment swaps: a locked heater and light say what unlocks them, before what they would do.
	const AquariaTest::FTestEquipment Equipment;
	Equipment.Long->Unlock = Rule(30.0);
	Equipment.Long->PriceCoins = 50;
	Equipment.HighLight->Unlock = Rule(0.0, { TEXT("objective.test.cycle") });
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Large->Spec, FGuid(7, 7, 7, 1), 25.0);
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.HeaterModels = { Equipment.Large.Get() };
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	auto FindSwap = [](const TArray<FAquariaEquipmentSwapView>& Swaps, const TCHAR* ModelId)
	{
		return Swaps.FindByPredicate([ModelId](const FAquariaEquipmentSwapView& Swap) { return Swap.ModelId == FName(ModelId); });
	};
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	if (!TestTrue(TEXT("A heater card and a light card"), View.Heaters.Num() == 1 && View.Lights.Num() == 1))
	{
		return false;
	}
	{
		const FAquariaEquipmentSwapView* Long = FindSwap(View.Heaters[0].Swaps, TEXT("heater.test_300w"));
		const FAquariaEquipmentSwapView* Small = FindSwap(View.Heaters[0].Swaps, TEXT("heater.test_50w"));
		TestTrue(FString::Printf(TEXT("A heater that asks for reputation 30 is locked, priced and saying so (%s | %s)"), Long ? *Long->Label.ToString() : TEXT("missing"), Long ? *Long->Consequence.ToString() : TEXT("")),
			Long && Long->bLocked && Long->Label.ToString() == TEXT("Swap for: Test heater 300 W (50 coins) (locked)")
			&& Long->Consequence.ToString().StartsWith(TEXT("Unlocks at reputation 30 (your best so far: 20).\n")));
		TestTrue(TEXT("A free one is not"), Small && !Small->bLocked && !Contains(Small->Label, TEXT("locked")));
		const FAquariaEquipmentSwapView* High = FindSwap(View.Lights[0].Swaps, TEXT("light.test_high"));
		TestTrue(TEXT("A light that asks for a goal names it"), High && High->bLocked && High->Consequence.ToString().StartsWith(TEXT("Unlocks with the goal A cycled filter.\n")));
	}
	Progression.PeakReputation = 30.0;
	Complete(Progression, TEXT("objective.test.cycle"));
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Once reached and done, both are offered"), !FindSwap(View.Heaters[0].Swaps, TEXT("heater.test_300w"))->bLocked && !FindSwap(View.Lights[0].Swaps, TEXT("light.test_high"))->bLocked);
	Progression = FAquariaProgressionState();
	Input.Progression = nullptr;
	View = AquariaEquipmentView::Build(Input);
	TestFalse(TEXT("Without a progression nothing is locked"), FindSwap(View.Heaters[0].Swaps, TEXT("heater.test_300w"))->bLocked);

	// Filtration: a locked filter model, and a locked medium of another kind (a fresh one of the kind installed is always offered).
	const AquariaTest::FTestMedia Media;
	Media.Floss->Unlock = Rule(30.0);
	Media.Sponge->Unlock = Rule(90.0);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	Internal->Unlock = Rule(0.0, { TEXT("objective.test.steady") });
	const TStrongObjectPtr<UAquariaEquipmentCatalog> Filters(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Filters->Filters = { Model.Get(), Internal.Get() };
	FAquariaFiltrationViewInput FilterInput;
	FilterInput.Tank = &Tank;
	FilterInput.Tuning = &Tuning;
	FilterInput.Models = { Model.Get() };
	FilterInput.MediaCatalog = Media.Catalog.Get();
	FilterInput.EquipmentCatalog = Filters.Get();
	FilterInput.Progression = &Progression;
	FilterInput.Objectives = Objectives.Catalog.Get();
	FAquariaFiltrationView Filtration = AquariaFilterView::Build(FilterInput);
	if (TestEqual(TEXT("One filter card"), Filtration.Filters.Num(), 1) && TestTrue(TEXT("...with media"), Filtration.Filters[0].Media.Num() >= 1))
	{
		const FAquariaFilterView& Card = Filtration.Filters[0];
		const FAquariaMediaView& Sponge = Card.Media[0];
		TestTrue(FString::Printf(TEXT("Floss to swap in is locked (%s)"), Sponge.Swaps.Num() == 1 ? *Sponge.Swaps[0].Label.ToString() : TEXT("no swap")),
			Sponge.Swaps.Num() == 1 && Sponge.Swaps[0].bLocked && Sponge.Swaps[0].Label.ToString() == TEXT("Swap for: floss (locked)")
			&& Sponge.Swaps[0].Consequence.ToString().StartsWith(TEXT("Unlocks at reputation 30 (your best so far: 20).\n")));
		const FAquariaMediaActionView* Replace = Sponge.Actions.FindByPredicate([](const FAquariaMediaActionView& Action) { return Action.Method == EAquariaMediaCleaning::Replace; });
		TestTrue(TEXT("A fresh sponge of the kind installed is offered though the sponge itself asks for more"), Replace && !Contains(Replace->Label, TEXT("locked")));
		const FAquariaFilterSwapView* InternalSwap = Card.Swaps.FindByPredicate([&Internal](const FAquariaFilterSwapView& Swap) { return Swap.ModelId == Internal->GetModelId(); });
		TestTrue(TEXT("A filter that asks for a goal is locked"), InternalSwap && InternalSwap->bLocked && Contains(InternalSwap->Label, TEXT("(locked)"))
			&& InternalSwap->Consequence.ToString().StartsWith(TEXT("Unlocks with the goal A steady week.\n")));
	}
	Progression.PeakReputation = 30.0;
	Filtration = AquariaFilterView::Build(FilterInput);
	TestFalse(TEXT("Reputation 30 unlocks the floss"), Filtration.Filters[0].Media[0].Swaps[0].bLocked);

	// Construction: a locked item's card says what unlocks it and cannot be taken in hand.
	const AquariaTest::FTestScape Scape;
	const FAquariaTankGeometry Geometry;
	Scape.Carpet->Unlock = Rule(0.0, { TEXT("objective.test.cycle") });
	FAquariaConstructionViewInput BuildInput;
	BuildInput.bActive = true;
	BuildInput.Catalog = Scape.Catalog.Get();
	BuildInput.Geometry = &Geometry;
	BuildInput.Progression = &Progression;
	BuildInput.Objectives = Objectives.Catalog.Get();
	auto FindCard = [](const FAquariaConstructionView& In, FName DefinitionId) -> const FAquariaScapeCardView*
	{
		for (const FAquariaScapeCategoryView& Category : In.Categories)
		{
			if (const FAquariaScapeCardView* Card = Category.Items.FindByPredicate([DefinitionId](const FAquariaScapeCardView& Item) { return Item.DefinitionId == DefinitionId; }))
			{
				return Card;
			}
		}
		return nullptr;
	};
	FAquariaConstructionView Construction = AquariaConstructionView::Build(BuildInput);
	const FAquariaScapeCardView* Carpet = FindCard(Construction, Scape.Carpet->ItemId);
	TestTrue(FString::Printf(TEXT("The locked carpet's card says so (%s | %s)"), Carpet ? *Carpet->Detail.ToString() : TEXT("missing"), Carpet ? *Carpet->LockedReason.ToString() : TEXT("")),
		Carpet && Carpet->bLocked && Carpet->Detail.ToString() == TEXT("Locked · The goal A cycled filter") && Carpet->LockedReason.ToString() == TEXT("Unlocks with the goal A cycled filter."));
	const FAquariaScapeCardView* Stone = FindCard(Construction, Scape.Stone->ItemId);
	TestTrue(TEXT("A free item's card is not locked"), Stone && !Stone->bLocked && Stone->LockedReason.IsEmpty() && !Contains(Stone->Detail, TEXT("Locked")));
	Complete(Progression, TEXT("objective.test.cycle"));
	Construction = AquariaConstructionView::Build(BuildInput);
	Carpet = FindCard(Construction, Scape.Carpet->ItemId);
	TestTrue(TEXT("The goal done, the carpet is offered with its usual detail"), Carpet && !Carpet->bLocked && !Contains(Carpet->Detail, TEXT("Locked")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEncyclopediaViewTest, "Aquaria.UI.Panels.Encyclopedia", AquariaTest::Flags)

bool FAquariaEncyclopediaViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlockViewTest;
	const AquariaTest::FTestObjectives Objectives;
	FAquariaProgressionState Progression;
	const FAquariaSimTuning Tuning;

	// Five species: a schooling tetra (free), a bottom loach (reputation 30), a large aggressive
	// cichlid (reputation 40 and a goal), a cold-water fish and a marine one (both free).
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Loach = AquariaTest::MakeSpecies(TEXT("species.test_loach"), 8.0, 5.0, 0.0, 0.3);
	Loach->CommonName = FText::FromString(TEXT("Loach"));
	Loach->CareDifficulty = EAquariaCareDifficulty::Intermediate;
	Loach->Unlock = Rule(30.0);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Cichlid = AquariaTest::MakeSpecies(TEXT("species.test_cichlid"), 12.0, 30.0, 0.2, 0.6);
	Cichlid->CommonName = FText::FromString(TEXT("Cichlid"));
	Cichlid->Temperament = EAquariaTemperament::Aggressive;
	Cichlid->CareDifficulty = EAquariaCareDifficulty::Advanced;
	Cichlid->Sim.TemperatureC = FAquariaToleranceRange(24.0, 30.0, 27.0);
	Cichlid->Unlock = Rule(40.0, { TEXT("objective.test.cycle") });
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Goldie = AquariaTest::MakeSpecies(TEXT("species.test_goldie"), 6.0, 4.0, 0.5, 1.0);
	Goldie->CommonName = FText::FromString(TEXT("Goldie"));
	Goldie->Sim.TemperatureC = FAquariaToleranceRange(10.0, 20.0, 16.0);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Clown = AquariaTest::MakeSpecies(TEXT("species.test_clown"), 7.0, 6.0, 0.3, 0.7);
	Clown->CommonName = FText::FromString(TEXT("Clown"));
	Clown->WaterType = EAquariaWaterType::Marine;

	FAquariaTankState Tank = MakeTank(*AquariaTest::MakeFilterModel());
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), Tetra->SpeciesId, 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), Tetra->SpeciesId, 0.4, 0.2);
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });

	FAquariaEncyclopediaViewInput Input;
	Input.Species = { Tetra.Get(), Loach.Get(), nullptr, Cichlid.Get(), Goldie.Get(), Clown.Get(), Tetra.Get() };
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	FAquariaEncyclopediaView View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("Every species once, null entries skipped"), View.bHasSpecies && View.bHasTank && View.TotalCount == 5 && View.Entries.Num() == 5);
	TestEqual(TEXT("How many, and how many unlocked"), View.Summary.ToString(), FString(TEXT("5 species · 3 unlocked")));
	TestTrue(TEXT("Unfiltered: nothing about showing some"), View.Shown.IsEmpty() && View.Empty.IsEmpty() && View.Filter.IsEmpty());
	TestTrue(TEXT("The filter buttons say every part is open"), View.DifficultyLabel.ToString() == TEXT("Care: any") && View.TemperamentLabel.ToString() == TEXT("Temperament: any")
		&& View.ZoneLabel.ToString() == TEXT("Swims: anywhere") && View.SizeLabel.ToString() == TEXT("Size: any"));
	TestEqual(TEXT("Notes: the fit, unlocks, stocking and placeholder values"), View.Notes.Num(), 4);
	if (View.Entries.Num() != 5)
	{
		return false;
	}

	const FAquariaSpeciesEntryView& TetraEntry = View.Entries[0];
	TestTrue(TEXT("In the catalog's order"), TetraEntry.SpeciesId == Tetra->SpeciesId && View.Entries[1].SpeciesId == Loach->SpeciesId && View.Entries[4].SpeciesId == Clown->SpeciesId);
	TestEqual(TEXT("A one-line summary"), TetraEntry.Summary.ToString(), FString(TEXT("3.5 cm · Peaceful · Beginner · Middle")));
	TestTrue(TEXT("Facts only for the species picked"), TetraEntry.Facts.IsEmpty() && TetraEntry.Habitat.IsEmpty() && !TetraEntry.bSelected);
	TestEqual(TEXT("The tetras living here"), TetraEntry.InTank, 2);
	{
		const FAquariaFishFact* Group = FindFact(TetraEntry.FitFacts, TEXT("Group"));
		TestTrue(TEXT("Two of six: its group is a caution"), Group && Group->Band == EAquariaWaterBand::Caution && Group->Value.ToString() == TEXT("2 live here; it needs 6 or more"));
		const FAquariaFishFact* Temperature = FindFact(TetraEntry.FitFacts, TEXT("Temperature"));
		TestTrue(TEXT("The water suits it"), Temperature && Temperature->Band == EAquariaWaterBand::Safe && Temperature->Value.ToString() == TEXT("25 °C here (needs 22-28 °C)"));
		TestTrue(TEXT("Only its own kind here"), FindFact(TetraEntry.FitFacts, TEXT("Tankmates")) && FindFact(TetraEntry.FitFacts, TEXT("Tankmates"))->Value.ToString() == TEXT("No other fish here"));
		TestTrue(TEXT("Possible, with care"), TetraEntry.Fit == EAquariaWaterBand::Caution && TetraEntry.FitLabel.ToString() == TEXT("With care") && TetraEntry.FitSummary.ToString() == TEXT("Possible here, with care"));
		TestTrue(TEXT("Free: unlocked with no rule"), TetraEntry.bUnlocked && TetraEntry.LockedReason.IsEmpty() && TetraEntry.Requirement.IsEmpty());
	}
	{
		const FAquariaSpeciesEntryView& Entry = View.Entries[1];
		TestTrue(TEXT("The loach is locked, saying why"), !Entry.bUnlocked && Entry.LockedReason.ToString() == TEXT("Unlocks at reputation 30 (your best so far: 20).") && Entry.Requirement.ToString() == TEXT("Reputation 30"));
		TestTrue(TEXT("...and would suit this tank: peaceful with peaceful tetras"), Entry.Fit == EAquariaWaterBand::Safe && Entry.FitLabel.ToString() == TEXT("Suits")
			&& FindFact(Entry.FitFacts, TEXT("Tankmates"))->Value.ToString() == TEXT("Gets along with the fish here"));
		TestTrue(TEXT("...a species that can be kept alone has no group fact"), !FindFact(Entry.FitFacts, TEXT("Group")));
	}
	{
		const FAquariaSpeciesEntryView& Entry = View.Entries[2];
		const FAquariaFishFact* Mates = FindFact(Entry.FitFacts, TEXT("Tankmates"));
		TestTrue(FString::Printf(TEXT("The large aggressive cichlid would harm the small tetras: harassment 1 x 0.6 is past the harm threshold (%s)"), Mates ? *Mates->Value.ToString() : TEXT("missing")),
			Mates && Mates->Band == EAquariaWaterBand::Danger && Mates->Value.ToString() == TEXT("it would harass the Tetra"));
		TestTrue(TEXT("...unsuitable"), Entry.Fit == EAquariaWaterBand::Danger && Entry.FitLabel.ToString() == TEXT("Unsuitable") && Entry.FitSummary.ToString() == TEXT("Unsuitable for this aquarium now"));
		TestEqual(TEXT("...locked by both parts"), Entry.LockedReason.ToString(), FString(TEXT("Unlocks at reputation 40 (your best so far: 20) and with the goal A cycled filter.")));
	}
	{
		const FAquariaFishFact* Temperature = FindFact(View.Entries[3].FitFacts, TEXT("Temperature"));
		TestTrue(TEXT("A cold-water fish in 25 °C water is unsuitable"), View.Entries[3].Fit == EAquariaWaterBand::Danger && Temperature && Temperature->Band == EAquariaWaterBand::Danger
			&& Temperature->Value.ToString() == TEXT("25 °C here (needs 10-20 °C)"));
		const FAquariaFishFact* Water = FindFact(View.Entries[4].FitFacts, TEXT("Water type"));
		TestTrue(TEXT("A marine fish in fresh water is unsuitable"), View.Entries[4].Fit == EAquariaWaterBand::Danger && Water && Water->Value.ToString() == TEXT("Marine: this aquarium holds fresh water"));
	}

	// The species picked shows its care facts.
	Input.SelectedSpeciesId = Tetra->SpeciesId;
	View = AquariaEncyclopediaView::Build(Input);
	{
		const FAquariaSpeciesEntryView& Entry = View.Entries[0];
		TestTrue(TEXT("Picked: its facts, habitat and notes"), Entry.bSelected && Entry.Facts.Num() == 9 && Entry.Habitat.ToString() == TEXT("Test streams.")
			&& Entry.CareNotes.ToString() == TEXT("Test notes.") && Entry.bPlaceholder && Entry.ScientificName.ToString() == TEXT("Testus fishus"));
		const FAquariaFishFact* Group = FindFact(Entry.Facts, TEXT("Group"));
		const FAquariaFishFact* Temperature = FindFact(Entry.Facts, TEXT("Temperature"));
		TestTrue(TEXT("...its group and temperature range"), Group && Group->Value.ToString() == TEXT("6 or more together") && Temperature && Temperature->Value.ToString() == TEXT("22-28 °C (best 25 °C)"));
		TestTrue(TEXT("...plain facts, not judged"), Entry.Facts.ContainsByPredicate([](const FAquariaFishFact& Fact) { return Fact.Band != EAquariaWaterBand::Unknown; }) == false);
		TestTrue(TEXT("Others stay closed"), !View.Entries[1].bSelected && View.Entries[1].Facts.IsEmpty());
	}

	// The filters.
	auto ShownIds = [](const FAquariaEncyclopediaView& In)
	{
		TArray<FString> Out;
		for (const FAquariaSpeciesEntryView& Entry : In.Entries)
		{
			Out.Add(Entry.CommonName.ToString());
		}
		return FString::Join(Out, TEXT(" "));
	};
	auto WithFilter = [&Input](const FAquariaEncyclopediaFilter& Filter)
	{
		FAquariaEncyclopediaViewInput Filtered = Input;
		Filtered.Filter = Filter;
		return AquariaEncyclopediaView::Build(Filtered);
	};
	const FAquariaEncyclopediaFilter Any;
	TestEqual(TEXT("Care: beginner"), ShownIds(WithFilter(Any.NextDifficulty())), FString(TEXT("Tetra Goldie Clown")));
	View = WithFilter(Any.NextDifficulty());
	TestTrue(TEXT("...said on its button and counted"), View.DifficultyLabel.ToString() == TEXT("Care: Beginner") && View.Shown.ToString() == TEXT("Showing 3 of 5") && View.Filter.Difficulty.IsSet());
	TestEqual(TEXT("Care: advanced"), ShownIds(WithFilter(Any.NextDifficulty().NextDifficulty().NextDifficulty())), FString(TEXT("Cichlid")));
	TestFalse(TEXT("...and once more: any"), Any.NextDifficulty().NextDifficulty().NextDifficulty().NextDifficulty().Difficulty.IsSet());
	FAquariaEncyclopediaFilter Aggressive = Any.NextTemperament().NextTemperament().NextTemperament();
	TestEqual(TEXT("Temperament: aggressive"), ShownIds(WithFilter(Aggressive)), FString(TEXT("Cichlid")));
	TestTrue(TEXT("...and once more: any"), !Aggressive.NextTemperament().Temperament.IsSet());
	TestEqual(TEXT("Swims near the bottom"), ShownIds(WithFilter(Any.NextZone())), FString(TEXT("Loach Cichlid")));
	TestEqual(TEXT("...in the middle"), ShownIds(WithFilter(Any.NextZone().NextZone())), FString(TEXT("Tetra Cichlid Goldie Clown")));
	TestEqual(TEXT("...near the top"), ShownIds(WithFilter(Any.NextZone().NextZone().NextZone())), FString(TEXT("Tetra Goldie")));
	TestEqual(TEXT("...and round to anywhere"), Any.NextZone().NextZone().NextZone().NextZone().Zone, EAquariaSwimZoneFilter::Any);
	TestEqual(TEXT("Small"), ShownIds(WithFilter(Any.NextSize())), FString(TEXT("Tetra")));
	TestEqual(TEXT("Medium"), ShownIds(WithFilter(Any.NextSize().NextSize())), FString(TEXT("Loach Goldie Clown")));
	TestEqual(TEXT("Large"), ShownIds(WithFilter(Any.NextSize().NextSize().NextSize())), FString(TEXT("Cichlid")));
	TestEqual(TEXT("...its label"), WithFilter(Any.NextSize().NextSize()).SizeLabel.ToString(), FString(TEXT("Size: 5-10 cm")));
	FAquariaEncyclopediaFilter Unlocked;
	Unlocked.bUnlockedOnly = true;
	TestEqual(TEXT("Unlocked only"), ShownIds(WithFilter(Unlocked)), FString(TEXT("Tetra Goldie Clown")));
	FAquariaEncyclopediaFilter Suits;
	Suits.bSuitsTankOnly = true;
	TestEqual(TEXT("Suits this tank: nothing unsuitable"), ShownIds(WithFilter(Suits)), FString(TEXT("Tetra Loach")));
	FAquariaEncyclopediaFilter None = Aggressive.NextSize();
	View = WithFilter(None);
	TestTrue(TEXT("Filters that leave none say so"), View.Entries.IsEmpty() && View.Empty.ToString() == TEXT("No species match these filters.") && View.Shown.ToString() == TEXT("Showing 0 of 5"));
	TestEqual(TEXT("A filter's key"), None.GetKey(), FString(TEXT("d- t2 z0 s1 f0 u0")));
	TestTrue(TEXT("...differs from another's"), None.GetKey() != Aggressive.GetKey() && Any.IsEmpty() && !None.IsEmpty());
	Input.SelectedSpeciesId = Cichlid->SpeciesId;
	TestFalse(TEXT("A picked species the filter hides is not shown"), WithFilter(Unlocked).Entries.ContainsByPredicate([](const FAquariaSpeciesEntryView& Entry) { return Entry.bSelected; }));

	// A reputation reached unlocks; no progression means all unlocked; no tank means no fit.
	Progression.PeakReputation = 30.0;
	TestTrue(TEXT("Reputation 30 unlocks the loach"), AquariaEncyclopediaView::Build(Input).Entries[1].bUnlocked && AquariaEncyclopediaView::Build(Input).UnlockedCount == 4);
	Input.Progression = nullptr;
	TestEqual(TEXT("Without a progression all are unlocked"), AquariaEncyclopediaView::Build(Input).UnlockedCount, 5);
	Input.Tank = nullptr;
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("Without a tank no fit is judged"), !View.bHasTank && View.Entries[0].FitFacts.IsEmpty() && View.Entries[0].FitLabel.IsEmpty()
		&& View.Entries[0].Fit == EAquariaWaterBand::Unknown && View.Entries[0].FitSummary.ToString() == TEXT("No aquarium in view to compare with") && View.Entries[0].InTank == 0);
	TestEqual(TEXT("...so none suits it"), WithFilter(Suits).Entries.Num(), 0);
	for (const TStrongObjectPtr<UAquariaSpeciesDefinition>* Each : { &Tetra, &Loach, &Cichlid, &Goldie, &Clown })
	{
		(*Each)->DataStatus = EAquariaDataStatus::Researched;
	}
	TestEqual(TEXT("Researched values: no placeholder note"), AquariaEncyclopediaView::Build(Input).Notes.Num(), 2);
	Input.Species.Reset();
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("No species: said, and nothing else"), !View.bHasSpecies && View.Summary.ToString() == TEXT("No species to show.") && View.Entries.IsEmpty() && View.Notes.IsEmpty());

	// The zone and size bounds.
	TestTrue(TEXT("A band starting at a quarter is not the bottom"), !AquariaEncyclopediaView::MatchesZone(*AquariaTest::MakeSpecies(TEXT("species.a"), 4.0, 1.0, 0.25, 0.5), EAquariaSwimZoneFilter::Bottom));
	TestTrue(TEXT("5 cm is medium, 10 cm large"), AquariaEncyclopediaView::MatchesSize(*AquariaTest::MakeSpecies(TEXT("species.b"), 5.0, 1.0, 0.2, 0.5), EAquariaSpeciesSizeFilter::Medium)
		&& AquariaEncyclopediaView::MatchesSize(*AquariaTest::MakeSpecies(TEXT("species.c"), 10.0, 1.0, 0.2, 0.5), EAquariaSpeciesSizeFilter::Large));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
